/* Resident Evil Code: Veronica's second screen as pictures (CV-1 on,
 * docs/games/code-veronica.md): the game's status screen put together again
 * from the disc's own art by the game's own tables, and its map drawn from
 * its floors' files. Nothing here knows of the session or the screens: it is
 * in the harness too. */
#ifndef RETRODS_RECV_PAGE_H
#define RETRODS_RECV_PAGE_H

#include "recv.h"

typedef struct RecvArt RecvArt;

/* From the disc (either of the two). NULL: not the version these tables are
 * for, or its files can't be read. */
RecvArt* recv_art_open(const char* discPath);
void recv_art_free(RecvArt* a);

bool recv_is_weapon(const RecvArt* a, RecvItem it);
bool recv_is_wide(const RecvArt* a, RecvItem it);
/* would the game put `from` and `to` together (its own table)? */
bool recv_fits(const RecvArt* a, RecvItem from, RecvItem to);

/* ---- the map */
typedef struct {
	int map, floor;        /* as the game numbers them; map -1: none here */
} RecvFloor;
typedef enum { RECV_UP, RECV_DOWN, RECV_LEFT, RECV_RIGHT } RecvWay;

RecvFloor recv_floor_of(const RecvArt* a, const RecvState* st);
/* the next floor or area the player has reached that way; map -1: none */
RecvFloor recv_floor_next(const RecvArt* a, const RecvState* st, RecvFloor at, RecvWay way);

/* A floor as it is to be drawn: flat triangles across and down the ground,
 * the lowest first, each with the number of its color. */
typedef struct {
	float x[3], z[3], y;
	uint8_t color;         /* from RECV_ALIVE on it changes with time */
} RecvTri;
#define RECV_ALIVE 16
typedef struct {
	RecvTri* tri;
	int n, cap;
	float x, z, height;    /* where the game looks at it from */
	bool rooms;            /* something of it is drawn: a room visited */
} RecvMap;
/* false: no such floor. `st` says what's visited, `at` whether the player is on it */
bool recv_map(const RecvArt* a, const RecvState* st, RecvFloor f, RecvMap* out);
void recv_map_free(RecvMap* m);
/* a color as it is `tick` frames (of 60 a second) on: 0xAABBGGRR */
uint32_t recv_map_color(const RecvArt* a, int color, int tick);

/* how the map lies in a picture w x h: pixels a unit, and what's in its middle */
typedef struct {
	float x, z, sx, sz;
} RecvLook;
RecvLook recv_look(const RecvMap* m, int w, int h, float zoom, float panX, float panZ, int pixel);
/* the ground, its grid and all that doesn't change with time, into px (w x h) */
void recv_map_draw(const RecvArt* a, const RecvMap* m, const RecvLook* l, int w, int h, int pixel, uint32_t* px);

/* ---- the page, in the game's own pixels */
typedef struct {
	int x, y, w, h;
} RecvRect;

typedef struct {
	RecvRect map;          /* the hole the map is seen through */
	RecvRect vmu;          /* where the VMU's 48 x 32 go */
	RecvRect cell[RECV_LIST + RECV_SLOTS]; /* each place in the list; [1] the lighter's; w 0: not on the page */
	RecvRect hand;         /* the weapon's box */
	RecvRect box;          /* the command box, w 0: not up */
	RecvRect row[3];       /* ... its lines: USE, CHECK, COMBINE */
	RecvRect compass;      /* its middle is the needle's */
	RecvRect arrow[4];     /* by RecvWay, w 0: nothing that way */
} RecvPlaces;

typedef struct {
	RecvItem item[RECV_LIST + RECV_SLOTS];
	int places, hand;
	RecvFloor floor;       /* map -1: the VMU in the middle */
	bool ways[4];
	bool grid;             /* the backdrop: the map's grid, else black */
	int picked;            /* a red frame: what's being put together with something */
	int over;              /* a green one: what the finger is over */
	bool lifted;           /* the picked one is under the finger: its place is empty */
	int word;              /* what letting go does: 0, or 1 + a line of the command box (3 EQUIP + 1) */
	RecvRect wordAt;       /* ... said here (its middle) */
	int box;               /* the place the command box is up for, 0 none */
	int row;               /* its line under the finger, -1 none */
	int name;              /* the item named below, 0 none */
} RecvPage;
enum { RECV_WORD_USE = 1, RECV_WORD_CHECK, RECV_WORD_COMBINE, RECV_WORD_EQUIP };

void recv_page_places(const RecvArt* a, const RecvPage* p, int w, int h, RecvPlaces* out);
/* the page into px (w x h, 0xAABBGGRR), clear where the map and the VMU go */
void recv_page_draw(const RecvArt* a, const RecvPage* p, int w, int h, uint32_t* px);
/* an item's picture by itself (68 x 48, a wide one's 136; its count too): the one under the finger */
#define RECV_ICON_W 136
#define RECV_ICON_H 48
int recv_icon(const RecvArt* a, RecvItem it, uint32_t px[RECV_ICON_W * RECV_ICON_H]);

/* for the tests: the game's own status screen's boxes where it has them, 640 x 480 */
void recv_own_screen(const RecvArt* a, const RecvState* st, uint32_t* px);

#endif
