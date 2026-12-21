/* The second screens RetroDS draws itself, split out of the play session
 * (game.c): Super Metroid's (game_sm.c) and A Link to the Past's
 * (game_alttp.c). What they and game.c share; internal to the three. */
#ifndef GAME_SCREENS_H
#define GAME_SCREENS_H

#include "alttp.h"
#include "config.h"
#include "emu.h"
#include "modules.h"
#include "paths.h"
#include "profiles.h"
#include "smmap.h"
#include "smw.h"
#include "yi.h"
#include "ui.h"
#include <SDL.h>
#include <stdbool.h>
#include <stdint.h>

/* ---- game.c's, used by the second screens */
extern Config* cfg;
extern Emu emu;
extern bool debug;           /* RETRODS_DEBUG */
extern uint64_t frameCount;
extern GamePaths gp;
extern bool hudHide;         /* the profile's hide rectangles are covered now (SM-6) */
extern const char* romPath;  /* the game's ROM */
extern int picW, picH;       /* the game's picture as shown (256 x 224 or 239) */
#define SHADER_ON (cfg->shader != SH_OFF)
int game_screen(void);       /* the screen the game is on */

/* save states' RetroDS block (game.c) */
struct Blob { uint8_t* p; size_t n, cap; }; /* (Blob: modules.h) */
void blob_add(Blob* b, const void* d, size_t n);
void blob_u32(Blob* b, uint32_t v);
void blob_section(Blob* b, const char* tag, const void* d, size_t n);
uint32_t rd32(const uint8_t* p);
/* a section of a state's block by its tag, for a module's state_load: its data and size, or NULL */
const uint8_t* blob_find(const uint8_t* b, size_t n, const char* tag, uint32_t* size);
/* this session's module (modules.h; game.c): between sessions, one with nothing in it */
extern const GameModule* gm;

/* The second screen's GPU work in the last second, for the slow frames'
 * line (A Link to the Past's map: what it sent to the GPU) */
typedef struct {
	bool on;
	int uploads, made, dropped, dungeon, mostDrawn, drawn;
} MapWork;
extern MapWork mapWork;
void map_work_frame(void); /* a redraw of the map begins */

/* ---- a Dreamcast game's VMU (game_dc.c; issue #171) */
bool dc_vmu_shown(void); /* the game has drawn on its VMU: the second screen shows it (else the logo) */
void draw_dc_vmu(int s);

/* ---- Super Metroid (game_sm.c; src/smmap.c, SM-7 to SM-10) */
extern SmMap* nat;
extern const MapProfile* natProf;
extern bool natShown; /* the second screen shows it (else the logo, SM-4) */
void native_open(const char* rom, const GameModule* m);
void native_free(void);
SDL_Texture* native_texture(int v, int w, int h, SDL_BlendMode blend);
void native_textures(void);
void native_tick(void);
void native_step(void);
void draw_native(int s);
int native_touch(const Pointer* p);

/* ---- A Link to the Past (game_alttp.c; src/alttp.c, ALTTP-1 and on) */
extern Alttp* alt;
extern bool altShown; /* the second screen shows it (else the logo, ALTTP-9) */
extern int altPage;   /* 0 the items screen, 1 the map (ALTTP-1) */
bool alt_no_map(void);     /* no map here: houses, caves, special areas (the logo) */
bool alt_ahead_hold(void); /* ALTTP-14: the title's sword crosses the screens: no run-ahead (#135) */
void draw_logo_at(int s, int dy); /* the game's logo on the second screen, dy down (game.c) */
void alt_open(const char* rom);
void alt_free(void);
void alt_textures(void);
void alt_tick(void);
void alt_step(void);
void alt_sword_load(void);
void alt_state_block(Blob* b);
/* The second screen's own view (which page is up, the zoom, where the
 * player dragged it to), small: into every state's block, but taken from
 * one only when a bug report's replay starts from it (replay_start,
 * tools/replay.py): a replay has to begin on the page the player was on. */
void native_view_block(Blob* b);
void native_view_restore(const uint8_t* d, uint32_t n);
void alt_view_block(Blob* b);
void alt_view_restore(const uint8_t* d, uint32_t n);
void sot_view_block(Blob* b);
void sot_view_restore(const uint8_t* d, uint32_t n);
void alt_state_restore(const uint8_t* d, uint32_t n);
void draw_alt(int s);
void draw_alt_title(int s);
int alt_touch(const Pointer* p);
uint32_t alt_keys(uint32_t keys); /* the game's keys, X taken for the map */

/* ---- Symphony of the Night (game_sotn.c; src/sotn.c, SOTN-2 to 4) */
extern bool sot;      /* the game is Symphony of the Night */
void sot_open(const char* rom);
void sot_free(void);
void sot_restart(void); /* Restart Game: the logo, the map page */
void sot_textures(void);
void sot_tick(void);
bool sot_map_shown(void); /* the map is up (else the logo, SOTN-1) */
void draw_sot(int s);
bool sot_screen_shown(void); /* SotN's map or menu page (else the logo) */
uint32_t sot_keys(uint32_t keys); /* SOTN-6: Start taken, the presses for the game */
bool sot_frozen(void);       /* SOTN-6: the game stopped for the menu page */
bool sot_cover_game(void);   /* SOTN-6: the game screen shows the logo (and no run-ahead: #135) */
int sot_touch(const Pointer* p); /* SOTN-5: tap and pinch zoom, drag */
void draw_logo_in(int s, SDL_Rect area); /* the game's logo filling area (game.c) */
void draw_logo_over(int s, Uint8 alpha); /* the game's logo in its place and at its usual strength (alpha 255; less: coming up), no black behind it (game.c) */

/* ---- Super Mario World (game_smw.c; src/smw.c, SMW-1 to 7) */
extern Smw* mw;
void mw_open(const char* rom);
void mw_free(void);
void mw_textures(void);
void mw_tick(void);
/* SMW-20: the second screen's settings changed: draw it again */
void mw_settings_changed(void);
bool mw_shown(void);  /* the collection page is up (else the logo, SMW-13) */
void draw_mw(int s);
int mw_touch(const Pointer* p); /* SMW-7: a drag scrolls the maps */
uint32_t mw_keys(uint32_t keys);  /* SMW-11: Select held back while the item falls */
void mw_draw_over_game(int s);    /* SMW-11: the item over the game's picture's top */
bool mw_ahead_hold(void);         /* SMW-11: while it falls from one screen into the other: no run-ahead (#135) */
void mw_state_block(Blob* b);
void mw_state_restore(const uint8_t* d, uint32_t n);

/* ---- Yoshi's Island (game_yi.c; src/yi.c, YI-1 to 11) */
extern bool yiOn;
void yi_open(const char* rom);
void yi_close(void);
void yi_textures(void);
void yi_tick(void);
void yi_settings_changed(void);
void yi_cheat_codes(Emu* e); /* YI-18: the sounds turned off, as codes for the core (after the player's cheats) */
void game_cheats_apply(void); /* (game.c) the player's cheats and a game's own codes, again */
bool yi_shown(void);  /* a page is up (else the logo, YI-1) */
void draw_yi(int s);
int yi_touch(const Pointer* p);
bool yi_pause_cover(void); /* YI-12: the game screen shows only the pause screen's title */
bool yi_map_cover_on(void);  /* YI-14: the game screen's map without its panel */
/* #178: the game wants the lower screen: the Toadies' cutscene, and the retry question after it */
bool yi_scene_below(void);
bool yi_ahead_hold(void);    /* the map, the pause screen, a wipe or the Toadies across the screens: no run-ahead (#135) */
void yi_before_frame(uint32_t keys); /* YI-7: the game's state for the panels run, just before a frame */
uint32_t yi_keys(uint32_t keys);     /* YI-15: START's A for the game */
void yi_draw_map_cover(int s, SDL_Rect img);
void yi_state_block(Blob* b);
void yi_state_restore(const uint8_t* d, uint32_t n);

/* ---- Final Fantasy VI (game_ff6.c; src/ff6.c, FF6-2 to 5) */
extern bool f6;       /* the game is Final Fantasy VI */
void ff6_open(const char* rom, const char* code);
void ff6_free(void);
void ff6_textures(void);
void ff6_tick(void);
bool ff6_screen_shown(void); /* the battle windows or the main menu (else the logo) */
bool ff6_cover_game(void);   /* FF6-4: the game screen shows the logo */
bool ff6_ahead_hold(void);   /* battles, the menu, the pictures carried past the game's screen: no run-ahead (#135) */
void ff6_dim_logo(int s);    /* FF6-4: that logo as bright as the game's menu (its fades) */
void ff6_draw_game_cover(int s, SDL_Rect img); /* FF6-2: the battle windows covered */
void draw_ff6(int s);
int ff6_touch(const Pointer* p);   /* FF6-3 */
uint32_t ff6_keys(uint32_t keys);  /* FF6-3: the presses a tap makes */

#endif
