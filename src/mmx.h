/* Mega Man X's second screen (docs/games/mega-man-x.md, MMX-1 and on): the
 * game's weapons screen, bigger, laid out from the cartridge's own art and
 * tables and the game's memory, and what a tap on a weapon presses (MMX-5).
 * The same code for 1.0 and 1.1 (MMX-11). Nothing here writes to the game. */
#ifndef RETRODS_MMX_H
#define RETRODS_MMX_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define MMX_ITEMS 10    /* in the game's order: the X.Buster, its eight weapons, the Escape Unit */
#define MMX_WEAPONS 9   /* those X can use: all but the last */
#define MMX_TANKS 4
#define MMX_QUADS 256   /* the page's pieces, at most */

typedef struct Mmx Mmx;

/* (none: the logo, MMX-7; same: the game is loading, the page stays as it was) */
typedef enum { MMX_NONE, MMX_PAGE, MMX_SAME } MmxPage;

/* what the page shows, all of it: two that compare the same are the same page */
typedef struct {
	int page;
	bool select;            /* the stage select's: what the next stage starts with (MMX-6) */
	int weapon;             /* the one in use, 0 to 8 */
	int energy[MMX_ITEMS];  /* 0 to 28; -1 not X's yet */
	int tank[MMX_TANKS];    /* how full, 0 to 14; -1 not found */
	int health, cap;        /* 0 to 32 */
	int lives;
	int armor;              /* 1 head, 2 arm, 4 body, 8 legs */
} MmxState;

/* a piece of the atlas (sx, sy, sw, sh) and where it goes on the screen */
typedef struct {
	int sx, sy, sw, sh;
	int x, y, w, h;
} MmxQuad;

/* rom: as played, no copier header. NULL: not one of the two versions */
Mmx* mmx_new(const uint8_t* rom, size_t n);
void mmx_free(Mmx* d);

/* all the page's art in one picture (ABGR as SDL's, w x h). The frame is in
 * it as mmx_layout last needed it: send it again when that says so */
const uint32_t* mmx_atlas(const Mmx* d, int* w, int* h);

/* the title screen's logo, as the game draws it (MMX-7), to free */
uint32_t* mmx_title(const Mmx* d, int* w, int* h);

/* wram: the console's 128 KB */
void mmx_state(const uint8_t* wram, MmxState* st);

/* the page for a screen of w x h: its pieces, back to front, how many; where
 * a finger finds each item (x, y, w, h). newFrame: the atlas has changed */
int mmx_layout(Mmx* d, const MmxState* st, int w, int h, MmxQuad* out, int hits[MMX_ITEMS][4], bool* newFrame);

/* the game's own weapons screen from the same pieces, for the tests: 256 x
 * 224, the cursor on the weapon in use */
void mmx_own_screen(Mmx* d, const MmxState* st, uint32_t* px);

/* MMX-5: does the game switch weapon now? */
typedef enum {
	MMX_CANT,  /* no: another screen, a scene, the boss beaten */
	MMX_WAIT,  /* not yet: a shot on the screen */
	MMX_CAN
} MmxSwitch;
MmxSwitch mmx_can_switch(const uint8_t* wram);
/* the next press on the way to a weapon, as the console's pad has it (B 8000,
 * Y 4000, SELECT 2000, START 1000, A 80, X 40, L 20, R 10), in the buttons
 * the player gave Select L and Select R; 0: none, it's there or can't be */
int mmx_press(const uint8_t* wram, int weapon);

#endif
