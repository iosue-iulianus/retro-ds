#ifndef RETRODS_GAME_H
#define RETRODS_GAME_H

#include "config.h"

#include <SDL.h>
#include <stdbool.h>

enum GameExit {
	GAME_QUIT_APP,
	GAME_TO_LIBRARY,
	GAME_RELOAD, /* start the same ROM again (a patch switched on or off, GEN-9) */
	GAME_NOT_OPENED, /* a game given at start (a frontend's) didn't open: the game list, with why (#53) */
	GAME_TO_INTEGRATIONS, /* closed to sign in: the game list at Settings > Integrations (#84) */
};

/* Plays one game until the player exits. fromLibrary adds a "Game list" menu item. */
enum GameExit game_run(Config* cfg, const char* rom, bool fromLibrary);
/* The pause menu's tab pictures (Settings uses them too): the page number, 0 Game, 1 Screens, 2 Look,
 * 3 Controls, 4 Fast forward, 5 System, GAME_ICON_SYSTEM (a toolbox) or GAME_ICON_INTEGRATIONS (a plug).
 * fg is the picture, bg what's behind it. */
#define GAME_ICON_SYSTEM 100
#define GAME_ICON_INTEGRATIONS 101
void game_page_icon(int scr, int icon, SDL_Rect box, SDL_Color fg, SDL_Color bg);
/* A bug report of the app itself, made with no game running (the game
 * list's Settings > System): the device, every setting, the end of the
 * log, the player's note, and the picture at shotPng (the screens as the
 * list had them when the row was chosen: game_app_report_shot says where
 * to put it; none if it isn't there). Zipped as
 * bug-reports/RetroDS-DATE.zip in the data folder; out: its name, or why
 * it failed. A report about a game is the pause menu's (it has the last
 * seconds of play, and replays). */
void game_app_report_shot(const Config* c, char* out, size_t size);
bool game_app_report(const Config* c, const char* note, const char* shotPng, char* out, size_t outSize);
/* states/prefs.cfg: the pause menu's choices and the game list's Performance setting */
void prefs_save(Config* cfg);

#endif
