/* Super Mario World 2: Yoshi's Island's second screen
 * (docs/games/yoshis-island.md, YI-1 and on): read from the game's memory
 * and battery save; every piece of art is the game's own drawing, taken on
 * a hidden core copy (YI-7) and put together here. Nothing here writes to
 * the game being played (a tap presses its buttons: game_yi.c, YI-15). */
#ifndef RETRODS_YI_H
#define RETRODS_YI_H

#include "emu.h"
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define YI_FW 256  /* the game's picture */
#define YI_FH 224
#define YI_STAGES 72 /* 6 worlds x 12 slots (8 levels, the Extra, the Bonus, two the game marks itself) */
#define YI_ITEMS 27
#define YI_GLYPH_PLATES 16 /* the glyph run's pictures (YI-7) */
#define YI_PANEL_H 112    /* a world panel's picture: the top of the map screen */

/* the game (USA 1.0, D138F224; USA and Asia Rev 1, CF98DDAA: its code
 * moved about, its memory the same): the one place that says so */
bool yi_is(const char* gameCode);
/* Rev 1 (its code's own addresses: YI-18) */
bool yi_rev1(const char* gameCode);

/* What the game is doing, from its work RAM */
typedef struct {
	int mode;          /* $0118 */
	bool map;          /* the world map (YI-2) */
	bool level;        /* in a level (YI-6) */
	int world;         /* 0 to 5 */
	int stage;         /* $021A: 0 to 71 */
	int cursor;        /* the map's cursor, 0 to 11 */
	int file;          /* 0 to 2 */
	int stars;         /* as the pause screen counts them (the counter / 10) */
	int red, flowers, lives, coins;
	uint8_t items[YI_ITEMS];
	uint8_t open[YI_STAGES];  /* $0222: $00 not open, $01 beaten, $80 the one it's on */
	int pause;         /* $0B0F: 0 playing; $01 fading out, $02 to $0A black, $0B fading in, $0C to $12 the pause screen coming, $13 up, $14 an item used; then back down */
	int selBox;        /* $0CF4: the pause bar's box chosen, 1 to 3 */
	int page;          /* $0CF5: the first item the bar shows */
	uint8_t pageItems[3]; /* $0CF6: the items the bar shows */
	bool itemsOff;     /* $0B48: the game has items off here (its boxes crossed out: YI-23) */
	int eggs;          /* $701DF6 (the Super FX's RAM: the battery RAM) / 2: the eggs Yoshi has, 0 to 6 (yi_eggs) */
} YiState;
void yi_state(const uint8_t* wram, size_t n, YiState* out);
/* the pause screen is on the game screen (YI-12): from black to up and back */
bool yi_pause_screen(const YiState* st);
/* the eggs Yoshi has (YI-6), from the battery RAM (the Super FX's, where the game keeps them) */
int yi_eggs(const uint8_t* sram, size_t n);
/* the PAUSE title's box on the game's picture (YI-12) */
#define YI_TITLE_X 60
#define YI_TITLE_Y 16
#define YI_TITLE_W 136
#define YI_TITLE_H 38

/* A file of the battery save, as the game's own save routine writes it */
typedef struct {
	bool used;         /* its checksum adds up */
	int lives;
	uint8_t score[YI_STAGES]; /* bit 7 beaten, bits 0 to 6 the best score */
	uint8_t items[YI_ITEMS];
} YiFile;
bool yi_file(const uint8_t* sram, size_t n, int f, YiFile* out);

/* ---- the hidden copy's runs (YI-7). Each takes an Emu opened with a
 * battery save made for it (yi_art_save) or a copy of the player's, never
 * the player's own file; pictures are ABGR8888, YI_FW wide. False: the
 * game didn't get where it should (a new file, another ROM) */
/* the art run's battery save: every world open, the items, written to path */
bool yi_art_save(const char* path);
/* YI-13: the title's logo, RGBA (malloc'd), from two runs on free core
 * copies; NULL if not made */
uint8_t* yi_title_logo(const char* rom, int* w, int* h, volatile bool* cancel);
/* the glyph plates: YI_GLYPH_PLATES pictures of YI_FH lines. chalk (may
 * be NULL): called on the run's thread once the pictures yi_new_chalk
 * needs are in out (YI-24: the second screen's "Loading . . ." meanwhile) */
bool yi_run_glyphs(Emu* e, uint32_t* out, void (*chalk)(const uint32_t* out, void* ctx), void* ctx);
/* the player's world panels: for each world the game has opened, its panel
 * with the levels' pictures and with their scores, YI_PANEL_H lines each,
 * world w's at out + (w * 2 + view) * YI_FW * YI_PANEL_H; *worlds: a bit a
 * world drawn. file: the game's file, 0 to 2; world `first` first, and
 * each world's done(w, ctx) as soon as it's drawn (may be NULL) */
bool yi_run_panels(Emu* e, int file, int first, const void* state, uint32_t* out, int* worlds, void (*done)(int w, void* ctx), void* ctx);

/* ---- the pages (YI-2 to YI-6, YI-9), drawn at the screen's size */
typedef struct Yi Yi;
/* glyphs: the glyph run's plates (copied); NULL if they don't check out */
Yi* yi_new(const uint32_t* glyphs);
void yi_free(Yi* y);
/* YI-24: the chalk alone, from a run's first pictures (yi_run_glyphs'
 * chalk callback); NULL if they don't check out. Only for yi_draw_loading */
Yi* yi_new_chalk(const uint32_t* glyphs);
/* "Loading . . ." in the game's chalk letters: its characters (spaces
 * too), and the page with the first `shown` of them written, over the
 * chalkboard (chalk) or black */
int yi_loading_len(void);
void yi_draw_loading(const Yi* y, bool chalk, int shown, int w, int h, uint32_t* px);
/* the player's panels (from yi_run_panels), copied */
void yi_set_panels(Yi* y, const uint32_t* panels, int worlds);
bool yi_has_panels(const Yi* y);

/* a level's best run (YI-10): stars, red coins, flowers; 0xFF: none */
typedef struct {
	uint8_t stars, red, flowers;
} YiRun;

typedef struct {
	bool chalk;        /* YI-9: the chalkboard, else black */
	int world;         /* the panel's world (a tab) */
	bool scores;       /* the panel's scores (SCORE), else the levels */
	int card;          /* the level the card is for, its slot 0 to 9 (-1: none) */
	int hand;          /* the game's cursor on the panel shown, 0 to 11 (-1: not this world) */
	int tab;           /* YI-20: the game's cursor on its world tabs, 0 to 5 (-1: not there) */
	bool start;        /* YI-15: the START plate (the game's world shown, a level under its cursor) */
	bool items;        /* YI-6: the level page's paused layout (the items over the tally), switched while the game is black */
} YiView;

/* where things are on a page, for taps: screen pixels */
typedef struct {
	int tab[6][4];     /* x, y, w, h (w 0: not shown) */
	int slot[10][4];
	int score[4];
	int start[4];      /* YI-15 */
	int panel[4];      /* where the panel is: x, y, w, h */
	int tap[4];        /* YI-22: where Tap! goes (yi_tap_word's picture, at the panel's scale) */
	int item[YI_ITEMS][4]; /* YI-23: the level page's item boxes while paused, by place in the game's list (w 0: not shown) */
	int bar[3][4];     /* YI-23: the strip's three boxes */
	int barAt[3];      /* their places in the game's list */
} YiHits;
#define YI_PAN_W 229   /* the panel, cut out of the map's picture */
#define YI_PAN_H 91
/* YI-14: the game's own panel, live, from its picture (fb, 256 wide), cut
 * out as the drawn one is (YI_PAN_W x YI_PAN_H); on the chalkboard the
 * black round it see-through */
void yi_live_panel(const uint32_t* fb, int fbW, bool chalk, uint32_t* out);

/* YI-22: "Tap!": its size, and its picture into out (w x h, ABGR8888; NULL: the size only) */
void yi_tap_word(const Yi* y, uint32_t* out, int* w, int* h);
/* The overworld page (YI-2): w x h screen pixels into px (ABGR8888) */
void yi_draw_map_page(const Yi* y, const YiState* st, const YiFile* f, const YiRun* runs, const YiView* v, int w, int h,
                      uint32_t* px, YiHits* hits);
/* YI-14: the game screen's map without its panel: the picture's top
 * YI_COVER_H lines made from the game's own (fb, 256 wide): black, the
 * scroll's rolls carried up under where the panel was, the paper between
 * them, and the logo (YI-13's, RGBA, lw x lh; NULL: none) without its top
 * line on the paper */
#define YI_COVER_H 106
/* top: the paper's top, kept (0: found from the rolls, and set) */
void yi_map_cover(const uint32_t* fb, int fbW, const uint8_t* logo, int lw, int lh, int* top, uint32_t* out);
/* YI-17: the game's wipes: each picture row's black reach from the left
 * into left, and from the right into right (0 to 255; left 255: all
 * black), YI_FH entries each. YI_WIPE_STEP: things standing in the black
 * are passed over (a level's start); YI_WIPE_BOTH: from both sides (the
 * star after a door or pipe), else right is 0; YI_WIPE_SMOOTH: each row
 * the middle of five */
#define YI_WIPE_STEP 1
#define YI_WIPE_BOTH 2
#define YI_WIPE_SMOOTH 4
void yi_wipe_profile(const uint32_t* fb, int fbW, int h, int flags, uint8_t* left, uint8_t* right);
/* The level page (YI-6); hits: its item boxes (YI-23) */
void yi_draw_level_page(const Yi* y, const YiState* st, const YiFile* f, const YiView* v, int w, int h, uint32_t* px, YiHits* hits);

#endif
