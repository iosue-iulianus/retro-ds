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
#define SMW_REGIONS 9 /* the worlds the panels are labelled by (SMW-5) */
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
	uint8_t coins;      /* Dragon Coins in the rooms it reaches */
	int16_t openedBy;   /* the event whose exit opens it (-1: open from the start, -2: not known) */
} SmwLevel;

/* What the game is doing, read from its memory */
#define SMW_DOORS 8
#define SMW_BOSS_DOOR 0x1000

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
	bool exitFound;     /* its normal exit */
	int coins, score, bonus, time; /* as the status bar shows them (score x 10 included) */
	int dragon;         /* Dragon Coins this visit ($1422, on past 5) */
	int dragonTotal;    /* the level's, as its rooms have them (SMW-8) */
	int run;            /* the run meter, 0 to $70 ($13E4) */
	int x, y;           /* Mario in the room, pixels */
	int screens;        /* the room's length, screens */
	bool vertical;
	bool midwayHit;     /* $13CE */
	int room;           /* the room RetroDS saw load, -1 not known; with it, from the ROM (smw_room_info): */
	int midway, goal;   /* the room's midway gate and goal tape, tiles along it (-1 none) */
	int keyhole, sphere; /* its keyhole and goal sphere (-1 none) */
	int swAt, swColour; /* a switch palace's switch (-1 none; 0 green, 1 yellow, 2 blue, 3 red) */
	int nDoors;
	int16_t door[SMW_DOORS]; /* its doors (+ SMW_BOSS_DOOR: the boss door) */
} SmwState;

/* A row of the list */
typedef struct {
	int level;          /* index into smw_levels (-1: a rule between two maps) */
	bool exit, secret;  /* found */
	bool coins;         /* all five of its Dragon Coins taken ($1F2F; not saved by the game) */
	bool hint;          /* not entered: the next level, open on the map (SMW-3) */
	bool place;         /* not a level: Yoshi's House, where the game starts (SMW-5) */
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

/* ---- drawing, in the game's pixels (ABGR8888): New Super Mario Bros.'
 * lower screen in the game's own pieces (SMW-2, 8, 20) */

/* the player's choices (SMW-20) */
enum { SMW_BACK_GAME, SMW_BACK_SEA, SMW_BACK_PATTERN, SMW_BACK_BLACK };
typedef struct {
	int back;
	bool cream;         /* the panels' inside: cream, else black */
	bool runMeter;
	bool hideStatus;    /* SMW-21: the game screen's status bar left out: the reserve box and its item shown here instead */
	bool statusApart;   /* the level page's status panel left empty: smw_draw_status draws what's in it, to be shown at the game screen's size */
} SmwLook;
/* The level page's status (SMW-8): the game's status bar's rows 1 to 4,
 * columns 2 to 29 from SMW_STATUS_BAR_X; the reserve item's top left at
 * SMW_STATUS_ITEM_X, Y; and apart, at its left, the run meter (SMW-17):
 * x 0 to 57, y SMW_METER_Y to + 8, shown in the Dragon Coins' panel round
 * the layout's meterCX, meterCY */
#define SMW_METER_W 58
#define SMW_METER_Y 12
#define SMW_STATUS_BAR_X 66
#define SMW_STATUS_W (SMW_STATUS_BAR_X + 224)
#define SMW_STATUS_H 32
#define SMW_STATUS_ITEM_X (SMW_STATUS_BAR_X + (14 - 2) * 8 + 8)
#define SMW_STATUS_ITEM_Y 7
void smw_draw_status(const Smw* s, const SmwState* st, const SmwLook* look, const uint8_t* vram, const uint8_t* wram, uint32_t* px);
/* Art the game has in video memory now: the overworld's sea (kept for the
 * level page). Call every frame on the overworld or in a level; false
 * until the page can be drawn. */
bool smw_art(Smw* s, const uint8_t* vram, const uint8_t* wram);

/* The collection page (SMW-2): the fixed part, w x h (the backdrop, the tabs) */
void smw_draw_page(const Smw* s, int w, int h, const SmwState* st, const SmwLook* look, const uint8_t* vram, const uint8_t* wram, uint32_t* px);
/* and the part that scrolls under the tabs, from SMW_MAPS_Y down: the
 * totals and a panel for each map (SMW-5, 6), w wide, see-through between
 * them. px NULL: only measured. */
#define SMW_MAPS_Y 72 /* the maps' view's top on the collection page: under the tabs and the totals' strip */
typedef struct { uint8_t translevel; int16_t x, y, r; } SmwNode; /* a level drawn on the maps: its tile's middle, its half width */
typedef struct {
	int h;              /* its height */
	int curTop, curH;   /* the panel of the map Mario is on (-1: none) */
	int marioX, marioY; /* where Mario stands (his 16 x 32's top left), -1 not shown */
	int marioK;         /* at k times its size (the panel's) */
	int rowTop[16], rowH[16], nRows; /* the panels, one a row: their tops and heights (a scroll rests on one) */
	int nNodes;            /* each level drawn: its translevel, its tile's middle, its half width */
	SmwNode node[SMW_TILES + 1];
} SmwMaps;
void smw_draw_maps(Smw* s, const SmwRow* rows, int n, const SmwState* st, const SmwLook* look, const uint8_t* vram, const uint8_t* wram,
                   int w, int viewH, uint32_t* px, SmwMaps* out); /* viewH: the maps' view, each world a page of it */

/* SMW-7: the arrow that says the maps scroll on, the game's own overworld scroll arrow: 16 x 16, down or up */
void smw_draw_arrow(const Smw* s, uint32_t* px16x16, bool down);

/* The level page (SMW-8) */
typedef struct {
	int w, h;
	int oy;                                 /* everything down by this */
	int stripX0, stripX1, stripY;           /* the progress strip's line */
	int mx, pw;                             /* the panels' left and width (the screen's length, a little in) */
	int meterW, meterCX, meterCY;           /* SMW-17: the run meter, in the Dragon Coins' panel: its width (0 none), its middle */
	int coins, coinX, coinStep;             /* the level's Dragon Coins (shown), the first's left, how far apart */
} SmwLevelLayout;
/* meterW: the run meter's width as shown, in the page's pixels (0: not shown;
 * SMW_METER_W drawn on the page itself) */
void smw_level_layout(int w, int h, int meterW, int coins, SmwLevelLayout* out);
void smw_draw_level(const Smw* s, const SmwLevelLayout* l, const SmwState* st, const SmwLook* look, const uint8_t* vram, const uint8_t* wram, uint32_t* px);
/* SMW-10: where smw_draw_player's picture stands on the strip now (before
 * lifting it by its lowest row); false: no strip */
/* SMW-11: the reserve item's 16 x 16 as the box has it (false: none) */
bool smw_item_pixels(const Smw* s, int reserve, uint32_t* px);
bool smw_strip_mario(const SmwLevelLayout* l, const SmwState* st, int* x, int* y);
/* a room's length (screens), direction, midway gate and goal tape (tiles along it, -1 none), from the ROM */
bool smw_room_info(const Smw* s, int room, int* screens, bool* vertical, int* midway, int* goal);
/* the room Mario is in (seen loading, else -1: then the level's first
 * room if the game's memory agrees, else none) into st */
void smw_set_room(const Smw* s, const uint8_t* wram, SmwState* st, int room);
/* SMW-20's Game's own in a level: the level's own background (layer 2)
 * as the game has it now, SMW_BG x SMW_BG, round and round; and where the
 * page's top left is on it, the page's middle on the game screen's */
#define SMW_BG 512
void smw_draw_background(const Smw* s, const uint8_t* vram, const uint8_t* wram, uint32_t* px);
void smw_background_place(const uint8_t* wram, int w, int h, int* u, int* v);
/* SMW-10: Mario as the game draws him now, with his cape and Yoshi when he
 * rides, from the game's sprite list: SMW_PLAYER x SMW_PLAYER, Mario's
 * middle at its 32; the lowest row drawn, or -1 */
#define SMW_PLAYER 64
int smw_draw_player(const Smw* s, const uint8_t* vram, const uint8_t* wram, uint32_t* px);
/* Mario as the game draws him now, turned as he faces: 16 x 32 */
void smw_draw_mario(const Smw* s, const uint8_t* vram, const uint8_t* wram, uint32_t* px16x32);

#endif
