/* Super Mario World's collection page (docs/games/super-mario-world.md):
 * the levels, their names, exits and order from the ROM, their records
 * from the game's memory, and the page drawn from the game's own tiles.
 * tools/smw_records.py is the reference this follows, table for table.
 * Nothing is a hand-written list of the game's levels, and every ROM
 * address is here at the top, so a later hack's tables can be pointed at
 * (the rules' "For hacks later"). */
#include "smw.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* the USA ROM: "Super Mario World (USA)", CRC32 of the ROM as played */
#define SMW_CODE "B19ED489"

/* ---- where the game keeps it (SMWDisX's names) */
#define L1_TILES 0x0CF7DF     /* OWL1TileData: 2 x $400 layer 1 tiles */
#define EVENTS 0x05D608       /* translevel -> its normal exit's event */
#define N_EVENTS 0x5D
#define LEVEL_NAMES 0x04A0FC  /* 2 bytes a translevel: three picks */
#define NAME_STRINGS 0x049AC5
static const uint32_t NAME_PARTS[3] = { 0x049C91, 0x049CCF, 0x049CED };
#define SUBMAP_VIEWS 0x049A0C /* the six submaps' layer 1 scroll (x, y) */
#define LAYER1_PTRS 0x05E000  /* 3 bytes a room */
#define SPRITE_PTRS 0x05EC00  /* 2 bytes a room, bank 7 */
#define SEC_EXIT_LOW 0x05F800 /* a secondary exit's room, low byte */
#define VERTICAL_TABLE 0x058417 /* by level mode: bit 0 vertical */
#define WALK_FROM 0x049964    /* 14 x (y, x, map): the maps' edges */
#define WALK_TO 0x0499AA
#define WARP_FROM_X 0x048431  /* 27 pipes and stars */
#define WARP_FROM_Y 0x048467
#define WARP_TO_X 0x04849D
#define WARP_TO_Y 0x0484D3
#define EVENT_PATHS 0x04E359  /* per event: its first path piece (the next event's first ends them) */
#define PATH_PIECES 0x04DD8D  /* 4 bytes a piece: its graphics' place, where on layer 2's tilemap */
#define OPENED_EVENT 0x04E8E4 /* 44 tiles an event changes outright (a level opened: Iggy's castle, Donut Plains 1) */
#define OPENED_KIND 0x04E910  /* bit 0: a path piece, else a layer 1 tile */
#define OPENED_TILE 0x04E93C  /* the layer 1 tile's index */
#define HARD_PATHS 0x049078   /* 5 pairs of translevels walked without path tiles */
#define BORDER_STRIPE 0x04A400 /* OWBorderStripe */
#define OW_L3_COLOURS 0x00B5EC /* the overworld's colours $08-$0F, then $18-$1F */
#define SPRITE_COLOURS 0x00B280 /* sprite palettes 0 to 5, colours 2 to 7 each */
#define TITLE_CURSOR_COLOURS 0x00B636 /* the title menu's cursor: its outline, its fill */
#define ITEM_BOX_TILES 0x008DFA /* the reserve box's item: its sprite tile (mushroom, flower, star, feather) */
#define ITEM_BOX_PROPS 0x008E02 /* and its palette bits */
#define GFX_LOW 0x00B992      /* the graphics files' addresses */
#define GFX_HIGH 0x00B9C4
#define GFX_BANK 0x00B9F6
#define GFX_SPRITES 0x01      /* the keyhole and the key */
#define GFX_ITEMS 0x00        /* the power-up star */
#define GFX_BLOCKS 0x14       /* the ! blocks, as the switch palace's message draws them */
#define TOTAL_EXITS 96
#define STATUS_COLOURS 0x00B170 /* StatusBarColors: four palettes of four, as the status bar has them */
#define MAP16_COMMON 0x0D8000   /* Map16Common: a level's tiles $00-$FF, 8 bytes each: top left, bottom left, top right, bottom right */
#define OW_MAP16 0x05D000       /* OWL1CharData: the overworld's layer 1 tiles, the same way */
#define POSTS 0x0DB212          /* the posts object's tiles: top, middle, bottom (each left, -, right), then the other kind's */
#define FLASHING_COLOURS 0x00B60C /* FlashingColors: colour $64 as the game sets it each frame, by its frame counter */
#define GFX_L3 0x28             /* layer 3's graphics files, 28 to 2B */
#define RAM_BACK_AREA 0x0701
#define RAM_OW_MAP16 0xC800     /* on the overworld: the map's layer 1 tiles (Map16TilesLow) */
#define VRAM_L2_MAP 0x6000      /* layer 2's tilemap, 64 x 64 */
#define BG_ROWS 432             /* a level's background: 27 rows of 16 pixels */
/* the status bar's own tiles */
#define S_BOX_CORNER 0x3A
#define S_BOX_EDGE 0x3B
#define S_BOX_SIDE 0x4A
#define S_MARIO 0x30            /* five tiles */
#define S_LUIGI 0x40            /* LuigiNameTiles: five */
#define S_TIME 0x3D             /* three */
#define S_COIN 0x2E
#define S_TIMES 0x26
#define S_STAR 0x64
#define S_ARROW 0x12E           /* the title menu's triangle (SMW-17) */
#define S_P 0x16F               /* the boxed P of 1P / 2P */
enum { SP_RED, SP_LIGHT, SP_BOX, SP_YELLOW }; /* StatusBarColors' palettes: MARIO's, the P's, the box's and the words', TIME's */
#define M16_COIN 0x2D           /* a Dragon Coin's top; $2E under it */
#define M16_MIDWAY_POST 0x35    /* the midway gate's left post with a bit of tape */
#define M16_MIDWAY_TAPE 0x38
#define M16_DOOR_TOP 0x1F       /* ExtObjDoorTilesTop: the door's top; $20 under it */
#define BOSS_DOOR 0x0DC318      /* DATA_0DC318: the boss door's six Map16 tiles, two a row */
#define TILESET_MAP16 0x058000  /* TilesetMAP16Loc: each tileset's Map16 $73 to $FF (bank $0D) */
#define SPRITE_166E 0x07F3FE    /* Sprite166EVals: each sprite's page and palette */
#define SPR_TILEMAP 0x019B83    /* SprTilemap */
#define SPR_TILEMAP_OFFSET 0x019C7F
#define MAX_(a, b) ((a) > (b) ? (a) : (b))
#define MIN_(a, b) ((a) < (b) ? (a) : (b))

/* ---- the regions (SMW-5): the game's nine worlds as players know them,
 * each level's (the owner, Dec 2, 2026). The ROM names none of them: this
 * is the USA game's own table, with USA_PATHS below the two hand-written
 * lists of its levels (a ROM hack would need its own; without one its
 * panels go by map, a level not in USA_PATHS after the rest on one row). */
static const char* const REGION_NAMES[SMW_REGIONS] = {
	"WORLD 1 YOSHI'S ISLAND", "WORLD 2 DONUT PLAINS", "WORLD 3 VANILLA DOME", "WORLD 4 TWIN BRIDGES",
	"WORLD 5 FOREST OF ILLUSION", "WORLD 6 CHOCOLATE ISLAND", "WORLD 7 VALLEY OF BOWSER", "STAR WORLD", "SPECIAL ZONE",
};
static const struct { uint8_t translevel, region; } USA_REGIONS[] = {
	{ 0x01, 2 }, { 0x02, 2 }, { 0x04, 1 }, { 0x05, 1 }, { 0x06, 1 }, { 0x07, 1 }, { 0x08, 1 }, { 0x09, 1 },
	{ 0x0A, 1 }, { 0x0B, 2 }, { 0x0C, 3 }, { 0x0D, 3 }, { 0x0E, 3 }, { 0x0F, 3 }, { 0x10, 3 }, { 0x11, 3 },
	{ 0x13, 1 }, { 0x14, 0 }, { 0x15, 1 }, { 0x18, 5 }, { 0x1A, 5 }, { 0x1B, 5 }, { 0x1C, 5 }, { 0x1D, 5 },
	{ 0x1F, 4 }, { 0x20, 4 }, { 0x21, 5 }, { 0x22, 5 }, { 0x23, 5 }, { 0x24, 5 }, { 0x25, 0 }, { 0x26, 0 },
	{ 0x27, 0 }, { 0x29, 0 }, { 0x2A, 0 }, { 0x2B, 2 }, { 0x2D, 2 }, { 0x2E, 2 }, { 0x2F, 1 }, { 0x33, 6 },
	{ 0x34, 6 }, { 0x35, 6 }, { 0x37, 6 }, { 0x38, 6 }, { 0x39, 6 }, { 0x3A, 6 }, { 0x3B, 5 }, { 0x3C, 2 },
	{ 0x3D, 2 }, { 0x3E, 2 }, { 0x3F, 2 }, { 0x40, 2 }, { 0x41, 4 }, { 0x42, 4 }, { 0x43, 4 }, { 0x44, 4 },
	{ 0x45, 4 }, { 0x46, 4 }, { 0x47, 4 }, { 0x49, 8 }, { 0x4A, 8 }, { 0x4B, 8 }, { 0x4C, 8 }, { 0x4E, 8 },
	{ 0x4F, 8 }, { 0x50, 8 }, { 0x51, 8 }, { 0x54, 7 }, { 0x56, 7 }, { 0x58, 7 }, { 0x59, 7 }, { 0x5A, 7 },
	/* (the places: USA_PLACES) */
	{ 0x28, 0 }, { 0x03, 1 }, { 0x16, 1 }, { 0x2C, 2 }, { 0x12, 3 }, { 0x1E, 4 }, { 0x30, 6 },
	{ 0x5B, 7 }, { 0x53, 7 }, { 0x52, 7 }, { 0x57, 7 }, { 0x5C, 7 },
};
/* SMW-5: each world's levels as its paths run, from the game's exits as
 * Mario Wiki and Thonky's 96-exit list give them (checked against the
 * ROM's own event paths, exits_order, where that walk can follow them):
 * row 0 the main path, rows above and below its branches, each starting
 * under the level whose exit opens it (`from`); `join`, where a branch's
 * exit leads back to the main path (a shortcut). Loops back to a level
 * already open (Forest Ghost House's secret, Forest of Illusion 4's
 * normal exit) aren't drawn. The USA game's, as USA_REGIONS. */
static const struct { uint8_t tl; int8_t row, col; uint8_t from, join; } USA_PATHS[] __attribute__((unused)) = { /* (the exits tree: check-games smwpaths; the panels now follow the maps) */
	/* World 1: Yoshi's Island 2 to Iggy's Castle; Yoshi's Island 1 to the Yellow Switch Palace (both from Yoshi's House) */
	{ 0x2A, 0, 0, 0, 0 }, { 0x27, 0, 1, 0x2A, 0 }, { 0x26, 0, 2, 0x27, 0 }, { 0x25, 0, 3, 0x26, 0 },
	{ 0x29, -1, 0, 0, 0 }, { 0x14, -1, 1, 0x29, 0 },
	/* World 2: Donut Plains 1 to Morton's Castle; the Green Switch Palace off 2; Donut Secret 1, the Secret House, Secret 2 off 1 */
	{ 0x15, 0, 0, 0, 0 }, { 0x09, 0, 1, 0x15, 0 }, { 0x04, 0, 2, 0x09, 0 }, { 0x05, 0, 3, 0x04, 0 }, { 0x06, 0, 4, 0x05, 0 }, { 0x07, 0, 5, 0x06, 0 },
	{ 0x08, -1, 2, 0x09, 0 },
	{ 0x0A, 1, 1, 0x15, 0 }, { 0x13, 1, 2, 0x0A, 0 }, { 0x2F, 1, 3, 0x13, 0 },
	/* World 3: Vanilla Dome 1 to Lemmy's Castle; the Red Switch Palace off 2; Vanilla Secret 1 to the Fortress off 1 (on to Butter Bridge 1) */
	{ 0x3E, 0, 0, 0, 0 }, { 0x3C, 0, 1, 0x3E, 0 }, { 0x2B, 0, 2, 0x3C, 0 }, { 0x2E, 0, 3, 0x2B, 0 }, { 0x3D, 0, 4, 0x2E, 0 }, { 0x40, 0, 5, 0x3D, 0 },
	{ 0x3F, -1, 2, 0x3C, 0 },
	{ 0x2D, 1, 1, 0x3E, 0 }, { 0x01, 1, 2, 0x2D, 0 }, { 0x02, 1, 3, 0x01, 0 }, { 0x0B, 1, 4, 0x02, 0 },
	/* World 4: Cheese Bridge to Ludwig's Castle; Soda Lake off Cheese Bridge; Butter Bridge 1 and 2 (from the Vanilla Fortress) to the castle */
	{ 0x0F, 0, 0, 0, 0 }, { 0x10, 0, 1, 0x0F, 0 }, { 0x0E, 0, 2, 0x10, 0 },
	{ 0x11, -1, 1, 0x0F, 0 },
	{ 0x0C, 1, 0, 0, 0 }, { 0x0D, 1, 1, 0x0C, 0x0E },
	/* World 5: Forest of Illusion 1 to Roy's Castle; the Blue Switch Palace off 2; the Ghost House, 4, the Secret Area and the Fortress off 1 */
	{ 0x42, 0, 0, 0, 0 }, { 0x44, 0, 1, 0x42, 0 }, { 0x47, 0, 2, 0x44, 0x41 }, { 0x20, 0, 3, 0x47, 0 },
	{ 0x45, -1, 2, 0x44, 0 },
	{ 0x41, 1, 1, 0x42, 0 }, { 0x43, 1, 2, 0x41, 0x44 }, { 0x46, 1, 3, 0x43, 0 }, { 0x1F, 1, 4, 0x46, 0 },
	/* World 6: Chocolate Island 1 to the Sunken Ghost Ship; the Chocolate Secret off 2, a shortcut to Wendy's Castle */
	{ 0x22, 0, 0, 0, 0 }, { 0x21, 0, 1, 0x22, 0 }, { 0x24, 0, 2, 0x21, 0 }, { 0x23, 0, 3, 0x24, 0 }, { 0x1B, 0, 4, 0x23, 0 },
	{ 0x1D, 0, 5, 0x1B, 0 }, { 0x1C, 0, 6, 0x1D, 0 }, { 0x1A, 0, 7, 0x1C, 0 }, { 0x18, 0, 8, 0x1A, 0 },
	{ 0x3B, 1, 3, 0x24, 0x1A },
	/* World 7: Valley of Bowser 1 to Larry's Castle; the Valley Fortress off 2 */
	{ 0x3A, 0, 0, 0, 0 }, { 0x39, 0, 1, 0x3A, 0 }, { 0x38, 0, 2, 0x39, 0 }, { 0x37, 0, 3, 0x38, 0 }, { 0x33, 0, 4, 0x37, 0 }, { 0x34, 0, 5, 0x33, 0 },
	{ 0x35, -1, 2, 0x39, 0 },
	/* Star World 1 to 5 (each by the last one's secret exit) */
	{ 0x58, 0, 0, 0, 0 }, { 0x54, 0, 1, 0x58, 0 }, { 0x56, 0, 2, 0x54, 0 }, { 0x59, 0, 3, 0x56, 0 }, { 0x5A, 0, 4, 0x59, 0 },
	/* the Special Zone, Gnarly to Funky */
	{ 0x4E, 0, 0, 0, 0 }, { 0x4F, 0, 1, 0x4E, 0 }, { 0x50, 0, 2, 0x4F, 0 }, { 0x51, 0, 3, 0x50, 0 },
	{ 0x4C, 0, 4, 0x51, 0 }, { 0x4B, 0, 5, 0x4C, 0 }, { 0x4A, 0, 6, 0x4B, 0 }, { 0x49, 0, 7, 0x4A, 0 },
};
/* The exits that open the levels the ROM's exits walk gets wrong
 * (check-games' smwpaths lists them): Butter Bridge 2 (not reached),
 * Forest of Illusion 4 (the Forest Ghost House's normal exit, not Forest of
 * Illusion 2's), the Star Road's worlds (by its warps: Star World 1 from
 * the Donut Secret House's secret exit, each Star World by the last's secret
 * exit, the Special Zone from Star World 5's, then each level's normal) */
static const struct { uint8_t tl, from, secret; } USA_OPENED[] = {
	{ 0x0D, 0x0C, 0 }, { 0x43, 0x41, 0 },
	{ 0x58, 0x13, 1 }, { 0x54, 0x58, 1 }, { 0x56, 0x54, 1 }, { 0x59, 0x56, 1 }, { 0x5A, 0x59, 1 },
	{ 0x4E, 0x5A, 1 }, { 0x4F, 0x4E, 0 }, { 0x50, 0x4F, 0 }, { 0x51, 0x50, 0 }, { 0x4C, 0x51, 0 },
	{ 0x4B, 0x4C, 0 }, { 0x4A, 0x4B, 0 }, { 0x49, 0x4A, 0 },
};
/* a level's region; where none is known, its map's (100 + map: no name) */
/* SMW-5: the places on the maps that aren't levels, shown as they are
 * found: Yoshi's House; the Top Secret Area; the Star Road's entrances, one
 * in each of five worlds (by the Donut Secret House, Vanilla Secret 1, Soda
 * Lake, the Forest Fortress, Valley of Bowser 4), and the stars on Star
 * World's map they lead to (the game's warps: $16 to $5B, $2C to $53, $12
 * to $52, $1E to $57, $30 to $5C). Their worlds are in USA_REGIONS. */
static const uint8_t USA_PLACES[] = { 0x28, 0x03, 0x16, 0x2C, 0x12, 0x1E, 0x30, 0x5B, 0x53, 0x52, 0x57, 0x5C };
/* (places the game's coarse path pieces show too soon, shown only once a
 * level's normal exit is found: Soda Lake's star, $12, drawn on the main
 * map from Morton's castle on; the Top Secret Area, $03, whose tile the
 * piece of the Donut Ghost House's other exit (to Donut Plains 3) covers:
 * after the Ghost House's normal exit, which is the Top Secret Area's way
 * in the game's own data) */
static const struct { uint8_t tl, after; } USA_PLACE_AFTER[] = { { 0x12, 0x11 }, { 0x03, 0x04 } };
/* SMW-4: a level whose two exits the game has the other way round from
 * how they're played: the Donut Ghost House's way to Donut Plains 3 is its
 * secret exit in the game's data (the Top Secret Area's the normal one);
 * its marks follow the play, the star for Donut Plains 3 (the owner, Dec 3,
 * 2026) */
static bool swapped(const SmwLevel* l) {
	return l->translevel == 0x04 && l->secret;
}
static int region_of(const SmwLevel* l) {
	for (size_t i = 0; i < sizeof USA_REGIONS / sizeof *USA_REGIONS; ++i)
		if (USA_REGIONS[i].translevel == l->translevel) return USA_REGIONS[i].region;
	static const int BY_MAP[7] = { 1, 0, 2, 4, 6, 8, 7 }; /* (Yoshi's House, the Top Secret Area: where Mario may stand) */
	return l->map < 7 ? BY_MAP[l->map] : 100 + l->map;
}

/* ---- the game's memory */
#define RAM_MODE 0x0100
#define RAM_FILE 0x010A
#define RAM_PLAYER 0x0DB3
#define RAM_LIVES_SAVED 0x0DB4  /* a byte a player, as on the overworld */
#define RAM_LIVES 0x0DBE
#define RAM_TRANSLEVEL 0x13BF
#define RAM_RESERVE 0x0DC2
#define RAM_PAUSED 0x13D4
#define RAM_MESSAGE 0x1426
#define RAM_LEVELS 0x1EA2       /* + translevel: 80 beaten, 40 midway */
#define RAM_EVENTS 0x1F02
#define RAM_SUBMAP 0x1F11       /* a byte a player */
#define RAM_OW_TILE_X 0x1F1F    /* 4 bytes a player: x, y in tiles */
#define RAM_SWITCHES 0x1F27
#define RAM_EXITS 0x1F2E
#define RAM_OW_TRANSLEVELS 0xD000
#define RAM_PALETTE 0x0703
#define RAM_COINS 0x0DBF
#define RAM_SCORE 0x0F34        /* 3 bytes a player, shown x 10 */
#define RAM_BONUS 0x0F48        /* a byte a player */
#define RAM_TIME 0x0F31         /* three digits */
#define RAM_DRAGON 0x1422       /* the status bar's count this visit */
#define RAM_RUN 0x13E4          /* the run meter */
#define RAM_MIDWAY 0x13CE
#define RAM_IRQ_MODE 0x0D9B      /* IRQNMICommand: bit 7 a Mode 7 boss room */
#define RAM_DRAGON_ALL 0x1F2F   /* all five of a level's taken: a bit a translevel (not saved) */
#define RAM_PLAYER_COLOURS 0x0D82 /* where in bank 0 the player's ten colours are */

/* layer 3 tiles (the border's stripe and the font) */
#define T_PLAIN 0xFE
#define T_FRAME_CORNER 0x92
#define T_FRAME_EDGE 0x93
#define T_FRAME_SIDE 0x94
#define T_SHADOW_END 0xD4
#define T_SHADOW_BOTTOM 0xD5
#define T_SHADOW_SIDE 0xD6
#define T_TIMES 0x8F
#define T_DIGIT 0x122  /* 0 to 9, the font's page */
#define T_LETTER 0x100 /* A to Z, the font's page */
#define T_SPACE 0x11F
#define T_CURSOR 0x12E /* the title menu's triangle */
#define T_STAR_L 0x87  /* the file select's star at 96 exits */
#define T_STAR_R 0x88

typedef struct {
	int screens;
	bool vertical, secondary, ends;
	int nExits;
	uint8_t exits[32];
	int coins;          /* Dragon Coins (extended object $41) */
	uint32_t coinSig;   /* where they are (a room that's a copy of another: the same) */
	int midway, goal;   /* the midway gate ($46) and the goal tape (sprite $7B), tiles along the room; -1 none */
	int keyhole, sphere; /* the keyhole (sprite $0E), the goal sphere ($4A); -1 none */
	int swAt, swColour; /* a switch palace's switch ($8A to $8D: green, yellow, blue, red) */
	int nDoors;
	int16_t door[SMW_DOORS]; /* doors ($47 to $49), the boss door ($90: + SMW_BOSS_DOOR) */
} Room;

struct Smw {
	uint8_t* rom;
	size_t size;
	SmwLevel levels[SMW_TILES];
	int n;
	int byOrder[SMW_TILES], nListable; /* levels with an exit, in the list's order */
	uint16_t where[256];  /* a translevel's tile index on the overworld */
	/* art */
	bool art;
	uint8_t l3[512][64];      /* layer 3's tiles (graphics files 28 to 2B), 0 to 3 */
	uint32_t l3col[8][4];     /* the overworld's layer 3 palettes */
	uint32_t backdrop;
	uint32_t inner;           /* the inside of the frame: the pattern's beige, a little brighter */
	uint8_t spr[128][64], blk[128][64]; /* graphics files 01 and 14, 0 to 7 */
	uint8_t items[128][64];   /* graphics file 00 */
	uint32_t sprcol[6][8];    /* sprite palettes 0 to 5 */
	uint32_t sbcol[4][4];     /* the status bar's palettes (colour 0: see-through) */
	uint32_t sea[16 * 16];    /* the overworld's open sea, as the game showed it (SMW-20) */
	bool haveSea;
	int seaWait;    /* frames before the sea is looked for again (none found: a finished game's autumn map once had none) */
	uint32_t tileSeen[SMW_TILES][16 * 32]; /* each level's overworld tiles (and the one above) as last seen on its own map */
	bool tileOk[SMW_TILES];
	uint16_t stripe[32 * 32]; /* the border as the game lays it out (0: nothing) */
	uint64_t rev[0x800][2];   /* each overworld tile: the events whose path pieces reveal it (exits_order) */
};

/* ---- ROM access (LoROM) */
static size_t off(uint32_t a) {
	return (size_t) ((a >> 16) & 0x7F) * 0x8000 + (a & 0x7FFF);
}
static uint8_t rb(const Smw* s, uint32_t a) {
	size_t o = off(a);
	return o < s->size ? s->rom[o] : 0xFF;
}
static uint16_t rw(const Smw* s, uint32_t a) {
	return (uint16_t) (rb(s, a) | rb(s, a + 1) << 8);
}
static uint32_t colour(uint16_t c) {
	uint32_t r = c & 31, g = (c >> 5) & 31, b = (c >> 10) & 31;
	r = r << 3 | r >> 2, g = g << 3 | g >> 2, b = b << 3 | b >> 2;
	return 0xFF000000u | b << 16 | g << 8 | r;
}

bool smw_is(const char* gameCode) {
	return gameCode && !strcmp(gameCode, SMW_CODE);
}

/* ---- the levels */

static int tile_index(int half, int x, int y) {
	return half * 0x400 + (x & 15) + ((y & 15) << 4) + ((x >> 4) << 8) + ((y >> 4) << 9);
}

static int name_tiles(const Smw* s, int translevel, uint8_t* out) {
	uint16_t v = rw(s, LEVEL_NAMES + (uint32_t) translevel * 2);
	int picks[3] = { (v >> 8) & 0x1F, (v >> 4) & 0x0F, v & 0x0F };
	int n = 0;
	for (int p = 0; p < 3; ++p) {
		uint32_t o = rw(s, NAME_PARTS[p] + (uint32_t) picks[p] * 2);
		for (int guard = 0; guard < 32; ++guard, ++o) {
			uint8_t c = rb(s, NAME_STRINGS + o);
			if (n < SMW_NAME) out[n++] = c & 0x7F;
			if (c & 0x80) break;
		}
	}
	while (n && out[n - 1] == 0x1F) --n;
	return n;
}

/* which map a tile of the submaps' half is on: the submap whose view (the
 * layer 1 scroll the game sets for it) has the tile nearest its middle */
static int submap_of(const Smw* s, int x, int y) {
	int best = 1, bestD = -1;
	for (int n = 0; n < 6; ++n) {
		int vx = (int16_t) rw(s, SUBMAP_VIEWS + (uint32_t) n * 4), vy = (int16_t) rw(s, SUBMAP_VIEWS + (uint32_t) n * 4 + 2);
		int d = abs(x * 16 + 8 - (vx + 128)) + abs(y * 16 + 8 - (vy + 112));
		if (bestD < 0 || d < bestD) best = n + 1, bestD = d;
	}
	return best;
}

/* one room: where it leads, and whether something in it ends a level (a
 * goal tape, a keyhole, a goal sphere, a Koopaling, Reznor, a switch
 * palace's switch) */
static void parse_room(const Smw* s, int room, Room* r) {
	memset(r, 0, sizeof *r);
	r->midway = r->goal = r->keyhole = r->sphere = r->swAt = -1;
	uint32_t ptr = rb(s, LAYER1_PTRS + (uint32_t) room * 3) | (uint32_t) rb(s, LAYER1_PTRS + (uint32_t) room * 3 + 1) << 8 |
	               (uint32_t) rb(s, LAYER1_PTRS + (uint32_t) room * 3 + 2) << 16;
	r->screens = (rb(s, ptr) & 0x1F) + 1;
	r->vertical = rb(s, VERTICAL_TABLE + (rb(s, ptr + 1) & 0x1F)) & 1;
	uint32_t a = ptr + 5;
	int screen = 0;
	for (int guard = 0; guard < 4096 && rb(s, a) != 0xFF; ++guard) {
		uint8_t b1 = rb(s, a), b2 = rb(s, a + 1), b3 = rb(s, a + 2);
		a += 3;
		int obj = (b1 & 0x60) >> 1 | b2 >> 4;
		if (b1 & 0x80) ++screen;
		if (obj) continue;
		if (b3 == 0) { /* a screen exit: a fourth byte, the room (or secondary exit) */
			if (r->nExits < 32) r->exits[r->nExits++] = rb(s, a);
			r->secondary = b2 & 0x02;
			++a;
			continue;
		}
		if (b3 == 1) { /* a screen jump */
			screen = b1 & 0x1F;
			continue;
		}
		int along = screen * 16 + (b2 & 0x0F); /* (x in a horizontal room, y in a vertical one) */
		if (b3 >= 0x8A && b3 <= 0x8D) {
			r->ends = true;
			if (r->swAt < 0) r->swAt = along, r->swColour = b3 - 0x8A;
		} else if (b3 == 0x41) {
			++r->coins;
			r->coinSig = (r->coinSig ^ (uint32_t) (along << 5 | (b1 & 0x1F))) * 16777619u;
		} else if (((b3 >= 0x47 && b3 <= 0x49) || b3 == 0x90) && r->nDoors < SMW_DOORS && !r->vertical) {
			/* (the ghost house exit, $49, is six tiles wide: its door in the middle) */
			r->door[r->nDoors++] = (int16_t) (b3 == 0x90 ? along | SMW_BOSS_DOOR : b3 == 0x49 ? along + 2 : along);
		}
		else if (b3 == 0x46 && r->midway < 0) r->midway = along;
	}
	uint32_t sp = 0x070000u | rw(s, SPRITE_PTRS + (uint32_t) room * 2);
	++sp;
	for (int guard = 0; guard < 512 && rb(s, sp) != 0xFF; ++guard, sp += 3) {
		uint8_t b1 = rb(s, sp), b2 = rb(s, sp + 1), num = rb(s, sp + 2);
		if (num == 0x7B || num == 0x0E || num == 0x4A || num == 0x29 || num == 0xA9) r->ends = true;
		int scr = (b2 & 0x0F) | (b1 & 0x02 ? 0x10 : 0);
		int along = r->vertical ? scr * 16 + (b1 >> 4) : scr * 16 + (b2 >> 4);
		if (num == 0x7B && !((b1 >> 2) & 3) && r->goal < 0) r->goal = along;
		if (num == 0x0E && r->keyhole < 0) r->keyhole = along;
		if (num == 0x4A && r->sphere < 0) r->sphere = along;
	}
}

bool smw_room_info(const Smw* s, int room, int* screens, bool* vertical, int* midway, int* goal) {
	if (room < 0 || room > 0x1FF) return false;
	Room r;
	parse_room(s, room, &r);
	*screens = r.screens, *vertical = r.vertical, *midway = r.midway, *goal = r.goal;
	return true;
}

static const SmwLevel* by_translevel(const Smw* s, int tl);

void smw_set_room(const Smw* s, const uint8_t* wram, SmwState* st, int room) {
	st->room = -1, st->midway = st->goal = st->keyhole = st->sphere = st->swAt = -1, st->nDoors = 0;
	const SmwLevel* l = by_translevel(s, st->translevel);
	int screens, mid, goal;
	bool vertical;
	bool ramVertical = wram[0x5B] & 1;
	int ramScreens = ramVertical ? wram[0x5F] : wram[0x5D];
	/* the room seen loading, if it's the length and way the game says (a
	 * state from elsewhere can leave one that isn't); else the level's
	 * first room, on the same condition; else none (Philosophy 4) */
	for (int pass = 0; pass < 2; ++pass) {
		int r = pass ? (l ? l->room : -1) : room;
		if (r < 0 || !smw_room_info(s, r, &screens, &vertical, &mid, &goal) || vertical != ramVertical || screens != ramScreens) continue;
		st->room = r, st->screens = screens, st->vertical = vertical, st->midway = mid, st->goal = goal;
		Room rm;
		parse_room(s, r, &rm);
		if (!vertical) { /* (the strip's places: x along a horizontal room) */
			st->keyhole = rm.keyhole, st->sphere = rm.sphere, st->swAt = rm.swAt, st->swColour = rm.swColour;
			st->nDoors = rm.nDoors;
			memcpy(st->door, rm.door, sizeof st->door);
		}
		return;
	}
}

/* the rooms a level reaches: whether something in them ends it, and its
 * Dragon Coins */
static bool level_walk(const Smw* s, int first, int* coins) {
	int todo[64], nTodo = 0, seen[64], nSeen = 0;
	/* (a room that's a copy of one counted, with its coins in the same
	 * places: the Ghost Houses' rooms that come round again, Chocolate Island
	 * 1's and Gnarly's other versions of a room: counted once) */
	struct { int screens, coins; uint32_t sig; } counted[64];
	int nCounted = 0;
	bool ends = false;
	*coins = 0;
	todo[nTodo++] = first;
	for (int i = 0; i < nTodo; ++i) {
		int n = todo[i];
		if (n == 0 || n == 0x100) continue; /* the bonus game's room */
		bool was = false;
		for (int k = 0; k < nSeen; ++k) was |= seen[k] == n;
		if (was || nSeen >= 64) continue;
		seen[nSeen++] = n;
		Room r;
		parse_room(s, n, &r);
		ends |= r.ends;
		bool copy = false;
		for (int k = 0; k < nCounted && !copy; ++k)
			copy = counted[k].screens == r.screens && counted[k].coins == r.coins && counted[k].sig == r.coinSig;
		if (r.coins && !copy && nCounted < 64) counted[nCounted++].screens = r.screens, counted[nCounted - 1].coins = r.coins, counted[nCounted - 1].sig = r.coinSig;
		if (!copy) *coins += r.coins;
		for (int e = 0; e < r.nExits && nTodo < 64; ++e) {
			int dest = r.exits[e];
			if (r.secondary) dest = rb(s, SEC_EXIT_LOW + (uint32_t) (dest | (first & 0x100)));
			todo[nTodo++] = dest | (first & 0x100);
		}
	}
	return ends;
}

/* ---- the list's order (SMW-5): along the overworld's own paths. A cost
 * is stars x 65536 + steps: a Star Road warp is the last way anywhere. */
enum { K_PATH = 1, K_WALK = 2, K_PIPE = 4, K_STAR = 8 };
#define FAR 0x7FFFFFFF
typedef struct { uint16_t a, b; uint8_t kind, both, steps; } Link;
typedef struct {
	const uint8_t* tiles;
	Link links[64];
	int nLinks;
} Graph;

static bool node(const Graph* g, int i) {
	return g->tiles[i] > 0 && g->tiles[i] < 0x87;
}
/* the path tile nearest a place (the tables' places are a tile or two off) */
static int near_node(const Graph* g, int half, int x, int y) {
	int best = -1, bestD = 0;
	for (int dy = -2; dy <= 2; ++dy) {
		for (int dx = -2; dx <= 2; ++dx) {
			int X = x + dx, Y = y + dy;
			if (X < 0 || X > 31 || Y < 0 || Y > 31 || !node(g, tile_index(half, X, Y))) continue;
			int d = abs(dx) + abs(dy);
			if (best < 0 || d < bestD) best = tile_index(half, X, Y), bestD = d;
		}
	}
	return best;
}
static void add_link(Graph* g, int a, int b, int kind, bool both, int steps) {
	if (a < 0 || b < 0 || g->nLinks >= 64) return;
	g->links[g->nLinks++] = (Link) { (uint16_t) a, (uint16_t) b, (uint8_t) kind, both, (uint8_t) steps };
}

static void graph_make(const Smw* s, Graph* g) {
	memset(g, 0, sizeof *g);
	g->tiles = s->rom + off(L1_TILES);
	for (int k = 0; k < 14; ++k) {
		uint32_t f = WALK_FROM + (uint32_t) k * 5, t = WALK_TO + (uint32_t) k * 5;
		add_link(g, near_node(g, rb(s, f + 4) ? 1 : 0, rw(s, f + 2) >> 4, rw(s, f) >> 4),
		         near_node(g, rb(s, t + 4) ? 1 : 0, rw(s, t + 2) >> 4, rw(s, t) >> 4), K_WALK, true, 1);
	}
	for (int k = 0; k < 27; ++k) {
		uint16_t sx = rw(s, WARP_FROM_X + (uint32_t) k * 2), sy = rw(s, WARP_FROM_Y + (uint32_t) k * 2);
		uint16_t dx = rw(s, WARP_TO_X + (uint32_t) k * 2), dy = rw(s, WARP_TO_Y + (uint32_t) k * 2);
		int a = near_node(g, sx >> 8 ? 1 : 0, sx & 0xFF, sy), b = near_node(g, dx >> 9 ? 1 : 0, (dx & 0x1FF) >> 4, dy >> 4);
		if (a < 0 || b < 0) continue;
		bool star = g->tiles[a] == 0x5A || g->tiles[a] == 0x5F || g->tiles[b] == 0x5A || g->tiles[b] == 0x5F;
		add_link(g, a, b, star ? K_STAR : K_PIPE, false, 1);
	}
	/* the hard-coded paths (Chocolate Island 3 to its fortress has no path
	 * tiles between them, even with every event done) */
	for (int k = 0; k < 10; k += 2) {
		uint8_t a = rb(s, HARD_PATHS + (uint32_t) k), b = rb(s, HARD_PATHS + (uint32_t) k + 1);
		if (s->where[a] != 0xFFFF && s->where[b] != 0xFFFF) add_link(g, s->where[a], s->where[b], K_PATH, true, 4);
	}
}

/* every tile's cost from start, by the kinds of way allowed */
static void distances(const Graph* g, int start, int kinds, int* dist) {
	static int heapC[8192], heapN[8192]; /* (one thread: the game's) */
	int n = 0;
	for (int i = 0; i < 0x800; ++i) dist[i] = FAR;
#define PUSH(c, v) do { \
		if (n < 8192) { \
			int k_ = n++; \
			while (k_ > 0 && heapC[(k_ - 1) / 2] > (c)) heapC[k_] = heapC[(k_ - 1) / 2], heapN[k_] = heapN[(k_ - 1) / 2], k_ = (k_ - 1) / 2; \
			heapC[k_] = (c), heapN[k_] = (v); \
		} \
	} while (0)
	PUSH(0, start);
	while (n) {
		int c = heapC[0], v = heapN[0];
		--n;
		int lc = heapC[n], lv = heapN[n], k = 0;
		for (;;) {
			int ch = k * 2 + 1;
			if (ch >= n) break;
			if (ch + 1 < n && heapC[ch + 1] < heapC[ch]) ++ch;
			if (heapC[ch] >= lc) break;
			heapC[k] = heapC[ch], heapN[k] = heapN[ch], k = ch;
		}
		heapC[k] = lc, heapN[k] = lv;
		if (dist[v] != FAR) continue;
		dist[v] = c;
		if (kinds & K_PATH) {
			int half = v >> 10, l = v & 0x3FF, q = l >> 8;
			int x = (l & 15) + 16 * (q & 1), y = ((l >> 4) & 15) + 16 * (q >> 1);
			static const int DX[4] = { 1, -1, 0, 0 }, DY[4] = { 0, 0, 1, -1 };
			for (int d = 0; d < 4; ++d) {
				int X = x + DX[d], Y = y + DY[d];
				if (X < 0 || X > 31 || Y < 0 || Y > 31) continue;
				int j = tile_index(half, X, Y);
				if (node(g, j) && dist[j] == FAR) PUSH(c + 1, j);
			}
		}
		for (int i = 0; i < g->nLinks; ++i) {
			const Link* L = &g->links[i];
			if (!(L->kind & kinds)) continue;
			int add = (L->kind == K_STAR ? 65536 : 0) + L->steps;
			if (L->a == v && dist[L->b] == FAR) PUSH(c + add, L->b);
			if (L->both && L->b == v && dist[L->a] == FAR) PUSH(c + add, L->a);
		}
	}
#undef PUSH
}

/* a < b by (cost, y, x) */
static bool before(int ca, const SmwLevel* a, int cb, const SmwLevel* b) {
	if (ca != cb) return ca < cb;
	if (a->y != b->y) return a->y < b->y;
	return a->x < b->x;
}

/* Maps come as the paths from Yoshi's House reach them, not counting a
 * pocket (a level joined to no other on its map by plain paths). On a
 * map, the list starts at the nearest level that isn't a pocket and
 * always goes on to the nearest level not yet listed, along the paths
 * without stars; ties go by the distance from Yoshi's House, then by
 * place on the map. */
static void exits_order(Smw* s, const Graph* g);
static void set_order(Smw* s) {
	Graph g;
	graph_make(s, &g);
	static int home[0x800], d[0x800];
	int homeTile = -1;
	for (int i = 0; i < s->n; ++i) {
		s->levels[i].order = -1;
		if (s->levels[i].event == 0) homeTile = s->where[s->levels[i].translevel];
	}
	if (homeTile < 0) homeTile = s->n ? s->where[s->levels[0].translevel] : 0;
	distances(&g, homeTile, K_PATH | K_WALK | K_PIPE | K_STAR, home);
#define HOME(i) home[s->where[s->levels[i].translevel]]
	int chains[7][SMW_TILES], nChain[7], mapOrder[7], nMaps = 0;
	for (int m = 0; m < 7; ++m) {
		int rows[SMW_TILES], nRows = 0;
		nChain[m] = 0;
		for (int i = 0; i < s->n; ++i) {
			if (s->levels[i].map == m && s->levels[i].hasExit) rows[nRows++] = i;
		}
		if (!nRows) continue;
		/* the levels that aren't pockets */
		bool mainPart[SMW_TILES] = { false }, done[SMW_TILES] = { false };
		bool anyMain = false;
		for (int a = 0; a < nRows; ++a) {
			if (done[a]) continue;
			distances(&g, s->where[s->levels[rows[a]].translevel], K_PATH, d);
			int members = 0;
			for (int b = a; b < nRows; ++b) members += !done[b] && d[s->where[s->levels[rows[b]].translevel]] != FAR;
			for (int b = a; b < nRows; ++b) {
				if (done[b] || d[s->where[s->levels[rows[b]].translevel]] == FAR) continue;
				done[b] = true;
				if (members > 1) mainPart[b] = anyMain = true;
			}
		}
		int first = -1;
		for (int a = 0; a < nRows; ++a) {
			if (anyMain && !mainPart[a]) continue;
			if (first < 0 || before(HOME(rows[a]), &s->levels[rows[a]], HOME(rows[first]), &s->levels[rows[first]])) first = a;
		}
		bool used[SMW_TILES] = { false };
		used[first] = true;
		chains[m][nChain[m]++] = rows[first];
		while (nChain[m] < nRows) {
			distances(&g, s->where[s->levels[chains[m][nChain[m] - 1]].translevel], K_PATH | K_WALK | K_PIPE, d);
			int best = -1;
			for (int a = 0; a < nRows; ++a) {
				if (used[a]) continue;
				if (best < 0) {
					best = a;
					continue;
				}
				int ca = d[s->where[s->levels[rows[a]].translevel]], cb = d[s->where[s->levels[rows[best]].translevel]];
				if (ca != cb ? ca < cb : before(HOME(rows[a]), &s->levels[rows[a]], HOME(rows[best]), &s->levels[rows[best]])) best = a;
			}
			used[best] = true;
			chains[m][nChain[m]++] = rows[best];
		}
		mapOrder[nMaps++] = m;
	}
	/* the maps, by their first level */
	for (int a = 1; a < nMaps; ++a) {
		for (int b = a; b > 0; --b) {
			int ma = mapOrder[b], mb = mapOrder[b - 1];
			if (!before(HOME(chains[ma][0]), &s->levels[chains[ma][0]], HOME(chains[mb][0]), &s->levels[chains[mb][0]])) break;
			mapOrder[b] = mb, mapOrder[b - 1] = ma;
		}
	}
#undef HOME
	s->nListable = 0;
	for (int a = 0; a < nMaps; ++a) {
		int m = mapOrder[a];
		for (int k = 0; k < nChain[m]; ++k) {
			s->levels[chains[m][k]].order = a * 256 + k;
			s->byOrder[s->nListable++] = chains[m][k];
		}
	}
	exits_order(s, &g);
}

/* ---- then the order the game's exits open the levels in (the owner,
 * Dec 2, 2026; tools/smw_records.py's exits_order, step for step): from
 * Yoshi's House along the paths there from the start, each level's normal
 * exit before its secret one, depth first. A level's exit opens what the
 * path pieces its event reveals lead to (paths no event reveals count as
 * open), and the levels its event opens outright. Levels this doesn't
 * reach (Star Roads, the Special Zone) keep the order above, after. */
typedef struct {
	const Smw* s;
	const Graph* g;
	uint64_t rev[0x800][2]; /* each tile: the events whose path pieces cover it */
	int16_t levelAt[0x800];
	bool seen[SMW_TILES];
	bool opener[SMW_TILES]; /* its openedBy is set */
	int out[SMW_TILES], nOut;
} Walk;

static bool revealed(const Walk* w, int t, int ev) {
	return ev >= 0 && ev < 128 && (w->rev[t][ev >> 6] >> (ev & 63) & 1);
}
static bool covered(const Walk* w, int t) {
	return w->rev[t][0] | w->rev[t][1];
}
/* a tile's neighbours, in the reference's order: up, left, right, down,
 * then the links (not the Star Roads); kinds[] says whether by a link */
static int neighbours(const Graph* g, int v, int* out, int* kind) {
	int n = 0, half = v >> 10, l = v & 0x3FF, q = l >> 8;
	int x = (l & 15) + 16 * (q & 1), y = ((l >> 4) & 15) + 16 * (q >> 1);
	static const int DX[4] = { 0, -1, 1, 0 }, DY[4] = { -1, 0, 0, 1 };
	if (node(g, v)) {
		for (int d = 0; d < 4; ++d) {
			int X = x + DX[d], Y = y + DY[d];
			if (X < 0 || X > 31 || Y < 0 || Y > 31) continue;
			int j = tile_index(half, X, Y);
			if (node(g, j)) out[n] = j, kind[n++] = K_PATH;
		}
	}
	for (int i = 0; i < g->nLinks && n < 60; ++i) {
		const Link* L = &g->links[i];
		if (L->a == v) out[n] = L->b, kind[n++] = L->kind;
		if (L->both && L->b == v) out[n] = L->a, kind[n++] = L->kind;
	}
	return n;
}
/* the levels an event opens from a level's tile (ev -1: the paths there from the start) */
static int opens(Walk* w, int start, int ev, int* found) {
	static int todo[0x800];
	static bool seen[0x800];
	memset(seen, 0, sizeof seen);
	int head = 0, tail = 0, n = 0;
	todo[tail++] = start, seen[start] = true;
	while (head < tail) {
		int i = todo[head++], nb[64], kd[64];
		int nn = neighbours(w->g, i, nb, kd);
		for (int k = 0; k < nn; ++k) {
			int j = nb[k];
			if (seen[j] || kd[k] == K_STAR) continue;
			seen[j] = true;
			bool ok = revealed(w, j, ev) || !covered(w, j) || kd[k] == K_WALK || kd[k] == K_PIPE;
			if (w->levelAt[j] >= 0) {
				if ((ok || revealed(w, i, ev) || !covered(w, i)) && n < SMW_TILES) found[n++] = w->levelAt[j];
				continue;
			}
			if (ok) todo[tail++] = j;
		}
	}
	for (int k = 0; k < 44 && ev >= 0; ++k) {
		if (rb(w->s, OPENED_KIND + (uint32_t) k) & 1 || rb(w->s, OPENED_EVENT + (uint32_t) k) != ev) continue;
		int t = rw(w->s, OPENED_TILE + (uint32_t) k * 2);
		if (t < 0x800 && w->levelAt[t] >= 0 && n < SMW_TILES) found[n++] = w->levelAt[t];
	}
	return n;
}
static void visit(Walk* w, int li, int ev0, int ev1) {
	if (w->seen[li]) return;
	w->seen[li] = true;
	const SmwLevel* l = &w->s->levels[li];
	if (l->hasExit) w->out[w->nOut++] = li;
	int kids[SMW_TILES * 2], nk = 0, f[SMW_TILES];
	for (int e = 0; e < 2; ++e) {
		int ev = e ? ev1 : ev0;
		if (e && ev1 == -2) break;
		int nf = opens(w, w->s->where[l->translevel], ev, f);
		for (int k = 0; k < nf; ++k) {
			bool dup = false;
			for (int m = 0; m < nk; ++m) dup |= kids[m] == f[k];
			if (!dup && nk < SMW_TILES * 2) {
				kids[nk++] = f[k];
				if (!w->opener[f[k]]) w->opener[f[k]] = true, ((Smw*) w->s)->levels[f[k]].openedBy = (int16_t) ev; /* (the first exit found to it) */
			}
		}
	}
	for (int k = 0; k < nk; ++k) {
		const SmwLevel* c = &w->s->levels[kids[k]];
		int ev = c->event == 0xFF ? -1 : c->event;
		visit(w, kids[k], ev, c->secret && ev >= 0 ? ev + 1 : -2);
	}
}
static void exits_order(Smw* s, const Graph* g) {
	static Walk w;
	memset(&w, 0, sizeof w);
	w.s = s, w.g = g;
	for (int e = 0; e < 0x78; ++e) {
		for (int idx = rw(s, EVENT_PATHS + (uint32_t) e * 2); idx < rw(s, EVENT_PATHS + (uint32_t) e * 2 + 2); ++idx) {
			int src = rw(s, PATH_PIECES + (uint32_t) idx * 4), dst = rw(s, PATH_PIECES + (uint32_t) idx * 4 + 2);
			int n = src >= 0x900 ? 2 : 6; /* (2 x 2 or 6 x 6 cells of 8 x 8) */
			for (int r = 0; r < n; ++r) {
				for (int c = 0; c < n; ++c) {
					int x = dst + r * 0x40 + c * 2, half = x >> 13, q = x & 0x1FFF;
					int col = ((q & 0x3F) >> 1) + (q & 0x800 ? 32 : 0), row = ((q & 0x7C0) >> 6) + (q & 0x1000 ? 32 : 0);
					if (half > 1) continue;
					int t = tile_index(half, col >> 1, row >> 1);
					w.rev[t][e >> 6] |= 1ull << (e & 63);
				}
			}
		}
	}
	for (int i = 0; i < 0x800; ++i) w.levelAt[i] = -1;
	for (int i = 0; i < s->n; ++i) w.levelAt[s->where[s->levels[i].translevel]] = (int16_t) i;
	int home = -1;
	for (int i = 0; i < s->n && home < 0; ++i)
		if (s->levels[i].event == 0) home = i;
	if (home < 0) return;
	for (int i = 0; i < s->n; ++i) s->levels[i].openedBy = -2;
	s->levels[home].openedBy = -1, w.opener[home] = true;
	visit(&w, home, -1, -2);
	memcpy(s->rev, w.rev, sizeof s->rev); /* (the maps' paths: path_shown) */
	/* where the walk doesn't follow the game (smwpaths lists them): the
	 * exit that opens these, as USA_PATHS has them */
	for (size_t k = 0; k < sizeof USA_OPENED / sizeof *USA_OPENED; ++k) {
		int to = -1, from = -1;
		for (int i = 0; i < s->n; ++i) {
			if (s->levels[i].translevel == USA_OPENED[k].tl) to = i;
			if (s->levels[i].translevel == USA_OPENED[k].from) from = i;
		}
		if (to >= 0 && from >= 0 && s->levels[from].event != 0xFF) s->levels[to].openedBy = (int16_t) (s->levels[from].event + USA_OPENED[k].secret);
	}
	/* the reached first, in the exits' order; the rest as they were */
	int by[SMW_TILES], nb = 0;
	bool in[SMW_TILES] = { false };
	for (int k = 0; k < w.nOut; ++k) by[nb++] = w.out[k], in[w.out[k]] = true;
	for (int k = 0; k < s->nListable; ++k)
		if (!in[s->byOrder[k]]) by[nb++] = s->byOrder[k];
	for (int k = 0; k < nb; ++k) s->byOrder[k] = by[k], s->levels[by[k]].order = k;
	s->nListable = nb;
}

/* ---- art from the ROM */

/* the game's own compression (LC_LZ2) */
static size_t lz2(const Smw* s, uint32_t addr, uint8_t* out, size_t cap) {
	size_t o = off(addr), n = 0;
	while (o < s->size) {
		uint8_t c = s->rom[o++];
		if (c == 0xFF) break;
		int cmd = c >> 5, len = c & 0x1F;
		if (cmd == 7) {
			if (o >= s->size) break;
			cmd = (c >> 2) & 7, len = (c & 3) << 8 | s->rom[o++];
		}
		++len;
		if (n + (size_t) len > cap || o + 2 > s->size) break;
		if (cmd == 0) {
			if (o + (size_t) len > s->size) break;
			memcpy(out + n, s->rom + o, (size_t) len), o += (size_t) len, n += (size_t) len;
		} else if (cmd == 1) {
			memset(out + n, s->rom[o++], (size_t) len), n += (size_t) len;
		} else if (cmd == 2) {
			for (int i = 0; i < len; ++i) out[n++] = s->rom[o + (i & 1)];
			o += 2;
		} else if (cmd == 3) {
			uint8_t v = s->rom[o++];
			for (int i = 0; i < len; ++i) out[n++] = (uint8_t) (v + i);
		} else {
			size_t src = (size_t) s->rom[o] << 8 | s->rom[o + 1];
			o += 2;
			for (int i = 0; i < len; ++i, ++src, ++n) out[n] = src < n ? out[src] : 0;
		}
	}
	return n;
}

/* a graphics file's 128 tiles, 3 bits a pixel */
static bool load_gfx(const Smw* s, int file, uint8_t out[128][64]) {
	uint8_t raw[0xC00];
	uint32_t a = rb(s, GFX_LOW + (uint32_t) file) | (uint32_t) rb(s, GFX_HIGH + (uint32_t) file) << 8 | (uint32_t) rb(s, GFX_BANK + (uint32_t) file) << 16;
	if (lz2(s, a, raw, sizeof raw) != sizeof raw) return false;
	for (int t = 0; t < 128; ++t) {
		const uint8_t* p = raw + t * 24;
		for (int y = 0; y < 8; ++y) {
			for (int x = 0; x < 8; ++x) {
				int b = 7 - x;
				out[t][y * 8 + x] = (uint8_t) (((p[y * 2] >> b) & 1) | ((p[y * 2 + 1] >> b) & 1) << 1 | ((p[16 + y] >> b) & 1) << 2);
			}
		}
	}
	return true;
}

/* layer 3's 512 tiles: graphics files 28 to 2B, 2 bits a pixel */
static bool load_l3(Smw* s) {
	uint8_t raw[0x800];
	for (int f = 0; f < 4; ++f) {
		uint32_t file = GFX_L3 + (uint32_t) f;
		uint32_t a = rb(s, GFX_LOW + file) | (uint32_t) rb(s, GFX_HIGH + file) << 8 | (uint32_t) rb(s, GFX_BANK + file) << 16;
		if (lz2(s, a, raw, sizeof raw) != sizeof raw) return false;
		for (int t = 0; t < 128; ++t) {
			const uint8_t* p = raw + t * 16;
			for (int y = 0; y < 8; ++y) {
				for (int x = 0; x < 8; ++x) s->l3[f * 128 + t][y * 8 + x] = (uint8_t) (((p[y * 2] >> (7 - x)) & 1) | ((p[y * 2 + 1] >> (7 - x)) & 1) << 1);
			}
		}
	}
	return true;
}

/* the border as the game lays it out: its stripe, played into a 32 x 32
 * tilemap (the game's format: where, high byte first; a direction bit, a
 * repeat bit and a length; the tiles) */
static void load_stripe(Smw* s) {
	uint32_t a = BORDER_STRIPE;
	for (int guard = 0; guard < 512 && rb(s, a) != 0xFF; ++guard) {
		int at = (rb(s, a) << 8 | rb(s, a + 1)) - 0x5000;
		uint8_t f = rb(s, a + 2);
		int len = (f & 0x3F) << 8 | rb(s, a + 3);
		bool down = f & 0x80, rle = f & 0x40;
		a += 4;
		int count = rle ? (len + 2) / 2 : (len + 1) / 2;
		for (int i = 0; i < count; ++i) {
			uint16_t w = rw(s, rle ? a : a + (uint32_t) i * 2);
			int cell = at + (down ? i * 32 : i);
			if (cell >= 0 && cell < 32 * 32) s->stripe[cell] = w;
		}
		a += rle ? 2 : (uint32_t) count * 2;
	}
}

Smw* smw_new(const uint8_t* rom, size_t size) {
	if (!rom || size < 0x80000) return NULL;
	Smw* s = calloc(1, sizeof *s);
	if (!s) return NULL;
	s->rom = malloc(size);
	if (!s->rom) {
		free(s);
		return NULL;
	}
	memcpy(s->rom, rom, size);
	s->size = size;
	memset(s->where, 0xFF, sizeof s->where);
	const uint8_t* tiles = s->rom + off(L1_TILES);
	bool used[256] = { false };
	for (int i = 0; i < 0x800 && s->n < SMW_TILES; ++i) {
		uint8_t t = tiles[i];
		if (t < 0x56 || t >= 0x81) continue;
		SmwLevel* l = &s->levels[s->n];
		int tl = s->n + 1, local = i & 0x3FF, q = local >> 8;
		l->translevel = (uint8_t) tl;
		l->tile = t;
		l->x = (uint8_t) ((local & 15) + 16 * (q & 1));
		l->y = (uint8_t) (((local >> 4) & 15) + 16 * (q >> 1));
		l->map = (uint8_t) (i >= 0x400 ? submap_of(s, l->x, l->y) : 0);
		l->event = tl < N_EVENTS ? rb(s, EVENTS + (uint32_t) tl) : 0xFF;
		l->room = (uint16_t) (tl < 0x25 ? tl : tl - 0x24 + 0x100);
		l->warp = t == 0x5A || t == 0x5B || t == 0x5F;
		l->nameLen = name_tiles(s, tl, l->name);
		s->where[tl] = (uint16_t) i;
		if (l->event != 0xFF) used[l->event] = true;
		++s->n;
	}
	for (int i = 0; i < s->n; ++i) {
		SmwLevel* l = &s->levels[i];
		/* the secret exit sets the next event: it has one when that event is no other tile's */
		l->secret = !l->warp && l->event != 0xFF && !used[(uint8_t) (l->event + 1)];
		int coins = 0;
		bool ends = level_walk(s, l->room, &coins);
		l->hasExit = !l->warp && l->event != 0xFF && ends;
		l->coins = (uint8_t) (coins > 255 ? 255 : coins);
	}
	set_order(s);
	/* art that's always in the ROM */
	for (int i = 0; i < 8; ++i) {
		s->l3col[2 + (i >> 2)][i & 3] = colour(rw(s, OW_L3_COLOURS + (uint32_t) i * 2));
		s->l3col[6 + (i >> 2)][i & 3] = colour(rw(s, OW_L3_COLOURS + 16 + (uint32_t) i * 2));
	}
	s->backdrop = s->l3col[6][1]; /* (the plain tile's colour) */
	/* SMW-2: inside the frame, the beige two fifths of the way to white, as
	 * a colour the console can show (the owner's pick, Dec 1, 2026) */
	s->inner = 0xFF000000u;
	for (int sh = 0; sh < 24; sh += 8) {
		uint32_t c = (s->backdrop >> sh) & 0xFF;
		c = (c + ((255 - c) * 2 + 2) / 5) >> 3;
		s->inner |= (c << 3 | c >> 2) << sh;
	}
	for (int p = 0; p < 6; ++p) {
		s->sprcol[p][0] = 0, s->sprcol[p][1] = colour(0x7FFF);
		for (int c = 2; c < 8; ++c) s->sprcol[p][c] = colour(rw(s, SPRITE_COLOURS + (uint32_t) (p * 12 + (c - 2) * 2)));
	}
	for (int i = 0; i < 16; ++i) s->sbcol[i >> 2][i & 3] = (i & 3) ? colour(rw(s, STATUS_COLOURS + (uint32_t) i * 2)) : 0;
	if (!load_gfx(s, GFX_SPRITES, s->spr) || !load_gfx(s, GFX_ITEMS, s->items) || !load_gfx(s, GFX_BLOCKS, s->blk) || !load_l3(s) || !s->nListable) {
		smw_free(s);
		return NULL;
	}
	load_stripe(s);
	return s;
}

void smw_free(Smw* s) {
	if (!s) return;
	free(s->rom);
	free(s);
}

uint32_t smw_backdrop(const Smw* s) {
	return s->backdrop;
}

int smw_levels(const Smw* s, const SmwLevel** out) {
	if (out) *out = s->levels;
	return s->n;
}

/* ---- the game's memory */

static bool event_set(const uint8_t* wram, int n) {
	return n < 0x78 && wram[RAM_EVENTS + (n >> 3)] & (0x80 >> (n & 7));
}

static const SmwLevel* by_translevel(const Smw* s, int tl);

void smw_state(const Smw* s, const uint8_t* wram, SmwState* st) {
	memset(st, 0, sizeof *st);
	st->room = -1, st->midway = st->goal = st->keyhole = st->sphere = st->swAt = -1;
	st->mode = wram[RAM_MODE];
	st->overworld = st->mode == 0x0E;
	st->player = wram[RAM_PLAYER] & 1;
	st->file = wram[RAM_FILE] % 3;
	st->exits = wram[RAM_EXITS];
	for (int i = 0; i < 4; ++i) st->switches[i] = wram[RAM_SWITCHES + i] != 0;
	if (st->mode == 0x14) {
		st->translevel = wram[RAM_TRANSLEVEL];
		st->level = st->translevel != 0;
		st->lives = wram[RAM_LIVES] + 1;
		st->reserve = wram[RAM_RESERVE];
		st->paused = wram[RAM_PAUSED] != 0;
		st->message = wram[RAM_MESSAGE] != 0;
		const SmwLevel* l = by_translevel(s, st->translevel);
		st->secretFound = l && l->secret && event_set(wram, l->event + (swapped(l) ? 0 : 1));
		st->exitFound = l && event_set(wram, l->event + (swapped(l) ? 1 : 0));
		int pl = st->player;
		st->coins = wram[RAM_COINS];
		st->score = (wram[RAM_SCORE + pl * 3] | wram[RAM_SCORE + pl * 3 + 1] << 8 | wram[RAM_SCORE + pl * 3 + 2] << 16) * 10;
		st->bonus = wram[RAM_BONUS + pl];
		st->time = (wram[RAM_TIME] % 10) * 100 + (wram[RAM_TIME + 1] % 10) * 10 + wram[RAM_TIME + 2] % 10;
		st->dragon = wram[RAM_DRAGON] > 16 ? 16 : wram[RAM_DRAGON]; /* (the game counts on past 5, the bar no longer shows it) */
		st->dragonTotal = l ? l->coins : 5;
		st->run = wram[RAM_RUN];
		st->x = wram[0x94] | wram[0x95] << 8;
		st->y = wram[0x96] | wram[0x97] << 8;
		st->midwayHit = wram[RAM_MIDWAY] != 0;
	} else {
		/* the level tile under Mario, from the game's own table */
		int p = st->player, x = wram[RAM_OW_TILE_X + p * 4], y = wram[RAM_OW_TILE_X + p * 4 + 2];
		int idx = (x & 15) | (y & 15) << 4 | (x & 16) << 4 | (y & 16) << 5;
		if (wram[RAM_SUBMAP + p]) idx += 0x400;
		st->translevel = wram[RAM_OW_TRANSLEVELS + idx];
		st->lives = wram[RAM_LIVES_SAVED + p] + 1;
	}
}

static const SmwLevel* by_translevel(const Smw* s, int tl) {
	return tl >= 1 && tl <= s->n ? &s->levels[tl - 1] : NULL;
}

bool smw_game_entered(const Smw* s, const uint8_t* wram, int translevel) {
	const SmwLevel* l = by_translevel(s, translevel);
	if (!l) return false;
	if (wram[RAM_LEVELS + translevel] & 0xC0) return true;
	if (l->event == 0xFF) return false;
	return event_set(wram, l->event) || (l->secret && event_set(wram, l->event + 1));
}

int smw_rows(const Smw* s, const uint8_t* wram, const uint8_t* entered, SmwRow* rows, int max) {
	int n = 0, lastMap = -1;
	for (int k = 0; k < s->nListable; ++k) {
		const SmwLevel* l = &s->levels[s->byOrder[k]];
		int tl = l->translevel;
		bool own = entered && tl < SMW_ENTERED * 8 && entered[tl >> 3] & (0x80 >> (tl & 7));
		if (!own && !smw_game_entered(s, wram, tl)) continue;
		if (lastMap >= 0 && l->map != lastMap && n < max) rows[n++] = (SmwRow) { -1, false, false, false };
		lastMap = l->map;
		if (n >= max) break;
		bool sw = swapped(l);
		rows[n++] = (SmwRow) { s->byOrder[k], event_set(wram, l->event + sw), l->secret && event_set(wram, l->event + !sw),
		                       l->coins >= 5 && (wram[RAM_DRAGON_ALL + (tl >> 3)] & (0x80 >> (tl & 7))) != 0 };
	}
	return n;
}

/* a picture, and the part of it being drawn into */
typedef struct { uint32_t* px; int w, h; int x0, y0, x1, y1; } Pic;
static Pic pic(uint32_t* px, int w, int h) {
	return (Pic) { px, w, h, 0, 0, w, h };
}

/* a layer 3 tile as a tilemap word names it: tile, palette, flips.
 * Colour 0 is see-through. */
static void l3_word(const Smw* s, Pic p, int x0, int y0, uint16_t word) {
	const uint8_t* t = s->l3[word & 0x1FF];
	const uint32_t* col = s->l3col[(word >> 10) & 7];
	bool hf = word & 0x4000, vf = word & 0x8000;
	for (int y = 0; y < 8; ++y) {
		int Y = y0 + y;
		if (Y < p.y0 || Y >= p.y1) continue;
		for (int x = 0; x < 8; ++x) {
			int X = x0 + x, c = t[(vf ? 7 - y : y) * 8 + (hf ? 7 - x : x)];
			if (c && X >= p.x0 && X < p.x1) p.px[Y * p.w + X] = col[c];
		}
	}
}
/* text and the frame use palette 7 or 6 as the game does: these make the words */
#define W6(tile) ((uint16_t) (0x3800 | (tile)))
#define W7(tile) ((uint16_t) (0x3C00 | (tile)))
#define W3(tile) ((uint16_t) (0x2C00 | (tile)))

static uint32_t dark(uint32_t c) {
	return (c & 0xFF000000u) | ((c >> 2) & 0x003F3F3Fu);
}
/* a tile of a graphics file in a sprite palette; dim: not found yet */
static void gfx_tile(Pic p, const uint8_t tile[64], const uint32_t* col, int x0, int y0, bool hf, bool vf, bool dim) {
	for (int y = 0; y < 8; ++y) {
		int Y = y0 + y;
		if (Y < p.y0 || Y >= p.y1) continue;
		for (int x = 0; x < 8; ++x) {
			int X = x0 + x, c = tile[(vf ? 7 - y : y) * 8 + (hf ? 7 - x : x)];
			if (c && X >= p.x0 && X < p.x1) p.px[Y * p.w + X] = dim ? dark(col[c]) : col[c];
		}
	}
}
/* the normal exit's mark (SMW-4): the power-up star, the 16 x 16 at sprite
 * tile 48 of graphics file 00, in the yellow of the palettes it flashes
 * through (sprite palette 2) */
static void draw_star(const Smw* s, Pic p, int x, int y, bool dim) {
	gfx_tile(p, s->items[0x48], s->sprcol[2], x, y, false, false, dim);
	gfx_tile(p, s->items[0x49], s->sprcol[2], x + 8, y, false, false, dim);
	gfx_tile(p, s->items[0x58], s->sprcol[2], x, y + 8, false, false, dim);
	gfx_tile(p, s->items[0x59], s->sprcol[2], x + 8, y + 8, false, false, dim);
}
/* the keyhole (tiles EB over FB) and the key (EC: 16 x 16), sprite palette 0: 24 x 16 */
static void draw_key(const Smw* s, Pic p, int x, int y, bool dim) {
	gfx_tile(p, s->spr[0x6B], s->sprcol[0], x, y, false, false, dim);
	gfx_tile(p, s->spr[0x7B], s->sprcol[0], x, y + 8, false, false, dim);
	gfx_tile(p, s->spr[0x6C], s->sprcol[0], x + 8, y, false, false, dim);
	gfx_tile(p, s->spr[0x6D], s->sprcol[0], x + 16, y, false, false, dim);
	gfx_tile(p, s->spr[0x7C], s->sprcol[0], x + 8, y + 8, false, false, dim);
	gfx_tile(p, s->spr[0x7D], s->sprcol[0], x + 16, y + 8, false, false, dim);
}
/* a switch palace's ! block as its message draws it (sprite tiles A7 / B7
 * of graphics file 14, mirrored; the outline AD or BD four ways), which:
 * 0 green, 1 yellow, 2 blue, 3 red */
static void draw_block(const Smw* s, Pic p, int x, int y, int which, bool pressed) {
	static const int ROW[4] = { 3, 0, 1, 2 }; /* the message's order: yellow, blue, red, green */
	int row = ROW[which];
	const uint32_t* col = s->sprcol[2 + row];
	if (pressed) {
		gfx_tile(p, s->blk[0x27], col, x, y, false, false, false);
		gfx_tile(p, s->blk[0x27], col, x + 8, y, true, false, false);
		gfx_tile(p, s->blk[0x37], col, x, y + 8, false, false, false);
		gfx_tile(p, s->blk[0x37], col, x + 8, y + 8, true, false, false);
	} else {
		const uint8_t* t = s->blk[row & 1 ? 0x3D : 0x2D];
		gfx_tile(p, t, col, x, y, false, false, false);
		gfx_tile(p, t, col, x + 8, y, true, false, false);
		gfx_tile(p, t, col, x, y + 8, false, true, false);
		gfx_tile(p, t, col, x + 8, y + 8, true, true, false);
	}
}

/* the same at 12 x 12, to fit inside a tab's frame (SMW-6): columns and rows
 * 2, 5, 10 and 13 left out, the outline and the ! kept */
static void draw_block_small(const Smw* s, Pic p, int x, int y, int which, bool pressed) {
	static const int KEEP[12] = { 0, 1, 3, 4, 6, 7, 8, 9, 11, 12, 14, 15 };
	uint32_t b[16 * 16] = { 0 };
	draw_block(s, pic(b, 16, 16), 0, 0, which, pressed);
	for (int Y = 0; Y < 12; ++Y) {
		if (y + Y < p.y0 || y + Y >= p.y1) continue;
		for (int X = 0; X < 12; ++X) {
			uint32_t c = b[KEEP[Y] * 16 + KEEP[X]];
			if (c && x + X >= p.x0 && x + X < p.x1) p.px[(y + Y) * p.w + x + X] = c;
		}
	}
}


/* the pattern over a whole page: the game's own picture of it (256 x 224,
 * layer 3 from its second line), its left and top where ours are, its
 * right and bottom brought out to our edges: each quarter of the page
 * takes the game's quarter */
static void draw_pattern(const Smw* s, Pic p) {
	for (int i = 0; i < p.w * p.h; ++i) p.px[i] = s->backdrop;
	for (int quarter = 0; quarter < 4; ++quarter) {
		Pic q = p;
		int ox = 0, oy = -1;
		if (quarter & 1) q.x0 = p.w / 2, ox = p.w - 256;
		else q.x1 = p.w / 2;
		if (quarter & 2) q.y0 = p.h / 2, oy = p.h - 224 - 1;
		else q.y1 = p.h / 2;
		for (int ty = -32; ty < 64; ++ty) { /* (plain beyond the game's own 32 x 32) */
			for (int tx = -32; tx < 64; ++tx) {
				uint16_t word = tx >= 0 && tx < 32 && ty >= 0 && ty < 32 ? s->stripe[ty * 32 + tx] : 0;
				int t = word & 0x1FF, X = ox + tx * 8, Y = oy + ty * 8;
				/* (a star, flower or mushroom only whole: none cut where two
				 * quarters meet) */
				bool whole = (quarter & 1 ? X >= q.x0 : X + 8 <= q.x1) && (quarter & 2 ? Y >= q.y0 : Y + 8 <= q.y1);
				if ((t != 0x95 && t != 0x96 && t != 0x97) || !whole) word = W6(T_PLAIN);
				l3_word(s, q, X, Y, word);
			}
		}
	}
}


/* ---- drawing: New Super Mario Bros.' lower screen in the game's own
 * pieces (SMW-2, 4 to 8, 20). Layer 3's tiles and the status bar's colours
 * come from the ROM; a level's tiles, the overworld's and their colours from
 * the game's video memory and its copy of the colours ($0703) as it shows
 * them now. */

static uint32_t cg(const Smw* s, const uint8_t* wram, int i) {
	/* (colour $64, the coins' and blocks' shine, goes to the screen straight from the ROM's table) */
	if (i == 0x64) return colour(rw(s, FLASHING_COLOURS + (uint32_t) ((wram[0x14] & 0x1C) >> 1)));
	return colour((uint16_t) (wram[RAM_PALETTE + i * 2] | wram[RAM_PALETTE + i * 2 + 1] << 8));
}
static void put(Pic p, int x, int y, int k, uint32_t c) {
	for (int j = 0; j < k; ++j) {
		int Y = y + j;
		if (Y < p.y0 || Y >= p.y1) continue;
		for (int i = 0; i < k; ++i) {
			int X = x + i;
			if (X >= p.x0 && X < p.x1) p.px[Y * p.w + X] = c;
		}
	}
}
static void fill(Pic p, int x, int y, int w, int h, uint32_t c) {
	for (int Y = MAX_(y, p.y0); Y < y + h && Y < p.y1; ++Y) {
		for (int X = MAX_(x, p.x0); X < x + w && X < p.x1; ++X) p.px[Y * p.w + X] = c;
	}
}
/* a layer 3 tile at k times its size in four colours (0: see-through) */
static void l3k(const Smw* s, Pic p, int tile, const uint32_t* col, int x0, int y0, int k, bool hf, bool vf) {
	const uint8_t* t = s->l3[tile & 0x1FF];
	for (int y = 0; y < 8; ++y) {
		for (int x = 0; x < 8; ++x) {
			int c = t[(vf ? 7 - y : y) * 8 + (hf ? 7 - x : x)];
			if (c && col[c]) put(p, x0 + x * k, y0 + y * k, k, col[c]);
		}
	}
}
/* a 4 bit tile of layers 1 and 2 as the game has it in video memory, in its colours now */
static void bg_tile(const Smw* s, Pic p, const uint8_t* vram, const uint8_t* wram, uint16_t word, int x0, int y0, int k, bool dim) {
	const uint8_t* t = vram + (((word & 0x3FF) * 32) & 0xFFFF);
	int pal = (word >> 10) & 7;
	bool hf = word & 0x4000, vf = word & 0x8000;
	for (int y = 0; y < 8; ++y) {
		for (int x = 0; x < 8; ++x) {
			int b = 7 - x;
			int c = ((t[y * 2] >> b) & 1) | ((t[y * 2 + 1] >> b) & 1) << 1 | ((t[16 + y * 2] >> b) & 1) << 2 | ((t[17 + y * 2] >> b) & 1) << 3;
			if (!c) continue;
			uint32_t col = cg(s, wram, pal * 16 + c);
			put(p, x0 + (hf ? 7 - x : x) * k, y0 + (vf ? 7 - y : y) * k, k, dim ? dark(col) : col);
		}
	}
}
/* a 16 x 16 Map16 tile of the table at `table` (its four tilemap words) */
static void map16(const Smw* s, Pic p, uint32_t table, int n, const uint8_t* vram, const uint8_t* wram, int x, int y, int k, bool dim) {
	for (int q = 0; q < 4; ++q) bg_tile(s, p, vram, wram, rw(s, table + (uint32_t) n * 8 + (uint32_t) q * 2), x + (q >> 1) * 8 * k, y + (q & 1) * 8 * k, k, dim);
}

/* ---- the status bar's words */

/* the status bar's font: digits, A to Z, a few signs; -1 none */
static int sb_tile(char ch) {
	if (ch >= '0' && ch <= '9') return ch - '0';
	if (ch >= 'A' && ch <= 'Z') return 0x0A + ch - 'A';
	switch (ch) {
	case '.': return 0x24;
	case ',': return 0x25;
	case 'x': return S_TIMES;
	case '-': return 0x27;
	case '!': return 0x28;
	}
	return -1;
}
/* a sign the status bar's font hasn't (the apostrophe, #): the border
 * font's own, in the status bar's white, outlined in its black */
static void border_sign(const Smw* s, Pic p, int tile, int x0, int y0, int k) {
	const uint8_t* t = s->l3[tile & 0x1FF];
	const uint32_t* col = s->sbcol[SP_BOX];
	for (int y = -1; y <= 8; ++y) {
		for (int x = -1; x <= 8; ++x) {
			bool ink = x >= 0 && x < 8 && y >= 0 && y < 8 && t[y * 8 + x] >= 2;
			bool edge = false;
			for (int d = 0; d < 4 && !ink; ++d) {
				int X = x + (d == 0) - (d == 1), Y = y + (d == 2) - (d == 3);
				edge |= X >= 0 && X < 8 && Y >= 0 && Y < 8 && t[Y * 8 + X] >= 2;
			}
			if (ink) put(p, x0 + x * k, y0 + y * k, k, col[3]);
			else if (edge) put(p, x0 + x * k, y0 + y * k, k, col[1]);
		}
	}
}
/* text in the status bar's font, palette pal, k times its size: where it ends */
static int sb_text(const Smw* s, Pic p, int x, int y, const char* str, int pal, int k) {
	for (; *str; ++str, x += 8 * k) {
		if (*str == '\'') border_sign(s, p, T_LETTER + 0x5D, x, y, k);
		else if (*str == '#') border_sign(s, p, T_LETTER + 0x5A, x, y, k);
		else if (sb_tile(*str) >= 0) l3k(s, p, sb_tile(*str), s->sbcol[pal], x, y, k, false, false);
	}
	return x;
}
/* letters at the digits' height: the font's letters are a row taller,
 * so their second row of ink is left out (a side of the O, the F's stem) */
static int sb_text_short(const Smw* s, Pic p, int x, int y, const char* str, int pal) {
	for (; *str; ++str, x += 8) {
		int t = sb_tile(*str);
		if (t < 0) continue;
		uint32_t b[64] = { 0 };
		l3k(s, pic(b, 8, 8), t, s->sbcol[pal], 0, 0, 1, false, false);
		/* the last row of ink that repeats the one above it is left out
		 * (one of the O's sides, the F's stem under its bar), all above it down a row */
		int drop = -1;
		for (int Y = 7; Y > 0 && drop < 0; --Y) {
			bool ink = false, same = true;
			for (int X = 0; X < 8; ++X) {
				ink |= b[Y * 8 + X] && b[Y * 8 + X] != 0xFF000000u;
				same &= b[Y * 8 + X] == b[(Y - 1) * 8 + X];
			}
			if (ink && same) drop = Y;
		}
		for (int Y = 0; Y < 8; ++Y) {
			int from = Y <= drop ? Y - 1 : Y;
			if (from < 0) continue;
			for (int X = 0; X < 8; ++X) {
				if (b[from * 8 + X]) put(p, x + X, y + Y, 1, b[from * 8 + X]);
			}
		}
	}
	return x;
}
/* a level's name as text (the border's tiles: letters, signs, the
 * digits 1 to 7, the coloured words' pairs of letters) */
static void name_text(const SmwLevel* l, char* out, size_t n) {
	static const char* const PAIRS[] = { " IL", "LU", "SI", "", "", "", "YE", "LL", "OW", "", "" }; /* $32 to $3C (ILLUSION drawn half a tile on: its space is in $32) */
	size_t o = 0;
	for (int i = 0; i < l->nameLen && o + 3 < n; ++i) {
		int t = l->name[i];
		const char* add = NULL;
		char one[2] = { 0, 0 };
		if (t < 26) one[0] = (char) ('A' + t);
		else if (t >= 0x1A && t <= 0x1F) one[0] = "!.-,? "[t - 0x1A];
		else if (t == 0x5A) one[0] = '#';
		else if (t == 0x5D) one[0] = '\'';
		else if (t >= 0x64 && t <= 0x6A) one[0] = (char) ('1' + t - 0x64);
		else if (t >= 0x32 && t <= 0x3C) add = PAIRS[t - 0x32];
		if (!add) add = one;
		for (; *add && o + 1 < n; ++add) out[o++] = *add;
	}
	while (o && out[o - 1] == ' ') --o;
	out[o] = 0;
}

/* ---- panels: the reserve box's own frame, any size (8 pixel steps) */

static void panel(const Smw* s, Pic p, int x, int y, int w, int h, const SmwLook* look, int k) {
	/* the inside from the frame's inner line in: outside its rounded corners the backdrop shows */
	fill(p, x + 6 * k, y + 6 * k, w - 12 * k, h - 12 * k, look->cream ? s->inner : 0xFF000000u);
	const uint32_t* col = s->sbcol[SP_BOX];
	int t = 8 * k;
	/* (a size not of whole tiles: the last piece drawn back, so it ends where the corner begins) */
	for (int X = x + t; X < x + w - t; X += t) {
		int at = MIN_(X, x + w - 2 * t);
		l3k(s, p, S_BOX_EDGE, col, at, y, k, false, false);
		l3k(s, p, S_BOX_EDGE, col, at, y + h - t, k, false, true);
	}
	for (int Y = y + t; Y < y + h - t; Y += t) {
		int at = MIN_(Y, y + h - 2 * t);
		l3k(s, p, S_BOX_SIDE, col, x, at, k, false, false);
		l3k(s, p, S_BOX_SIDE, col, x + w - t, at, k, true, false);
	}
	l3k(s, p, S_BOX_CORNER, col, x, y, k, false, false);
	l3k(s, p, S_BOX_CORNER, col, x + w - t, y, k, true, false);
	l3k(s, p, S_BOX_CORNER, col, x, y + h - t, k, false, true);
	l3k(s, p, S_BOX_CORNER, col, x + w - t, y + h - t, k, true, true);
}
/* the line the strip and the paths are drawn with: the border's beige on
 * black, its shadow's brown on cream */
static uint32_t line_colour(const Smw* s, const SmwLook* look) {
	return look->cream ? s->l3col[3][1] : s->backdrop;
}

/* ---- backdrops (SMW-20) */

void smw_draw_background(const Smw* s, const uint8_t* vram, const uint8_t* wram, uint32_t* px) {
	Pic p = pic(px, SMW_BG, SMW_BG);
	fill(p, 0, 0, SMW_BG, SMW_BG, colour((uint16_t) (wram[RAM_BACK_AREA] | wram[RAM_BACK_AREA + 1] << 8)));
	/* the boss rooms in Mode 7 (IRQNMICommand bit 7: Iggy, Larry, Morton,
	 * Roy, Ludwig, Reznor, Bowser): layer 2's memory isn't a background
	 * there; the back area colour alone, as the game shows round the boss */
	if (wram[RAM_IRQ_MODE] & 0x80) return;
	for (int cy = 0; cy < 64; ++cy) {
		for (int cx = 0; cx < 64; ++cx) {
			const uint8_t* cell = vram + VRAM_L2_MAP + ((cx >= 32) + (cy >= 32) * 2) * 0x800 + ((cy & 31) * 32 + (cx & 31)) * 2;
			bg_tile(s, p, vram, wram, (uint16_t) (cell[0] | cell[1] << 8), cx * 8, cy * 8, 1, false);
		}
	}
}

void smw_background_place(const uint8_t* wram, int w, int h, int* u, int* v) {
	/* the game's layer 2 scroll ($1E, $20); the page's middle on the game
	 * screen's, kept inside a horizontal level's background (27 rows of
	 * 16: under them layer 2's tilemap is something else) */
	int sx = wram[0x1E] | wram[0x1F] << 8, sy = wram[0x20] | wram[0x21] << 8;
	int top = sy + 1 - (h - 224) / 2;
	if (!(wram[0x5B] & 1) && h <= BG_ROWS) top = MAX_(0, MIN_(top, BG_ROWS - h));
	*u = ((sx - (w - 256) / 2) % SMW_BG + SMW_BG) % SMW_BG;
	*v = (top % SMW_BG + SMW_BG) % SMW_BG;
}

static void backdrop(const Smw* s, Pic p, const SmwLook* look, bool inLevel, const uint8_t* vram, const uint8_t* wram) {
	int b = look->back;
	if (b == SMW_BACK_GAME && !inLevel) b = SMW_BACK_SEA;
	if (b == SMW_BACK_GAME) {
		fill(p, 0, 0, p.w, p.h, 0); /* (see-through: the level's own background goes under the page, moving with the game) */
	} else if (b == SMW_BACK_PATTERN) {
		draw_pattern(s, p);
	} else if (b == SMW_BACK_SEA && s->haveSea) {
		for (int y = 0; y < p.h; ++y) {
			for (int x = 0; x < p.w; ++x) p.px[y * p.w + x] = s->sea[(y & 15) * 16 + (x & 15)];
		}
	} else {
		fill(p, 0, 0, p.w, p.h, 0xFF000000u);
	}
}

bool smw_art(Smw* s, const uint8_t* vram, const uint8_t* wram) {
	int mode = wram[RAM_MODE];
	if (mode != 0x0E && mode != 0x14) return s->art;
	/* the sea (SMW-20): the overworld's open sea, as the game shows it now: the
	 * 16 x 16 at layer 2's top left (open sea on Yoshi's Island's map and the
	 * main map), else the commonest one; water, so blue over red (blue in
	 * the game's usual colours, teal in a finished game's autumn ones) */
	int sub = wram[RAM_SUBMAP + (wram[RAM_PLAYER] & 1)];
	if (s->seaWait > 0) --s->seaWait;
	if (mode == 0x0E && !s->haveSea && sub <= 1 && s->seaWait == 0) {
		static uint64_t keys[32 * 32];
		for (int i = 0; i < 32 * 32; ++i) {
			int bx = (i & 31) * 2, by = (i >> 5) * 2;
			uint64_t k = 0;
			for (int q = 0; q < 4; ++q) {
				int cx = bx + (q & 1), cy = by + (q >> 1), quad = (cx >= 32) + (cy >= 32) * 2;
				const uint8_t* cell = vram + VRAM_L2_MAP + quad * 0x800 + ((cy & 31) * 32 + (cx & 31)) * 2;
				k = k << 16 | (uint64_t) (cell[0] | cell[1] << 8);
			}
			keys[i] = k;
		}
		static int count[32 * 32];
		for (int i = 0; i < 32 * 32; ++i) { /* (a million compares, once, the first time a map is seen) */
			count[i] = 0;
			for (int j = 0; j < 32 * 32; ++j) count[i] += keys[j] == keys[i];
		}
		Pic q = pic(s->sea, 16, 16);
		uint32_t back = colour((uint16_t) (wram[RAM_BACK_AREA] | wram[RAM_BACK_AREA + 1] << 8));
		for (int tries = 0; tries < 9; ++tries) {
			int best = -1;
			if (tries == 0) best = 0; /* (the top left first) */
			else
				for (int i = 0; i < 32 * 32; ++i)
					if (count[i] > 0 && (best < 0 || count[i] > count[best])) best = i;
			if (best < 0) break;
			for (int i = 0; i < 16 * 16; ++i) s->sea[i] = back;
			for (int t = 0; t < 4; ++t) bg_tile(s, q, vram, wram, (uint16_t) (keys[best] >> (48 - 16 * t)), (t & 1) * 8, (t >> 1) * 8, 1, false);
			long r = 0, g = 0, bl = 0;
			for (int i = 0; i < 16 * 16; ++i) r += s->sea[i] & 0xFF, g += (s->sea[i] >> 8) & 0xFF, bl += (s->sea[i] >> 16) & 0xFF;
			if (bl > r) {
				s->haveSea = true;
				break;
			}
			for (int i = 0; i < 32 * 32; ++i)
				if (keys[i] == keys[best]) count[i] = 0;
		}
		if (!s->haveSea) s->seaWait = 60; /* (a million compares: not every frame) */
	}
	s->art = true;
	return true;
}

/* ---- the tabs (SMW-2, 8): the level's name, MARIO and his lives */

/* the level's name at the left, MARIO (or LUIGI) and the lives at the
 * right; *left, *right: where they end and begin (the room between) */
static void tabs(const Smw* s, Pic p, int mx, int y, const SmwState* st, const SmwLook* look, int* left, int* right) {
	const SmwLevel* cur = by_translevel(s, st->translevel);
	*left = mx;
	if (cur && cur->nameLen) {
		char name[48];
		name_text(cur, name, sizeof name);
		int w = ((int) strlen(name) * 8 + 24 + 7) / 8 * 8;
		panel(s, p, mx, y, w, 24, look, 1);
		sb_text(s, p, mx + 12, y + 8, name, SP_BOX, 1);
		*left = mx + w;
	}
	char lives[12];
	snprintf(lives, sizeof lives, "%d", st->lives > 99 ? 99 : st->lives);
	int w = (40 + 8 + 8 + 8 + (int) strlen(lives) * 8 + 24 + 7) / 8 * 8, x = p.w - mx - w;
	*right = x;
	panel(s, p, x, y, w, 24, look, 1);
	/* (LUIGI when he plays, as the game's status bar writes it: DrawLuigiName) */
	for (int i = 0; i < 5; ++i) l3k(s, p, (st->player ? S_LUIGI : S_MARIO) + i, s->sbcol[SP_RED], x + 12 + i * 8, y + 8, 1, false, false);
	l3k(s, p, S_TIMES, s->sbcol[SP_BOX], x + 12 + 48, y + 8, 1, false, false);
	sb_text(s, p, x + 12 + 64, y + 8, lives, SP_BOX, 1);
}

/* ---- the collection page */

/* SMW-6: the totals in a tab of their own between the level's name and the
 * lives (left, right: where those end and begin), on both pages (the owner,
 * Dec 3, 2026): the star, the exits found (OF 96 where there's room), the
 * switch palaces' blocks */
static void totals_tab(const Smw* s, Pic p, int y, int left, int right, const SmwState* st, const SmwLook* look) {
	char num[8];
	snprintf(num, sizeof num, "%d", st->exits);
	int numW = (int) strlen(num) * 8, blocksW = 4 * 15 - 3;
	int x0 = left + 6, x1 = right - 6;
	bool star = true, of = true;
	int inner = 16 + 6 + numW + 48 + 12 + blocksW; /* (star, count, " OF 96", blocks) */
	if (x1 - x0 < inner + 24) { of = false; inner -= 48; }
	if (x1 - x0 < inner + 24) { star = false; inner -= 22; }
	int pw = (inner + 24 + 7) / 8 * 8;
	if (x1 - x0 < pw) return;
	/* (in the screen's middle, as on both pages; moved aside only for a long name) */
	int px0 = MIN_(MAX_((p.w - pw) / 2, x0), x1 - pw), cx = px0 + (pw - inner) / 2;
	panel(s, p, px0, y, pw, 24, look, 1);
	if (star) { draw_star(s, p, cx, y + 4, false); cx += 22; }
	cx = sb_text(s, p, cx, y + 8, num, SP_BOX, 1);
	if (of) {
		cx = sb_text_short(s, p, cx + 8, y + 8, "OF", SP_BOX);
		cx = sb_text(s, p, cx + 8, y + 8, "96", SP_BOX, 1);
	}
	cx += 12;
	for (int b = 0; b < 4; ++b) draw_block_small(s, p, cx + b * 15, y + 6, b, st->switches[b]);
}

void smw_draw_page(const Smw* s, int w, int h, const SmwState* st, const SmwLook* look, const uint8_t* vram, const uint8_t* wram, uint32_t* px) {
	Pic p = pic(px, w, h);
	backdrop(s, p, look, false, vram, wram);
	int left, right;
	tabs(s, p, 16, 8, st, look, &left, &right);
	totals_tab(s, p, 8, left, right, st, look);
}

/* a Map16 tile's top row has something drawn: it carries on into the tile above */
#define OW_CASTLE 0x5D   /* the overworld's level tiles with a tower: a castle, */
#define OW_FORTRESS 0x58 /* a fortress (layer 1 tiles, as SmwLevel.tile) */
static bool map16_reaches_up(const Smw* s, uint32_t table, int n, const uint8_t* vram) {
	for (int q = 0; q < 4; q += 2) {
		uint16_t word = rw(s, table + (uint32_t) n * 8 + (uint32_t) q * 2);
		const uint8_t* t = vram + (((word & 0x3FF) * 32) & 0xFFFF);
		int y = word & 0x8000 ? 7 : 0;
		if (t[y * 2] | t[y * 2 + 1] | t[16 + y * 2] | t[17 + y * 2]) return true;
	}
	return false;
}

/* a level on its map (SMW-4): the tile the overworld shows there and the
 * one above it where the level's own carries on upward (a castle's flag, a
 * tower's top), k times their size, its middle at (cx, cy); its marks under
 * it. The tiles are drawn from video memory only while the level's own map
 * is the one the game shows (another map's graphics and colours are loaded
 * otherwise): kept then, and the copy used for the other maps' panels; a
 * level not seen yet this session is a plain pad of the path's colour. */
static void level_node(Smw* s, Pic p, const SmwLevel* l, const SmwRow* r, const uint8_t* vram, const uint8_t* wram, int cx, int cy, int k, uint32_t lc) {
	int idx = s->where[l->translevel], i = l->translevel - 1;
	int here = wram[RAM_SUBMAP + (wram[RAM_PLAYER] & 1)];
	if (idx != 0xFFFF && i >= 0 && i < SMW_TILES && l->map == here) {
		uint32_t* t = s->tileSeen[i];
		memset(t, 0, 16 * 32 * 4);
		Pic q = pic(t, 16, 32);
		/* (the tile above only for a castle or a fortress, whose tower goes up
		 * into it: elsewhere it's scenery, the clouds over the Yellow Switch
		 * Palace; the owner, Dec 3, 2026) */
		bool tall = l->tile == OW_CASTLE || l->tile == OW_FORTRESS;
		int above = tall && (idx & 0xF0) && map16_reaches_up(s, OW_MAP16, wram[RAM_OW_MAP16 + idx], vram) ? idx - 16 : -1;
		if (above >= 0) map16(s, q, OW_MAP16, wram[RAM_OW_MAP16 + above], vram, wram, 0, 0, 1, false);
		map16(s, q, OW_MAP16, wram[RAM_OW_MAP16 + idx], vram, wram, 0, 16, 1, false);
		/* (a level not yet revealed on its map: the game draws nothing there) */
		bool any = false;
		for (int j = 0; j < 16 * 32 && !any; ++j) any = t[j] != 0;
		s->tileOk[i] = any;
	}
	if (i >= 0 && i < SMW_TILES && s->tileOk[i]) {
		for (int j = 0; j < 16 * 32; ++j)
			if (s->tileSeen[i][j]) put(p, cx - 8 * k + (j % 16) * k, cy - 24 * k + (j / 16) * k, k, r->hint ? dark(s->tileSeen[i][j]) : s->tileSeen[i][j]);
	} else {
		fill(p, cx - 3 * k, cy - 2 * k, 6 * k, 4 * k, lc);
		fill(p, cx - 2 * k, cy - 3 * k, 4 * k, 6 * k, lc);
	}
	if (r->hint || r->place) return; /* (the next level: no marks yet, SMW-3; a place: none) */
	/* (the exit's star and the secret's key; no Dragon Coin mark: the owner,
	 * Dec 3, 2026) */
	int top = cy + 8 * k + 2, sx = cx - 8;
	draw_star(s, p, sx, top, !r->exit);
	if (l->secret) draw_key(s, p, cx - 12, top + 18, !r->secret);
}

void smw_draw_arrow(const Smw* s, uint32_t* px, bool down) {
	/* SMW-7: the arrows the game shows when the overworld is scrolled
	 * (OWScrollArrowStripe, $04:819F): layer 3 tiles $7E and $7F, flipped,
	 * in the overworld's layer 3 palette 6; 16 x 16 */
	static const uint16_t UP[4] = { 0x787E, 0x387E, 0x387F, 0x787F }; /* (attributes << 8 | tile): top left, top right, bottom left, bottom right */
	static const uint16_t DOWN[4] = { 0xB87F, 0xF87F, 0xF87E, 0xB87E };
	const uint16_t* w = down ? DOWN : UP;
	memset(px, 0, 16 * 16 * 4);
	Pic p = pic(px, 16, 16);
	for (int q = 0; q < 4; ++q) {
		l3k(s, p, w[q] & 0xFF, s->l3col[6], (q & 1) * 8, (q >> 1) * 8, 1, w[q] & 0x4000, w[q] & 0x8000);
	}
}

/* SMW-5's map areas: panel pixels a map tile across and down (more than
 * the map's 16: a level's marks fit under it before the next level down),
 * above the top row (the tile above a level) and below the bottom one (its
 * marks) */
#define MAP_UX 24
#define MAP_UY 26
#define MAP_TOP 24
#define MAP_BOTTOM 44
/* a path tile (or a level) of the overworld the game has revealed: one no
 * event's path pieces cover, or one an event done reveals */
static bool path_shown(const Smw* s, const uint8_t* wram, int half, int x, int y) {
	if (x < 0 || x > 31 || y < 0 || y > 31) return false;
	int t = tile_index(half, x, y);
	uint8_t v = rb(s, L1_TILES + (uint32_t) t);
	bool level = false;
	for (int i = 0; i < s->n && !level; ++i) level = s->where[s->levels[i].translevel] == t;
	if (!(v > 0 && v < 0x87) && !level) return false;
	if (!(s->rev[t][0] | s->rev[t][1])) return true;
	for (int e = 0; e < 128; ++e)
		if ((s->rev[t][e >> 6] >> (e & 63) & 1) && event_set(wram, e)) return true;
	return false;
}

/* From a level's tile along the overworld's revealed path tiles, and the
 * game's walks and pipes between places (from one map to another too: not
 * the Star Road's warps), to the first of `tiles` (other levels shown) each
 * way reaches, not through another: their indices into `tiles`, and how
 * each way leaves the start (1 across, 0 up or down) */
static int path_links(const Smw* s, const uint8_t* wram, int start, const int* tiles, int nTiles, int* to, int* dir, int* len) {
	static int16_t first[0x800]; /* each tile reached: the first step's way (1 across, 0 down or up, 2 the start), -1 not yet */
	static int16_t queue[0x800], steps[0x800];
	for (int i = 0; i < 0x800; ++i) first[i] = -1;
	steps[start] = 0;
	static Graph g;
	graph_make(s, &g);
	int head = 0, tail = 0, n = 0;
	first[start] = 2, queue[tail++] = (int16_t) start;
	while (head < tail) {
		int c = queue[head++], half = c >> 10, l = c & 0x3FF, q = l >> 8;
		int x = (l & 15) + 16 * (q & 1), y = ((l >> 4) & 15) + 16 * (q >> 1);
		static const int DX[4] = { 1, -1, 0, 0 }, DY[4] = { 0, 0, 1, -1 };
		int nt[4 + 24], nw[4 + 24], nn = 0; /* (the next tiles, and the way each goes) */
		for (int d = 0; d < 4; ++d) {
			int X = x + DX[d], Y = y + DY[d];
			if (X < 0 || X > 31 || Y < 0 || Y > 31) continue;
			nt[nn] = tile_index(half, X, Y), nw[nn++] = d < 2;
		}
		for (int i = 0; i < g.nLinks && nn < 28; ++i) {
			const Link* L = &g.links[i];
			if (L->kind & K_STAR) continue;
			int other = L->a == c ? L->b : L->b == c ? L->a : -1;
			if (other < 0) continue;
			int ol = other & 0x3FF, oq = ol >> 8;
			int ox = (ol & 15) + 16 * (oq & 1), oy = ((ol >> 4) & 15) + 16 * (oq >> 1);
			nt[nn] = other, nw[nn++] = (other >> 10) != half ? 1 : abs(ox - x) >= abs(oy - y);
		}
		for (int d = 0; d < nn; ++d) {
			int t = nt[d];
			if (first[t] >= 0) continue;
			int hit = -1;
			for (int i = 0; i < nTiles; ++i)
				if (tiles[i] == t) hit = i;
			int th = t >> 10, tl = t & 0x3FF, tq = tl >> 8;
			int tx = (tl & 15) + 16 * (tq & 1), ty = ((tl >> 4) & 15) + 16 * (tq >> 1);
			/* (a shown level's own tile is there whatever reveals it: the
			 * Donut Ghost House's is another event's than its path's) */
			if (hit < 0 && !path_shown(s, wram, th, tx, ty)) continue;
			int way = first[c] == 2 ? nw[d] : first[c];
			first[t] = (int16_t) way, steps[t] = (int16_t) (steps[c] + 1);
			if (hit >= 0) {
				to[n] = hit, dir[n] = way, len[n++] = steps[t];
				continue; /* (not through it) */
			}
			queue[tail++] = (int16_t) t;
		}
	}
	return n;
}

#define TURNED_REGION 0 /* SMW-5: World 1, laid out on its side */
void smw_draw_maps(Smw* s, const SmwRow* rows, int n, const SmwState* st, const SmwLook* look, const uint8_t* vram, const uint8_t* wram,
                   int w, int viewH, uint32_t* px, SmwMaps* out) {
	memset(out, 0, sizeof *out);
	out->curTop = -1, out->marioX = out->marioY = -1;
	const SmwLevel* here = by_translevel(s, st->translevel);
	int curRegion = here ? region_of(here) : -1;
	/* SMW-3: in the world Mario is in, the next level as a hint: the one he
	 * stands on if it's open and not entered, else the first such in the
	 * world's order (open: what opens it is done, or it's open from the start) */
	static SmwRow all[SMW_TILES + 16];
	int na = 0;
	for (int i = 0; i < n && na < SMW_TILES + 15; ++i) all[na++] = rows[i];
	if (here && curRegion >= 0) {
		int best = -1;
		for (int li = 0; li < s->n; ++li) {
			const SmwLevel* c = &s->levels[li];
			if (!c->hasExit || c->order < 0 || region_of(c) != curRegion) continue;
			bool listed = false;
			for (int i = 0; i < n; ++i) listed |= rows[i].level == li;
			/* (the level he stands on is open: he got there) */
			bool open = c == here || c->openedBy == -1 || (c->openedBy >= 0 && event_set(wram, c->openedBy));
			if (listed || !open) continue;
			if (c == here) {
				best = li;
				break;
			}
			if (best < 0 || c->order < s->levels[best].order) best = li;
		}
		if (best >= 0) all[na++] = (SmwRow) { best, false, false, false, true };
	}
	/* the places that aren't levels (the owner, Dec 3, 2026): Yoshi's House,
	 * where the game starts, always; the Top Secret Area and the Star Road's
	 * stars once the game has revealed them on its map (USA_PLACES): their
	 * own tiles, no marks */
	for (size_t q = 0; q < sizeof USA_PLACES / sizeof *USA_PLACES && na < SMW_TILES + 15; ++q) {
		const SmwLevel* pl = by_translevel(s, USA_PLACES[q]);
		if (!pl) continue;
		int li = (int) (pl - s->levels), t = s->where[pl->translevel];
		bool listed = false;
		for (int i = 0; i < na; ++i) listed |= all[i].level == li;
		if (listed || t == 0xFFFF) continue;
		int l2 = t & 0x3FF, q2 = l2 >> 8;
		bool open = pl->event == 0 || path_shown(s, wram, t >> 10, (l2 & 15) + 16 * (q2 & 1), ((l2 >> 4) & 15) + 16 * (q2 >> 1));
		for (size_t k = 0; k < sizeof USA_PLACE_AFTER / sizeof *USA_PLACE_AFTER; ++k) {
			const SmwLevel* af = USA_PLACE_AFTER[k].tl == pl->translevel ? by_translevel(s, USA_PLACE_AFTER[k].after) : NULL;
			if (af && !(af->event != 0xFF && event_set(wram, af->event))) open = false;
		}
		if (open) all[na++] = (SmwRow) { .level = li, .place = true };
	}
	rows = all, n = na;
	/* the items: the totals, the other regions' panels in the worlds'
	 * order, and last the region Mario is in, wide, so at rest it's at the
	 * bottom and nothing after it is cut off (SMW-5, 7). Each panel has its
	 * label along its top: EXITS, the world's name. */
	enum { MAXI = 16, MAXL = 48, LABEL = 12 };
	/* (each level's place in its panel's grid, SMW-5: gr, gc; the grid's rows and columns in use) */
	/* (an area: a part of one of the game's maps, its tiles x0..x1, y0..y1, at ox, oy in the panel) */
	typedef struct { int map, x0, y0, x1, y1, ox, oy; } Area;
	enum { MAXE = 96 };
	typedef struct { int region, n, x, y, w, h, na, k, ne; int row[MAXL], px[MAXL], py[MAXL], area[MAXL]; Area ar[4]; int16_t ea[MAXE], eb[MAXE], ed[MAXE]; } Item;
	static Item it[MAXI];
	int ni = 0;
	/* (the totals: smw_draw_page, a strip of their own above the maps) */
	int regions[MAXI], nr = 0;
	for (int i = 0; i < n; ++i) {
		if (rows[i].level < 0) continue;
		int r = region_of(&s->levels[rows[i].level]), k = 0;
		while (k < nr && regions[k] != r) ++k;
		if (k == nr && nr < MAXI - 1) regions[nr++] = r;
	}
	for (int a = 1; a < nr; ++a) /* (in the worlds' order) */
		for (int b = a; b > 0 && regions[b] < regions[b - 1]; --b) {
			int t = regions[b];
			regions[b] = regions[b - 1], regions[b - 1] = t;
		}
	for (int g = 0; g < nr && ni < MAXI; ++g) {
		Item* t = &it[ni];
		memset(t, 0, sizeof *t);
		t->region = regions[g];
		for (int i = 0; i < n && t->n < MAXL; ++i)
			if (rows[i].level >= 0 && region_of(&s->levels[rows[i].level]) == regions[g]) t->row[t->n++] = i;
		for (int a = 1; a < t->n; ++a) /* (in the order: the hint in its place) */
			for (int b = a; b > 0 && s->levels[rows[t->row[b]].level].order < s->levels[rows[t->row[b - 1]].level].order; --b) {
				int x2 = t->row[b];
				t->row[b] = t->row[b - 1], t->row[b - 1] = x2;
			}
		/* SMW-5: the world as the game's own map has it: an area of the map
		 * most of its levels are on, every level of the world on it inside;
		 * an area for each other map one of its shown levels is on (found:
		 * Vanilla Secret 2 on, the Forest's castle and fortress, the Yellow
		 * Switch Palace...). The levels at their own tiles, the paths between
		 * them drawn below where the game has revealed them. */
		int count[8] = { 0 }, mainMap = 0;
		for (int li = 0; li < s->n; ++li)
			if (s->levels[li].hasExit && region_of(&s->levels[li]) == regions[g] && s->levels[li].map < 8) ++count[s->levels[li].map];
		for (int mp = 1; mp < 8; ++mp)
			if (count[mp] > count[mainMap]) mainMap = mp;
		t->na = 0;
		t->ar[t->na++].map = mainMap;
		for (int m = 0; m < t->n; ++m) {
			int mp = s->levels[rows[t->row[m]].level].map, a2 = 0;
			while (a2 < t->na && t->ar[a2].map != mp) ++a2;
			if (a2 == t->na && t->na < 4) t->ar[t->na++].map = mp;
		}
		bool wide = regions[g] == curRegion;
		const char* label = regions[g] < SMW_REGIONS ? REGION_NAMES[regions[g]] : "";
		int lw = (int) strlen(label) * 8 + 24, full = (w - 32) / 8 * 8;
		for (int m = 0; m < t->n; ++m) { /* (each shown level's area: its map's) */
			const SmwLevel* l = &s->levels[rows[t->row[m]].level];
			int a2 = 0;
			while (a2 < t->na - 1 && t->ar[a2].map != l->map) ++a2;
			t->area[m] = a2;
		}
		/* the lines first: two shown levels of an area the game's revealed
		 * paths join, and the way the path leaves the first (1 across) */
		t->ne = 0;
		static int16_t pathLen[MAXL][MAXL]; /* (each pair's path, steps; 0 not joined) */
		memset(pathLen, 0, sizeof pathLen);
		for (int m = 0; m < t->n; ++m) {
			int tiles[MAXL], idx[MAXL], nt = 0;
			for (int o = 0; o < t->n; ++o) { /* (the world's other shown levels, in any of its areas) */
				if (o == m) continue;
				tiles[nt] = s->where[s->levels[rows[t->row[o]].level].translevel], idx[nt++] = o;
			}
			const SmwLevel* a = &s->levels[rows[t->row[m]].level];
			int to[MAXL], dir[MAXL], len[MAXL];
			int nTo = path_links(s, wram, s->where[a->translevel], tiles, nt, to, dir, len);
			for (int e = 0; e < nTo; ++e) pathLen[m][idx[to[e]]] = (int16_t) len[e];
			for (int e = 0; e < nTo && t->ne < MAXE; ++e) {
				if (idx[to[e]] < m) continue; /* (each once, from the first) */
				t->ea[t->ne] = (int16_t) m, t->eb[t->ne] = (int16_t) idx[to[e]], t->ed[t->ne++] = (int16_t) dir[e];
			}
		}
		/* (three levels each joined to the other two: the longest line is a
		 * path that comes into the other two's by a junction, Cookie
		 * Mountain's into the Butter Bridges' row by Ludwig's castle: it goes
		 * to the nearer of the two only) */
		for (int e = 0; e < t->ne; ++e) {
			int a = t->ea[e], b = t->eb[e], ab = pathLen[a][b];
			bool drop = false;
			for (int c = 0; c < t->n && !drop; ++c) {
				if (c == a || c == b || !pathLen[a][c] || !pathLen[b][c]) continue;
				drop = pathLen[a][c] < ab && pathLen[b][c] < ab;
			}
			if (drop) {
				for (int f = e; f < t->ne - 1; ++f) t->ea[f] = t->ea[f + 1], t->eb[f] = t->eb[f + 1], t->ed[f] = t->ed[f + 1];
				--t->ne, --e;
			}
		}
		/* each area condensed (the owner, Dec 2, 2026): the shapes the map
		 * has, not its distances. A level's row: one below the lowest row of
		 * a level above it that it's joined to, or above it in its column on
		 * the map; joined across, the same row. Columns the same way, left to
		 * right. So a line is a step or two long, however far the map's path
		 * runs. */
		int col[MAXL], row[MAXL], acols[4] = { 0 }, arows[4] = { 0 };
		/* (World 1 turned on its side, the owner's exception (Dec 3, 2026): its
		 * path runs up the map from Yoshi's House to Iggy's castle; turned,
		 * left to right: the map's bottom on the left, its left at the top) */
		bool turn = regions[g] == TURNED_REGION;
#define LX(l) (turn ? 31 - (l)->y : (l)->x)
#define LY(l) (turn ? (l)->x : (l)->y)
		for (int axis = 0; axis < 2; ++axis) {
			int* v = axis ? col : row;
			/* in the map's order along this axis, each from those before it
			 * only (a ring like the Forest's can't go round for ever) */
			int ord[MAXL];
			for (int m = 0; m < t->n; ++m) ord[m] = m;
			for (int a2 = 1; a2 < t->n; ++a2)
				for (int b2 = a2; b2 > 0; --b2) {
					const SmwLevel* l1 = &s->levels[rows[t->row[ord[b2]]].level];
					const SmwLevel* l0 = &s->levels[rows[t->row[ord[b2 - 1]]].level];
					if ((axis ? LX(l1) : LY(l1)) >= (axis ? LX(l0) : LY(l0))) break;
					int x2 = ord[b2];
					ord[b2] = ord[b2 - 1], ord[b2 - 1] = x2;
				}
			for (int q = 0; q < t->n; ++q) {
				int m = ord[q];
				const SmwLevel* lm = &s->levels[rows[t->row[m]].level];
				v[m] = 0;
				for (int q2 = 0; q2 < q; ++q2) {
					int o = ord[q2];
					if (t->area[o] != t->area[m]) continue;
					const SmwLevel* lo = &s->levels[rows[t->row[o]].level];
					int am = axis ? LX(lm) : LY(lm), ao = axis ? LX(lo) : LY(lo); /* (along this axis) */
					int bm = axis ? LY(lm) : LX(lm), bo = axis ? LY(lo) : LX(lo); /* (the other) */
					bool joined = false;
					for (int e = 0; e < t->ne && !joined; ++e)
						joined = (t->ea[e] == m && t->eb[e] == o) || (t->ea[e] == o && t->eb[e] == m);
					/* (joined mostly along this axis: a step on; mostly along the
					 * other, or level on the map: level with it, the line straight;
					 * not joined but in line on the map: a step on) */
					bool along = axis ? abs(ao - am) >= abs(bo - bm) : abs(ao - am) > abs(bo - bm); /* (as far both ways: across, so a row) */
					if (joined && along && ao < am) v[m] = MAX_(v[m], v[o] + 1);
					else if (joined) v[m] = MAX_(v[m], v[o]);
					else if (bo == bm && ao < am) v[m] = MAX_(v[m], v[o] + 1);
				}
			}
		}
#undef LX
#undef LY
		if (turn) /* (a path leaving across the map leaves down the panel) */
			for (int e = 0; e < t->ne; ++e) t->ed[e] = (int16_t) !t->ed[e];
		/* (two on one place: along each row, in the map's order across, each
		 * a column on from the one before, so a row keeps the map's order
		 * whatever lands in it: Twin Bridges' Butter Bridges and Ludwig's) */
		{
			int ord[MAXL];
			for (int m = 0; m < t->n; ++m) ord[m] = m;
			for (int a2 = 1; a2 < t->n; ++a2)
				for (int b2 = a2; b2 > 0; --b2) {
					int p0 = ord[b2 - 1], p1 = ord[b2];
					const SmwLevel* l0 = &s->levels[rows[t->row[p0]].level];
					const SmwLevel* l1 = &s->levels[rows[t->row[p1]].level];
					int k0 = col[p0] * 64 + (turn ? 31 - l0->y : l0->x), k1 = col[p1] * 64 + (turn ? 31 - l1->y : l1->x);
					if (k1 >= k0) break;
					ord[b2 - 1] = p1, ord[b2] = p0;
				}
			for (int q = 0; q < t->n; ++q) {
				int m = ord[q];
				for (int q2 = 0; q2 < q; ++q2) {
					int o = ord[q2];
					if (t->area[o] == t->area[m] && row[o] == row[m] && col[o] >= col[m]) col[m] = col[o] + 1;
				}
			}
		}
		/* a level joined to one in another row takes its column (the owner,
		 * Dec 3, 2026: Twin Bridges a rectangle, Cheese Bridge under Butter
		 * Bridge 1, Cookie Mountain under Ludwig's castle), as far as each
		 * row's order across allows; repeated till they settle, else (a ring
		 * that can't) as they were */
		{
			int was[MAXL], ordX[MAXL];
			memcpy(was, col, sizeof was);
			for (int m = 0; m < t->n; ++m) ordX[m] = m;
			for (int a2 = 1; a2 < t->n; ++a2)
				for (int b2 = a2; b2 > 0; --b2) {
					const SmwLevel* l0 = &s->levels[rows[t->row[ordX[b2 - 1]]].level];
					const SmwLevel* l1 = &s->levels[rows[t->row[ordX[b2]]].level];
					if ((turn ? 31 - l1->y : l1->x) >= (turn ? 31 - l0->y : l0->x)) break;
					int x2 = ordX[b2];
					ordX[b2] = ordX[b2 - 1], ordX[b2 - 1] = x2;
				}
			bool settled = false;
			for (int it = 0; it < 4 * MAXL && !settled; ++it) {
				settled = true;
				for (int e = 0; e < t->ne; ++e) {
					int a = t->ea[e], b = t->eb[e];
					if (row[a] == row[b] || t->area[a] != t->area[b] || col[a] == col[b]) continue;
					col[a] = col[b] = MAX_(col[a], col[b]), settled = false;
				}
				for (int q = 0; q < t->n; ++q)
					for (int q2 = 0; q2 < q; ++q2) {
						int m = ordX[q], o = ordX[q2];
						if (t->area[o] == t->area[m] && row[o] == row[m] && col[o] >= col[m]) col[m] = col[o] + 1, settled = false;
					}
			}
			if (!settled) memcpy(col, was, sizeof was);
		}
		for (int m = 0; m < t->n; ++m)
			acols[t->area[m]] = MAX_(acols[t->area[m]], col[m] + 1), arows[t->area[m]] = MAX_(arows[t->area[m]], row[m] + 1);
		int totalCols = 0, maxRows = 0;
		for (int a2 = 0; a2 < t->na; ++a2) totalCols += acols[a2], maxRows = MAX_(maxRows, arows[a2]);
		/* the world Mario's in at twice the size while it's one row that fits */
		int k = wide && maxRows == 1 && totalCols * 54 + (t->na - 1) * 16 + 16 <= full ? 2 : 1;
		int step = k == 2 ? 54 : 40, lineH = k == 2 ? 96 : 54;
		int widest = 0;
		for (int a2 = 0; a2 < t->na; ++a2) widest = MAX_(widest, acols[a2]);
		if (k == 1 && widest * step > full - 16) step = MAX_(30, (full - 16) / MAX_(1, widest)); /* (a wide one closer) */
		int cw = 0, ch = 0, rowW = 0, rowY = 0, rowH = 0;
		for (int a2 = 0; a2 < t->na; ++a2) {
			Area* A = &t->ar[a2];
			int aw = acols[a2] * step, ah = arows[a2] ? (arows[a2] - 1) * lineH + (k == 2 ? 108 : 72) : 0; /* (the bottom row's marks inside) */
			if (rowW && rowW + 16 + aw > full - 16) rowY += rowH + 8, rowW = 0, rowH = 0; /* (another line of areas) */
			A->ox = rowW ? rowW + 16 : 0, A->oy = rowY;
			rowW = A->ox + aw, rowH = MAX_(rowH, ah);
			cw = MAX_(cw, rowW), ch = MAX_(ch, rowY + rowH);
		}
		for (int m = 0; m < t->n; ++m) {
			const Area* A = &t->ar[t->area[m]];
			t->px[m] = A->ox + col[m] * step + step / 2, t->py[m] = A->oy + row[m] * lineH + (k == 2 ? 52 : 26); /* (a castle's tower clear of the name) */
		}
		t->k = k;
		/* (as wide as its levels, Mario's world too: the owner, Dec 3, 2026) */
		int pw = MIN_((MAX_(cw + 16, lw) + 7) / 8 * 8, full);
		t->w = pw, t->h = LABEL + 8 + ch;
		t->x = wide; /* (marks the wide one until placed) */
		++ni;
	}
	/* (the worlds in their numbers' order; the page rests on Mario's: rest in game_smw.c) */
	/* flowed into rows, a wide panel on a row of its own */
	/* the rows (the owner, Dec 3, 2026): the totals, then each world, one
	 * to a row, in the middle; a scroll comes to rest on one (game_smw.c) */
	int y = 4;
	bool wideAt[MAXI];
	for (int i = 0; i < ni; ++i) wideAt[i] = it[i].region >= 0 && it[i].x;
	for (int i = 0; i < ni;) {
		int n2 = 1;
		int rowW = it[i].w + (n2 == 2 ? 8 + it[i + 1].w : 0), x = (w - rowW) / 2, rowH = 0;
		for (int j = i; j < i + n2; ++j) rowH = MAX_(rowH, it[j].h);
		/* (a page each: the view's height, the panel in its middle, so a
		 * world framed is the only one on the screen) */
		int slot = MAX_(rowH, viewH - 8), py = y + (slot - rowH) / 2;
		for (int j = i; j < i + n2; ++j) {
			it[j].x = x, it[j].y = py;
			x += it[j].w + 8;
		}
		if (out->nRows < 16) out->rowTop[out->nRows] = py, out->rowH[out->nRows++] = rowH;
		y += slot + 8, i += n2;
	}
	out->h = y;
	for (int i = 0; i < ni; ++i) {
		if (wideAt[i]) out->curTop = it[i].y, out->curH = it[i].h;
	}
	if (!px) return;
	memset(px, 0, (size_t) w * (size_t) out->h * 4);
	Pic p = pic(px, w, out->h);
	uint32_t lc = line_colour(s, look);
	/* on the pattern, each panel's shadow, as the overworld's frame casts
	 * its own on the border: 8 pixels right and down, in its brown (layer 3 palette 3's darkest) */
	if (look->back == SMW_BACK_PATTERN) {
		for (int i = 0; i < ni; ++i) fill(p, it[i].x + 8, it[i].y + 8, it[i].w, it[i].h, s->l3col[3][3]);
	}
	for (int i = 0; i < ni; ++i) {
		int X = it[i].x, Y = it[i].y;
		panel(s, p, X, Y, it[i].w, it[i].h, look, 1);
		sb_text(s, p, X + 12, Y + 9, it[i].region < 0 ? "EXITS" : it[i].region < SMW_REGIONS ? REGION_NAMES[it[i].region] : "", SP_YELLOW, 1);
		Y += LABEL;
		const Item* t = &it[i];
		int bx = X + 8, by = Y + 4;
		/* the lines (found above): bent the way the path leaves the first */
		int k = t->k;
		for (int e = 0; e < t->ne; ++e) {
			int m = t->ea[e], o = t->eb[e];
			int ax = bx + t->px[m], ay = by + t->py[m], ox2 = bx + t->px[o], oy2 = by + t->py[o];
			if (t->ed[e]) { /* (across first) */
				fill(p, MIN_(ax, ox2), ay - k + 1, abs(ox2 - ax) + 1, 2 * k - 1, lc);
				fill(p, ox2 - k + 1, MIN_(ay, oy2), 2 * k - 1, abs(oy2 - ay) + 1, lc);
			} else {
				fill(p, ax - k + 1, MIN_(ay, oy2), 2 * k - 1, abs(oy2 - ay) + 1, lc);
				fill(p, MIN_(ax, ox2), oy2 - k + 1, abs(ox2 - ax) + 1, 2 * k - 1, lc);
			}
		}
		for (int m = 0; m < t->n; ++m) {
			int cx = bx + t->px[m], cy = by + t->py[m];
			const SmwRow* r = &rows[t->row[m]];
			const SmwLevel* l = &s->levels[r->level];
			level_node(s, p, l, r, vram, wram, cx, cy, k, lc);
			if (out->nNodes <= SMW_TILES) out->node[out->nNodes++] = (SmwNode) { l->translevel, (int16_t) cx, (int16_t) (cy - 8 * k), (int16_t) (12 * k) };
			/* (his feet a little below the tile's middle, as the map stands him) */
			if (wideAt[i] && l->translevel == st->translevel) out->marioX = cx - 8 * k, out->marioY = cy + 3 * k - 32 * k, out->marioK = k;
		}
	}
}

/* SMW-10: Mario on the strip as the game draws him now: the sprite list's
 * entries round his place on the screen ($7E, $80), so his power-up (big,
 * fire, the cape) and Yoshi under him when he rides, in their colours;
 * into a SMW_PLAYER x SMW_PLAYER picture, his place 24 in from its left and
 * 16 down from its top. Returns the lowest row drawn (-1: nothing). */
int smw_draw_player(const Smw* s, const uint8_t* vram, const uint8_t* wram, uint32_t* px) {
	memset(px, 0, SMW_PLAYER * SMW_PLAYER * 4);
	int mx = (int16_t) (wram[0x7E] | wram[0x7F] << 8), my = (int16_t) (wram[0x80] | wram[0x81] << 8);
	int ox = mx - 24, oy = my - 16, low = -1;
	const uint8_t* oam = wram + 0x0200;
	const uint8_t* size = wram + 0x0420;
	uint32_t ptr = (uint32_t) (wram[RAM_PLAYER_COLOURS] | wram[RAM_PLAYER_COLOURS + 1] << 8);
	/* only the player's own entries and, while he rides, Yoshi's (his
	 * slot's SpriteOAMIndex, four entries): an enemy at his side isn't him.
	 * DrawMarioAndYoshi writes the player's seven at $0300 + the index
	 * DATA_00E2B2 gives by PlayerBehindNet ($13F9): $10, or behind a net $D4
	 * or $E8, from - 8 to + $10. Only that one set: the others are the
	 * sprites' (a Thwomp, a pipe's piece) when he isn't using them. */
	bool mine[128] = { false };
	static const uint8_t BASE[4] = { 0x10, 0xD4, 0x10, 0xE8 };
	int base = 0x100 + BASE[wram[0x13F9] & 3];
	for (int e = (base - 8) / 4; e <= (base + 0x10) / 4 && e < 128; ++e) mine[e] = true;
	if (wram[0x187A] && wram[0x18DF] >= 1 && wram[0x18DF] <= 12) {
		/* (a sprite's OAM index counts from the sprites' part of the list, $0300: OAMTileNo+$100) */
		int first = (0x100 + wram[0x15EA + wram[0x18DF] - 1]) / 4;
		for (int e = first; e < first + 4 && e < 128; ++e) mine[e] = true;
	}
	for (int e = 127; e >= 0; --e) { /* (the lower entries over the higher, as the hardware draws them) */
		if (!mine[e]) continue;
		int y = oam[e * 4 + 1];
		if (y >= 0xE0 && y < 0xF8) continue; /* off the screen */
		if (y >= 0xF8) y -= 256;
		int x = oam[e * 4] | (size[e] & 1) << 8;
		if (x >= 256) x -= 512;
		bool big = size[e] & 2;
		int n = big ? 16 : 8;
		if (x + n <= ox || x >= ox + SMW_PLAYER || y + n <= oy || y >= oy + SMW_PLAYER) continue;
		int tile = oam[e * 4 + 2], attr = oam[e * 4 + 3];
		int pal = (attr >> 1) & 7;
		bool hf = attr & 0x40, vf = attr & 0x80;
		for (int q = 0; q < (big ? 4 : 1); ++q) {
			int qx = q & 1, qy = q >> 1;
			if (hf && big) qx ^= 1;
			if (vf && big) qy ^= 1;
			int t = ((tile & 0xF0) + ((tile + (q & 1)) & 0x0F) + (q >> 1) * 16) & 0xFF;
			const uint8_t* d = vram + 0xC000 + (attr & 1) * 0x2000 + t * 32;
			for (int ty = 0; ty < 8; ++ty) {
				for (int tx = 0; tx < 8; ++tx) {
					int b = 7 - tx;
					int c = ((d[ty * 2] >> b) & 1) | ((d[ty * 2 + 1] >> b) & 1) << 1 | ((d[16 + ty * 2] >> b) & 1) << 2 | ((d[17 + ty * 2] >> b) & 1) << 3;
					if (!c) continue;
					int ci = 0x80 + pal * 16 + c;
					/* (colours $86 on: the player's own, sent to the screen each frame from the ROM's table the game points at) */
					uint32_t col = ci >= 0x86 && ci <= 0x8F ? colour(rw(s, ptr + (uint32_t) (ci - 0x86) * 2)) : cg(s, wram, ci);
					int X = x + qx * 8 + (hf ? 7 - tx : tx) - ox, Y = y + qy * 8 + (vf ? 7 - ty : ty) - oy;
					if (X < 0 || X >= SMW_PLAYER || Y < 0 || Y >= SMW_PLAYER) continue;
					px[Y * SMW_PLAYER + X] = col;
					if (Y > low) low = Y;
				}
			}
		}
	}
	return low;
}

/* ---- the level page (SMW-8) */

#define LEVEL_H 256 /* the page's pieces from top to bottom */

/* the level page's panels' tops: the Dragon Coins under the tabs, the
 * progress strip in the middle (the owner, Dec 3, 2026), the status */
#define COINS_Y 40
#define STRIP_Y 112
void smw_level_layout(int w, int h, int coins, SmwLevelLayout* l) {
	memset(l, 0, sizeof *l);
	l->w = w, l->h = h;
	l->oy = h > LEVEL_H ? (h - LEVEL_H) / 2 : 0;
	/* (the panels nearer the screen's edges than the collection page's: the
	 * status at the game screen's size fits, SMW-8) */
	l->mx = 8, l->pw = (w - 2 * l->mx) / 8 * 8;
	/* (36: Mario, 32 either side of his middle, still on the page at the start) */
	l->stripX0 = 36, l->stripX1 = l->mx + l->pw - 64, l->stripY = l->oy + STRIP_Y + 52;
	/* the Dragon Coins' panel: the level's coins (48 apart, closer if they
	 * don't fit) in its middle (the run meter is in the status: SMW-17) */
	l->coins = coins < 0 ? 0 : coins > 16 ? 16 : coins;
	int room = l->pw - 32;
	l->coinStep = l->coins > 1 ? MIN_(48, (room - 16) / (l->coins - 1)) : 48;
	int span = l->coins ? (l->coins - 1) * l->coinStep + 16 : 0;
	l->coinX = l->mx + l->pw / 2 - span / 2;
	/* its panel as wide as the level's coins (24 either side), none without
	 * coins (the owner, Dec 3, 2026) */
	l->coinPW = l->coins ? MIN_(l->pw, (span + 48 + 7) / 8 * 8) : 0;
	l->coinPX = l->mx + (l->pw - l->coinPW) / 2;
}

/* the strip (SMW-10): a room's place, 0 to `len`, on the line */
static int strip_x(const SmwLevelLayout* l, int at, int len) {
	if (len <= 0) return l->stripX0;
	if (at < 0) at = 0;
	if (at > len) at = len;
	return l->stripX0 + (int) ((long) (l->stripX1 - l->stripX0) * at / len);
}
static bool strip_shown(const SmwState* st) {
	return st->room >= 0 && st->screens > 2;
}
bool smw_strip_mario(const SmwLevelLayout* l, const SmwState* st, int* x, int* y) {
	if (!strip_shown(st)) return false;
	int len = st->screens * 256, at = st->vertical ? len - st->y : st->x;
	int sx = strip_x(l, at, len);
	if (st->goal >= 0) sx = MIN_(sx, strip_x(l, st->goal * 16, len)); /* (past the tape: at the posts) */
	*x = sx - 32, *y = l->stripY + 1 - SMW_PLAYER; /* (SMW_PLAYER x SMW_PLAYER, Mario's middle at its 32; the caller lifts it to its lowest row) */
	return true;
}
/* a Map16 tile of the room's own tileset: below $73 the common ones, from
 * there to $FF the tileset's (TilesetMAP16Loc by the room's tileset, $1931) */
static uint32_t map16_table(const Smw* s, const uint8_t* wram, int n) {
	int ts = wram[0x1931];
	if (n < 0x73 || ts > 14) return MAP16_COMMON;
	return (0x0D0000u | rw(s, TILESET_MAP16 + (uint32_t) ts * 2)) - 0x73 * 8;
}
/* the posts object as a room has it, two tiles high: kind 0 (the midway)
 * or 1 (the goal), each post its top tile and a middle one (the bottom
 * tiles carry the ground under them) */
static void posts(const Smw* s, Pic p, const uint8_t* vram, const uint8_t* wram, int kind, int x, int bottom) {
	/* three columns as the object has them: left post, a gap, right post; x the middle */
	for (int col = 0; col < 3; col += 2) {
		for (int row = 0; row < 2; ++row) {
			int n = rb(s, POSTS + (uint32_t) (kind * 9 + row * 3 + col));
			map16(s, p, map16_table(s, wram, n), n, vram, wram, x - 24 + col * 16, bottom - 32 + row * 16, 1, false);
		}
	}
}
/* an 8 x 8 sprite tile as the game has it in video memory now: page 0 or
 * 1 (the sprites' second page), palette 0 to 7 (colours $80 on) */
static void spr8(const Smw* s, Pic p, const uint8_t* vram, const uint8_t* wram, int tile, int page, int pal, int x, int y) {
	const uint8_t* d = vram + 0xC000 + page * 0x2000 + (tile & 0xFF) * 32;
	for (int ty = 0; ty < 8; ++ty) {
		for (int tx = 0; tx < 8; ++tx) {
			int b = 7 - tx;
			int c = ((d[ty * 2] >> b) & 1) | ((d[ty * 2 + 1] >> b) & 1) << 1 | ((d[16 + ty * 2] >> b) & 1) << 2 | ((d[17 + ty * 2] >> b) & 1) << 3;
			if (c) put(p, x + tx, y + ty, 1, cg(s, wram, 0x80 + pal * 16 + c));
		}
	}
}
/* a sprite's look as its table has it (Sprite166EVals: the page in bit 0, the palette in bits 1 to 3) */
static void spr_look(const Smw* s, int num, int* page, int* pal) {
	uint8_t v = rb(s, SPRITE_166E + (uint32_t) num);
	*page = v & 1, *pal = (v >> 1) & 7;
}
/* the goal tape across the posts' gap, as the game draws it (CODE_01C12D:
 * three of sprite tile $D4, palette 1) */
static void goal_tape(const Smw* s, Pic p, const uint8_t* vram, const uint8_t* wram, int x, int y) {
	for (int k = 0; k < 3; ++k) spr8(s, p, vram, wram, 0xD4, 0, 1, x + k * 8, y);
}
/* what ends a room without a goal tape, standing on the strip at x: its
 * doors (the game's door, ExtObjDoorTiles; the boss door, DATA_0DC318, two
 * by three), a keyhole (sprite $0E: tile $EB over $FB), a goal sphere
 * (sprite $4A: its 16 x 16 by SprTilemap), a switch palace's switch */
static void room_ends(const Smw* s, Pic p, const SmwLevelLayout* l, const SmwState* st, const uint8_t* vram, const uint8_t* wram, int len) {
	int bottom = l->stripY + 1;
	for (int i = 0; i < st->nDoors; ++i) {
		int d = st->door[i];
		if (d & SMW_BOSS_DOOR) {
			int x = strip_x(l, (d & 0xFFF) * 16 + 16, len) - 16;
			for (int q = 0; q < 6; ++q) {
				int n = rb(s, BOSS_DOOR + (uint32_t) q);
				map16(s, p, map16_table(s, wram, n), n, vram, wram, x + (q & 1) * 16, bottom - 48 + (q >> 1) * 16, 1, false);
			}
		} else {
			int x = strip_x(l, d * 16 + 8, len) - 8;
			map16(s, p, MAP16_COMMON, M16_DOOR_TOP, vram, wram, x, bottom - 32, 1, false);
			map16(s, p, MAP16_COMMON, M16_DOOR_TOP + 1, vram, wram, x, bottom - 16, 1, false);
		}
	}
	int page, pal;
	if (st->keyhole >= 0) {
		int x = strip_x(l, st->keyhole * 16 + 4, len) - 4;
		spr_look(s, 0x0E, &page, &pal);
		spr8(s, p, vram, wram, 0xEB, page, pal, x, bottom - 16);
		spr8(s, p, vram, wram, 0xFB, page, pal, x, bottom - 8);
	}
	if (st->sphere >= 0) {
		int x = strip_x(l, st->sphere * 16 + 8, len) - 8;
		int tile = rb(s, SPR_TILEMAP + rb(s, SPR_TILEMAP_OFFSET + 0x4A));
		spr_look(s, 0x4A, &page, &pal);
		for (int q = 0; q < 4; ++q) spr8(s, p, vram, wram, tile + (q & 1) + (q >> 1) * 16, page, pal, x + (q & 1) * 8, bottom - 16 + (q >> 1) * 8);
	}
	if (st->swAt >= 0) draw_block(s, p, strip_x(l, st->swAt * 16 + 8, len) - 8, bottom - 16, st->swColour, false);
}

/* the reserve item as the game draws it in its box (a sprite: the 16 x 16
 * at its tile of graphics file 00, in its palette) */
static void item(const Smw* s, Pic p, int reserve, int x, int y) {
	int tile = rb(s, ITEM_BOX_TILES + (uint32_t) reserve - 1) & 0x7F;
	int pal = reserve == 3 ? 2 : (rb(s, ITEM_BOX_PROPS + (uint32_t) reserve - 1) >> 1) & 7;
	if (pal > 5) pal = 0;
	for (int q = 0; q < 4; ++q) gfx_tile(p, s->items[tile + (q & 1) + (q >> 1) * 16], s->sprcol[pal], x + (q & 1) * 8, y + (q >> 1) * 8, false, false, false);
}
bool smw_item_pixels(const Smw* s, int reserve, uint32_t* px) {
	memset(px, 0, 16 * 16 * sizeof *px);
	if (reserve < 1 || reserve > 4 || !s->art) return false;
	item(s, pic(px, 16, 16), reserve, 0, 0);
	return true;
}

static void status(const Smw* s, Pic p, const SmwState* st, const SmwLook* look, const uint8_t* vram, const uint8_t* wram, int bx, int by, int rx);
/* SMW-17: the run meter, 58 x 8 from (x, y): an arrow each $10, the P at $70 (the take-off) */
static void run_meter(const Smw* s, Pic p, const SmwState* st, int x, int y) {
	uint32_t on[4], off[4];
	for (int i = 0; i < 4; ++i) on[i] = s->sbcol[SP_LIGHT][i], off[i] = i ? dark(on[i]) : 0;
	for (int i = 0; i < 6; ++i) l3k(s, p, S_ARROW, st->run >= (i + 1) * 0x10 ? on : off, x + i * 8, y, 1, false, false);
	l3k(s, p, S_P, st->run >= 0x70 ? on : off, x + 50, y, 1, false, false);
}
void smw_draw_level(const Smw* s, const SmwLevelLayout* l, const SmwState* st, const SmwLook* look, const uint8_t* vram, const uint8_t* wram, uint32_t* px) {
	Pic p = pic(px, l->w, l->h);
	backdrop(s, p, look, true, vram, wram);
	int oy = l->oy, pw = l->pw, mx = l->mx;
	int tl, tr;
	tabs(s, p, mx, oy + 8, st, look, &tl, &tr);
	totals_tab(s, p, oy + 8, tl, tr, st, look);
	/* the strip, the level's exits at its end */
	panel(s, p, mx, oy + STRIP_Y, pw, 64, look, 1);
	if (strip_shown(st)) {
		int len = st->screens * 256;
		fill(p, l->stripX0, l->stripY, l->stripX1 - l->stripX0 + 1, 1, line_colour(s, look));
		fill(p, l->stripX0, l->stripY - 3, 1, 3, line_colour(s, look));
		if (st->midway >= 0) {
			int mx = strip_x(l, st->midway * 16, len);
			posts(s, p, vram, wram, 0, mx, l->stripY + 1);
			if (!st->midwayHit) { /* the tape, as the game builds it: the left post with its bit, the tape across the gap */
				map16(s, p, MAP16_COMMON, M16_MIDWAY_POST, vram, wram, mx - 24, l->stripY + 1 - 32, 1, false);
				map16(s, p, MAP16_COMMON, M16_MIDWAY_TAPE, vram, wram, mx - 8, l->stripY + 1 - 32, 1, false);
			}
		}
		room_ends(s, p, l, st, vram, wram, len);
		if (st->goal >= 0) {
			int gx = strip_x(l, st->goal * 16, len);
			posts(s, p, vram, wram, 1, gx, l->stripY + 1);
			goal_tape(s, p, vram, wram, gx - 12, l->stripY - 20);
		}
	}
	const SmwLevel* cur = by_translevel(s, st->translevel);
	if (cur && cur->hasExit) {
		int ex = mx + pw - 40;
		draw_star(s, p, ex, oy + STRIP_Y + 12, !st->exitFound);
		if (cur->secret) draw_key(s, p, ex - 4, oy + STRIP_Y + 34, !st->secretFound);
	}
	/* the Dragon Coins of this visit: the game's own big coin, dark until taken */
	if (l->coinPW) panel(s, p, l->coinPX, oy + COINS_Y, l->coinPW, 64, look, 1);
	for (int i = 0; i < l->coins; ++i) {
		int cx = l->coinX + i * l->coinStep;
		map16(s, p, MAP16_COMMON, M16_COIN, vram, wram, cx, oy + COINS_Y + 16, 1, i >= st->dragon);
		map16(s, p, MAP16_COMMON, M16_COIN + 1, vram, wram, cx, oy + COINS_Y + 32, 1, i >= st->dragon);
	}
	/* the status: the game's own status bar as it has it on screen now (its
	 * layer 3 rows 2 and 3, columns 2 to 29, in its colours), less the
	 * reserve box (the game screen's own: SMW-8), in the same places; the
	 * run meter where the lives were (they're in the top tab) */
	panel(s, p, mx, oy + 184, pw, 64, look, 1);
	int bx = mx + pw / 2 - 112, by = oy + 184 + 24;
	if (!look->statusApart) status(s, p, st, look, vram, wram, bx, by, bx - SMW_METER_IN);
}

/* the status's pieces with the game's bar's column 2, row 2 at (bx, by),
 * the run meter's left at rx */
static void status(const Smw* s, Pic p, const SmwState* st, const SmwLook* look, const uint8_t* vram, const uint8_t* wram, int bx, int by, int rx) {
	for (int row = 1; row <= 4; ++row) {
		for (int col = 2; col <= 29; ++col) {
			bool box = col >= 14 && col <= 17;
			/* (the lives, MARIO over the count, columns 2 to 6: the top tab has them; the run meter goes there: SMW-17) */
			if ((row == 2 || row == 3) && col <= 6) continue;
			/* (the reserve box, rows 1 to 4, only with the game screen's bar left out: SMW-21) */
			if (box ? !look->hideStatus : row == 1 || row == 4) continue;
			const uint8_t* cell = vram + 0xA000 + (row * 32 + col) * 2;
			uint16_t word = (uint16_t) (cell[0] | cell[1] << 8);
			uint32_t c4[4] = { 0 };
			int pal = (word >> 10) & 7;
			for (int i = 1; i < 4; ++i) c4[i] = cg(s, wram, pal * 4 + i);
			l3k(s, p, word & 0x1FF, c4, bx + (col - 2) * 8, by + (row - 2) * 8, 1, word & 0x4000, word & 0x8000);
		}
	}
	if (look->hideStatus && st->reserve >= 1 && st->reserve <= 4) item(s, p, st->reserve, bx + SMW_STATUS_ITEM_X - SMW_STATUS_BAR_X, by + SMW_STATUS_ITEM_Y - 8);
	if (look->runMeter && rx >= 0) run_meter(s, p, st, rx, by + 4);
}
void smw_draw_status(const Smw* s, const SmwState* st, const SmwLook* look, const uint8_t* vram, const uint8_t* wram, uint32_t* px) {
	memset(px, 0, (size_t) SMW_STATUS_W * SMW_STATUS_H * sizeof *px);
	status(s, pic(px, SMW_STATUS_W, SMW_STATUS_H), st, look, vram, wram, SMW_STATUS_BAR_X, 8, SMW_STATUS_BAR_X - SMW_METER_IN);
}


void smw_draw_mario(const Smw* s, const uint8_t* vram, const uint8_t* wram, uint32_t* px) {
	if (wram[RAM_MODE] == 0x0E) {
		/* on the overworld, the map's own little Mario (or Luigi) as the game
		 * draws him now, walking, on Yoshi: the eight 8 x 8 entries it writes
		 * for the player at OAM $029C on (Luigi's the next eight; the owner,
		 * Dec 3, 2026), their bottom on the picture's, their left on its */
		for (int i = 0; i < 16 * 32; ++i) px[i] = 0;
		const uint8_t* oam = wram + 0x0200;
		const uint8_t* size = wram + 0x0420;
		int first = 0x9C / 4 + (wram[RAM_PLAYER] & 1) * 8, x0 = 1 << 20, y1 = -1;
		for (int e = first; e < first + 8; ++e) {
			int y = oam[e * 4 + 1];
			if (y >= 0xE0) continue;
			int x = oam[e * 4] | (size[e] & 1) << 8, n = size[e] & 2 ? 16 : 8;
			x0 = MIN_(x0, x), y1 = MAX_(y1, y + n);
		}
		if (y1 < 0) return;
		for (int e = first + 7; e >= first; --e) { /* (the lower entries over the higher) */
			int y = oam[e * 4 + 1];
			if (y >= 0xE0) continue;
			int x = oam[e * 4] | (size[e] & 1) << 8;
			bool big = size[e] & 2;
			int tile = oam[e * 4 + 2], attr = oam[e * 4 + 3], pal = (attr >> 1) & 7;
			bool hf = attr & 0x40, vf = attr & 0x80;
			for (int q = 0; q < (big ? 4 : 1); ++q) {
				int qx = q & 1, qy = q >> 1;
				if (hf && big) qx ^= 1;
				if (vf && big) qy ^= 1;
				int t = ((tile & 0xF0) + ((tile + (q & 1)) & 0x0F) + (q >> 1) * 16) & 0xFF;
				const uint8_t* d = vram + 0xC000 + (attr & 1) * 0x2000 + t * 32;
				for (int ty = 0; ty < 8; ++ty) {
					for (int tx = 0; tx < 8; ++tx) {
						int b = 7 - tx;
						int c = ((d[ty * 2] >> b) & 1) | ((d[ty * 2 + 1] >> b) & 1) << 1 | ((d[16 + ty * 2] >> b) & 1) << 2 | ((d[17 + ty * 2] >> b) & 1) << 3;
						if (!c) continue;
						int X = x + qx * 8 + (hf ? 7 - tx : tx) - x0, Y = 31 - (y1 - 1 - (y + qy * 8 + (vf ? 7 - ty : ty)));
						if (X >= 0 && X < 16 && Y >= 0 && Y < 32) px[Y * 16 + X] = cg(s, wram, 0x80 + pal * 16 + c);
					}
				}
			}
		}
		return;
	}
	/* in a level the game turns him as he faces ($76: 1 right; his tiles face left) */
	bool flip = wram[RAM_MODE] == 0x14 && wram[0x76] == 1;
	/* two 16 x 16 sprites, tiles 00 and 02 of the sprites' first page
	 * (video RAM $6000), the player's own palette (colours $80 on) */
	for (int i = 0; i < 16 * 32; ++i) px[i] = 0;
	for (int part = 0; part < 2; ++part) {
		for (int q = 0; q < 4; ++q) {
			int tile = part * 2 + (q & 1) + (q >> 1) * 16;
			const uint8_t* t = vram + 0xC000 + tile * 32;
			for (int ty = 0; ty < 8; ++ty) {
				for (int tx = 0; tx < 8; ++tx) {
					int b = 7 - tx;
					int c = ((t[ty * 2] >> b) & 1) | ((t[ty * 2 + 1] >> b) & 1) << 1 | ((t[16 + ty * 2] >> b) & 1) << 2 | ((t[17 + ty * 2] >> b) & 1) << 3;
					if (!c) continue;
					/* colours $86 on are the player's own, sent to the screen each
					 * frame from the ROM's table the game points at ($0D82) */
					uint16_t v = c >= 6 ? rw(s, (uint32_t) (wram[RAM_PLAYER_COLOURS] | wram[RAM_PLAYER_COLOURS + 1] << 8) + (uint32_t) (c - 6) * 2)
					                    : (uint16_t) (wram[RAM_PALETTE + (0x80 + c) * 2] | wram[RAM_PALETTE + (0x80 + c) * 2 + 1] << 8);
					int X = (q & 1) * 8 + tx;
					if (flip) X = 15 - X;
					px[(part * 16 + (q >> 1) * 8 + ty) * 16 + X] = colour(v);
				}
			}
		}
	}
}
