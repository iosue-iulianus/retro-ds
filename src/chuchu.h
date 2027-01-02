/* ChuChu Rocket! (Dreamcast, USA): what RetroDS reads of the game, and the one
 * thing written to it, where player 1's cursor is
 * (docs/games/chuchu-rocket.md). Addresses: tools/labels/MK-51049.txt. */
#ifndef RETRODS_CHUCHU_H
#define RETRODS_CHUCHU_H

#include "emu.h"

#define CHU_COLS 12
#define CHU_ROWS 9
#define CHU_WRITES 8
#define CHU_SET 25         /* puzzles in a set (Normal, Hard, Special, Mania), challenges in all */
#define CHU_SETS 4
#define CHU_PLAYERS 4
#define CHU_LANGUAGES 5

typedef enum { CHU_NONE, CHU_BATTLE, CHU_TEAM, CHU_CHALLENGE, CHU_PUZZLE } ChuGame;
enum { CHU_DOWN, CHU_LEFT, CHU_UP, CHU_RIGHT }; /* an arrow's way */
/* what the game waits for an answer to (CCR-13): paused; a challenge's card; a
 * puzzle solved, a challenge cleared or failed; a battle's winner */
typedef enum { CHU_NO_MENU, CHU_PAUSED, CHU_CARD, CHU_SOLVED, CHU_CLEARED, CHU_FAILED, CHU_WINNER } ChuMenu;

/* the game's menus that are touched (CCR-17): the title, which VMU, Mode Select,
 * Help, a battle's players, a list of stages, Options */
typedef enum { CHU_NO_PAGE, CHU_TITLE, CHU_VMU, CHU_MODES, CHU_HELP, CHU_WHO, CHU_STAGES, CHU_OPTIONS } ChuPage;
enum { CHU_MODE_BATTLE = 1, CHU_MODE_TEAM, CHU_MODE_CHALLENGE, CHU_MODE_PUZZLE, CHU_MODE_COUNT = 9 }; /* Mode Select's items, from Help */

typedef struct {
	bool ours;    /* this disc's program is running: the rest can be read */
	int language; /* 0 Japanese, 1 English, 2 German, 3 French, 4 Spanish */
	ChuGame game; /* whose board is up, where chu_board says (CCR-1); NONE: none is */
	bool play;    /* ... and in play: not paused, not over */
	bool live;    /* ... in play or paused */
	ChuPage page;
	int mode;     /* the item chosen in Mode Select */
	ChuMenu menu;
	int lit;      /* the option lit, where the menu has two to go between: 0 the first */
	int row;      /* the cursor's */
	int stage;    /* a puzzle's: its set times CHU_SET, and its place there (the player's own from 100 on); a challenge's. In a list of stages, the one lit */
	/* a puzzle's */
	bool planning; /* arrows can be laid */
	int failed;   /* frames since a run failed, while the game circles where; else 0 */
	uint8_t left[4];            /* arrows still to lay, by their way */
	uint32_t solved[CHU_SETS];  /* a bit a puzzle */
	/* the others' */
	int score[CHU_PLAYERS], rank[CHU_PLAYERS]; /* rank: 0 the first */
	int team[2], teamRank[2];
	int goals[2]; /* Cat soccer's */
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
