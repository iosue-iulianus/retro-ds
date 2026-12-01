/* Super Mario World's second screen (docs/games/super-mario-world.md,
 * SMW-1 and on): the collection page, drawn by RetroDS from the cartridge
 * and the game's memory. Nothing here writes to the game. The Python
 * reference is tools/smw_records.py. */
#ifndef RETRODS_SMW_H
#define RETRODS_SMW_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define SMW_TILES 96  /* level tiles on the overworld, at most (92 in the USA game) */
#define SMW_NAME 19   /* tiles of a name the border writes */
#define SMW_ROW_H 16  /* a list row, the game's pixels */
#define SMW_COL_W 200 /* a list column, 25 tiles: the cursor, a name's 19, the star, the keyhole and key */
#define SMW_ENTERED 12 /* bytes of the entered record: a bit a translevel */

typedef struct Smw Smw;

typedef struct {
	uint8_t translevel; /* the game's number for the tile, 1 and up */
	uint8_t tile;       /* its layer 1 tile */
	uint8_t map;        /* 0 the main map, 1 to 6 the submaps */
	uint8_t x, y;       /* its place on its half of the overworld, tiles */
	uint8_t event;      /* the event its normal exit sets (FF: none) */
	uint16_t room;      /* its first room */
	bool warp;          /* Star Road, a pipe: not a level */
	bool secret;        /* has a secret exit */
	bool hasExit;       /* has an exit to record (SMW-3) */
	uint8_t name[SMW_NAME]; /* layer 3 tiles (second page) */
	int nameLen;
	int order;          /* its place in the list (the map's x 256 + its own); -1 never listed */
} SmwLevel;

/* What the game is doing, read from its memory */
typedef struct {
	int mode;           /* $0100 */
	bool overworld;     /* the collection page's (SMW-1) */
	bool level;         /* in a level */
	int player;         /* 0 Mario, 1 Luigi */
	int lives;          /* as shown */
	int translevel;     /* the level Mario stands on, or plays (0: none) */
	int exits;          /* found */
	bool switches[4];   /* green, yellow, blue, red */
	int file;           /* the save file in play, 0 to 2 */
	/* in a level */
	int reserve;        /* the reserve item: 0 none, 1 mushroom, 2 flower, 3 star, 4 feather */
	bool paused, message;
	bool secretFound;   /* the level's secret exit (if it has one) */
} SmwState;

/* A row of the list */
typedef struct {
	int level;          /* index into smw_levels (-1: a rule between two maps) */
	bool exit, secret;  /* found */
} SmwRow;

/* the game (USA): the one place that says so */
bool smw_is(const char* gameCode);
/* rom: the ROM as played (no copier header); copied. NULL: not the game's data */
Smw* smw_new(const uint8_t* rom, size_t size);
void smw_free(Smw* s);
int smw_levels(const Smw* s, const SmwLevel** out);
/* the pattern's plain colour (ABGR8888), for what the page doesn't cover */
uint32_t smw_backdrop(const Smw* s);

void smw_state(const Smw* s, const uint8_t* wram, SmwState* out);
/* The list (SMW-3 to 5): levels with an exit to record that the game's
 * save or `entered` (SMW_ENTERED bytes, RetroDS's own record; may be NULL)
 * says were entered, in order, a rule between maps. Returns how many. */
int smw_rows(const Smw* s, const uint8_t* wram, const uint8_t* entered, SmwRow* rows, int max);
/* the game's own records say this translevel was entered */
bool smw_game_entered(const Smw* s, const uint8_t* wram, int translevel);

/* ---- drawing, in the game's pixels (ABGR8888)
 * The layer 3 tiles come from video memory (the same on the overworld and
 * in levels); false until they're there. Call with the game's video
 * memory and work RAM while it's on the overworld or in a level. */
bool smw_art(Smw* s, const uint8_t* vram, const uint8_t* wram);
/* How the page is laid out for a w x h picture */
typedef struct {
	int w, h;           /* the picture */
	int cols;           /* list columns (1 or 2) */
	int rowsShown;      /* rows a column shows */
	int listX[2], listY; /* each column's top left */
	int frameX, frameY, frameW, frameH; /* the frame's outside */
} SmwLayout;
void smw_layout(int w, int h, SmwLayout* out);
/* the least width (the game's pixels) a page with two columns takes, and with one */
#define SMW_TWO_COLS_W ((2 * (SMW_COL_W / 8) + 3) * 8)
#define SMW_ONE_COL_W 256
/* The page without its list: the pattern, the frame, the top bar (Mario's
 * lives and the level's name), the totals */
void smw_draw_page(const Smw* s, const SmwLayout* l, const SmwState* st, uint32_t* px);
/* The level page (SMW-8): the status in a frame, the list in a frame beside it */
typedef struct {
	int w, h;
	int statusX, statusY, statusW, statusH; /* the status frame's outside */
	bool hasList;
	int listFrameX;
	int listX, listY, rowsShown;            /* the list's one column */
	int boxX, boxY;                         /* the reserve box, 32 x 32 */
	int tapX, tapY, tapW, tapH;             /* SMW-9: where a tap drops the item */
} SmwLevelLayout;
void smw_level_layout(int w, int h, SmwLevelLayout* out);
/* The level page without its list: the pattern, the frames, the top bar,
 * the status (the status bar's own pieces from the game's picture now),
 * the reserve box and its item, the secret exit's mark, the ! blocks */
void smw_draw_level(const Smw* s, const SmwLevelLayout* l, const SmwState* st, const uint8_t* vram, const uint8_t* wram, uint32_t* px);
/* SMW-9: Select would drop the reserve item now */
bool smw_can_drop(const SmwState* st);
/* Mario in his corner as the game draws him now: 16 x 32 at (*x, *y) of the page */
void smw_draw_mario(const Smw* s, const uint8_t* vram, const uint8_t* wram, uint32_t* px16x32, int* x, int* y);
/* The list's rows, one under the other: SMW_COL_W x (n x SMW_ROW_H) */
void smw_draw_rows(const Smw* s, const SmwRow* rows, int n, uint32_t* px);
/* the cursor that marks the highlighted row: 8 x 8, drawn at the row's left */
void smw_draw_cursor(const Smw* s, uint32_t* px8x8);

#endif
