/* Resident Evil Code: Veronica's page (recv_page.h). What is read where:
 * the boxes, the pieces they're made of, the items' table, the map's colors
 * and how its floors lie together: the game's program (1ST_READ.BIN); the
 * status screen's art: ITEM.AFS, file 145; the letters: SYSTEM.AFS, file 1;
 * the items' names: SYSMES.ALD; the floors: MRY.AFS. */
#include "recv_page.h"
#include "disc.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#define PROGRAM 0x8C010000u
#define PROGRAM_SIZE 3915142u
#define PROGRAM_CRC 0xB0252D7Cu /* USA, both discs */
/* where the program keeps them */
#define BOXES 0x8C16EAD4u       /* the status screen's boxes: lists of placed pieces */
#define PIECES 0x8C16EA78u      /* each list's pieces: where in the art */
#define ITEMS 0x8C13C038u       /* an item: how many it holds, its fits, what it is */
#define FITS 0x8C13BD04u
#define MAP_COLORS 0x8C13D654u
#define MAP_GROUND 0x8C13D854u
#define MAP_ITEMS 0x8C13D860u   /* 22 items the map asks after, and each one's mark */
#define MAP_LINKS_1 0x8C13D88Cu
#define MAP_LINKS_2 0x8C13D92Eu
#define WIDTHS 0x8C13DE2Cu      /* the letters' */

enum { BOX_EQUIPMENT = 2, BOX_STANDARD = 3, BOX_LIST = 4, BOX_TEXT = 5, BOX_COMMAND = 6 };
enum { IS_WEAPON = 0x1, IS_WIDE = 0x100, HAS_NUMBER = 0x800, HAS_PERCENT = 0x1000, HAS_COUNT = 0x3800 };
#define KIND_ENDLESS 0x08
#define CELL_W 68
#define CELL_H 48
#define N_SHEETS 5
#define FLOORS 6                /* of a map, in the archive */
#define MAPS 11
#define FIRST_FLOOR 5           /* the archive's files before the floors */

typedef struct {
	int w, h;
	uint32_t* px;               /* 0xAABBGGRR */
} Pic;

typedef struct {
	uint8_t* p;
	size_t n;
} Bytes;

struct RecvArt {
	Bytes program, floors, names;
	Pic sheet[N_SHEETS];
	Pic digits;                 /* the first sheet in the counts' color */
	Pic letters;
	Pic marks;                  /* the map's own small pictures */
};

static uint32_t u32(const uint8_t* p) { return (uint32_t) (p[0] | p[1] << 8 | p[2] << 16) | (uint32_t) p[3] << 24; }
static uint16_t u16(const uint8_t* p) { return (uint16_t) (p[0] | p[1] << 8); }
static int s16(const uint8_t* p) { return (int16_t) u16(p); }
static float f32(const uint8_t* p) {
	const uint32_t v = u32(p);
	float f;
	memcpy(&f, &v, 4);
	return f;
}

/* `n` bytes of the program at `addr`; zeros where it has none */
static const uint8_t* at(const RecvArt* a, uint32_t addr, size_t n) {
	static const uint8_t none[64];
	return addr >= PROGRAM && addr - PROGRAM + n <= a->program.n ? a->program.p + (addr - PROGRAM) : none;
}

/* ---- the Dreamcast's pictures: a palette (PVPL), a picture (PVRT) */
static uint32_t from16(uint16_t v, int format) {
	uint32_t r, g, b, al = 255;
	if (format == 0) r = (v >> 10 & 31) * 255u / 31, g = (v >> 5 & 31) * 255u / 31, b = (v & 31) * 255u / 31, al = v >> 15 ? 255 : 0;
	else if (format == 1) r = (v >> 11) * 255u / 31, g = (v >> 5 & 63) * 255u / 63, b = (v & 31) * 255u / 31;
	else r = (v >> 8 & 15) * 17u, g = (v >> 4 & 15) * 17u, b = (v & 15) * 17u, al = (v >> 12) * 17u;
	return al << 24 | b << 16 | g << 8 | r;
}

static uint32_t twiddled(uint32_t x, uint32_t y) {
	uint32_t r = 0;
	for (int b = 0; b < 10; ++b) r |= (y >> b & 1) << (2 * b) | (x >> b & 1) << (2 * b + 1);
	return r;
}

/* the palette at p (n bytes to its end) into pal[256]; false: not one */
static bool palette(const uint8_t* p, size_t n, uint32_t pal[256]) {
	if (n < 16 || memcmp(p, "PVPL", 4)) return false;
	const int format = p[8], colors = u16(p + 14);
	const size_t each = format == 6 ? 4 : 2;
	if (colors > 256 || n < 16 + colors * each) return false;
	for (int i = 0; i < colors; ++i) {
		const uint8_t* c = p + 16 + i * each;
		pal[i] = format == 6 ? (uint32_t) c[3] << 24 | (uint32_t) c[0] << 16 | (uint32_t) c[1] << 8 | c[2] : from16(u16(c), format);
	}
	return true;
}

static bool picture(const uint8_t* p, size_t n, const uint32_t* pal, Pic* out) {
	if (n < 16 || memcmp(p, "PVRT", 4)) return false;
	const int format = p[8], kind = p[9], w = u16(p + 12), h = u16(p + 14);
	const int bits = kind == 5 ? 4 : kind == 7 ? 8 : 16;
	if (w != h || w < 8 || w > 1024 || (w & (w - 1)) || (bits < 16 && !pal) || (bits == 16 && kind != 1)) return false;
	if (n < 16 + (size_t) w * h * bits / 8 || !(out->px = malloc((size_t) w * h * 4))) return false;
	out->w = w, out->h = h;
	for (int y = 0; y < h; ++y) {
		for (int x = 0; x < w; ++x) {
			const uint32_t i = twiddled((uint32_t) x, (uint32_t) y);
			const uint8_t* d = p + 16;
			out->px[y * w + x] = bits == 4 ? pal[d[i / 2] >> (i & 1 ? 4 : 0) & 15] : bits == 8 ? pal[d[i]] : from16(u16(d + i * 2), format);
		}
	}
	return true;
}

/* where the next `tag` is from `from`, n: nowhere */
static size_t find(const uint8_t* p, size_t n, size_t from, const char* tag) {
	for (; from + 4 <= n; from += 4) {
		if (!memcmp(p + from, tag, 4)) return from;
	}
	return n;
}

/* ---- opening */
static uint8_t* archived(const char* disc, const char* archive, uint32_t file, uint32_t most, size_t* n) {
	uint8_t* e = disc_read_part(disc, archive, 8 + file * 8, 8);
	if (!e) return NULL;
	const uint32_t from = u32(e), size = u32(e + 4);
	free(e);
	*n = most && size > most ? most : size;
	return disc_read_part(disc, archive, from, (uint32_t) *n);
}

static bool sheets(RecvArt* a, const uint8_t* p, size_t n) {
	uint32_t pal[256] = { 0 };
	size_t o = 0;
	const uint8_t* first = NULL;
	for (int i = 0; i < N_SHEETS; ++i) {
		const size_t c = find(p, n, o, "PVPL"), t = find(p, n, c, "PVRT");
		if (!palette(p + c, n - c, pal) || !picture(p + t, n - t, pal, &a->sheet[i])) return false;
		if (!i) first = p + t;
		o = t + 16;
	}
	/* (more palettes for the first sheet follow; the counts' is numbered 10) */
	for (size_t c = find(p, n, o, "PVPL"); c < n; c = find(p, n, c + 4, "PVPL")) {
		if (u16(p + c + 10) == 10 && palette(p + c, n - c, pal)) return picture(first, n - (size_t) (first - p), pal, &a->digits);
	}
	return false;
}

RecvArt* recv_art_open(const char* disc) {
	RecvArt* a = calloc(1, sizeof *a);
	if (!a) return NULL;
	size_t n = 0;
	uint8_t* p = NULL;
	bool ok = (a->program.p = disc_read_file(disc, "1ST_READ.BIN", &a->program.n)) && a->program.n == PROGRAM_SIZE &&
	          emu_crc32(0, a->program.p, a->program.n) == PROGRAM_CRC;
	ok = ok && (p = archived(disc, "ITEM.AFS", 145, 0, &n)) && sheets(a, p, n);
	free(p);
	p = NULL;
	if (ok) {
		uint32_t pal[256] = { 0 };
		ok = (p = archived(disc, "SYSTEM.AFS", 1, 0x24000, &n)) != NULL;
		const size_t c = ok ? find(p, n, 0, "PVPL") : 0, t = ok ? find(p, n, c, "PVRT") : 0;
		ok = ok && palette(p + c, n - c, pal) && picture(p + t, n - t, pal, &a->letters);
		free(p);
	}
	ok = ok && (a->names.p = disc_read_file(disc, "SYSMES.ALD", &a->names.n)) && (a->floors.p = disc_read_file(disc, "MRY.AFS", &a->floors.n)) && a->floors.n > 8;
	if (ok) {
		const uint32_t from = u32(a->floors.p + 8), size = u32(a->floors.p + 12);
		ok = from < a->floors.n && size <= a->floors.n - from;
		const size_t t = ok ? find(a->floors.p + from, size, 0, "PVRT") : 0;
		ok = ok && picture(a->floors.p + from + t, size - t, NULL, &a->marks);
	}
	if (!ok) {
		recv_art_free(a);
		return NULL;
	}
	return a;
}

void recv_art_free(RecvArt* a) {
	if (!a) return;
	for (int i = 0; i < N_SHEETS; ++i) free(a->sheet[i].px);
	free(a->digits.px);
	free(a->letters.px);
	free(a->marks.px);
	free(a->program.p);
	free(a->floors.p);
	free(a->names.p);
	free(a);
}

/* ---- the items' table */
static int item_type(const RecvArt* a, int id) {
	return id < 156 ? u16(at(a, ITEMS + (uint32_t) id * 6 + 4, 2)) : 0;
}
bool recv_is_weapon(const RecvArt* a, RecvItem it) { return it.id && item_type(a, it.id) & IS_WEAPON; }
bool recv_is_wide(const RecvArt* a, RecvItem it) { return it.id && item_type(a, it.id) & IS_WIDE; }

/* (the two launchers are other items to its table by what they're loaded with: ItemCombination) */
static int fits_as(RecvItem it) {
	const int load = it.kind & 0x70;
	if (it.id == 6) return load == 0x10 ? 152 : load == 0x20 ? 153 : load == 0x40 ? 154 : 6;
	if (it.id == 7) return load == 0x20 ? 155 : 7;
	return it.id;
}
bool recv_fits(const RecvArt* a, RecvItem from, RecvItem to) {
	if (!from.id || !to.id) return false;
	const int f = fits_as(from), t = fits_as(to), list = s16(at(a, ITEMS + (uint32_t) f * 6 + 2, 2));
	if (list < 0) return false;
	const int n = s16(at(a, FITS + (uint32_t) list * 2, 2));
	for (int i = 0; i < n && i < 32; ++i) {
		if (s16(at(a, FITS + (uint32_t) (list + 1 + i * 3) * 2, 2)) == t) return true;
	}
	return false;
}

/* ---- drawing in the page's pixels */
static void dot(const Pic* o, int x, int y, uint32_t c, const float tint[3]) {
	if (x < 0 || y < 0 || x >= o->w || y >= o->h) return;
	const uint32_t al = c >> 24;
	if (!al) return;
	uint32_t* d = &o->px[y * o->w + x];
	uint32_t out = 0xFF000000u;
	for (int i = 0; i < 3; ++i) {
		uint32_t v = c >> (i * 8) & 255;
		if (tint) v = (uint32_t) (v * tint[i]);
		const uint32_t was = *d >> (i * 8) & 255;
		out |= (al == 255 ? v : (v * al + was * (255 - al)) / 255) << (i * 8);
	}
	*d = out;
}

/* a part of a picture, w x h of its pixels at a time, turned over as asked */
static void part(const Pic* o, const Pic* s, RecvRect from, RecvRect to, bool flipX, bool flipY, const float tint[3]) {
	for (int y = 0; y < to.h; ++y) {
		for (int x = 0; x < to.w; ++x) {
			int sx = x * from.w / to.w, sy = y * from.h / to.h;
			if (flipX) sx = from.w - 1 - sx;
			if (flipY) sy = from.h - 1 - sy;
			sx += from.x, sy += from.y;
			if (sx >= 0 && sy >= 0 && sx < s->w && sy < s->h) dot(o, to.x + x, to.y + y, s->px[sy * s->w + sx], tint);
		}
	}
}

static void fill(const Pic* o, RecvRect r, uint32_t c) {
	for (int y = r.y < 0 ? 0 : r.y; y < r.y + r.h && y < o->h; ++y) {
		for (int x = r.x < 0 ? 0 : r.x; x < r.x + r.w && x < o->w; ++x) o->px[y * o->w + x] = c;
	}
}

/* One of the status screen's boxes, as the game puts it together: a list of
 * pieces (0x30 bytes each: where, which way round, which piece of which
 * list, how often again and how far apart, its color). `tall`: the list with
 * the side pack's row; `most`: how many of the pieces. */
static void box(const RecvArt* a, const Pic* o, int which, int x0, int y0, bool tall, int most) {
	const uint32_t list = u32(at(a, BOXES + (uint32_t) which * 4, 4));
	for (int i = 0; i < 40 && i < most; ++i) {
		const uint8_t* p = at(a, list + (uint32_t) i * 0x30, 0x30);
		const int turned = p[14], piece = (int8_t) p[15], set = p[17], times = p[24];
		if (piece == -1) return;
		const uint8_t* q = at(a, u32(at(a, PIECES + (uint32_t) set * 4, 4)) + (uint32_t) piece * 20, 20);
		const int w = s16(q), h = s16(q + 2), sheet = s16(q + 16);
		if (w <= 0 || h <= 0 || sheet < 0 || sheet >= N_SHEETS) continue;
		const Pic* s = &a->sheet[sheet];
		const int k = s->w / 256;
		const RecvRect from = { s16(q + 8) * k, s16(q + 10) * k, (s16(q + 12) - s16(q + 8)) * k, (s16(q + 14) - s16(q + 10)) * k };
		const float tint[3] = { f32(p + 32), f32(p + 36), f32(p + 40) };
		int y = (int) f32(p + 4);
		/* (the list without the side pack: its foot a row higher, SidePackSet) */
		if (which == BOX_LIST && !tall && (i == 6 || i == 8 || i == 9 || i == 13 || i == 14) && y >= 200) y = i == 6 ? 160 : i == 8 || i == 13 ? 200 : 220;
		for (int c = 0; c <= times >> 4; ++c) {
			for (int r = 0; r <= (times & 15); ++r) {
				part(o, s, from, (RecvRect) { x0 + (int) f32(p) + (int) (c * f32(p + 20)), y0 + y + (int) (r * f32(p + 20)), w, h }, turned & 8, turned & 16, tint);
			}
		}
	}
}

static bool pic_new(Pic* p, int w, int h) {
	*p = (Pic) { w, h, calloc((size_t) w * h, 4) };
	return p->px != NULL;
}

/* the text box's frame round any size: its corners whole, its edges and its black repeated */
#define EDGE 18
static void framed(const RecvArt* a, const Pic* o, RecvRect r) {
	Pic b;
	if (!pic_new(&b, 396, 108)) return;
	box(a, &b, BOX_TEXT, 0, 0, false, 40);
	for (int y = 0; y < r.h; ++y) {
		const int sy = y < EDGE ? y : y >= r.h - EDGE ? b.h - (r.h - y) : EDGE + (y - EDGE) % (b.h - 2 * EDGE);
		for (int x = 0; x < r.w; ++x) {
			const int sx = x < EDGE ? x : x >= r.w - EDGE ? b.w - (r.w - x) : EDGE + (x - EDGE) % (b.w - 2 * EDGE);
			dot(o, r.x + x, r.y + y, b.px[sy * b.w + sx], NULL);
		}
	}
	free(b.px);
}
#define IN_X 15
#define IN_Y 11

/* an item's place in the art (ItemSet): a few share a picture, and the wide ones take two places */
static RecvRect icon_from(const RecvArt* a, RecvItem it, int* sheet) {
	static const struct {
		uint8_t id, as;
	} SAME[] = { { 30, 13 }, { 63, 41 }, { 128, 41 }, { 129, 41 }, { 130, 35 }, { 136, 47 }, { 138, 48 }, { 142, 128 }, { 143, 49 }, { 144, 102 }, { 145, 133 } };
	int n = it.id;
	for (size_t i = 0; i < sizeof SAME / sizeof *SAME; ++i) {
		if (SAME[i].id == it.id) n = SAME[i].as;
	}
	*sheet = n < 64 ? 4 : 3;
	if (n >= 64) n -= 64;
	else if (n && n < 4) n = n * 2 - 1;
	else if (n && n < 33) n += 4;
	else if (n == 33 || n == 34) n += n - 33 + 4;
	else if (n) n += 6;
	return (RecvRect) { n % 7 * CELL_W, n / 7 * CELL_H, recv_is_wide(a, it) ? 2 * CELL_W : CELL_W, CELL_H };
}

static void count(const RecvArt* a, const Pic* o, RecvItem it, int x, int y) {
	const int type = item_type(a, it.id);
	if (!(type & HAS_COUNT)) return;
	int d[4], n = 0;
	if (it.kind & KIND_ENDLESS) {
		d[n++] = 11;
	} else {
		int v = it.count;
		if (type & HAS_PERCENT) {
			const int whole = u16(at(a, ITEMS + (uint32_t) it.id * 6, 2)) / 100;
			v = v && whole ? v / whole : 0;
			if (it.count && !v) v = 1;
		}
		v %= 1000;
		if (v > 99) d[n++] = v / 100;
		if (v > 9) d[n++] = v / 10 % 10;
		d[n++] = v % 10;
		if (type & HAS_PERCENT) d[n++] = 10;
	}
	const uint32_t set = u32(at(a, PIECES + 20 * 4, 4));
	for (int i = 0; i < n; ++i) {
		const uint8_t* q = at(a, set + (uint32_t) d[i] * 20, 20);
		const RecvRect from = { s16(q + 8), s16(q + 10), s16(q + 12) - s16(q + 8), s16(q + 14) - s16(q + 10) };
		part(o, &a->digits, from, (RecvRect) { x + i * 10, y + 32, s16(q), s16(q + 2) }, false, false, NULL);
	}
}

static void icon(const RecvArt* a, const Pic* o, RecvItem it, int x, int y) {
	int sheet;
	const RecvRect from = icon_from(a, it, &sheet);
	part(o, &a->sheet[sheet], from, (RecvRect) { x, y, from.w, from.h }, false, false, NULL);
	count(a, o, it, x, y);
}

int recv_icon(const RecvArt* a, RecvItem it, uint32_t px[RECV_ICON_W * RECV_ICON_H]) {
	const Pic o = { RECV_ICON_W, RECV_ICON_H, px };
	memset(px, 0, sizeof(uint32_t) * RECV_ICON_W * RECV_ICON_H);
	icon(a, &o, it, 0, 0);
	return recv_is_wide(a, it) ? 2 * CELL_W : CELL_W;
}

/* the empty blue of a place */
static void blank(const RecvArt* a, const Pic* o, RecvRect r) {
	for (int y = 0; y < r.h; y += CELL_H) {
		for (int x = 0; x < r.w; x += CELL_W) {
			const int w = r.w - x < CELL_W ? r.w - x : CELL_W, h = r.h - y < CELL_H ? r.h - y : CELL_H;
			part(o, &a->sheet[4], (RecvRect) { 0, 0, w, h }, (RecvRect) { r.x + x, r.y + y, w, h }, false, false, NULL);
		}
	}
}

#define LETTER 28
static void name(const RecvArt* a, const Pic* o, int id, int x, int y) {
	const uint8_t* p = a->names.p + 4; /* (a size, then how many, then where each is, from here) */
	const size_t n = a->names.n - 4;
	if (n < 8 || (uint32_t) id >= u32(p) || (size_t) id * 4 + 8 > n) return;
	for (size_t i = u32(p + 4 + id * 4), k = 0; i + 2 <= n && k < 40; i += 2, ++k) {
		const int c = u16(p + i);
		if (c == 0xFFFF) return;
		if (c >= 108) {
			x += 14; /* a space */
			continue;
		}
		part(o, &a->letters, (RecvRect) { c % 18 * LETTER, c / 18 * LETTER, LETTER, LETTER }, (RecvRect) { x, y, LETTER, LETTER }, false, false, NULL);
		x += *at(a, WIDTHS + (uint32_t) c, 1);
	}
}

/* ---- the page's places. The right column is the game's: the weapon, the
 * list, and the VMU where its screen has nothing; the map has the rest */
#define COLUMN 181
#define BOX_W 86
#define BOX_TOP 24
#define BOX_ROW 32
#define BOX_FOOT 8

static RecvRect cell_at(int x, int y, int row, int col) {
	return (RecvRect) { x + 24 + col * CELL_W, y + 8 + row * CELL_H, CELL_W, CELL_H };
}

void recv_page_places(const RecvArt* a, const RecvPage* p, int w, int h, RecvPlaces* o) {
	memset(o, 0, sizeof *o);
	if (p->floor.map < 0) { /* the VMU in the middle, the two boxes below */
		int dot = 10;
		while (dot > 1 && (48 * dot + 40 > w || 32 * dot + 24 > h - 120)) --dot;
		o->vmu = (RecvRect) { (w - 48 * dot) / 2, (h - 100 - 32 * dot) / 2, 48 * dot, 32 * dot };
		const int y = o->vmu.y + 32 * dot + 20, x = (w - 262) / 2;
		o->hand = (RecvRect) { x + 24, y + 8, 2 * CELL_W, CELL_H };
		o->cell[RECV_LIGHTER] = (RecvRect) { x + 171 + 8, y + 8, CELL_W, CELL_H };
		return;
	}
	const int rx = w - COLUMN, pack = p->places > 8 ? CELL_H : 0, spare = (h - 480 - pack) / 3 > 0 ? (h - 480 - pack) / 3 : 0;
	o->map = (RecvRect) { 6 + IN_X, 8 + IN_Y, rx - 8 - 2 * IN_X + 3, h - 100 - 2 * IN_Y };
	o->hand = (RecvRect) { rx + 4 + 24, 8 + spare / 2 + 8, 2 * CELL_W, CELL_H };
	const int ly = (pack && h < 520 ? 82 : 90) + spare;
	int place = RECV_LIST;
	for (int c = 0; c < p->places && place < RECV_LIST + RECV_SLOTS; ++place) {
		o->cell[place] = cell_at(rx - 6, ly, c / 2, c % 2);
		const bool wide = recv_is_wide(a, p->item[place]);
		if (wide) o->cell[place].w *= 2;
		c += wide ? 2 : 1;
	}
	/* (the ten places of the side pack leave the VMU less room on a low screen) */
	const int dotted = pack && h < 520 ? 2 : 3, vw = 48 * dotted, vh = 32 * dotted, vy = h - 8 - spare / 2 - (vh + 24);
	o->vmu = (RecvRect) { rx + 4 + (171 - vw) / 2, vy + 12, vw, vh };
	o->cell[RECV_LIGHTER] = (RecvRect) { 6 + 8, h - 86 + 8, CELL_W, CELL_H };
	o->compass = (RecvRect) { o->map.x + o->map.w - 72, o->map.y + 4, 66, 66 };
	const int mx = o->map.x + o->map.w / 2, my = o->map.y + o->map.h / 2;
	const RecvRect tap[4] = { { mx - 40, o->map.y, 80, 34 }, { mx - 40, o->map.y + o->map.h - 34, 80, 34 }, { o->map.x, my - 40, 34, 80 }, { o->map.x + o->map.w - 34, my - 40, 34, 80 } };
	for (int i = 0; i < 4; ++i) {
		if (p->ways[i]) o->arrow[i] = tap[i];
	}
	if (p->box >= RECV_LIST && o->cell[p->box].w) {
		const int bh = BOX_TOP + 3 * BOX_ROW + BOX_FOOT;
		RecvRect b = { o->cell[p->box].x - BOX_W - 14, o->cell[p->box].y - 8, BOX_W, bh };
		if (b.y + bh > h - 4) b.y = h - 4 - bh;
		o->box = b;
		for (int i = 0; i < 3; ++i) o->row[i] = (RecvRect) { b.x, b.y + BOX_TOP + i * BOX_ROW, BOX_W, BOX_ROW };
	}
}

/* USE, CHECK, COMBINE, EQUIP as the command box has them (its pieces' numbers) */
static void word(const RecvArt* a, const Pic* o, int which, int x, int y, bool lit) {
	static const int PIECE[] = { 0, 8, 9, 10, 7 };
	const uint8_t* q = at(a, u32(at(a, PIECES + 10 * 4, 4)) + (uint32_t) PIECE[which] * 20, 20);
	const Pic* s = &a->sheet[s16(q + 16) == 0 ? 0 : 1];
	const float blue[3] = { 0.125f, 0.5f, 1.0f };
	part(o, s, (RecvRect) { s16(q + 8), s16(q + 10), s16(q + 12) - s16(q + 8), s16(q + 14) - s16(q + 10) }, (RecvRect) { x, y, s16(q), s16(q + 2) }, false, false, lit ? blue : NULL);
}

static void frame(const RecvArt* a, const Pic* o, RecvRect r, bool green) {
	const RecvRect from = green ? (RecvRect) { 432, 408, 68, 48 } : (RecvRect) { 432, 456, 76, 56 };
	const int out = green ? 0 : 4; /* (the red one stands a little outside) */
	const Pic* s = &a->sheet[2];
	const int w = r.w + 2 * out, h = r.h + 2 * out;
	for (int y = 0; y < h; ++y) {
		for (int x = 0; x < w; ++x) {
			/* (a wide one: the frame's ends, its middle repeated) */
			const int half = from.w / 2, sx = x < half ? x : x >= w - half ? from.w - (w - x) : half;
			const int sy = y < from.h / 2 ? y : y >= h - from.h / 2 ? from.h - (h - y) : from.h / 2;
			dot(o, r.x - out + x, r.y - out + y, s->px[(from.y + sy) * s->w + from.x + sx], NULL);
		}
	}
}

#define GREEN 0xFF008000u
static void backdrop(const RecvArt* a, const Pic* o, bool grid) {
	const uint32_t ground = u32(at(a, MAP_GROUND, 4)), line = u32(at(a, MAP_GROUND + 4, 4));
	/* (the game's colors are the other way round: red highest) */
	const uint32_t g = 0xFF000000u | (ground & 0xFF) << 16 | (ground & 0xFF00) | (ground >> 16 & 0xFF), l = 0xFF000000u | (line & 0xFF) << 16 | (line & 0xFF00) | (line >> 16 & 0xFF);
	for (int y = 0; y < o->h; ++y) {
		for (int x = 0; x < o->w; ++x) o->px[y * o->w + x] = !grid ? 0xFF000000u : (x + 16) % 32 == 0 || (y + 16) % 32 == 0 ? l : g;
	}
}

/* the two boxes with something in them */
static void hand_box(const RecvArt* a, const Pic* o, const RecvPage* p, RecvRect r) {
	RecvRect to = r;
	blank(a, o, to);
	const RecvItem it = p->hand > 0 && p->hand < RECV_LIST + RECV_SLOTS ? p->item[p->hand] : (RecvItem) { 0 };
	if (it.id) icon(a, o, it, r.x + (recv_is_wide(a, it) ? 0 : 34), r.y);
	/* (the box ends where its pipe to the next would begin) */
	Pic b;
	if (!pic_new(&b, 168, 80)) return;
	box(a, &b, BOX_EQUIPMENT, 0, 0, false, 40);
	part(o, &b, (RecvRect) { 0, 0, b.w, b.h }, (RecvRect) { r.x - 24, r.y - 8, b.w, b.h }, false, false, NULL);
	free(b.px);
}
static void lighter_box(const RecvArt* a, const Pic* o, const RecvPage* p, RecvRect r) {
	blank(a, o, r);
	if (p->item[RECV_LIGHTER].id) icon(a, o, p->item[RECV_LIGHTER], r.x, r.y);
	Pic b;
	if (!pic_new(&b, 91, 80)) return;
	box(a, &b, BOX_STANDARD, 0, 0, false, 40);
	part(o, &b, (RecvRect) { 0, 0, b.w, b.h }, (RecvRect) { r.x - 8, r.y - 8, b.w, b.h }, false, false, NULL);
	free(b.px);
}

/* the ring in the map's corner, and in it the shape of whoever is played */
static void compass(const RecvArt* a, const Pic* o, RecvRect r) {
	const int cx = r.x + r.w / 2, cy = r.y + r.h / 2;
	static const int8_t RING[8][2] = { { 0, -32 }, { 23, -23 }, { 32, 0 }, { 23, 23 }, { 0, 32 }, { -23, 23 }, { -32, 0 }, { -23, -23 } };
	for (int y = 0; y < 56; ++y) {
		for (int x = 0; x < 40; ++x) {
			if (a->marks.px[y * a->marks.w + x] >> 31) dot(o, cx - 20 + x, cy - 24 + y, 0xFF004000u, NULL);
		}
	}
	for (int i = 0; i < 8; ++i) {
		const int8_t *p = RING[i], *q = RING[(i + 1) % 8];
		for (int k = 0; k <= 32; ++k) dot(o, cx + (p[0] * (32 - k) + q[0] * k + (p[0] + q[0] < 0 ? -16 : 16)) / 32, cy + (p[1] * (32 - k) + q[1] * k + (p[1] + q[1] < 0 ? -16 : 16)) / 32, GREEN, NULL);
	}
}

static const uint8_t* floor_file(const RecvArt* a, RecvFloor f, size_t* n);

static void floor_title(const RecvArt* a, const Pic* o, RecvFloor f, int x, int y) {
	size_t n;
	const uint8_t* p = floor_file(a, f, &n);
	Pic t = { 0 };
	const size_t c = p ? find(p, n, 0, "PVRT") : 0;
	if (p && picture(p + c, n - c, NULL, &t)) {
		int x0 = t.w, y0 = t.h; /* (its letters' own corner) */
		for (int i = 0; i < t.w * t.h; ++i) {
			if (!(t.px[i] >> 24)) continue;
			if (i % t.w < x0) x0 = i % t.w;
			if (i / t.w < y0) y0 = i / t.w;
		}
		part(o, &t, (RecvRect) { x0, y0, t.w - x0, t.h - y0 }, (RecvRect) { x, y, t.w - x0, t.h - y0 }, false, false, NULL);
	}
	free(t.px);
}

void recv_page_draw(const RecvArt* a, const RecvPage* p, int w, int h, uint32_t* px) {
	const Pic o = { w, h, px };
	RecvPlaces at_;
	recv_page_places(a, p, w, h, &at_);
	backdrop(a, &o, p->grid);
	if (p->floor.map < 0) {
		framed(a, &o, (RecvRect) { at_.vmu.x - 20, at_.vmu.y - 16, at_.vmu.w + 37, at_.vmu.h + 29 });
		hand_box(a, &o, p, at_.hand);
		lighter_box(a, &o, p, at_.cell[RECV_LIGHTER]);
		fill(&o, at_.vmu, 0);
		return;
	}
	const int rx = w - COLUMN;
	framed(a, &o, (RecvRect) { 6, 8, rx - 8, h - 100 });
	hand_box(a, &o, p, at_.hand);
	/* the list */
	const RecvRect first = at_.cell[RECV_LIST];
	const int lx = first.x - 24, ly = first.y - 8, rows = p->places / 2;
	blank(a, &o, (RecvRect) { first.x, first.y, 2 * CELL_W, rows * CELL_H });
	for (int i = RECV_LIST; i < RECV_LIST + RECV_SLOTS; ++i) {
		if (at_.cell[i].w && p->item[i].id && !(p->lifted && i == p->picked)) icon(a, &o, p->item[i], at_.cell[i].x, at_.cell[i].y);
	}
	Pic b;
	if (pic_new(&b, 175, 300)) {
		/* (the game's own, up to where its screen's edge would be; its foot by how many rows it has) */
		box(a, &b, BOX_LIST, 0, 0, false, 40);
		const int foot = 8 + 4 * CELL_H, rest = 28;
		part(&o, &b, (RecvRect) { 0, 0, b.w, foot }, (RecvRect) { lx, ly, b.w, foot }, false, false, NULL);
		for (int r = 4; r < rows; ++r) part(&o, &b, (RecvRect) { 0, foot - CELL_H, b.w, CELL_H }, (RecvRect) { lx, ly + 8 + r * CELL_H, b.w, CELL_H }, false, false, NULL);
		part(&o, &b, (RecvRect) { 0, foot, b.w, rest }, (RecvRect) { lx, ly + 8 + rows * CELL_H, b.w, rest }, false, false, NULL);
		free(b.px);
	}
	if (p->picked && !p->lifted && at_.cell[p->picked].w) frame(a, &o, at_.cell[p->picked], false);
	if (p->over && p->over < RECV_LIST + RECV_SLOTS && at_.cell[p->over].w) frame(a, &o, at_.cell[p->over], true);
	/* below: the lighter, and a name */
	lighter_box(a, &o, p, at_.cell[RECV_LIGHTER]);
	framed(a, &o, (RecvRect) { 100, h - 88, rx - 102, 80 });
	if (p->name && p->item[p->name].id) name(a, &o, p->item[p->name].id, 100 + IN_X + 4, h - 88 + 26);
	framed(a, &o, (RecvRect) { at_.vmu.x - (171 - at_.vmu.w) / 2, at_.vmu.y - 12, 171, at_.vmu.h + 24 });
	/* over the map: clear, then what of it stands still */
	fill(&o, at_.map, 0);
	fill(&o, at_.vmu, 0);
	floor_title(a, &o, p->floor, at_.map.x + 12, at_.map.y + 14);
	compass(a, &o, at_.compass);
	if (at_.box.w) {
		Pic c;
		if (pic_new(&c, 96, 200)) {
			box(a, &c, BOX_COMMAND, 0, 0, false, 13); /* (the frame without its words) */
			const int body = BOX_TOP + 3 * BOX_ROW;
			fill(&o, at_.box, 0xFF000000u);
			part(&o, &c, (RecvRect) { 4, 0, BOX_W, body }, (RecvRect) { at_.box.x, at_.box.y, BOX_W, body }, false, false, NULL);
			part(&o, &c, (RecvRect) { 4, 184, BOX_W, BOX_FOOT }, (RecvRect) { at_.box.x, at_.box.y + body, BOX_W, BOX_FOOT }, false, false, NULL);
			free(c.px);
		}
		for (int i = 0; i < 3; ++i) word(a, &o, RECV_WORD_USE + i, at_.row[i].x + 6, at_.row[i].y + 2, i == p->row);
	}
	if (p->word) {
		const int x = p->wordAt.x - 38, y = p->wordAt.y - 14;
		fill(&o, (RecvRect) { x - 2, y - 2, 80, 32 }, 0xFF000000u);
		word(a, &o, p->word, x, y, true);
	}
}

/* ---- the floors' files */
static const uint8_t* floor_file(const RecvArt* a, RecvFloor f, size_t* n) {
	const uint32_t file = (uint32_t) (FIRST_FLOOR + f.map * FLOORS + f.floor);
	if (f.map < 0 || f.floor < 0 || f.floor >= FLOORS || file >= u32(a->floors.p + 4) || 16 + (size_t) file * 8 > a->floors.n) return NULL;
	const uint32_t from = u32(a->floors.p + 8 + file * 8), size = u32(a->floors.p + 12 + file * 8);
	if (size < 16 || from > a->floors.n || size > a->floors.n - from || memcmp(a->floors.p + from, "MPAC", 4)) return NULL;
	*n = size;
	return a->floors.p + from;
}

typedef struct {
	float m[3][3], t[3];        /* a point p goes to p * m + t */
} Place;

static void turn(const int32_t angle[3], float m[3][3]) {
	const float k = (float) (M_PI / 32768);
	const float cx = cosf((float) angle[0] * k), sx = sinf((float) angle[0] * k), cy = cosf((float) angle[1] * k), sy = sinf((float) angle[1] * k), cz = cosf((float) angle[2] * k), sz = sinf((float) angle[2] * k);
	const float X[3][3] = { { 1, 0, 0 }, { 0, cx, sx }, { 0, -sx, cx } }, Y[3][3] = { { cy, 0, -sy }, { 0, 1, 0 }, { sy, 0, cy } }, Z[3][3] = { { cz, sz, 0 }, { -sz, cz, 0 }, { 0, 0, 1 } };
	float xy[3][3];
	for (int i = 0; i < 3; ++i) for (int j = 0; j < 3; ++j) xy[i][j] = X[i][0] * Y[0][j] + X[i][1] * Y[1][j] + X[i][2] * Y[2][j];
	for (int i = 0; i < 3; ++i) for (int j = 0; j < 3; ++j) m[i][j] = xy[i][0] * Z[0][j] + xy[i][1] * Z[1][j] + xy[i][2] * Z[2][j];
}
static void put(const Place* p, const float v[3], float out[3]) {
	for (int j = 0; j < 3; ++j) out[j] = v[0] * p->m[0][j] + v[1] * p->m[1][j] + v[2] * p->m[2][j] + p->t[j];
}
/* turned by `angle`, then moved by `by`, inside p */
static Place inside(const Place* p, const int32_t angle[3], const float by[3]) {
	Place o;
	float m[3][3];
	turn(angle, m);
	for (int i = 0; i < 3; ++i) for (int j = 0; j < 3; ++j) o.m[i][j] = m[i][0] * p->m[0][j] + m[i][1] * p->m[1][j] + m[i][2] * p->m[2][j];
	put(p, by, o.t);
	return o;
}

/* A model of the console's kind: points (kind 41: a place and which way it
 * faces), then strips of triangles. Bounds are checked: it's a file. */
#define POINTS 1024
typedef struct {
	const uint8_t* p;
	size_t n;                   /* the model file from its header's end */
} Model;

static void model(const Model* m, uint32_t where, const Place* pl, const float scale[3], uint8_t color, RecvMap* out) {
	if (where + 8 > m->n) return;
	static float pt[POINTS][3];
	const uint32_t points = u32(m->p + where), strips = u32(m->p + where + 4);
	int have = 0;
	for (size_t o = points; o + 8 <= m->n;) {
		const int kind = m->p[o], words = u16(m->p + o + 2), first = u16(m->p + o + 4), n = u16(m->p + o + 6);
		if (kind == 255) break;
		const int each = n ? (words - 1) / n : 0;
		if (each < 3 || first + n > POINTS || o + 8 + (size_t) n * each * 4 > m->n) break;
		for (int i = 0; i < n; ++i) {
			const uint8_t* q = m->p + o + 8 + (size_t) i * each * 4;
			const float v[3] = { f32(q) * scale[0], f32(q + 4) * scale[1], f32(q + 8) * scale[2] };
			put(pl, v, pt[first + i]);
		}
		if (first + n > have) have = first + n;
		o += 4 + (size_t) words * 4;
	}
	for (size_t o = strips; o + 4 <= m->n;) {
		const int kind = m->p[o];
		if (kind == 255) break;
		if (kind < 8) {
			o += 2;
			continue;
		}
		if (kind < 16) {
			o += 4;
			continue;
		}
		const size_t words = u16(m->p + o + 2), end = o + 4 + words * 2;
		if (end > m->n) break;
		if (kind >= 64) {
			size_t q = o + 6;
			for (int s = u16(m->p + o + 4) & 0x3FFF; s > 0 && q + 2 <= end; --s) {
				const int n = abs(s16(m->p + q));
				q += 2;
				if (q + (size_t) n * 2 > end) break;
				for (int i = 0; i + 2 < n; ++i) {
					const int v[3] = { u16(m->p + q + i * 2), u16(m->p + q + i * 2 + 2), u16(m->p + q + i * 2 + 4) };
					if (v[0] >= have || v[1] >= have || v[2] >= have) continue;
					if (out->n == out->cap) {
						const int cap = out->cap ? out->cap * 2 : 256;
						RecvTri* t = realloc(out->tri, sizeof *t * (size_t) cap);
						if (!t) return;
						out->tri = t, out->cap = cap;
					}
					RecvTri* t = &out->tri[out->n++];
					t->color = color, t->y = -1e9f;
					for (int k = 0; k < 3; ++k) {
						t->x[k] = pt[v[k]][0], t->z[k] = pt[v[k]][2];
						if (pt[v[k]][1] > t->y) t->y = pt[v[k]][1];
					}
				}
				q += (size_t) n * 2;
			}
		}
		o = end;
	}
}

/* the model file at p ("MDL"): its points from its header's end, how many
 * parts, and where their list is */
static bool model_file(const uint8_t* p, size_t n, Model* m, int* parts, uint32_t* list) {
	if (n < 16 || memcmp(p, "MDL", 3)) return false;
	*parts = u16(p + 6), *list = u32(p + 12);
	*m = (Model) { p + 16, n - 16 };
	return *parts > 0 && *parts < 512 && *list + (size_t) *parts * 0x34 <= m->n;
}

/* one of the map's marks: the first four models of the archive's first file */
static void mark(const RecvArt* a, int which, const Place* pl, float size, uint8_t color, RecvMap* out) {
	const uint32_t from = u32(a->floors.p + 8), size0 = u32(a->floors.p + 12);
	const uint8_t* p = a->floors.p + from;
	size_t o = 4 + (size_t) (size0 >= 8 ? u32(p + 4) : 0);
	for (int i = 0; i < which && o + 4 <= size0; ++i) o += 4 + (size_t) u32(p + o);
	if (o + 4 >= size0) return;
	Model m;
	int parts;
	uint32_t list;
	if (!model_file(p + o + 4, size0 - o - 4, &m, &parts, &list)) return;
	const uint32_t shape = u32(m.p + list + 4);
	if (shape != 0xFFFFFFFFu) model(&m, shape, pl, (const float[3]) { size, 1, size }, color, out);
}

static int by_height(const void* a, const void* b) {
	const RecvTri *x = a, *y = b;
	return x->y < y->y ? -1 : x->y > y->y;
}

static bool marked(const RecvState* st, int kind, int bit) {
	return kind > 0 && kind < 12 && bit >= 0 && bit < 1024 && st->flags[kind][bit / 32] & 0x80000000u >> (bit & 31);
}
static void set_mark(RecvState* st, int kind, int bit, bool on) {
	if (kind <= 0 || kind >= 12 || bit < 0 || bit >= 1024) return;
	const uint32_t m = 0x80000000u >> (bit & 31);
	st->flags[kind][bit / 32] = on ? st->flags[kind][bit / 32] | m : st->flags[kind][bit / 32] & ~m;
}

/* the marks the game makes as its map opens (MapCnvStatus2Flag): who is
 * looking, and which of the items the map asks after are carried */
static void map_marks(const RecvArt* a, RecvState* st) {
	const int who = st->who == 3 ? 2 : st->who > 3 ? 0 : st->who;
	for (int i = 0; i < 3; ++i) set_mark(st, 8, 1 + i, i == who);
	const uint8_t* it = at(a, MAP_ITEMS, 44);
	for (int i = 0; i < 22; ++i) set_mark(st, 9, it[i * 2 + 1], false);
	for (int i = 0; i < 22; ++i) {
		for (int k = RECV_LIGHTER; k < RECV_LIST + RECV_SLOTS; ++k) {
			if (st->item[k].id && st->item[k].id == it[i * 2]) set_mark(st, 9, it[i * 2 + 1], true);
		}
	}
}

/* A floor's drawing program: 16-bit words, a step and what it takes. The
 * steps that ask (11: is the player in this room; 12: a mark; 13: is the
 * player inside these corners) set an answer, alone or with the one before
 * (its top bits: and, or), which 8 and 9 go by. */
bool recv_map(const RecvArt* a, const RecvState* now, RecvFloor f, RecvMap* out) {
	out->n = 0;
	out->rooms = false;
	size_t n;
	const uint8_t* p = floor_file(a, f, &n);
	if (!p) return false;
	size_t o = 4 + (size_t) u32(p + 4);
	if (o + 4 > n) return false;
	const size_t size = u32(p + o);
	const uint8_t* code = p + o + 4;
	if (size > n || o + 8 + size > n) return false;
	const int words = (int) (size / 2);
	o += 4 + size;
	Model m;
	int parts;
	uint32_t list;
	if (!model_file(p + o + 4, n - o - 4, &m, &parts, &list)) return false;
	/* where each part is, from the tree they hang in */
	static Place place[512];
	static int stack[1024], under[1024];
	const Place whole = { .m = { { 1, 0, 0 }, { 0, 1, 0 }, { 0, 0, 1 } } };
	int top = 0, seen = 0;
	stack[top] = 0, under[top++] = -1;
	for (int i = 0; i < parts; ++i) place[i] = whole;
	while (top && seen++ < parts) {
		const int i = stack[--top], u = under[top];
		const uint8_t* q = m.p + list + (size_t) i * 0x34;
		const float by[3] = { f32(q + 8), f32(q + 12), f32(q + 16) };
		const int32_t angle[3] = { (int32_t) u32(q + 20), (int32_t) u32(q + 24), (int32_t) u32(q + 28) };
		place[i] = inside(u < 0 ? &whole : &place[u], angle, by);
		const uint32_t child = u32(q + 44), next = u32(q + 48);
		if (next != 0xFFFFFFFFu && next >= list && (next - list) / 0x34 < (uint32_t) parts && top < 1022) stack[top] = (int) ((next - list) / 0x34), under[top++] = u;
		if (child != 0xFFFFFFFFu && child >= list && (child - list) / 0x34 < (uint32_t) parts && top < 1022) stack[top] = (int) ((child - list) / 0x34), under[top++] = i;
	}
	static RecvState st;
	st = *now;
	map_marks(a, &st);
	const RecvFloor here = recv_floor_of(a, now);
	const bool on = here.map == f.map && here.floor == f.floor;
	const int room = st.stage * 100 + st.room;
	const float feet[3] = { st.x, st.y, st.z };
	Place cur = whole;
	uint32_t shape = 0xFFFFFFFFu;
	bool yes = false;
	out->x = out->z = 0, out->height = 600;
#define W(i) (pc + (i) < words ? s16(code + (pc + (i)) * 2) : 0)
	for (int pc = 0, steps = 0; pc < words && steps < 20000; ++steps) {
		const int step = u16(code + pc * 2), how = step & 0xF000;
		++pc;
		if ((step & 0xFFF) == 2) break;
		switch (step & 0xFFF) {
		case 3: {
			const int i = W(0) < 0 || W(0) >= parts ? 0 : W(0);
			cur = place[i];
			shape = u32(m.p + list + (size_t) i * 0x34 + 4);
			pc += 1;
			break;
		}
		case 4:
			if (shape != 0xFFFFFFFFu) model(&m, shape, &cur, (const float[3]) { 1, 1, 1 }, (uint8_t) (W(0) & 31), out);
			if (out->n) out->rooms = true;
			pc += 1;
			break;
		case 5:
		case 17: { /* a mark: the player, a place to save, a box, ... */
			static const struct {
				int shape;
				float size, up;
				uint8_t color;
			} KIND[6] = { { 0, 3, 24, 16 }, { 1, 3, 20, 28 }, { 1, 3, 16, 13 }, { 1, 3, 12, 14 }, { 3, 1, 12, 30 }, { 2, 2, 8, 31 } };
			const bool colored = (step & 0xFFF) == 17;
			const int k = W(0), color = colored ? W(1) & 31 : k >= 0 && k < 6 ? KIND[k].color : 0;
			if (colored) ++pc;
			if (k == 0 && on) {
				const Place who = inside(&cur, (const int32_t[3]) { 0, st.facing, 0 }, (const float[3]) { feet[0], feet[1] + KIND[0].up, feet[2] });
				mark(a, 0, &who, KIND[0].size, (uint8_t) color, out);
			} else if (k > 0 && k < 6) {
				const Place there = inside(&cur, (const int32_t[3]) { 0 }, (const float[3]) { (float) W(1) / 32, (float) W(2) / 32 + KIND[k].up, (float) W(3) / 32 });
				mark(a, KIND[k].shape, &there, KIND[k].size, (uint8_t) color, out);
			}
			pc += 4;
			break;
		}
		case 6:
			cur = inside(&cur, (const int32_t[3]) { 0 }, (const float[3]) { (float) W(0) / 32, (float) W(1) / 32, (float) W(2) / 32 });
			pc += 3;
			break;
		case 7:
			cur = inside(&cur, (const int32_t[3]) { W(0), W(1), W(2) }, (const float[3]) { 0 });
			pc += 3;
			break;
		case 8: pc = yes ? W(0) : pc + 1; break;
		case 9: pc = yes ? pc + 1 : W(0); break;
		case 10: pc = W(0); break;
		case 11:
		case 12:
		case 13: {
			bool is;
			if ((step & 0xFFF) == 11) is = on && room == W(0), pc += 1;
			else if ((step & 0xFFF) == 12) is = marked(&st, W(0) & 255, W(1)), pc += 2;
			else {
				is = true;
				for (int i = 0; i < 3; ++i) is = is && (float) W(i) / 32 <= feet[i] && feet[i] <= (float) W(i + 3) / 32;
				pc += 6;
			}
			yes = how == 0x4000 ? yes && is : how == 0x8000 ? yes || is : is;
			break;
		}
		case 14: set_mark(&st, W(0) & 255, W(1), true), pc += 2; break;
		case 15:
			out->x = (float) W(0) / 3.2f, out->z = (float) W(2) / 3.2f, out->height = (float) W(3) / 3.2f;
			if (out->height < 50) out->height = 50;
			pc += 4;
			break;
		case 16: pc += 4; break;
		case 18: pc += 3; break;
		default: break;
		}
		if (pc < 0) break;
	}
#undef W
	if (out->n) qsort(out->tri, (size_t) out->n, sizeof *out->tri, by_height);
	return true;
}

void recv_map_free(RecvMap* m) {
	free(m->tri);
	memset(m, 0, sizeof *m);
}

/* MapPaletteMain: 32 colors, the last sixteen brighter and darker with time;
 * all of it under the map's light, 0.6 */
uint32_t recv_map_color(const RecvArt* a, int color, int tick) {
	const uint8_t* c = at(a, MAP_COLORS + (uint32_t) (color & 31) * 16, 16);
	float by = 0.6f;
	if (color >= RECV_ALIVE) {
		const int group = (color - RECV_ALIVE) / 4, i = 4 - (color & 3);
		const int turn_ = group == 0 ? (tick + i * 4) * 1024 : group == 1 ? (tick + i * 4) * 2048 : group == 2 ? (tick + i * 4) * 4096 : tick * 4096;
		by *= (2 + sinf((float) (turn_ & 0xFFFF) * (float) (M_PI / 32768))) / 3;
	}
	uint32_t out = 0xFF000000u;
	for (int i = 0; i < 3; ++i) {
		const float v = f32(c + 4 + i * 4) * by * 255;
		out |= (uint32_t) (v < 0 ? 0 : v > 255 ? 255 : v) << (i * 8);
	}
	return out;
}

/* ---- where a room is, and how the floors lie together */
RecvFloor recv_floor_of(const RecvArt* a, const RecvState* st) {
	const RecvFloor none = { -1, 0 };
	/* the archive's first file ends with a list of floors: a room and a
	 * height up to which it's this one, in order (MapGetFloorNo) */
	const uint32_t from = u32(a->floors.p + 8), size = u32(a->floors.p + 12);
	const uint8_t* p = a->floors.p + from;
	size_t o = 4 + (size_t) (size >= 8 ? u32(p + 4) : 0);
	const uint8_t* t = NULL;
	for (int i = 0; i < 24 && o + 12 <= size; ++i) {
		const uint32_t next = u32(p + o);
		if (!memcmp(p + o + 4, "FLR", 4)) {
			t = p + o + 4;
			break;
		}
		if (next == 0xFFFFFFFFu) break;
		o += 4 + (size_t) next;
	}
	if (!t) return none;
	const size_t left = size - (size_t) (t - p), head = u16(t + 4);
	const int n = u16(t + 6);
	if (n < 2 || head + (size_t) n * 8 > left) return none;
	const float room = 100.0f * (float) (st->stage * 100 + st->room);
	int low = 0, high = n - 1;
	do {
		const int mid = (low + high) / 2;
		if (room + st->y <= f32(t + head + mid * 8)) high = mid;
		else low = mid;
	} while (high - low > 1);
	const uint8_t* e = t + head + high * 8;
	if (f32(e) < room) return none;
	const RecvFloor f = { s16(e + 4), s16(e + 6) };
	size_t size_;
	return floor_file(a, f, &size_) ? f : none;
}

typedef struct {
	int8_t way[4];              /* the next that way, by its number; -1 none */
	bool reached;
} Link;

/* MapCncConnect: a mark that says whether the next few are reached, then
 * pairs of floors side by side */
static void links(const RecvArt* a, const RecvState* now, Link l[MAPS * FLOORS]) {
	static RecvState st;
	st = *now;
	map_marks(a, &st);
	for (int i = 0; i < MAPS * FLOORS; ++i) l[i] = (Link) { { -1, -1, -1, -1 }, false };
	const uint32_t list = st.stage >= 7 ? MAP_LINKS_2 : MAP_LINKS_1;
	bool reached = false;
	for (int i = 0; i < 100; ++i) {
		const int v = u16(at(a, list + (uint32_t) i * 2, 2));
		if (v == 0xFFFF) break;
		if (v >> 8 == 0xFF) {
			reached = marked(&st, 8, v & 255);
			continue;
		}
		int map[2] = { v >> 12, v >> 4 & 15 }, fl[2] = { v >> 8 & 15, v & 15 }; /* to, from */
		if (map[0] >= MAPS || map[1] >= MAPS || fl[0] >= FLOORS || fl[1] >= FLOORS) continue;
		const int to = map[0] * FLOORS + fl[0], from = map[1] * FLOORS + fl[1];
		/* (the maps' order from left to right isn't their numbers': MapCnc) */
		static const int BETWEEN[3] = { 64, 128, 832 };
		int order[2];
		for (int k = 0; k < 2; ++k) order[k] = map[k] == 10 ? BETWEEN[fl[k] % 3] : map[k] == 2 ? 896 : map[k] * 256;
		if (order[0] == order[1]) {
			if (fl[0] < fl[1]) l[from].way[RECV_DOWN] = (int8_t) to;
			else if (fl[0] > fl[1]) l[from].way[RECV_UP] = (int8_t) to;
		} else {
			l[from].way[order[0] < order[1] ? RECV_LEFT : RECV_RIGHT] = (int8_t) to;
		}
		l[to].reached = reached;
	}
}

RecvFloor recv_floor_next(const RecvArt* a, const RecvState* st, RecvFloor f, RecvWay way) {
	Link l[MAPS * FLOORS];
	if (f.map < 0 || f.map >= MAPS || f.floor < 0 || f.floor >= FLOORS) return (RecvFloor) { -1, 0 };
	links(a, st, l);
	int i = l[f.map * FLOORS + f.floor].way[way];
	if (i < 0 && (way == RECV_LEFT || way == RECV_RIGHT)) i = l[f.map * FLOORS].way[way]; /* (an upper floor goes on from its map's first) */
	for (int n = 0; i >= 0 && n < MAPS * FLOORS; ++n) {
		if (l[i].reached) return (RecvFloor) { i / FLOORS, i % FLOORS };
		i = l[i].way[way];
	}
	return (RecvFloor) { -1, 0 };
}

/* ---- the map's picture */
RecvLook recv_look(const RecvMap* m, int w, int h, float zoom, float panX, float panZ, int pixel) {
	/* the game's: 500 / height pixels a unit, 1.174 wider, in 640 x 480;
	 * here as much of that as the hole shows, never larger than it was */
	const float fit = fminf(1, fminf((float) w / (float) pixel / 540, (float) h / (float) pixel / 400));
	const float k = 500 / m->height * (float) pixel * fit * zoom;
	return (RecvLook) { m->x + panX, m->z + panZ, k * 1.174f, k };
}

void recv_map_draw(const RecvArt* a, const RecvMap* m, const RecvLook* l, int w, int h, int pixel, uint32_t* px) {
	/* each pixel four times, by the number of its color, then their middle:
	 * no seams between two shapes of one color */
	const int W = w * 2, H = h * 2;
	static uint8_t* big;
	static size_t have;
	if ((size_t) W * H > have) {
		free(big);
		big = malloc((size_t) W * H);
		have = big ? (size_t) W * H : 0;
	}
	if (!big) return;
	uint32_t color[256];
	int colors = 35;
	for (int i = 0; i < 32; ++i) color[i] = recv_map_color(a, i, 0);
	for (int i = 0; i < 2; ++i) {
		const uint32_t c = u32(at(a, MAP_GROUND + (uint32_t) i * 4, 4));
		color[32 + i] = 0xFF000000u | (c & 0xFF) << 16 | (c & 0xFF00) | (c >> 16 & 0xFF);
	}
	color[34] = GREEN;
	memset(big, 32, (size_t) W * H);
	for (int y = 0; y < H; ++y) {
		uint8_t* row = big + (size_t) y * W;
		const int step = 32 * pixel, py = y / 2, off = h / 2 % step, offX = w / 2 % step;
		if ((py - off + step) % step < pixel) memset(row, 33, (size_t) W);
		else for (int x = offX; x < w; x += step) memset(row + x * 2, 33, (size_t) (x + pixel > w ? w - x : pixel) * 2);
	}
	/* the frame the game draws round it */
	const int in = 26 * pixel;
	for (int k = 0; k < pixel * 2; ++k) {
		const int x0 = in * 2 + k, x1 = W - 1 - in * 2 - k, y0 = in * 2 + k, y1 = H - 1 - in * 2 - k;
		if (x1 <= x0 || y1 <= y0) break;
		memset(big + (size_t) y0 * W + x0, 34, (size_t) (x1 - x0 + 1));
		memset(big + (size_t) y1 * W + x0, 34, (size_t) (x1 - x0 + 1));
		for (int y = y0; y <= y1; ++y) big[(size_t) y * W + x0] = big[(size_t) y * W + x1] = 34;
	}
	uint8_t mix[256];
	int mixed = -1;
	for (int i = 0; i < m->n; ++i) {
		const RecvTri* t = &m->tri[i];
		if (t->color >= RECV_ALIVE) continue;
		/* (a few of the game's colors are clear in part: signs, their ground
		 * seen through them: a color of its own for each mix) */
		const float solid = f32(at(a, MAP_COLORS + (uint32_t) t->color * 16, 4));
		if (solid < 0.99f && t->color != mixed) memset(mix, 0, sizeof mix), mixed = t->color;
		float X[3], Y[3];
		for (int k = 0; k < 3; ++k) X[k] = ((t->x[k] - l->x) * l->sx + (float) w / 2) * 2, Y[k] = ((t->z[k] - l->z) * l->sz + (float) h / 2) * 2;
		const float top = fminf(Y[0], fminf(Y[1], Y[2])), foot = fmaxf(Y[0], fmaxf(Y[1], Y[2]));
		for (int y = (int) fmaxf(0, ceilf(top - 0.5f)); y < H && (float) y + 0.5f < foot; ++y) {
			float lo = 1e9f, hi = -1e9f;
			const float at_ = (float) y + 0.5f;
			for (int k = 0; k < 3; ++k) {
				const int j = (k + 1) % 3;
				if ((Y[k] <= at_) == (Y[j] <= at_)) continue;
				const float x = X[k] + (at_ - Y[k]) / (Y[j] - Y[k]) * (X[j] - X[k]);
				lo = fminf(lo, x), hi = fmaxf(hi, x);
			}
			const int x0 = (int) fmaxf(0, ceilf(lo - 0.5f)), x1 = (int) fminf((float) W, ceilf(hi - 0.5f));
			if (x1 <= x0) continue;
			uint8_t* row = big + (size_t) y * W;
			if (solid >= 0.99f) {
				memset(row + x0, t->color, (size_t) (x1 - x0));
				continue;
			}
			for (int x = x0; x < x1; ++x) {
				const int under = row[x];
				if (!mix[under] && colors < 256) {
					color[colors] = 0xFF000000u;
					for (int k = 0; k < 24; k += 8) color[colors] |= (uint32_t) ((float) (color[t->color] >> k & 255) * solid + (float) (color[under] >> k & 255) * (1 - solid)) << k;
					mix[under] = (uint8_t) colors++;
				}
				if (mix[under]) row[x] = mix[under];
			}
		}
	}
	for (int y = 0; y < h; ++y) {
		const uint8_t *r0 = big + (size_t) y * 2 * W, *r1 = r0 + W;
		for (int x = 0; x < w; ++x, r0 += 2, r1 += 2) {
			if (r0[0] == r0[1] && r0[0] == r1[0] && r0[0] == r1[1]) {
				px[y * w + x] = color[r0[0]];
				continue;
			}
			const uint32_t c[4] = { color[r0[0]], color[r0[1]], color[r1[0]], color[r1[1]] };
			uint32_t rb = 0, g = 0;
			for (int k = 0; k < 4; ++k) rb += c[k] & 0xFF00FF, g += c[k] & 0xFF00;
			px[y * w + x] = 0xFF000000u | (rb >> 2 & 0xFF00FF) | (g >> 2 & 0xFF00);
		}
	}
}

void recv_own_screen(const RecvArt* a, const RecvState* st, uint32_t* px) {
	const Pic o = { 640, 480, px };
	for (int i = 0; i < 640 * 480; ++i) px[i] = 0;
	RecvPage p = { .places = st->places, .hand = st->hand };
	memcpy(p.item, st->item, sizeof p.item);
	hand_box(a, &o, &p, (RecvRect) { 332 + 24, 48, 2 * CELL_W, CELL_H });
	lighter_box(a, &o, &p, (RecvRect) { 528, 48, CELL_W, CELL_H });
	box(a, &o, BOX_LIST, 436, 120, st->places > 8, 40);
	box(a, &o, BOX_TEXT, 28, 332, false, 40);
	for (int i = RECV_LIST, c = 0; i < RECV_LIST + RECV_SLOTS && c < st->places; ++i) {
		const RecvRect r = cell_at(436, 120, c / 2, c % 2);
		blank(a, &o, r);
		if (st->item[i].id) icon(a, &o, st->item[i], r.x, r.y);
		c += recv_is_wide(a, st->item[i]) ? 2 : 1;
	}
}
