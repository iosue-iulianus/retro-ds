/* Mr. Driller: its memory, its art, and the shaft drawn as the game's own
 * routines do it (drill.h). */
#include "drill.h"
#include "disc.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* ---- the game's memory (tools/labels/T1402N.txt) */
#define PLAYER 0x8C197008u
#define SCREEN 0x8C098AD4u   /* which of the game's screens: 0x18 a run, or the demo's; changed while it's black */
#define IN_RUN 0x8C19CBFCu   /* (stays 1 after the demo, and a run left from its pause menu) */
#define PLAYERS 0x8C19B368u
#define FIRST 0x8C19B358u
#define MODE 0x8C19B36Cu
#define LENGTH 0x8C19CBC8u
#define COURSE 0x8C19CC0Cu
#define FRAMES 0x8C196420u
#define FADE 0x8C196510u     /* 5 in from black, 6 out to it, 0 none; then how far, 0 to 1 */

static uint32_t u32(const uint8_t* p) { return p[0] | (uint32_t) p[1] << 8 | (uint32_t) p[2] << 16 | (uint32_t) p[3] << 24; }
static int u16(const uint8_t* p) { return p[0] | p[1] << 8; }
static int s16(const uint8_t* p) { return (int16_t) u16(p); }

/* the lists of what lies behind the shaft, in the program: 20 bytes a level */
#define BEHIND 0x8C07B48Cu
#define LEVELS 12

bool drill_read(Emu* e, DrillState* st) {
	st->on = false;
	size_t n = 0;
	const uint8_t* ram = emu_memory(e, EMU_MEM_WRAM, &n);
	if (!ram || n < 0x1000000) return false;
#define AT(addr) (ram + ((addr) & 0xFFFFFFu))
	if (u32(AT(SCREEN)) != 0x18 || u32(AT(IN_RUN)) != 1 || u32(AT(PLAYERS)) != 1 || u32(AT(FIRST)) != PLAYER) return false;
	const uint8_t* p = AT(PLAYER);
	const uint32_t shaft = u32(p + 0x3C8);
	if (shaft < 0x8C010000u || shaft & 3 || (shaft & 0xFFFFFFu) > 0x1000000u - sizeof st->shaft) return false;
	const uint8_t* s = AT(shaft);
	for (int row = 0; row < DRILL_ROWS; ++row) {
		/* (its walls have to stand where they do: else it's being made, or isn't one) */
		if (s[(row * DRILL_COLS) * DRILL_PLACE + 0x2A] != 1 || s[(row * DRILL_COLS + 10) * DRILL_PLACE + 0x2A] != 1) return false;
	}
	st->behind = u32(p + 0x558);
	st->mode = (int) u32(AT(MODE)), st->length = (int) u32(AT(LENGTH)), st->course = (int) (u32(AT(COURSE)) % 10);
	if (st->mode < 5 || st->mode > 7) return false;
	if (st->behind ? st->behind < BEHIND || st->behind >= BEHIND + LEVELS * 20 || (st->behind - BEHIND) % 20 : st->mode != 7) return false;
	st->player = (int) u32(p), st->look = (int) u32(p + 0xD80);
	st->row = (int) u32(p + 0x328), st->depth = st->row * 5;
	st->slide = (int) u32(p + 0x344), st->shake = (int) u32(p + 0xDB4), st->way = (int) u32(p + 0xC68);
	st->opening = (int) u32(p + 0x4A0);
	st->shade = u32(p + 0x7B8);
	st->blink = u32(AT(FRAMES));
	const uint32_t fade = u32(AT(FADE)), far = u32(AT(FADE + 4));
	float part = 1;
	memcpy(&part, &far, sizeof part);
	if (!(part >= 0 && part <= 1)) part = 1;
	st->lit = fade == 5 ? (int) (part * 255) : fade == 6 ? 255 - (int) (part * 255) : 255;
	if (st->row < 0 || st->row > 100000 || st->look < 0 || st->look > 4 || abs(st->slide) > 400 || abs(st->shake) > 400) return false;
	memcpy(st->height, p + 0x55C, sizeof st->height);
	memcpy(st->shaft, s, sizeof st->shaft);
#undef AT
	return st->on = true;
}

/* ---- the disc's art */
#define PROGRAM_SIZE 939488
#define PROGRAM_CRC 0x36FF13AAu
#define PROGRAM_AT 0x8C010000u
#define SIDE 256             /* every picture used here is 256 x 256 */

typedef struct {
	uint32_t* px;            /* SIDE x SIDE, 0xAABBGGRR, clear where it's clear */
} Sheet;
typedef struct {
	short w, h;
	uint32_t* px;            /* premultiplied */
} Sprite;

#define TILE_W 50
#define TILE_H 40
#define TILES (6 * 32 + 8 + 15) /* X, four colors and the slab, 32 each; the air's, the clocks' */
#define RINGS (5 * 6)

struct DrillArt {
	uint8_t* program;
	uint8_t* pack;           /* CDATA.DAT */
	size_t packN;
	Sheet air, x, slab, digits;
	Sheet panel[4];          /* by mode */
	Sheet block[4];          /* the look in use, by color */
	int look;
	Sheet scene[2], things[2]; /* the level in use */
	int level;
	Sheet ring[5];           /* by color; 0: the X block's */
	uint32_t* tile[TILES];
	Sprite rings[RINGS];
	/* what's behind the blocks, as last drawn */
	uint32_t* back;
	int backTop, backH;
	struct { uint32_t behind, shade; int row, slide, shake, way, opening, mode, course; float height0; } of;
};

static uint32_t rgba(int r, int g, int b, int al) { return (uint32_t) r | (uint32_t) g << 8 | (uint32_t) b << 16 | (uint32_t) al << 24; }
static uint32_t color(int v, bool byBit) {
	const int a = byBit ? v >> 15 : v != 0;
	return rgba((v >> 10 & 31) * 255 / 31, (v >> 5 & 31) * 255 / 31, (v & 31) * 255 / 31, a ? 255 : 0);
}

/* something in the program, by the address it runs at: n bytes, or NULL */
static const uint8_t* prog(const DrillArt* a, uint32_t addr, size_t n) {
	if (addr < PROGRAM_AT || addr - PROGRAM_AT > PROGRAM_SIZE - n) return NULL;
	return a->program + (addr - PROGRAM_AT);
}
static float prog_f(const DrillArt* a, uint32_t addr) {
	const uint8_t* p = prog(a, addr, 4);
	const uint32_t v = p ? u32(p) : 0;
	float f;
	memcpy(&f, &v, sizeof f);
	return isfinite(f) ? f : 0;
}

/* a place in the tables of texture corners: the first, in a sheet's pixels
 * (two halves of a float each, across above) */
static void corner(const DrillArt* a, uint32_t addr, int* u, int* v) {
	const uint8_t* p = prog(a, addr, 4);
	const uint32_t w = p ? u32(p) : 0, hu = w & 0xFFFF0000u, hv = w << 16;
	float fu, fv;
	memcpy(&fu, &hu, 4), memcpy(&fv, &hv, 4);
	*u = fu >= 0 && fu < 1 ? (int) lroundf(fu * SIDE) : 0, *v = fv >= 0 && fv < 1 ? (int) lroundf(fv * SIDE) : 0;
}

/* The archive's packing: a flag byte, a token for each bit below its highest
 * one (seven, fewer at the end), the lowest first: 1 a byte as it is; 0 two
 * bytes, the high one first, 5 bits of length (0: 32) and 11 of distance back
 * (0: 2048). A flag of 0 ends it. */
static uint8_t* unpack(const uint8_t* b, size_t n, size_t* outN) {
	const size_t cap = 140000;
	uint8_t* o = malloc(cap);
	size_t i = 0, k = 0;
	while (o && i < n && b[i]) {
		for (int f = b[i++]; f > 1; f >>= 1) {
			if (f & 1) {
				if (i >= n || k >= cap) goto bad;
				o[k++] = b[i++];
			} else {
				if (i + 1 >= n) goto bad;
				const int v = b[i] << 8 | b[i + 1];
				const size_t len = v >> 11 ? v >> 11 : 32, back = v & 0x7FF ? v & 0x7FF : 2048;
				i += 2;
				if (back > k || len > cap - k) goto bad;
				for (size_t j = 0; j < len; ++j, ++k) o[k] = o[k - back];
			}
		}
	}
	*outN = k;
	return o;
bad:
	free(o);
	return NULL;
}

/* a file in the archive: a table of tables, each "olnk" */
static uint8_t* archived(const DrillArt* a, int group, int file, size_t* n) {
	size_t at = 0, size = a->packN;
	const int want[2] = { group, file };
	for (int i = 0; i < 2; ++i) {
		const uint8_t* t = a->pack + at;
		if (size < 16 || memcmp(t + 4, "olnk", 4) || want[i] < 0 || (uint32_t) want[i] >= u32(t) || 16 + (size_t) want[i] * 8 + 8 > size) return NULL;
		const size_t from = (size_t) u32(t + 8) + u32(t + 16 + want[i] * 8), len = u32(t + 20 + want[i] * 8);
		if (from > size || len > size - from) return NULL;
		at += from, size = len;
	}
	return unpack(a->pack + at, size, n);
}

/* where pixel x, y of a picture is in the Dreamcast's order */
static uint32_t twiddled(int x, int y) {
	uint32_t o = 0;
	for (int i = 0; i < 8; ++i) o |= (uint32_t) (y >> i & 1) << (2 * i) | (uint32_t) (x >> i & 1) << (2 * i + 1);
	return o;
}

/* A picture of the archive into s, by its nth palette, or by one of the
 * program's (pal, 16 colors): the Dreamcast's own kind (PVRT, 16 bits a
 * pixel), or a PlayStation's (TIM: 4 bits by a palette, or 16) with its pixels
 * in the Dreamcast's order. */
static bool sheet(const DrillArt* a, int group, int file, int nth, const uint8_t* pal, Sheet* s) {
	size_t n = 0;
	uint8_t* f = archived(a, group, file, &n);
	const uint8_t* px = NULL;
	int bits = 16;
	bool byBit = false;
	if (f && n >= 32 + SIDE * SIDE * 2 && !memcmp(f, "GBIX", 4) && !memcmp(f + 16, "PVRT", 4) && f[24] == 0 && f[25] == 1 && u16(f + 28) == SIDE && u16(f + 30) == SIDE) {
		px = f + 32, byBit = true;
	} else if (f && n > 20 && u32(f) == 0x10) {
		size_t at = 8;
		if (f[4] & 8) {
			const size_t len = u32(f + 8);
			if (len > n - 20 || len < 12 + (size_t) (nth + 1) * 32) goto out;
			if (!pal) pal = f + 20 + nth * 32;
			at += len;
		}
		bits = f[4] & 7 ? 16 : 4;
		if ((f[4] & 7) != 0 && (f[4] & 7) != 2) goto out;
		if (bits == 4 && !pal) goto out;
		if (u16(f + at + 8) * 16 != SIDE * bits || u16(f + at + 10) != SIDE || n - at < 12 + (size_t) SIDE * SIDE * bits / 8) goto out;
		px = f + at + 12;
	}
	if (px && !s->px) s->px = malloc(SIDE * SIDE * 4);
	if (px && s->px) {
		uint32_t of[16] = { 0 };
		for (int i = 0; bits == 4 && i < 16; ++i) of[i] = color(u16(pal + i * 2), false);
		for (int y = 0; y < SIDE; ++y) {
			for (int x = 0; x < SIDE; ++x) {
				const uint32_t t = twiddled(x, y);
				s->px[y * SIDE + x] = bits == 4 ? of[px[t / 2] >> (t & 1) * 4 & 15] : color(u16(px + t * 2), byBit);
			}
		}
	} else {
		px = NULL;
	}
out:
	free(f);
	return px && s->px;
}

#define BANKS 0x8C07CD9Cu    /* the palettes the game keeps: 32 bytes each, a ring's from the second on */
#define PANELS 0x8C07CF5Cu   /* the panel's: 5000 ft... by panel_of */

DrillArt* drill_art_open(const char* disc) {
	DrillArt* a = calloc(1, sizeof *a);
	if (!a) return NULL;
	size_t n = 0;
	bool ok = (a->program = disc_read_file(disc, "1ST_READ.BIN", &n)) && n == PROGRAM_SIZE && emu_crc32(0, a->program, n) == PROGRAM_CRC;
	ok = ok && (a->pack = disc_read_file(disc, "CDATA.DAT", &a->packN));
	ok = ok && sheet(a, 0, 0, 0, NULL, &a->air) && sheet(a, 0, 4, 0, NULL, &a->digits) && sheet(a, 0, 12, 0, NULL, &a->x) && sheet(a, 0, 13, 0, NULL, &a->slab);
	for (int i = 0; ok && i < 4; ++i) ok = sheet(a, 0, 14, 0, prog(a, PANELS + (uint32_t) i * 32, 32), &a->panel[i]);
	for (int i = 0; ok && i < 5; ++i) ok = sheet(a, 0, 10, 0, prog(a, BANKS + (uint32_t) i * 32, 32), &a->ring[i]);
	a->look = a->level = -1;
	if (!ok) {
		drill_art_free(a);
		return NULL;
	}
	return a;
}

void drill_art_free(DrillArt* a) {
	if (!a) return;
	free(a->air.px), free(a->x.px), free(a->slab.px), free(a->digits.px);
	for (int i = 0; i < 4; ++i) free(a->panel[i].px), free(a->block[i].px);
	for (int i = 0; i < 2; ++i) free(a->scene[i].px), free(a->things[i].px);
	for (int i = 0; i < 5; ++i) free(a->ring[i].px);
	for (int i = 0; i < TILES; ++i) free(a->tile[i]);
	for (int i = 0; i < RINGS; ++i) free(a->rings[i].px);
	free(a->back);
	free(a->pack);
	free(a->program);
	free(a);
}

/* ---- drawing: a part of a sheet, u, v and w x h of its pixels, drawn dw x dh at
 * x, y as the console's chip does (linear, at the pixels' middles) */
typedef struct {
	uint32_t* px;
	int w, h;                /* the picture; what's drawn stays right of x0 and left of x1 */
	int x0, x1;
} Canvas;
typedef enum { OVER, ADD, KEEP, LAY } Way; /* laid over; its light added; into a clear picture, premultiplied; laid over one that may be clear */

static inline uint32_t mix(uint32_t a, uint32_t b, int f) { /* f of 256 from a to b */
	const uint32_t rb = ((a & 0xFF00FF) * (uint32_t) (256 - f) + (b & 0xFF00FF) * (uint32_t) f) >> 8 & 0xFF00FF;
	const uint32_t ga = ((a >> 8 & 0xFF00FF) * (uint32_t) (256 - f) + (b >> 8 & 0xFF00FF) * (uint32_t) f) & 0xFF00FF00;
	return rb | ga;
}
static inline uint32_t over(uint32_t under, uint32_t c) { /* c premultiplied */
	const uint32_t al = c >> 24;
	if (al == 255) return c;
	if (!al) return under;
	return (c + mix(under, 0, (int) (al + (al >> 7)))) | 0xFF000000u;
}
static inline uint32_t lay(uint32_t under, uint32_t c) { /* both premultiplied */
	const uint32_t al = c >> 24;
	return al == 255 ? c : al ? c + mix(under, 0, (int) (al + (al >> 7))) : under;
}
static inline uint32_t add(uint32_t under, uint32_t c) {
	uint32_t o = 0xFF000000u;
	for (int s = 0; s < 24; s += 8) {
		const uint32_t v = (under >> s & 255) + (c >> s & 255);
		o |= (v > 255 ? 255 : v) << s;
	}
	return o;
}
static inline uint32_t times(uint32_t c, uint32_t by) { /* each part of c by by's, of 255 */
	uint32_t o = 0;
	for (int s = 0; s < 32; s += 8) o |= ((c >> s & 255) * (by >> s & 255) / 255) << s;
	return o;
}
static inline uint32_t texel(const Sheet* s, int x, int y) {
	const uint32_t c = s->px[(y < 0 ? 0 : y > SIDE - 1 ? SIDE - 1 : y) * SIDE + (x < 0 ? 0 : x > SIDE - 1 ? SIDE - 1 : x)];
	return c >> 24 ? c : 0;
}

static void part(const Canvas* c, const Sheet* s, float u, float v, float w, float h, float x, float y, float dw, float dh, uint32_t tint, Way way) {
	const int left = (int) fmaxf((float) c->x0, ceilf(x - 0.5f)), right = (int) fminf((float) c->x1, ceilf(x + dw - 0.5f));
	const int first = (int) fmaxf(0, ceilf(y - 0.5f)), last = (int) fminf((float) c->h, ceilf(y + dh - 0.5f));
	if (dw <= 0 || dh <= 0) return;
	for (int j = first; j < last; ++j) {
		const float sv = v + ((float) j + 0.5f - y) * h / dh - 0.5f;
		const int iv = (int) floorf(sv), fv = (int) ((sv - (float) iv) * 256);
		uint32_t* o = c->px + (size_t) j * c->w;
		for (int i = left; i < right; ++i) {
			const float su = u + ((float) i + 0.5f - x) * w / dw - 0.5f;
			const int iu = (int) floorf(su), fu = (int) ((su - (float) iu) * 256);
			const uint32_t t0 = texel(s, iu, iv), t1 = texel(s, iu + 1, iv), t2 = texel(s, iu, iv + 1), t3 = texel(s, iu + 1, iv + 1);
			uint32_t p = t0;
			if (t0 != t1 || t0 != t2 || t0 != t3) { /* (most of it is flat) */
				p = mix(t0, t1, fu);
				if (fv) p = mix(p, mix(t2, t3, fu), fv);
			}
			if (tint != 0xFFFFFFFFu) p = times(p, tint);
			o[i] = way == OVER ? over(o[i], p) : way == ADD ? add(o[i], p) : way == LAY ? lay(o[i], p) : p;
		}
	}
}

/* ---- the level's things (8C02B900, 8C026AC0) */
#define SCENES 0x8C07D05Cu   /* a level's picture, two sheets from here; its things, two from there */
#define THINGS 0x8C07D08Cu
#define GROUND 0x8C07EB00u   /* each level's color behind it all, 0xAARRGGBB */
#define TOWN 0x8C07B654u     /* the pieces over the first level: sheet, x, y, w, h; their corners */
#define TOWN_AT 0x8C07B6CCu
#define TOWN_PIECES 6

static bool level_sheets(DrillArt* a, int level, int scene) { /* the things of one, the picture of the other */
	if (a->level == level * 100 + scene) return true;
	a->level = -1;
	const uint8_t *s = prog(a, SCENES + (uint32_t) scene * 4, 4), *t = prog(a, THINGS + (uint32_t) level * 4, 4);
	const int first = s ? (int32_t) u32(s) : -1, things = t ? (int32_t) u32(t) : -1;
	for (int i = 0; i < 2; ++i) {
		if (first < 0 || things < 0 || !sheet(a, 1, first + i, 0, NULL, &a->scene[i]) || !sheet(a, 1, things + i, 0, NULL, &a->things[i])) return false;
	}
	a->level = level * 100 + scene;
	return true;
}

/* the game's picture has x at 1.25 of its pixels to one of the game's own */
static float across(float x) { return x * 1.25f - 40; }

static void behind(DrillArt* a, const DrillState* st, int top, const Canvas* c) {
	if (!st->behind) return; /* (space: black) */
	const int list = (int) (st->behind - BEHIND) / 20, level = st->mode == 5 ? (st->row < 1000 ? st->row / 100 : 9) : list;
	const uint8_t* g = prog(a, GROUND + (uint32_t) level * 4, 4);
	const uint32_t v = g ? u32(g) : 0, ground = rgba(v >> 16 & 255, v >> 8 & 255, v & 255, 255);
	for (int y = 0; y < c->h; ++y) {
		for (int x = c->x0; x < c->x1; ++x) c->px[y * c->w + x] = ground;
	}
	if (!level_sheets(a, list, st->mode == 6 ? st->course + 1 : level)) return;
	const int since = st->row % 100, from = ((st->row + 50) % 100 - 36) * 40 - st->slide;
	if (level == 0 && st->mode != 6) {
		/* the town over the first level, and over the town its own sky: the color of its first line */
		const float at = (float) (st->opening - st->way - 160 + st->shake - top);
		const uint32_t sky = a->scene[0].px[SIDE - 60];
		for (int y = 0; y < c->h && (float) y < at; ++y) {
			for (int x = c->x0; x < c->x1; ++x) c->px[y * c->w + x] = sky;
		}
		for (uint32_t i = 0; i < TOWN_PIECES; ++i) {
			const uint8_t* p = prog(a, TOWN + i * 20, 20);
			const uint32_t of = p ? u32(p) : 9;
			int tu, tv;
			corner(a, TOWN_AT + i * 12, &tu, &tv);
			if (of > 2) continue;
			const float w = prog_f(a, TOWN + i * 20 + 12), h = prog_f(a, TOWN + i * 20 + 16);
			part(c, of == 2 ? &a->things[0] : &a->scene[of], (float) tu, (float) tv, w, h, across(prog_f(a, TOWN + i * 20 + 4)), at + prog_f(a, TOWN + i * 20 + 8), w * 1.25f, h, 0xFFFFFFFFu, OVER);
		}
	} else if (since < 50) {
		/* the picture each other level opens with, and each course */
		const float at = (float) ((st->mode == 6 ? 552 : st->opening + 10) - from + st->shake - top);
		part(c, &a->scene[0], 0, 0, 256, 256, across(40), at, 320, 256, 0xFFFFFFFFu, OVER);
		part(c, &a->scene[1], 0, 0, 104, 256, across(296), at, 130, 256, 0xFFFFFFFFu, OVER);
	}
	/* the pipes and the lost things: their light is added */
	const uint8_t* l = prog(a, st->behind, 20);
	if (!l) return;
	const uint32_t n = u32(l), item = u32(l + 8), size = u32(l + 12), uv = u32(l + 16);
	const uint32_t tint = rgba(st->shade >> 16 & 255, st->shade >> 8 & 255, st->shade & 255, 255);
	for (uint32_t i = 0; i < n && i < DRILL_BEHIND; ++i) {
		const uint8_t* q = prog(a, item + i * 12 + 8, 4);
		const uint32_t kind = q ? u32(q) : 0;
		const uint8_t* z = kind < 1000 ? prog(a, size + kind * 12 + 8, 4) : NULL;
		const uint32_t of = z ? u32(z) : 9;
		const float w = prog_f(a, size + kind * 12), h = prog_f(a, size + kind * 12 + 4), y = st->height[i] - (float) top;
		if (of > 1 || !(y < (float) c->h) || !(y + h > 0) || w > SIDE || h > SIDE) continue;
		int u, v2;
		corner(a, uv + kind * 12, &u, &v2);
		part(c, &a->things[of], (float) u, (float) v2, w, h, across(prog_f(a, item + i * 12) + 40), y, w * 1.25f, h, tint, ADD);
	}
}

/* ---- the blocks (8C021F20) */
#define SHAPES 0x8C07C050u   /* where a block's picture is: by the sides it's joined on */
#define GOING 0x8C07C110u    /* ... as it goes by itself */
#define DRILLED 0x8C07C170u  /* ... as it's drilled */
#define AIRS 0x8C07C1D0u
#define CLOCKS 0x8C07C230u
#define LANDS 0x8C07EA1Cu    /* how far a block dips as it lands */
#define WOBBLES 0x8C07EA30u
#define RING 0x8C07C320u     /* a ring of light's place and size, by its frame */
#define RING_AT 0x8C07C380u
enum { AIR = 3, X_BLOCK = 13, BLUE = 14, YELLOW = 17, SLAB = 18 };

static uint32_t* tile(DrillArt* a, int slot, const Sheet* s, int u, int v) {
	if (!a->tile[slot] && s->px && (a->tile[slot] = calloc(TILE_W * TILE_H, 4))) {
		const Canvas c = { a->tile[slot], TILE_W, TILE_H, 0, TILE_W };
		part(&c, s, (float) u, (float) v, 40, 40, 0, 0, TILE_W, TILE_H, 0xFFFFFFFFu, KEEP);
	}
	return a->tile[slot];
}

static void put(const Canvas* c, const uint32_t* px, int w, int h, int x, int y, Way way) {
	for (int j = y < 0 ? -y : 0; j < h && y + j < c->h; ++j) {
		uint32_t* o = c->px + (size_t) (y + j) * c->w + x;
		for (int i = x < c->x0 ? c->x0 - x : 0; i < w && x + i < c->x1; ++i) {
			const uint32_t p = px[j * w + i];
			o[i] = way == ADD ? add(o[i], p) : over(o[i], p);
		}
	}
}

static int number(const DrillArt* a, uint32_t table, int i) {
	const uint8_t* p = prog(a, table + (uint32_t) i * 2, 2);
	return p ? s16(p) : 0;
}

/* The sides a place is joined on: 1 right, 2 down, 4 left, 8 up. The game
 * works them out for the rows in its picture alone, and not while it stands
 * still (8C01CC40), so here it's done for all: the same thing beside it, both
 * doing something that lets them join. */
#define JOINS 0x8C07E9BCu    /* by what a place is doing: 0x100, it can */
static bool can_join(const DrillArt* a, const uint8_t* p) {
	const uint32_t doing = u32(p);
	const uint8_t* t = doing < 16 ? prog(a, JOINS + doing * 4, 4) : NULL;
	return t && u32(t) & 0x100;
}
static int joined(const DrillArt* a, const DrillState* st, int row, int col) {
	static const int DR[] = { 0, 1, 0, -1 }, DC[] = { 1, 0, -1, 0 };
	const uint8_t* p = st->shaft[row][col];
	int sides = 0;
	for (int i = 0; i < 4 && can_join(a, p); ++i) {
		const int r = row + DR[i], c = col + DC[i];
		if (r < 0 || r >= DRILL_ROWS) continue;
		const uint8_t* q = st->shaft[r][c];
		if (u16(q + 0x2A) == u16(p + 0x2A) && can_join(a, q)) sides |= 1 << i;
	}
	return sides;
}

/* a level's blocks */
static bool look_sheets(DrillArt* a, int look) {
	if (a->look == look) return true;
	a->look = -1;
	for (int i = 32; i < 5 * 32; ++i) free(a->tile[i]), a->tile[i] = NULL;
	for (int i = 0; i < 4; ++i) if (!sheet(a, 1, 59 + look, i, NULL, &a->block[i])) return false;
	a->look = look;
	return true;
}

/* What's drawn for a place: which tile, and where: x in the game's own pixels
 * (40 a place), y in its picture's lines. False: nothing. */
typedef struct {
	const Sheet* s;
	int slot, u, v, x, y;
} Block;
static bool block(DrillArt* a, const DrillState* st, int row, int col, Block* b) {
	const uint8_t* p = st->shaft[row][col];
	const bool hidden = st->blink & 2; /* (what blinks is left out two frames of four) */
	const int kind = p[0x2A], doing = (int) u32(p);
	if (!u16(p + 0x2A) || ((int8_t) p[0x39] >= 0x11 && hidden)) return false;
	if (kind == AIR) {
		if ((int8_t) p[0x26] <= 9 && (int8_t) p[0x26] > 0 && hidden) return false;
		const bool clock = st->mode == 6 && p[0x33] >= 1 && p[0x33] <= 5;
		const int f = clock ? (p[0x33] - 1) * 3 + p[0x28] / 10 % 3 : p[0x28] >> 2 & 7;
		corner(a, (clock ? CLOCKS : AIRS) + (uint32_t) f * 12, &b->u, &b->v);
		b->s = &a->air, b->slot = 6 * 32 + (clock ? 8 : 0) + f;
	} else if (kind >= X_BLOCK && kind <= SLAB && doing != 10) {
		const int f = doing == 6 ? 16 + (p[0x39] >> 1 & 7) : doing == 8 || doing == 9 ? 24 + (p[0x37] >> 1 & 7) : joined(a, st, row, col);
		corner(a, (f < 16 ? SHAPES : f < 24 ? GOING - 16 * 12 : DRILLED - 24 * 12) + (uint32_t) f * 12, &b->u, &b->v);
		b->s = kind == X_BLOCK ? &a->x : kind == SLAB ? &a->slab : &a->block[kind - BLUE], b->slot = (kind - X_BLOCK) * 32 + f;
	} else {
		return false;
	}
	/* (the picture's first whole row is the 15th, 8 lines down) */
	b->x = col * 40 + (int16_t) u16(p + 0x16), b->y = 8 + (row - 15) * 40 + st->shake + st->slide + (int16_t) u16(p + 0x1E) - (s16(p + 0x40) >> 8);
	if (p[0x3A]) b->x += number(a, WOBBLES, p[0x3B] >> 1 & 15);
	const int land = s16(p + 0x44);
	/* (counted down after it's drawn: 6 is the frame it is set, one ahead) */
	if (land > 0 && land < 6) b->y += number(a, LANDS, 5 - land);
	return b->s->px != NULL;
}

int drill_moment(DrillArt* a, const DrillState* const* st, int n, int usual, const uint32_t* picture, int w, int h) {
	const float k = (float) h / DRILL_H;
	float best = 0, his = 0;
	int which = -1;
	for (int i = 0; i < n; ++i) {
		if (!st[i]->on || !look_sheets(a, st[i]->look)) continue;
		long off = 0;
		int seen = 0;
		for (int row = 14; row < 27; ++row) {
			for (int col = 1; col < 10; ++col) {
				/* only what isn't the same in all of them can tell */
				bool same = true;
				Block b, o;
				const bool is = block(a, st[i], row, col, &b);
				for (int j = 0; j < n && same; ++j) {
					if (j == i || !st[j]->on) continue;
					same = block(a, st[j], row, col, &o) == is && (!is || (o.x == b.x && o.y == b.y && o.slot == b.slot));
				}
				const uint32_t* t = same || !is ? NULL : tile(a, b.slot, b.s, b.u, b.v);
				for (int y = 2; t && y < TILE_H; y += 3) {
					const int py = (int) (((float) (b.y + y) + 0.5f) * k);
					for (int x = 4; x < TILE_W && py >= 0 && py < h; x += 7) {
						const uint32_t c = t[y * TILE_W + x];
						const int px = (int) ((float) w / 2 + (across((float) b.x) + (float) x + 0.5f - DRILL_W / 2.0f) * k);
						if (c >> 24 != 255 || px < 0 || px >= w) continue;
						const uint32_t g = picture[(size_t) py * w + px];
						off += abs((int) (c & 255) - (int) (g & 255)) + abs((int) (c >> 8 & 255) - (int) (g >> 8 & 255)) + abs((int) (c >> 16 & 255) - (int) (g >> 16 & 255));
						++seen;
					}
				}
			}
		}
		if (seen < 40) continue;
		const float mean = (float) off / (float) seen;
		if (i == usual) his = mean;
		if (which < 0 || mean < best) best = mean, which = i;
	}
	/* (plainly better than the usual one, or not at all) */
	return which < 0 || which == usual || (his > 0 && best > his * 0.7f) ? -1 : which;
}

static void blocks(DrillArt* a, const DrillState* st, int top, const Canvas* c) {
	if (!look_sheets(a, st->look)) return;
	/* the picture's first whole row is the 15th, 8 lines down */
	const int y0 = 8 - 15 * 40 + st->shake + st->slide - top;
	for (int row = 0; row < DRILL_ROWS; ++row) {
		if (y0 + row * 40 - 40 >= c->h || y0 + row * 40 + 80 < 0) continue;
		for (int col = 1; col < 10; ++col) {
			Block b;
			if (!block(a, st, row, col, &b)) continue;
			const int y = b.y - top;
			if (y >= c->h || y <= -TILE_H) continue;
			if (b.x % 4 == 0) {
				const uint32_t* t = tile(a, b.slot, b.s, b.u, b.v);
				if (t) put(c, t, TILE_W, TILE_H, b.x * 5 / 4 - 40, y, OVER);
			} else {
				part(c, b.s, (float) b.u, (float) b.v, 40, 40, across((float) b.x), (float) y, TILE_W, TILE_H, 0xFFFFFFFFu, OVER);
			}
		}
	}
	/* the light round what has joined, over all of them */
	for (int row = 0; row < DRILL_ROWS; ++row) {
		for (int col = 1; col < 10; ++col) {
			const uint8_t* p = st->shaft[row][col];
			const int left = p[0x39], kind = p[0x2A];
			if (left < 7 || left > 30 || kind < X_BLOCK || kind > YELLOW || (p[0] != 5 && p[0] != 6)) continue;
			const uint32_t f = (uint32_t) (30 - left) >> 2, of = (uint32_t) (kind - X_BLOCK) * 6 + f;
			const int dx = (int) prog_f(a, RING + f * 16), dy = (int) prog_f(a, RING + f * 16 + 4);
			Sprite* r = &a->rings[of];
			if (!r->px) {
				const int w = (int) (prog_f(a, RING + f * 16 + 8) * 1.25f), h = (int) prog_f(a, RING + f * 16 + 12);
				int u, v;
				corner(a, RING_AT + f * 12, &u, &v);
				if (w < 1 || h < 1 || w > SIDE || h > SIDE || !(r->px = calloc((size_t) w * h, 4))) continue;
				r->w = (short) w, r->h = (short) h;
				const Canvas rc = { r->px, w, h, 0, w };
				part(&rc, &a->ring[kind - X_BLOCK], (float) u, (float) v, 64, 64, 0, 0, (float) w, (float) h, 0xC8C8C8C8u, KEEP);
			}
			const int y = y0 + row * 40 + dy;
			if (y < c->h && y > -r->h) put(c, r->px, r->w, r->h, (col * 40 + dx) * 5 / 4 - 40, y, ADD);
		}
	}
}

/* ---- the frame (DRILL-5) */
static int panel_of(const DrillState* st) { return st->mode == 5 ? st->length ? 0 : 1 : st->mode == 6 ? 2 : 3; }

static void strip(const DrillArt* a, const DrillState* st, int top, const Canvas* c) {
	/* the color of its upper end goes on */
	for (int y = 0; y < c->h; ++y) {
		for (int x = 460; x < 490; ++x) c->px[y * c->w + x] = rgba(90, 1, 96, 255);
	}
	const Canvas on = { c->px, c->w, c->h, 460, 490 };
	for (int row = -3; row <= 15; ++row) {
		const int feet = (st->row - 21 + row) * 5, y = 8 + (row - 15) * 40 + st->slide + st->shake - top;
		if (feet < 0) continue;
		const bool named = feet % 25 == 0;
		for (int j = y; j < y + 2; ++j) {
			for (int x = named ? 475 : 480; j >= 0 && j < c->h && x < 489; ++x) c->px[j * c->w + x] = 0xFF000000u;
		}
		if (!named) continue;
		/* the number on its side, 8 lines a digit; "ft" last, a little below the line */
		char n[12];
		const int len = snprintf(n, sizeof n, "%d", feet);
		part(&on, &a->digits, 220, 100, 13, 13, 460, (float) (y - 4), 16.25f, 13, 0xFFFFFFFFu, OVER);
		for (int i = 0; i < len; ++i) part(&on, &a->digits, 240, (float) ((n[i] - '0') * 10 + 1), 10, 8, 460, (float) (y - 11 - 8 * (len - 1 - i)), 12.5f, 8, 0xFFFFFFFFu, OVER);
	}
}

static void frame_round(const DrillArt* a, const DrillState* st, int top, const Canvas* c) {
	const Sheet* p = &a->panel[panel_of(st)];
	const Canvas on = { c->px, c->w, c->h, DRILL_PANEL_X, DRILL_PANEL_X + DRILL_PANEL_W }, edge = { c->px, c->w, c->h, 0, 10 };
	const uint32_t cream = p->px[60 * SIDE + 4];
	for (int y = 0; y < c->h; ++y) {
		for (int x = 0; x < 10; ++x) c->px[y * c->w + x] = cream;
		for (int x = DRILL_PANEL_X; x < DRILL_PANEL_X + DRILL_PANEL_W; ++x) c->px[y * c->w + x] = cream;
	}
	/* its two halves: the upper one whole from the top, the wave of the lower one at the foot */
	const float w = 114, foot = 104, dw = DRILL_PANEL_W + 1;
	part(&on, p, 0, 1, w, 240, DRILL_PANEL_X, 0, dw, 240, 0xFFFFFFFFu, OVER);
	if (c->h > 240 + foot) part(&on, p, 120, 137, w, foot, DRILL_PANEL_X, (float) c->h - foot, dw, foot, 0xFFFFFFFFu, OVER);
	part(&edge, p, 239, 8, 10, 30, 0, 0, 10, 30, 0xFFFFFFFFu, OVER);
	part(&edge, p, 239, 58, 10, 30, 0, (float) c->h - 30, 10, 30, 0xFFFFFFFFu, OVER);
	strip(a, st, top, c);
}

void drill_draw(DrillArt* a, const DrillState* st, int top, int h, bool frame, uint32_t* px) {
	const Canvas all = { px, DRILL_W, h, 0, DRILL_W }, shaft = { px, DRILL_W, h, 10, 460 };
	/* what's behind moves only with the shaft: kept, and drawn again when it does */
	__typeof__(a->of) of = { st->behind, st->shade, st->row, st->slide, st->shake, st->way, st->opening, st->mode, st->course, st->height[0] };
	if (!a->back || a->backH != h) {
		free(a->back);
		a->back = malloc((size_t) DRILL_W * h * 4);
		a->backH = a->back ? h : 0, a->backTop = top + 1;
	}
	if (!a->back) return;
	if (a->backTop != top || memcmp(&of, &a->of, sizeof of)) {
		const Canvas b = { a->back, DRILL_W, h, 10, 460 };
		for (int i = 0; i < DRILL_W * h; ++i) a->back[i] = 0xFF000000u;
		behind(a, st, top, &b);
		a->of = of, a->backTop = top;
	}
	memcpy(px, a->back, (size_t) DRILL_W * h * 4);
	blocks(a, st, top, &shaft);
	if (frame) frame_round(a, st, top, &all);
}

/* ---- the title (DRILL-8): its pieces are drawn 1.25 as wide as they are */
#define TITLE_LOWER 376      /* the line its lower wave begins at; the second half's piece is 152 lines further up */

/* a piece, by the nth 16 colors of its own, or of sheet `colors`: they say by
 * themselves which are clear (the blocks' don't) */
static bool title_sheet(const DrillArt* a, int file, int colors, int nth, Sheet* s) {
	size_t n = 0, m = 0;
	uint8_t *f = archived(a, 2, file, &n), *of = colors == file ? f : archived(a, 2, colors, &m);
	if (of == f) m = n;
	const bool ok = f && of && m >= 20 + (size_t) (nth + 1) * 32 && n > 20 && u32(f) == 0x10 && (f[4] & 15) == 8 && u32(f + 8) < n && u32(f + 8) + 20 + SIDE * SIDE / 2 <= n;
	if (ok && !s->px) s->px = malloc(SIDE * SIDE * 4);
	if (ok && s->px) {
		const uint8_t *pal = of + 20 + nth * 32, *px = f + 8 + u32(f + 8) + 12;
		for (int y = 0; y < SIDE; ++y) {
			for (int x = 0; x < SIDE; ++x) {
				const uint32_t t = twiddled(x, y);
				s->px[y * SIDE + x] = color(u16(pal + (px[t / 2] >> (t & 1) * 4 & 15) * 2), true);
			}
		}
	}
	if (of != f) free(of);
	free(f);
	return ok && s->px;
}

bool drill_title(const DrillArt* a, int w, int h, float k, float ring, float wide, uint32_t* back, uint32_t* over_, uint32_t* balls) {
	Sheet top[2] = { { 0 } }, low = { 0 }, dots = { 0 }, s = { 0 }, ball = { 0 };
	const int bw = (int) (DRILL_BALL_W * k) * DRILL_BALLS, bh = (int) (DRILL_BALL_H * k);
	const Canvas b = { back, w, h, 0, w }, o = { over_, w, h, 0, w }, c = { balls, bw, bh, 0, bw };
	bool ok = title_sheet(a, 10, 10, 0, &top[0]) && title_sheet(a, 11, 10, 0, &top[1]) && title_sheet(a, 12, 12, 0, &low) && title_sheet(a, 10, 10, 1, &dots);
	if (!ok) goto out;
	const float mid = (float) w / 2;
	const int tiles = (int) (mid / (320 * k)) + 2;
	/* behind: the purple, and its dots, 70 apart across and 56 down */
	for (int i = 0; i < w * h; ++i) back[i] = dots.px[SIDE * SIDE - 1] | 0xFF000000u;
	const int across_ = (int) (mid / (70 * k)) + 7;
	for (int y = -1; y < 7; ++y) {
		for (int x = -across_; x <= across_; ++x) part(&b, &dots, 36, 164, 48, 48, mid + ((float) (35 - 320 + 70 * x) - 30) * k, ((float) (168 + 56 * (y - 1)) - 24) * k, 60 * k, 48 * k, 0xFFFFFFFFu, OVER);
	}
	memset(over_, 0, (size_t) w * h * 4);
	for (int i = -tiles; i <= tiles; ++i) {
		const float x = mid + (float) (i * 640 - 320) * k;
		part(&o, &top[0], 0, 0, 256, 158, x, 0, 320 * k, 158 * k, 0xFFFFFFFFu, LAY);
		/* (the second halves' sheets have something else at their left edge, 8 and 16 across) */
		part(&o, &top[1], 0, 0, 256, 128, x + 320 * k, 0, 320 * k, 128 * k, 0xFFFFFFFFu, LAY);
		part(&o, &top[1], 9, 128, 247, 10, x + (320 + 9 * 1.25f) * k, 128 * k, 247 * 1.25f * k, 10 * k, 0xFFFFFFFFu, LAY);
		part(&o, &low, 0, 0, 256, 104, x, TITLE_LOWER * k, 320 * k, 104 * k, 0xFFFFFFFFu, LAY);
		part(&o, &low, 17, 112, 239, 144, x + (320 + 17 * 1.25f) * k, (TITLE_LOWER - 152 + 112) * k, 239 * 1.25f * k, 144 * k, 0xFFFFFFFFu, LAY);
		part(&o, &low, 0, 178, 17, 78, x + 320 * k, (TITLE_LOWER - 152 + 178) * k, 17 * 1.25f * k, 78 * k, 0xFFFFFFFFu, LAY);
	}
	/* the two rings, a quarter a sheet, each with the middle at its inner corner */
	static const struct { short file, u, v, r; } QUARTER[8] = { { 13, 174, 174, 171 }, { 14, 0, 174, 171 }, { 15, 174, 0, 171 }, { 16, 0, 0, 171 }, { 17, 158, 158, 156 }, { 18, 0, 158, 156 }, { 19, 158, 0, 156 }, { 20, 0, 0, 156 } };
	for (int i = 0; ok && i < 8; ++i) {
		const int u = QUARTER[i].u, v = QUARTER[i].v, r = QUARTER[i].r;
		ok = title_sheet(a, QUARTER[i].file, QUARTER[i].file, 0, &s);
		for (int y = 0; ok && y < SIDE; ++y) {
			for (int x = 0; x < SIDE; ++x) {
				const int dx = 2 * (x - u) + 1, dy = 2 * (y - v) + 1;
				if (dx * dx + dy * dy > 4 * r * r) s.px[y * SIDE + x] = 0; /* (the first's corner is filled) */
			}
		}
		/* (its inner edges once more past them, for the smoothing: no seam between two) */
		for (int j = 0; ok && u && j < SIDE; ++j) s.px[j * SIDE + u] = s.px[j * SIDE + u - 1];
		for (int j = 0; ok && v && j < SIDE; ++j) s.px[v * SIDE + j] = s.px[(v - 1) * SIDE + j];
		const float rx = (float) r * wide * ring * k, ry = (float) r * ring * k, my = (float) h / 2;
		if (ok) part(&o, &s, (float) (u ? u - r : 0), (float) (v ? v - r : 0), (float) r, (float) r, u ? mid - rx : mid, v ? my - ry : my, rx, ry, 0xFFFFFFFFu, LAY);
	}
	/* the balls: one circle in six colors, and the one with a face */
	memset(balls, 0, (size_t) bw * bh * 4);
	for (int i = 0; ok && i < DRILL_BALLS; ++i) {
		const bool face = i == DRILL_BALLS - 1;
		const float x = (float) ((int) (DRILL_BALL_W * k) * i), bu = face ? 160 : 96, bv = face ? 160 : 161, side = face ? 80 : 48;
		ok = title_sheet(a, 10, 10, 2 + i, &ball);
		if (ok) part(&c, &ball, bu, bv, side, side, x + (DRILL_BALL_W - side * 1.25f) / 2 * k, (DRILL_BALL_H - side) / 2 * k, side * 1.25f * k, side * k, 0xFFFFFFFFu, KEEP);
	}
	/* (as SDL blends them: the color not yet taken down by what's clear) */
	for (int j = 0; j < 2; ++j) {
		uint32_t* p = j ? balls : over_;
		for (int i = 0, n = j ? bw * bh : w * h; i < n; ++i) {
			const uint32_t al = p[i] >> 24;
			if (!al || al == 255) continue;
			uint32_t v = p[i] & 0xFF000000u;
			for (int q = 0; q < 24; q += 8) {
				const uint32_t m = (p[i] >> q & 255) * 255 / al;
				v |= (m > 255 ? 255 : m) << q;
			}
			p[i] = v;
		}
	}
out:
	free(top[0].px), free(top[1].px), free(low.px), free(dots.px), free(s.px), free(ball.px);
	return ok;
}
