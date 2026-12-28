/* The consoles' own logos, on the console menu's tiles (#269). None come with
 * RetroDS: each device fetches those of the consoles it has games for once,
 * from Wikimedia Commons, on a thread of its own, and keeps them
 * (RetroDS/art/consoles). Until one is there the menu has the console's name.
 * Setting: launchbox, as the discs' pictures (gamepic.h). */
#ifndef RETRODS_CONLOGO_H
#define RETRODS_CONLOGO_H

#include "config.h"

#include <SDL.h>
#include <stdbool.h>

/* Where they're kept and whether they're fetched: again when the settings change */
void conlogo_init(const Config* c);
/* The logo of one of consoles.h's is needed: read, or fetched if it isn't here.
 * Cheap once it was asked for */
void conlogo_want(int console);
/* Drawn in the middle of a tile. lit: on the console's own color, else on the
 * theme's plain key (dark, whatever the theme is: on black). False: none there */
bool conlogo_draw(int screen, int console, SDL_Rect tile, bool lit, bool dark, Uint8 alpha);
/* its textures let go (made again when next drawn) */
void conlogo_free(void);

#endif
