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
void console_launch_end(void);

#endif
