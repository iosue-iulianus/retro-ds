/* A game's own voice as it starts (#263; docs/games/dreamcast.md, DC-22):
 * Resident Evil 2 says its name, read from the player's disc. It begins with
 * the start animation, and the start waits for its last words, so it ends as
 * the game appears. */
#ifndef RETRODS_STARTVOICE_H
#define RETRODS_STARTVOICE_H

#include <SDL.h>
#include <stdbool.h>

/* This disc may be started soon (the question before it is up): its voice is
 * read meanwhile, on a thread. Nothing for a disc without one. */
void startvoice_ready(const char* discPath);
/* The game was chosen and its start is on screen: it's said (as soon as it's read) */
void startvoice_begin(const char* discPath);
/* Must the start wait, with this many seconds of it still to come (the wipe)?
 * A button pressed while it does: the rest isn't said. */
bool startvoice_holds(double wipe);
bool startvoice_on(void);
/* The sound device it's on, for the game to go on with (one at a time on
 * Android); 0: none, open one. what: as it was opened. */
SDL_AudioDeviceID startvoice_take(const SDL_AudioSpec* want, SDL_AudioSpec* what);
/* The start was called off, or the game is over */
void startvoice_stop(void);

#endif
