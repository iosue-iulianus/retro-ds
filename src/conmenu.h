/* The console menu (#269; docs/MENUS.md, The console menu): the floor above
 * the game list. The consoles there are games for, their logos in tiles on the
 * list's screen, the chosen one in 3D on the other, turning, and turned by a
 * finger. Here: which is chosen, how it turns, and its own drawing; what's
 * round it (the dock, the hints, the way into the games) is library.c's. */
#ifndef RETRODS_CONMENU_H
#define RETRODS_CONMENU_H

#include "consoles.h"
#include "ui.h"

#include <SDL.h>
#include <stdbool.h>

/* How many games each console has: those with some are in the menu */
void conmenu_games(const int games[CONSOLE_COUNT]);
/* There's a menu: more than one console has games */
bool conmenu_there(void);
/* Asks for their logos (conlogo.h). Cheap: every turn of the loop */
void conmenu_want_logos(void);

int conmenu_console(void); /* the chosen one, one of consoles.h's */
void conmenu_choose(int console);
/* The D-pad: false, there's none that way */
bool conmenu_move(int dx, int dy);
int conmenu_place(void); /* the chosen one's place among them, from 0: two to a row */

/* ---- the list's screen: the tiles, in the middle of what's above `bottom` */
SDL_Rect conmenu_tile(int scr, int bottom);         /* the chosen one's */
int conmenu_hit(int scr, int bottom, int x, int y); /* the console at a point, -1: none */
/* away: the dock has the selection, the chosen tile lit less */
void conmenu_draw_tiles(int scr, int bottom, bool away);
/* a console's logo, or its name until there's one, in a tile drawn as that key (ui.h's KEY_) */
void conmenu_draw_logo(int scr, SDL_Rect tile, int console, int key, float much);

/* ---- the other screen: the console, on black */
/* much: 0 to 1; nearer: 1 as it stands, more as it comes at the player */
void conmenu_draw_console(int scr, float much, float nearer);
void conmenu_draw_words(int scr, float much); /* its name and how many games */
/* A touch on that screen (ui.h's Pointer, two fingers too): turns it, tips it, zooms */
void conmenu_touch(const Pointer* p);
/* As it stood at first: the menu just opened */
void conmenu_rest(void);
/* Left for the games: the other consoles' memory is given back (all: the chosen
 * one's too, a game is starting), the logos' textures too */
void conmenu_close(bool all);

#endif
