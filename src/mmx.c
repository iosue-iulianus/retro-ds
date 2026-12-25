/* Mega Man X's second screen (mmx.h; docs/games/mega-man-x.md, "How it's
 * found", and tools/labels/DED53C64.txt for the memory). Everything here is
 * at the same addresses in 1.0 and 1.1. */
#include "mmx.h"

#include <stdlib.h>
#include <string.h>

#define ROM_SIZE 0x180000

/* ---- the cartridge */
#define SETS 0x86F6F7         /* packed graphics, 5 bytes each: size, place */
#define SET_TILES 0x52        /* the weapons screen's, 4 bits a pixel; its first is tile 10 (hex) */
#define SET_FRAME 0x7F        /* its frame: a table of 32 x 32 tiles */
#define SET_TITLE_TILES 0x13  /* the title's, from tile 10 too */
#define SET_TITLE_FRONT 0x14  /* its layer in front */
#define TITLE_BACK 0xACCCA0   /* the one behind, not packed */
#define SET_TEXT 0x0F         /* the text layer's, 2 bits a pixel: the letters, by their place in ASCII; on the title the registered mark, tiles 7B to 7E */
#define TEXT_COLOURS 0x85D140
#define FIRST_TILE 0x10       /* (those before it are one colour each, their number's) */
#define COLOURS 0x85DEE0      /* the weapons screen's eight palettes, 16 colours each */
#define TITLE_COLOURS 0x85D440 /* (its logo has palettes 2 and 3) */
#define NAMES 0x86A116        /* a pointer an item, from the first weapon on, the Escape Unit last: where it goes, where it is, how long */
#define NAME_BUSTER 0x858000  /* the X.Buster's, 8 letters */
#define ICONS 0x86A10D        /* the same order: its first tile */
#define ICON_BUSTER 0xA0
#define X_TILES 0xAE8000      /* X as he stands there, two rows of 16 tiles, not packed */
#define X_COLOURS 0x868233    /* a pointer a weapon: how many colours, where in bank 85 */
#define SET_STAGES 0x37       /* the stage select's tiles, from tile 10 too */
#define SET_STAGES_TABLE 0x3E
#define STAGES_COLOURS 0x85DA20
#define STAGES_BEHIND 0x85DA5E /* what's see-through in a portrait shows this */
#define SET_HEART 0x36        /* a Heart Tank: its tiles 4 to 7 */
#define HEART_COLOURS 0x85BC60
#define SET_SUB 0x8C          /* a Sub Tank as it lies in a stage: the left half, and what's in its middle */
#define SET_SKULL 0x0A        /* the end of a boss's health bar, at tile 2A */
#define SUB_COLOURS 0x85B7C0  /* the skull's too */
#define OBJECTS 0x8582C2      /* a pointer a stage, the highway first: its objects */
#define OBJECT_HEART 0x0B
#define OBJECT_SUB 0x05
#define ARMOR_OF 0x86D362     /* a byte a stage: which armor its capsule gives, FF none */
#define ARMOR_BIT 0x86D3D5
#define SECRET_STAGE 3        /* (its capsule gives something else, and the page doesn't tell) */
#define DAMAGE 0x86EF37       /* a pointer (from here) a kind of enemy, then a byte a shot */
#define DAMAGE_ROWS 0x14
#define SHOT_FIRST 0x07       /* the first weapon's; charged 9 more */
#define SHOT_CHARGED 0x10
/* (the palettes) */
#define PAL_HEAD 1
#define PAL_FRAME 2
#define PAL_TANK 6
#define PAL_NAME 7
#define PAL_ICON 5
#define PAL_TALK 3            /* (of the text's, four colours each) */
#define GREEN 15              /* the frame's, behind everything */
/* tiles */
#define BAR_END 0x82
#define BAR 0x83              /* empty, then 1 to 4 units */
#define BAR_HALF_END 0x99     /* the health bar's, when its cap isn't a multiple of 4: empty, then 1 to 3 */
#define TANK_TOP 0x89         /* empty, then 1 to 8 */
#define TANK_FOOT 0x92        /* empty, then 1 to 6 */
#define TANK_FULL 14
#define DIGIT 0xE0            /* 0 to 9, their bottom halves 10 (hex) on */
#define FULL 28               /* a weapon's energy */

/* ---- the game's memory (the same in both versions) */
#define RAM_MODE 0x00D1
#define RAM_GAME_STEP 0x00D2
#define RAM_STAGE_STEP 0x00D3
#define RAM_X 0x0BA8          /* his object: his place at +5 and +8 */
#define RAM_X_STATE 0x0BAA
#define RAM_HEALTH 0x0BCF
#define RAM_WEAPON 0x0BDB
#define RAM_SHOTS 0x0BDD
#define RAM_X_PAD 0x0BDE      /* what X was told in the last frame: 20 Select L, 10 Select R */
#define RAM_X_PAD_2 0x0BDF    /* ... 40 shot */
#define RAM_COUNT 0x0B9C      /* one more each frame */
#define RAM_X_BLINKS 0x0C13   /* frames he can't be hit again for */
#define RAM_CLEARED 0x1F23
#define RAM_MENU 0x1F24
#define RAM_SCENE 0x1F31
#define RAM_ENDING 0x1F7F     /* from Sigma's end through the credits: the game doesn't read the pad */
#define RAM_LIVES 0x1F80
#define RAM_HEARTS 0x1F9C
#define ITEMS_AT 0x1628       /* what lies about in a stage: 16 places */
#define ITEMS_END 0x1928
#define ITEM_SIZE 0x30
#define ITEM_HEALTH 2         /* a health capsule's number */
#define RAM_STILL 0x1F13      /* 7 bytes: what stands still while something's picked up */
#define RAM_MENU_OFF 0x1F3B
#define RAM_BOSS 0x1F0E       /* the boss's object */
#define RAM_LAST_SHOT 0x1F1D
#define OBJ_NUMBER 0x0A
#define OBJ_HEALTH 0x27
#define OBJ_ROW 0x28
#define RAM_TANKS 0x1F83
#define RAM_ENERGY 0x1F88     /* 2 bytes each: the eight weapons, then the Escape Unit */
#define RAM_UPGRADES 0x1F99
#define RAM_CAP 0x1F9A
#define RAM_SHOT 0xFFC0
#define RAM_MENU_KEY 0xFFC5
#define RAM_SELECT_L 0xFFC3   /* the options' buttons */
#define RAM_SELECT_R 0xFFC4
#define OWNED 0x40

/* ---- the atlas: the frame at the top, as big as the screen needs it */
#define FRAME_W 640
#define FRAME_H 360
#define ATLAS_W FRAME_W
#define ATLAS_H (FRAME_H + 280)
#define DARKER 8              /* of 31 steps, each colour: what isn't chosen (MMX-3) */
typedef struct {
	int x, y, w, h;
} Pic;

struct Mmx {
	uint8_t* rom;
	uint8_t tiles[0x4000];    /* set 52, from tile 0 on */
	uint8_t frame[0x800];     /* set 7F */
	uint32_t atlas[ATLAS_W * ATLAS_H];
	int frameW, frameH, frameSplit; /* in tiles, as it's drawn now */
	int penX, penY, penH;
	/* [1]: darker */
	Pic icon[2][MMX_ITEMS], name[2][MMX_ITEMS], bar[2][5], barEnd[2][2], halfEnd[4];
	Pic tank[2][TANK_FULL + 1], digit[10], head, title, subTank, use;
	Pic x[MMX_WEAPONS];       /* his tiles, in each weapon's colours */
	int xTop, xBottom;        /* his highest and lowest pixel, as xParts places him */
	/* the stage page's. face, [1]: beaten; the items, [1]: the dark shape */
	Pic face[2][MMX_STAGES], stageName[MMX_STAGES], stages, heart[2], sub[2], part[2][4], skull;
	uint8_t holds[MMX_STAGES], heartBit[MMX_STAGES], subBit[MMX_STAGES], armorBit[MMX_STAGES];
};

static const uint8_t* at(const Mmx* d, uint32_t cpu) { /* (its banks are of 32 KB) */
	return d->rom + ((cpu >> 16 & 0x7F) * 0x8000 + (cpu & 0x7FFF)) % ROM_SIZE;
}
static int u16(const uint8_t* p) {
	return p[0] | p[1] << 8;
}
/* a packed set into out, n at most: eight bytes at a time, a byte of flags,
 * the byte to repeat, then one for each flag set. How many; 0 it can't be */
static size_t unpack(const Mmx* d, int set, uint8_t* out, size_t n) {
	const uint8_t* e = at(d, SETS + (uint32_t) set * 5);
	size_t size = (size_t) u16(e), o = 0;
	const uint8_t *p = at(d, (uint32_t) (u16(e + 2) | e[4] << 16)), *end = d->rom + ROM_SIZE;
	if (size > n) return 0;
	while (o < size) {
		if (end - p < 10) return 0;
		int flags = p[0], fill = p[1];
		p += 2;
		for (int i = 0; i < 8; ++i, flags <<= 1) {
			int v = flags & 0x80 ? *p++ : fill;
			if (o < n) out[o++] = (uint8_t) v;
		}
	}
	return size;
}

/* ---- pictures */
static uint32_t colour(int c, int darker) {
	uint32_t o = 0xFF000000u;
	for (int i = 0; i < 3; ++i) {
		int v = (c >> i * 5 & 31) - darker;
		if (v < 0) v = 0;
		o |= (uint32_t) (v << 3 | v >> 2) << i * 8;
	}
	return o;
}
static void palette(const uint8_t* p, uint32_t pal[16], int darker) {
	pal[0] = 0;
	for (int i = 1; i < 16; ++i) pal[i] = colour(u16(p + i * 2), darker);
}
static void screen_palette(const Mmx* d, int n, uint32_t pal[16], int darker) {
	palette(at(d, COLOURS + (uint32_t) n * 32), pal, darker);
	if (n == PAL_FRAME) pal[GREEN] = 0; /* (what's put on the frame: its green see-through) */
}
/* a tile's pixel, four bits, planar as the console has it */
static int texel(const uint8_t* t, int x, int y) {
	int s = 7 - x;
	return (t[y * 2] >> s & 1) | (t[y * 2 + 1] >> s & 1) << 1 | (t[16 + y * 2] >> s & 1) << 2 | (t[17 + y * 2] >> s & 1) << 3;
}
/* a place for a picture of w x h, a pixel clear round it */
static Pic room_for(Mmx* d, int w, int h) {
	if (d->penX + w + 1 > ATLAS_W) d->penX = 0, d->penY += d->penH + 1, d->penH = 0;
	Pic p = { d->penX, d->penY, w, h };
	if (p.y + h > ATLAS_H) return (Pic) { 0 };
	d->penX += w + 1;
	if (h > d->penH) d->penH = h;
	return p;
}
static void tile(Mmx* d, int X, int Y, const uint8_t* t, const uint32_t* pal, bool mirrored, bool upside) {
	for (int y = 0; y < 8; ++y)
		for (int x = 0; x < 8; ++x) {
			uint32_t c = pal[texel(t, mirrored ? 7 - x : x, upside ? 7 - y : y)];
			if (c >> 24) d->atlas[(Y + y) * ATLAS_W + X + x] = c;
		}
}
static const uint8_t* tile_at(const Mmx* d, int n) {
	return d->tiles + (n & 0x1FF) * 32;
}
/* one tile as a picture; w x h of them, a row 16 on */
static Pic block(Mmx* d, int n, int w, int h, const uint32_t* pal) {
	Pic p = room_for(d, w * 8, h * 8);
	if (!p.w) return p;
	for (int y = 0; y < h; ++y)
		for (int x = 0; x < w; ++x) tile(d, p.x + x * 8, p.y + y * 8, tile_at(d, n + y * 16 + x), pal, false, false);
	return p;
}
static Pic mirrored(Mmx* d, int n, const uint32_t* pal) {
	Pic p = room_for(d, 8, 8);
	if (p.w) tile(d, p.x, p.y, tile_at(d, n), pal, true, false);
	return p;
}
/* the frame's table: the tile at (x, y) with its palette and flips */
static int frame_word(const Mmx* d, int x, int y) {
	return u16(d->frame + (y * 32 + x) * 2);
}
/* a piece of it as it is, its green see-through (the title, SUB.T, the head) */
static Pic from_frame(Mmx* d, int x0, int y0, int w, int h) {
	Pic p = room_for(d, w * 8, h * 8);
	if (!p.w) return p;
	for (int y = 0; y < h; ++y)
		for (int x = 0; x < w; ++x) {
			int e = frame_word(d, x0 + x, y0 + y);
			uint32_t pal[16];
			screen_palette(d, e >> 10 & 7, pal, 0);
			tile(d, p.x + x * 8, p.y + y * 8, tile_at(d, e), pal, e & 0x4000, e & 0x8000);
		}
	return p;
}

/* X as he stands on that screen: each 8 x 8 tile, where it goes, and the
 * armor it's there with (`with`: any of these on, `without`: none of them),
 * the first in front */
typedef struct {
	uint8_t tile, x, y, with, without;
} Part;
#define HEAD 1
#define ARM 2
#define BODY 4
#define LEGS 8
static const Part xParts[] = {
	{ 0x1B, 118, 160, LEGS, 0 }, { 0x1D, 136, 168, LEGS, 0 }, { 0x1E, 128, 160, LEGS, 0 }, { 0x1C, 128, 168, LEGS, 0 }, { 0x0F, 118, 168, LEGS, 0 }, { 0x0E, 110, 168, LEGS, 0 },
	{ 0x1A, 122, 158, BODY, 0 }, { 0x0B, 128, 151, BODY, 0 }, { 0x0A, 120, 150, BODY, 0 },
	{ 0x0D, 129, 156, ARM, 0 }, { 0x0C, 113, 156, ARM, 0 },
	{ 0x1F, 120, 136, HEAD, 0 }, { 0x08, 117, 144, HEAD, 0 }, { 0x09, 125, 144, HEAD, 0 }, { 0x18, 117, 152, HEAD, 0 }, { 0x19, 125, 152, HEAD, 0 },
	{ 0x05, 120, 136, 0, HEAD },
	{ 0x07, 133, 152, 0, 0 }, { 0x06, 109, 152, 0, 0 },
	{ 0x00, 117, 144, 0, HEAD }, { 0x01, 125, 144, 0, HEAD }, { 0x10, 117, 152, 0, HEAD }, { 0x11, 125, 152, 0, HEAD },
	{ 0x04, 128, 160, 0, 0 }, { 0x15, 136, 168, 0, 0 }, { 0x14, 128, 168, 0, 0 },
	{ 0x02, 112, 160, 0, 0 }, { 0x03, 120, 160, 0, 0 }, { 0x12, 112, 168, 0, 0 }, { 0x13, 120, 168, 0, 0 },
};
#define X_PARTS ((int) (sizeof xParts / sizeof *xParts))
#define X_MIDDLE 127          /* where he stands: between his feet */
static bool worn(const Part* p, int armor) {
	return (!p->with || p->with & armor) && !(p->without & armor);
}

/* an item's icon, name and place on the game's screen, in its order: the
 * tables have the eight weapons, then the Escape Unit */
static Pic name_of(Mmx* d, int item, const uint32_t* pal) {
	const uint8_t* s = at(d, NAME_BUSTER);
	int letters = 8;
	if (item) {
		const uint8_t* e = at(d, 0x860000u | (uint32_t) u16(at(d, NAMES + (uint32_t) (item - 1) * 2)));
		s = at(d, 0x860000u | (uint32_t) u16(e + 2)), letters = e[4] / 2;
	}
	if (letters < 1 || letters > 8) return (Pic) { 0 };
	Pic p = room_for(d, letters * 8, 8);
	for (int i = 0; p.w && i < letters; ++i) tile(d, p.x + i * 8, p.y, tile_at(d, u16(s + i * 2)), pal, false, false);
	return p;
}

/* ---- the stage page's art (MMX-12) */
/* a picture cut to what's drawn of it */
static Pic trimmed(const Mmx* d, Pic p) {
	int x0 = p.w, y0 = p.h, x1 = -1, y1 = -1;
	for (int y = 0; y < p.h; ++y)
		for (int x = 0; x < p.w; ++x) {
			if (!(d->atlas[(p.y + y) * ATLAS_W + p.x + x] >> 24)) continue;
			if (x < x0) x0 = x;
			if (x > x1) x1 = x;
			if (y < y0) y0 = y;
			if (y > y1) y1 = y;
		}
	return x1 < 0 ? (Pic) { 0 } : (Pic) { p.x + x0, p.y + y0, x1 - x0 + 1, y1 - y0 + 1 };
}
/* its shape alone, in the panel's green at half its light: not found yet */
static Pic shape_of(Mmx* d, Pic p) {
	Pic q = room_for(d, p.w, p.h);
	int g = u16(at(d, COLOURS + (PAL_FRAME * 16 + GREEN) * 2)), half = (g >> 1) & 0x3DEF;
	for (int y = 0; q.w && y < p.h; ++y)
		for (int x = 0; x < p.w; ++x)
			if (d->atlas[(p.y + y) * ATLAS_W + p.x + x] >> 24) d->atlas[(q.y + y) * ATLAS_W + q.x + x] = colour(half, 0);
	return q;
}
/* where the stage select has each portrait, its frame aside */
#define FACE_W 42
#define FACE_H 41
static const uint8_t faceAt[MMX_STAGES][2] = { { 83, 20 }, { 131, 164 }, { 35, 68 }, { 179, 68 }, { 35, 116 }, { 83, 164 }, { 179, 116 }, { 131, 20 } };
static const char* const surname[MMX_STAGES] = { "OCTOPUS", "CHAMELEON", "ARMADILLO", "MAMMOTH", "EAGLE", "MANDRILL", "KUWANGER", "PENGUIN" };
/* in the weapons screen's letters: A to L, then M to X without the Q */
static Pic words(Mmx* d, const char* s, int palette) {
	static const char LATER[] = "MNOPRSTUVWX";
	uint32_t pal[16];
	screen_palette(d, palette, pal, 0);
	Pic p = room_for(d, (int) strlen(s) * 8, 8);
	for (int i = 0; p.w && s[i]; ++i) {
		const char* l = strchr(LATER, s[i]);
		int n = s[i] >= 'A' && s[i] <= 'L' ? 0xC4 + s[i] - 'A' : s[i] != ' ' && l ? 0xD4 + (int) (l - LATER) : 0;
		if (n) tile(d, p.x + i * 8, p.y, tile_at(d, n), pal, false, false);
	}
	return p;
}
/* in the letters its people talk in, the yellow ones (two bits a pixel, by
 * their place in ASCII): the weapons screen's have no question mark */
static Pic talk(Mmx* d, const char* s) {
	uint8_t* t = calloc(1, 0x4000);
	Pic p = { 0 };
	if (t && unpack(d, SET_TEXT, t, 0x4000)) p = room_for(d, (int) strlen(s) * 8, 8);
	for (int i = 0; p.w && s[i]; ++i)
		for (int y = 0; y < 8; ++y)
			for (int x = 0; x < 8; ++x) {
				const uint8_t* b = t + (s[i] - FIRST_TILE) * 16 + y * 2;
				int v = (b[0] >> (7 - x) & 1) | (b[1] >> (7 - x) & 1) << 1;
				if (v) d->atlas[(p.y + y) * ATLAS_W + p.x + i * 8 + x] = colour(u16(at(d, TEXT_COLOURS + (uint32_t) (PAL_TALK * 4 + v) * 2)), 0);
			}
	free(t);
	return p;
}
static void find_items(Mmx* d) {
	for (int s = 0; s < MMX_STAGES; ++s) {
		/* a column, then its records of 7 bytes, 80 in the last byte of the
		 * last one; the same column again: the end */
		uint32_t p = 0x850000u | (uint32_t) u16(at(d, OBJECTS + (uint32_t) (s + 1) * 2));
		int before = -1;
		for (int n = 0; n < 512;) {
			int column = *at(d, p++);
			if (column == before) break;
			before = column;
			for (bool last = false; !last && n < 512; ++n, p += 7) {
				const uint8_t* q = at(d, p);
				if (!(q[0] & 15) && q[3] == OBJECT_HEART) d->heartBit[s] = q[4];
				if (!(q[0] & 15) && q[3] == OBJECT_SUB) d->subBit[s] = q[4];
				last = q[6] & 0x80;
			}
		}
		int a = *at(d, ARMOR_OF + (uint32_t) s + 1);
		if (a < 4 && s + 1 != SECRET_STAGE) d->armorBit[s] = *at(d, ARMOR_BIT + (uint32_t) a) & 15;
		d->holds[s] = (uint8_t) ((d->heartBit[s] ? MMX_HEART : 0) | (d->subBit[s] ? MMX_SUB : 0) | (d->armorBit[s] ? MMX_ARMOR : 0));
	}
}
static bool make_stage_art(Mmx* d) {
	uint32_t pal[16];
	uint8_t* t = calloc(1, 0x8000 + 0x800);
	uint8_t* table = t + 0x8000;
	bool ok = t && unpack(d, SET_STAGES, t + FIRST_TILE * 32, 0x8000 - FIRST_TILE * 32) && unpack(d, SET_STAGES_TABLE, table, 0x800) == 0x800;
	for (int dark = 0; ok && dark < 2; ++dark)
		for (int s = 0; s < MMX_STAGES; ++s) {
			Pic p = d->face[dark][s] = room_for(d, FACE_W, FACE_H);
			for (int y = 0; p.w && y < FACE_H; ++y)
				for (int x = 0; x < FACE_W; ++x) {
					int X = faceAt[s][0] + x, Y = faceAt[s][1] + y, e = u16(table + (Y / 8 * 32 + X / 8) * 2);
					int v = texel(t + (e & 0x3FF) * 32, e & 0x4000 ? 7 - X % 8 : X % 8, e & 0x8000 ? 7 - Y % 8 : Y % 8);
					uint32_t from = v ? STAGES_COLOURS + (uint32_t) (((e >> 10 & 7) * 16 + v) * 2) : STAGES_BEHIND;
					d->atlas[(p.y + y) * ATLAS_W + p.x + x] = colour(u16(at(d, from)), dark ? DARKER : 0);
				}
			ok &= p.w > 0;
		}
	for (int s = 0; s < MMX_STAGES; ++s) d->stageName[s] = words(d, surname[s], PAL_NAME);
	d->stages = words(d, "STAGE SELECT", PAL_FRAME);
	/* the Heart Tank, as it lies in a stage: mirrored */
	if (ok) memset(t, 0, 0x8000), ok = unpack(d, SET_HEART, t, 0x8000) > 0;
	if (ok) {
		palette(at(d, HEART_COLOURS), pal, 0);
		Pic p = room_for(d, 16, 16);
		for (int i = 0; i < 4; ++i) tile(d, p.x + (1 - i % 2) * 8, p.y + i / 2 * 8, t + (4 + i) * 32, pal, true, false);
		d->heart[0] = trimmed(d, p);
	}
	/* the Sub Tank: its left half twice, the letter over them */
	if (ok) memset(t, 0, 0x8000), ok = unpack(d, SET_SUB, t, 0x8000) > 0;
	if (ok) {
		static const struct { uint16_t at; uint8_t x, y; } HALF[] = { { 0x40, 0, 0 }, { 0x60, 8, 0 }, { 0x120, 0, 8 }, { 0x140, 8, 8 }, { 0x80, 8, 16 } };
		palette(at(d, SUB_COLOURS), pal, 0);
		Pic p = room_for(d, 32, 24);
		for (int i = 0; i < 5; ++i) tile(d, p.x + HALF[i].x, p.y + HALF[i].y, t + HALF[i].at, pal, false, false), tile(d, p.x + 24 - HALF[i].x, p.y + HALF[i].y, t + HALF[i].at, pal, true, false);
		tile(d, p.x + 11, p.y + 11, t + 0xC0, pal, false, false);
		d->sub[0] = trimmed(d, p);
	}
	if (ok) memset(t, 0, 0x8000), ok = unpack(d, SET_SKULL, t, 0x8000) > 0;
	if (ok) {
		Pic p = room_for(d, 16, 16);
		for (int i = 0; i < 4; ++i) tile(d, p.x + i % 2 * 8, p.y + i / 2 * 8, t + (0x2A + i / 2 * 16 + i % 2) * 32, pal, false, false);
		d->skull = (Pic) { p.x + 2, p.y + 1, 12, 13 };
	}
	free(t);
	if (!ok) return false;
	/* X's armor, a piece each: the part of him it changes, with it on */
	static const uint8_t PIECE[4][4] = { { 117, 140, 15, 15 }, { 110, 152, 14, 13 }, { 120, 149, 19, 16 }, { 113, 163, 31, 15 } };
	palette(at(d, 0x850000u | (uint32_t) u16(at(d, 0x860000u | (uint32_t) u16(at(d, X_COLOURS))) + 1)), pal, 0);
	for (int k = 0; k < 4; ++k) {
		const uint8_t* b = PIECE[k];
		Pic p = room_for(d, b[2], b[3]);
		for (int i = X_PARTS - 1; p.w && i >= 0; --i) {
			if (!worn(&xParts[i], 1 << k)) continue;
			for (int y = 0; y < 8; ++y)
				for (int x = 0; x < 8; ++x) {
					int v = texel(at(d, X_TILES + xParts[i].tile * 32u), x, y), X = xParts[i].x + x - b[0], Y = xParts[i].y + y - b[1];
					if (v && X >= 0 && Y >= 0 && X < b[2] && Y < b[3]) d->atlas[(p.y + Y) * ATLAS_W + p.x + X] = pal[v];
				}
		}
		d->part[0][k] = trimmed(d, p);
		d->part[1][k] = shape_of(d, d->part[0][k]);
	}
	d->heart[1] = shape_of(d, d->heart[0]), d->sub[1] = shape_of(d, d->sub[0]);
	find_items(d);
	return d->sub[1].w > 0;
}

static bool make_atlas(Mmx* d) {
	uint32_t pal[16];
	d->penY = FRAME_H + 1;
	for (int dark = 0; dark < 2; ++dark) {
		int by = dark ? DARKER : 0;
		screen_palette(d, PAL_ICON, pal, by);
		for (int i = 0; i < MMX_ITEMS; ++i) d->icon[dark][i] = block(d, i ? *at(d, ICONS + (uint32_t) i - 1) : ICON_BUSTER, 2, 2, pal);
		screen_palette(d, PAL_NAME, pal, by);
		for (int i = 0; i < MMX_ITEMS; ++i) {
			d->name[dark][i] = name_of(d, i, pal);
			if (!d->name[dark][i].w) return false;
		}
		palette(at(d, COLOURS + PAL_FRAME * 32), pal, by);
		pal[GREEN] = 0;
		for (int i = 0; i < 5; ++i) d->bar[dark][i] = block(d, BAR + i, 1, 1, pal);
		d->barEnd[dark][0] = block(d, BAR_END, 1, 1, pal);
		d->barEnd[dark][1] = mirrored(d, BAR_END, pal);
	}
	screen_palette(d, PAL_FRAME, pal, 0);
	for (int i = 0; i < 4; ++i) d->halfEnd[i] = block(d, BAR_HALF_END + i, 1, 1, pal);
	for (int i = 0; i < 10; ++i) d->digit[i] = block(d, DIGIT + i, 1, 2, pal);
	/* a Sub Tank: its lower half fills first */
	for (int dark = 0; dark < 2; ++dark) {
		screen_palette(d, PAL_TANK, pal, dark ? DARKER : 0);
		for (int i = 0; i <= TANK_FULL; ++i) {
			Pic p = d->tank[dark][i] = room_for(d, 16, 16);
			const uint8_t *top = tile_at(d, TANK_TOP + (i > 6 ? i - 6 : 0)), *foot = tile_at(d, TANK_FOOT + (i < 6 ? i : 6));
			if (!p.w) return false;
			for (int side = 0; side < 2; ++side) tile(d, p.x + side * 8, p.y, top, pal, side, false), tile(d, p.x + side * 8, p.y + 8, foot, pal, side, false);
		}
	}
	d->title = from_frame(d, 9, 3, 14, 1);
	d->subTank = from_frame(d, 4, 24, 5, 1);
	d->use = talk(d, "USE?");
	d->head = from_frame(d, 24, 18, 3, 2);
	for (int k = 0; k < MMX_WEAPONS; ++k) {
		const uint8_t* e = at(d, 0x860000u | (uint32_t) u16(at(d, X_COLOURS + (uint32_t) k * 2)));
		palette(at(d, 0x850000u | (uint32_t) u16(e + 1)), pal, 0);
		Pic p = d->x[k] = room_for(d, 128, 16);
		if (!p.w) return false;
		for (int i = 0; i < 32; ++i) tile(d, p.x + i % 16 * 8, p.y + i / 16 * 8, at(d, X_TILES + (uint32_t) i * 32), pal, false, false);
	}
	d->xTop = 255;
	for (int i = 0; i < X_PARTS; ++i)
		for (int y = 0; y < 8; ++y)
			for (int x = 0; x < 8; ++x) {
				if (!texel(at(d, X_TILES + xParts[i].tile * 32u), x, y)) continue;
				if (xParts[i].y + y < d->xTop) d->xTop = xParts[i].y + y;
				if (xParts[i].y + y > d->xBottom) d->xBottom = xParts[i].y + y;
			}
	return d->head.w > 0 && make_stage_art(d);
}

Mmx* mmx_new(const uint8_t* rom, size_t n) {
	if (n != ROM_SIZE) return NULL;
	Mmx* d = calloc(1, sizeof *d);
	if (!d) return NULL;
	d->rom = malloc(n);
	if (!d->rom) {
		free(d);
		return NULL;
	}
	memcpy(d->rom, rom, n);
	/* the tiles below the set: one colour each */
	for (int i = 0; i < FIRST_TILE; ++i)
		for (int b = 0; b < 32; ++b) d->tiles[i * 32 + b] = i >> ((b & 1) + (b >= 16 ? 2 : 0)) & 1 ? 0xFF : 0;
	bool ok = unpack(d, SET_TILES, d->tiles + FIRST_TILE * 32, sizeof d->tiles - FIRST_TILE * 32) >= (DIGIT + 0x1A - FIRST_TILE) * 32
	       && unpack(d, SET_FRAME, d->frame, sizeof d->frame) == sizeof d->frame
	       && frame_word(d, 9, 3) == 0x08DD /* (the W of WEAPONS: the tables are where they should be) */
	       && make_atlas(d);
	if (ok) return d;
	mmx_free(d);
	return NULL;
}
void mmx_free(Mmx* d) {
	if (!d) return;
	free(d->rom);
	free(d);
}
const uint32_t* mmx_atlas(const Mmx* d, int* w, int* h) {
	*w = ATLAS_W, *h = ATLAS_H;
	return d->atlas;
}

/* the logo's place on the title screen */
#define LOGO_X 14
#define LOGO_Y 14
#define LOGO_W 228
#define LOGO_H 100
uint32_t* mmx_title(const Mmx* d, int* w, int* h) {
	uint8_t* t = calloc(1, 0x4000 + 0x800);
	uint32_t* p = calloc(LOGO_W * LOGO_H, 4);
	if (!t || !p || !unpack(d, SET_TITLE_TILES, t + FIRST_TILE * 32, 0x4000 - FIRST_TILE * 32) || unpack(d, SET_TITLE_FRONT, t + 0x4000, 0x800) != 0x800) {
		free(t);
		free(p);
		return NULL;
	}
	for (int i = 0; i < LOGO_W * LOGO_H; ++i) p[i] = 0xFF000000u;
	const uint8_t* layer[2] = { at(d, TITLE_BACK), t + 0x4000 };
	for (int l = 0; l < 2; ++l)
		for (int y = 0; y < LOGO_H; ++y)
			for (int x = 0; x < LOGO_W; ++x) {
				int X = x + LOGO_X, Y = y + LOGO_Y, e = u16(layer[l] + (Y / 8 * 32 + X / 8) * 2);
				int v = texel(t + (e & 0x1FF) * 32, e & 0x4000 ? 7 - X % 8 : X % 8, e & 0x8000 ? 7 - Y % 8 : Y % 8);
				if (v && (e & 0x3FF) >= FIRST_TILE) p[y * LOGO_W + x] = colour(u16(at(d, TITLE_COLOURS + (uint32_t) (((e >> 10 & 7) * 16 + v) * 2))), 0);
			}
	/* the registered mark beside it, 16 x 16 at (224, 88) */
	if (unpack(d, SET_TEXT, t, 0x4000)) {
		for (int i = 0; i < 256; ++i) {
			int x = i % 16, y = i / 16;
			const uint8_t* b = t + (0x7B - FIRST_TILE + y / 8 * 2 + x / 8) * 16 + y % 8 * 2;
			int v = (b[0] >> (7 - x % 8) & 1) | (b[1] >> (7 - x % 8) & 1) << 1;
			if (v) p[(88 - LOGO_Y + y) * LOGO_W + 224 - LOGO_X + x] = colour(u16(at(d, TEXT_COLOURS + (uint32_t) v * 2)), 0);
		}
	}
	free(t);
	*w = LOGO_W, *h = LOGO_H;
	return p;
}

/* ---- the game's memory */
void mmx_state(const Mmx* d, const uint8_t* w, MmxState* st) {
	memset(st, 0, sizeof *st); /* (its gaps too: pages are compared whole) */
	int step = w[RAM_GAME_STEP], in = w[RAM_STAGE_STEP];
	st->lit = -1;
	if (w[RAM_MODE] != 2 || w[RAM_ENDING]) return;
	if (step == 0) { /* the stage select, once it's up */
		if (in != 1) {
			st->page = MMX_SAME;
			return;
		}
		st->page = MMX_STAGE_PAGE;
		for (int i = 0; i < MMX_STAGES; ++i) {
			st->beaten[i] = (w[RAM_ENERGY + i * 2] & OWNED) != 0;
			if (w[RAM_HEARTS] & d->heartBit[i]) st->found[i] |= MMX_HEART;
			if (w[RAM_UPGRADES] & d->subBit[i]) st->found[i] |= MMX_SUB;
			if (w[RAM_UPGRADES] & d->armorBit[i]) st->found[i] |= MMX_ARMOR;
			if (st->beaten[i]) st->missing[i] = d->holds[i] & ~st->found[i];
		}
		return;
	} else if (step != 4) return; /* a boss's introduction, the game over ... */
	else if (in < 4) { /* a stage loading */
		st->page = MMX_SAME;
		return;
	} else if (in > 6) return; /* the stage over: the weapon won, the password */
	st->page = MMX_WEAPONS_PAGE;
	int n = w[RAM_WEAPON] / 2;
	st->weapon = n >= MMX_WEAPONS ? 0 : n;
	for (int i = 1; i < MMX_ITEMS; ++i) {
		int e = w[RAM_ENERGY + (i - 1) * 2], left = e & 31;
		st->energy[i] = !(e & OWNED) ? -1 : left > FULL ? FULL : left;
	}
	st->energy[0] = FULL; /* (the X.Buster's: always drawn so) */
	/* (the game stops at the first it doesn't find) */
	bool there = true;
	for (int i = 0; i < MMX_TANKS; ++i) {
		int t = w[RAM_TANKS + i];
		there &= t >> 7;
		st->tank[i] = !there ? -1 : (t & 15) > TANK_FULL ? TANK_FULL : t & 15;
	}
	st->cap = w[RAM_CAP] > 32 ? 32 : w[RAM_CAP] & ~1;
	st->health = w[RAM_HEALTH] & 127;
	if (st->health > st->cap) st->health = st->cap;
	st->lives = w[RAM_LIVES] > 9 ? 9 : w[RAM_LIVES];
	st->armor = w[RAM_UPGRADES] & 15;
}

MmxSwitch mmx_can_switch(const uint8_t* w) {
	if (w[RAM_MODE] != 2 || w[RAM_GAME_STEP] != 4 || w[RAM_STAGE_STEP] != 4 || w[RAM_MENU] || w[RAM_CLEARED] || w[RAM_SCENE] || w[RAM_ENDING] || !(w[RAM_HEALTH] & 127)) return MMX_CANT;
	/* (as the game's own switching code asks: 8199D3) */
	return w[RAM_SHOTS] || w[RAM_X_STATE] == 0x18 || w[RAM_X_STATE] == 0x42 ? MMX_WAIT : MMX_CAN;
}
static bool usable(const uint8_t* w, int weapon) {
	return !weapon || w[RAM_ENERGY + (weapon - 1) * 2] & OWNED;
}
/* the options' button as the pad has it */
static int pad_of(int b) {
	return (b & 0x80 ? 0x8000 : 0) | (b & 0x40 ? 0x4000 : 0) | (b & 0x20 ? 0x80 : 0) | (b & 0x10 ? 0x40 : 0) | (b & 0x08 ? 0x20 : 0) | (b & 0x04 ? 0x10 : 0) | (b & 0x02 ? 0x2000 : 0) | (b & 0x01 ? 0x1000 : 0);
}
int mmx_shot_button(const uint8_t* w) {
	return pad_of(w[RAM_SHOT]);
}
const WriteRange* mmx_write_ranges(int* n) {
	static const WriteRange ok[] = {
		{ 0x7E0000 + RAM_WEAPON, 1, "the weapon in use (MMX-5)" },
		{ 0x7E0000 + ITEMS_AT, ITEMS_END - ITEMS_AT, "the game's items: a health capsule (MMX-13)" },
		{ 0x7E0000 + RAM_TANKS, MMX_TANKS, "the Sub Tanks (MMX-13)" },
	};
	*n = 3;
	return ok;
}
void mmx_tap_start(MmxTap* t, int weapon) {
	*t = (MmxTap) { .to = weapon };
}
static int tap_end(MmxTap* t, const char* why) {
	t->to = -1, t->why = why;
	return 0;
}
#define TAP_WAIT 60           /* frames for a shot to go: a second */
#define TAP_STUCK 5
int mmx_tap_frame(MmxTap* t, const uint8_t* w, int player, Write out[1], int* n, bool* noShot) {
	*n = 0, *noShot = false;
	int now = w[RAM_WEAPON] / 2, to = t->to;
	MmxSwitch can = mmx_can_switch(w);
	if (can == MMX_CANT || now >= MMX_WEAPONS || !usable(w, to)) return tap_end(t, "the game doesn't switch now");
	if (t->hold > 0) {
		--t->hold;
		return t->pad;
	}
	if (now == to) return tap_end(t, "in use");
	if (t->gap > 0) {
		--t->gap;
		return 0;
	}
	if (can == MMX_WAIT) return ++t->wait > TAP_WAIT ? tap_end(t, "a shot on the screen for a second") : 0;
	/* (Select L or R still down from before: another press of it wouldn't be new) */
	if (w[RAM_X_PAD] & 0x30) return ++t->wait > TAP_WAIT ? tap_end(t, "Select L or R held") : 0;
	t->stuck = t->from == now ? t->stuck + 1 : 0;
	if (t->stuck > TAP_STUCK) return tap_end(t, "the game doesn't answer");
	t->from = now;
	int l = pad_of(w[RAM_SELECT_L]), r = pad_of(w[RAM_SELECT_R]);
	int on = 0, back = 0; /* presses each way, past those not X's */
	for (int i = now; i != to; i = (i + 1) % MMX_WEAPONS) on += usable(w, (i + 1) % MMX_WEAPONS);
	for (int i = now; i != to; i = (i + MMX_WEAPONS - 1) % MMX_WEAPONS) back += usable(w, (i + MMX_WEAPONS - 1) % MMX_WEAPONS);
	t->hold = 1, t->gap = 2;
	if (r && on == 1) return t->pad = r;
	if (l && back == 1) return t->pad = l;
	if (!to && l && r) return t->pad = l | r; /* (both at once: straight to the X.Buster) */
	/* further: from the place beside it, X's weapon or not (the game steps
	 * from there to the next that is). Never from the X.Buster's, 0: with that
	 * in place the game would keep its energy in the fourth Sub Tank's byte */
	int beside = r && to >= 2 ? to - 1 : l && to && to < MMX_WEAPONS - 1 ? to + 1 : 0;
	if (beside) {
		/* no shot may leave in this frame: one charged that the player lets go
		 * of now goes first; a new press of the button comes a frame later */
		bool shot = (player & pad_of(w[RAM_SHOT])) != 0, was = w[RAM_X_PAD_2] & 0x40;
		if (was && !shot) return t->hold = t->gap = 0;
		out[0] = (Write) { 0x7E0000 + RAM_WEAPON, (uint8_t) (beside * 2) };
		*n = 1, *noShot = shot && !was, t->beside = beside, t->hold = 0;
		return beside < to ? r : l;
	}
	return t->pad = !l || (r && on <= back) ? r : l; /* (0 with neither: it ends as not answered) */
}
int mmx_tap_after(MmxTap* t, const uint8_t* w, Write out[1]) {
	int beside = t->beside;
	t->beside = 0;
	if (!beside || w[RAM_WEAPON] != beside * 2) return 0;
	out[0] = (Write) { 0x7E0000 + RAM_WEAPON, (uint8_t) (t->from * 2) };
	return 1;
}

/* ---- MMX-13: a Sub Tank, by one of the game's own health capsules */
static int tank_of(const uint8_t* w, int tank) {
	int t = w[RAM_TANKS + tank];
	return t & 0x80 ? t & 15 : 0;
}
/* what it gives, as on the game's weapons screen (80C6D3): a unit for each of
 * its own, or two. The game means to ask if this tank is full, but looks for
 * it by X's health: with 9 or less it reads where no memory is, and the
 * answer's yes */
static int tank_gives(const uint8_t* w, int tank) {
	int health = w[RAM_HEALTH] & 127;
	return tank_of(w, tank) * (health < 10 || (w[RAM_TANKS + health - 10] & 15) >= TANK_FULL ? 2 : 1);
}
static bool standing_still(const uint8_t* w) {
	for (int i = 0; i < 7; ++i) {
		if (w[RAM_STILL + i]) return true;
	}
	return false;
}
bool mmx_tank_usable(const uint8_t* w, int tank) {
	int health = w[RAM_HEALTH] & 127;
	return tank >= 0 && tank < MMX_TANKS && tank_of(w, tank) && health && health < w[RAM_CAP] && w[RAM_MENU_KEY]
	    && w[RAM_MODE] == 2 && w[RAM_GAME_STEP] == 4 && w[RAM_STAGE_STEP] == 4 && !w[RAM_MENU] && !w[RAM_MENU_OFF] && !w[RAM_CLEARED] && !w[RAM_SCENE] && !w[RAM_ENDING] && !standing_still(w);
}
int mmx_tank_would(const uint8_t* w, int tank) {
	int to = (w[RAM_HEALTH] & 127) + tank_gives(w, tank);
	return to > w[RAM_CAP] ? w[RAM_CAP] : to;
}
int mmx_menu_button(const uint8_t* w) {
	return pad_of(w[RAM_MENU_KEY]);
}
void mmx_tank_start(MmxTankUse* u, int tank) {
	*u = (MmxTankUse) { .tank = tank };
}
void mmx_tank_resume(MmxTankUse* u, int tank, int at) {
	if (tank >= 0 && tank < MMX_TANKS && at >= ITEMS_AT && at < ITEMS_END && (at - ITEMS_AT) % ITEM_SIZE == 0) *u = (MmxTankUse) { .tank = tank, .at = at };
}
static int use_end(MmxTankUse* u, const char* why) {
	u->tank = -1, u->why = why;
	return 0;
}
static Write byte_at(int at, int value) {
	return (Write) { 0x7E0000u + (uint32_t) at, (uint8_t) value };
}
#define TANK_WAIT 60          /* frames for a free place, or for the game to begin it: a second */
int mmx_tank_before(MmxTankUse* u, const uint8_t* w, Write out[MMX_TANK_WRITES]) {
	if (u->at) return 0;
	if (!mmx_tank_usable(w, u->tank)) return use_end(u, "it can't be used now");
	/* (hit a moment ago X blinks, there every other frame (818273): the game
	 * stands still as it is, so not in one that would leave him out) */
	if ((w[RAM_X_BLINKS] || w[RAM_X_STATE] == 0x0E) && !(w[RAM_COUNT] & 1) && ++u->frames <= TANK_WAIT) return 0;
	int at = ITEMS_AT;
	while (at < ITEMS_END && u16(w + at)) at += ITEM_SIZE; /* (as the game looks for one: 8282B9) */
	if (at >= ITEMS_END) return ++u->frames > TANK_WAIT ? use_end(u, "no place for a capsule") : 0;
	/* big, where X stands (off the screen the game would take it away), and
	 * just picked up */
	int n = 0;
	out[n++] = byte_at(at + 0x01, 2);
	out[n++] = byte_at(at + 0x02, 6);
	out[n++] = byte_at(at + 0x03, 0);
	out[n++] = byte_at(at + 0x05, w[RAM_X + 5]);
	out[n++] = byte_at(at + 0x06, w[RAM_X + 6]);
	out[n++] = byte_at(at + 0x08, w[RAM_X + 8]);
	out[n++] = byte_at(at + 0x09, w[RAM_X + 9]);
	out[n++] = byte_at(at + 0x0A, ITEM_HEALTH);
	out[n++] = byte_at(at + 0x0B, 0);
	out[n++] = byte_at(at, 1);
	u->at = at, u->frames = 0;
	return n;
}
int mmx_tank_after(MmxTankUse* u, const uint8_t* w, Write out[MMX_TANK_WRITES]) {
	int at = u->at, n = 0;
	if (!at) return 0;
	const uint8_t* o = w + at;
	bool ours = o[0] && o[1] == 2 && o[2] == 6 && o[0x0A] == ITEM_HEALTH;
	int gives = tank_gives(w, u->tank);
	if (ours && !(w[RAM_HEALTH] & 127)) return use_end(u, "X was lost"); /* (the capsule ends by itself, the tank's still full) */
	if (ours && o[3] == 2 && gives) { /* begun: how much, and the tank's done with */
		uint8_t t[MMX_TANKS];
		memcpy(t, w + RAM_TANKS, sizeof t);
		t[u->tank] = 0x80;
		for (int i = u->tank; i + 1 < MMX_TANKS && t[i + 1] & 0x80 && t[i + 1] & 15; ++i) t[i] = t[i + 1], t[i + 1] = 0x80; /* (80CDA1) */
		out[n++] = byte_at(at + 0x27, gives);
		for (int i = 0; i < MMX_TANKS; ++i) {
			if (t[i] != w[RAM_TANKS + i]) out[n++] = byte_at(RAM_TANKS + i, t[i]);
		}
		use_end(u, "X's health fills");
		return n;
	}
	if (ours && !o[3] && gives && ++u->frames <= TANK_WAIT) return 0; /* (a frame the game took two for) */
	if (ours && !o[3]) out[n++] = byte_at(at, 0), out[n++] = byte_at(at + 1, 0), out[n++] = byte_at(at + 2, 0);
	use_end(u, "the game didn't take it");
	return n;
}

/* ---- MMX-14: a boss's weakness */
static const uint8_t* damage_row(const Mmx* d, int row) {
	return row < DAMAGE_ROWS ? at(d, DAMAGE + (uint32_t) u16(at(d, DAMAGE + (uint32_t) row * 2))) : NULL;
}
/* the weapon that does the most in a row of the table, more than any other; 0 none */
static int weakest(const uint8_t* r) {
	int most = 1, weapon = 0;
	for (int i = 0; r && i < MMX_STAGES; ++i) {
		int v = r[SHOT_FIRST + i];
		if (v & 0x80 || v < most) continue; /* (80: something else than damage) */
		weapon = v == most ? 0 : i + 1, most = v;
	}
	return weapon;
}
int mmx_weak_tick(const Mmx* d, const uint8_t* w, MmxWeak* k) {
	int o = u16(w + RAM_BOSS), boss = 0, health = 0, row = 0;
	bool in = w[RAM_MODE] == 2 && w[RAM_GAME_STEP] == 4 && w[RAM_STAGE_STEP] == 4 && !w[RAM_ENDING] && o >= 0x0E00 && o < 0x1200 && w[o];
	if (in) boss = w[o + OBJ_NUMBER] & 127, health = w[o + OBJ_HEALTH] & 127, row = w[o + OBJ_ROW];
	if (boss && boss == k->boss && health < k->health) {
		int shot = w[RAM_LAST_SHOT], weapon = shot >= SHOT_CHARGED ? shot - SHOT_CHARGED + 1 : shot - SHOT_FIRST + 1;
		/* (a hit makes him safe for a moment, another row of the table: the one before it is meant) */
		const uint8_t* r = damage_row(d, k->row);
		if (weapon >= 1 && weapon <= MMX_STAGES && r && weakest(r) == weapon) k->known[boss] = (uint8_t) weapon;
	}
	k->boss = boss, k->health = health, k->row = row;
	return boss && health ? k->known[boss] : 0;
}

/* ---- the frame, W x H tiles with the pipes behind it, of its own tiles: the
 * sides, the top and the foot go on by repeating theirs, the rule across is
 * at `split` (0: none), the two uprights under it at u1 and u2 (each two tiles) */
static int frame_tile(int W, int H, int split, int u1, int u2, int x, int y, int* sy) {
	int L = 2, R = W - 3, T = 1, B = H - 2;
	if (y < T || y > B || x < L || x > R) { /* the pipes */
		*sy = !y ? 0 : y == H - 1 ? 27 : 1 + (y - 1) % 26;
		return x < 2 ? x : x >= W - 2 ? 30 + x - (W - 2) : 2 + (x - 2) % 28;
	}
	int mid = split ? split : (T + B) / 2 + 1; /* (no rule: the sides' joint half way) */
	int n = y - T, m = B - y, k = y - (mid - 4);
	if (x == L || x == R) { /* its sides, with their joint where the rule meets them */
		*sy = n < 4 ? 1 + n : m < 4 ? 26 - m : k >= 0 && k < 6 ? 11 + k : y < mid ? 5 : m > 5 ? 17 : 21;
		return x == L ? 2 : 29;
	}
	int upright = x == u1 || x == u1 + 1 ? 9 + x - u1 : x == u2 || x == u2 + 1 ? 9 + x - u2 : 0;
	if (n < 2 || m < 2) { /* its top and foot, two tiles each, a plate in the middle */
		int from = (W - 8) / 2;
		*sy = n < 2 ? 1 + n : 26 - m;
		if (*sy == 25 && upright) return upright;
		int s = x < 7 ? x : x > W - 8 ? x - (W - 32) : x >= from && x < from + 8 ? 12 + x - from : 7;
		return *sy == 25 && s > 8 && s < 12 ? 8 : *sy == 25 && s > 20 && s < 23 ? 23 : s;
	}
	if (split && (y == split || y == split + 1)) { /* the rule, with a joint over each upright */
		*sy = 15 + y - split;
		for (int i = 0; i < 2; ++i) {
			int u = i ? u2 : u1;
			if (x >= u - 1 && x <= u + 2) return 8 + x - (u - 1);
		}
		return x == L + 1 ? 3 : x == L + 2 ? 4 : x == R - 2 ? 27 : x == R - 1 ? 28 : 5;
	}
	if (x == L + 1 || x == R - 1) {
		*sy = 5;
		return x == L + 1 ? 3 : 28;
	}
	if (y > split && upright) {
		int j = y - split - 2;
		*sy = !j ? 17 : m == 2 ? 24 : (j - 1) % 4 < 2 ? 18 : 20;
		return upright;
	}
	*sy = 6; /* (green) */
	return 5;
}
static bool make_frame(Mmx* d, int W, int H, int split, int u1) {
	if (d->frameW == W && d->frameH == H && d->frameSplit == split) return false;
	d->frameW = W, d->frameH = H, d->frameSplit = split;
	int u2 = W - 2 - u1;
	uint32_t pal[8][16], green = colour(u16(at(d, COLOURS + (PAL_FRAME * 16 + GREEN) * 2)), 0);
	for (int i = 0; i < 8; ++i) {
		palette(at(d, COLOURS + (uint32_t) i * 32), pal[i], 0);
		pal[i][0] = green;
	}
	for (int y = 0; y < H; ++y)
		for (int x = 0; x < W; ++x) {
			int sy, sx = frame_tile(W, H, split, u1, u2, x, y, &sy), e = frame_word(d, sx, sy);
			tile(d, x * 8, y * 8, tile_at(d, e), pal[e >> 10 & 7], e & 0x4000, e & 0x8000);
		}
	return true;
}

/* ---- the page, in the screen's pixels, whole ones each (MMX-9) */
typedef struct {
	const Mmx* d;
	MmxQuad* q;
	int n;
} Page;
static void put(Page* p, Pic a, int x, int y, int k) {
	if (p->n < MMX_QUADS && a.w) p->q[p->n++] = (MmxQuad) { a.x, a.y, a.w, a.h, x, y, a.w * k, a.h * k };
}
/* a weapon's bar, seven tiles of four units; the game's own way of drawing it */
static void energy(Page* p, int n, bool dark, int x, int y, int k) {
	const Mmx* d = p->d;
	put(p, d->barEnd[dark][0], x, y, k);
	for (int i = 0; i < FULL / 4; ++i) {
		int left = n - i * 4;
		put(p, d->bar[dark][left < 0 ? 0 : left > 4 ? 4 : left], x + (i + 1) * 8 * k, y, k);
	}
	put(p, d->barEnd[dark][1], x + (FULL / 4 + 1) * 8 * k, y, k);
}
/* X's, as long as his health goes: a cap that isn't a multiple of four ends
 * in half a tile (80CC40). How many tiles */
static int health_tiles(const MmxState* st) {
	return st->cap / 4 + 2;
}
static void health(Page* p, const MmxState* st, int x, int y, int k) {
	const Mmx* d = p->d;
	int whole = st->cap / 4, now = st->would ? st->would : st->health;
	put(p, d->barEnd[0][0], x, y, k);
	for (int i = 0; i < whole; ++i) {
		int left = now - i * 4;
		put(p, d->bar[0][left < 0 ? 0 : left > 4 ? 4 : left], x + (i + 1) * 8 * k, y, k);
	}
	int over = now - whole * 4;
	put(p, st->cap & 2 ? d->halfEnd[over > 0 ? over : 0] : d->barEnd[0][1], x + (whole + 1) * 8 * k, y, k);
}
/* X, (x, y) where the game has (0, 0) */
static void x_himself(Page* p, const MmxState* st, int x, int y, int k) {
	Pic a = p->d->x[st->weapon];
	for (int i = X_PARTS - 1; i >= 0; --i) {
		const Part* q = &xParts[i];
		if (worn(q, st->armor)) put(p, (Pic) { a.x + q->tile % 16 * 8, a.y + q->tile / 16 * 8, 8, 8 }, x + q->x * k, y + q->y * k, k);
	}
}
/* an item: its icon, its name over its bar */
#define ITEM_W 88             /* (the longest name's end) */
#define ITEM_BAR_END 84
static void item(Page* p, const MmxState* st, int i, int x, int y, int k) {
	const Mmx* d = p->d;
	bool dark = i != st->weapon;
	put(p, d->icon[dark][i], x, y, k);
	put(p, d->name[dark][i], x + 24 * k, y, k);
	energy(p, st->energy[i], dark, x + 16 * k, y + 8 * k, k);
}
static int least(int a, int b) {
	return a < b ? a : b;
}

/* MMX-12: eight stages, four across, in the order they stand round the
 * game's stage select from the top */
static const uint8_t stageOrder[MMX_STAGES] = { 0, 7, 3, 6, 1, 5, 4, 2 };
static void stage_page(Page* p, const MmxState* st, int w, int k, int ox, int oy, int W, int H) {
	const Mmx* d = p->d;
	int t = 8 * k, x0 = ox + 4 * t, x1 = ox + (W - 4) * t, y0 = oy + 3 * t, y1 = oy + (H - 3) * t;
	put(p, d->stages, (w - d->stages.w * (k + 1)) / 2, y0 + k, k + 1);
	y0 += 16 * k;
	int across = (x1 - x0) / 4, down = (y1 - y0) / 2, kf = 1, kn, ki, tall;
	/* the portraits as big as there's room for, the name and the items two thirds of that */
#define SIZES(f) (ki = least((f) * 2 / 3, across / (3 * 24)), ki = ki < 1 ? 1 : ki, kn = least(ki, (across - 2 * k) / (9 * 8)), kn = kn < 1 ? 1 : kn, tall = FACE_H * (f) + 5 * k + 8 * kn + d->sub[0].h * ki)
	while (SIZES(kf + 1) <= down - 6 * k && FACE_W * (kf + 1) <= across - 4 * k) ++kf;
	SIZES(kf);
#undef SIZES
	for (int i = 0; i < MMX_STAGES; ++i) {
		int s = stageOrder[i], mid = x0 + i % 4 * across + across / 2, y = y0 + i / 4 * down + (down - tall) / 2;
		put(p, d->face[st->beaten[s]][s], mid - FACE_W * kf / 2, y, kf);
		y += FACE_H * kf + 5 * k / 2;
		put(p, d->stageName[s], mid - d->stageName[s].w * kn / 2, y, kn);
		y += 8 * kn + 5 * k / 2 + d->sub[0].h * ki / 2;
		/* what's shown of its items, in a row round the middle */
		Pic row[3];
		int n = 0, wide = 0, shown = st->found[s] | st->missing[s], piece = 0;
		while (piece < 3 && !(d->armorBit[s] >> piece & 1)) ++piece;
		if (shown & MMX_HEART) row[n++] = d->heart[!(st->found[s] & MMX_HEART)];
		if (shown & MMX_SUB) row[n++] = d->sub[!(st->found[s] & MMX_SUB)];
		if (shown & MMX_ARMOR) row[n++] = d->part[!(st->found[s] & MMX_ARMOR)][piece];
		for (int j = 0; j < n; ++j) wide += row[j].w * ki + (j ? 5 * ki : 0);
		for (int j = 0, x = mid - wide / 2; j < n; x += (row[j].w + 5) * ki, ++j) put(p, row[j], x, y - row[j].h * ki / 2, ki);
	}
}

int mmx_layout(Mmx* d, const MmxState* st, int w, int h, MmxQuad* out, int hits[MMX_HITS][4], bool* newFrame) {
	Page p = { .d = d, .q = out };
	*newFrame = false;
	memset(hits, 0, sizeof(int[MMX_HITS][4]));
	if ((st->page != MMX_WEAPONS_PAGE && st->page != MMX_STAGE_PAGE) || w < 256 || h < 224) return 0;
	/* the frame's scale: 4 on every screen of the Duo and the Thor */
	int k = least(h / 230, w / 300);
	if (k < 1) k = 1;
	int t = 8 * k, W = (w + t - 1) / t, H = (h + t - 1) / t;
	if (W * 8 > FRAME_W) W = FRAME_W / 8;
	if (H * 8 > FRAME_H) H = FRAME_H / 8;
	if (st->page == MMX_STAGE_PAGE) {
		*newFrame = make_frame(d, W, H, 0, -9);
		int ox = (w - W * t) / 2, oy = (h - H * t) / 2;
		put(&p, (Pic) { 0, 0, W * 8, H * 8 }, ox, oy, k);
		stage_page(&p, st, w, k, ox, oy, W, H);
		return p.n;
	}
	int foot = H >= 32 ? 7 : 6;  /* the panel's tiles below the rule */
	int split = H - 5 - foot, u1 = 4 + ((W - 8) * (W > 48 ? 28 : 25) + 50) / 100, u2 = W - 2 - u1;
	*newFrame = make_frame(d, W, H, split, u1);
	int ox = (w - W * t) / 2, oy = (h - H * t) / 2;
	put(&p, (Pic) { 0, 0, W * 8, H * 8 }, ox, oy, k);

	/* above: the title, then two columns of five */
	int top = oy + 3 * t;
	put(&p, d->title, (w - d->title.w * (k + 1)) / 2, top + 3 * k / 2, k + 1);
	int y0 = top + 29 * k / 2, y1 = oy + split * t + k / 2, x0 = ox + 4 * t, x1 = ox + (W - 4) * t;
	int column = (x1 - x0) / 2, row = (y1 - y0) / 5, ki = least(row / 16, column / ITEM_W);
	if (ki < 1) ki = 1;
	for (int i = 0; i < MMX_ITEMS; ++i) {
		if (st->energy[i] < 0) continue; /* MMX-4 */
		int x = x0 + i / 5 * column, y = y0 + i % 5 * row;
		hits[i][0] = x, hits[i][1] = y, hits[i][2] = column, hits[i][3] = row;
		int left = x + (column - ITEM_W * ki) / 2;
		item(&p, st, i, left, y + (row - 16 * ki) / 2, ki);
		if (i && i == st->mark) { /* MMX-14: at its end, nearer it than what's to its right, as big as there's room for */
			int room = column - ITEM_W * ki, ks = least(ki + 1, (room - 4 * k) / 12);
			if (ks < 1) ks = 1;
			int name = 24 + d->name[0][i].w, end = left + (name > ITEM_BAR_END ? name : ITEM_BAR_END) * ki;
			put(&p, d->skull, end + (room > 24 * ks ? 6 : 2) * ki, y + (row - 13 * ks) / 2, ks);
		}
	}

	/* below: the Sub Tanks, X, the lives */
	int floor_ = oy + (H - 3) * t, ceiling = oy + (split + 2) * t, tall = d->xBottom - d->xTop + 1;
	int big = (floor_ - ceiling - 12 * k) / tall;
	if (big < 1) big = 1;
	int c1 = ox + (4 + u1) * t / 2, c2 = ox + (u1 + 2 + u2) * t / 2, c3 = ox + (u2 + 2 + W - 4) * t / 2;
	int kt = big > 1 ? big - 1 : 1;
	for (int i = 0; i < MMX_TANKS; ++i) {
		int middle = (ceiling + floor_ - 11 * k) / 2, left = ox + 4 * t;
		if (st->tank[i] >= 0) put(&p, d->tank[i != st->lit][st->tank[i]], c1 + (i % 2 ? 4 : -20) * kt, middle + (i / 2 ? 4 : -20) * kt, kt);
		/* (each a quarter of the panel to tap) */
		int* q = hits[MMX_ITEMS + i];
		q[0] = i % 2 ? c1 : left, q[1] = i / 2 ? middle : ceiling, q[2] = i % 2 ? ox + u1 * t - c1 : c1 - left, q[3] = i / 2 ? floor_ - middle : middle - ceiling;
	}
	Pic label = st->lit >= 0 && d->use.w ? d->use : d->subTank; /* MMX-13: USE? */
	put(&p, label, c1 - label.w * k / 2, floor_ - 7 * k, k);
	x_himself(&p, st, c2 - X_MIDDLE * big, floor_ - 11 * k - (d->xBottom + 1) * big, big);
	health(&p, st, c2 - (health_tiles(st) * 8 - (st->cap & 2 ? 4 : 0)) * k / 2, floor_ - 7 * k, k);
	int mid = (ceiling + floor_) / 2;
	put(&p, d->head, c3 - d->head.w * big / 2, mid - 3 * k - d->head.h * big, big);
	put(&p, d->digit[st->lives], c3 - 4 * big, mid + 3 * k, big);
	return p.n;
}

void mmx_own_screen(Mmx* d, const MmxState* st, uint32_t* px) {
	/* the game's frame as its table has it, a line up: the console's first is 1 */
	MmxQuad q[MMX_QUADS];
	Page p = { .d = d, .q = q };
	d->frameW = 0;
	make_frame(d, 32, 28, 15, 9);
	d->frameW = 0; /* (the next page makes its own again) */
	put(&p, (Pic) { 0, 0, 256, 224 }, 0, 0, 1);
	put(&p, d->title, 72, 24, 1);
	for (int i = 0; i < MMX_ITEMS; ++i) {
		if (st->energy[i] >= 0) item(&p, st, i, i < 5 ? 32 : 136, 40 + i % 5 * 16, 1);
	}
	for (int i = 0; i < MMX_TANKS; ++i) {
		if (st->tank[i] >= 0) put(&p, d->tank[i != st->lit][st->tank[i]], 32 + i % 2 * 24, 144 + i / 2 * 24, 1);
	}
	put(&p, d->subTank, 32, 192, 1);
	x_himself(&p, st, 0, 1, 1);
	health(&p, st, 88, 192, 1);
	put(&p, d->head, 192, 144, 1);
	put(&p, d->digit[st->lives], 200, 176, 1);
	for (int i = 0; i < 256 * 224; ++i) px[i] = 0xFF000000u;
	for (int i = 0; i < p.n; ++i)
		for (int y = 0; y < q[i].h; ++y)
			for (int x = 0; x < q[i].w; ++x) {
				uint32_t c = d->atlas[(q[i].sy + y) * ATLAS_W + q[i].sx + x];
				int X = q[i].x + x, Y = q[i].y + y - 1;
				if (c >> 24 && X < 256 && Y >= 0 && Y < 224) px[Y * 256 + X] = c;
			}
}
