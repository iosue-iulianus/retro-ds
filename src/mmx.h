/* Mega Man X's second screen (docs/games/mega-man-x.md, MMX-1 and on): the
 * game's weapons screen, bigger, and the page of its eight stages, laid out
 * from the cartridge's own art and tables and the game's memory; what a tap
 * on a weapon or a Sub Tank presses and writes (MMX-5, MMX-13); a boss's weakness once
 * it's found (MMX-14).
 * The same code for 1.0 and 1.1 (MMX-11). Nothing here writes to the game: the caller does. */
#ifndef RETRODS_MMX_H
#define RETRODS_MMX_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "writes.h"

#define MMX_ITEMS 10    /* in the game's order: the X.Buster, its eight weapons, the Escape Unit */
#define MMX_WEAPONS 9   /* those X can use: all but the last */
#define MMX_TANKS 4
#define MMX_STAGES 8    /* in the game's order, Launch Octopus 0 to Chill Penguin 7: a weapon's number less one */
#define MMX_QUADS 256   /* the page's pieces, at most */

typedef struct Mmx Mmx;

/* (none: the logo, MMX-7; same: the game is loading, the page stays as it was) */
typedef enum { MMX_NONE, MMX_WEAPONS_PAGE, MMX_STAGE_PAGE, MMX_SAME } MmxPage;
enum { MMX_HEART = 1, MMX_SUB = 2, MMX_ARMOR = 4 }; /* what a stage holds */

/* what the page shows, all of it: two that compare the same are the same page */
typedef struct {
	int page;
	int weapon;             /* the one in use, 0 to 8 */
	int energy[MMX_ITEMS];  /* 0 to 28; -1 not X's yet */
	int tank[MMX_TANKS];    /* how full, 0 to 14; -1 not found */
	int health, cap;        /* 0 to 32 */
	int lives;
	int armor;              /* 1 head, 2 arm, 4 body, 8 legs */
	int mark;               /* the weapon with the skull, 1 to 8 (MMX-14); 0 none */
	int lit;                /* the tank it asks about, 0 to 3 (MMX-13); -1 none */
	int would;              /* its health bar drawn up to here instead; 0: as it is */
	/* the stage page's, a stage each (MMX-12) */
	uint8_t beaten[MMX_STAGES];
	uint8_t found[MMX_STAGES];   /* MMX_HEART and so on */
	uint8_t missing[MMX_STAGES]; /* those shown as a dark shape */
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
void mmx_state(const Mmx* d, const uint8_t* wram, MmxState* st);

/* the page for a screen of w x h: its pieces, back to front, how many; where
 * a finger finds each item, then each Sub Tank (x, y, w, h). newFrame: the
 * atlas has changed */
#define MMX_HITS (MMX_ITEMS + MMX_TANKS)
int mmx_layout(Mmx* d, const MmxState* st, int w, int h, MmxQuad* out, int hits[MMX_HITS][4], bool* newFrame);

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
/* a tap on a weapon on its way there. A pad here is the console's (B 8000,
 * Y 4000, SELECT 2000, START 1000, up 800, down 400, left 200, right 100,
 * A 80, X 40, L 20, R 10), in the buttons the player gave each */
typedef struct {
	int to;           /* the weapon, 0 to 8; -1: nothing being done */
	int wait, stuck;  /* frames waited for a shot to go; presses the game hasn't answered */
	int hold, gap;    /* frames left of a press, and before the next */
	int pad;
	int from, beside; /* the weapon there was, and the one written for this frame (0 none) */
	const char* why;  /* how it ended (for the log) */
} MmxTap;
void mmx_tap_start(MmxTap* t, int weapon);
/* before each frame, while t->to >= 0: what it holds. player: what the player
 * holds, a pad too. out: the byte to write first, *n of them; noShot: the
 * player's shot button waits this frame */
int mmx_tap_frame(MmxTap* t, const uint8_t* wram, int player, Write out[1], int* n, bool* noShot);
/* after that frame: the byte to put back if the game didn't take the press */
int mmx_tap_after(MmxTap* t, const uint8_t* wram, Write out[1]);
const WriteRange* mmx_write_ranges(int* n); /* MMX-10, for emu_apply */
int mmx_shot_button(const uint8_t* wram);

/* MMX-13: a Sub Tank used where X stands. Would it be now? (there's something
 * in it, X needs it, the game would open its weapons screen) */
bool mmx_tank_usable(const uint8_t* wram, int tank);
int mmx_tank_would(const uint8_t* wram, int tank); /* X's health with it */
int mmx_menu_button(const uint8_t* wram);          /* a pad, as MMX-5's */
typedef struct {
	int tank;        /* -1: nothing being done */
	int at;          /* the capsule's place in the game's memory; 0 not made yet */
	int frames;
	const char* why; /* how it ended (for the log) */
} MmxTankUse;
#define MMX_TANK_WRITES 10
void mmx_tank_start(MmxTankUse* u, int tank);
void mmx_tank_resume(MmxTankUse* u, int tank, int at); /* one a state has begun; nothing if it can't be */
/* before each frame, while u->tank >= 0, and after it: the bytes to write, how
 * many. The menu button waits for that long */
int mmx_tank_before(MmxTankUse* u, const uint8_t* wram, Write out[MMX_TANK_WRITES]);
int mmx_tank_after(MmxTankUse* u, const uint8_t* wram, Write out[MMX_TANK_WRITES]);

/* MMX-14: the weaknesses the player has found, and the fight going on */
typedef struct {
	uint8_t known[128];  /* by the boss's number: the weapon, 1 to 8; 0 not found */
	int boss, health, row; /* as they were at the last frame */
} MmxWeak;
/* once a frame: the weapon to mark in the fight going on; 0 none */
int mmx_weak_tick(const Mmx* d, const uint8_t* wram, MmxWeak* k);

#endif
