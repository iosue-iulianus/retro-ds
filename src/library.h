#ifndef RETRODS_LIBRARY_H
#define RETRODS_LIBRARY_H

#include "config.h"

#include <stdbool.h>
#include <stddef.h>

/* Shows the game list (rescanned from cfg->romDir every time it opens).
 * Returns true with the chosen ROM in outPath, or false to quit the app. */
bool library_run(Config* cfg, char* outPath, size_t outSize);
/* The next library_run opens at Settings > Integrations, RetroAchievements'
 * sign-in (a game closed from its achievements page to sign in, #84). */
void library_open_integrations(void);

/* The next library_run opens in the games, not on the consoles (#269): a
 * frontend's game was there first. */
void library_open_in_games(void);

/* Words in the list's glass pill along the top of a screen, and what A does in
 * the hint pill at its bottom right, both this much there (0 to 1): for the
 * scene between a game's start and the game (blow.c). Then its pictures let go. */
void library_glass_words(int scr, const char* words, const char* hintA, float much);
void library_glass_words_end(void);

#endif
