/* Donkey Kong Country's second screen (docs/games/donkey-kong-country.md,
 * DKC-1 and on): the level page and the world page, laid out from the
 * cartridge's own art, names and tables and the game's memory. The same
 * code for 1.0, 1.1 and 1.2 (DKC-11). Nothing here writes to the game. */
#ifndef RETRODS_DKC_H
#define RETRODS_DKC_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define DKC_ROWS 8       /* a world's levels and its boss, at most (seven in the game) */
#define DKC_NAME 32
#define DKC_QUADS 640    /* a page's pieces, at most */
#define DKC_HIDE 32      /* rules for the core, at most (retrods_hide_sprites) */

typedef struct Dkc Dkc;

typedef enum { DKC_NONE, DKC_LEVEL, DKC_WORLD } DkcPage; /* (none: the logo, DKC-6) */
enum { DKC_RAMBI, DKC_ENGUARDE, DKC_EXPRESSO, DKC_WINKY }; /* the tokens, as the page has them */
enum { DKC_KREMLING, DKC_DONKEY, DKC_DIDDY }; /* a row's head */

typedef struct {
	uint8_t level;
	uint8_t head;
	uint8_t found, rooms; /* bonus rooms */
	uint8_t which;        /* those found, a bit each, 01 the first along the level */
	bool full;            /* the game's "!" */
} DkcRow;

/* what a page shows, all of it: two that compare the same are the same page */
typedef struct {
	int page;
	int level;           /* the level page's */
	int world;           /* the world page's, 0 to 5 */
	bool boss;           /* the level is a boss's: no letters, no rooms */
	int found, rooms;    /* the level's bonus rooms (rooms 0: no barrel) */
	int letters;         /* K 8, O 4, N 2, G 1 */
	int bananas, lives;
	int tokens[4];
	int which;           /* the level's rooms found, as a row's */
	int nRows;
	DkcRow row[DKC_ROWS];
	int percent;         /* the world page's: the game's own count, 0 to 101 */
	int worlds, kongs;   /* the worlds reached, a bit each; the one the Kongs are in */
	/* the game's own animations: which picture each has now */
	int bananaPic, balloonPic, headPic, sparkle;
	int lettersOff;      /* all four taken: they flash; those off now, as `letters` */
	int fly[4];          /* then each flies to the balloon: how far, 1 to 256; 0 it isn't */
} DkcState;

/* a piece of the atlas (sx, sy, sw, sh) and where it goes on the screen */
typedef struct {
	int sx, sy, sw, sh;
	int x, y, w, h;
} DkcQuad;

/* rom: as played, no copier header. NULL: not one of the three versions */
Dkc* dkc_new(const uint8_t* rom, size_t n);
void dkc_free(Dkc* d);
const char* dkc_version(const Dkc* d); /* "1.0" */

/* all the pages' art in one picture (ABGR as SDL's, w x h) */
const uint32_t* dkc_atlas(const Dkc* d, int* w, int* h);

/* each picture in it by name, for the tests: `piece(name, i, x, y, w, h)` */
void dkc_pieces(const Dkc* d, void (*piece)(const char*, int, int, int, int, int));

/* the title screen's picture, as the game draws it (DKC-6): 256 x 224, to free */
uint32_t* dkc_title(const Dkc* d, int* w, int* h);

/* wram: the console's 128 KB. look: the world the player looks at on a map
 * (-1: the one the Kongs are in) */
void dkc_state(const Dkc* d, const uint8_t* wram, int look, DkcState* st);
/* the name of a level or a boss, of a world */
void dkc_level_name(const Dkc* d, int level, char out[DKC_NAME]);
void dkc_world_name(const Dkc* d, int world, char out[DKC_NAME]);

/* a world's levels in its page's order, the boss last, with how many bonus
 * rooms each has (none found, none beaten); how many */
int dkc_world_levels(const Dkc* d, int world, DkcRow out[DKC_ROWS]);

/* the page for a screen of w x h: its pieces, back to front; how many. From
 * `slides` on they're the world's list, which a swipe moves (DKC-12) */
int dkc_layout(const Dkc* d, const DkcState* st, int w, int h, DkcQuad* out, int* slides);

/* DKC-7: the game's own counters as rules for the core's
 * retrods_hide_sprites (7 numbers each); how many. In a level only. */
int dkc_hide(const Dkc* d, const uint8_t* wram, int rules[DKC_HIDE][7]);

#endif
