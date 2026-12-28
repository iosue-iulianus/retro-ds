/* The consoles whose games the game list has (#194): what each looks like
 * in RetroDS (its color, the top screen's logo), and the tabs the games are
 * under. A console isn't a tab: Super Nintendo and PlayStation games share
 * one until there are enough of the PlayStation's. */
#ifndef RETRODS_CONSOLES_H
#define RETRODS_CONSOLES_H

#include "config.h"

#include <SDL.h>
#include <stdbool.h>

/* (in the tabs' order) */
enum { CONSOLE_SNES, CONSOLE_PSX, CONSOLE_DC, CONSOLE_XBOX, CONSOLE_COUNT };

/* The console a game is for, by its file and its code (NULL: not known;
 * the Xbox's, played in RetroDX, is known by it alone) */
int console_of(const char* rom, const char* code);
/* its short name, for a file: "snes", "psx", "dreamcast", "xbox" */
const char* console_key(int console);

/* ---- the color */
/* The menus' color for that console's games: Settings' Color, or with
 * Automatic the console's own. An Xbox game's is RetroDX's green whatever
 * Color is (#128); `chosen` leaves that out (Settings, Help: the player's). */
void console_accent(const Config* c, int console, bool chosen);
/* RetroDX's green now, whatever Color is (its setup, its settings) */
void console_accent_retrodx(void);

/* ---- the logo at the top screen's top left */
/* Drawn where RetroDS's own is, at `at` (RetroDS's logo's place: the others
 * line up with it). bare: without its underline, which is out as the band
 * (#95). Keeps its picture until console_logos_free. */
void console_logo_draw(int screen, int console, bool light, SDL_Rect at, bool bare, Uint8 alpha);
/* its pixels, the underline left out or not (the caller's to free) */
SDL_Surface* console_logo_surface(int console, bool light, bool bare);
/* where that picture goes when RetroDS's logo is at `at` (RetroDX's is wider) */
SDL_Rect console_logo_rect(int console, SDL_Rect at);
/* where RetroDS's own logo is inside it: where RetroDX's animation starts from */
SDL_Rect console_logo_inner(int console, SDL_Rect at);
/* the underline's color */
SDL_Color console_logo_color(int console);
void console_logos_free(void);

/* ---- the tabs */
/* The PlayStation has a tab of its own from this many of its games on (the
 * owner, Dec 27, 2026) */
#define CONSOLE_PSX_OWN_TAB 4
typedef struct {
	const char* name; /* as on the bar: consoles' names, the same in every language */
	unsigned has;     /* its consoles, a bit each */
	int games;
} ConsoleTab;
/* the tabs for that many games of each console, first to last; how many */
int console_tabs(const int games[CONSOLE_COUNT], ConsoleTab out[CONSOLE_COUNT]);
/* the tab that has a console's games (-1: none) */
int console_tab(const ConsoleTab* tabs, int n, int console);

#endif
