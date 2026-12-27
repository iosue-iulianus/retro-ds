/* Donkey Kong Country 3's second screen (docs/games/donkey-kong-country-3.md,
 * DKC3-1 and on): the level page, a world's list and the status page of
 * Wrinkly's television, laid out from the cartridge's own art, names and
 * tables and the game's memory. Nothing here writes to the game. */
#ifndef RETRODS_DKC3_H
#define RETRODS_DKC3_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define DKC3_WORLDS 8    /* Lake Orangatanga to Krematoa */
#define DKC3_ROWS 6      /* a world's five levels and its boss */
#define DKC3_NAME 40
#define DKC3_ROOMS 3     /* a level's bonus rooms, at most */
#define DKC3_ITEMS 8
#define DKC3_COGS 5
#define DKC3_FILE 9      /* a file's name */
#define DKC3_QUADS 512   /* a page's pieces, at most */
#define DKC3_HIDE 32     /* rules for the core, at most (retrods_hide_sprites) */

typedef struct Dkc3 Dkc3;

/* (none: the logo, DKC3-7; same: the game is between two screens, the page
 * stays as it was) */
typedef enum { DKC3_NONE, DKC3_LEVEL, DKC3_LIST, DKC3_STATUS, DKC3_SAME } Dkc3Page;
/* behind the pages (DKC3-16) */
typedef enum { DKC3_TV, DKC3_MOUNTAINS, DKC3_SELECT, DKC3_MAP } Dkc3Backdrop;
/* a row's flag, as the game's map has it (DKC3-3) */
enum { DKC3_KREM, DKC3_PINK, DKC3_BLUE };
/* an item on the television (DKC3-4) */
enum { DKC3_UNKNOWN, DKC3_HELD, DKC3_GIVEN };

typedef struct {
	uint8_t level;
	uint8_t flag;
	bool flies, pennant; /* every bonus room won; the DK Coin taken */
	uint8_t won, rooms;
} Dkc3Row;

/* what a page shows, all of it: two that compare the same are the same page */
typedef struct {
	int page;
	int behind;           /* DKC3-16: 0 the television, else a picture: DKC3_MOUNTAINS, DKC3_SELECT, DKC3_MAP and on a world's map */
	int level;            /* the level page's */
	bool french;          /* DKC3-14 */
	bool boss;            /* the level is a boss's: no letters, rooms or DK Coin */
	int rooms, which;     /* the level's bonus rooms; those won, a bit each */
	bool dk;              /* its DK Coin */
	int letters;          /* K 1, O 2, N 4, G 8 */
	int bananas, lives;
	int bearCoins, bonusCoins, dkCoins;
	int world;            /* the list's, 0 to 7 */
	int nRows;
	Dkc3Row row[DKC3_ROWS];
	int percent;
	char file[DKC3_FILE + 1]; /* the status page's */
	int minutes, birds, cogs;
	uint8_t item[DKC3_ITEMS];
	int home;             /* the page the game is at, as a place to swipe from: 0 the status page, 1 and on a world */
	int worlds;           /* the worlds reached, a bit each */
	/* DKC3-11, the game's own animations: which picture each has now */
	int bananaPic, coinPic, dkPic, flagPic, tvCoinPic, birdPic; /* (dkPic: 0 to 15, the others to 7) */
	int letterPic;        /* how far the collected letters are in their turn, 1 to 7; 0 still, facing us */
	bool lettersOff;      /* all four taken: they flash, and are off now */
	int fly[4];           /* then each flies to the lives: how far, 1 to 256; 0 it isn't */
} Dkc3State;

/* a piece of the atlas (sx, sy, sw, sh) and where it goes on the screen */
typedef struct {
	int sx, sy, sw, sh;
	int x, y, w, h;
} Dkc3Quad;

/* rom: as played, no copier header. NULL: not this game's */
Dkc3* dkc3_new(const uint8_t* rom, size_t n);
void dkc3_free(Dkc3* d);

/* the player's backdrop: what the states from then on have behind them (DKC3-16) */
void dkc3_backdrop(Dkc3* d, Dkc3Backdrop b);

/* all the pages' art in one picture (ABGR as SDL's, w x h) */
const uint32_t* dkc3_atlas(const Dkc3* d, int* w, int* h);
/* each picture in it by name, for the tests: `piece(name, i, x, y, w, h)` */
void dkc3_pieces(const Dkc3* d, void (*piece)(const char*, int, int, int, int, int));
/* the title screen's picture, as the game draws it (DKC3-7): 256 x 224, to free */
uint32_t* dkc3_title(const Dkc3* d, int* w, int* h);

/* wram: the console's 128 KB. look: the page the player looks at outside a
 * level, as `home` has them (-1: the game's own) */
void dkc3_state(const Dkc3* d, const uint8_t* wram, int look, Dkc3State* st);
/* where the Kongs stand on the maps, and in which house (a swipe ends when it changes) */
int dkc3_spot(const uint8_t* wram);
/* the name of a level or a boss, of a world, in the game's own lettering:
 * accents are signs of its own */
void dkc3_level_name(const Dkc3* d, int level, bool french, char out[DKC3_NAME]);
void dkc3_world_name(const Dkc3* d, int world, bool french, char out[DKC3_NAME]);

/* a world's levels in the path's order, the boss last, with how many bonus
 * rooms each has; how many */
int dkc3_world_levels(const Dkc3* d, int world, Dkc3Row out[DKC3_ROWS]);
/* a level's bonus rooms, in the order of their bits: how many */
int dkc3_rooms(const Dkc3* d, int level, uint8_t out[DKC3_ROOMS]);

/* the page for a screen of w x h: its pieces, back to front; how many. From
 * `slides` on they're what a swipe moves (DKC3-10), and all of them when the
 * other page has something else behind it */
int dkc3_layout(const Dkc3* d, const Dkc3State* st, int w, int h, Dkc3Quad* out, int* slides);

/* DKC3-8: the game's own counters as rules for the core's
 * retrods_hide_sprites (7 numbers each); how many. In a level only. */
int dkc3_hide(const Dkc3* d, const uint8_t* wram, int rules[DKC3_HIDE][7]);

#endif
