#ifndef RETRODS_GAMEPAGE_H
#define RETRODS_GAMEPAGE_H
/* A game's page (#170): what the game list shows for one game before it's
 * played. On the list's screen, Continue (the last state, with its
 * picture), the latest save states as pictures, the achievements (how many,
 * the latest unlocked, the closest ones), Start from your save and Settings
 * for this game; on the other screen, over the list's art, how long it was played,
 * its achievements and when it was last played. All of it read from what
 * RetroDS already keeps for the game (its states and their pictures, its
 * save, the achievements' badges), and <state_dir>/<game>.played. library.c opens it,
 * draws the art and says where it goes. */
#include "config.h"

#include <SDL.h>
#include <stdbool.h>
#include <stddef.h>

typedef struct {
	const char* rom;    /* its file */
	const char* name;   /* as the list names it */
} PageGame;

void gamepage_open(const Config* cfg, const PageGame* g);
void gamepage_close(void);
bool gamepage_is_open(void);

/* what's chosen: PI_CONTINUE, PI_STATE + i (the strip's), PI_SAVE, PI_SETTINGS, PI_GALLERY */
enum { PI_CONTINUE, PI_STATE, PI_SAVE = 16, PI_SETTINGS, PI_GALLERY };
int gamepage_sel(void);
bool gamepage_continues(void); /* (false: nothing to continue from, its first key is Start) */
void gamepage_select(int item);

/* the page on the list's screen, in the room given (the screen, or a panel's) */
void gamepage_draw(int scr, SDL_Rect in);
/* the other screen: the facts on the plate where the list has the game's
 * picture (plate), or the game's name in words and the facts along the
 * bottom, down to bottom (the owner's mockup) */
void gamepage_draw_plate(int scr, SDL_Rect plate, Uint8 alpha);
void gamepage_draw_words(int scr, int bottom, Uint8 alpha);
/* with no art: the facts as one line under the game's picture; false: none */
bool gamepage_caption(char* out, size_t n);

/* The gallery (the page's Gallery button): the game's clips and screenshots as pictures, newest
 * first, the chosen one to share. Opened over the page at an item; drawn on the list's screen;
 * for the other screen, the chosen one large in area (a clip: the game's screen alone, where the
 * build plays it; a screenshot: both screens as taken) and its words (sub: "Clip, 0:30, Today,
 * 4:17 PM", for the note along the bottom). */
void gamepage_gallery(bool open, int sel);
bool gamepage_gallery_open(void);
void gamepage_draw_gallery(int scr, SDL_Rect in);
bool gamepage_gallery_words(char* title, size_t tn, char* sub, size_t sn);
void gamepage_draw_gallery_pic(int scr, SDL_Rect area);

/* where its pieces were last drawn (the list's screen), for what moves
 * between the list and the page */
SDL_Rect gamepage_continue_rect(void);
SDL_Rect gamepage_continue_pic(void);
/* Continue's key isn't drawn (it is out, as the start's band) */
void gamepage_continue_bare(bool bare);
/* The page on its way in from the list (NULL: at rest): how far in its parts
 * are, 0 to 1 each; Continue's key on its way from where the game's row was
 * (key 0: there, 1: in its place); Continue's picture left to the caller (it
 * is on its way from the other screen) */
typedef struct {
	float cont, states, rest;
	SDL_Rect keyFrom;
	float key;
	bool picOut;
} PageMotion;
void gamepage_motion(const PageMotion* m);

#endif
