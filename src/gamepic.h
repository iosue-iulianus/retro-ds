/* A game's own disc or cartridge label (#267), for the console it's put in as
 * it starts: the printed one, from the LaunchBox Games Database's pictures.
 * Which picture is whose comes with RetroDS (assets/launchbox.table, made by
 * tools/make_launchbox.py; no pictures in it). Each of the player's games'
 * is fetched once, on a worker thread, made ready and kept
 * (RetroDS/art/<system>/<CODE>/disc.jpg, a cartridge's label.jpg), and never
 * asked for again; a game there's none for (disc.none) waits for a newer table. Setting: launchbox. */
#ifndef RETRODS_GAMEPIC_H
#define RETRODS_GAMEPIC_H

#include "config.h"

#include <SDL.h>
#include <stdbool.h>
#include <stddef.h>

/* Where they're kept and whether they're fetched: again when the settings change */
void gamepic_init(const Config* c);
/* The game is in the list: its picture is fetched if there's one and it isn't
 * here yet. First: before the others (the selected game). */
void gamepic_want(const char* code, const char* path, bool first);
/* A game is played: nothing is fetched until the list is back */
void gamepic_pause(bool on);
/* The picture as the console takes it, RGBA32, the caller's: the one kept, else
 * one made of its logo (a file; NULL: plain). *own: it's the game's own. Any thread. */
SDL_Surface* gamepic_load(const char* code, const char* path, const char* logo, bool* own);
/* A scan made ready: the disc cut to its edge, or the label cut out of the
 * cartridge; NULL when it's neither. (tools/gamepic_check.c too) */
SDL_Surface* gamepic_prepare(const SDL_Surface* scan, bool cart);
/* the picture the table has for a file of that name (the same) */
bool gamepic_picture(const char* path, char* out, size_t n);

#endif
