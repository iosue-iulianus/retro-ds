/* ChuChu Rocket! (Dreamcast, USA): the game's memory read, and its cursor
 * placed. See chuchu.h. */
#include "chuchu.h"

#include <string.h>

#define MARK_AT 0x8C014E60u /* the program's own code there: this disc's is the one running */
#define MARK 0x43086343u
#define LANGUAGE 0x8C0CFD58u
#define CURSOR_X 0x8C186CFCu
#define CURSOR_Y 0x8C186D04u
#define CURSOR_ROW 0x8C186CF8u
#define LEFT 0x8C1862A4u
#define PHASE_FRAMES 0x8C22D894u
#define PHASE 0x8C22D898u
#define CHALLENGE_PHASE 0x8C22D804u
enum { PHASE_CARD = 1, PHASE_PLAN = 2, PHASE_SOLVED = 5, PHASE_FAILED = 6 }; /* (a challenge's the same, but for 2) */
#define PAUSED_LIT 0x8C1AF164u
#define FAILED_LIT 0x8C0BD0F0u
#define SCREEN 0x8C1AF100u
#define LIVE 0x8C1AF154u
#define PAUSED 0x8C1AF155u
#define STAGE 0x8C1AE8BCu
#define SCORE 0x8C1AF500u
#define RANK 0x8C1AF510u
#define TEAM 0x8C1AF520u
#define TEAM_RANK 0x8C1AF528u
#define GOALS 0x8C1AF530u
#define TILES 0x8C1AE6FCu
#define TILE_KIND 1
#define KIND_ARROW 0x08
#define MODE 0x8C0B69CCu
#define IN_STAGES 0x8C0B8180u /* 0 while a list of stages is up, 1 at the players and in Mode Select */
enum { SCREEN_TITLE = 2, SCREEN_VMU, SCREEN_MODES = 5, SCREEN_HELP, SCREEN_CHOOSE, SCREEN_EDIT, SCREEN_OPTIONS = 11, SCREEN_BATTLE, SCREEN_TEAM, SCREEN_CHALLENGE, SCREEN_PUZZLE };
#define EDIT_TOOL 0x8C2409F0u /* 80 and the tool */
#define EDIT_SHEET 0x8C2409F1u
enum { SHEET_EDIT = 0x83, SHEET_DELETE, SHEET_LOAD, SHEET_SAVE, SHEET_LOSE = 0x88, SHEET_CANT_SAVE, SHEET_OVERWRITE };
#define SPEED 0x8C1AE8C8u /* (a float) of what moves on a board; in Puzzle Edit 0 but while a puzzle is tried */
#define EDIT_PAUSED 0x8C22E734u
#define EDIT_PAUSED_LIT 0x8C22F07Au
#define EDIT_SOLVED 0x8C22F07Eu
#define EDIT_COL 0x8C22EEA4u
#define EDIT_ROW 0x8C22EEA5u
#define KEY_COL 0x8C240846u
#define KEY_ROW 0x8C240847u
#define SOLUTION_N 0x8C22F088u /* the solution's arrows: how many, their columns, rows and ways */
#define SOLUTION_COL 0x8C22F08Cu
#define SOLUTION_ROW 0x8C22F098u
#define SOLUTION_WAY 0x8C22F0A4u
#define SOLUTION_MOST 12
#define TILE_WAY 0
#define TILE_WALLS 2 /* a bit a side */
enum { KIND_ROCKET = 1, KIND_HOLE = 4, KIND_MOUSE = 0x10, KIND_CAT = 0x20 };
#define STEP 15.0f /* the cursor's units to a tile */

static void edit_read(Emu* e, ChuState* st) {
	const int sheet = emu_read8(e, EDIT_SHEET);
	st->page = CHU_CHECKING;
	if (sheet == SHEET_DELETE || sheet == SHEET_LOAD || sheet == SHEET_SAVE || sheet == SHEET_OVERWRITE) {
		st->page = CHU_FILES;
		st->saving = sheet == SHEET_SAVE;
	}
	if (sheet != SHEET_EDIT && sheet != SHEET_LOSE && sheet != SHEET_CANT_SAVE) return;
	st->game = CHU_EDIT;
	st->live = true;
	st->tool = emu_read8(e, EDIT_TOOL) & 7;
	st->solved = emu_read8(e, EDIT_SOLVED) == 1;
	st->asks = sheet != SHEET_EDIT;
	st->running = emu_read32(e, SPEED) != 0;
	st->page = CHU_EDITOR;
	if (emu_read8(e, EDIT_PAUSED) == 1) st->page = CHU_NO_PAGE, st->menu = CHU_PAUSED, st->lit = emu_read8(e, EDIT_PAUSED_LIT) & 1;
	st->play = !st->menu && !st->asks && !st->running;
}

void chu_read(Emu* e, ChuState* st) {
	memset(st, 0, sizeof *st);
	if (emu_read32(e, MARK_AT) != MARK) return;
	st->ours = true;
	const uint32_t language = emu_read32(e, LANGUAGE);
	st->language = language < CHU_LANGUAGES ? (int) language : 1;
	const uint32_t screen = emu_read32(e, SCREEN);
	st->mode = emu_read8(e, MODE);
	if (screen == SCREEN_TITLE) st->page = CHU_TITLE;
	if (screen == SCREEN_VMU) st->page = CHU_VMU;
	if (screen == SCREEN_HELP) st->page = CHU_HELP;
	if (screen == SCREEN_OPTIONS) st->page = CHU_OPTIONS;
	if (screen == SCREEN_MODES && st->mode < CHU_MODE_COUNT) st->page = CHU_MODES;
	if (screen == SCREEN_CHOOSE && st->mode >= CHU_MODE_BATTLE && st->mode <= CHU_MODE_PUZZLE) {
		st->stage = emu_read8(e, STAGE);
		if (!emu_read8(e, IN_STAGES)) st->page = CHU_STAGES;
		else if (st->mode <= CHU_MODE_TEAM) st->page = CHU_WHO;
	}
	if (screen == SCREEN_EDIT) edit_read(e, st);
	if (screen < SCREEN_BATTLE || screen > SCREEN_PUZZLE) return;
	st->live = emu_read8(e, LIVE) == 1;
	/* (a battle over, the game looks at its board from the side) */
	if (!st->live && screen < SCREEN_CHALLENGE) {
		st->menu = CHU_WINNER;
		return;
	}
	st->game = CHU_BATTLE + (ChuGame) (screen - SCREEN_BATTLE);
	st->play = st->live && !emu_read8(e, PAUSED);
	st->row = emu_read16(e, CURSOR_ROW);
	st->stage = emu_read8(e, STAGE);
	if (st->game == CHU_PUZZLE) {
		const uint32_t phase = emu_read32(e, PHASE);
		st->planning = phase == PHASE_PLAN;
		if (phase == PHASE_SOLVED) st->menu = CHU_SOLVED;
		if (phase == PHASE_FAILED) st->failed = (int) (emu_read32(e, PHASE_FRAMES) & 0xFFFF);
	} else if (st->game == CHU_CHALLENGE) {
		const uint32_t phase = emu_read32(e, CHALLENGE_PHASE);
		if (phase == PHASE_CARD) st->menu = CHU_CARD;
		if (phase == PHASE_SOLVED) st->menu = CHU_CLEARED;
		if (phase == PHASE_FAILED) st->menu = CHU_FAILED, st->lit = emu_read8(e, FAILED_LIT) & 1;
	}
	if (st->live && !st->play) st->menu = CHU_PAUSED, st->lit = emu_read8(e, PAUSED_LIT) & 1;
	for (uint32_t i = 0; i < 4; ++i) {
		st->left[i] = emu_read8(e, LEFT + i);
		st->score[i] = (int) emu_read32(e, SCORE + 4 * i);
		st->rank[i] = (int) emu_read32(e, RANK + 4 * i);
	}
	for (uint32_t i = 0; i < 2; ++i) st->team[i] = (int) emu_read32(e, TEAM + 4 * i), st->teamRank[i] = (int) emu_read32(e, TEAM_RANK + 4 * i), st->goals[i] = (int) emu_read32(e, GOALS + 4 * i);
}

bool chu_arrow(Emu* e, int col, int row) {
	return emu_read8(e, TILES + (uint32_t) (row * CHU_COLS + col) * 4 + TILE_KIND) == KIND_ARROW;
}

int chu_placed(Emu* e, int tool, int col, int row) {
	if (tool == CHU_SOLUTION) {
		const int n = emu_read8(e, SOLUTION_N);
		for (uint32_t i = 0; i < SOLUTION_MOST && (int) i < n; ++i) {
			if (emu_read8(e, SOLUTION_COL + i) == col && emu_read8(e, SOLUTION_ROW + i) == row) return emu_read8(e, SOLUTION_WAY + i) & 3;
		}
		return -1;
	}
	const uint32_t at = TILES + (uint32_t) (row * CHU_COLS + col) * 4;
	const int kind = tool == CHU_MICE ? KIND_MOUSE : tool == CHU_CATS ? KIND_CAT : tool == CHU_ROCKETS ? KIND_ROCKET : tool == CHU_HOLES ? KIND_HOLE : -1;
	return emu_read8(e, at + TILE_KIND) == kind ? emu_read8(e, at + TILE_WAY) & 3 : -1;
}

bool chu_wall(Emu* e, int col, int row, int side) {
	return emu_read8(e, TILES + (uint32_t) (row * CHU_COLS + col) * 4 + TILE_WALLS) >> side & 1;
}

int chu_cursor(Emu* e, ChuCursor which, int col, int row, Write out[CHU_WRITES]) {
	if (which != CHU_ON_BOARD) {
		const uint32_t x = which == CHU_ON_KEYS ? KEY_COL : EDIT_COL, y = which == CHU_ON_KEYS ? KEY_ROW : EDIT_ROW;
		int n = 0;
		if (emu_read8(e, x) != col) out[n++] = (Write) { x, (uint8_t) col };
		if (emu_read8(e, y) != row) out[n++] = (Write) { y, (uint8_t) row };
		return n;
	}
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
		{ EDIT_COL, 2, "Puzzle Edit's cursor, its column and row" },
		{ KEY_COL, 2, "its keyboard's cursor, the same" },
	};
	*n = (int) (sizeof ok / sizeof *ok);
	return ok;
}

/* measured on the game's picture, the same in all four kinds of game */
ChuRect chu_board(float wide, ChuRect* tile) {
	const float side = 38.15f, x = wide / 2 - 183.15f, y = 22.6f;
	*tile = (ChuRect) { x, y, side, side };
	return (ChuRect) { x - 4, y - 4, CHU_COLS * side + 8, CHU_ROWS * side + 6 };
}

/* (its tiles are larger there) */
ChuRect chu_edit_board(float wide, ChuRect* tile) {
	const float side = 41.6f, x = wide / 2 - 199.6f, y = 25;
	*tile = (ChuRect) { x, y, side, side };
	return (ChuRect) { x - 6, y - 5.5f, CHU_COLS * side + 12.5f, CHU_ROWS * side + 7.5f };
}
