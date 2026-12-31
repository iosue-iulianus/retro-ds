/* PlayStation discs (see disc.h): the first data track of a .cue, .chd
 * or .pbp, and the ISO 9660 file system on it as far as SYSTEM.CNF. And a
 * Dreamcast disc's header, from its .gdi or .chd. */
#include "disc.h"
#include "emu.h"

#include <ctype.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <zlib.h>

#include <libchdr/cdrom.h>
#include <libchdr/chd.h>

/* A disc as RetroDS reads it: its first track's sectors, from a .cue's
 * .bin, a .chd (MAME's compressed disc, through libchdr) or a .pbp (the
 * PSP's eboot: zlib blocks of 16 sectors). A sector's number counts from
 * the track's start (index 01), as an ISO 9660 block number does. */
typedef enum { DISC_CUE, DISC_CHD, DISC_PBP, DISC_GD } DiscKind;

/* A Dreamcast disc's tracks (DISC_GD): its files are on more than one, and
 * a sector's number counts from the disc's start */
#define GD_TRACKS_MAX 99
#define GD_AREA 45000 /* where the high-density area starts, the third track: the game's */
typedef struct {
	uint32_t lba;         /* its first sector on the disc */
	uint32_t frame;       /* and in the .chd */
	uint32_t frames;      /* a .chd's: how many it has */
	int sectorSize, data; /* data -1: sound */
	long offset;
	char* file;           /* a .gdi's: its own file */
} GdTrack;

#define PBP_BLOCK_SECTORS 16
#define PBP_BLOCK_BYTES (PBP_BLOCK_SECTORS * 2352)
#define PBP_BLOCKS_MAX 32256 /* (the PSAR's table: about 1 GB of sectors) */
#define NONE UINT32_MAX

typedef struct {
	DiscKind kind;
	int sectorSize; /* 2352 (raw), 2336 (mode 2 without sync) or 2048 */
	int dataOffset; /* where the 2048 bytes of user data start in one */
	FILE* f;        /* the .cue's track file, or the .pbp */
	/* .chd */
	chd_file* chd;
	uint8_t* hunk;
	uint32_t framesPerHunk, firstFrame, frames, hunkNum;
	/* .pbp */
	uint32_t* blockAt; /* each block's place in the file */
	uint16_t* blockSize;
	uint32_t blocks, blockNum;
	uint8_t *block, *packed;
	z_stream z;
	bool zOpen;
	/* a Dreamcast disc (from its .gdi, or its .chd) */
	GdTrack* gd;
	int gdN, gdOpen; /* gdOpen: the track whose file f is */
} Disc;

/* the word after `key` on a cue line, quoted or not */
static bool cue_value(const char* line, char* out, size_t n) {
	while (*line == ' ' || *line == '\t') ++line;
	if (*line == '"') {
		const char* end = strchr(line + 1, '"');
		if (!end) return false;
		snprintf(out, n, "%.*s", (int) (end - line - 1), line + 1);
	} else {
		size_t k = strcspn(line, " \t\r\n");
		snprintf(out, n, "%.*s", (int) k, line);
	}
	return out[0] != 0;
}

/* the .cue's first track: its file (a path beside the cue) opened */
static bool cue_open(Disc* d, const char* cuePath) {
	FILE* f = fopen(cuePath, "r");
	if (!f) return false;
	char line[1200], file[1024] = "";
	bool found = false;
	while (!found && fgets(line, sizeof line, f)) {
		const char* p = line + strspn(line, " \t");
		if (!strncasecmp(p, "FILE", 4) && (p[4] == ' ' || p[4] == '\t')) {
			if (!cue_value(p + 4, file, sizeof file)) file[0] = 0;
		} else if (!strncasecmp(p, "TRACK", 5) && file[0]) {
			char mode[32] = "";
			int num = 0;
			if (sscanf(p + 5, "%d %31s", &num, mode) != 2) continue;
			if (!strcasecmp(mode, "MODE2/2352")) d->sectorSize = 2352, d->dataOffset = 24;
			else if (!strcasecmp(mode, "MODE1/2352")) d->sectorSize = 2352, d->dataOffset = 16;
			else if (!strcasecmp(mode, "MODE2/2336")) d->sectorSize = 2336, d->dataOffset = 8;
			else if (!strcasecmp(mode, "MODE1/2048") || !strcasecmp(mode, "MODE2/2048")) d->sectorSize = 2048, d->dataOffset = 0;
			else continue; /* (an audio track first: not a game disc) */
			found = true;
		}
	}
	fclose(f);
	if (!found) return false;
	char path[1100];
	const char* slash = strrchr(cuePath, '/');
	if (file[0] == '/' || !slash) snprintf(path, sizeof path, "%s", file);
	else snprintf(path, sizeof path, "%.*s/%s", (int) (slash - cuePath), cuePath, file);
	d->f = fopen(path, "rb");
	return d->f != NULL;
}

/* the .chd's first track, from its track list (chdman's CHT2 lines, or
 * the older CHTR); its sectors sit in frames of 2448 bytes (the sector
 * and its subcode), packed into hunks */
static bool chd_disc(Disc* d) {
	const chd_header* h = chd_get_header(d->chd);
	if (!h->hunkbytes || h->hunkbytes % CD_FRAME_SIZE) return false;
	d->framesPerHunk = h->hunkbytes / CD_FRAME_SIZE;
	char meta[256] = "", type[32] = "", sub[32], pgType[32] = "", pgSub[32];
	int track = 0, frames = 0, pregap = 0, postgap = 0;
	uint32_t len = 0;
	if (chd_get_metadata(d->chd, CDROM_TRACK_METADATA2_TAG, 0, meta, sizeof meta - 1, &len, NULL, NULL) == CHDERR_NONE) {
		meta[len < sizeof meta ? len : sizeof meta - 1] = 0;
		if (sscanf(meta, "TRACK:%d TYPE:%31s SUBTYPE:%31s FRAMES:%d PREGAP:%d PGTYPE:%31s PGSUB:%31s POSTGAP:%d", &track,
		           type, sub, &frames, &pregap, pgType, pgSub, &postgap) < 5)
			return false;
	} else if (chd_get_metadata(d->chd, CDROM_TRACK_METADATA_TAG, 0, meta, sizeof meta - 1, &len, NULL, NULL) == CHDERR_NONE) {
		meta[len < sizeof meta ? len : sizeof meta - 1] = 0;
		if (sscanf(meta, "TRACK:%d TYPE:%31s SUBTYPE:%31s FRAMES:%d", &track, type, sub, &frames) != 4) return false;
	} else {
		return false; /* (not a CD) */
	}
	if (track != 1 || frames <= 0) return false;
	if (!strcmp(type, "MODE2_RAW")) d->sectorSize = 2352, d->dataOffset = 24;
	else if (!strcmp(type, "MODE1_RAW")) d->sectorSize = 2352, d->dataOffset = 16;
	else if (!strcmp(type, "MODE2") || !strcmp(type, "MODE2_FORM_MIX")) d->sectorSize = 2336, d->dataOffset = 8;
	else if (!strcmp(type, "MODE1") || !strcmp(type, "MODE2_FORM1")) d->sectorSize = 2048, d->dataOffset = 0;
	else return false; /* (an audio track first: not a game disc) */
	/* a pregap kept in the file ("V" in PGTYPE) comes before index 01 */
	if (pregap > 0 && pgType[0] == 'V') d->firstFrame = (uint32_t) pregap;
	d->frames = (uint32_t) frames;
	d->hunk = malloc(h->hunkbytes);
	d->hunkNum = NONE;
	return d->hunk != NULL;
}

/* every .chd opened goes through here, counted (disc_chd_opens): a real
 * disc's takes the Duo about 6 ms, its table of blocks unpacked (#192) */
static int chdOpens;
static chd_file* chd_opened(const char* path) {
	chd_file* chd = NULL;
	__atomic_add_fetch(&chdOpens, 1, __ATOMIC_RELAXED);
	return chd_open(path, CHD_OPEN_READ, NULL, &chd) == CHDERR_NONE ? chd : NULL;
}

int disc_chd_opens(void) {
	return __atomic_load_n(&chdOpens, __ATOMIC_RELAXED);
}

static uint32_t le32(const uint8_t* p);

/* the .pbp's first disc (a PSTITLEIMG holds up to five: the first, as a
 * .cue's first track): its PSISOIMG's table of blocks. Encrypted ones
 * (the PlayStation Store's own) can't be read, as SwanStation can't. */
static bool pbp_open(Disc* d, const char* path) {
	uint8_t b[40];
	if (!(d->f = fopen(path, "rb")) || fread(b, 1, 40, d->f) != 40 || memcmp(b, "\0PBP", 4)) return false;
	long psar = (long) le32(b + 36), iso = psar;
	if (fseek(d->f, psar, SEEK_SET) || fread(b, 1, 16, d->f) != 16) return false;
	if (!memcmp(b, "PSTITLEIMG000000", 16)) {
		if (fseek(d->f, psar + 0x200, SEEK_SET) || fread(b, 1, 4, d->f) != 4) return false;
		if (!memcmp(b, "\0PGD", 4) || !le32(b)) return false;
		iso = psar + (long) le32(b);
	}
	if (fseek(d->f, iso, SEEK_SET) || fread(b, 1, 12, d->f) != 12 || memcmp(b, "PSISOIMG0000", 12)) return false;
	if (fseek(d->f, iso + 0x400, SEEK_SET) || fread(b, 1, 4, d->f) != 4 || !memcmp(b, "\0PGD", 4)) return false;
	if (fseek(d->f, iso + 0xBFC, SEEK_SET) || fread(b, 1, 4, d->f) != 4) return false;
	long data = iso + (long) le32(b);
	d->blockAt = malloc(PBP_BLOCKS_MAX * sizeof *d->blockAt);
	d->blockSize = malloc(PBP_BLOCKS_MAX * sizeof *d->blockSize);
	d->block = malloc(PBP_BLOCK_BYTES);
	d->packed = malloc(PBP_BLOCK_BYTES);
	if (!d->blockAt || !d->blockSize || !d->block || !d->packed || fseek(d->f, iso + 0x4000, SEEK_SET)) return false;
	/* each entry: its place from the data's start, its size, 26 bytes more;
	 * the table ends at the first empty one */
	uint8_t e[32];
	while (d->blocks < PBP_BLOCKS_MAX && fread(e, 1, 32, d->f) == 32) {
		uint16_t size = (uint16_t) (e[4] | e[5] << 8);
		if (!size || size > PBP_BLOCK_BYTES) break;
		d->blockAt[d->blocks] = (uint32_t) (data + le32(e));
		d->blockSize[d->blocks++] = size;
	}
	if (!d->blocks || inflateInit2(&d->z, -MAX_WBITS) != Z_OK) return false;
	d->zOpen = true;
	d->sectorSize = 2352, d->dataOffset = 24; /* (raw mode 2 sectors, as SwanStation reads them) */
	d->blockNum = NONE;
	return true;
}

static void disc_close(Disc* d) {
	if (!d) return;
	if (d->f) fclose(d->f);
	if (d->chd) chd_close(d->chd);
	if (d->zOpen) inflateEnd(&d->z);
	free(d->hunk);
	free(d->blockAt);
	free(d->blockSize);
	free(d->block);
	free(d->packed);
	for (int i = 0; i < d->gdN; ++i) free(d->gd[i].file);
	free(d->gd);
	free(d);
}

/* a disc by its file's extension: .cue, .chd or .pbp; NULL if it can't be read */
static Disc* disc_open(const char* path) {
	const char* slash = strrchr(path, '/');
	const char* dot = strrchr(slash ? slash : path, '.');
	Disc* d = calloc(1, sizeof *d);
	if (!d || !dot) {
		free(d);
		return NULL;
	}
	bool ok = false;
	if (!strcasecmp(dot, ".chd")) d->kind = DISC_CHD, ok = (d->chd = chd_opened(path)) && chd_disc(d);
	else if (!strcasecmp(dot, ".pbp")) d->kind = DISC_PBP, ok = pbp_open(d, path);
	else d->kind = DISC_CUE, ok = cue_open(d, path);
	if (!ok) {
		disc_close(d);
		return NULL;
	}
	return d;
}

static bool chd_sector(Disc* d, uint32_t frame, int data, uint8_t out[2048]) {
	uint32_t hunk = frame / d->framesPerHunk;
	if (hunk != d->hunkNum) {
		d->hunkNum = NONE;
		if (chd_read(d->chd, hunk, d->hunk) != CHDERR_NONE) return false;
		d->hunkNum = hunk;
	}
	memcpy(out, d->hunk + (frame % d->framesPerHunk) * CD_FRAME_SIZE + data, 2048);
	return true;
}

static bool gd_sector(Disc* d, uint32_t lba, uint8_t out[2048]) {
	int k = d->gdN - 1;
	while (k >= 0 && d->gd[k].lba > lba) --k;
	if (k < 0 || d->gd[k].data < 0) return false;
	const GdTrack* t = &d->gd[k];
	if (d->chd) return lba - t->lba < t->frames && chd_sector(d, t->frame + lba - t->lba, t->data, out);
	if (d->gdOpen != k) {
		if (d->f) fclose(d->f);
		d->f = fopen(t->file, "rb"), d->gdOpen = k;
	}
	return d->f && !fseek(d->f, t->offset + (long) (lba - t->lba) * t->sectorSize + t->data, SEEK_SET) && fread(out, 1, 2048, d->f) == 2048;
}

static bool read_sector(Disc* d, uint32_t lba, uint8_t out[2048]) {
	if (d->kind == DISC_GD) return gd_sector(d, lba, out);
	if (d->kind == DISC_CHD) {
		if (lba >= d->frames) return false;
		return chd_sector(d, d->firstFrame + lba, d->dataOffset, out);
	}
	if (d->kind == DISC_PBP) {
		uint32_t blk = lba / PBP_BLOCK_SECTORS;
		if (blk >= d->blocks) return false;
		if (blk != d->blockNum) {
			d->blockNum = NONE;
			uint16_t size = d->blockSize[blk];
			bool raw = size == PBP_BLOCK_BYTES; /* (stored as it is) */
			if (fseek(d->f, (long) d->blockAt[blk], SEEK_SET) || fread(raw ? d->block : d->packed, 1, size, d->f) != size)
				return false;
			if (!raw) {
				d->z.next_in = d->packed, d->z.avail_in = size;
				d->z.next_out = d->block, d->z.avail_out = PBP_BLOCK_BYTES;
				/* (the last block of a disc can come out short) */
				if (inflateReset(&d->z) != Z_OK || inflate(&d->z, Z_FINISH) != Z_STREAM_END) return false;
			}
			d->blockNum = blk;
		}
		memcpy(out, d->block + (lba % PBP_BLOCK_SECTORS) * 2352 + d->dataOffset, 2048);
		return true;
	}
	if (fseek(d->f, (long) lba * d->sectorSize + d->dataOffset, SEEK_SET)) return false;
	return fread(out, 1, 2048, d->f) == 2048;
}

static uint32_t le32(const uint8_t* p) {
	return (uint32_t) p[0] | (uint32_t) p[1] << 8 | (uint32_t) p[2] << 16 | (uint32_t) p[3] << 24;
}

/* SYSTEM.CNF from the root directory, as text (up to n - 1 bytes) */
static bool read_system_cnf(Disc* d, const uint8_t pvd[2048], char* out, size_t n) {
	const uint8_t* root = pvd + 156;
	uint32_t lba = le32(root + 2), size = le32(root + 10);
	uint8_t sec[2048];
	for (uint32_t done = 0; done < size && done < 64 * 2048; done += 2048) {
		if (!read_sector(d, lba + done / 2048, sec)) return false;
		for (int at = 0; at < 2048;) {
			int len = sec[at];
			if (len < 33 || at + len > 2048) break; /* (the rest of this sector is empty; or a record too short to be one) */
			int nameN = sec[at + 32];
			const char* name = (const char*) sec + at + 33;
			if (nameN >= 10 && 33 + nameN <= len && !strncasecmp(name, "SYSTEM.CNF", 10) && (nameN == 10 || name[10] == ';')) {
				uint32_t flba = le32(sec + at + 2), fsize = le32(sec + at + 10);
				uint8_t data[2048];
				if (!fsize || !read_sector(d, flba, data)) return false;
				size_t k = fsize < 2048 ? fsize : 2048;
				if (k > n - 1) k = n - 1;
				memcpy(out, data, k);
				out[k] = 0;
				return true;
			}
			at += len;
		}
	}
	return false;
}

/* "BOOT = cdrom:\SLUS_000.67;1" -> "SLUS-00067" */
static bool serial_from_cnf(const char* cnf, char* out, size_t n) {
	const char* p = cnf;
	while ((p = strstr(p, "BOOT"))) {
		const char* q = p + 4;
		if (*q == '2') ++q; /* (BOOT2: a PS2 disc) */
		while (*q == ' ' || *q == '\t') ++q;
		if (*q != '=') {
			p = q;
			continue;
		}
		++q;
		size_t lineN = strcspn(q, "\r\n");
		char line[256];
		snprintf(line, sizeof line, "%.*s", (int) (lineN < 255 ? lineN : 255), q);
		char* name = line;
		for (char* c = line; *c; ++c) {
			if (*c == '\\' || *c == ':' || *c == '/') name = c + 1;
		}
		name[strcspn(name, "; \t")] = 0;
		size_t o = 0;
		for (const char* c = name; *c && o + 1 < n; ++c) {
			if (*c == '.') continue;
			out[o++] = *c == '_' ? '-' : (char) toupper((unsigned char) *c);
		}
		out[o] = 0;
		/* (a serial is letters, a hyphen and digits: anything else, say
		 * PSX.EXE, isn't one) */
		return o >= 6 && strchr(out, '-') && strcmp(out, "PSXEXE");
	}
	return false;
}

/* a line of a .gdi: track, start, type, sector size, file (in quotes when it
 * has spaces), offset. The file's path in file; the track's number, 0 for
 * any other line */
static int gdi_line(const char* gdiPath, const char* line, GdTrack* t, char* file, size_t n) {
	int track = 0, type = 0, at = 0;
	long lba = 0, size = 0;
	if (sscanf(line, "%d %ld %d %ld %n", &track, &lba, &type, &size, &at) < 4 || !at || track < 1 || lba < 0) return 0;
	if (size != 2352 && size != 2048) return 0;
	char name[1024];
	const char* p = line + at;
	size_t k = 0;
	if (*p == '"') {
		for (++p; *p && *p != '"' && k + 1 < sizeof name; ++p) name[k++] = *p;
		if (*p == '"') ++p;
	} else {
		for (; *p && *p != ' ' && *p != '\t' && *p != '\r' && *p != '\n' && k + 1 < sizeof name; ++p) name[k++] = *p;
	}
	name[k] = 0;
	if (!name[0]) return 0;
	const char* slash = strrchr(gdiPath, '/');
	snprintf(file, n, "%.*s%s", slash ? (int) (slash - gdiPath + 1) : 0, gdiPath, name);
	*t = (GdTrack) { .lba = (uint32_t) lba, .sectorSize = (int) size, .data = !(type & 4) ? -1 : size == 2352 ? 16 : 0, .offset = strtol(p, NULL, 10) };
	return track;
}

/* A Dreamcast disc as a .gdi (a list of its tracks' files): the first sector
 * of its third track, the first of the high-density area, where the game's
 * header is (IP.BIN: "SEGA SEGAKATANA", the disc's number of its set at
 * 0x2B, the product number at 0x40). */
static bool gdi_header(const char* gdiPath, uint8_t head[256]) {
	FILE* f = fopen(gdiPath, "r");
	if (!f) return false;
	char line[1200], path[2300];
	GdTrack t;
	bool found = false;
	while (!found && fgets(line, sizeof line, f)) found = gdi_line(gdiPath, line, &t, path, sizeof path) == 3;
	fclose(f);
	FILE* in = found ? fopen(path, "rb") : NULL;
	if (!in) return false;
	bool ok = !fseek(in, t.offset + (t.sectorSize == 2352 ? 16 : 0), SEEK_SET) && fread(head, 1, 256, in) == 256 && !memcmp(head, "SEGA SEGAKATANA", 15);
	fclose(in);
	return ok;
}

/* A GD-ROM's track `index` (from 0) in a .chd's track list: chdman's CHGD
 * lines, CHGT in its oldest (a CD's are CHT2 or CHTR: disc_open's) */
static bool chd_gd_track(chd_file* chd, int index, char type[32], int* frames, int* pregapAll, int* pregapKept) {
	char meta[256] = "", sub[32], pgType[32] = "", pgSub[32];
	int track = 0, pad = 0, pregap = 0, postgap = 0;
	uint32_t len = 0;
	if (chd_get_metadata(chd, GDROM_TRACK_METADATA_TAG, (uint32_t) index, meta, sizeof meta - 1, &len, NULL, NULL) != CHDERR_NONE &&
	    chd_get_metadata(chd, GDROM_OLD_METADATA_TAG, (uint32_t) index, meta, sizeof meta - 1, &len, NULL, NULL) != CHDERR_NONE)
		return false;
	meta[len < sizeof meta ? len : sizeof meta - 1] = 0;
	*frames = 0;
	if (sscanf(meta, "TRACK:%d TYPE:%31s SUBTYPE:%31s FRAMES:%d PAD:%d PREGAP:%d PGTYPE:%31s PGSUB:%31s POSTGAP:%d", &track, type, sub,
	           frames, &pad, &pregap, pgType, pgSub, &postgap) < 4)
		return false;
	/* (a pregap kept in the file, "V" in PGTYPE, comes before index 01) */
	*pregapAll = pregap;
	*pregapKept = pregap > 0 && pgType[0] == 'V' ? pregap : 0;
	return track == index + 1 && *frames > 0;
}

bool disc_is_gdrom(const char* path) {
	const char* dot = strrchr(path, '.');
	chd_file* chd = dot && !strcasecmp(dot, ".chd") ? chd_opened(path) : NULL;
	if (!chd) return false;
	char type[32];
	int frames, pregap, kept;
	bool gd = chd_gd_track(chd, 0, type, &frames, &pregap, &kept);
	chd_close(chd);
	return gd;
}

/* The same header from a .chd of a GD-ROM: its third track's first sector.
 * A track's frames follow the one before's, each track rounded up to 4
 * frames (as chdman stores them, and Flycast reads them); FRAMES counts
 * the padding up to the next track, which is in the file too. */
static bool chd_gd_header(chd_file* chd, uint8_t head[256]) {
	const chd_header* h = chd_get_header(chd);
	char type[32] = "";
	uint32_t at = 0;
	bool ok = h->hunkbytes && h->hunkbytes % CD_FRAME_SIZE == 0;
	for (int i = 0; ok && i < 3; ++i) {
		int frames = 0, pregap = 0, kept = 0;
		ok = chd_gd_track(chd, i, type, &frames, &pregap, &kept);
		if (i < 2) at += ((uint32_t) frames + CD_TRACK_PADDING - 1) / CD_TRACK_PADDING * CD_TRACK_PADDING;
		else at += (uint32_t) kept;
	}
	int data = !strcmp(type, "MODE1_RAW") ? 16 : !strcmp(type, "MODE1") ? 0 : -1;
	uint8_t* hunk = ok && data >= 0 ? malloc(h->hunkbytes) : NULL;
	ok = false;
	if (hunk) {
		uint32_t perHunk = h->hunkbytes / CD_FRAME_SIZE;
		if (chd_read(chd, at / perHunk, hunk) == CHDERR_NONE) {
			memcpy(head, hunk + (at % perHunk) * CD_FRAME_SIZE + data, 256);
			ok = !memcmp(head, "SEGA SEGAKATANA", 15);
		}
		free(hunk);
	}
	return ok;
}

static bool is_gdi(const char* path) {
	const char* dot = strrchr(path, '.');
	return dot && !strcasecmp(dot, ".gdi");
}

/* a Dreamcast disc's header, from its .gdi or its .chd (false for any other disc) */
static bool dc_header(const char* discPath, uint8_t head[256]) {
	if (is_gdi(discPath)) return gdi_header(discPath, head);
	chd_file* chd = chd_opened(discPath);
	if (!chd) return false;
	bool ok = chd_gd_header(chd, head);
	chd_close(chd);
	return ok;
}

/* the product number, without its spaces ("MK-51117"); a disc with none: its header's checksum */
static void dc_product(const uint8_t head[256], char code[16]) {
	size_t k = 0;
	for (int i = 0; i < 10; ++i) {
		char c = (char) head[0x40 + i];
		if ((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '-') code[k++] = c;
	}
	code[k] = 0;
	if (!k) snprintf(code, 16, "%08X", emu_crc32(0, head, 256));
}

/* which disc of how many: "GD-ROM2/2" at 0x25 */
static int dc_disc(const uint8_t head[256], int* of) {
	bool set = head[0x2B] >= '1' && head[0x2B] <= '9' && head[0x2C] == '/';
	int disc = set ? head[0x2B] - '0' : 1;
	*of = set && head[0x2D] >= '1' && head[0x2D] <= '9' ? head[0x2D] - '0' : 1;
	if (*of < disc) *of = disc;
	return disc;
}

/* The game's code: "MK-51117"; a later disc of a set gets its number after
 * it ("MK-51052-2") */
static void dc_code(const uint8_t head[256], char* out, size_t n) {
	char code[16];
	int of, disc = dc_disc(head, &of);
	dc_product(head, code);
	if (disc > 1) snprintf(out, n, "%.10s-%d", code, disc);
	else snprintf(out, n, "%s", code);
}

bool disc_dc_set(const char* discPath, char product[16], int* disc, int* of) {
	uint8_t head[256];
	if (!dc_header(discPath, head)) return false;
	dc_product(head, product);
	*disc = dc_disc(head, of);
	return true;
}

bool disc_dc_card(const char* discPath, char* out, size_t n) {
	uint8_t head[256];
	if (!dc_header(discPath, head)) return false;
	/* (Flycast's gameId: the ten letters as they are, the spaces after them
	 * left out; getVmuPath puts a _ for what a file name can't have) */
	char id[11];
	snprintf(id, sizeof id, "%.10s", (const char*) head + 0x40);
	for (size_t k = strlen(id); k && isspace((unsigned char) id[k - 1]);) id[--k] = 0;
	for (char* c = id; *c; ++c)
		if (strchr(" /\\:*?|<>", *c)) *c = '_';
	if (!id[0]) return false;
	snprintf(out, n, "%s.A1.bin", id);
	return true;
}

bool disc_dc_date(const char* discPath, char date[9]) {
	uint8_t head[256];
	date[0] = 0;
	if (!dc_header(discPath, head)) return false; /* (a PlayStation disc has no such header) */
	for (int i = 0; i < 8; ++i) {
		if (head[0x50 + i] < '0' || head[0x50 + i] > '9') return false;
		date[i] = (char) head[0x50 + i];
	}
	date[8] = 0;
	return true;
}

bool disc_code(const char* discPath, char* out, size_t n) {
	bool dreamcast;
	return disc_code_system(discPath, out, n, &dreamcast);
}

bool disc_code_system(const char* discPath, char* out, size_t n, bool* dreamcast) {
	uint8_t head[256];
	*dreamcast = is_gdi(discPath);
	if (*dreamcast) {
		if (!gdi_header(discPath, head)) return false;
		dc_code(head, out, n);
		return true;
	}
	const char* dot = strrchr(discPath, '.');
	Disc* d;
	if (dot && !strcasecmp(dot, ".chd")) {
		/* (a GD-ROM's: a Dreamcast disc; any other is read as a PlayStation's.
		 * The file is opened once for both, #192) */
		chd_file* chd = chd_opened(discPath);
		if (!chd) return false;
		char type[32];
		int frames, pregap, kept;
		if (chd_gd_track(chd, 0, type, &frames, &pregap, &kept)) {
			*dreamcast = true;
			bool ok = chd_gd_header(chd, head);
			chd_close(chd);
			if (ok) dc_code(head, out, n);
			return ok;
		}
		d = calloc(1, sizeof *d);
		if (!d) {
			chd_close(chd);
			return false;
		}
		d->kind = DISC_CHD, d->chd = chd;
		if (!chd_disc(d)) {
			disc_close(d);
			return false;
		}
	} else {
		d = disc_open(discPath);
	}
	if (!d) return false;
	uint8_t pvd[2048];
	bool ok = read_sector(d, 16, pvd) && pvd[0] == 1 && !memcmp(pvd + 1, "CD001", 5);
	if (ok) {
		char cnf[2048];
		if (!read_system_cnf(d, pvd, cnf, sizeof cnf) || !serial_from_cnf(cnf, out, n))
			snprintf(out, n, "%08X", emu_crc32(0, pvd, sizeof pvd));
	}
	disc_close(d);
	return ok;
}

/* A Dreamcast disc opened for its files: all its tracks. A .chd's are placed
 * as Flycast places them: one after another, each track's pregap before it,
 * the third at the high-density area's start (the padding up to it counts
 * in the second's frames). */
static Disc* gd_open(const char* path) {
	Disc* d = calloc(1, sizeof *d);
	if (!d || !(d->gd = calloc(GD_TRACKS_MAX, sizeof *d->gd))) {
		free(d);
		return NULL;
	}
	d->kind = DISC_GD, d->gdOpen = -1, d->hunkNum = NONE;
	if (is_gdi(path)) {
		FILE* f = fopen(path, "r");
		char line[1200], file[2300];
		while (f && d->gdN < GD_TRACKS_MAX && fgets(line, sizeof line, f)) {
			GdTrack* t = &d->gd[d->gdN];
			if (gdi_line(path, line, t, file, sizeof file) != d->gdN + 1) continue;
			if (!(t->file = strdup(file))) break;
			++d->gdN;
		}
		if (f) fclose(f);
	} else if ((d->chd = chd_opened(path))) {
		const chd_header* h = chd_get_header(d->chd);
		uint32_t lba = 0, at = 0;
		char type[32];
		int frames, pregap, kept;
		if (h->hunkbytes && h->hunkbytes % CD_FRAME_SIZE == 0) d->framesPerHunk = h->hunkbytes / CD_FRAME_SIZE, d->hunk = malloc(h->hunkbytes);
		while (d->hunk && d->gdN < GD_TRACKS_MAX && chd_gd_track(d->chd, d->gdN, type, &frames, &pregap, &kept)) {
			if (kept > frames) break;
			lba += (uint32_t) pregap;
			d->gd[d->gdN++] = (GdTrack) { .lba = lba, .frame = at + (uint32_t) kept, .frames = (uint32_t) (frames - kept),
			                              .data = !strcmp(type, "MODE1_RAW") ? 16 : !strcmp(type, "MODE1") ? 0 : -1 };
			lba += (uint32_t) (frames - kept);
			at += ((uint32_t) frames + CD_TRACK_PADDING - 1) / CD_TRACK_PADDING * CD_TRACK_PADDING;
		}
	}
	if (d->gdN < 3) {
		disc_close(d);
		return NULL;
	}
	return d;
}

/* the directory entry `name` (no version) in the directory at lba, size */
static bool find_entry(Disc* d, uint32_t lba, uint32_t size, const char* name, size_t nameN, uint32_t* outLba,
                       uint32_t* outSize, bool* dir) {
	uint8_t sec[2048];
	for (uint32_t done = 0; done < size && done < 256 * 2048; done += 2048) {
		if (!read_sector(d, lba + done / 2048, sec)) return false;
		for (int at = 0; at < 2048;) {
			int len = sec[at];
			if (len < 33 || at + len > 2048) break; /* (empty, or too short to be a record) */
			int n = sec[at + 32];
			const char* e = (const char*) sec + at + 33;
			int k = 0;
			while (k < n && e[k] != ';') ++k;
			if (33 + n <= len && (size_t) k == nameN && !strncasecmp(e, name, nameN)) {
				*outLba = le32(sec + at + 2), *outSize = le32(sec + at + 10), *dir = sec[at + 25] & 2;
				return true;
			}
			at += len;
		}
	}
	return false;
}

/* a file by its path on the disc (directories split by sep, any case, no version) */
static bool find_path(Disc* d, const uint8_t pvd[2048], const char* path, char sep, uint32_t* lba,
                      uint32_t* size) {
	*lba = le32(pvd + 156 + 2), *size = le32(pvd + 156 + 10);
	bool dir = true;
	for (const char* p = path; *p;) {
		while (*p == sep) ++p;
		size_t k = strcspn(p, (char[]) { sep, 0 });
		if (!k) break;
		if (!dir || !find_entry(d, *lba, *size, p, k, lba, size, &dir)) return false;
		p += k;
	}
	return !dir;
}

uint8_t* disc_read_file(const char* discPath, const char* path, size_t* n) {
	*n = 0;
	Disc* d = is_gdi(discPath) ? NULL : disc_open(discPath);
	uint32_t area = 0;
	if (!d && (d = gd_open(discPath))) area = GD_AREA;
	if (!d) return NULL;
	uint8_t pvd[2048], *out = NULL;
	uint32_t lba, size;
	if (read_sector(d, area + 16, pvd) && pvd[0] == 1 && !memcmp(pvd + 1, "CD001", 5) &&
	    find_path(d, pvd, path, '/', &lba, &size) && size && size <= 8u * 1024 * 1024 && (out = malloc(size))) {
		for (uint32_t done = 0; done < size; done += 2048) {
			uint8_t sec[2048];
			if (!read_sector(d, lba + done / 2048, sec)) {
				free(out);
				out = NULL;
				break;
			}
			memcpy(out + done, sec, size - done < 2048 ? size - done : 2048);
		}
		if (out) *n = size;
	}
	disc_close(d);
	return out;
}

uint8_t* disc_read_part(const char* discPath, const char* path, uint32_t from, uint32_t want) {
	Disc* d = is_gdi(discPath) ? NULL : disc_open(discPath);
	uint32_t area = 0;
	if (!d && (d = gd_open(discPath))) area = GD_AREA;
	if (!d) return NULL;
	uint8_t sec[2048], *out = NULL;
	uint32_t lba, size;
	if (want && want <= 8u * 1024 * 1024 && read_sector(d, area + 16, sec) && sec[0] == 1 && !memcmp(sec + 1, "CD001", 5) &&
	    find_path(d, sec, path, '/', &lba, &size) && from <= size && want <= size - from && (out = malloc(want))) {
		for (uint32_t done = 0; done < want;) {
			const uint32_t at = from + done, in = at % 2048, k = want - done < 2048 - in ? want - done : 2048 - in;
			if (!read_sector(d, lba + at / 2048, sec)) {
				free(out);
				out = NULL;
				break;
			}
			memcpy(out + done, sec + in, k);
			done += k;
		}
	}
	disc_close(d);
	return out;
}

/* SYSTEM.CNF's boot line as rcheevos reads it (rhash/hash_disc.c,
 * rc_hash_find_playstation_executable): a line starting "BOOT", "=",
 * "cdrom:" dropped, then the path up to a space or ";". */
static bool boot_path_from_cnf(const char* cnf, char* out, size_t n) {
	for (const char* p = cnf; *p; ++p) {
		if (!strncmp(p, "BOOT", 4)) {
			p += 4;
			while (isspace((unsigned char) *p)) ++p;
			if (*p == '=') {
				++p;
				while (isspace((unsigned char) *p)) ++p;
				if (!strncmp(p, "cdrom:", 6)) p += 6;
				while (*p == '\\') ++p;
				size_t k = 0;
				while (p[k] && !isspace((unsigned char) p[k]) && p[k] != ';') ++k;
				if (k >= n) k = n - 1;
				memcpy(out, p, k);
				out[k] = 0;
				return k > 0;
			}
		}
		while (*p && *p != '\n') ++p;
		if (!*p) break;
	}
	return false;
}

/* size bytes from the sector at lba, malloc'd: up to 64 MB, as rcheevos
 * hashes; cut short (*n) where the track ends, as it does too. NULL if the
 * first can't be read. */
static uint8_t* read_program(Disc* d, uint32_t lba, uint32_t size, size_t* n) {
	if (size > 64u * 1024 * 1024) size = 64u * 1024 * 1024;
	uint8_t sec[2048], *out = size ? malloc(size) : NULL;
	uint32_t done = 0;
	while (out && done < size && read_sector(d, lba + done / 2048, sec)) {
		uint32_t k = size - done < 2048 ? size - done : 2048;
		memcpy(out + done, sec, k);
		done += k;
	}
	if (!done) {
		free(out);
		return NULL;
	}
	*n = done;
	return out;
}

uint8_t* disc_dc_boot_program(const char* discPath, uint8_t head[256], size_t* n) {
	*n = 0;
	Disc* d = gd_open(discPath);
	if (!d) return NULL;
	uint8_t sec[2048], pvd[2048], *out = NULL;
	uint32_t area = d->gd[2].lba, lba, size;
	if (read_sector(d, area, sec) && !memcmp(sec, "SEGA SEGAKATANA ", 16) && read_sector(d, area + 16, pvd)) {
		memcpy(head, sec, 256);
		/* (its name: up to 16 letters at 0x60, spaces after them) */
		char name[17];
		snprintf(name, sizeof name, "%.16s", (const char*) head + 0x60);
		name[strcspn(name, " \t\r\n\v\f")] = 0;
		if (name[0] && find_path(d, pvd, name, '\\', &lba, &size)) out = read_program(d, lba, size, n);
	}
	disc_close(d);
	return out;
}

uint8_t* disc_boot_program(const char* discPath, char* name, size_t nameN, size_t* n) {
	*n = 0;
	name[0] = 0;
	Disc* d = disc_open(discPath);
	if (!d) return NULL;
	uint8_t pvd[2048], sec[2048], *out = NULL;
	uint32_t lba = 0, size = 0;
	bool found = false;
	if (read_sector(d, 16, pvd) && pvd[0] == 1 && !memcmp(pvd + 1, "CD001", 5)) {
		/* SYSTEM.CNF's first sector as text, whatever its size says (as rcheevos) */
		uint32_t cnf, cnfSize;
		char text[2048];
		if (find_path(d, pvd, "SYSTEM.CNF", '\\', &cnf, &cnfSize) && read_sector(d, cnf, sec)) {
			memcpy(text, sec, 2047);
			text[2047] = 0;
			found = boot_path_from_cnf(text, name, nameN) && find_path(d, pvd, name, '\\', &lba, &size);
		}
		if (!found) {
			snprintf(name, nameN, "PSX.EXE");
			found = find_path(d, pvd, name, '\\', &lba, &size);
		}
	}
	if (found && read_sector(d, lba, sec)) {
		/* a PS-X EXE header gives the program's size without its 2048 bytes */
		if (!memcmp(sec, "PS-X EXE", 7)) size = le32(sec + 28) + 2048;
		out = read_program(d, lba, size, n);
	}
	if (!out) name[0] = 0;
	disc_close(d);
	return out;
}
