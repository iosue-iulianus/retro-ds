/* Donkey Kong Country 2's second screen (dkc2.h;
 * docs/games/donkey-kong-country-2.md, "How it's found", and
 * tools/labels/006364DB.txt for every address below). The counters, letters,
 * coins, heads and lettering are in the cartridge uncompressed; the
 * backgrounds, the title and the menu's lettering are packed (unpack). */
#include "dkc2.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define ROM_SIZE 0x400000

/* ---- the cartridge: the same place in both versions, unless in VERSIONS */
#define POSES 0xBC8000        /* 4 bytes a pose: where it is */
#define POSE_LIVES 0x20A8     /* (a pose's number is its place in that table) Diddy's head, whoever leads */
#define POSE_COIN 0x317C      /* the coins turning, eight poses each, 4 apart */
#define POSE_KREMKOIN 0x0FC8
#define POSE_DK_COIN 0x1118
#define COIN_FACE 2           /* the pose with the face to us: what a grey one shows */
#define KREMKOIN_FACE 1
#define DK_COIN_FACE 4
#define POSE_LETTERS 0x23B0   /* K O N G turning as they lie in a level, eight poses each, 0x20 apart */
#define LETTER_FACE 1
#define LETTER_REST 256       /* frames from one turn of the collected ones to the next (DKC2-12) */
#define PAL_COUNTERS 0xFD6282 /* sprite palettes, 15 colours each */
#define PAL_LIVES 0xFD6484    /* Diddy's (the game darkens it while Dixie leads) */
#define PAL_MAP 0xFD6428      /* the map's lettering, Diddy's and Dixie's heads */
#define PAL_KREMLING 0xFD6466
#define PAL_BOSS 0xFD763C
#define LETTERS 0xC02401      /* K O N G as in the row at the top, 16 x 16: the top halves, the bottom ones 0x100 on */
#define DIGITS 0xFD88CD       /* 0 to 9, 8 x 16: the top halves, the bottom ones 0x140 on */
#define BANANA 0xFD8B4D       /* the counter's banana, eight pictures: the same, 0x200 on */
#define FONT 0xFC0660         /* the map's lettering: 8 x 16, 64 bytes a picture */
#define FONT_FIRST 0x21
#define FONT_N 0x60
#define HEADS 0xFC14E0        /* the map's heads: 16 sheets of 0x400, 16 tiles a row */
#define BOSS_HEADS 0xFA443E   /* a boss's: 16 pictures of four tiles */
#define SHEETS 16
#define SMALL_DK 0xFB0000     /* the file select's coins, 16 x 16: eight pictures of four tiles */
#define SMALL_KREMKOIN 0xFB0400
#define SMALL_DK_FACE 4
#define SMALL_KREMKOIN_FACE 1
#define MENU_TILES 0xEC83A0   /* packed: the file select's treasure map, 4 bits a pixel */
#define MENU_MAP 0xEC7CF0     /* packed: 32 x 28 */
#define MENU_LETTERING 0xED5E3F /* packed: the file select's words and numbers */
#define MENU_COLOURS 0xFD3C6E /* its ten palettes, 16 colours each; the coins' are 8 and 9 */
#define PERCENT_TILE 0x5A     /* in the lettering, of 32 bytes: 5A 5B over 5D 5E */
#define COLON_TILE 0x59
#define LETTERING_PAL 3
#define TITLE_TILES 0xED0997  /* packed: the title screen, 4 bits a pixel */
#define TITLE_MAP 0xED02A1
#define TITLE_COLOURS 0xFD26AE
#define LEVELS 0xFD0000       /* 2 bytes a level: its record */
#define N_LEVELS 0xDC

typedef struct {
	const char* name;
	/* 7E0020: the island's map, a world's, a bonus room's announcement; between two screens, a message over the map */
	uint16_t island, map, announce, loading, message;
	uint32_t spots;    /* 3 bytes a spot of the maps: its kind, its record */
	uint32_t worlds;   /* 2 bytes each of the first seven worlds: its levels */
	uint32_t maps;     /* 2 bytes a map: its spots */
	uint32_t letters;  /* a byte a letter: its picture in FONT */
} Version;
static const Version VERSIONS[] = {
	{ "1.0", 0x8CBA, 0x8CC2, 0x8C9A, 0xF3A6, 0x8CAA, 0xB4CF03, 0xB4CDE1, 0xB4C216, 0xB4C46B },
	{ "1.1", 0x8CE9, 0x8CF1, 0x8CC9, 0xF3E6, 0x8CD9, 0xB4CF4B, 0xB4CE29, 0xB4C25E, 0xB4C4B3 },
};
#define ROUTINE_LEVEL 0x8608  /* 7E0020 in a level, and 7E0024 with it (the game over has another) */
#define MODE_LEVEL 0x8819
#define MODE_LOADING 0x87E1   /* a level or a room: set a frame before the routine is */

/* ---- the maps */
#define SPOTS 0x78
#define MAPS 15               /* 0 the island */
#define KIND_LEVEL 0x0E
#define KIND_BOSS 0x10
#define LOST 7                /* the Lost World, as a world */
#define LOST_MAP 10           /* its five maps, 10 to 14: behind the tolls on maps 2 to 6 */
/* the worlds the maps show (8 is a second row for 2; Krazy Kremland has 4 and 9) */
static const int8_t MAP_WORLD[MAPS] = { -1, 0, 1, 2, 3, 4, 5, 6, 1, 3, LOST, LOST, LOST, LOST, LOST };
/* where a path leaves one of Krazy Kremland's maps, and comes in on the other */
static const uint8_t CROSSING[2][2] = { { 0x52, 0x4F }, { 0x4E, 0x44 } };
#define ANTICS 0x9A           /* Animal Antics: the game keeps its bonus room with the next level's */

/* ---- the game's memory (the same in both versions) */
#define RAM_ROUTINE 0x0020
#define RAM_MODE 0x0024
#define RAM_CLOCK 0x002A      /* a frame each, stopped while paused */
#define RAM_LANGUAGE 0x0617
#define RAM_HEADS 0x0699      /* the sheet of heads the map shows now */
#define RAM_SPOT 0x06AB
#define RAM_MAP 0x06B1
#define RAM_LEVEL 0x08A8
#define RAM_LIVES 0x08BE
#define RAM_LIVES_SHOWN 0x08C0
#define RAM_BANANA_COINS 0x08CA
#define RAM_KREMKOINS 0x08CC
#define RAM_DK_COINS 0x08CE
#define RAM_TOLLS 0x08FA      /* those paid, a bit a map */
#define RAM_LETTERS 0x0902
#define RAM_PERCENT 0x0904
#define RAM_BANANAS_SHOWN 0x096B /* the counter's own, in decimal digits */
#define RAM_LIVES_TIMER 0x0973
#define RAM_LETTERS_OBJ 0x097B /* the object with the row of letters; 0 none */
#define RAM_COIN_OBJ 0x097D   /* the coin just taken's */
#define RAM_BANANAS_KEPT 0x19D8 /* in a room that counts stars: 8000 and the player's own */
#define RAM_SPOTS_STATE 0x5972 /* 2 bits a spot: 1 reached, 2 beaten by Diddy, 3 by Dixie */
#define RAM_ROOMS_WON 0x59B2  /* a bit a room */
#define RAM_DK_COINS_GOT 0x59D2 /* a bit a level */
/* an object: its place in memory and these on */
#define OBJ_FIRST 0x0DE2
#define OBJ_LAST 0x16B2
#define OBJ_TILE 0x12         /* its first tile, with 8000 while it's not drawn */
#define OBJ_STATE 0x2E
#define OBJ_LETTERS 0x42      /* the row's: a word each, across and up; 0 it isn't there */
#define LETTERS_IN_ROW 3      /* (1 and 2: the one just taken, on its way) */
#define LETTERS_ALL 5         /* all four: they flash, then fly */
#define COIN_THERE 2          /* the coin in its place at the top; a Kremkoin's own is 6 */
#define KREMKOIN_THERE 6

/* ---- the atlas */
#define ATLAS_W 512
#define ATLAS_H 640
#define MENU_W 256
#define MENU_H 224
typedef struct {
	int x, y, w, h;
	int dx, dy; /* a coin's: from the middle of the one facing us to its corner */
} Pic;
typedef struct {
	Pic turn[8], grey;
	int w, h; /* the one facing us */
} Coin;

typedef struct {
	int type, kind;       /* 0 a level, 1 a bonus room (kind not 0) or a warp's, 3 a boss, 6 an animal's */
	int exits[8], nExits;
	int start[12][2], nStarts; /* where one comes in: the start, the Star Barrel, then back from each exit but the first */
} Level;

typedef struct {
	uint8_t level;
	uint8_t spot[5], nSpots; /* (the Lost World's boss has five) */
	bool boss;
} Place;

struct Dkc2 {
	const Version* v;
	uint8_t* rom;
	uint32_t atlas[ATLAS_W * ATLAS_H];
	int penX, penY, penH; /* where the next picture goes */
	Pic font[FONT_N], letter[2][4], digit[10], banana[8], lives, percent, dot[2], head[SHEETS][DKC2_HEADS], smallDk[8], smallKremkoin[8]; /* ([1]: grey) */
	Pic letterTurn[4][8]; /* from the middle of the one facing us, as a coin's */
	Coin coin, kremkoin, dkCoin;
	struct {
		int island;             /* its spot on the island, whose name is the world's */
		Place place[DKC2_ROWS]; /* in the path's order, the boss last */
		int n;
		int longest[2];         /* its longest name, in letters: English, French */
	} world[DKC2_WORLDS];
	uint8_t room[256][DKC2_ROOMS], nRooms[256]; /* a level's bonus rooms along it */
	uint8_t spotOf[256];        /* a level's spot; 0 it has none (that one is the island's) */
	bool boss[256];
};

static const uint8_t* at(const Dkc2* d, uint32_t cpu) {
	return d->rom + (cpu & (ROM_SIZE - 1));
}
static int u16(const uint8_t* p) {
	return p[0] | p[1] << 8;
}
static int word(const Dkc2* d, uint32_t cpu) {
	return u16(at(d, cpu));
}

/* ---- packed data: half-bytes, the high one first, after a header of 39
 * bytes with what's put down most often. Into out, n at most; how many */
typedef struct {
	const uint8_t *p, *end;
	bool low;
} Stream;
static int nibble(Stream* s) {
	if (s->p >= s->end) return 0; /* (0, 0: the end) */
	int v = s->low ? *s->p++ & 15 : *s->p >> 4;
	s->low = !s->low;
	return v;
}
static int byte(Stream* s) {
	int v = nibble(s) << 4;
	return v | nibble(s);
}
static size_t unpack(const Dkc2* d, uint32_t cpu, uint8_t* out, size_t n) {
	const uint8_t* h = at(d, cpu);
	Stream s = { h + 0x27, d->rom + ROM_SIZE, false };
	size_t o = 0;
	while (o < n && s.p < s.end) {
		int op = nibble(&s), len = 1, k;
		size_t back = 0;
		switch (op) {
		case 0:
			if (!(k = nibble(&s))) return o;
			while (k-- && o < n) out[o++] = (uint8_t) byte(&s);
			continue;
		case 1: out[o++] = (uint8_t) byte(&s); continue;
		case 2:
			for (k = 0; k < 2 && o < n; ++k) out[o++] = (uint8_t) byte(&s);
			continue;
		case 3:
		case 4:
		case 5:
			len = nibble(&s) + 3;
			k = op == 3 ? byte(&s) : h[op - 3];
			while (len-- && o < n) out[o++] = (uint8_t) k;
			continue;
		case 6:
		case 15: /* two bytes of the header */
			k = op == 6 ? 5 : 7 + nibble(&s) * 2;
			for (len = 0; len < 2 && o < n; ++len) out[o++] = h[k + len];
			continue;
		case 7: out[o++] = h[3]; continue;
		case 8: out[o++] = h[4]; continue;
		/* what's already out, from `back` bytes ago */
		case 9: back = (size_t) nibble(&s) + 2, len = 2; break;
		case 10: len = nibble(&s) + 3, back = (size_t) (byte(&s) + len); break;
		case 11:
			len = nibble(&s) + 3, k = byte(&s) << 4;
			back = (size_t) ((k | nibble(&s)) + 0x103);
			break;
		case 12:
			len = nibble(&s) + 3, k = byte(&s) << 8;
			back = (size_t) (k | byte(&s));
			break;
		case 13: back = 1; break;
		case 14: back = 2, len = 2; break;
		}
		if (!back || back > o) return 0;
		for (; len-- && o < n; ++o) out[o] = out[o - back];
	}
	return o;
}

/* ---- pictures */
static uint32_t colour(int c) {
	int r = c & 31, g = c >> 5 & 31, b = c >> 10 & 31;
	r = r << 3 | r >> 2, g = g << 3 | g >> 2, b = b << 3 | b >> 2;
	return 0xFF000000u | (uint32_t) b << 16 | (uint32_t) g << 8 | (uint32_t) r;
}
/* a colour's grey, for what isn't collected (DKC2-2) */
static uint32_t grey(uint32_t c, int percent) {
	if (!(c >> 24)) return 0;
	int m = ((int) (c & 255) + (int) (c >> 8 & 255) + (int) (c >> 16 & 255)) * percent / 300 + 20;
	return 0xFF000000u | (uint32_t) m << 16 | (uint32_t) m << 8 | (uint32_t) m;
}
/* a colour so much of itself */
static uint32_t shade(uint32_t c, int percent) {
	uint32_t o = c & 0xFF000000u;
	for (int i = 0; i < 24; i += 8) {
		uint32_t v = (c >> i & 255) * (uint32_t) percent / 100;
		o |= (v > 255 ? 255 : v) << i;
	}
	return o;
}
/* a tile's pixel, four bits, planar as the console has it */
static int texel(const uint8_t* t, int x, int y) {
	int s = 7 - x;
	return (t[y * 2] >> s & 1) | (t[y * 2 + 1] >> s & 1) << 1 | (t[16 + y * 2] >> s & 1) << 2 | (t[17 + y * 2] >> s & 1) << 3;
}
/* a place for a picture of w x h, a pixel clear round it */
static Pic room_for(Dkc2* d, int w, int h) {
	if (d->penX + w + 1 > ATLAS_W) d->penX = 0, d->penY += d->penH + 1, d->penH = 0;
	Pic p = { d->penX, d->penY, w, h, 0, 0 };
	if (p.y + h > ATLAS_H) return (Pic) { 0 };
	d->penX += w + 1;
	if (h > d->penH) d->penH = h;
	return p;
}
static uint32_t* px(Dkc2* d, Pic p, int x, int y) {
	return &d->atlas[(p.y + y) * ATLAS_W + p.x + x];
}
static void tile(Dkc2* d, Pic p, int x, int y, const uint8_t* t, const uint32_t* pal) {
	for (int j = 0; j < 8; ++j)
		for (int i = 0; i < 8; ++i) {
			int v = texel(t, i, j);
			if (v && x + i < p.w && y + j < p.h) *px(d, p, x + i, y + j) = pal[v];
		}
}
static Pic greyed(Dkc2* d, Pic p, int percent) {
	Pic q = room_for(d, p.w, p.h);
	q.dx = p.dx, q.dy = p.dy;
	for (int y = 0; y < q.h; ++y)
		for (int x = 0; x < q.w; ++x) *px(d, q, x, y) = grey(*px(d, p, x, y), percent);
	return q;
}
static void palette(const Dkc2* d, uint32_t cpu, uint32_t pal[16]) { /* 15 colours, from 1 */
	pal[0] = 0;
	for (int i = 1; i < 16; ++i) pal[i] = colour(word(d, cpu + (uint32_t) (i - 1) * 2));
}
/* w x h tiles whose rows are `row` bytes apart */
static Pic block(Dkc2* d, const uint8_t* t, int w, int h, int row, const uint32_t* pal) {
	Pic p = room_for(d, w * 8, h * 8);
	for (int y = 0; y < h; ++y)
		for (int x = 0; x < w; ++x) tile(d, p, x * 8, y * 8, t + y * row + x * 32, pal);
	return p;
}
/* only what's drawn of a picture (it keeps its place in the atlas) */
static Pic trimmed(Dkc2* d, Pic p) {
	int x0 = p.w, y0 = p.h, x1 = -1, y1 = -1;
	for (int y = 0; y < p.h; ++y)
		for (int x = 0; x < p.w; ++x) {
			if (!(*px(d, p, x, y) >> 24)) continue;
			if (x < x0) x0 = x;
			if (x > x1) x1 = x;
			if (y < y0) y0 = y;
			if (y > y1) y1 = y;
		}
	return x1 < 0 ? (Pic) { 0 } : (Pic) { p.x + x0, p.y + y0, x1 - x0 + 1, y1 - y0 + 1, 0, 0 };
}

/* a pose, cut to its own size, as the first game keeps them (dkc.c). Its
 * header: how many 16 x 16 pieces, how many 8 x 8 and their first tile, how
 * many more and theirs, how many tiles follow, where the rest of them go and
 * how many; then each piece's x and y (from 128, 128), then the tiles. */
static Pic pose(Dkc2* d, int number, const uint32_t* pal) {
	const uint8_t* e = at(d, POSES + (uint32_t) number);
	const uint8_t* p = at(d, (uint32_t) (u16(e) | e[2] << 16));
	if (p - d->rom > ROM_SIZE - 0x1000) return (Pic) { 0 };
	int n[3] = { p[0], p[1], p[3] }, first[3] = { 0, p[2], p[4] }, count = p[5], from = p[6], more = p[7];
	int all = n[0] + n[1] + n[2];
	const uint8_t *xy = p + 8, *tiles = xy + all * 2;
	if (!all || (size_t) (tiles - d->rom) + (size_t) (count + more) * 32 > ROM_SIZE) return (Pic) { 0 };
	static uint32_t big[256 * 256];
	memset(big, 0, sizeof big);
	int x0 = 256, y0 = 256, x1 = -1, y1 = -1;
	/* (the console draws the first piece over the rest) */
	for (int i = all - 1; i >= 0; --i) {
		int group = i < n[0] ? 0 : i < n[0] + n[1] ? 1 : 2, k = i - (group ? n[0] : 0) - (group == 2 ? n[1] : 0);
		int size = group ? 1 : 2, t = group ? first[group] + k : k / 8 * 32 + k % 8 * 2;
		for (int j = 0; j < size * size; ++j) {
			int q = t + j % 2 + j / 2 * 16, at_ = q < count ? q : q >= from && q < from + more ? count + q - from : -1;
			if (at_ < 0) continue;
			for (int y = 0; y < 8; ++y)
				for (int x = 0; x < 8; ++x) {
					int v = texel(tiles + at_ * 32, x, y), X = xy[i * 2] + j % 2 * 8 + x, Y = xy[i * 2 + 1] + j / 2 * 8 + y;
					if (!v || X > 255 || Y > 255) continue;
					big[Y * 256 + X] = pal[v];
					if (X < x0) x0 = X;
					if (X > x1) x1 = X;
					if (Y < y0) y0 = Y;
					if (Y > y1) y1 = Y;
				}
		}
	}
	if (x1 < x0) return (Pic) { 0 };
	Pic q = room_for(d, x1 - x0 + 1, y1 - y0 + 1);
	q.dx = x0, q.dy = y0;
	for (int y = 0; y < q.h; ++y) memcpy(px(d, q, 0, y), &big[(y0 + y) * 256 + x0], (size_t) q.w * 4);
	return q;
}
/* a coin's eight poses, and the one facing us in grey */
static bool coin(Dkc2* d, Coin* c, int number, int face, const uint32_t* pal) {
	for (int i = 0; i < 8; ++i) {
		c->turn[i] = pose(d, number + i * 4, pal);
		if (!c->turn[i].w) return false;
	}
	Pic f = c->turn[face];
	c->w = f.w, c->h = f.h;
	for (int i = 0; i < 8; ++i) c->turn[i].dx -= f.dx + f.w / 2, c->turn[i].dy -= f.dy + f.h / 2;
	c->grey = greyed(d, c->turn[face], 38);
	return c->grey.w > 0;
}

/* a screen of 32 x 28 tiles, packed, into out (256 wide, `pitch` a line) */
static bool screen_of(const Dkc2* d, uint32_t tiles, uint32_t map, uint32_t colours, int percent, uint32_t* out, int pitch) {
	uint8_t* t = calloc(1, 0x8000 + 0x800);
	if (!t) return false;
	uint8_t* m = t + 0x8000;
	bool ok = unpack(d, tiles, t, 0x8000) > 0 && unpack(d, map, m, 0x800) >= 32 * 28 * 2;
	const uint8_t* cols = at(d, colours);
	for (int i = 0; ok && i < 32 * 28; ++i) {
		int e = u16(m + i * 2), pl = (e >> 10 & 7) * 16;
		const uint8_t* one = t + (e & 1023) * 32;
		for (int y = 0; y < 8; ++y)
			for (int x = 0; x < 8; ++x) {
				int v = texel(one, e & 0x4000 ? 7 - x : x, e & 0x8000 ? 7 - y : y);
				out[(i / 32 * 8 + y) * pitch + i % 32 * 8 + x] = shade(colour(u16(cols + (v ? pl + v : 0) * 2)), percent);
			}
	}
	free(t);
	return ok;
}
uint32_t* dkc2_title(const Dkc2* d, int* w, int* h) {
	uint32_t* p = calloc((size_t) MENU_W * MENU_H, 4);
	if (!p) return NULL;
	if (!screen_of(d, TITLE_TILES, TITLE_MAP, TITLE_COLOURS, 100, p, MENU_W)) {
		free(p);
		return NULL;
	}
	*w = MENU_W, *h = MENU_H;
	return p;
}

static bool make_atlas(Dkc2* d) {
	uint32_t pal[16];
	/* the file select's treasure map, darker so that what's on it stands out (DKC2-9) */
	if (!screen_of(d, MENU_TILES, MENU_MAP, MENU_COLOURS, 50, d->atlas, ATLAS_W)) return false;
	d->penY = MENU_H + 1;
	palette(d, PAL_MAP, pal);
	const uint8_t* pictures = at(d, d->v->letters);
	for (int i = 0; i < FONT_N; ++i) d->font[i] = block(d, at(d, FONT + (uint32_t) pictures[i] * 64), 1, 2, 32, pal);
	/* the percent sign and a dot, from the file select's lettering, as bright
	 * as its chosen line */
	uint8_t* t = calloc(1, 0x4000);
	if (!t || unpack(d, MENU_LETTERING, t, 0x4000) < (PERCENT_TILE + 5) * 32) {
		free(t);
		return false;
	}
	palette(d, MENU_COLOURS + LETTERING_PAL * 32 + 2, pal);
	for (int i = 1; i < 16; ++i) pal[i] = shade(pal[i], 118);
	d->percent = trimmed(d, block(d, t + PERCENT_TILE * 32, 2, 2, 3 * 32, pal));
	Pic colon = trimmed(d, block(d, t + COLON_TILE * 32, 1, 1, 0, pal));
	free(t);
	d->dot[0] = colon;
	for (int y = 0; y < colon.h; ++y) { /* (its first dot) */
		bool any = false;
		for (int x = 0; x < colon.w; ++x) any |= *px(d, colon, x, y) >> 24;
		if (!any) {
			d->dot[0].h = y;
			break;
		}
	}
	d->dot[1] = greyed(d, d->dot[0], 38);
	palette(d, PAL_COUNTERS, pal);
	for (int i = 0; i < 4; ++i) {
		d->letter[0][i] = block(d, at(d, LETTERS + (uint32_t) i * 64), 2, 2, 0x100, pal);
		d->letter[1][i] = greyed(d, d->letter[0][i], 38);
		if (!d->letter[1][i].w) return false;
		for (int k = 0; k < 8; ++k) {
			d->letterTurn[i][k] = pose(d, POSE_LETTERS + i * 0x20 + k * 4, pal);
			if (!d->letterTurn[i][k].w) return false;
		}
		Pic f = d->letterTurn[i][LETTER_FACE];
		for (int k = 0; k < 8; ++k) d->letterTurn[i][k].dx -= f.dx + f.w / 2, d->letterTurn[i][k].dy -= f.dy + f.h / 2;
	}
	for (int i = 0; i < 10; ++i) d->digit[i] = block(d, at(d, DIGITS + (uint32_t) i * 32), 1, 2, 0x140, pal);
	for (int i = 0; i < 8; ++i) d->banana[i] = block(d, at(d, BANANA + (uint32_t) i * 64), 2, 2, 0x200, pal);
	uint32_t coins[16];
	palette(d, MENU_COLOURS + 8 * 32 + 2, coins); /* (every coin's: the file select has it too) */
	if (!coin(d, &d->coin, POSE_COIN, COIN_FACE, coins) || !coin(d, &d->kremkoin, POSE_KREMKOIN, KREMKOIN_FACE, coins) || !coin(d, &d->dkCoin, POSE_DK_COIN, DK_COIN_FACE, coins)) return false;
	for (int i = 0; i < 8; ++i) d->smallDk[i] = block(d, at(d, SMALL_DK + (uint32_t) i * 128), 2, 2, 64, coins);
	palette(d, MENU_COLOURS + 9 * 32 + 2, pal);
	for (int i = 0; i < 8; ++i) d->smallKremkoin[i] = block(d, at(d, SMALL_KREMKOIN + (uint32_t) i * 128), 2, 2, 64, pal);
	palette(d, PAL_LIVES, pal);
	d->lives = pose(d, POSE_LIVES, pal);
	/* the map's heads: tiles 0, 2 and E of a sheet, a boss's apart */
	static const struct {
		int tile;
		uint32_t pal;
	} HEAD[3] = { { 0, PAL_MAP }, { 2, PAL_MAP }, { 14, PAL_KREMLING } };
	for (int i = 0; i < DKC2_HEADS; ++i) {
		palette(d, i == DKC2_BOSS ? PAL_BOSS : HEAD[i].pal, pal);
		for (int k = 0; k < SHEETS; ++k)
			d->head[k][i] = i == DKC2_BOSS ? block(d, at(d, BOSS_HEADS + (uint32_t) k * 0x80), 2, 2, 64, pal) : block(d, at(d, HEADS + (uint32_t) (k * 0x400 + HEAD[i].tile * 32)), 2, 2, 0x200, pal);
	}
	return d->lives.w && d->percent.w && d->dot[1].w && d->head[SHEETS - 1][DKC2_BOSS].w;
}

/* ---- the levels and the maps */
/* the next bytes of a level's record */
static uint32_t next(int* y, int bytes) {
	uint32_t at_ = LEVELS | (uint32_t) (*y & 0xFFFF);
	*y += bytes;
	return at_;
}
static Level level_of(const Dkc2* d, int n) {
	Level l = { .type = -1 };
	int y = n >= 0 && n < N_LEVELS ? word(d, LEVELS + (uint32_t) n * 2) : 0;
	if (!y) return l;
	int type = word(d, next(&y, 2));
	if (type > 6 || type == 4 || type == 5) return l;
	l.type = type;
	if (type == 1) l.kind = *at(d, next(&y, 1));
	next(&y, 3);
	while (word(d, LEVELS | (uint32_t) (y & 0xFFFF)) && y < 0x10000) next(&y, 3); /* (what else to load) */
	next(&y, 6);
	for (uint32_t s; *at(d, s = next(&y, 5)) != 0xFF && y < 0x10000;) {
		if (l.nStarts < 12) l.start[l.nStarts][0] = word(d, s + 1), l.start[l.nStarts++][1] = word(d, s + 3);
	}
	y -= 4;
	for (int e; (e = word(d, next(&y, 2))) < 0x8000 && l.nExits < 8;) l.exits[l.nExits++] = e;
	return l;
}
/* DKC2-5: a level's bonus rooms, as the game counts them for its "!": those
 * of its exits that lead to one. Their numbers follow the way through but in
 * one level: one that runs left to right has them where one comes back from
 * each (from an exit but the first, the place two on from the start's) */
static void find_rooms(Dkc2* d, int level) {
	Level l = level_of(d, level == ANTICS ? level + 1 : level);
	int x[DKC2_ROOMS], n = 0;
	if (l.type != 0 && l.type != 6) return;
	bool along = l.nStarts > 1;
	if (along) {
		int dx = l.start[l.nStarts - 1][0] - l.start[0][0], dy = abs(l.start[l.nStarts - 1][1] - l.start[0][1]);
		along = dx > dy * 3;
	}
	for (int i = 0; i < l.nExits && n < DKC2_ROOMS; ++i) {
		int e = l.exits[i] & 255;
		Level r = level_of(d, e);
		if (!e || r.type != 1 || !r.kind) continue;
		if (i + 1 >= l.nStarts) along = false;
		x[n] = along ? l.start[i + 1][0] : 0;
		int k = n++;
		for (; along && k && x[k - 1] > x[k]; --k) {
			int t = x[k];
			x[k] = x[k - 1], x[k - 1] = t;
			d->room[level][k] = d->room[level][k - 1];
		}
		d->room[level][k] = (uint8_t) e;
	}
	d->nRooms[level] = (uint8_t) n;
}

static uint32_t spot_at(const Dkc2* d, int spot) {
	return 0xB40000 | (uint32_t) word(d, d->v->spots + (uint32_t) spot * 3 + 1);
}
/* a spot's name in the game's own signs: its length, ">", the letters; then the same in French */
static int name_at(const Dkc2* d, int spot, bool french, char out[DKC2_NAME]) {
	out[0] = 0;
	if (spot < 0 || spot >= SPOTS) return 0;
	uint32_t a = 0xB40000 | (uint32_t) word(d, spot_at(d, spot) + 7);
	if (french) a += (uint32_t) *at(d, a) + 2;
	int n = *at(d, a);
	if (*at(d, a + 1) != '>' || n >= DKC2_NAME) return 0;
	for (int i = 0; i < n; ++i) out[i] = (char) *at(d, a + 2 + (uint32_t) i);
	out[n] = 0;
	return n;
}
static int kind_of(const Dkc2* d, int spot) {
	return *at(d, d->v->spots + (uint32_t) spot * 3);
}
static bool on_map(const Dkc2* d, int map, int spot) {
	uint32_t from = 0xB40000 | (uint32_t) word(d, d->v->maps + (uint32_t) map * 2);
	/* (each ends where the next begins; the last has five) */
	uint32_t to = map + 1 < MAPS ? 0xB40000 | (uint32_t) word(d, d->v->maps + (uint32_t) (map + 1) * 2) : from + 24;
	for (from += 14; from < to; from += 2) {
		if (word(d, from) == spot) return true;
	}
	return false;
}
/* a level's spot, put in the world's page: the boss's is last */
static bool add_place(Dkc2* d, int w, int spot) {
	int kind = kind_of(d, spot), level = word(d, spot_at(d, spot) + 9);
	char name[DKC2_NAME];
	if ((kind != KIND_LEVEL && kind != KIND_BOSS) || !level || level >= N_LEVELS || name_at(d, spot, false, name) < 2) return true;
	for (int i = 0; i < d->world[w].n; ++i) {
		Place* p = &d->world[w].place[i];
		if (p->level != level) continue;
		if (p->nSpots == 5) return false;
		p->spot[p->nSpots++] = (uint8_t) spot;
		return true;
	}
	if (d->world[w].n == DKC2_ROWS) return false;
	d->world[w].place[d->world[w].n++] = (Place) { (uint8_t) level, { (uint8_t) spot }, 1, kind == KIND_BOSS };
	d->spotOf[level] = (uint8_t) spot;
	d->boss[level] = kind == KIND_BOSS;
	for (int f = 0; f < 2; ++f) {
		int n = name_at(d, spot, f, name);
		if (n > d->world[w].longest[f]) d->world[w].longest[f] = n;
	}
	if (kind == KIND_LEVEL) find_rooms(d, level);
	return true;
}
static bool make_worlds(Dkc2* d) {
	for (int w = 0; w < LOST; ++w) {
		d->world[w].island = w;
		/* from the spot of its first level, along the paths, the nearest first */
		int first = *at(d, 0xB40000 | (uint32_t) word(d, d->v->worlds + (uint32_t) w * 2));
		int queue[SPOTS], n = 0;
		bool seen[SPOTS] = { false };
		for (int s = 0; s < SPOTS && !n; ++s) {
			bool here = false;
			for (int m = 1; m < MAPS; ++m) here |= MAP_WORLD[m] == w && on_map(d, m, s);
			if (here && kind_of(d, s) == KIND_LEVEL && word(d, spot_at(d, s) + 9) == first) queue[n++] = s, seen[s] = true;
		}
		if (!n) return false;
		for (int i = 0; i < n; ++i) {
			uint32_t r = spot_at(d, queue[i]);
			int dirs = *at(d, r + 5) & 15, next[6], k = 0;
			for (uint32_t link = r + 11; dirs; dirs &= dirs - 1, link += 4) next[k++] = word(d, link);
			for (int j = 0; j < 2; ++j) {
				if (CROSSING[j][0] == queue[i]) next[k++] = CROSSING[j][1];
			}
			for (int j = 0; j < k; ++j) {
				if (next[j] < SPOTS && !seen[next[j]]) seen[next[j]] = true, queue[n++] = next[j];
			}
		}
		for (int boss = 0; boss < 2; ++boss)
			for (int i = 0; i < n; ++i) {
				if ((kind_of(d, queue[i]) == KIND_BOSS) == boss && !add_place(d, w, queue[i])) return false;
			}
		if (!d->world[w].n || !d->world[w].place[d->world[w].n - 1].boss) return false;
	}
	d->world[LOST].island = LOST;
	for (int boss = 0; boss < 2; ++boss)
		for (int m = LOST_MAP; m < MAPS; ++m)
			for (int s = 0; s < SPOTS; ++s) {
				if (on_map(d, m, s) && (kind_of(d, s) == KIND_BOSS) == boss && !add_place(d, LOST, s)) return false;
			}
	return d->world[LOST].n == 6;
}

Dkc2* dkc2_new(const uint8_t* rom, size_t n) {
	if (n != ROM_SIZE) return NULL;
	Dkc2* d = calloc(1, sizeof *d);
	if (!d) return NULL;
	d->rom = malloc(n);
	if (!d->rom) {
		free(d);
		return NULL;
	}
	memcpy(d->rom, rom, n);
	for (size_t i = 0; i < sizeof VERSIONS / sizeof *VERSIONS; ++i) {
		char s[DKC2_NAME], l[DKC2_NAME];
		d->v = &VERSIONS[i];
		name_at(d, 0, false, s);
		name_at(d, 0x41, false, l);
		if (strcmp(s, "GANGPLANK GALLEON") || strcmp(l, "PIRATE PANIC")) continue;
		if (make_worlds(d) && make_atlas(d)) return d;
		break;
	}
	dkc2_free(d);
	return NULL;
}
void dkc2_free(Dkc2* d) {
	if (!d) return;
	free(d->rom);
	free(d);
}
const char* dkc2_version(const Dkc2* d) {
	return d->v->name;
}
const uint32_t* dkc2_atlas(const Dkc2* d, int* w, int* h) {
	*w = ATLAS_W, *h = ATLAS_H;
	return d->atlas;
}
void dkc2_pieces(const Dkc2* d, void (*piece)(const char*, int, int, int, int, int)) {
#define PIECES(name, a) \
	for (int i = 0; i < (int) (sizeof(a) / sizeof(Pic)); ++i) piece(name, i, ((const Pic*) &(a))[i].x, ((const Pic*) &(a))[i].y, ((const Pic*) &(a))[i].w, ((const Pic*) &(a))[i].h)
	PIECES("font", d->font);
	PIECES("letter", d->letter[0]);
	PIECES("letterturn", d->letterTurn); /* (K's eight, then the next's) */
	PIECES("digit", d->digit);
	PIECES("banana", d->banana);
	PIECES("lives", d->lives);
	PIECES("coin", d->coin.turn);
	PIECES("kremkoin", d->kremkoin.turn);
	PIECES("dkcoin", d->dkCoin.turn);
	PIECES("smalldk", d->smallDk);
	PIECES("smallkremkoin", d->smallKremkoin);
	PIECES("head", d->head); /* (a sheet's four, then the next's) */
	PIECES("percent", d->percent);
	PIECES("dot", d->dot[0]);
#undef PIECES
}
void dkc2_level_name(const Dkc2* d, int level, bool french, char out[DKC2_NAME]) {
	out[0] = 0;
	if (level > 0 && level < 256 && d->spotOf[level]) name_at(d, d->spotOf[level], french, out);
}
void dkc2_world_name(const Dkc2* d, int world, bool french, char out[DKC2_NAME]) {
	out[0] = 0;
	if (world >= 0 && world < DKC2_WORLDS) name_at(d, d->world[world].island, french, out);
}
int dkc2_rooms(const Dkc2* d, int level, uint8_t out[DKC2_ROOMS]) {
	memcpy(out, d->room[level & 255], DKC2_ROOMS);
	return d->nRooms[level & 255];
}
int dkc2_world_levels(const Dkc2* d, int world, Dkc2Row out[DKC2_ROWS]) {
	if (world < 0 || world >= DKC2_WORLDS) return 0;
	memset(out, 0, sizeof *out * DKC2_ROWS);
	for (int i = 0; i < d->world[world].n; ++i) out[i].level = d->world[world].place[i].level, out[i].rooms = d->nRooms[out[i].level];
	return d->world[world].n;
}

/* ---- the game's memory */
static bool bit(const uint8_t* table, int n) {
	return table[n >> 3 & 31] >> (n & 7) & 1;
}
static int spot_state(const uint8_t* w, int spot) {
	return w[RAM_SPOTS_STATE + spot / 4] >> spot % 4 * 2 & 3;
}
static int decimal(int v) { /* digits kept as digits */
	return (v >> 8 & 15) * 100 + (v >> 4 & 15) * 10 + (v & 15);
}
/* an object's place from the word that says which; 0 none */
static int object(const uint8_t* w, int ram) {
	int o = u16(w + ram);
	return o >= OBJ_FIRST && o <= OBJ_LAST ? o : 0;
}
/* a level's bonus rooms won: how many, and which along it */
static int won_of(const Dkc2* d, const uint8_t* w, int level, int* which) {
	int n = 0;
	*which = 0;
	for (int i = 0; i < d->nRooms[level]; ++i) {
		if (bit(w + RAM_ROOMS_WON, d->room[level][i])) ++n, *which |= 1 << i;
	}
	return n;
}
int dkc2_spot(const uint8_t* w) {
	return w[RAM_MAP] << 8 | w[RAM_SPOT];
}

/* the game's animations, by its own clock: each thing's picture now */
static void animate(const uint8_t* w, Dkc2State* st) {
	int f = u16(w + RAM_CLOCK);
	st->bananaPic = st->coinPic = f >> 2 & 7;
	st->smallKremPic = (f + 2) >> 2 & 7; /* (a little behind the others, as on the file select) */
	st->headPic = ((u16(w + RAM_HEADS) - (HEADS & 0xFFFF)) >> 10) & (SHEETS - 1);
	int o = object(w, RAM_LETTERS_OBJ);
	bool all = o && u16(w + o + OBJ_STATE) == LETTERS_ALL;
	/* (one turn at the game's pace, then still, facing us; still too while all four flash and fly) */
	if (st->letters && !all && f % LETTER_REST < 8 * 4) st->letterPic = f % LETTER_REST >> 2;
	if (st->page != DKC2_LEVEL || !all) return;
	if (w[o + OBJ_TILE + 1] & 0x80) st->lettersOff = 15;
	for (int i = 0; i < 4; ++i) { /* from its place in the row, 5D and 12 (hex) on, to the lives */
		int from = 0x5D + i * 0x12, x = w[o + OBJ_LETTERS + i * 2];
		if (x <= from) continue;
		int far = (x - from) * 256 / (0xE8 - from);
		st->fly[i] = far < 1 ? 1 : far > 256 ? 256 : far;
	}
}

void dkc2_state(const Dkc2* d, const uint8_t* w, int look, Dkc2Page was, Dkc2State* st) {
	memset(st, 0, sizeof *st); /* (its gaps too: pages are compared whole) */
	st->world = -1;
	const Version* v = d->v;
	int routine = u16(w + RAM_ROUTINE);
	if (routine == v->message && was == DKC2_LEVEL) return; /* (the Lost World's ending: the logo) */
	if (routine == v->loading || routine == v->message || u16(w + RAM_MODE) == MODE_LOADING) {
		st->page = DKC2_SAME;
		return;
	}
	bool level = u16(w + RAM_MODE) == MODE_LEVEL && (routine == ROUTINE_LEVEL || routine == v->announce);
	if (!level && routine != v->map && routine != v->island) return;
	st->french = u16(w + RAM_LANGUAGE) != 0;
	int kept = u16(w + RAM_BANANAS_KEPT);
	st->bananas = decimal(kept & 0x8000 ? kept & 0xFFF : u16(w + RAM_BANANAS_SHOWN));
	/* (the counter's own while it's out, as it counts; else the game's) */
	st->lives = (int16_t) u16(w + (level && u16(w + RAM_LIVES_TIMER) ? RAM_LIVES_SHOWN : RAM_LIVES));
	if (st->lives < 0) st->lives = 0;
	if (st->lives > 99) st->lives = 99;
	st->bananaCoins = w[RAM_BANANA_COINS], st->kremkoins = w[RAM_KREMKOINS], st->dkCoins = w[RAM_DK_COINS];
	if (level) {
		int l = w[RAM_LEVEL];
		if (!d->spotOf[l]) return; /* (none of the maps': the logo) */
		st->page = DKC2_LEVEL;
		st->level = l;
		st->boss = d->boss[l];
		st->rooms = d->nRooms[l];
		st->won = won_of(d, w, l, &st->which);
		if (!st->boss) st->letters = w[RAM_LETTERS] & 15, st->dk = bit(w + RAM_DK_COINS_GOT, l);
		animate(w, st);
		return;
	}
	int map = w[RAM_MAP], spot = w[RAM_SPOT];
	int k = map ? map < MAPS ? MAP_WORLD[map] : -1 : spot <= LOST ? spot : -1;
	if (k < 0) return;
	st->page = DKC2_WORLD;
	st->kongs = k;
	/* DKC2-4: a world is reached once its place on the island is, the Lost
	 * World with the first toll paid */
	int tolls = w[RAM_TOLLS] >> 2 & 31;
	for (int i = 0; i < DKC2_WORLDS; ++i) {
		if (i == k || i == 0 || (i == LOST ? tolls != 0 : spot_state(w, i) != 0)) st->worlds |= 1 << i;
	}
	if (look >= 0 && look < DKC2_WORLDS && st->worlds >> look & 1) k = look;
	st->world = k;
	st->percent = u16(w + RAM_PERCENT);
	animate(w, st);
	for (int i = 0; i < d->world[k].n; ++i) {
		const Place* p = &d->world[k].place[i];
		int state = 0;
		for (int j = 0; j < p->nSpots; ++j) {
			/* (the game marks the Lost World's levels reached from its second
			 * level on: only those behind a toll paid are. Its boss is on each) */
			bool paid = k != LOST || tolls >> (p->boss ? j : i) & 1;
			int s = paid ? spot_state(w, p->spot[j]) : 0;
			if (!s && map && spot == p->spot[j]) s = 1;
			if (s > state) state = s;
		}
		if (!state) continue;
		Dkc2Row* q = &st->row[st->nRows++];
		int which;
		q->level = p->level;
		q->head = (uint8_t) (state == 2 ? DKC2_DIDDY : state == 3 ? DKC2_DIXIE : p->boss ? DKC2_BOSS : DKC2_KREMLING);
		q->rooms = d->nRooms[p->level];
		q->won = (uint8_t) won_of(d, w, p->level, &which);
		q->which = (uint8_t) which;
		q->full = q->rooms && q->won == q->rooms;
		q->dk = !p->boss && bit(w + RAM_DK_COINS_GOT, p->level);
	}
}

/* ---- DKC2-7: the game's own counters */
int dkc2_hide(const Dkc2* d, const uint8_t* w, int rules[DKC2_HIDE][7]) {
	(void) d;
	int n = 0;
	if (u16(w + RAM_ROUTINE) != ROUTINE_LEVEL || u16(w + RAM_MODE) != MODE_LEVEL) return 0;
#define RULE(...) \
	do { \
		if (n < DKC2_HIDE) memcpy(rules[n++], (const int[7]) { __VA_ARGS__ }, sizeof rules[0]); \
	} while (0)
	/* the golden digits (tiles 1CC to 1DF) and the lives' head (1C0 to 1C3)
	 * are the counters' alone. The banana's are those of the bananas lying in
	 * the level too: it's the one just before a digit left out */
	RULE(0x1CC, 0x1DF, 218, 248, -40, 40, 0);
	RULE(0x1C0, 0x1C3, 196, 220, -40, 40, 0);
	/* (in a room that counts stars the count is there instead: that stays) */
	if (!(u16(w + RAM_BANANAS_KEPT) & 0x8000)) {
		RULE(0x1CC, 0x1DF, 24, 40, 8, 16, 0);
		RULE(0x1E0, 0x1EF, 8, 8, 8, 8, 3);
	}
	/* the row of letters, but for the one just taken while it rises */
	int o = object(w, RAM_LETTERS_OBJ);
	if (o && u16(w + o + OBJ_STATE) >= LETTERS_IN_ROW) {
		int t = u16(w + o + OBJ_TILE) & 0x1FF;
		RULE(t, t + 7, 64, 255, -40, 60, 0);
	}
	/* a coin's number, and the coin once it's beside it */
	o = object(w, RAM_COIN_OBJ);
	if (o) {
		int s = u16(w + o + OBJ_STATE), t = u16(w + o + OBJ_TILE) & 0x1FF;
		RULE(0x1CC, 0x1DF, 112, 176, -40, 40, 0);
		if (s == COIN_THERE || s == KREMKOIN_THERE) RULE(t, t + 31, 72, 176, -40, 60, 0);
	}
#undef RULE
	return n;
}

/* ---- the pages, in the screen's pixels (DKC2-9: whole ones each). The
 * sizes are for a screen of 1240 x 864, bigger on bigger ones: the lower
 * screens of the Duo (1280 x 960) and the Thor (1240 x 1080), and a quarter
 * bigger on their top ones (1920 x 1080). */
typedef struct {
	const Dkc2* d;
	Dkc2Quad* q;
	int n, w, h;
	double grow;
	int wide, left; /* no wider than a 4:3 screen, for what's spread across */
} Page;

static int size(const Page* p, int n) {
	int k = (int) (n * p->grow);
	return k < 1 ? 1 : k;
}
static void put(Page* p, Pic a, int x, int y, int k) {
	if (p->n < DKC2_QUADS && a.w) p->q[p->n++] = (Dkc2Quad) { a.x, a.y, a.w, a.h, x, y, a.w * k, a.h * k };
}
/* its middle at (cx, cy) */
static void put_mid(Page* p, Pic a, int cx, int cy, int k) {
	put(p, a, cx - a.w * k / 2, cy - a.h * k / 2, k);
}
static void put_coin(Page* p, const Coin* c, int pic, bool got, int cx, int cy, int k) {
	Pic a = got ? c->turn[pic] : c->grey;
	put(p, a, cx + a.dx * k, cy + a.dy * k, k);
}
#define FONT_H 16
/* in the map's lettering, its middle on `mid`; where it ends */
static int text(Page* p, const char* s, int x, int mid, int k) {
	for (; *s; ++s, x += 8 * k) {
		int c = (uint8_t) *s - FONT_FIRST;
		if (c >= 0 && c < FONT_N) put(p, p->d->font[c], x, mid - FONT_H * k / 2, k);
	}
	return x;
}
static void title(Page* p, const char* s, double y, int most) {
	int n = (int) strlen(s), k = size(p, most);
	while (k > 1 && n * 8 * k > p->w * 96 / 100) --k;
	text(p, s, (p->w - n * 8 * k) / 2, (int) (p->h * y) + FONT_H * k / 2, k);
}
/* the treasure map over the whole screen, cut off at its edges */
static void background(Page* p) {
	int k = (p->h + MENU_H - 1) / MENU_H, across = (p->w + MENU_W - 1) / MENU_W;
	if (across > k) k = across;
	put(p, (Pic) { 0, 0, MENU_W, MENU_H, 0, 0 }, (p->w - MENU_W * k) / 2, (p->h - MENU_H * k) / 2, k);
}
/* a number in the counters' digits; how wide */
static int number(Page* p, int n, int x, int mid, int k) {
	char s[12];
	snprintf(s, sizeof s, "%d", n);
	int i = 0;
	for (; s[i]; ++i) {
		if (p) put(p, p->d->digit[s[i] - '0'], x + i * 8 * k, mid - 8 * k, k);
	}
	return i * 8 * k;
}
/* a picture `w` wide and its number, spread round x: 0 from it on, 1 its
 * middle, 2 up to it. Where the picture's middle goes */
static int counter(Page* p, int w, int n, int x, int from, int mid, int k) {
	int all = w + 2 * k + number(NULL, n, 0, 0, k);
	x -= all * from / 2;
	number(p, n, x + w + 2 * k, mid, k);
	return x + w / 2;
}
static void bananas(Page* p, const Dkc2State* st, int x, int from, int mid, int k) {
	put_mid(p, p->d->banana[st->bananaPic], counter(p, 16 * k, st->bananas, x, from, mid, k), mid, k);
}
static void lives(Page* p, const Dkc2State* st, int x, int from, int mid, int k) {
	put_mid(p, p->d->lives, counter(p, p->d->lives.w * k, st->lives, x, from, mid, k), mid, k);
}
static void banana_coins(Page* p, const Dkc2State* st, int x, int mid, int k, int coin) {
	put_coin(p, &p->d->coin, st->coinPic, true, counter(p, p->d->coin.w * coin, st->bananaCoins, x, 1, mid, k), mid, coin);
}
static int across(const Page* p, double part) {
	return p->left + (int) (p->wide * part);
}

static void level_page(Page* p, const Dkc2State* st) {
	const Dkc2* d = p->d;
	char s[DKC2_NAME];
	dkc2_level_name(d, st->level, st->french, s);
	title(p, s, .065, 5);
	if (st->boss) { /* no letters, rooms or DK Coin: what's left is bigger, and spread out */
		int k = size(p, 9), mid = (int) (p->h * .42);
		bananas(p, st, across(p, .3), 1, mid, k);
		lives(p, st, across(p, .7), 1, mid, k);
		banana_coins(p, st, p->w / 2, (int) (p->h * .74), k, size(p, 6));
		return;
	}
	/* the letters, then the level's DK Coin */
	int a = size(p, 8), b = size(p, 4), step = 21 * a;
	int x = (p->w - (4 * 16 + 3 * 5 + 11) * a - d->dkCoin.w * b) / 2, first = x, mid = (int) (p->h * .29);
	int face = d->letterTurn[0][LETTER_FACE].w, c = (16 * a + face / 2) / face; /* (the level's are drawn bigger: turning, as near the still ones' size as whole pixels go) */
	for (int i = 0; i < 4; ++i, x += step) {
		bool got = st->letters & ~st->lettersOff & 1 << i;
		Pic t = d->letterTurn[i][(LETTER_FACE + st->letterPic) & 7];
		if (got && st->letterPic) put(p, t, x + 8 * a + t.dx * c, mid + t.dy * c, c);
		else put_mid(p, d->letter[!got][i], x + 8 * a, mid, a);
	}
	put_coin(p, &d->dkCoin, st->coinPic, st->dk, x - 5 * a + 11 * a + d->dkCoin.w * b / 2, mid, b);
	/* a Kremkoin a room */
	int gap = 6, w = (st->rooms * (d->kremkoin.w + gap) - gap) * b;
	x = (p->w - w) / 2 + d->kremkoin.w * b / 2;
	for (int i = 0; i < st->rooms; ++i, x += (d->kremkoin.w + gap) * b) put_coin(p, &d->kremkoin, st->coinPic, st->which >> i & 1, x, (int) (p->h * .555), b);
	int k = size(p, 6), foot = (int) (p->h * .83);
	bananas(p, st, across(p, .2), 1, foot, k);
	banana_coins(p, st, p->w / 2, foot, k, size(p, 5));
	lives(p, st, across(p, .8), 1, foot, k);
	/* all four taken: each flies to the lives, as in the game */
	int to = across(p, .8) - (d->lives.w * k + 2 * k + number(NULL, st->lives, 0, 0, k)) / 2 + d->lives.w * k / 2;
	for (int i = 0; i < 4; ++i) {
		int f = st->fly[i], from = first + i * step + 8 * a;
		if (f) put_mid(p, d->letter[0][i], from + (to - from) * f / 256, mid + (foot - mid) * f / 256, a + (k - a) * f / 256);
	}
}

/* the list: a head, a name with "!" and the DK mark, a Kremkoin and "2/3" */
#define LIST_NAME 22
#define LIST_MARKS 30
#define LIST_COUNT 50
typedef struct {
	int k, w, x;
} List;
static List list_of(const Page* p, const Dkc2State* st) {
	/* as wide as the world's longest name needs, reached or not: the same all along */
	int letters = p->d->world[st->world].longest[st->french];
	int w = LIST_NAME + letters * 8 + LIST_MARKS + LIST_COUNT;
	if (w < 238) w = 238;
	int k = size(p, 4);
	while (k > 1 && w * k > p->w * 95 / 100) --k;
	return (List) { k, w * k, (p->w - w * k) / 2 };
}
/* along the bottom: the lives, the three coins, how much of the game is
 * done; a dot for each world reached (DKC2-11). They stay as the list slides */
static void world_foot(Page* p, const Dkc2State* st) {
	const Dkc2* d = p->d;
	int k = size(p, 4), w = 238 * k, x = (p->w - w) / 2, mid = (int) (p->h * .9), n = 0;
	lives(p, st, x, 0, mid, k);
	banana_coins(p, st, x + w * 3 / 10, mid, k, size(p, 3));
	put_mid(p, d->smallKremkoin[st->smallKremPic], counter(p, 16 * k, st->kremkoins, x + w / 2, 1, mid, k), mid, k);
	put_mid(p, d->smallDk[st->coinPic], counter(p, 16 * k, st->dkCoins, x + w * 7 / 10, 1, mid, k), mid, k);
	char s[12];
	snprintf(s, sizeof s, "%d", st->percent);
	int end = text(p, s, x + w - ((int) strlen(s) * 8 + 1 + d->percent.w) * k, mid, k);
	put_mid(p, d->percent, end + k + d->percent.w * k / 2, mid, k);
	for (int i = 0; i < DKC2_WORLDS; ++i) n += st->worlds >> i & 1;
	if (n < 2) return;
	x = (p->w - ((n - 1) * 12 + d->dot[0].w) * k) / 2;
	for (int i = 0; i < DKC2_WORLDS; ++i) {
		if (!(st->worlds >> i & 1)) continue;
		put(p, d->dot[i != st->world], x, (int) (p->h * .965), k);
		x += 12 * k;
	}
}
static void world_list(Page* p, const Dkc2State* st) {
	const Dkc2* d = p->d;
	char s[DKC2_NAME + 4];
	dkc2_world_name(d, st->world, st->french, s);
	title(p, s, .055, 5);
	List l = list_of(p, st);
	int full = d->world[st->world].n; /* (six rows closer together, seven more so) */
	double y = full > 6 ? .2 : .235, step = full > 6 ? .097 : full > 5 ? .108 : .118;
	for (int i = 0; i < st->nRows; ++i, y += step) {
		const Dkc2Row* r = &st->row[i];
		int mid = (int) (p->h * y);
		put_mid(p, d->head[st->headPic][r->head], l.x + 8 * l.k, mid, l.k);
		dkc2_level_name(d, r->level, st->french, s);
		if (r->full) strcat(s, "!");
		int end = text(p, s, l.x + LIST_NAME * l.k, mid, l.k);
		if (r->dk) text(p, "\"@", end + 6 * l.k, mid, l.k); /* (its two halves) */
		if (!r->rooms) continue;
		snprintf(s, sizeof s, "%d/%d", r->won, r->rooms);
		text(p, s, l.x + l.w - 24 * l.k, mid, l.k);
		put_mid(p, d->smallKremkoin[SMALL_KREMKOIN_FACE], l.x + l.w - 35 * l.k, mid, l.k);
	}
}

int dkc2_layout(const Dkc2* d, const Dkc2State* st, int w, int h, Dkc2Quad* out, int* slides) {
	Page p = { .d = d, .q = out, .w = w, .h = h };
	p.grow = w / 1240.0 < h / 864.0 ? w / 1240.0 : h / 864.0;
	p.wide = w < h * 4 / 3 ? w : h * 4 / 3, p.left = (w - p.wide) / 2;
	*slides = 0;
	if (st->page != DKC2_LEVEL && st->page != DKC2_WORLD) return 0;
	background(&p);
	if (st->page == DKC2_LEVEL) level_page(&p, st), *slides = p.n;
	else {
		world_foot(&p, st);
		*slides = p.n;
		world_list(&p, st);
	}
	return p.n;
}
