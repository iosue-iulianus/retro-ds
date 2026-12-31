/* ChuChu Rocket! (Dreamcast, USA): the game's memory read, and its cursor
 * placed. See chuchu.h. */
#include "chuchu.h"

#include <string.h>

#define MARK_AT 0x8C014E60u /* the program's own code there: this disc's is the one running */
#define MARK 0x43086343u
#define CURSOR_X 0x8C186CFCu
#define CURSOR_Y 0x8C186D04u
#define SCREEN 0x8C1AF100u
#define LIVE 0x8C1AF154u
#define PAUSED 0x8C1AF155u
#define TILES 0x8C1AE6FCu
#define TILE_KIND 1
#define KIND_ARROW 0x08
enum { SCREEN_BATTLE = 12, SCREEN_TEAM, SCREEN_CHALLENGE, SCREEN_PUZZLE };
#define STEP 15.0f /* the cursor's units to a tile */

void chu_read(Emu* e, ChuState* st) {
	memset(st, 0, sizeof *st);
	if (emu_read32(e, MARK_AT) != MARK) return;
	const uint32_t screen = emu_read32(e, SCREEN);
	if (screen < SCREEN_BATTLE || screen > SCREEN_PUZZLE) return;
	const bool live = emu_read8(e, LIVE) == 1;
	/* (a battle over, the game looks at its board from the side) */
	st->board = live || screen >= SCREEN_CHALLENGE;
	st->play = live && !emu_read8(e, PAUSED);
	st->puzzle = screen == SCREEN_PUZZLE;
}

bool chu_arrow(Emu* e, int col, int row) {
	return emu_read8(e, TILES + (uint32_t) (row * CHU_COLS + col) * 4 + TILE_KIND) == KIND_ARROW;
}

int chu_cursor(Emu* e, int col, int row, Write out[CHU_WRITES]) {
	const uint32_t at[2] = { CURSOR_X, CURSOR_Y };
	const float to[2] = { (col + 0.5f) * STEP, (row + 0.5f) * STEP };
	int n = 0;
	for (int i = 0; i < 2; ++i) {
		uint32_t bits;
		memcpy(&bits, &to[i], sizeof bits);
		for (uint32_t b = 0; b < 4; ++b) {
			const uint8_t v = (uint8_t) (bits >> (8 * b));
			if (emu_read8(e, at[i] + b) != v) out[n++] = (Write) { at[i] + b, v };
		}
	}
	return n;
}

const WriteRange* chu_write_ranges(int* n) {
	static const WriteRange ok[] = {
		{ CURSOR_X, 4, "player 1's cursor, across" },
		{ CURSOR_Y, 4, "player 1's cursor, down" },
	};
	*n = 2;
	return ok;
}

/* measured on the game's picture, the same in all four kinds of game */
ChuRect chu_board(float wide, ChuRect* tile) {
	const float side = 38.15f, x = wide / 2 - 183.15f, y = 22.6f;
	*tile = (ChuRect) { x, y, side, side };
	return (ChuRect) { x - 4, y - 4, CHU_COLS * side + 8, CHU_ROWS * side + 6 };
}
