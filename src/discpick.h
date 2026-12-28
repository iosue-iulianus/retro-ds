/* Which of the games under one number (#263; docs/games/dreamcast.md,
 * DC-19): Resident Evil 2's two printed discs side by side, LEON and CLAIRE
 * under them, and when each was last played. */
#ifndef RETRODS_DISCPICK_H
#define RETRODS_DISCPICK_H

#include "config.h"
#include "discset.h"

/* Asked and waited for, over the page or the list, as page_ask: the disc, 1
 * or 2, or 0 when it's put off. about: the game's name in the list, for the
 * log. code: the game's, for its logo (a disc with no picture). */
int disc_pick(const Config* cfg, const DiscSet* s, const char* about, const char* code, void (*behind)(int scr), void (*other)(int scr));

#endif
