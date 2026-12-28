/* The start animation with the game's console (#267), or its disc or
 * cartridge alone (#273; Game start animation's Disc or cartridge, and
 * Random's half the time). With the console: the game's logo glides
 * to the middle and becomes the console, its own disc or cartridge goes in,
 * the power light comes on, and the band wipes it all away to the game
 * (wipe.c, which plays it in place of its own band while the game loads). */
#ifndef RETRODS_CONSOLE_LAUNCH_H
#define RETRODS_CONSOLE_LAUNCH_H

#include "config.h"

#include <SDL.h>
#include <stdbool.h>

/* The game was chosen: its console is read meanwhile. False: not wanted (Off,
 * Wipe, a system with none, or a device that can't draw it). code: the game's
 * (NULL: found here); fromList: else a frontend's, rom the disc it plays from */
bool console_launch_begin(const Config* c, const char* rom, const char* code, bool fromList);
/* The next one is the cartridge alone, whatever's chosen, this once (#268: the code on a game's page) */
void console_launch_alone_once(void);
/* with the console the game's logo glides from the list; not to a disc alone */
bool console_launch_glides(void);
/* the logo as the list draws it, the picture's file (NULL: none to glide),
 * said each time the list is drawn */
void console_launch_logo(int screen, SDL_Rect at, const char* path);
/* the moment the wipe may begin, seconds from the press */
double console_launch_wipe_at(void);
/* the band's color */
SDL_Color console_launch_color(void);
/* A moment of it on the top screen, over the list as it fades; cut: none of it
 * left of the wipe's band (its edge at the screen's top and bottom, 0 to 1
 * across; NULL: all of it) */
void console_launch_draw(double t, const float cut[2]);
/* how much of the list is left (1 to 0): on the top screen, and on the other,
 * where it goes slowly, until the wipe */
float console_launch_list(double t);
float console_launch_below(double t);
/* A game closes to the list (#267): the same backwards. False: not wanted. */
bool console_launch_close(const Config* c, const char* rom, const char* code);
/* how long it is, seconds since the band began to go back */
double console_launch_close_len(void);
/* A moment of it on the top screen, over the list, which is black under it and
 * comes up as the console goes; rush, 0 to 1: how far it's cut short */
void console_launch_close_draw(double t, float rush);
/* how much of the list is back (0 to 1) */
float console_launch_close_list(double t);
/* Over: the console stays on the GPU for the next time */
void console_launch_end(void);

#endif
