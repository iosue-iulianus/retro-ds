#include "vmucard.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* the root block's fields (offsets in block 255) */
#define ROOT_BLOCK 255
#define ROOT_FAT 0x46     /* the FAT's block, then its size in blocks */
#define ROOT_DIR 0x4A     /* the directory's first (highest) block, then its size */
#define ROOT_USER 0x50    /* blocks for saves */
/* a directory entry's (32 bytes) */
#define ENT_TYPE 0x00     /* 0x33 a save, 0xCC a VMU game, 0x00 none */
#define ENT_PROTECT 0x01  /* 0xFF copy protected */
#define ENT_FIRST 0x02
#define ENT_NAME 0x04     /* 12 bytes */
#define ENT_WHEN 0x10     /* 8 bytes BCD: century, year, month, day, hour, minute, second, weekday */
#define ENT_BLOCKS 0x18
#define ENT_HEADER 0x1A   /* the save's header: which of its blocks */
/* the FAT's values */
#define FAT_FREE 0xFFFC
#define FAT_END 0xFFFA

static unsigned u16(const uint8_t* p) { return p[0] | p[1] << 8; }
static int bcd(uint8_t b) { return (b >> 4) * 10 + (b & 15); }

static void text(char* out, size_t size, const uint8_t* in, size_t n) {
	/* printable ASCII as it is, anything else (Shift-JIS) as '?', the
	 * padding taken off the end */
	size_t k = 0;
	for (size_t i = 0; i < n && k + 1 < size; ++i)
		out[k++] = in[i] == 0 ? ' ' : in[i] >= 0x20 && in[i] < 0x7F ? (char) in[i] : '?';
	while (k && out[k - 1] == ' ') --k;
	out[k] = 0;
}

static void fail(VmuCard* out, const char* why) {
	memset(out, 0, sizeof(*out));
	snprintf(out->why, sizeof(out->why), "%s", why);
}

void vmucard_read(const uint8_t* data, size_t len, VmuCard* out) {
	char why[80];
	if (len != VMU_CARD_BYTES) {
		snprintf(why, sizeof(why), "%zu bytes, not %d", len, VMU_CARD_BYTES);
		fail(out, why);
		return;
	}
	const uint8_t* root = data + ROOT_BLOCK * VMU_BLOCK;
	static const uint8_t magic[16] = { 0x55, 0x55, 0x55, 0x55, 0x55, 0x55, 0x55, 0x55,
	                                   0x55, 0x55, 0x55, 0x55, 0x55, 0x55, 0x55, 0x55 };
	if (memcmp(root, magic, 16)) {
		fail(out, "no VMU root block (not formatted)");
		return;
	}
	unsigned fat_at = u16(root + ROOT_FAT), fat_n = u16(root + ROOT_FAT + 2);
	unsigned dir_at = u16(root + ROOT_DIR), dir_n = u16(root + ROOT_DIR + 2);
	unsigned user = u16(root + ROOT_USER);
	if (fat_at != 254 || fat_n != 1 || dir_at != 253 || dir_n != 13 || user != 200) {
		snprintf(why, sizeof(why), "not a VMU's layout (FAT %u+%u, directory %u+%u, %u for saves)",
		         fat_at, fat_n, dir_at, dir_n, user);
		fail(out, why);
		return;
	}
	const uint8_t* fat = data + fat_at * VMU_BLOCK;

	memset(out, 0, sizeof(*out));
	for (unsigned b = 0; b < user; ++b)
		if (u16(fat + 2 * b) == FAT_FREE) ++out->free_blocks;

	bool used[256] = { 0 };
	for (unsigned blk = dir_at; blk > dir_at - dir_n; --blk)
		for (int e = 0; e < VMU_BLOCK / 32; ++e) {
			const uint8_t* ent = data + blk * VMU_BLOCK + e * 32;
			if (ent[ENT_TYPE] != 0x33 && ent[ENT_TYPE] != 0xCC) continue;
			if (out->count == VMU_MAX_FILES) {
				fail(out, "more files than a card holds");
				return;
			}
			VmuFile* f = &out->files[out->count++];
			text(f->name, sizeof(f->name), ent + ENT_NAME, 12);
			f->game = ent[ENT_TYPE] == 0xCC;
			f->copy_protected = ent[ENT_PROTECT] == 0xFF;
			f->first_block = u16(ent + ENT_FIRST);
			f->dir_block = (uint16_t) blk, f->dir_slot = (uint8_t) e;
			f->blocks = u16(ent + ENT_BLOCKS);
			unsigned header = u16(ent + ENT_HEADER);
			const uint8_t* w = ent + ENT_WHEN;
			if (w[2]) { /* (a month of 0: no date) */
				f->year = bcd(w[0]) * 100 + bcd(w[1]);
				f->month = bcd(w[2]), f->day = bcd(w[3]);
				f->hour = bcd(w[4]), f->minute = bcd(w[5]), f->second = bcd(w[6]);
			}
			/* its blocks, by the FAT's chain: as long as its entry says,
			 * on the save blocks, no block twice */
			unsigned b = f->first_block, n = 0, header_block = 0xFFFF, header_next = 0xFFFF;
			while (b < user) {
				if (used[b]) {
					snprintf(why, sizeof(why), "%s: block %u used twice", f->name, b);
					fail(out, why);
					return;
				}
				used[b] = true;
				if (n == header) header_block = b;
				if (n == header + 1) header_next = b;
				++n;
				unsigned next = u16(fat + 2 * b);
				if (next == FAT_END) break;
				b = next;
			}
			if (b >= user || n != f->blocks) {
				snprintf(why, sizeof(why), "%s: its blocks don't hold together", f->name);
				fail(out, why);
				return;
			}
			f->header_block = (uint16_t) header_block, f->header_next = (uint16_t) header_next;
			if (header_block != 0xFFFF) {
				text(f->title, sizeof(f->title), data + header_block * VMU_BLOCK, 16);
				text(f->desc, sizeof(f->desc), data + header_block * VMU_BLOCK + 16, 32);
			}
		}
	out->ok = true;
}

bool vmucard_empty(const VmuCard* card) {
	return card->ok && card->count == 0;
}

long long vmucard_newest(const VmuCard* card) {
	long long newest = 0;
	for (int i = 0; i < card->count; ++i) {
		const VmuFile* f = &card->files[i];
		long long t = ((((f->year * 100LL + f->month) * 100 + f->day) * 100 + f->hour) * 100 + f->minute) * 100 + f->second;
		if (t > newest) newest = t;
	}
	return newest;
}

bool vmucard_pro_id(const char* product, const char* date, char* out, size_t size) {
	/* (the Card Manager's corrections: a disc whose own number is wrong or
	 * shared with another release, known by its number and release date) */
	static const struct {
		const char *from, *date, *to;
	} fixes[] = {
		{ "T15117N", "20010423", "T15112D05" }, /* Alone in the Dark (PAL) */
		{ "MK51035", "20000120", "MK5103550" }, /* Crazy Taxi (PAL) */
		{ "T17714D50", "20001116", "T17719N" }, /* Donald Duck: Goin' Quackers (USA) */
		{ "MK51114", "20010920", "MK5111450" }, /* Floigan Bros. (PAL) */
		{ "T36802N", "19991220", "T36803D05" }, /* Legacy of Kain (PAL) */
		{ "MK51178", "20011129", "MK5117850" }, /* NBA 2K2 (PAL) */
		{ "T9706D50", "19991201", "T9705D50" }, /* NBA Showtime (PAL) */
		{ "T9504M", "20000407", "T9504N" },     /* Nightmare Creatures II (USA) */
		{ "T7005D", "20000711", "T7003D" },     /* Plasma Sword (PAL) */
		{ "MK51052", "20010306", "MK5105250" }, /* Skies of Arcadia (PAL) */
		{ "T13008N", "20010402", "T13011D50" }, /* Spider-Man (PAL) */
		{ "T0000M", "19990813", "T13701N" },    /* TNN Motorsports (USA) */
	};
	char id[VMU_ID_MAX + 1];
	size_t k = 0;
	while (*product == ' ') ++product;
	for (; *product && *product != ' '; ++product) {
		char c = *product;
		if (c >= 'a' && c <= 'z') c = (char) (c - 'a' + 'A');
		if (((c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9')) && k < VMU_ID_MAX) id[k++] = c;
	}
	id[k] = 0;
	for (size_t i = 0; date && *date && i < sizeof(fixes) / sizeof(fixes[0]); ++i)
		if (!strcmp(id, fixes[i].from) && !strncmp(date, fixes[i].date, 8)) snprintf(id, sizeof(id), "%s", fixes[i].to);
	if (!id[0] || strlen(id) + 1 > size) return false;
	memcpy(out, id, strlen(id) + 1);
	return true;
}

bool vmucard_icon(const uint8_t* data, size_t len, const VmuFile* f, uint32_t out[VMU_ICON * VMU_ICON]) {
	/* the header: the number of icons at 0x40, 16 colours at 0x60 (ARGB,
	 * 4 bits each), the first icon at 0x80 (4 bits a pixel, the left one
	 * in the high bits): 512 bytes, the last 128 in the save's next block
	 * (a save runs down the card: that's the one before, not after) */
	if (len != VMU_CARD_BYTES || f->header_block >= 256 || f->header_next >= 256) return false;
	const uint8_t *h = data + f->header_block * VMU_BLOCK, *rest = data + f->header_next * VMU_BLOCK;
	if (u16(h + 0x40) == 0) return false;
	uint32_t pal[16];
	for (int i = 0; i < 16; ++i) {
		unsigned c = u16(h + 0x60 + 2 * i);
		unsigned a = c >> 12 & 15, r = c >> 8 & 15, g = c >> 4 & 15, b = c & 15;
		pal[i] = (uint32_t) (r * 17) << 24 | (uint32_t) (g * 17) << 16 | (uint32_t) (b * 17) << 8 | a * 17;
	}
	for (int i = 0; i < VMU_ICON * VMU_ICON / 2; ++i) {
		uint8_t two = 0x80 + i < VMU_BLOCK ? h[0x80 + i] : rest[0x80 + i - VMU_BLOCK];
		out[2 * i] = pal[two >> 4];
		out[2 * i + 1] = pal[two & 15];
	}
	return true;
}

static void put16(uint8_t* p, unsigned v) {
	p[0] = (uint8_t) v, p[1] = (uint8_t) (v >> 8);
}

/* the file's directory entry on its card, if it's still what was read */
static const uint8_t* entry_of(const uint8_t* card, const VmuFile* f) {
	if (f->dir_block < 241 || f->dir_block > 253 || f->dir_slot >= VMU_BLOCK / 32) return NULL;
	const uint8_t* ent = card + f->dir_block * VMU_BLOCK + f->dir_slot * 32;
	if ((ent[ENT_TYPE] != 0x33 && ent[ENT_TYPE] != 0xCC) || u16(ent + ENT_FIRST) != f->first_block) return NULL;
	return ent;
}

int vmucard_copy(const uint8_t* src, const VmuFile* f, uint8_t* dst) {
	VmuCard* a = malloc(sizeof(VmuCard));
	VmuCard* b = malloc(sizeof(VmuCard));
	int r = VMUCARD_BAD;
	if (!a || !b) goto out;
	vmucard_read(src, VMU_CARD_BYTES, a);
	vmucard_read(dst, VMU_CARD_BYTES, b);
	const uint8_t* ent = entry_of(src, f);
	if (!a->ok || !b->ok || !ent) goto out;
	if (f->copy_protected) {
		r = VMUCARD_PROTECTED;
		goto out;
	}
	for (int i = 0; i < b->count; ++i)
		if (!strcmp(b->files[i].name, f->name)) {
			r = VMUCARD_SAME_NAME;
			goto out;
		}
	/* the first empty directory entry */
	uint8_t* slot = NULL;
	for (int blk = 253; blk > 240 && !slot; --blk)
		for (int e = 0; e < VMU_BLOCK / 32 && !slot; ++e) {
			uint8_t* d = dst + blk * VMU_BLOCK + e * 32;
			if (d[ENT_TYPE] != 0x33 && d[ENT_TYPE] != 0xCC) slot = d;
		}
	if (!slot) {
		r = VMUCARD_DIR_FULL;
		goto out;
	}
	/* the source's blocks in order, and as many free ones on dst from the top */
	const uint8_t* sfat = src + 254 * VMU_BLOCK;
	uint8_t* dfat = dst + 254 * VMU_BLOCK;
	unsigned from[200], to[200], n = 0;
	for (unsigned blk = f->first_block; blk < 200 && n < f->blocks; blk = u16(sfat + 2 * blk)) {
		from[n++] = blk;
		if (u16(sfat + 2 * blk) == FAT_END) break;
	}
	if (n != f->blocks) goto out;
	unsigned k = 0;
	if (f->game) {
		/* a VMU game runs from block 0, its blocks one after another, one to a card */
		for (int i = 0; i < b->count; ++i)
			if (b->files[i].game) {
				r = VMUCARD_GAME_FILE;
				goto out;
			}
		for (k = 0; k < n; ++k)
			if (u16(dfat + 2 * k) != FAT_FREE) {
				r = VMUCARD_NO_ROOM;
				goto out;
			}
		for (k = 0; k < n; ++k) to[k] = k;
	} else {
		for (int blk = 199; blk >= 0 && k < n; --blk)
			if (u16(dfat + 2 * blk) == FAT_FREE) to[k++] = (unsigned) blk;
		if (k < n) {
			r = VMUCARD_NO_ROOM;
			goto out;
		}
	}
	for (unsigned i = 0; i < n; ++i) {
		memcpy(dst + to[i] * VMU_BLOCK, src + from[i] * VMU_BLOCK, VMU_BLOCK);
		put16(dfat + 2 * to[i], i + 1 < n ? to[i + 1] : FAT_END);
	}
	memcpy(slot, ent, 32);
	put16(slot + ENT_FIRST, to[0]);
	r = VMUCARD_OK;
out:
	free(a);
	free(b);
	return r;
}

int vmucard_delete(uint8_t* card, const VmuFile* f) {
	uint8_t* ent = (uint8_t*) entry_of(card, f);
	if (!ent) return VMUCARD_BAD;
	if (f->game) return VMUCARD_GAME_FILE; /* (not yet: none of the owner's cards has one) */
	uint8_t* fat = card + 254 * VMU_BLOCK;
	unsigned blk = f->first_block, n = 0;
	while (blk < 200 && n++ < 200) {
		unsigned next = u16(fat + 2 * blk);
		put16(fat + 2 * blk, FAT_FREE);
		if (next == FAT_END) break;
		blk = next;
	}
	memset(ent, 0, 32);
	return VMUCARD_OK;
}

void vmucard_blank_like(const uint8_t* like, uint8_t* out) {
	memset(out, 0, VMU_CARD_BYTES);
	memcpy(out + 255 * VMU_BLOCK, like + 255 * VMU_BLOCK, VMU_BLOCK);
	uint8_t* fat = out + 254 * VMU_BLOCK;
	for (int b = 0; b < 200; ++b) put16(fat + 2 * b, FAT_FREE);
	memcpy(fat + 400, like + 254 * VMU_BLOCK + 400, VMU_BLOCK - 400); /* (200 to 255: the system's blocks) */
}
