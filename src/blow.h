/* Blow on the cartridge (#268; docs/MENUS.md): once in a while a Super Nintendo
 * game "doesn't start". Between the start animation and its band: an old
 * television comes on to nothing, the cartridge comes back up, and a blow into
 * the microphone (mic.c, whose rules come first) sends it in again. wipe.c plays
 * it: the game has loaded behind it, and the band waits while blow_holds. */
#ifndef RETRODS_BLOW_H
#define RETRODS_BLOW_H

#include "config.h"
#include "ui.h"

#include <stdbool.h>

/* The button code on a game's page was entered: the start to come has it, whatever the odds */
void blow_ask_for(void);
/* A game is starting: does it come this time? Call before console_launch_begin,
 * which then has the cartridge alone when no animation is chosen. */
bool blow_begin(const Config* c, const char* rom, bool fromList);
/* the start animation is over: the band waits (true) until the scene is, or was skipped */
bool blow_holds(void);
/* it's on, until blow_end: drawn on both screens in place of the start's console. cut: as
 * console_launch_draw's */
bool blow_on(void);
void blow_draw(const float cut[2]);
/* how much of RetroDS's logo is there: 0 to 1 */
float blow_logo(void);
/* a touch, anywhere: skips it */
void blow_touched(void);
/* Android's own question is up: RetroDS isn't being left */
bool blow_asking(void);
/* over, however the start ended: the microphone closed, the network let go */
void blow_end(void);

#endif
