/* Donkey Kong Country 3's second screen (dkc3.h;
 * docs/games/donkey-kong-country-3.md, "How it's found", and
 * tools/labels/448EEC19.txt for every address below). The counters, letters,
 * coins, flags and lettering are in the cartridge uncompressed; the
 * television and the title are packed as the second game's screens are
 * (dkcart.h), their tables another way (table), the names a third (texts). */
#include "dkc3.h"
#include "dkcart.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* ---- the cartridge */
#define POSES 0xBC8000        /* 5 bytes a pose: where it is, its box */
#define POSE_STEP 5
#define POSE_LETTERS 0x206C   /* K O N G turning, eight poses each */
#define LETTER_FACE 0
#define LETTER_REST 256       /* frames from one turn of the collected ones to the next (DKC3-11) */
#define POSE_BEAR_COIN 0x2733 /* the coins turning, eight poses each */
#define POSE_DK_COIN 0x275B
#define POSE_BONUS_COIN 0x2783
#define BEAR_COIN_FACE 1      /* the pose with the face to us: what a grey one shows */
#define DK_COIN_FACE 4
#define BONUS_COIN_FACE 1
#define POSE_LIVES 0x22D3     /* Dixie's head, whoever leads */
#define POSE_SIGN 0x43DF      /* the title's "Double Trouble!", and its "TM" */
#define POSE_SIGN_TM 0x43E4
#define PAL_COUNTERS 0xFD38CB /* sprite palettes, 15 colours each */
#define PAL_LIVES 0xFD341B    /* (the game darkens it while Kiddy leads) */
#define PAL_BEAR_COIN 0xFD3B9B
#define PAL_COINS 0xFD3B7D    /* the DK and Bonus Coins */
#define PAL_TV_COINS 0xFD3BB9 /* the television's */
#define PAL_BIRD 0xFD3CE5
#define PAL_ITEMS 0xFD4F25    /* those held, and the clock */
#define PAL_ITEMS_2 0xFD3B7D  /* the mirror and the bowling ball, and the cogs */
#define PAL_UNKNOWN 0xFD34CF  /* the question mark */
#define PAL_GIVEN 0xFD4F43
#define PAL_GIVEN_2 0xFD4F61
#define PAL_SIGN 0xFD49FD
#define PAL_MAP 0xFD4F25      /* the map's lettering */
#define PAL_FLAG 0xFD43C3     /* pink with 8 to 11, blue with the four after them */
#define PAL_KREM_FLAG 0xFD4949
#define DIGITS 0xFFE380       /* 0 to 9, 8 x 16: the top halves, the bottom ones 0x140 on */
#define BANANA 0xFFE600       /* the counter's banana, eight pictures: the same, 0x200 on */
#define FONT 0xFC0000         /* the lettering: 8 x 16, 64 bytes a picture */
#define FONT_OF 0xF6F42C      /* a byte a sign, from "!" on: its picture */
#define FONT_FIRST 0x21
#define FONT_N 0x3E
#define SIGN_COLON "@"
#define SIGN_PERCENT "\\"
#define TV_TILES 0xD2FF14     /* packed: Wrinkly's television, 4 bits a pixel */
#define TV_TABLE 0xE88052
#define TV_COLOURS 0xFD8361   /* its eight palettes */
#define TV_NUMBERS_PAL 6      /* the one its numbers have */
#define TRAY_TILES 0xEA0B39   /* packed, 2 bits a pixel: the items' row and the cogs' tray */
#define TRAY_TABLE 0xEA0A88   /* packed: 32 x 9 */
#define TITLE_TILES 0xCCFE3D  /* packed: the title's picture */
#define TITLE_TABLE 0xE87581
#define TITLE_NAME_TILES 0xE9342E /* and "Dixie Kong's" over it */
#define TITLE_NAME_TABLE 0xE9339E
#define TITLE_COLOURS 0xFD7701
#define TV_POSE_BEAR 0x280    /* the television's coins, eight poses each, and its bird */
#define TV_POSE_BONUS 0x2A8
#define TV_POSE_DK 0x320
#define TV_BEAR_TILES 0xC04886
#define TV_BONUS_TILES 0xC04C26
#define TV_DK_TILES 0xC05206
#define ITEMS 0xFC3020        /* 16 x 16, eight of them: the bottom halves 0x200 on */
#define TWO_SKIS 0xFC3420
#define UNKNOWN 0xFC3460
#define CLOCK 0xFC34A0
#define COG 0xFC3D00          /* four tiles, mirrored: its right one, its left, then those below */
#define FLAGS 0xFC0000        /* (the flags' tiles are given from here) */
#define LEVELS 0xFD0000       /* 2 bytes a level: its record */
#define MAPS 0xB4CFB9         /* 2 bytes a map: its record; +6 its spots */
#define SPOT_SIZE 11          /* a spot: its name, what it is, x, y, its ways */
#define TEXT_LANGUAGE 0xB79DF2 /* a byte a language: its texts from TEXTS on */
#define TEXTS 0xB79DF5        /* 4 bytes a text: how many letters, where */
#define TEXT_TREES 0xB79DE6   /* 2 bytes a language: its tree from TEXT_TREE on */
#define TEXT_BASES 0xB79DEC
#define TEXT_TREE 0xB79EE5
#define TEXT_BANK 0xFA0000
#define TEXT_NAMES 14         /* the text with the maps' names, counted from 1 */
#define NAMES 0x55
#define WORLD_NAME 0x42       /* the first world's among them */

/* ---- places, by their numbers in the table at 7E0632 */
#define BOSSES 0x1D           /* a world's, one after the other */
#define LEVEL_FIRST 0x25
#define LEVEL_LAST 0x4C
#define ROCKET_RUSH 0x4C      /* no bonus rooms: the game marks them won from the start */
#define CAVE_FIRST 0x10       /* the birds' */
#define ROOM_FIRST 0x50
#define END_ROOMS 0x1A        /* where the three underwater levels end */
#define END_ROOMS_LAST 0x1C
#define SWANKYS_GAME 0x4D     /* the inside of his tent: a room as a level's */
#define REACHED 1
#define BEATEN 2
#define ROOM_1 4              /* and 8, 10 */
#define ROOMS_ALL 0x1C
#define DK_COIN 0x20
#define BY_KIDDY 0x40

/* ---- the game's memory */
#define RAM_MODE 0x004E       /* three bytes: what kind of screen is up */
#define RAM_CLOCK 0x005A      /* a frame each */
#define RAM_ROOM 0x00C0       /* a level's or a bonus room's own number */
#define RAM_PLAYED 0x00C2     /* four bytes: the same in a level, stopped while paused */
#define RAM_FLAGS 0x05AF      /* 8000 a demonstration, the album, the credits */
#define RAM_DONE 0x05B1       /* 40: one more for the percentage */
#define RAM_LEVEL 0x05B9
#define RAM_BEAR_COINS 0x05C9
#define RAM_BONUS_COINS 0x05CB
#define RAM_BIRDS 0x05CD
#define RAM_DK_COINS 0x05CF
#define RAM_BANANAS 0x05D3    /* in decimal digits */
#define RAM_LIVES 0x05D5
#define RAM_LETTERS 0x05D7
#define RAM_FILE 0x05D9
#define RAM_WORLD 0x05E5
#define RAM_SPOT 0x05E7
#define RAM_COGS 0x0603       /* those in hand, then those Boomer has */
#define RAM_HELD 0x0605
#define RAM_GIVEN 0x0607
#define RAM_PLACES 0x0632
#define RAM_LANGUAGE 0x06D6
#define RAM_BANANAS_SHOWN 0x18CB
#define RAM_BANANAS_TIMER 0x18CF
#define RAM_LIVES_SHOWN 0x18D1
#define RAM_LIVES_TIMER 0x18D5
#define RAM_BANANAS_KEPT 0x18F1 /* in a room that counts something: 8000 and the player's own */
#define RAM_ROOM_TYPE 0x075C  /* 2 a bonus room */
#define RAM_ROOM_KIND 0x075E  /* its kind: 3 and 4 count something, at the top left */
#define RAM_LETTERS_OBJ 0x18DD /* the object with the row of letters; 0 none */
#define RAM_COIN_OBJ 0x18DF   /* the coin just taken's */
/* an object: its place in memory and these on */
#define OBJ_FIRST 0x0878
#define OBJ_LAST 0x1412
#define OBJ_TILE 0x1E         /* its first tile */
#define OBJ_STATE 0x38
#define OBJ_LETTERS 0x5C      /* the row's: a word each, across and down; 0 it isn't there */
#define LETTERS_IN_ROW 3      /* (1 and 2: the one just taken, on its way) */
#define LETTERS_ALL 5         /* all four: they flash, then fly */
#define COIN_THERE 2          /* the coin in its place at the top */
#define SKI 0x0002
#define SKI_2 0x2000

/* RAM_MODE */
#define MODE_LEVEL 0xB38076
#define MODE_MAP 0xB4B179

/* ---- the atlas */
#define ATLAS_W 528
#define ATLAS_H 1860
#define SCREEN_W 256
#define SCREEN_H 224
#define FLAG_W 22
#define FLAG_H 19
enum { LIMP_PINK, FLYING_PINK, LIMP_BLUE, FLYING_BLUE, FLAG_KREM, FLAG_KINDS };
#define BIRD_PICS 7

struct Dkc3 {
	DkcArt art;
	uint32_t atlas[ATLAS_W * ATLAS_H];
	ArtPic frame, room;       /* the television without its glass; what the glass mirrors */
	ArtPic behind[DKC3_MAP + DKC3_WORLDS]; /* DKC3-16 (the television's is empty) */
	Dkc3Backdrop backdrop;
	ArtPic tray;              /* the items' row and the cogs' tray, from line 92 of the game's screen */
	ArtPic font[2][FONT_N];   /* the map's yellow, the television's green */
	ArtPic digit[10], banana[8], lives, letter[4][8], letterGrey[4], dot[2];
	ArtCoin bear, bonus, dk;
	ArtPic dkBack[8];         /* its other side: the DK Coin turns all the way round */
	ArtPic tvBear[8], tvBonus[8], tvDk[8], bird[BIRD_PICS], clock, cog;
	ArtPic item[2][DKC3_ITEMS], twoSkis[2], unknown; /* ([1]: given away) */
	ArtPic flag[FLAG_KINDS][2][8]; /* ([1]: with the pennant) */
	char text[2][2048];
	int name[2][NAMES];
	struct {
		uint8_t level[DKC3_ROWS]; /* in the path's order, the boss last */
		int n;
	} world[DKC3_WORLDS];
	uint8_t nameOf[256];      /* a level's name, from 1; 0: not one of the maps' */
	uint8_t bonusRoom[256][DKC3_ROOMS], nRooms[256];
};

/* ---- the screens' tables: a byte of flags, how many words; then bits, the
 * high one first: the flips, a palette each, a tile each, all in runs */
typedef struct {
	const uint8_t *p, *end;
	int at;
} Bits;
static int bits(Bits* b, int n) {
	int v = 0;
	for (; n--; ++b->at) v = v << 1 | (b->p + b->at / 8 < b->end ? b->p[b->at / 8] >> (7 - b->at % 8) & 1 : 0);
	return v;
}
static int table(const DkcArt* a, uint32_t cpu, uint8_t* out, int most) {
	const uint8_t* h = art_at(a, cpu);
	int flags = h[0], n = art_u16(h + 1);
	uint16_t w[1024];
	Bits b = { h + 3, a->rom + ART_ROM_SIZE, 0 };
	if (n > most || n > 1024) return 0;
	for (int i = 0; i < n; ++i) w[i] = (uint16_t) ((flags & 0xE0) << 8);
#define PUT(v) \
	do { \
		if (i >= n) return 0; \
		w[i++] |= (uint16_t) (v); \
	} while (0)
	for (int f = 0; f < 3; ++f) { /* (before the sprites, then the two flips) */
		if (!(flags >> f & 1)) continue;
		for (int i = 0;;) {
			int v = bits(&b, 2), k = 1;
			if (v & 2 && !(k = bits(&b, 6))) break;
			while (k--) PUT((v & 1) << (13 + f));
		}
	}
	for (int i = 0;;) {
		int v = bits(&b, 4), k = 1;
		if (v & 8 && !(k = bits(&b, 4))) break;
		while (k--) PUT((v & 7) << 10);
	}
	for (int i = 0;;) {
		int v = bits(&b, 12), k = 1, t = v & 1023, step = 0;
		if (v & 0x800) k = bits(&b, 4), step = v & 0x400 ? -1 : 1; /* (tiles one after the other) */
		else if (v & 0x400 && !(k = bits(&b, 6))) break;
		for (; k--; t += step) PUT(t & 1023);
	}
#undef PUT
	for (int i = 0; i < n; ++i) out[i * 2] = (uint8_t) w[i], out[i * 2 + 1] = (uint8_t) (w[i] >> 8);
	return n;
}

/* ---- pictures */
/* the television's coins and bird are kept an older way: how many pieces of
 * 16 x 16, how many of 8 x 8 and their first tile, two bytes, then each
 * one's x and y (from 128, 128). The tiles are elsewhere, 16 a row. */
static ArtPic small_pose(Dkc3* d, int number, uint32_t tiles, const uint32_t* pal) {
	const uint8_t* p = art_at(&d->art, (uint32_t) (art_word(&d->art, POSES + (uint32_t) number) | *art_at(&d->art, POSES + (uint32_t) number + 2) << 16));
	int big = p[0], all = big + p[1], first = p[2];
	int x0 = 256, y0 = 256, x1 = 0, y1 = 0;
	if (all > 8) return (ArtPic) { 0 };
	const uint8_t* xy = p + 5;
	for (int i = 0; i < all; ++i) {
		int s = i < big ? 16 : 8, x = xy[i * 2], y = xy[i * 2 + 1];
		if (x < x0) x0 = x;
		if (y < y0) y0 = y;
		if (x + s > x1) x1 = x + s;
		if (y + s > y1) y1 = y + s;
	}
	if (x1 - x0 > 64 || y1 - y0 > 64) return (ArtPic) { 0 };
	ArtPic q = art_room(&d->art, x1 - x0, y1 - y0);
	if (!q.w) return q;
	for (int i = all - 1; i >= 0; --i) /* (the console draws the first piece over the rest) */
		for (int j = 0; j < (i < big ? 4 : 1); ++j) {
			int t = i < big ? i * 2 + j % 2 + j / 2 * 16 : first + i - big;
			art_tile(&d->art, q, xy[i * 2] - x0 + j % 2 * 8, xy[i * 2 + 1] - y0 + j / 2 * 8, art_at(&d->art, tiles + (uint32_t) t * 32), pal);
		}
	q.dx = x0 - 128, q.dy = y0 - 128;
	return q;
}

/* the flags of the map (DKC3-3): tiles from FLAGS on, and where they go from
 * the top of the pole. The last is the pole's foot. */
typedef struct {
	int16_t tile;
	int8_t x, y;
} Piece;
#define FOOT { 0x21A0, -1, 16 }
static const Piece FLYING[8][4] = {
	{ { 0x22C0, 0, 0 }, { 0x22E0, 0, 8 }, { 0x2300, 2, 2 }, FOOT },
	{ { 0x2340, 0, 0 }, { 0x2360, 0, 8 }, { 0x2380, 3, 2 }, FOOT },
	{ { 0x23A0, 0, 0 }, { 0x23C0, 0, 8 }, { 0x23E0, 5, 0 }, FOOT },
	{ { 0x2400, 0, 8 }, { 0x2420, 0, 0 }, { 0x2440, 6, 2 }, FOOT },
	{ { 0x2480, 0, 0 }, { 0x24A0, 0, 8 }, { 0x24C0, 6, 2 }, FOOT },
	{ { 0x2500, 0, 8 }, { 0x2520, 0, 0 }, { 0x2540, 6, 2 }, FOOT },
	{ { 0x2580, 0, 0 }, { 0x25A0, 0, 8 }, { 0x25C0, 4, 1 }, FOOT },
	{ { 0x25E0, 0, 0 }, { 0x2600, 0, 8 }, { 0x2620, 2, 2 }, FOOT },
};
static const Piece LIMP[4][4] = {
	{ { 0x2640, 0, 0 }, { 0x2660, 0, 8 }, FOOT },
	{ { 0x2680, 0, 0 }, { 0x26A0, 0, 8 }, FOOT },
	{ { 0x26C0, 0, 0 }, { 0x26E0, 0, 8 }, FOOT },
	{ { 0x2700, 0, 0 }, { 0x2720, 0, 8 }, FOOT },
};
static const Piece KREM[8][4] = {
	{ { 0x2740, 0, 0 }, { 0x2760, 0, 8 }, { 0x2780, 2, 1 }, FOOT },
	{ { 0x27A0, 0, 0 }, { 0x27C0, 0, 8 }, { 0x27E0, 4, -1 }, FOOT },
	{ { 0x2800, 0, 0 }, { 0x2820, 0, 8 }, { 0x2840, 6, -1 }, FOOT },
	{ { 0x2860, 0, 0 }, { 0x2820, 0, 8 }, { 0x28A0, 7, 0 }, FOOT },
	{ { 0x28C0, 0, 0 }, { 0x28E0, 0, 8 }, { 0x2900, 7, 0 }, FOOT },
	{ { 0x2920, 0, 0 }, { 0x2360, 0, 8 }, { 0x2960, 6, 0 }, FOOT },
	{ { 0x2980, 0, 0 }, { 0x29A0, 0, 8 }, { 0x29C0, 5, 0 }, FOOT },
	{ { 0x29E0, 0, 0 }, { 0x2A00, 0, 8 }, { 0x2A20, 3, 1 }, FOOT },
};
static const Piece PENNANT[4][2] = {
	{ { 0x21C0, 3, 2 }, { 0x21E0, 5, 2 } },
	{ { 0x2200, 4, 2 }, { 0x2220, 3, 2 } },
	{ { 0x2240, 3, 2 }, { 0x2260, 4, 2 } },
	{ { 0x2280, 5, 2 }, { 0x22A0, 3, 2 } },
};
static void pieces(Dkc3* d, ArtPic q, const Piece* p, int n, const uint32_t* pal, const uint32_t* foot) {
	while (n--) { /* (the first over the rest) */
		if (p[n].tile) art_tile(&d->art, q, 5 + p[n].x, 1 + p[n].y, art_at(&d->art, FLAGS + (uint32_t) p[n].tile), p[n].tile == 0x21A0 ? foot : pal);
	}
}
static bool flags(Dkc3* d) {
	uint32_t pink[16], blue[16], krem[16];
	art_palette(&d->art, PAL_FLAG, pink);
	art_palette(&d->art, PAL_KREM_FLAG, krem);
	memcpy(blue, pink, sizeof blue);
	for (int i = 8; i < 12; ++i) blue[i] = pink[i + 4];
	for (int k = 0; k < FLAG_KINDS; ++k)
		for (int p = 0; p < (k == FLAG_KREM ? 1 : 2); ++p)
			for (int i = 0; i < 8; ++i) {
				ArtPic q = d->flag[k][p][i] = art_room(&d->art, FLAG_W, FLAG_H);
				if (!q.w) return false;
				const Piece* a = k == FLAG_KREM ? KREM[i] : k == LIMP_PINK || k == LIMP_BLUE ? LIMP[i & 3] : FLYING[i];
				pieces(d, q, a, 4, k == FLAG_KREM ? krem : k >= LIMP_BLUE ? blue : pink, pink);
				if (p) pieces(d, q, PENNANT[i & 3], 2, pink, pink);
			}
	return true;
}

static int least(int v, int most) {
	return v < most ? v : most;
}

/* a screen of two bits a pixel, four colours a palette, over what's there */
static void screen_2bpp(const uint8_t* tiles, const uint8_t* table_, int n, const uint8_t* colours, uint32_t* out, int pitch) {
	for (int i = 0; i < n; ++i) {
		int e = art_u16(table_ + i * 2), pl = (e >> 10 & 7) * 4;
		const uint8_t* one = tiles + (e & 1023) * 16;
		for (int y = 0; y < 8; ++y)
			for (int x = 0; x < 8; ++x) {
				int X = e & 0x4000 ? 7 - x : x, Y = e & 0x8000 ? 7 - y : y, v = (one[Y * 2] >> (7 - X) & 1) | (one[Y * 2 + 1] >> (7 - X) & 1) << 1;
				if (v) out[(i / 32 * 8 + y) * pitch + i % 32 * 8 + x] = art_colour(art_u16(colours + (pl + v) * 2));
			}
	}
}

/* DKC3-16: the pictures behind the pages. Each is made as the game shows it,
 * then darkened so that the page reads over it: the status page's green has
 * 3 to 1 over the middle of what each picture has (a test measures it). A world's map: its land, and
 * where that's clear the water, lit by the shallows or by a color of the
 * world's own (the console's color math). */
#define ROW 32
#define SCREEN_TILES (ROW * SCREEN_H / 8)
static const struct {
	uint32_t tiles, table, colours, shallows, shallowsTable; /* (0: none) */
	bool packedTable; /* packed as tiles are, not as tables */
	uint8_t lit[3];
} MAP_OF[DKC3_WORLDS] = {
	{ 0xCFFF7E, 0xE86F2B, 0xFD7D41, 0xD0FE01, 0xE871D7, false, { 0, 5, 10 } },
	{ 0xCAFDB5, 0xE86B7F, 0xFD6801, 0, 0, false, { 0, 0, 0 } },
	{ 0xC4F05F, 0xEAFEAB, 0xFD8BE1, 0xF6688A, 0xF666BB, false, { 0, 5, 10 } },
	{ 0xD4FFD7, 0xEA93BD, 0xFD8CE1, 0xF67029, 0xF66EE1, true, { 0, 5, 10 } },
	{ 0xC6FEFE, 0xE867D8, 0xFD6B01, 0, 0, false, { 0, 0, 0 } },
	{ 0xF7266A, 0xF72353, 0xFD8DE1, 0xF673D5, 0xF672D8, false, { 0, 5, 10 } },
	{ 0xC1FC3C, 0xEB017D, 0xFD8EE1, 0xF67816, 0xF676E3, false, { 6, 11, 16 } },
	{ 0xDBFE0E, 0xEA9638, 0xFD8FF9, 0xF67B9A, 0xF67A94, true, { 0, 5, 10 } },
};
#define WORLD_K3 4            /* (its map is snow) */
#define WATER_TILES 0xEB0B39  /* packed: the same on every map */
#define WATER_TABLE 0xEB081C
#define SNOW_TILES 0xE5F598   /* packed: the snow levels' tiles, then their mountains' */
#define SNOW_TILES_2 0xF70000
#define SNOW_TILES_AT 0x6000  /* (the mountains' table counts from here on) */
#define SNOW_TILES_2_AT 0x1140
#define SNOW_TABLE 0xF6254B
#define SNOW_COLOURS 0xFD5FC1
#define SELECT_TILES 0xD3FE2A /* packed: the file select's shelves */
#define SELECT_TABLE 0xEA0488
#define SELECT_COLOURS 0xFD8641
typedef struct {
	int percent[3], more[3]; /* so much of a color, and so much added */
} Darker;
static void darkened(Dkc3* d, ArtPic p, const uint32_t* from, const Darker* k) {
	for (int y = 0; y < p.h; ++y)
		for (int x = 0; x < p.w; ++x) {
			uint32_t c = from[y * SCREEN_W + x], o = 0xFF000000u;
			for (int i = 0; i < 3; ++i) o |= (uint32_t) ((int) (c >> i * 8 & 255) * k->percent[i] / 100 + k->more[i]) << i * 8;
			*art_px(&d->art, p, x, y) = o;
		}
}
static bool world_map(Dkc3* d, int w, uint8_t* t, uint32_t* land, uint32_t* water, uint32_t* shallow) {
	uint8_t* m = t + 0x10000;
	const uint8_t* colours = art_at(&d->art, MAP_OF[w].colours);
	memset(t, 0, 0x11000);
	memset(land, 0, SCREEN_W * SCREEN_H * 4), memset(shallow, 0, SCREEN_W * SCREEN_H * 4);
	if (!art_unpack(&d->art, WATER_TILES, t, 0x8000) || !art_unpack(&d->art, WATER_TABLE, m, 0x800)) return false;
	art_screen(t, m, SCREEN_TILES, colours, 100, false, 0, 0, water, SCREEN_W);
	if (!art_unpack(&d->art, MAP_OF[w].tiles, t, 0x8000) || table(&d->art, MAP_OF[w].table, m, 1024) < SCREEN_TILES) return false;
	art_screen(t, m, SCREEN_TILES, colours, 100, true, 0, 0, land, SCREEN_W);
	if (MAP_OF[w].shallows) {
		memset(t, 0, 0x10000);
		if (!art_unpack(&d->art, MAP_OF[w].shallows, t, 0x4000)) return false;
		if ((MAP_OF[w].packedTable ? (int) art_unpack(&d->art, MAP_OF[w].shallowsTable, m, 0x800) / 2 : table(&d->art, MAP_OF[w].shallowsTable, m, 1024)) < SCREEN_TILES) return false;
		screen_2bpp(t, m, SCREEN_TILES, colours, shallow, SCREEN_W);
	}
	for (int i = 0; i < SCREEN_W * SCREEN_H; ++i) {
		if (land[i]) continue;
		int c = 0;
		for (int j = 0; j < 3; ++j) c |= least((int) (water[i] >> (j * 8 + 3) & 31) + (shallow[i] ? (int) (shallow[i] >> (j * 8 + 3) & 31) : MAP_OF[w].lit[j]), 31) << j * 5;
		land[i] = art_colour(c);
	}
	return true;
}
static bool make_backdrops(Dkc3* d) {
	static const Darker SNOW = { { 22, 27, 40 }, { 1, 4, 13 } }, SHELVES = { { 42, 42, 42 }, { 0 } }, MAP = { { 34, 34, 34 }, { 0 } }, SNOWY_MAP = { { 21, 21, 21 }, { 0 } };
	uint8_t* t = calloc(1, 0x11000);
	uint32_t* px = calloc(3, SCREEN_W * SCREEN_H * 4);
	bool ok = t && px;
	for (int i = DKC3_MOUNTAINS; i < DKC3_MAP + DKC3_WORLDS; ++i) d->behind[i] = art_room(&d->art, SCREEN_W, SCREEN_H), ok = ok && d->behind[i].w;
	if (ok && (ok = art_unpack(&d->art, SNOW_TILES, t, 0x8000))) {
		memmove(t, t + SNOW_TILES_AT, 0x2000);
		ok = art_unpack(&d->art, SNOW_TILES_2, t + SNOW_TILES_2_AT, 0x4000);
		art_screen(t, art_at(&d->art, SNOW_TABLE), SCREEN_TILES, art_at(&d->art, SNOW_COLOURS), 100, false, 0, 0, px, SCREEN_W);
		darkened(d, d->behind[DKC3_MOUNTAINS], px, &SNOW);
	}
	if (ok && (ok = art_unpack(&d->art, SELECT_TILES, t, 0x8000) && table(&d->art, SELECT_TABLE, t + 0x10000, 1024) >= SCREEN_TILES)) {
		memset(px, 0, SCREEN_W * SCREEN_H * 4);
		art_screen(t, t + 0x10000, SCREEN_TILES, art_at(&d->art, SELECT_COLOURS), 100, true, 0, 0, px, SCREEN_W);
		darkened(d, d->behind[DKC3_SELECT], px, &SHELVES);
	}
	for (int w = 0; ok && w < DKC3_WORLDS; ++w) {
		if ((ok = world_map(d, w, t, px, px + SCREEN_W * SCREEN_H, px + 2 * SCREEN_W * SCREEN_H))) darkened(d, d->behind[DKC3_MAP + w], px, w == WORLD_K3 ? &SNOWY_MAP : &MAP);
	}
	free(t), free(px);
	return ok;
}

/* DKC3-12: the television in two: its frame, and what its glass mirrors, so
 * that the frame can be longer and the glass's stay in the middle */
static bool television(Dkc3* d) {
	uint8_t* t = calloc(1, 0x8000 + 0x800);
	if (!t) return false;
	uint8_t *m = t + 0x8000, *cols = t + 0x7000;
	d->frame = art_room(&d->art, SCREEN_W, SCREEN_H);
	d->room = art_room(&d->art, SCREEN_W, SCREEN_H);
	bool ok = d->room.w && art_unpack(&d->art, TV_TILES, t, 0x7000) && table(&d->art, TV_TABLE, m, 1024) >= 32 * 28;
	if (ok) {
		memcpy(cols, art_at(&d->art, TV_COLOURS), 256);
		cols[0] = cols[1] = 0; /* (behind the picture the game has black) */
		art_screen(t, m, 32 * 28, cols, 100, false, 0, 0, art_px(&d->art, d->frame, 0, 0), ATLAS_W);
	}
	for (int y = 0; ok && y < SCREEN_H; ++y)
		for (int x = 0; x < SCREEN_W; ++x) {
			double X = fabs(x - 127.5) / 118, Y = fabs(y - 111.5) / 104;
			uint32_t *f = art_px(&d->art, d->frame, x, y), *r = art_px(&d->art, d->room, x, y);
			if (X * X * X * X + Y * Y * Y * Y >= .62) continue;
			*r = *f & 0xFFFFFF ? *f : 0, *f = 0xFF000000u;
		}
	/* the items' row and the cogs' tray */
	memset(t, 0, 0x8800);
	d->tray = art_room(&d->art, SCREEN_W, 72);
	ok = ok && d->tray.w && art_unpack(&d->art, TRAY_TILES, t, 0x1000) && art_unpack(&d->art, TRAY_TABLE, m, 0x800) >= 32 * 9 * 2;
	if (ok) screen_2bpp(t, m, 32 * 9, art_at(&d->art, TV_COLOURS), art_px(&d->art, d->tray, 0, 0), ATLAS_W);
	free(t);
	return ok;
}

uint32_t* dkc3_title(const Dkc3* d, int* w, int* h) {
	uint32_t* p = calloc((size_t) SCREEN_W * SCREEN_H, 4);
	uint8_t* t = calloc(1, 0x8000 + 0x800);
	if (!p || !t) goto fail;
	uint8_t* m = t + 0x8000;
	const uint8_t* cols = art_at(&d->art, TITLE_COLOURS);
	int n;
	if (!art_unpack(&d->art, TITLE_TILES, t, 0x8000) || (n = table(&d->art, TITLE_TABLE, m, 1024)) < 32 * 28) goto fail;
	art_screen(t, m, 32 * 28, cols, 100, false, 0, 0, p, SCREEN_W);
	/* "Dixie Kong's", then the sign, a sprite */
	memset(t, 0, 0x8800);
	if (!art_unpack(&d->art, TITLE_NAME_TILES, t, 0x8000) || !(n = table(&d->art, TITLE_NAME_TABLE, m, 1024))) goto fail;
	art_screen(t, m, n, cols, 100, true, -4, 7, p, SCREEN_W);
	DkcArt a = d->art; /* (an atlas of its own, for the sign) */
	a.w = a.h = 256, a.penX = a.penY = a.penH = 0;
	uint32_t* own = a.atlas = calloc(256 * 256, 4);
	if (!own) goto fail;
	uint32_t pal[16];
	art_palette(&a, PAL_SIGN, pal);
	static const int SIGN[2][3] = { { POSE_SIGN, 0xB8, 0x38 }, { POSE_SIGN_TM, 0xED, 0x43 } };
	for (int i = 0; i < 2; ++i) {
		ArtPic q = art_pose(&a, SIGN[i][0], pal);
		for (int y = 0; y < q.h; ++y)
			for (int x = 0; x < q.w; ++x) {
				uint32_t c = *art_px(&a, q, x, y);
				int X = SIGN[i][1] - 128 + q.dx + x, Y = SIGN[i][2] - 128 + q.dy + y;
				if (c >> 24 && X >= 0 && X < SCREEN_W && Y >= 0 && Y < SCREEN_H) p[Y * SCREEN_W + X] = c;
			}
	}
	free(own);
	free(t);
	*w = SCREEN_W, *h = SCREEN_H;
	return p;
fail:
	free(p);
	free(t);
	return NULL;
}

/* the bird's pictures: the sprite, and the tile it starts at */
static const uint16_t BIRD[BIRD_PICS][2] = { { 0x221, 0xEA }, { 0x226, 0xEC }, { 0x22B, 0xEE }, { 0x235, 0x102 }, { 0x23A, 0x104 }, { 0x23F, 0x106 }, { 0x244, 0x108 } };
#define BIRD_TILE 0xEC
#define BIRD_TILES 0xC035A6

static bool make_atlas(Dkc3* d) {
	DkcArt* a = &d->art;
	uint32_t pal[16];
	if (!television(d) || !make_backdrops(d)) return false;
	const uint8_t* pictures = art_at(a, FONT_OF);
	for (int c = 0; c < 2; ++c) {
		art_palette(a, c ? TV_COLOURS + TV_NUMBERS_PAL * 32 + 2 : PAL_MAP, pal);
		for (int i = 0; i < FONT_N; ++i) d->font[c][i] = art_block(a, art_at(a, FONT + (uint32_t) pictures[i] * 64), 1, 2, 32, pal);
	}
	d->dot[0] = art_trimmed(a, d->font[0]['.' - FONT_FIRST]);
	if (d->dot[0].h > 4) d->dot[0].h = 4;
	if (d->dot[0].w > 4) d->dot[0].w = 4;
	d->dot[1] = art_greyed(a, d->dot[0], 38);
	art_palette(a, PAL_COUNTERS, pal);
	for (int i = 0; i < 10; ++i) d->digit[i] = art_block(a, art_at(a, DIGITS + (uint32_t) i * 32), 1, 2, 0x140, pal);
	for (int i = 0; i < 8; ++i) d->banana[i] = art_block(a, art_at(a, BANANA + (uint32_t) i * 64), 2, 2, 0x200, pal);
	for (int i = 0; i < 4; ++i) {
		ArtCoin l; /* (a letter turns as a coin does) */
		if (!art_coin(a, &l, POSE_LETTERS + i * 8 * POSE_STEP, POSE_STEP, LETTER_FACE, pal)) return false;
		memcpy(d->letter[i], l.turn, sizeof l.turn);
		d->letterGrey[i] = l.grey;
	}
	art_palette(a, PAL_COINS, pal);
	if (!art_coin(a, &d->bonus, POSE_BONUS_COIN, POSE_STEP, BONUS_COIN_FACE, pal) || !art_coin(a, &d->dk, POSE_DK_COIN, POSE_STEP, DK_COIN_FACE, pal)) return false;
	for (int i = 0; i < 8; ++i) { /* (the game mirrors the same eight) */
		ArtPic p = d->dk.turn[i], q = d->dkBack[i] = art_room(a, p.w, p.h);
		if (!q.w) return false;
		for (int y = 0; y < q.h; ++y)
			for (int x = 0; x < q.w; ++x) *art_px(a, q, x, y) = *art_px(a, p, p.w - 1 - x, y);
		d->dkBack[i].dx = -(p.dx + p.w), d->dkBack[i].dy = p.dy;
	}
	art_palette(a, PAL_BEAR_COIN, pal);
	if (!art_coin(a, &d->bear, POSE_BEAR_COIN, POSE_STEP, BEAR_COIN_FACE, pal)) return false;
	for (int i = 0; i < 8; ++i) d->tvBear[i] = small_pose(d, TV_POSE_BEAR + i * POSE_STEP, TV_BEAR_TILES, pal);
	art_palette(a, PAL_TV_COINS, pal);
	for (int i = 0; i < 8; ++i) { /* (the Bonus Coin turns the other way) */
		d->tvBonus[i] = small_pose(d, TV_POSE_BONUS + (7 - i) * POSE_STEP, TV_BONUS_TILES, pal);
		d->tvDk[i] = small_pose(d, TV_POSE_DK + i * POSE_STEP, TV_DK_TILES, pal);
		if (!d->tvBear[i].w || !d->tvBonus[i].w || !d->tvDk[i].w) return false;
	}
	art_palette(a, PAL_BIRD, pal);
	for (int i = 0; i < BIRD_PICS; ++i) d->bird[i] = small_pose(d, BIRD[i][0], BIRD_TILES + (uint32_t) (BIRD[i][1] - BIRD_TILE) * 32, pal);
	art_palette(a, PAL_LIVES, pal);
	d->lives = art_pose(a, POSE_LIVES, pal);
	/* the television's items: held, given away, not had yet */
	uint32_t of[2][2][16];
	art_palette(a, PAL_ITEMS, of[0][0]), art_palette(a, PAL_ITEMS_2, of[0][1]);
	art_palette(a, PAL_GIVEN, of[1][0]), art_palette(a, PAL_GIVEN_2, of[1][1]);
	for (int g = 0; g < 2; ++g) {
		for (int i = 0; i < DKC3_ITEMS; ++i) d->item[g][i] = art_block(a, art_at(a, ITEMS + (uint32_t) i * 64), 2, 2, 0x200, of[g][i == 3 || i == 5]);
		d->twoSkis[g] = art_block(a, art_at(a, TWO_SKIS), 2, 2, 0x200, of[g][0]);
	}
	d->clock = art_block(a, art_at(a, CLOCK), 2, 2, 0x200, of[0][0]);
	d->cog = art_room(a, 16, 16);
	for (int i = 0; d->cog.w && i < 4; ++i) { /* (each tile mirrored) */
		const uint8_t* one = art_at(a, COG + (uint32_t) i * 32);
		for (int y = 0; y < 8; ++y)
			for (int x = 0; x < 8; ++x) *art_px(a, d->cog, (i % 2 ? 0 : 8) + x, i / 2 * 8 + y) = of[0][1][art_texel(one, 7 - x, y)];
	}
	art_palette(a, PAL_UNKNOWN, pal);
	d->unknown = art_block(a, art_at(a, UNKNOWN), 2, 2, 0x200, pal);
	return flags(d) && d->lives.w && d->unknown.w && d->cog.w && d->bird[BIRD_PICS - 1].w && d->dot[1].w;
}

/* ---- the names: packed letter by letter, by a tree of words: from each,
 * the next for a 1, two bytes on for a 0; at an end there's 0, and the
 * letter a byte before */
static bool texts(Dkc3* d, int language) {
	const DkcArt* a = &d->art;
	uint32_t e = TEXTS + *art_at(a, TEXT_LANGUAGE + (uint32_t) language) + (TEXT_NAMES - 1) * 4;
	int n = art_word(a, e), tree = art_word(a, TEXT_TREES + (uint32_t) language * 2);
	uint32_t from = TEXT_BANK | ((uint32_t) (art_word(a, e + 2) + art_word(a, TEXT_BASES + (uint32_t) language * 2)) & 0xFFFF);
	int root = art_word(a, TEXT_TREE + (uint32_t) tree), node = root, names = 0;
	if (n > (int) sizeof d->text[0] - 1) return false;
	char* out = d->text[language];
	d->name[language][names++] = 0;
	for (int o = 0, bit = 0; o < n && bit < n * 24;) {
		int one = art_word(a, from + (uint32_t) (bit / 16 * 2)) >> (15 - bit % 16) & 1;
		uint32_t at = TEXT_TREE + 2 + (uint32_t) (tree + node);
		int to = art_word(a, at + (one ? 0 : 2));
		if (to) {
			node = to, ++bit;
			continue;
		}
		if (!(out[o++] = (char) *art_at(a, at - 1)) && names < NAMES) d->name[language][names++] = o;
		node = root;
	}
	return names == NAMES;
}
static void copy_name(const Dkc3* d, int which, bool french, char out[DKC3_NAME]) {
	snprintf(out, DKC3_NAME, "%s", d->text[french] + d->name[french][which]);
}

/* ---- the levels and the maps */
/* a level's bonus rooms: the ways out of its record that lead to one, in the
 * order of their bits (DKC3-6) */
static void find_rooms(Dkc3* d, int level) {
	uint32_t r = LEVELS | (uint32_t) art_word(&d->art, LEVELS + (uint32_t) level * 2), y = r + 15;
	if (art_word(&d->art, r) != 1) return;
	while (*art_at(&d->art, y) != 0xFF && y < r + 100) y += 5; /* (where one can start) */
	for (++y; d->nRooms[level] < DKC3_ROOMS; y += 2) {
		int e = art_word(&d->art, y);
		if (e == 0xFFFF) break;
		if ((e & 255) >= ROOM_FIRST) d->bonusRoom[level][d->nRooms[level]++] = (uint8_t) e;
	}
}
static bool make_worlds(Dkc3* d) {
	for (int w = 0; w < DKC3_WORLDS; ++w) {
		uint32_t map = 0xB40000 | (uint32_t) art_word(&d->art, MAPS + (uint32_t) (w + 1) * 2);
		uint32_t from = 0xB40000 | (uint32_t) art_word(&d->art, map + 6);
		/* (its spots go up to the next map's, the last one's for as long) */
		for (int boss = 0; boss < 2; ++boss)
			for (int i = 0; i < 12; ++i) {
				const uint8_t* s = art_at(&d->art, from + (uint32_t) i * SPOT_SIZE);
				int l = s[1], name = s[0] & 0x7F;
				if (boss ? l != BOSSES + w : l < LEVEL_FIRST || l > LEVEL_LAST || d->nameOf[l]) continue;
				if (!name || name > NAMES || d->world[w].n == DKC3_ROWS) return false;
				/* (a world's levels are five: what's past them is the next map's) */
				if (!boss && d->world[w].n == DKC3_ROWS - 1) continue;
				d->nameOf[l] = (uint8_t) name;
				d->world[w].level[d->world[w].n++] = (uint8_t) l;
				if (!boss) find_rooms(d, l);
				else break;
			}
		if (d->world[w].n != DKC3_ROWS) return false;
	}
	return true;
}

Dkc3* dkc3_new(const uint8_t* rom, size_t n) {
	if (n != ART_ROM_SIZE) return NULL;
	Dkc3* d = calloc(1, sizeof *d);
	if (!d) return NULL;
	d->art = (DkcArt) { .rom = malloc(n), .poses = POSES, .atlas = d->atlas, .w = ATLAS_W, .h = ATLAS_H };
	if (d->art.rom) {
		memcpy(d->art.rom, rom, n);
		if (texts(d, 0) && texts(d, 1) && !strcmp(d->text[0], "LAKESIDE LIMBO") && make_worlds(d) && make_atlas(d)) return d;
	}
	dkc3_free(d);
	return NULL;
}
void dkc3_free(Dkc3* d) {
	if (!d) return;
	free(d->art.rom);
	free(d);
}
const uint32_t* dkc3_atlas(const Dkc3* d, int* w, int* h) {
	*w = ATLAS_W, *h = ATLAS_H;
	return d->atlas;
}
void dkc3_pieces(const Dkc3* d, void (*piece)(const char*, int, int, int, int, int)) {
#define PIECES(name, a) \
	for (int i = 0; i < (int) (sizeof(a) / sizeof(ArtPic)); ++i) piece(name, i, ((const ArtPic*) &(a))[i].x, ((const ArtPic*) &(a))[i].y, ((const ArtPic*) &(a))[i].w, ((const ArtPic*) &(a))[i].h)
	PIECES("frame", d->frame);
	PIECES("room", d->room);
	PIECES("tray", d->tray);
	PIECES("behind", d->behind);
	PIECES("font", d->font[0]);
	PIECES("numbers", d->font[1]);
	PIECES("digit", d->digit);
	PIECES("banana", d->banana);
	PIECES("lives", d->lives);
	PIECES("letter", d->letter); /* (K's eight, then the next's) */
	PIECES("bear", d->bear.turn);
	PIECES("bonus", d->bonus.turn);
	PIECES("dk", d->dk.turn);
	PIECES("dkback", d->dkBack);
	PIECES("tvbear", d->tvBear);
	PIECES("tvbonus", d->tvBonus);
	PIECES("tvdk", d->tvDk);
	PIECES("bird", d->bird);
	PIECES("clock", d->clock);
	PIECES("cog", d->cog);
	PIECES("held", d->item[0]);
	PIECES("given", d->item[1]);
	PIECES("skis", d->twoSkis);
	PIECES("unknown", d->unknown);
	PIECES("flag", d->flag); /* (a kind's eight without the pennant, its eight with it) */
	PIECES("dot", d->dot[0]);
#undef PIECES
}
void dkc3_level_name(const Dkc3* d, int level, bool french, char out[DKC3_NAME]) {
	out[0] = 0;
	if (level >= 0 && level < 256 && d->nameOf[level]) copy_name(d, d->nameOf[level] - 1, french, out);
}
void dkc3_world_name(const Dkc3* d, int world, bool french, char out[DKC3_NAME]) {
	out[0] = 0;
	if (world >= 0 && world < DKC3_WORLDS) copy_name(d, WORLD_NAME + world, french, out);
}
int dkc3_rooms(const Dkc3* d, int level, uint8_t out[DKC3_ROOMS]) {
	memcpy(out, d->bonusRoom[level & 255], DKC3_ROOMS);
	return d->nRooms[level & 255];
}
int dkc3_world_levels(const Dkc3* d, int world, Dkc3Row out[DKC3_ROWS]) {
	if (world < 0 || world >= DKC3_WORLDS) return 0;
	memset(out, 0, sizeof *out * DKC3_ROWS);
	for (int i = 0; i < d->world[world].n; ++i) out[i].level = d->world[world].level[i], out[i].rooms = d->nRooms[out[i].level];
	return d->world[world].n;
}

/* ---- the game's memory */
static int decimal(int v) { /* digits kept as digits */
	return (v >> 8 & 15) * 100 + (v >> 4 & 15) * 10 + (v & 15);
}
/* an object's place from the word that says which; 0 none */
static int object(const uint8_t* w, int ram) {
	int o = art_u16(w + ram);
	return o >= OBJ_FIRST && o <= OBJ_LAST ? o : 0;
}
/* in a bonus room whose own count is where the bananas' is */
static bool counts(const uint8_t* w) {
	return w[RAM_ROOM_TYPE] == 2 && (w[RAM_ROOM_KIND] == 3 || w[RAM_ROOM_KIND] == 4);
}
/* a level's bonus rooms won, a bit each along it */
static int won_of(const Dkc3* d, int place, int level) {
	return place / ROOM_1 & ((1 << d->nRooms[level]) - 1);
}
/* DKC3-6: as the game adds it up */
static int percent(const uint8_t* w) {
	const uint8_t* p = w + RAM_PLACES;
	int n = 0;
	for (int i = CAVE_FIRST; i <= LEVEL_LAST; ++i) n += (p[i] & BEATEN) / BEATEN + (i != ROCKET_RUSH && (p[i] & ROOMS_ALL) == ROOMS_ALL);
	for (int i = 0; i < 2; ++i) n += (p[BOSSES + 6 + i] & BEATEN) / BEATEN; /* (the last two worlds' bosses count twice) */
	return n + (w[RAM_DONE] >> 6 & 1);
}
/* what's up, by its mode: a house or a cave of the maps' */
static bool house_mode(uint32_t mode) {
	return mode == 0xB49930 || mode == 0x80B1ED || mode == 0xB4813A || mode == 0xB4874E || mode == 0xB48D82 || mode == 0xB49ED0; /* Wrinkly's and her television, Funky's, Swanky's, a bear's, a bird's */
}
/* between two screens: loading a level or a house, a bonus room's
 * announcement, a map being made, the television, the way out of a level */
static bool between(uint32_t mode) {
	return mode == 0x808493 || mode == 0xB4807B || mode == 0xB29578 || mode == 0xB298BA || mode == 0xB48009 || mode == 0xB4B087 || mode == 0xB48000 || mode == 0x808048 || mode == 0xBBA211;
}
static uint32_t mode_of(const uint8_t* w) {
	return (uint32_t) (art_u16(w + RAM_MODE) | w[RAM_MODE + 2] << 16);
}
/* the Kongs in a house: Swanky's game too, which the game runs as a level */
static bool house(const uint8_t* w) {
	return house_mode(mode_of(w)) || (mode_of(w) == MODE_LEVEL && w[RAM_ROOM] == SWANKYS_GAME);
}
int dkc3_spot(const uint8_t* w) {
	return house(w) << 16 | w[RAM_WORLD] << 8 | w[RAM_SPOT];
}

/* DKC3-11: the game's animations, by its own clocks: each thing's picture now */
static void animate(const uint8_t* w, Dkc3State* st) {
	if (st->page == DKC3_LEVEL) {
		/* (every second frame only: the banana steps every 4 and the coins every
		 * 3, so the page was drawn two frames running now and then, and on the
		 * Duo the second could wait 20 ms: ui_present) */
		int f = art_u16(w + RAM_PLAYED) & ~1;
		st->bananaPic = ((f - 2) & 0xFFFF) >> 2 & 7;
		st->coinPic = f / 3 & 7;
		st->dkPic = f / 3 & 15;
		int o = object(w, RAM_LETTERS_OBJ);
		bool all = o && w[o + OBJ_STATE] == LETTERS_ALL;
		/* (one turn at the game's pace, then still, facing us; still too while all four flash and fly) */
		if (st->letters && !all && f % LETTER_REST < 8 * 4) st->letterPic = f % LETTER_REST >> 2;
		if (!all || st->boss) return;
		st->lettersOff = w[o + OBJ_TILE + 1] & 0x80;
		for (int i = 0; i < 4; ++i) { /* from its place in the row, 5D and 12 (hex) on, to the lives */
			int from = 0x5D + i * 0x12, x = w[o + OBJ_LETTERS + i * 2];
			if (x > from) st->fly[i] = least((x - from) * 256 / (0xE8 - from) + 1, 256);
		}
		return;
	}
	int f = art_u16(w + RAM_CLOCK);
	st->tvCoinPic = f / 5 & 7;
	st->flagPic = f >> 3 & 7;
	if (st->page != DKC3_STATUS) return;
	/* the bird: its head from side to side, and now and then it pecks */
	static const uint8_t LOOK[4] = { 0, 1, 2, 1 }, PECK[10] = { 3, 4, 5, 6, 5, 6, 5, 4, 3, 1 };
	int t = f / 6 % 90;
	st->birdPic = t < 80 ? LOOK[t / 2 & 3] : PECK[t - 80];
}

/* DKC3-16: what's behind a page: `world` its own, from 0; -1 none */
static int behind(const Dkc3* d, int world) {
	return d->backdrop != DKC3_MAP ? (int) d->backdrop : world < 0 ? DKC3_TV : DKC3_MAP + world;
}
static int world_of(const Dkc3* d, int level) {
	for (int i = 0; i < DKC3_WORLDS; ++i)
		for (int j = 0; j < d->world[i].n; ++j)
			if (d->world[i].level[j] == level) return i;
	return -1;
}

void dkc3_state(const Dkc3* d, const uint8_t* w, int look, Dkc3State* st) {
	memset(st, 0, sizeof *st); /* (its gaps too: pages are compared whole) */
	uint32_t mode = mode_of(w);
	if (art_u16(w + RAM_FLAGS) & 0x8000) return; /* a demonstration, the album, the credits: the logo */
	if (between(mode)) {
		st->page = DKC3_SAME;
		return;
	}
	bool in = house(w), level = mode == MODE_LEVEL && !in;
	if (!level && mode != MODE_MAP && !in) return;
	st->french = w[RAM_LANGUAGE] == 1;
	st->lives = (int16_t) art_u16(w + (level && art_u16(w + RAM_LIVES_TIMER) ? RAM_LIVES_SHOWN : RAM_LIVES));
	st->lives = st->lives < 0 ? 0 : least(st->lives, 99);
	st->bearCoins = least(w[RAM_BEAR_COINS], 99), st->bonusCoins = least(w[RAM_BONUS_COINS], 99), st->dkCoins = least(w[RAM_DK_COINS], 99);
	const uint8_t* places = w + RAM_PLACES;
	if (level) {
		int l = w[RAM_LEVEL], kept = art_u16(w + RAM_BANANAS_KEPT);
		int room = w[RAM_ROOM];
		if (!d->nameOf[l] || (room != l && room < ROOM_FIRST && (room < END_ROOMS || room > END_ROOMS_LAST))) return; /* (none of the maps', as in the album: the logo) */
		st->page = DKC3_LEVEL;
		st->level = l;
		st->boss = l < LEVEL_FIRST;
		st->behind = behind(d, world_of(d, l));
		st->bananas = decimal(kept & 0x8000 ? kept & 0xFFF : art_u16(w + (art_u16(w + RAM_BANANAS_TIMER) && !counts(w) ? RAM_BANANAS_SHOWN : RAM_BANANAS)));
		if (!st->boss) {
			st->rooms = d->nRooms[l], st->which = won_of(d, places[l], l);
			st->letters = w[RAM_LETTERS] & 15, st->dk = places[l] & DK_COIN;
		}
		st->bonusCoins = st->dkCoins = 0; /* (not on this page) */
		animate(w, st);
		return;
	}
	int world = w[RAM_WORLD];
	if (world > DKC3_WORLDS) return;
	st->home = in ? 0 : world;
	/* DKC3-5: a world is reached with the Kongs in it, or a level of it beaten */
	for (int i = 0; i < DKC3_WORLDS; ++i) {
		bool here = world == i + 1;
		for (int j = 0; j < d->world[i].n; ++j) here |= places[d->world[i].level[j]] & BEATEN;
		if (here) st->worlds |= 1 << i;
	}
	int at = look == 0 || (look > 0 && look <= DKC3_WORLDS && st->worlds >> (look - 1) & 1) ? look : st->home;
	st->percent = percent(w);
	if (!at) {
		st->page = DKC3_STATUS;
		int near = world - 1; /* (on the big map, the last one reached) */
		for (int i = 0; !world && i < DKC3_WORLDS; ++i) near = st->worlds >> i & 1 ? i : near;
		st->behind = behind(d, near);
		for (int i = 0; i < DKC3_FILE; ++i) {
			int c = w[RAM_FILE + i];
			st->file[i] = (char) (c & 0x7F);
			if (c & 0x80 || !c) break;
		}
		st->minutes = (int) (((uint32_t) art_u16(w + RAM_PLAYED) | (uint32_t) art_u16(w + RAM_PLAYED + 2) << 16) / 3600);
		st->birds = least(w[RAM_BIRDS], 99);
		st->cogs = least(w[RAM_COGS] + w[RAM_COGS + 1], DKC3_COGS);
		int held = art_u16(w + RAM_HELD), given = art_u16(w + RAM_GIVEN);
		for (int i = 0; i < DKC3_ITEMS; ++i) st->item[i] = given >> i & 1 ? DKC3_GIVEN : held >> i & 1 ? DKC3_HELD : DKC3_UNKNOWN;
		/* (the skis are two: one, then both) */
		if (st->item[1] != DKC3_GIVEN && held & (SKI | SKI_2)) st->item[1] = (held & (SKI | SKI_2)) == (SKI | SKI_2) ? DKC3_HELD + 2 : DKC3_HELD;
		st->lives = 0; /* (not on this page) */
		animate(w, st);
		return;
	}
	st->page = DKC3_LIST;
	st->world = at - 1;
	st->behind = behind(d, st->world);
	for (int i = 0; i < d->world[at - 1].n; ++i) {
		int l = d->world[at - 1].level[i], p = places[l];
		if (!(p & (REACHED | BEATEN))) continue;
		Dkc3Row* q = &st->row[st->nRows++];
		q->level = (uint8_t) l;
		q->flag = (uint8_t) (!(p & BEATEN) ? DKC3_KREM : p & BY_KIDDY ? DKC3_BLUE : DKC3_PINK);
		q->flies = (p & ROOMS_ALL) == ROOMS_ALL;
		q->pennant = p & DK_COIN && p & BEATEN && l >= LEVEL_FIRST;
		q->rooms = d->nRooms[l];
		for (int won = won_of(d, p, l); won; won &= won - 1) ++q->won;
	}
	animate(w, st);
}

/* ---- DKC3-8: the game's own counters */
int dkc3_hide(const Dkc3* d, const uint8_t* w, int rules[DKC3_HIDE][7]) {
	Dkc3State st;
	int n = 0;
	dkc3_state(d, w, -1, &st);
	if (st.page != DKC3_LEVEL) return 0;
#define RULE(...) \
	do { \
		if (n < DKC3_HIDE) memcpy(rules[n++], (const int[7]) { __VA_ARGS__ }, sizeof rules[0]); \
	} while (0)
	/* the golden digits (tiles 1CC to 1DF) and the lives' head (1C0 to 1C3)
	 * are the counters' alone, as in the second game (dkc2_hide). The
	 * banana's are those of the bananas lying in the level too: it's the one
	 * just before a digit left out */
	RULE(0x1CC, 0x1DF, 218, 248, -40, 40, 0);
	RULE(0x1C0, 0x1C3, 196, 220, -40, 40, 0);
	if (!counts(w)) { /* (a bonus room's own count stays) */
		RULE(0x1CC, 0x1DF, 24, 40, -40, 40, 0);
		RULE(0x1E0, 0x1EF, 8, 8, -40, 24, 3);
	}
	/* the row of letters, but for the one just taken while it rises */
	int o = object(w, RAM_LETTERS_OBJ);
	if (o && w[o + OBJ_STATE] >= LETTERS_IN_ROW) {
		int first = art_u16(w + o + OBJ_TILE) & 0x1FF;
		RULE(first, first + 7, 64, 255, -40, 60, 0);
	}
	/* a coin's number, and the coin once it's beside it */
	o = object(w, RAM_COIN_OBJ);
	if (o) {
		int first = art_u16(w + o + OBJ_TILE) & 0x1FF;
		RULE(0x1CC, 0x1DF, 112, 176, -40, 40, 0);
		if (w[o + OBJ_STATE] == COIN_THERE) RULE(first, first + 31, 72, 176, -40, 60, 0);
	}
#undef RULE
	return n;
}

/* ---- the pages, in the screen's pixels (DKC3-12: whole ones each). The
 * sizes are for a screen of 1240 x 864, bigger on bigger ones, as the second
 * game's are. */
typedef struct {
	const Dkc3* d;
	Dkc3Quad* q;
	int n, w, h;
	double grow;
	int wide, left; /* no wider than a 4:3 screen, for what's spread across */
} Page;

static int size(const Page* p, int n) {
	int k = (int) (n * p->grow);
	return k < 1 ? 1 : k;
}
static void part(Page* p, ArtPic a, int sx, int sy, int sw, int sh, int x, int y, int w, int h) {
	if (p->n < DKC3_QUADS && sw > 0 && sh > 0 && w > 0 && h > 0) p->q[p->n++] = (Dkc3Quad) { a.x + sx, a.y + sy, sw, sh, x, y, w, h };
}
static void put(Page* p, ArtPic a, int x, int y, int k) {
	part(p, a, 0, 0, a.w, a.h, x, y, a.w * k, a.h * k);
}
/* its middle at (cx, cy) */
static void put_mid(Page* p, ArtPic a, int cx, int cy, int k) {
	put(p, a, cx - a.w * k / 2, cy - a.h * k / 2, k);
}
/* a turning one, where the one facing us has its middle at (cx, cy) */
static void put_turn(Page* p, ArtPic a, int cx, int cy, int k) {
	put(p, a, cx + a.dx * k, cy + a.dy * k, k);
}
#define FONT_H 16
/* in the map's lettering or the television's, its middle on `mid`; where it ends */
static int text(Page* p, const char* s, bool green, int x, int mid, int k) {
	for (; *s; ++s, x += 8 * k) {
		int c = (uint8_t) *s - FONT_FIRST;
		if (c >= 0 && c < FONT_N) put(p, p->d->font[green][c], x, mid - FONT_H * k / 2, k);
	}
	return x;
}
static void title(Page* p, const char* s, double y, int most) {
	int n = (int) strlen(s), k = size(p, most);
	while (k > 1 && n * 8 * k > p->w * 90 / 100) --k;
	text(p, s, false, (p->w - n * 8 * k) / 2, (int) (p->h * y), k);
}
/* the television's frame along one side of the screen, n of its own pixels
 * long: its two ends as they are, and between them its middle line as often
 * as it takes (or less of it than there is). How many parts */
static int along(int n, int all, int from[3], int len[3], int at[3], int to[3]) {
	int half = all / 2;
	if (n <= all) {
		from[0] = 0, len[0] = to[0] = (n + 1) / 2, at[0] = 0;
		from[1] = all - n / 2, len[1] = to[1] = n / 2, at[1] = len[0];
		return 2;
	}
	from[0] = 0, len[0] = to[0] = half, at[0] = 0;
	from[1] = half, len[1] = 1, at[1] = half, to[1] = n - all;
	from[2] = half, len[2] = to[2] = half, at[2] = n - half;
	return 3;
}
/* DKC3-16: a picture over the whole screen, cut at its sides or at its top
 * and bottom, from a line of its own on (the file select's stops above its
 * buttons) */
static void picture_behind(Page* p, int which) {
	int tall = which == DKC3_SELECT ? 184 : SCREEN_H;
	int kx = (p->w + SCREEN_W - 1) / SCREEN_W, ky = (p->h + tall - 1) / tall, k = kx > ky ? kx : ky;
	int from = (which == DKC3_MOUNTAINS ? 6 : which == DKC3_SELECT ? 40 : 30) * k, most = tall * k - p->h;
	put(p, p->d->behind[which], (p->w - SCREEN_W * k) / 2, -least(from, most), k);
}
static void background(Page* p) {
	int k = (p->h + SCREEN_H / 2) / SCREEN_H;
	if (k < 1) k = 1;
	int w = (p->w + k - 1) / k, h = (p->h + k - 1) / k;
	int fx[3], lx[3], ax[3], tx[3], fy[3], ly[3], ay[3], ty[3];
	int nx = along(w, SCREEN_W, fx, lx, ax, tx), ny = along(h, SCREEN_H, fy, ly, ay, ty);
	for (int j = 0; j < ny; ++j)
		for (int i = 0; i < nx; ++i) part(p, p->d->frame, fx[i], fy[j], lx[i], ly[j], ax[i] * k, ay[j] * k, tx[i] * k, ty[j] * k);
	put(p, p->d->room, (w - SCREEN_W) / 2 * k, (h - SCREEN_H) / 2 * k, k);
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
static void bananas(Page* p, const Dkc3State* st, int x, int from, int mid, int k) {
	put_mid(p, p->d->banana[st->bananaPic], counter(p, 16 * k, st->bananas, x, from, mid, k), mid, k);
}
static void lives(Page* p, const Dkc3State* st, int x, int from, int mid, int k) {
	put_mid(p, p->d->lives, counter(p, p->d->lives.w * k, st->lives, x, from, mid, k), mid, k);
}
static void bear_coins(Page* p, const Dkc3State* st, int x, int mid, int k, int coin) {
	put_turn(p, p->d->bear.turn[st->coinPic], counter(p, p->d->bear.w * coin, st->bearCoins, x, 1, mid, k), mid, coin);
}
static int across(const Page* p, double part_) {
	return p->left + (int) (p->wide * part_);
}
/* a dot for each page a swipe gets to: the status page, then the worlds
 * reached (DKC3-10) */
static void dots(Page* p, const Dkc3State* st, double y) {
	int k = size(p, 4), n = 1, here = st->page == DKC3_LIST ? st->world + 1 : 0;
	for (int i = 0; i < DKC3_WORLDS; ++i) n += st->worlds >> i & 1;
	if (n < 2) return;
	int x = (p->w - ((n - 1) * 10 + p->d->dot[0].w) * k) / 2;
	for (int i = 0; i <= DKC3_WORLDS; ++i) {
		if (i && !(st->worlds >> (i - 1) & 1)) continue;
		put(p, p->d->dot[i != here], x, (int) (p->h * y), k);
		x += 10 * k;
	}
}

static void level_page(Page* p, const Dkc3State* st) {
	const Dkc3* d = p->d;
	char s[DKC3_NAME];
	dkc3_level_name(d, st->level, st->french, s);
	title(p, s, .13, 7);
	if (st->boss) { /* no letters, rooms or DK Coin: what's left is bigger, and spread out */
		int k = size(p, 8), mid = (int) (p->h * .45);
		bananas(p, st, across(p, .28), 1, mid, k);
		lives(p, st, across(p, .72), 1, mid, k);
		bear_coins(p, st, p->w / 2, (int) (p->h * .72), k, size(p, 5));
		return;
	}
	/* the letters, then the level's DK Coin; without bonus rooms, lower */
	int a = size(p, 6), b = size(p, 5), side = 24 * a, gap = 4 * a;
	int all = 4 * side + 3 * gap + 8 * a + d->dk.w * b, x = (p->w - all) / 2, first = x + side / 2, mid = (int) (p->h * (st->rooms ? .375 : .47));
	for (int i = 0; i < 4; ++i, x += side + gap) {
		bool got = st->letters >> i & 1 && !st->lettersOff;
		put_turn(p, got ? d->letter[i][(LETTER_FACE + st->letterPic) & 7] : d->letterGrey[i], x + side / 2, mid, a);
	}
	int dk = (DK_COIN_FACE + st->dkPic) & 15; /* (its front, then the back the other way) */
	put_turn(p, !st->dk ? d->dk.grey : dk < 8 ? d->dk.turn[dk] : d->dkBack[(16 - dk) & 7], (p->w + all) / 2 - d->dk.w * b / 2, mid, b);
	/* a Bonus Coin a room */
	int c = size(p, 4), step = 36 * c;
	x = p->w / 2 - (st->rooms - 1) * step / 2;
	for (int i = 0; i < st->rooms; ++i, x += step) put_turn(p, st->which >> i & 1 ? d->bonus.turn[(BONUS_COIN_FACE + st->coinPic) & 7] : d->bonus.grey, x, (int) (p->h * .61), c);
	int k = size(p, 6), foot = (int) (p->h * .84);
	bananas(p, st, across(p, .2), 1, foot, k);
	bear_coins(p, st, p->w / 2, foot, k, c);
	lives(p, st, across(p, .8), 1, foot, k);
	/* all four taken: each flies to the lives, as in the game */
	int to = across(p, .8) - (d->lives.w * k + 2 * k + number(NULL, st->lives, 0, 0, k)) / 2 + d->lives.w * k / 2;
	for (int i = 0; i < 4; ++i) {
		int f = st->fly[i], from = first + i * (side + gap);
		if (f) put_mid(p, d->letter[i][LETTER_FACE], from + (to - from) * f / 256, mid + (foot - mid) * f / 256, a + (c - a) * f / 256);
	}
}

/* a world's list: a flag, a name with "!", a Bonus Coin and "1/2" */
#define LIST_W 256
#define LIST_NAME 24
#define TV_COIN_FACE 5 /* the television's coins facing us: what a row has */
static void list(Page* p, const Dkc3State* st) {
	const Dkc3* d = p->d;
	char s[DKC3_NAME + 4];
	dkc3_world_name(d, st->world, st->french, s);
	title(p, s, .09, 6);
	int k = size(p, 4);
	while (k > 1 && LIST_W * k > p->w * 93 / 100) --k;
	int w = LIST_W * k, x = (p->w - w) / 2;
	double y = .212, step = .104; /* (room for all six from the start: a row's place doesn't change as more come) */
	for (int i = 0; i < st->nRows; ++i, y += step) {
		const Dkc3Row* r = &st->row[i];
		int mid = (int) (p->h * y), kind = r->flag == DKC3_KREM ? FLAG_KREM : (r->flag == DKC3_BLUE ? LIMP_BLUE : LIMP_PINK) + r->flies;
		put(p, d->flag[kind][r->pennant][(st->flagPic + i) & 7], x, mid - FLAG_H * k / 2, k);
		dkc3_level_name(d, r->level, st->french, s);
		if (r->flies) strcat(s, "!");
		text(p, s, false, x + LIST_NAME * k, mid, k);
		if (!r->rooms) continue;
		snprintf(s, sizeof s, "%d/%d", r->won, r->rooms);
		text(p, s, false, x + w - 24 * k, mid, k);
		put_mid(p, d->tvBonus[TV_COIN_FACE], x + w - 35 * k, mid, k);
	}
	/* along the bottom: the lives, the three coins, how much of the game is done */
	k = size(p, 4);
	int foot = (int) (p->h * .89);
	lives(p, st, x, 0, foot, k);
	put_mid(p, d->tvBear[st->tvCoinPic], counter(p, 16 * k, st->bearCoins, x + w * 3 / 10, 1, foot, k), foot, k);
	put_mid(p, d->tvBonus[st->tvCoinPic], counter(p, 16 * k, st->bonusCoins, x + w / 2, 1, foot, k), foot, k);
	put_mid(p, d->tvDk[st->tvCoinPic], counter(p, 16 * k, st->dkCoins, x + w * 7 / 10, 1, foot, k), foot, k);
	snprintf(s, sizeof s, "%d" SIGN_PERCENT, st->percent);
	text(p, s, false, x + w - (int) strlen(s) * 8 * k, foot, k);
	dots(p, st, .965);
}

/* DKC3-4: the television's own arrangement, by the places on the game's
 * screen: its 202 x 90 pixels from (28, 74) on, as big as they go */
#define TV_X 28
#define TV_Y 74
#define TV_W 202
#define TV_H 90
static void status(Page* p, const Dkc3State* st) {
	const Dkc3* d = p->d;
	int k = (int) (p->w * .86 / TV_W), up = (int) (p->h * .7 / TV_H);
	if (up < k) k = up;
	if (k < 1) k = 1;
	int n = (int) strlen(st->file), x0 = (p->w - TV_W * k) / 2 - TV_X * k, y0 = (int) (p->h * .56) - TV_H * k / 2 - TV_Y * k;
#define X(v) (x0 + (v) * k)
#define Y(v) (y0 + (v) * k)
	text(p, st->file, false, (p->w - n * 8 * k) / 2, (int) (p->h * .155), k);
	char s[16];
#define NUMBER(x, y, ...) snprintf(s, sizeof s, __VA_ARGS__), text(p, s, true, X(x), Y((y) + FONT_H / 2), k)
	put(p, d->clock, X(47), Y(76), k);
	NUMBER(64, 76, "%02d" SIGN_COLON "%02d", least(st->minutes / 60, 99), st->minutes % 60);
	NUMBER(120, 76, "%03d" SIGN_PERCENT, st->percent);
	NUMBER(184, 76, "%02d", st->dkCoins);
	NUMBER(56, 100, "%02d", st->bearCoins);
	NUMBER(104, 100, "%02d", st->bonusCoins);
	NUMBER(152, 100, "%02d", st->birds);
	put(p, d->tray, X(0), Y(92), k);
	put_turn(p, d->tvDk[st->tvCoinPic], X(175), Y(91), k);
	put_turn(p, d->tvBear[st->tvCoinPic], X(47), Y(116), k);
	put_turn(p, d->tvBonus[st->tvCoinPic], X(94), Y(116), k);
	put_turn(p, d->bird[st->birdPic], X(141), Y(109), k);
	for (int i = 0; i < st->cogs; ++i) put(p, d->cog, X(204 - i * 6), Y(i % 2 ? 97 : 106), k); /* (from the right, the odd ones above) */
	for (int i = 0; i < DKC3_ITEMS; ++i) {
		int v = st->item[i];
		ArtPic a = v == DKC3_UNKNOWN ? d->unknown : i == 1 && v != DKC3_HELD ? d->twoSkis[v == DKC3_GIVEN] : d->item[v == DKC3_GIVEN][i];
		put(p, a, X(36 + 24 * i), Y(136), k);
	}
#undef NUMBER
#undef X
#undef Y
	dots(p, st, .915);
}

void dkc3_backdrop(Dkc3* d, Dkc3Backdrop b) {
	d->backdrop = b;
}

int dkc3_layout(const Dkc3* d, const Dkc3State* st, int w, int h, Dkc3Quad* out, int* slides) {
	Page p = { .d = d, .q = out, .w = w, .h = h };
	p.grow = w / 1240.0 < h / 864.0 ? w / 1240.0 : h / 864.0;
	p.wide = w < h * 4 / 3 ? w : h * 4 / 3, p.left = (w - p.wide) / 2;
	*slides = 0;
	if (st->page != DKC3_LEVEL && st->page != DKC3_LIST && st->page != DKC3_STATUS) return 0;
	if (st->behind) picture_behind(&p, st->behind);
	else background(&p);
	*slides = p.n;
	if (st->page == DKC3_LEVEL) level_page(&p, st), *slides = p.n;
	else if (st->page == DKC3_LIST) list(&p, st);
	else status(&p, st);
	return p.n;
}
