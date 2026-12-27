/* The start animation with the game's console (#267): the game's logo glides
 * to the middle and becomes the console, its own disc or cartridge goes in,
 * the power light comes on, and the band wipes it all away to the game
 * (wipe.c, which plays it in place of its own band while the game loads). */
#ifndef RETRODS_CONSOLE_LAUNCH_H
#define RETRODS_CONSOLE_LAUNCH_H

#include "config.h"

#include <SDL.h>
#include <stdbool.h>

/* Would this game start with its console (its system has one, and this
 * device can draw it)? */
bool console_launch_wanted(const Config* c, const char* rom);
/* The game was chosen: its console is read meanwhile. False: not wanted. */
bool console_launch_begin(const Config* c, const char* rom, const char* code);
/* the logo as the list draws it, the picture's file (NULL: none to glide),
 * said each time the list is drawn */
void console_launch_logo(int screen, SDL_Rect at, const char* path);
/* the moment the wipe may begin, seconds from the press */
double console_launch_wipe_at(void);
/* the band's color */
SDL_Color console_launch_color(void);
/* A moment of it on the top screen, over the list as it fades */
void console_launch_draw(double t);
/* how much of the list is left (1 to 0) */
float console_launch_list(double t);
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
