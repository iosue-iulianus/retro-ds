/* ChuChu Rocket! (Dreamcast, USA): what the second screen reads of the game,
 * and the one thing written to it, where player 1's cursor is
 * (docs/games/chuchu-rocket.md). Addresses: tools/labels/MK-51049.txt. */
#ifndef RETRODS_CHUCHU_H
#define RETRODS_CHUCHU_H

#include "emu.h"

#define CHU_COLS 12
#define CHU_ROWS 9
#define CHU_WRITES 8

typedef struct {
	bool board;   /* the board is up, where chu_board says (CCR-1) */
	bool play;    /* ... and in play: not paused, not over */
	bool puzzle;  /* the kind where an arrow is taken back (CCR-5) */
} ChuState;

/* a part of the game's picture, in its own lines (480 of them) */
typedef struct {
	float x, y, w, h;
} ChuRect;

void chu_read(Emu* e, ChuState* st);
/* an arrow lies on the tile */
bool chu_arrow(Emu* e, int col, int row);
/* the writes that put player 1's cursor in the middle of a tile (CCR-3): only
 * the bytes that change. How many. */
int chu_cursor(Emu* e, int col, int row, Write out[CHU_WRITES]);
const WriteRange* chu_write_ranges(int* n);
/* the board with its fence, in a picture `wide` lines across (640; more in
 * widescreen, where the game keeps the board's size and its place about the
 * middle); tile: its first tile's corner and a tile's size */
ChuRect chu_board(float wide, ChuRect* tile);

#endif
