/* What the play session (game.c) gives every game's second screen
 * (game_sm.c, game_alttp.c, game_sotn.c, game_smw.c, game_yi.c, game_ff6.c,
 * game_dc.c): the settings, the core, the screens, a state's blocks, the
 * logo's draws. Nothing of one game's is here: each game's functions are
 * static in its file, behind its row of the table of game modules
 * (modules.h), and the session calls them through gm. */
#ifndef GAME_SCREENS_H
#define GAME_SCREENS_H

#include "config.h"
#include "emu.h"
#include "modules.h"
#include "paths.h"
#include "profiles.h"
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
/* a page says its lines (ui_shader_over, ui_image_pixels) while this is on: a
 * pattern is laid over them, a CRT shader runs over the finished page (game.c's
 * draw_game; on the game's screen a CRT shader needs no lines said) */
#define SHADER_ON (SHADER_IS_PATTERN(cfg->shader) || ui_crt_page_on())
int game_screen(void);       /* the screen the game is on */

/* save states' RetroDS block (game.c) */
struct Blob { /* (Blob: modules.h) */
	uint8_t* p;
	size_t n, cap;
	bool log; /* for the bug log's state each second, on the game's thread: nothing slow (#220) */
};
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

/* a texture for a second screen's own pictures, on view v (game_sm.c) */
SDL_Texture* native_texture(int v, int w, int h, SDL_BlendMode blend);
/* the colour round a second screen that doesn't fill its screen (game.c: the player's border colour) */
extern SDL_Color borderColor;

/* ---- the game's logo, for the second screens (game.c) */
void draw_logo_at(int s, int dy); /* on the second screen, dy down from its place */
void draw_logo_in(int s, SDL_Rect area); /* the game's logo filling area (game.c) */
void draw_logo_over(int s, Uint8 alpha); /* the game's logo in its place and at its usual strength (alpha 255; less: coming up), no black behind it (game.c) */

/* ---- game.c's and the pause menu's, for the modules */
void game_cheats_apply(void); /* (pause_menu.c) the player's cheats and the module's own codes, given to the core again */
void game_picture_whole(int s, SDL_Rect dst); /* (game.c) the game's picture at dst on screen s, drawn as it is on its own; larger than the screen for a part of it to fill it (the module's shows_picture says when) */
void draw_vmu_at(int s, int x, int y, int k); /* (game_dc.c) the VMU's screen as the game last drew it, k pixels to each of its own; its bare glass until then */
int dc_vmu_dot(int s, int w, int h);         /* (game_dc.c) VMU size's: how many pixels of screen s to each of its own, in w x h */
SDL_Rect game_picture_rect(int s); /* (game.c) where the game's picture is on its screen s */
void game_picture_lines(int s, SDL_FRect src, SDL_Rect dst); /* (game.c) a part of it, smoothed: src as if the picture had 480 lines, whatever it's drawn at */
void game_picture_part(int s, SDL_Rect src, SDL_Rect dst); /* (game.c) a part of the game's picture (src, in its pixels) drawn at dst on screen s */

#endif
