/* RetroDC's start animation (#171): when a Dreamcast game is started from
 * the list, the screen it will play on shows RetroDS's logo becoming
 * RetroDC before the game starts, about 6.6 s:
 *
 *   0.2 to 0.5 s  the list's screens fade to black
 *   0.5 to 0.9 s  RetroDS's logo glides from where the list drew it to the
 *                 middle, growing to its full size
 *   0.55 s        the VMU's long power-on beep, a tone made here
 *   1.15 to 2.65  the boxed DS winds in on itself along a tightening
 *                 spiral, three afterimages behind it, and is gone
 *   2.6 to 4.9    an orange dot with a white trail draws the two screens'
 *                 boxes; RETRO fills with orange from its O back to its R
 *   4.75 on       D, C, then "beta" are written in; the boxes swell once
 *   6.6           over: the game starts
 *
 * The motion is the owner's approved mockup's (the workspace's
 * ui-mockups/retrodc-logo/, the dot-trail take, Dec 18, 2026; the start
 * as picked on Dec 19: ui-mockups/dreamcast-171/). Motion only: no swirl
 * is drawn. The art is baked by tools/make_retrodc_launch.py
 * (retrodc_launch_data.c). Laid out on the Duo's top screen and scaled to
 * the screen it's on.
 *
 * Game start animation (Look and Feel) Off: no animation (rdc_launch_start
 * says so). In a scripted run it's off unless game_start_animation_test is
 * on, as the band's is. */
#ifndef RETRODS_RETRODC_LAUNCH_H
#define RETRODS_RETRODC_LAUNCH_H

#include "config.h"

#include <stdbool.h>

/* A Dreamcast game was chosen on the list. The list's frame drawn next is
 * kept as the picture the animation starts from (drawn without RetroDS's
 * logo, which glides from where it was). False: no animation: start the
 * game at once. */
bool rdc_launch_start(Config* c);
/* the list draws this frame without RetroDS's logo (it's the animation's now) */
bool rdc_launch_brand_hidden(void);
/* the list's frame now drawn is the one to keep: call before presenting
 * it, then draw the animation's first frame in its place */
bool rdc_launch_snapshot_due(void);
void rdc_launch_snapshot(void);
/* Playing (from the snapshot on) */
bool rdc_launch_active(void);
/* One frame, on both screens. After ui_clear, then present. */
void rdc_launch_draw(void);
/* The animation is over: start the game, then rdc_launch_stop. */
bool rdc_launch_done(void);
void rdc_launch_stop(void);

#endif
