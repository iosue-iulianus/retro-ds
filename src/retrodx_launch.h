/* RetroDX's launch animation (#130): when RetroDS starts a game that plays
 * in RetroDX (NFL 2K5, #128), the top screen plays RetroDX's own start in
 * place of the band (wipe.c), labelled beta, about 3.2 s:
 *
 *   0.2 to 0.5 s  the list's top screen (the game's art) fades to black
 *   0.5 to 0.9 s  RetroDS's logo glides from where the list drew it (Settings'
 *                 logo size: Large, Medium, Small) to the middle, growing to
 *                 its full size; with the logo Off it comes in, in its place,
 *                 as the art fades
 *   0.96 s on     the green paint sprayed on stroke by stroke, never faded in:
 *                 the underline, the X over the D and S boxes, "DX"; each
 *                 stroke's drips grow down after it; "beta" under DX; a hold
 *
 * The motion is the owner's mockup's (the workspace's ui-mockups/retrodx-launch/,
 * Dec 13, 2026). Drawn here from the paint and a map of its strokes
 * (retrodx_launch_data.c, tools/make_retrodx_launch.py): each stroke shown
 * by a mask growing along it, with a soft leading edge and a little mist.
 * Laid out on the Duo's top screen and scaled to the screen it's on.
 *
 * Game start animation (App Appearance) Off: no animation (rdx_launch_start
 * says so). In a scripted run it's off unless game_start_animation_test is
 * on, as the band's is; RETRODS_RETRODX_LAUNCH=1 then plays it for any game
 * started from the list, which doesn't start (look and the suite reach it
 * without NFL 2K5 in the list: library.c). */
#ifndef RETRODS_RETRODX_LAUNCH_H
#define RETRODS_RETRODX_LAUNCH_H

#include "config.h"

#include <stdbool.h>

/* A game that plays in RetroDX was chosen on the list. The list's frame
 * drawn next is kept as the picture the animation starts from (drawn
 * without RetroDS's logo, which glides from where it was). False: no
 * animation (Game start animation is Off): hand over at once. */
bool rdx_launch_start(Config* c);
/* the list draws this frame without RetroDS's logo (it's the animation's now) */
bool rdx_launch_brand_hidden(void);
/* the list's frame now drawn is the one to keep: call before presenting
 * it, then draw the animation's first frame in its place */
bool rdx_launch_snapshot_due(void);
void rdx_launch_snapshot(void);
/* Playing, holding or waiting to be stopped (from the snapshot on) */
bool rdx_launch_active(void);
/* One frame: the top screen, and the list as it was kept on the other
 * (draw the first start's setup over it). After ui_clear, then present;
 * past the end, the finished logo. */
void rdx_launch_draw(void);
/* The paint is done: the handoff may go now (by then at the latest) */
bool rdx_launch_painted(void);
/* Keep the finished logo past the end (the first start's setup, #128), or let it end */
void rdx_launch_hold(bool on);
/* The animation is over and not held: hand over. Go on drawing it (its
 * last frame) until RetroDX's window covers RetroDS, then rdx_launch_stop. */
bool rdx_launch_done(void);
void rdx_launch_stop(void);
/* The test hook (RETRODS_RETRODX_LAUNCH=1, game_start_animation_test on) */
bool rdx_launch_test(const Config* c);

#endif
