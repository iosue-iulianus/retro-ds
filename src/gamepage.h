#ifndef RETRODS_GAMEPAGE_H
#define RETRODS_GAMEPAGE_H
/* A game's page (#170): what the game list shows for one game before it's
 * played. On the list's screen, Continue (the last state, with its
 * picture), the latest save states as pictures, the achievements (how many,
 * the latest unlocked, the closest ones), and the buttons Achievements, Gallery and Settings
 * for this game; on the other screen, over the list's art, how long it was played,
 * its achievements and when it was last played. All of it read from what
 * RetroDS already keeps for the game (its states and their pictures, its
 * save, the achievements' badges), and <state_dir>/<game>.played. library.c opens it,
 * draws the art and says where it goes. */
#include "config.h"

#include <SDL.h>
#include <stdbool.h>
#include <stddef.h>
#include <time.h>

typedef struct {
	const char* rom;    /* its file */
	const char* name;   /* as the list names it */
} PageGame;

/* the time now, as the page's dates count from it ("Today", "Yesterday"); a test's, where
 * RETRODS_NOW gives one (seconds since 1970), so its pictures don't change with the day */
time_t gamepage_now(void);
/* "Today, 7:14 PM", "Dec 12, 7:14 PM" */
void gamepage_when(time_t t, char* out, size_t n);
void gamepage_open(const Config* cfg, const PageGame* g);
void gamepage_close(void);
bool gamepage_is_open(void);

/* what's chosen: GP_CONTINUE, GP_STATE + i (the strip's), then the buttons: GP_ACH (Achievements),
 * GP_SETTINGS, GP_GALLERY, GP_VMU (a Dreamcast game's VMU cards, #175) */
enum { GP_CONTINUE, GP_STATE, GP_ACH = 16, GP_SETTINGS, GP_GALLERY, GP_VMU };
int gamepage_sel(void);
bool gamepage_continues(void); /* (false: nothing to continue from, its first key is Start) */
void gamepage_select(int item);
/* the D-pad: to the key that way (false: none there); a point: the key under it, or -1; where a key
 * was last drawn (the start's band leaves from it); what's chosen as a row and a place in it (the
 * menu's haptics) */
bool gamepage_move(int dx, int dy);
int gamepage_hit(int x, int y);
SDL_Rect gamepage_item_rect(int item);
void gamepage_where(int* row, int* col);
/* the save state a key starts the game from: Continue's (NULL: none, the game just starts) or one
 * of the strip's */
const char* gamepage_state(int item);

/* the page on the list's screen, in the room given (the screen, or a panel's) */
void gamepage_draw(int scr, SDL_Rect in);
/* the other screen: the facts on the plate where the list has the game's
 * picture (the owner's pick, Dec 19, 2026: the art and the game's own logo
 * stay as the list has them) */
void gamepage_draw_plate(int scr, SDL_Rect plate, Uint8 alpha);
/* with no art: the facts as one line under the game's picture; false: none */
bool gamepage_caption(char* out, size_t n);

/* The game's achievements (the page's Achievements button; the owner, Dec 19, 2026, in place of
 * Start from your save): the file holding its whole set as the game left it when it last closed
 * (<state_dir>/<game>.achievements, written by ra.c), which the in-game achievements page opens
 * with no game running (ra_page_open_stored). NULL: none kept (not played signed in yet). */
const char* gamepage_ach_file(void);

/* The gallery (the page's Gallery button): the game's clips and screenshots as pictures, newest
 * first, the chosen one to share. Opened over the page at an item; drawn on the list's screen;
 * for the other screen, the chosen one large in area (a clip: the game's screen alone, where the
 * build plays it; a screenshot: both screens as taken) and its words (sub: "Clip, 0:30, Today,
 * 4:17 PM", for the note along the bottom). */
void gamepage_gallery(bool open, int sel);
bool gamepage_gallery_open(void);
bool gamepage_gallery_move(int dx, int dy);
int gamepage_gallery_sel(void);
int gamepage_gallery_hit(int x, int y); /* (an item, -2: Back, -1: nothing) */
/* the chosen one's file (to share), and deleting it with its picture (false: it couldn't be) */
const char* gamepage_gallery_file(bool* video);
bool gamepage_gallery_delete(void);
/* the chosen clip's part to play: the game's picture's place in its frame, as shares of the frame
 * (x, y, w, h); the whole frame for a clip saved before that was kept. False: not a clip. */
bool gamepage_gallery_crop(float crop[4]);
void gamepage_draw_gallery(int scr, SDL_Rect in);
bool gamepage_gallery_words(char* title, size_t tn, char* sub, size_t sn);
void gamepage_draw_gallery_pic(int scr, SDL_Rect area);

/* a key isn't drawn (it is out, as the start's band: wipe.h's wipe_from_key); -1: all are */
void gamepage_bare(int item);
/* The page on its way in from the list (NULL: at rest): how far in its parts
 * are, 0 to 1 each; Continue's key on its way from where the game's row was
 * (key 0: there, 1: in its place) */
typedef struct {
	float cont, states, rest;
	SDL_Rect keyFrom;
	float key;
} PageMotion;
void gamepage_motion(const PageMotion* m);

#endif
