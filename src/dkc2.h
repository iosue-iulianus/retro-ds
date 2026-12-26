/* Donkey Kong Country 2's second screen (docs/games/donkey-kong-country-2.md,
 * DKC2-1 and on): the level page and the world page, laid out from the
 * cartridge's own art, names and tables and the game's memory. The same
 * code for 1.0 and 1.1 (DKC2-14). Nothing here writes to the game.
 * A file of its own beside the first game's (dkc.h): nearly every table and
 * address differs; what the two have in common is how a page is made. */
#ifndef RETRODS_DKC2_H
#define RETRODS_DKC2_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define DKC2_WORLDS 8    /* Gangplank Galleon to The Flying Krock, then the Lost World */
#define DKC2_ROWS 8      /* a world's levels and its boss, at most (seven in the game) */
#define DKC2_NAME 40
#define DKC2_ROOMS 4     /* a level's bonus rooms, at most (three in the game) */
#define DKC2_QUADS 512   /* a page's pieces, at most */
#define DKC2_HIDE 32     /* rules for the core, at most (retrods_hide_sprites) */

typedef struct Dkc2 Dkc2;

/* (none: the logo, DKC2-6; same: the game is between two screens, the page
 * stays as it was) */
typedef enum { DKC2_NONE, DKC2_LEVEL, DKC2_WORLD, DKC2_SAME } Dkc2Page;
enum { DKC2_DIDDY, DKC2_DIXIE, DKC2_KREMLING, DKC2_BOSS, DKC2_HEADS }; /* a row's head */

typedef struct {
	uint8_t level;
	uint8_t head;
	uint8_t won, rooms; /* bonus rooms */
	uint8_t which;      /* those won, a bit each, 01 the first along the level */
	bool full;          /* the game's "!" */
	bool dk;            /* its DK mark */
} Dkc2Row;

/* what a page shows, all of it: two that compare the same are the same page */
typedef struct {
	int page;
	int level;           /* the level page's */
	int world;           /* the world page's, 0 to 7 */
	bool french;         /* DKC2-13 */
	bool boss;           /* the level is a boss's: no letters, rooms or DK Coin */
	int won, rooms, which; /* the level's, as a row's */
	bool dk;             /* the level's DK Coin */
	int letters;         /* K 1, O 2, N 4, G 8 */
	int bananas, lives;
	int bananaCoins, kremkoins, dkCoins;
	int nRows;
	Dkc2Row row[DKC2_ROWS];
	int percent;         /* the world page's: the game's own count, 0 to 102 */
	int worlds, kongs;   /* the worlds reached, a bit each; the one the Kongs are in */
	/* DKC2-12, the game's own animations: which picture each has now */
	int bananaPic, coinPic, smallKremPic, headPic;
	int letterPic;       /* how far the collected letters are in their turn, 1 to 7; 0 still, facing us */
	int lettersOff;      /* all four taken: they flash; those off now, as `letters` */
	int fly[4];          /* then each flies to the lives: how far, 1 to 256; 0 it isn't */
} Dkc2State;

/* a piece of the atlas (sx, sy, sw, sh) and where it goes on the screen */
typedef struct {
	int sx, sy, sw, sh;
	int x, y, w, h;
} Dkc2Quad;

/* rom: as played, no copier header. NULL: not one of the two versions */
Dkc2* dkc2_new(const uint8_t* rom, size_t n);
void dkc2_free(Dkc2* d);
const char* dkc2_version(const Dkc2* d); /* "1.0" */

/* all the pages' art in one picture (ABGR as SDL's, w x h) */
const uint32_t* dkc2_atlas(const Dkc2* d, int* w, int* h);

/* each picture in it by name, for the tests: `piece(name, i, x, y, w, h)` */
void dkc2_pieces(const Dkc2* d, void (*piece)(const char*, int, int, int, int, int));

/* the title screen's picture, as the game draws it (DKC2-6): 256 x 224, to free */
uint32_t* dkc2_title(const Dkc2* d, int* w, int* h);

/* wram: the console's 128 KB. look: the world the player looks at on a map
 * (-1: the one the Kongs are in). was: the page that's up, as a message over
 * a map leaves it there and one after a level doesn't (DKC2-1) */
void dkc2_state(const Dkc2* d, const uint8_t* wram, int look, Dkc2Page was, Dkc2State* st);
/* where the Kongs stand on the maps (a swipe ends when it changes) */
int dkc2_spot(const uint8_t* wram);
/* the name of a level or a boss, of a world, in the game's own lettering:
 * accents are signs of its own ('&', '?', '%'...) */
void dkc2_level_name(const Dkc2* d, int level, bool french, char out[DKC2_NAME]);
void dkc2_world_name(const Dkc2* d, int world, bool french, char out[DKC2_NAME]);

/* a world's levels in its page's order, the boss last, with how many bonus
 * rooms each has (none won, none beaten); how many */
int dkc2_world_levels(const Dkc2* d, int world, Dkc2Row out[DKC2_ROWS]);
/* a level's bonus rooms in the order they come along it: how many */
int dkc2_rooms(const Dkc2* d, int level, uint8_t out[DKC2_ROOMS]);

/* the page for a screen of w x h: its pieces, back to front; how many. From
 * `slides` on they're the world's list, which a swipe moves (DKC2-11) */
int dkc2_layout(const Dkc2* d, const Dkc2State* st, int w, int h, Dkc2Quad* out, int* slides);

/* DKC2-7: the game's own counters as rules for the core's
 * retrods_hide_sprites (7 numbers each); how many. In a level only. */
int dkc2_hide(const Dkc2* d, const uint8_t* wram, int rules[DKC2_HIDE][7]);

#endif
