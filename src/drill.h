/* Mr. Driller (Dreamcast): what the second screen reads of the game, and the
 * shaft above its picture drawn from the disc's own art (DRILL-1 on,
 * docs/games/mr-driller.md). Addresses: tools/labels/T1402N.txt. Nothing here
 * knows of the session or the screens: it is in the harness too. */
#ifndef RETRODS_DRILL_H
#define RETRODS_DRILL_H

#include "emu.h"

#define DRILL_ROWS 32
#define DRILL_COLS 16        /* a wall, 9 places, a wall; the rest unused */
#define DRILL_PLACE 80       /* a place's bytes */
#define DRILL_BEHIND 128     /* things behind the shaft, at most */
#define DRILL_W 640          /* the game's picture */
#define DRILL_H 480
#define DRILL_PANEL_X 490    /* the panel at its right, where the VMU goes */
#define DRILL_PANEL_W 141
#define DRILL_LAG 2          /* the game's picture is this many frames behind its memory, most often */

/* The game's memory at one frame, as its own drawing reads it. */
typedef struct {
	bool on;                 /* a run is on, by one player, and all of this can be trusted */
	int mode;                /* 5 arcade, 6 time attack, 7 survival */
	int length;              /* arcade: 0 the 5000 ft run, 1 the 2500 ft one */
	int course;              /* time attack: which, from 0 */
	int player, look;        /* which player's colors; the blocks' look, 0 to 4 */
	int row, depth;          /* rows down, and in feet */
	int slide, shake, way;   /* the shaft's own slide; one more, and the whole way down, in pixels */
	int opening;             /* where a level's picture starts */
	uint32_t blink;          /* the game's frame counter */
	int lit;                 /* how light its picture is, 0 black to 255: it comes in from black and goes out to it */
	uint32_t behind, shade;  /* the level's list of what lies behind (0: nothing, survival is in space), and its color */
	float height[DRILL_BEHIND];
	uint8_t shaft[DRILL_ROWS][DRILL_COLS][DRILL_PLACE];
} DrillState;

bool drill_read(Emu* e, DrillState* st); /* st->on */

typedef struct DrillArt DrillArt;
/* From the disc. NULL: not the version its tables are for, or it can't be read. */
DrillArt* drill_art_open(const char* discPath);
void drill_art_free(DrillArt* a);

/* Which of n remembered moments the game's picture (w x h, 0xAABBGGRR) shows,
 * by the blocks that aren't the same in all of them: one that fits plainly
 * better than st[usual], else -1 (it's the usual one, or nothing tells). */
int drill_moment(DrillArt* a, const DrillState* const* st, int n, int usual, const uint32_t* picture, int w, int h);

/* The game's picture gone on past its edges: DRILL_W x h of its pixels from
 * line `top` (below 0: above the picture), 0xAABBGGRR. frame: with the panel,
 * the strip of the depth and the edge at the left (DRILL-5), the panel's own
 * first line at `top`. */
void drill_draw(DrillArt* a, const DrillState* st, int top, int h, bool frame, uint32_t* px);

/* The title's backdrop (DRILL-8), w x h, each of the game's 480 lines k pixels,
 * the title's middle in the middle and its pattern going on to the sides, in
 * layers: what's behind the balls; over them the waves and the ring, `ring`
 * times its size in the title and `wide` times as wide as high (the title's:
 * 1.25; on the disc it's a circle; clear elsewhere); and the balls, a row of
 * DRILL_BALLS, each DRILL_BALL_W x DRILL_BALL_H of the picture's pixels times
 * k, the last the one with a face. False: the disc doesn't have them. */
#define DRILL_BALLS 7
#define DRILL_BALL_W 100
#define DRILL_BALL_H 80
#define DRILL_RING_WIDE 1.12f /* rounder than the title's: whole, with no logo over its top, that looks flatter than it does there */
#define DRILL_RING_IN 140    /* the ring's cream inside, half its height in the title */
#define DRILL_RING_OUT 170   /* ... and half the whole ring's height */
bool drill_title(const DrillArt* a, int w, int h, float k, float ring, float wide, uint32_t* back, uint32_t* over, uint32_t* balls);

#endif
