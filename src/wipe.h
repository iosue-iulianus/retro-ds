/* Starting and closing a game (#95): the RetroDS logo's slanted underline
 * leaves the logo, becomes a tall slanted band across both screens and
 * wipes left to right with the game behind it (the sizzle reels' wipe);
 * closing a game, the same backwards; closing RetroDS, the band wiping
 * right to left, black behind it.
 *
 * Both screens are one plane, in millimetres (each screen's pixels per
 * inch, the gap between them: ui_screen_gap_mm), so the band's slant runs
 * on across the gap. The game loads while the underline falls: its core is
 * opened on a thread of its own (wipe_emu_open) and the band waits, its
 * edge pulsing, until the game's first frame is there. Its colour is the
 * player's Color (red, the logo's, by default).
 *
 * With a console, or a disc or cartridge alone, before the band: #267 and
 * #273, console_launch.h (Wipe, or a device that can't draw them: the band).
 * Setting: game_start_animation (console | disc | wipe | random | none, Off). In a
 * scripted run it's off unless game_start_animation_test is on (look and
 * duo-run pictures of it); then the scripts' ticks go on through it. */
#ifndef RETRODS_WIPE_H
#define RETRODS_WIPE_H

#include "config.h"
#include "emu.h"

#include <SDL.h>
#include <stdbool.h>

/* The game list says where it drew RetroDS's logo this frame (the whole
 * picture's rect on that screen; screen < 0: not drawn), so the underline
 * leaves from where it is and comes back to it. */
void wipe_brand_at(int screen, SDL_Rect logo);
/* where it was last drawn (false: not drawn): RetroDX's launch animation glides it from there (#130) */
bool wipe_brand_where(int* screen, SDL_Rect* logo);
/* RetroDS's logo is to be drawn without its underline now (it's out, as the bar) */
bool wipe_brand_bare(void);
/* The logo's picture without its underline (light: the light theme's), RGBA32, the caller's */
SDL_Surface* wipe_bare_logo(bool light);
/* The band's easing (smooth in and out, t from 0 to 1): RetroDS's other
 * motion uses it too, so it all moves alike (the game list's art, #98) */
float wipe_ease(float t);

/* A game was chosen (on the list: fromList; or sent by a frontend). The
 * time of the press is the load's start (the log's "start:" line). On the list, call it before
 * the frame that's drawn next: that frame is drawn with the bare logo and
 * kept as the picture the band wipes away (wipe_snapshot_due). */
void wipe_start(Config* c, const char* rom, bool fromList);
/* the same, with the game's code: its console starts it (#267), where that can be */
void wipe_start_code(Config* c, const char* rom, const char* code, bool fromList);
/* the list's frame to keep is to be drawn without the game's logo (it glides from there) */
bool wipe_logo_out(void);
/* the list's frame now drawn is the one to keep (call before presenting it) */
bool wipe_snapshot_due(void);
void wipe_snapshot(void);
/* The start was called off (B while the list waited for the game's logo) */
void wipe_cancel(void);
/* An animation is playing (or waiting to) */
bool wipe_active(void);
/* A start with time for the game's own voice (startvoice.h): its console, or its
 * disc alone, which wait for it. Not Wipe, which is 1 s, nor Off */
bool wipe_speaks(void);
/* The whole picture of the start before the wipe (the kept list or black,
 * the band): draw it in place of anything else, then present */
void wipe_draw_full(void);
/* Opens the game's core as emu_open does; while the animation plays, on a
 * thread of its own with the animation drawn meanwhile. */
bool wipe_emu_open(Emu* e, const char* rom, const char* savePath);
/* Something slow of a game's start that needs no drawing, the same way: on a
 * thread, the animation drawn meanwhile (none: done here). Returns when it's done. */
void wipe_beside(void (*work)(void*), void* arg);
/* Between slow steps of a game's start: one frame of the animation, if one is due */
void wipe_pump(void);
/* Before the game's first frame: the animation until the band is up at the left edge */
void wipe_wait_band(void);
/* The game's first frame is run: the wipe is due (false: none, or the
 * animation is off). wipe_play_over_game then plays it at the display's
 * rate, the game held on that frame: draw() draws the game's screens
 * (after ui_clear); it returns with the plain game drawn, not presented. */
bool wipe_wipe_due(void);
void wipe_play_over_game(void (*draw)(void));
/* A frame's wait while an animation plays on the list (the display's rate) */
void wipe_pace(void);

/* The setup's end (#81; the owner, Dec 13, 2026: "the same branded wipe
 * across both screens we do for game start", then "forget the drop of the
 * bar from the logo and just do the wipe"): the band wipes the screens as
 * now drawn away, left to right, the game list behind it (draw() draws it,
 * after ui_clear), and leaves by the right edge.
 * The band is there from the first frame, at the left edge where a game's
 * start has it standing, and is gone in 1 s. Returns when it's done;
 * nothing with Off (Game start animation) or in a scripted run, as a game's
 * start. */
void wipe_setup_end(Config* c, void (*draw)(void));
/* The same band across, for another end (line: the log's): NFL 2K5's start
 * handing over to RetroDX (#128: the owner, Dec 14, 2026, "the same as our
 * normal game start but in green", the wipe only), black behind it (draw).
 * False: none (Off, or a scripted run). */
bool wipe_band_across(Config* c, void (*draw)(void), const char* line);

/* The start's band leaves from a key, not the logo's underline (#170): the key the game was
 * started with, on that screen (Continue's or a save state's on a game's page, the game's row or
 * tile on the list). Say it just before wipe_start; the frame kept is then drawn with that key
 * bare (wipe_key_out, until the snapshot) and the logo whole. From a frontend, or a key not
 * given, the underline as ever. */
void wipe_from_key(int scr, SDL_Rect key);
bool wipe_key_out(void);

/* Closing a game to the list: the game's screens as now drawn (without its
 * menu) are kept, then the list's first frames show the band going back
 * (wipe_draw_over_list, after the list is drawn, before presenting). A game
 * with a console (#267): the band goes back to it, and the start is undone. */
void wipe_close(Config* c);
void wipe_draw_over_list(void);

/* Closing RetroDS: the band wipes the screens as now drawn away, right to
 * left, black behind it, and leaves by the left edge (the owner, Dec 11,
 * 2026: no CRT switch-off); returns when it's done. */
void wipe_exit(Config* c);

#endif
