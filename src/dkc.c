/* Donkey Kong Country's second screen (dkc.h; docs/games/donkey-kong-country.md,
 * "How it's found" for every address below). All its art is in the
 * cartridge uncompressed: the counters' tiles, the font, the file select's
 * background, and the sprites as the game keeps them, a "pose" each: a
 * header, where its pieces go, its tiles. */
#include "dkc.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define ROM_SIZE 0x400000

/* ---- the cartridge: the same place in every version, unless in VERSIONS */
#define POSES 0xBBCC9C        /* 4 bytes a pose: where it is */
#define POSE_RAMBI 0x2A1C     /* (a pose's number is its place in that table) */
#define POSE_ENGUARDE 0x2A20
#define POSE_EXPRESSO 0x2A18
#define POSE_WINKY 0x2A14
#define POSE_BARREL 0x1B28    /* a barrel cannon standing up */
#define POSE_BALLOON 0x0794   /* the lives' own balloon */
#define PAL_COUNTERS 0xBC86F2 /* sprite palettes, 15 colours each */
#define PAL_TOKENS 0xBC89A4
#define PAL_BARREL 0xBC872E
#define PAL_BALLOON 0xBC849A  /* Donkey's own (the game's balloon has them as the level does: darker in a cave) */
#define FONT 0xE9D6EC         /* 2 bits a pixel, from "!" in ASCII order */
#define FONT_FIRST '!'
#define FONT_LAST 'z'
#define LETTERS 0xF9E465      /* K O N G, 16 x 16 each: the top halves, then the bottom ones 0x200 on */
#define DIGITS 0xF9E825       /* 0 to 9, 8 x 16: the same */
#define BANANA 0xF9EC65       /* the counter's banana's fifth picture of eight: the same */
#define HEADS 0xC20A80        /* the map's sprites, as in video memory from tile 40 */
#define HEAD_COLOURS 0xF9BF03 /* the map's eight sprite palettes, 16 colours each */
#define MENU_TILES 0xC96A77   /* the file select's background: 2 bits a pixel */
#define MENU_COLOURS 0xF9D463
#define TITLE_TILES 0xEF0700  /* the title screen: one layer, 4 bits a pixel */
#define TITLE_MAP 0xEF0000    /* 32 x 28 */
#define TITLE_COLOURS 0xF9B4A3

typedef struct {
	const char* name;
	uint16_t map, level, busy; /* 7E001C on a map; in a level; in the middle of a level's frame */
	uint32_t names;    /* which name each place has, a byte a place; the names' pointers 0x168 on */
	uint32_t rooms;    /* a byte a level: its bonus rooms plus one; 0 a boss, or no level */
	uint32_t paths;    /* 3 bytes each: a level, the two spots its beating joins; 0 ends them */
	uint32_t maps;     /* which map each place is on, a byte a place: 0 the island (or none), then two a world */
	uint32_t menuMap;  /* the file select's background, 32 x 28 */
} Version;
static const Version VERSIONS[] = {
	{ "1.0", 0xE6B1, 0x80AB, 0xA980, 0xB8A07A, 0xFCC288, 0xB89853, 0xFCF44B, 0xEF7FBE },
	{ "1.1", 0xE6B2, 0x80A9, 0xA977, 0xB8A07D, 0xFCC288, 0xB89856, 0xFCF44B, 0xEF7FBE },
	{ "1.2", 0xE677, 0x80A9, 0xA98E, 0xB8A19C, 0xFCC2B8, 0xB89986, 0xFCF47B, 0xD20000 },
};
#define NAME_POINTERS 0x168
#define N_NAMES 50

/* ---- the game's memory (tools/labels/, the same in every version) */
#define RAM_ROUTINE 0x001C
#define RAM_PLACE 0x003E
#define RAM_BANANAS_SHOWN 0x0529 /* the counter's own, counting up to RAM_BANANAS */
#define RAM_BANANAS_KEPT 0x0559 /* the player's own, set aside during an animal's bonus */
#define RAM_LEVEL 0x0563
#define RAM_WINKY 0x0571
#define RAM_EXPRESSO 0x0572
#define RAM_RAMBI 0x0573
#define RAM_ENGUARDE 0x0574
#define RAM_LIVES 0x0575
#define RAM_LIVES_SHOWN 0x0577
#define RAM_BANANAS 0x057B
#define RAM_LETTERS 0x057F
#define RAM_FLAGS 0x0583
/* the game's objects: 58 slots, a word each (its own 26, then 32 more for
 * what needs less, the row of letters among them) */
#define SLOTS 58
#define OBJ_TILE 0x0C69
#define OBJ_KIND 0x0D45
#define OBJ_STATE 0x1029
#define KIND_LETTER 0x41      /* a letter of the row at the top */
#define LETTER_RISING 5       /* just picked up, on its way there */
#define KIND_TOKEN 0x45
#define TOKEN_RISING 1        /* the same */
#define TOKEN_ROW 2           /* the row of tokens at the top */
#define RAM_PLACE_FLAGS 0x1E15
#define PLACE_ANIMAL_BONUS 0x0400 /* its own count is on the bananas' counter */
#define RAM_LIVES_OBJ 0x1E25  /* the lives' balloon's slot, 0 when it isn't there */

#define PLACE_CREDITS 0x5E    /* a room to the game, still in the level last entered */
#define SPOT_GALLEON 0x68     /* Gang-Plank Galleon: a boss, in no world */
#define WORLDS 6

/* ---- the atlas */
#define ATLAS_W 512
#define ATLAS_H 512
#define MENU_W 256
#define MENU_H 224
typedef struct {
	int x, y, w, h;
} Pic;

struct Dkc {
	const Version* v;
	uint8_t* rom;
	uint32_t atlas[ATLAS_W * ATLAS_H];
	int penX, penY, penH; /* where the next picture goes */
	Pic font[2][FONT_LAST - FONT_FIRST + 1], letter[2][4], digit[10], banana, balloon, barrel, token[2][4], head[3]; /* ([1]: grey) */
	struct {
		uint8_t island;             /* its spot on the island's map, whose name is the world's */
		uint8_t level[DKC_ROWS];    /* its levels in the path's order, the boss last */
		int n;
	} world[WORLDS];
	int8_t spotWorld[256];          /* each spot's world, on its own map or the island's; -1 none */
	uint8_t levelOf[256];           /* the level or boss a map's spot begins; 0 none (a shop, a world). Reptile
	                                 * Rumble has two spots: from the first the game calls it that, not 01 */
};

static const uint8_t* at(const Dkc* d, uint32_t cpu) {
	return d->rom + (cpu & (ROM_SIZE - 1));
}
static int u16(const uint8_t* p) {
	return p[0] | p[1] << 8;
}

/* ---- pictures */
static uint32_t colour(int c) {
	int r = c & 31, g = c >> 5 & 31, b = c >> 10 & 31;
	r = r << 3 | r >> 2, g = g << 3 | g >> 2, b = b << 3 | b >> 2;
	return 0xFF000000u | (uint32_t) b << 16 | (uint32_t) g << 8 | (uint32_t) r;
}
/* a colour's grey, for what isn't collected (DKC-2) */
static uint32_t grey(uint32_t c, int percent) {
	if (!(c >> 24)) return 0;
	int m = ((int) (c & 255) + (int) (c >> 8 & 255) + (int) (c >> 16 & 255)) * percent / 300 + 20;
	return 0xFF000000u | (uint32_t) m << 16 | (uint32_t) m << 8 | (uint32_t) m;
}
/* a tile's pixel, planar as the console has it */
static int texel(const uint8_t* t, int bpp, int x, int y) {
	int s = 7 - x, v = (t[y * 2] >> s & 1) | (t[y * 2 + 1] >> s & 1) << 1;
	if (bpp == 4) v |= (t[16 + y * 2] >> s & 1) << 2 | (t[17 + y * 2] >> s & 1) << 3;
	return v;
}
/* a place for a picture of w x h, a pixel clear round it */
static Pic room_for(Dkc* d, int w, int h) {
	if (d->penX + w + 1 > ATLAS_W) d->penX = 0, d->penY += d->penH + 1, d->penH = 0;
	Pic p = { d->penX, d->penY, w, h };
	if (p.y + h > ATLAS_H) return (Pic) { 0, 0, 0, 0 };
	d->penX += w + 1;
	if (h > d->penH) d->penH = h;
	return p;
}
static uint32_t* px(Dkc* d, Pic p, int x, int y) {
	return &d->atlas[(p.y + y) * ATLAS_W + p.x + x];
}
static void tile(Dkc* d, Pic p, int x, int y, const uint8_t* t, int bpp, const uint32_t* pal) {
	for (int j = 0; j < 8; ++j)
		for (int i = 0; i < 8; ++i) {
			int v = texel(t, bpp, i, j);
			if (v && x + i >= 0 && x + i < p.w && y + j >= 0 && y + j < p.h) *px(d, p, x + i, y + j) = pal[v];
		}
}
static Pic greyed(Dkc* d, Pic p, int percent) {
	Pic q = room_for(d, p.w, p.h);
	for (int y = 0; y < q.h; ++y)
		for (int x = 0; x < q.w; ++x) *px(d, q, x, y) = grey(*px(d, p, x, y), percent);
	return q;
}
static void palette(const Dkc* d, uint32_t cpu, uint32_t pal[16]) { /* 15 colours, from 1 */
	pal[0] = 0;
	for (int i = 1; i < 16; ++i) pal[i] = colour(u16(at(d, cpu + (uint32_t) (i - 1) * 2)));
}
/* w x h tiles whose rows are `row` bytes apart */
static Pic block(Dkc* d, uint32_t cpu, int w, int h, uint32_t row, const uint32_t* pal) {
	Pic p = room_for(d, w * 8, h * 8);
	for (int y = 0; y < h; ++y)
		for (int x = 0; x < w; ++x) tile(d, p, x * 8, y * 8, at(d, cpu + (uint32_t) y * row + (uint32_t) x * 32), 4, pal);
	return p;
}

/* a pose, cut to its own size. Its header: how many 16 x 16 pieces, how
 * many 8 x 8 and their first tile, how many more and theirs, how many tiles
 * follow, where the rest of them go and how many; then each piece's x and y
 * (from 128, 128), then the tiles. */
static Pic pose(Dkc* d, int number, const uint32_t* pal) {
	const uint8_t* e = at(d, POSES + (uint32_t) number);
	const uint8_t* p = at(d, (uint32_t) (u16(e) | e[2] << 16));
	int n[3] = { p[0], p[1], p[3] }, first[3] = { 0, p[2], p[4] }, count = p[5], from = p[6], more = p[7];
	int all = n[0] + n[1] + n[2];
	const uint8_t *xy = p + 8, *tiles = xy + all * 2;
	if (!all || (size_t) (tiles - d->rom) + (size_t) (count + more) * 32 > ROM_SIZE) return (Pic) { 0, 0, 0, 0 };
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
					int v = texel(tiles + at_ * 32, 4, x, y), X = xy[i * 2] + j % 2 * 8 + x, Y = xy[i * 2 + 1] + j / 2 * 8 + y;
					if (!v || X > 255 || Y > 255) continue;
					big[Y * 256 + X] = pal[v];
					if (X < x0) x0 = X;
					if (X > x1) x1 = X;
					if (Y < y0) y0 = Y;
					if (Y > y1) y1 = Y;
				}
		}
	}
	if (x1 < x0) return (Pic) { 0, 0, 0, 0 };
	Pic q = room_for(d, x1 - x0 + 1, y1 - y0 + 1);
	for (int y = 0; y < q.h; ++y) memcpy(px(d, q, 0, y), &big[(y0 + y) * 256 + x0], (size_t) q.w * 4);
	return q;
}

uint32_t* dkc_title(const Dkc* d, int* w, int* h) {
	uint32_t* p = malloc((size_t) MENU_W * MENU_H * 4);
	if (!p) return NULL;
	const uint8_t *m = at(d, TITLE_MAP), *cols = at(d, TITLE_COLOURS);
	for (int i = 0; i < 32 * 28; ++i) {
		int e = u16(m + i * 2), pl = (e >> 10 & 7) * 16;
		const uint8_t* t = at(d, TITLE_TILES + (uint32_t) (e & 1023) * 32);
		for (int y = 0; y < 8; ++y)
			for (int x = 0; x < 8; ++x) {
				int v = texel(t, 4, e & 0x4000 ? 7 - x : x, e & 0x8000 ? 7 - y : y);
				p[(i / 32 * 8 + y) * MENU_W + i % 32 * 8 + x] = colour(u16(cols + (v ? pl + v : 0) * 2));
			}
	}
	*w = MENU_W, *h = MENU_H;
	return p;
}

static bool make_atlas(Dkc* d) {
	uint32_t pal[16];
	/* the file select's background: each tile of its map in its own four colours */
	Pic menu = { 0, 0, MENU_W, MENU_H };
	const uint8_t *m = at(d, d->v->menuMap), *cols = at(d, MENU_COLOURS);
	for (int i = 0; i < 32 * 28; ++i) {
		int e = u16(m + i * 2), pl = (e >> 10 & 7) * 4;
		const uint8_t* t = at(d, MENU_TILES + (uint32_t) (e & 1023) * 16);
		for (int y = 0; y < 8; ++y)
			for (int x = 0; x < 8; ++x) {
				int v = texel(t, 2, e & 0x4000 ? 7 - x : x, e & 0x8000 ? 7 - y : y);
				*px(d, menu, i % 32 * 8 + x, i / 32 * 8 + y) = colour(u16(cols + (v ? pl + v : 0) * 2));
			}
	}
	d->penY = MENU_H + 1;
	/* the font: white, its shade black */
	const uint32_t ink[4] = { 0, 0xFFFFFFFFu, 0xFF000000u, 0 };
	for (int i = 0; i <= FONT_LAST - FONT_FIRST; ++i) {
		d->font[0][i] = room_for(d, 8, 8);
		tile(d, d->font[0][i], 0, 0, at(d, FONT + (uint32_t) i * 16), 2, ink);
	}
	for (int i = 0; i <= FONT_LAST - FONT_FIRST; ++i) d->font[1][i] = greyed(d, d->font[0][i], 50);
	palette(d, PAL_COUNTERS, pal);
	for (int i = 0; i < 4; ++i) {
		d->letter[0][i] = block(d, LETTERS + (uint32_t) i * 64, 2, 2, 0x200, pal);
		d->letter[1][i] = greyed(d, d->letter[0][i], 30);
	}
	for (int i = 0; i < 10; ++i) d->digit[i] = block(d, DIGITS + (uint32_t) i * 32, 1, 2, 0x200, pal);
	d->banana = block(d, BANANA, 2, 2, 0x200, pal);
	palette(d, PAL_BALLOON, pal);
	d->balloon = pose(d, POSE_BALLOON, pal);
	palette(d, PAL_BARREL, pal);
	d->barrel = pose(d, POSE_BARREL, pal);
	palette(d, PAL_TOKENS, pal);
	static const int TOKENS[4] = { POSE_RAMBI, POSE_ENGUARDE, POSE_EXPRESSO, POSE_WINKY };
	for (int i = 0; i < 4; ++i) {
		d->token[0][i] = pose(d, TOKENS[i], pal);
		d->token[1][i] = greyed(d, d->token[0][i], 30);
		if (!d->token[1][i].w) return false;
	}
	/* the map's heads: tiles 46, 40 and 42, in palettes 7, 6 and 6 */
	static const int HEAD[3][2] = { { 6, 7 }, { 0, 6 }, { 2, 6 } };
	for (int i = 0; i < 3; ++i) {
		palette(d, HEAD_COLOURS + (uint32_t) HEAD[i][1] * 32 + 2, pal);
		d->head[i] = block(d, HEADS + (uint32_t) HEAD[i][0] * 32, 2, 2, 0x200, pal);
	}
	return d->balloon.w && d->barrel.w && d->head[2].w;
}

/* ---- the worlds, from the paths each level's beating opens */
static int rooms_byte(const Dkc* d, int level) {
	return at(d, d->v->rooms)[level];
}
static void name_at(const Dkc* d, int place, char out[DKC_NAME]) {
	out[0] = 0;
	int i = at(d, d->v->names)[place & 255];
	if (i <= 0 || i >= N_NAMES) return;
	const uint8_t* s = at(d, (d->v->names & 0xFF0000) | (uint32_t) u16(at(d, d->v->names + NAME_POINTERS + (uint32_t) i * 2)));
	int n = 0;
	for (; n < DKC_NAME - 1; ++n) {
		out[n] = (char) (s[n] & 127);
		if (s[n] & 128) {
			++n;
			break;
		}
	}
	out[n] = 0;
}
static int root(const int* up, int s) {
	while (up[s] != s) s = up[s];
	return s;
}
static bool make_worlds(Dkc* d) {
	const uint8_t* p = at(d, d->v->paths);
	int up[256], n = 0;
	for (int i = 0; i < 256; ++i) up[i] = i, d->spotWorld[i] = -1;
	while (n < 128 && p[n * 3]) {
		up[root(up, p[n * 3 + 1])] = root(up, p[n * 3 + 2]);
		d->levelOf[p[n * 3]] = p[n * 3];
		++n;
	}
	/* the island's spots are joined to Gang-Plank Galleon's; each path there
	 * is opened by a boss, and leads on from that boss's world */
	int island = root(up, SPOT_GALLEON), w = 0;
	d->levelOf[SPOT_GALLEON] = SPOT_GALLEON;
	/* a level's other spot has its name */
	const uint8_t* names = at(d, d->v->names);
	for (int i = 0; i < n * 2; ++i) {
		int s = p[i / 2 * 3 + 1 + i % 2];
		for (int k = 0; k < n && !d->levelOf[s]; ++k) {
			if (names[p[k * 3]] == names[s]) d->levelOf[s] = p[k * 3];
		}
	}
	for (int i = 0; i < n; ++i) {
		const uint8_t* q = p + i * 3;
		if (root(up, q[1]) != island || rooms_byte(d, q[0])) continue; /* (Kongo Jungle's own first step is opened by a level) */
		if (w == WORLDS) return false;
		int r = root(up, q[0]);
		d->world[w].island = q[1];
		d->spotWorld[q[1]] = (int8_t) w;
		for (int s = 0; s < 256; ++s) {
			if (root(up, s) == r) d->spotWorld[s] = (int8_t) w;
		}
		for (int k = 0; k < n; ++k) {
			int l = p[k * 3];
			bool had = root(up, l) != r;
			for (int j = 0; j < d->world[w].n; ++j) had |= d->world[w].level[j] == l;
			if (had) continue;
			if (d->world[w].n == DKC_ROWS - 1) return false;
			d->world[w].level[d->world[w].n++] = (uint8_t) l;
		}
		++w;
	}
	/* (the spot before Kongo Jungle's on the island's map: the same world) */
	for (int i = 0; i < n; ++i) {
		if (root(up, p[i * 3 + 1]) == island && d->spotWorld[p[i * 3 + 1]] < 0) d->spotWorld[p[i * 3 + 1]] = d->spotWorld[p[i * 3 + 2]];
	}
	/* a map's other places: the bends of three of Kongo Jungle's paths (70 to
	 * 73), where the Kongs are for a moment as they walk */
	const uint8_t* maps = at(d, d->v->maps);
	int8_t of[256];
	memset(of, -1, sizeof of);
	for (int s = 0; s < 256; ++s) {
		if (maps[s] && d->spotWorld[s] >= 0) of[maps[s]] = d->spotWorld[s];
	}
	for (int s = 0; s < 256; ++s) {
		if (maps[s] && d->spotWorld[s] < 0) d->spotWorld[s] = of[maps[s]];
	}
	return w == WORLDS;
}

Dkc* dkc_new(const uint8_t* rom, size_t n) {
	if (n != ROM_SIZE) return NULL;
	Dkc* d = calloc(1, sizeof *d);
	if (!d) return NULL;
	d->rom = malloc(n);
	if (!d->rom) {
		free(d);
		return NULL;
	}
	memcpy(d->rom, rom, n);
	for (size_t i = 0; i < sizeof VERSIONS / sizeof *VERSIONS; ++i) {
		char s[DKC_NAME], g[DKC_NAME];
		d->v = &VERSIONS[i];
		name_at(d, 0x16, s);
		name_at(d, SPOT_GALLEON, g);
		if (strcmp(s, "Jungle Hijinxs") || strcmp(g, "Gang-Plank Galleon") || rooms_byte(d, 0x16) != 3 || at(d, d->v->paths)[0] != 0x16) continue;
		if (!make_worlds(d) || !make_atlas(d)) break;
		return d;
	}
	dkc_free(d);
	return NULL;
}
void dkc_free(Dkc* d) {
	if (!d) return;
	free(d->rom);
	free(d);
}
const char* dkc_version(const Dkc* d) {
	return d->v->name;
}
const uint32_t* dkc_atlas(const Dkc* d, int* w, int* h) {
	*w = ATLAS_W, *h = ATLAS_H;
	return d->atlas;
}
void dkc_pieces(const Dkc* d, void (*piece)(const char*, int, int, int, int, int)) {
#define PIECES(name, a) \
	for (int i = 0; i < (int) (sizeof(a) / sizeof(Pic)); ++i) piece(name, i, ((const Pic*) &(a))[i].x, ((const Pic*) &(a))[i].y, ((const Pic*) &(a))[i].w, ((const Pic*) &(a))[i].h)
	PIECES("letter", d->letter[0]);
	PIECES("digit", d->digit);
	PIECES("banana", d->banana);
	PIECES("balloon", d->balloon);
	PIECES("barrel", d->barrel);
	PIECES("token", d->token[0]);
	PIECES("head", d->head);
	PIECES("font", d->font[0]);
#undef PIECES
}
void dkc_level_name(const Dkc* d, int level, char out[DKC_NAME]) {
	name_at(d, level, out);
}
void dkc_world_name(const Dkc* d, int world, char out[DKC_NAME]) {
	out[0] = 0;
	if (world >= 0 && world < WORLDS) name_at(d, d->world[world].island, out);
}

/* ---- the game's memory */
/* DKC-5: the rooms found of a level's flags (01 beaten, 02 to 40 a room
 * each, 80 Diddy in front as it was beaten) */
static int found_of(int flags) {
	int n = 0;
	for (int b = 0x02; b <= 0x40; b <<= 1) n += (flags & b) != 0;
	return n;
}

void dkc_state(const Dkc* d, const uint8_t* w, DkcState* st) {
	memset(st, 0, sizeof *st); /* (its gaps too: pages are compared whole) */
	int routine = u16(w + RAM_ROUTINE);
	st->world = -1;
	int shown = u16(w + RAM_BANANAS_SHOWN), now = u16(w + RAM_BANANAS);
	st->bananas = shown < now ? shown : now; /* (as the game's counter counts them up) */
	/* (the counter's own while its balloon is out, as it counts; else the game's) */
	st->lives = (int8_t) w[u16(w + RAM_LIVES_OBJ) ? RAM_LIVES_SHOWN : RAM_LIVES];
	if (st->lives < 0) st->lives = 0;
	if (st->lives > 99) st->lives = 99;
	if (routine == d->v->level || routine == d->v->busy) {
		int l = d->levelOf[w[RAM_LEVEL]];
		if (!l || w[RAM_PLACE] == PLACE_CREDITS) return;
		st->page = DKC_LEVEL;
		st->level = l;
		if (u16(w + RAM_PLACE_FLAGS) & PLACE_ANIMAL_BONUS) st->bananas = u16(w + RAM_BANANAS_KEPT);
		int r = rooms_byte(d, l);
		st->boss = !r;
		st->rooms = r > 1 ? r - 1 : 0;
		st->found = st->rooms ? found_of(w[RAM_FLAGS + l]) : 0;
		if (!st->boss) {
			int k = w[RAM_LETTERS];
			/* (all four taken: the game clears them and sets 10, till the level is left) */
			st->letters = k & 0x10 ? 15 : k & 15;
		}
		st->tokens[DKC_RAMBI] = w[RAM_RAMBI], st->tokens[DKC_ENGUARDE] = w[RAM_ENGUARDE];
		st->tokens[DKC_EXPRESSO] = w[RAM_EXPRESSO], st->tokens[DKC_WINKY] = w[RAM_WINKY];
		return;
	}
	if (routine != d->v->map) return;
	int spot = w[RAM_PLACE], k = d->spotWorld[spot];
	if (k < 0) return; /* (Gang-Plank Galleon's place, or none it knows) */
	st->page = DKC_WORLD;
	st->world = k;
	for (int i = 0; i < d->world[k].n; ++i) {
		int l = d->world[k].level[i], f = w[RAM_FLAGS + l], r = rooms_byte(d, l);
		/* DKC-4: a world's levels are one path: each is reached once the one
		 * before is beaten (the first, once its world is) */
		bool open = i == 0 || f & 1 || d->levelOf[spot] == l || w[RAM_FLAGS + d->world[k].level[i - 1]] & 1;
		if (!open) continue;
		DkcRow* q = &st->row[st->nRows++];
		q->level = (uint8_t) l;
		q->head = !(f & 1) ? DKC_KREMLING : f & 0x80 ? DKC_DIDDY : DKC_DONKEY;
		q->rooms = (uint8_t) (r > 1 ? r - 1 : 0);
		q->found = q->rooms ? (uint8_t) found_of(f) : 0;
		q->full = r && (f & 1) + found_of(f) == r; /* DKC-5: as the game's map works it out */
	}
}

int dkc_world_levels(const Dkc* d, int world, DkcRow out[DKC_ROWS]) {
	if (world < 0 || world >= WORLDS) return 0;
	memset(out, 0, sizeof *out * DKC_ROWS);
	for (int i = 0; i < d->world[world].n; ++i) {
		int r = rooms_byte(d, d->world[world].level[i]);
		out[i].level = d->world[world].level[i];
		out[i].rooms = (uint8_t) (r > 1 ? r - 1 : 0);
	}
	return d->world[world].n;
}

/* ---- DKC-7: the game's own counters */
int dkc_hide(const Dkc* d, const uint8_t* w, int rules[DKC_HIDE][7]) {
	int n = 0, routine = u16(w + RAM_ROUTINE);
	if (routine != d->v->level && routine != d->v->busy) return 0;
#define RULE(...) \
	do { \
		if (n < DKC_HIDE) memcpy(rules[n++], (const int[7]) { __VA_ARGS__ }, sizeof rules[0]); \
	} while (0)
	/* the golden digits (tiles 66 to 7F, the counters' alone): the bananas'
	 * and the lives'. Then the banana, the one just before a digit left out:
	 * the bananas lying in the level have the same tiles */
	RULE(0x66, 0x7F, 215, 225, -40, 18, 0);
	/* (in an animal's bonus what it counts is there instead: that stays) */
	if (!(u16(w + RAM_PLACE_FLAGS) & PLACE_ANIMAL_BONUS)) {
		RULE(0x66, 0x7F, 32, 48, 8, 16, 0);
		RULE(0x1E0, 0x1EF, 16, 16, 8, 8, 3);
	}
	/* the lives' balloon: its object's own tiles */
	int o = u16(w + RAM_LIVES_OBJ);
	if (o > 0 && o < SLOTS * 2) {
		int t = u16(w + OBJ_TILE + o) & 0x1FF;
		RULE(t, t + 31, 176, 224, -48, 48, 0);
	}
	for (int s = 0; s < SLOTS * 2; s += 2) {
		int kind = u16(w + OBJ_KIND + s), state = u16(w + OBJ_STATE + s), t = u16(w + OBJ_TILE + s) & 0x1FF;
		/* a letter of the row, unless it's the one just picked up, rising */
		if (kind == KIND_LETTER && state && state != LETTER_RISING) RULE(t, t, -16, 256, -48, 240, 0);
		/* the row of tokens; while the new one rises, the others that slide
		 * in for it: the game draws them all with its tiles, itself last */
		if (kind == KIND_TOKEN && (state == TOKEN_RISING || state == TOKEN_ROW)) RULE(t, t + 31, -32, 256, -48, 240, state == TOKEN_ROW ? 0 : 2);
	}
#undef RULE
	return n;
}

/* ---- the pages, in the screen's pixels (DKC-9: whole ones each). The
 * sizes are the mockups' on the lower screens of the Duo (1280 x 960) and
 * the Thor (1240 x 1080), and a quarter bigger on their top ones (1920 x
 * 1080). */
typedef struct {
	const Dkc* d;
	DkcQuad* q;
	int n, w, h;
	double grow;
} Page;

static int size(const Page* p, int n) {
	int k = (int) (n * p->grow);
	return k < 1 ? 1 : k;
}
static void put(Page* p, Pic a, int x, int y, int k) {
	if (p->n < DKC_QUADS && a.w) p->q[p->n++] = (DkcQuad) { a.x, a.y, a.w, a.h, x, y, a.w * k, a.h * k };
}
static void text(Page* p, const char* s, int x, int y, int k, bool dim) {
	for (; *s; ++s, x += 8 * k) {
		if (*s >= FONT_FIRST && *s <= FONT_LAST) put(p, p->d->font[dim][*s - FONT_FIRST], x, y, k);
	}
}
static void title(Page* p, const char* s, double y) {
	int k = size(p, 5);
	text(p, s, (p->w - (int) strlen(s) * 8 * k) / 2, (int) (p->h * y), k, false);
}
/* the leaves over the whole screen, cut off at its edges: never repeated
 * (their two sides don't meet) */
static void background(Page* p) {
	int k = (p->h + MENU_H - 1) / MENU_H, across = (p->w + MENU_W - 1) / MENU_W;
	if (across > k) k = across;
	put(p, (Pic) { 0, 0, MENU_W, MENU_H }, (p->w - MENU_W * k) / 2, (p->h - MENU_H * k) / 2, k);
}
/* the counters as the game lays them out: the banana with its number from
 * 16 on; the balloon with its number in the 18 from 23 on */
#define BANANAS_W 32
#define LIVES_W 41
static void bananas(Page* p, int n, int x, int y, int k) {
	char s[12];
	snprintf(s, sizeof s, "%d", n);
	put(p, p->d->banana, x, y, k);
	for (int i = 0; s[i]; ++i) put(p, p->d->digit[s[i] - '0'], x + (16 + i * 8) * k, y, k);
}
static void lives(Page* p, int n, int x, int y, int k) {
	put(p, p->d->balloon, x, y, k);
	if (n > 9) put(p, p->d->digit[n / 10], x + 23 * k, y + k, k);
	put(p, p->d->digit[n % 10], x + (n > 9 ? 33 : 28) * k, y + k, k);
}
static void letters(Page* p, int got, int y, int k) {
	int x = (p->w - (4 * 16 + 3 * 5) * k) / 2;
	for (int i = 0; i < 4; ++i, x += 21 * k) put(p, p->d->letter[!(got & 8 >> i)][i], x, y, k);
}
/* the tokens standing on `foot`, how many under each */
static void tokens(Page* p, const int* n, int foot, int k) {
	int w = 0;
	for (int i = 0; i < 4; ++i) w += (p->d->token[0][i].w > 30 ? p->d->token[0][i].w : 30) + (i ? 10 : 0);
	int x = (p->w - w * k) / 2;
	for (int i = 0; i < 4; ++i) {
		Pic t = p->d->token[!n[i]][i];
		int c = (t.w > 30 ? t.w : 30) * k;
		char s[12];
		snprintf(s, sizeof s, "%d", n[i]);
		put(p, t, x + (c - t.w * k) / 2, foot - t.h * k, k);
		text(p, s, x + (c - (int) strlen(s) * 8 * k) / 2, foot + 3 * k, k, !n[i]);
		x += c + 10 * k;
	}
}
/* bananas, bonus rooms and lives, their middles on `mid` */
static void counters(Page* p, const DkcState* st, int mid, int k) {
	/* (on a wide screen no further apart than on a 4:3 one; without the
	 * barrel the two close up) */
	int wide = p->w < p->h * 4 / 3 ? p->w : p->h * 4 / 3, left = (p->w - wide) / 2;
	double in = st->rooms ? .2 : .31;
	bananas(p, st->bananas, left + (int) (wide * in) - BANANAS_W * k / 2, mid - 8 * k, k);
	lives(p, st->lives, left + (int) (wide * (1 - in)) - LIVES_W * k / 2, mid - 12 * k, k);
	if (!st->rooms) return;
	int b = k / 3 + (k % 3 > 0), t = size(p, 5); /* (a third of the counters', rounded up) */
	char s[16];
	snprintf(s, sizeof s, "%d/%d", st->found, st->rooms);
	/* (the two as one, a little right of the middle: the balloon's number
	 * makes the row's right side the longer) */
	int bw = p->d->barrel.w * b, x = left + (int) (wide * .517) - (bw + 5 * t + (int) strlen(s) * 8 * t) / 2;
	put(p, p->d->barrel, x, mid - p->d->barrel.h * b / 2, b);
	text(p, s, x + bw + 5 * t, mid - 4 * t, t, false);
}
static void level_page(Page* p, const DkcState* st) {
	char s[DKC_NAME];
	dkc_level_name(p->d, st->level, s);
	title(p, s, .07);
	if (!st->boss) {
		letters(p, st->letters, (int) (p->h * .2), size(p, 8));
		counters(p, st, (int) (p->h * .52), size(p, 6));
		tokens(p, st->tokens, (int) (p->h * .83), size(p, 5));
		return;
	}
	/* a boss: no letters, no rooms. What's left is a size bigger, and
	 * spread evenly between the name and the page's foot */
	int k = size(p, 8), t = size(p, 6), top = (int) (p->h * .07) + 8 * size(p, 5), foot = p->h - (int) (p->h * .07);
	int gap = (foot - top - 24 * k - (37 + 11) * t) / 2;
	counters(p, st, top + gap + 12 * k, k);
	tokens(p, st->tokens, foot - 11 * t, t);
}
static void world_page(Page* p, const DkcState* st) {
	char s[DKC_NAME + 8];
	dkc_world_name(p->d, st->world, s);
	title(p, s, .09);
	/* five rows as the mockup has them; six and seven closer together */
	int k = size(p, 4), w = (22 + 160 + 40) * k, x = (p->w - w) / 2, full = p->d->world[st->world].n;
	double step = full <= 5 ? .125 : full == 6 ? .108 : .092, y = full <= 5 ? .27 : .225;
	for (int i = 0; i < st->nRows; ++i, y += step) {
		const DkcRow* r = &st->row[i];
		int mid = (int) (p->h * y);
		Pic a = p->d->head[r->head];
		put(p, a, x, mid - a.h * k / 2, k);
		dkc_level_name(p->d, r->level, s);
		if (r->full) strcat(s, "!");
		text(p, s, x + 22 * k, mid - 4 * k, k, false);
		if (!r->rooms) continue;
		snprintf(s, sizeof s, "%d/%d", r->found, r->rooms);
		text(p, s, x + w - (int) strlen(s) * 8 * k, mid - 4 * k, k, false);
	}
	int foot = (int) (p->h * .94);
	bananas(p, st->bananas, x, foot - 20 * k, k);
	lives(p, st->lives, x + w - LIVES_W * k, foot - 24 * k, k);
}

int dkc_layout(const Dkc* d, const DkcState* st, int w, int h, DkcQuad* out) {
	Page p = { d, out, 0, w, h, 1 };
	p.grow = w / 1240.0 < h / 864.0 ? w / 1240.0 : h / 864.0;
	if (st->page == DKC_NONE) return 0;
	background(&p);
	if (st->page == DKC_LEVEL) level_page(&p, st);
	else world_page(&p, st);
	return p.n;
}
