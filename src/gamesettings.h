#ifndef RETRODS_GAMESETTINGS_H
#define RETRODS_GAMESETTINGS_H
/* Settings for this game (#170): the pause menu's settings pages for one
 * game, opened from its page in the game list with no game running. What's
 * changed is kept for that game alone (<state_dir>/<game>.cfg), by the pause
 * menu's rules (docs/MENUS.md). cfg: the settings for all games; rom, code
 * and name: the game's. Returns when the player goes back. */
#include "config.h"

void gamesettings_run(Config* cfg, const char* rom, const char* code, const char* name);

#endif
