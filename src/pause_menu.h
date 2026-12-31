/* The pause menu (pause_menu.c), split out of the play session (game.c,
 * #103): its pages, rows, buttons, the screens it opens (cheats, patches,
 * overlays, the colour picker, the bug report's note, the achievements) and
 * the card after a screenshot or a clip, drawn and driven from the loop.
 * What the two share; internal to them. A change to pause_menu.c alone runs
 * the theme check and the menu's cases (tools/regress_changed.py's MENU and
 * menu_cases); to game.c or this header, every case with whole soaks. */
#ifndef PAUSE_MENU_H
#define PAUSE_MENU_H

#include "cheats.h"
#include "config.h"
#include "emu.h"
#include "game.h"
#include "modules.h"
#include "paths.h"
#include "ui.h"
#include <SDL.h>
#include <stdbool.h>
#include "discset.h"

#include <stddef.h>
#include <stdint.h>

/* ---- the menu's (pause_menu.c), used by the loop */

enum MenuItem { M_RESUME, M_CHEATS, M_PATCHES, M_ACH, M_SHOT, M_SWAP, M_SCALE, M_LCD, M_OVERLAY, M_FPS, M_SAVE, M_LOAD, M_RESTART, M_LIBRARY, M_EXIT, M_FRAMEBUF, M_LOGO, M_MATCH, M_REWIND, M_AUTOSAVE, M_AUTOLOAD, M_BUG, M_SLOT, M_FF, M_COLOR, M_GHOST, M_BUTTONS, M_PIXLOGO, M_UNDO, M_CLIP, M_DISC };
#define PAGE_ITEMS 16 /* buttons on a page */
enum UndoKind { UNDO_NONE, UNDO_LOAD, UNDO_SAVE, UNDO_DISC };
extern enum UndoKind undoKind; /* what Undo in the menu would undo (user_undo) */
/* Six pages, switched with L1/R1 or the tabs: Game holds buttons
 * (actions); the other five are rows of settings (docs/MENUS.md), the same
 * categories as the game list's Settings, each changed for this game (A) or
 * for all games (Y), kept in states/<game>.cfg or states/prefs.cfg. */
#define N_PAGES 7
enum { PG_GAME, PG_SCREENS, PG_LOOK, PG_CONTROLS, PG_FF, PG_SYSTEM, PG_THISGAME };
/* (This game: a game's own settings, SMW-20; its tab only for a game that
 * has some, second after Game) */
extern int pages[N_PAGES][PAGE_ITEMS], pageLen[N_PAGES];
#define ROW_MAX 16 /* settings on a page */
extern const char* rowKeys[N_PAGES][ROW_MAX]; /* a settings page's rows: the settings' keys, or "@name" for a button that opens something */
extern int rowN[N_PAGES];

/* A game on more than one disc (#259, game.c's): the set (NULL: no Change
 * disc for this game), the disc that's in, and changing it as the player
 * asks (Undo goes back); stateWhy: why the last state wasn't loaded, ""
 * when there's nothing better to say than that. */
extern const DiscSet* discSet;
extern int discIn;
bool user_disc(int disc);
extern char stateWhy[200];
extern int stateSlot; /* the save slot (0-9) Save State and Load State use */
extern bool menuOpen;
/* The card after a screenshot or a clip saved from the menu (card_open) */
typedef struct {
	bool open, video;
	char path[1400];
	int w, h;
	double seconds;
	SDL_Texture* tex[2];
} MenuCard;
extern MenuCard card;
extern unsigned char* cardPx; /* the picture waiting for its card (half size, RGBA) */
extern int cardPxW, cardPxH;
extern bool shotCard, clipCard, clipPreview; /* a card wanted for this screenshot / clip; the clip's picture to take */
extern bool ignorePointerUp; /* the tap that opened the menu */
extern char menuNote[200];
static const SDL_Color C_TEXT = { 236, 236, 244, 255 };

extern Cheats cheats;
extern bool cheatsOpen;
/* the patches (GEN-9): as chosen, as the game started, the folder, a restart for them */
extern PatchChoice patchChoice, patchStarted;
extern char patchDir[1024];
extern bool patchReload, patchReloadNext, patchHandoffNext;
extern char patchHandoff[1100];
extern bool patchesOpen;
/* the bug report's note */
extern bool noteOpen;
extern char noteText[241];
extern int pickWhich; /* the colour picker: 0 inner, 1 outer; -1 closed */
extern char gameKeys[48][40]; /* the keys states/<game>.cfg holds */
extern int nGameKeys;
/* the icon beside an OSD message (osd_icon) */
enum { PI_NONE = -1, PI_PLAY, PI_RESTART, PI_SAVE, PI_LOAD, PI_UNDO, PI_KEY, PI_CAMERA, PI_CLIP, PI_TROPHY, PI_GRID, PI_POWER, PI_DISC };
extern int osdIcon;
extern char osdIconFor[256];

void slot_pick_newest(void);
void slot_pic_path(const char* state, char* out, size_t n);
void slot_pics_dirty(void);
void slot_pics_free(void);
void menu_textures_free(void);
void slot_pic_write(const char* state, bool whole);
int battery_percent(void);
void set_page(int page);
uint32_t pick_rgb(void);
void ovl_close_all(void);
bool game_has(const Setting* st);
void osd_icon(int id);
void pause_icon(int scr, int id, SDL_Rect b, int size, SDL_Color fg, SDL_Color bg);
void draw_menu(void);
void note_open(bool fromBar);
void note_poll(void);
void note_done(bool keep);
void open_menu(void);
void card_close(void);
void card_open(const char* path, bool video, double seconds);
void clip_item(void);
void menu_haptics(void);
bool menu_touch(Pointer p, enum GameExit* exitTo);
bool menu_pad(bool comboOpened, bool wasMenu, bool back, SDL_AudioDeviceID audio, enum GameExit* exitTo, bool* done);

/* ---- the loop's (game.c), used by the menu */

extern bool aheadReady; /* the frame buffer's worker has the next frame emulated */
extern int texW, texH;
extern SDL_Texture* logoTex[2];
extern char overlayMode[2][32];
extern int logoW, logoH;
extern int mapShownIdx;
extern float barShown; /* the quick bar: 0 hidden .. 1 all the way up */
extern bool stateWarned; /* (the last load's note is up: callers' "loaded" notes wait) */
extern StateFileKind stateLoadKind; /* (what the last state_load found: why it failed) */
extern bool shotPending; /* Take Screenshot: capture the next frame drawn */
/* settings in layers (docs/MENUS.md): uniCfg the settings for all games */
extern Config uniCfg;
extern const char* const gameHeader;
extern const char* const prefsHeader;

void bug_reset(void);
void bar_close(void);
uint32_t hex_rgb(const char* h);
bool state_save(const char* path);
bool user_save(const char* path);
bool user_load(const char* path);
bool user_undo(void);
bool bug_report(char* out, size_t outSize);
bool bug_finish(const char* note, char* out, size_t outSize);
void save_prefs(void);
void game_keys_reload(void);
void write_setting(const char* path, const char* header, const Config* c, const Setting* st);
void game_setting_rows(const GameModule* m, bool twoScreens, const char* keys[N_PAGES][ROW_MAX], int n[N_PAGES]);
void prefs_file(char* out, size_t n);
void commit_current(const char* key);
void setting_applied(const Setting* st);
bool save_clip(void);
void rebuild_textures(void);

#endif
