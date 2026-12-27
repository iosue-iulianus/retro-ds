/* A list a finger scrolls (#266): every list of RetroDS's own has one of
 * these, so all of them move alike (docs/MENUS.md, Scrolling). It has the
 * list's place in pixels and how it moves: with the finger; on after it
 * lifts, slowing down; back from past an end on a spring; to the row the
 * D-pad chose. The list says how long it is (scroll_bounds) and draws at
 * scroll_at. The games' own pages and maps have their own.
 *
 * Every movement is worked out from the time (ui_clock_ms), not a frame at
 * a time: the same at 60 and 120 Hz, and in a script's run. Speeds and
 * distances are sized in the screen's millimetres. */
#ifndef RETRODS_SCROLL_H
#define RETRODS_SCROLL_H

#include <SDL.h>
#include <stdbool.h>
#include <stdint.h>

typedef struct {
	const char* name; /* (the log's) */
	float max, view;  /* the furthest place, and how much of the list shows, pixels */
	float row;        /* a list that comes to rest on whole rows: a row's height with its gap; 0: anywhere */
	float mm;         /* the screen's pixels in a millimetre */
	/* the rest is scroll.c's own */
	float at;         /* the place: under 0 or over max past an end */
	int mode;
	Uint32 t0;        /* when the movement began, and from where, how fast (pixels a second) and to where */
	float x0, v0, to;
	uint64_t tick;    /* the tick `at` was worked out for */
	bool down, drag;  /* a finger on it; that's dragged it, or caught it moving */
	int downY;
	float downAt;     /* the place its drag started from, as if the ends held nothing back */
	float carry;      /* the speed it was caught at: the next flick adds to it */
	Uint32 downT;
	struct { Uint32 t; int y; } last[8]; /* the finger's last places */
	int nLast;
} Scroll;

/* How long the list is now, all and shown: said before anything else, each
 * frame (cheap). scr: the screen it's on. */
void scroll_bounds(Scroll* s, int scr, float all, float view, float row);
/* The place to draw at: 0 the list's top; past the ends too. The same all through a frame. */
int scroll_at(Scroll* s);
/* It's moving, or under a finger that dragged it */
bool scroll_moving(Scroll* s);
/* It's moving too fast to read: nothing it passes needs its pictures loaded */
bool scroll_fast(Scroll* s);
/* Put there at once (a list just opened, another tab) */
void scroll_set(Scroll* s, float at);
/* The D-pad: glides there; and only as far as it takes to show top to bottom (places in the list) */
void scroll_to(Scroll* s, float at);
void scroll_show(Scroll* s, float top, float bottom);
/* Where it will be once a glide is over (it is there, else) */
float scroll_target(Scroll* s);

/* A finger on the list, by its y. scroll_down catches a list that's moving.
 * scroll_up: true when that touch was the list's (a drag, or it caught it),
 * so it chooses nothing; false: a tap. */
void scroll_down(Scroll* s, int y);
void scroll_move(Scroll* s, int y);
bool scroll_up(Scroll* s, int y);
/* The finger on it is a drag, or caught it: what it came down on isn't pressed any more */
bool scroll_dragged(const Scroll* s);

/* No finger on it any more, without its lift seen (something opened over the list): it settles */
void scroll_drop(Scroll* s);

/* A list of rows alike: how many there are and show at once, the first one's place when the list
 * is at its top, and from one to the next. It rests on whole rows; between them the rows at its
 * top and bottom are cut off (scroll_rows_clip, on round their drawing). */
typedef struct {
	int scr;
	SDL_Rect first;
	int pitch, n, shown;
} ScrollRows;
void scroll_rows(Scroll* s, const ScrollRows* r); /* (its scroll_bounds) */
SDL_Rect scroll_row(Scroll* s, const ScrollRows* r, int i);
bool scroll_row_seen(Scroll* s, const ScrollRows* r, int i); /* any of it */
int scroll_row_hit(Scroll* s, const ScrollRows* r, int x, int y); /* -1: none there */
void scroll_row_show(Scroll* s, const ScrollRows* r, int i); /* (the D-pad's) */
/* the row chosen, told each frame: brought into view when it's another than `seen` (kept here; -1:
 * the list just opened, which shows it at once). Past the rows (a button): nothing to do. */
void scroll_row_follow(Scroll* s, const ScrollRows* r, int i, int* seen);
void scroll_rows_clip(Scroll* s, const ScrollRows* r, bool on);
/* its bar at x, w wide, when there are more than show */
void scroll_rows_bar(Scroll* s, const ScrollRows* r, int x, int w);

/* The scroll bar's part in track: where the list is, shorter past an end (nothing to scroll: h 0) */
SDL_Rect scroll_thumb(Scroll* s, SDL_Rect track, int minH);

#ifdef RETRODS_LOCAL_BUILD
/* Three strengths to choose from on the Duo (#266), then two are taken out:
 * L3 on any list goes to the next, and its name shows for a moment. */
void scroll_try_next(void);
const char* scroll_try_note(void); /* (what to show now, or NULL) */
#endif
#endif
