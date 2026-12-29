#ifndef RETRODS_PAGE_H
#define RETRODS_PAGE_H
/* A page in Settings' and the setup's design (docs/MENUS.md), for the pages
 * drawn outside library.c: Hotkeys, Map Buttons and the folder picker (#157).
 * The glass panel over the game list, its heading, rows as Settings' (text,
 * a faint line between two, the selected one a key), Back at the bottom
 * left and the setup's buttons beside it, the hint pill on the other
 * screen. library.c says how the game list, the other screen and the brand
 * header are drawn (page_host). */
#include "ui.h"

#include <SDL.h>
#include <stdbool.h>

/* the hint pill's keys (library.c's HK_*) */
enum { PH_A, PH_B, PH_X, PH_Y, PH_LR, PH_DPAD };

typedef struct {
	/* the game list (and the Settings page it was opened from) under the panel */
	void (*behind)(int scr);
	/* the other screen: the list's art, the hint pill with what page_hint asked */
	void (*other)(int scr);
	void (*hint)(int key, const char* word);
	/* the other screen as the setup's brand header: the logo, top_right at the
	 * top right, title large with the accent under it, sub under that, and
	 * the hint pill (none when nothing was asked) */
	void (*header)(int scr, const char* topRight, const char* title, const char* sub);
	/* the panel's heading left out (the other screen's header names the page): the room
	 * kept above the content instead, in layout units; -1: the heading's there */
	int (*head_pad)(void);
	/* the L1 and R1 keys at the ends of a bar of tabs (#107) */
	void (*shoulders)(int scr, bool second, SDL_Rect first, SDL_Rect last); /* (second: L2 and R2) */
	/* the hint pill alone, with what page_hint asked: where it is */
	SDL_Rect (*pill)(int scr);
	/* the hint a tap was on: its key, or -1 */
	int (*tapped)(const Pointer* p);
} PageHost;
void page_host(const PageHost* h);

/* the panel (as Settings'), and the page: behind, dimmed, the glass, the
 * heading (icon: the pause menu's page picture before it, or -1) */
SDL_Rect page_panel(int scr);
void page_begin(int scr, const char* title, int icon);
/* the page last begun: its title and its picture (the other screen's header shows them) */
const char* page_title(int* icon);
/* the heading alone (library.c's pages use it too); nothing when it's left out */
void page_heading(int scr, SDL_Rect panel, const char* title, int icon);
/* how far under the panel's top the page's content starts: under the heading, or the room kept
 * without it */
int page_head_h(int scr);

/* the L1 and R1 keys left of a bar of tabs' first and right of its last, and how wide one is with its gap */
void page_shoulders(int scr, SDL_Rect first, SDL_Rect last);
void page_shoulders2(int scr, SDL_Rect first, SDL_Rect last); /* (L2 and R2) */
int page_shoulder_w(int scr, int tabH);

/* the bottom strip: Back at the left (#107), the setup's Next at the
 * right, the room between for one more (Skip, Reset...) */
typedef struct {
	SDL_Rect back, middle, next;
} PageButtons;
PageButtons page_buttons(int scr);
/* a button: KEY_SEL when sel, KEY_LIT when lit (the setup's Next), else plain */
void page_button(int scr, SDL_Rect r, const char* label, bool sel, bool lit, bool off);

/* rows from top down to bottom, each 16 tall and 2 apart (the setup's),
 * closer where n don't fit: row i's place */
SDL_Rect page_row_rect(int scr, int top, int bottom, int n, int i);
/* the faint line under row r (not next to the selected one: the caller says) */
void page_row_line(int scr, SDL_Rect r);
/* a row: the selected one a key, the label at the left, the value at the
 * right in the value colour (or vc when vc.a is set); arrows: PAGE_OPEN,
 * "›" after it (it opens or asks something), PAGE_STEP, "‹ value ›" (a
 * setting stepped), or 0 */
enum { PAGE_OPEN = 1, PAGE_STEP };
void page_row(int scr, SDL_Rect r, const char* label, const char* value, SDL_Color vc, bool sel, int arrows);
/* a bar down the panel's right edge from a to z (more rows than fit): top of n, nv shown */
void page_scrollbar(int scr, SDL_Rect a, SDL_Rect z, int top, int n, int nv);
/* the note at Back's right, as Settings' pages have it, a second (amber) under it */
void page_notes(int scr, const char* t1, const char* t2);
/* wrapped body text from y across the panel; returns the y under it */
int page_text(int scr, int y, const char* text, SDL_Color c);
int page_text_end(int scr, int y, const char* text); /* (where it would end: measured, not drawn) */

/* the other screen (host's) with these hints in the pill: pairs of key,
 * word, ended by -1 */
void page_other(int scr, ...);
/* the other screen as the brand header (host's), these hints in its pill */
void page_header(int scr, const char* topRight, const char* title, const char* sub, ...);
/* only the pill, on a screen the page draws itself; where it is */
SDL_Rect page_pill(int scr, ...);
int page_pill_tapped(const Pointer* p); /* the hint's key (PH_*), or -1 */

/* A question over the page: the box, its title, the question and a dim note
 * under it (either NULL for none); returns the box and where its keys go. */
SDL_Rect page_question(int scr, const char* title, const char* why, const char* note, int* keysY);

/* The same asked and waited for, in a loop of its own: its keys, a line
 * under each ("" for none), the one chosen first. behind draws the list's
 * screen under it, other the other screen, which stays as it was but for
 * its hints (both NULL: black, a game started without the list). Returns
 * the key, or -1 when it's put off (B, or RetroDS closing). */
#define PAGE_ASK_KEYS 3
typedef struct PageAsk {
	const char *title, *why, *note;
	const char* about; /* the game it's asked for, for the log: its name can be a whole file name, too long for a title */
	int n, sel;
	char key[PAGE_ASK_KEYS][64], under[PAGE_ASK_KEYS][96];
	/* NULL: the box and its keys; else drawn its own way (discpick.c), saying where each is touched */
	void (*draw)(int scr, const struct PageAsk* a, int sel, SDL_Rect* keys);
} PageAsk;
int page_ask(const PageAsk* a, void (*behind)(int scr), void (*other)(int scr));

/* the frame shown, after a script's picture of it if one is due (a Duo run's: on Android
 * the game list's and the game's loops take them, not ui_present) */
void page_present(void);

extern const SDL_Color PAGE_TEXT, PAGE_DIM;
#endif
