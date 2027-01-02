/* Resident Evil Code: Veronica (Dreamcast): what the second screen reads of
 * the game, and its touches (docs/games/code-veronica.md). Addresses:
 * tools/labels/T1204N.txt; both discs run the same program. */
#ifndef RETRODS_RECV_H
#define RETRODS_RECV_H

#include "emu.h"

#define RECV_SLOTS 10      /* places in the list: 8, or 10 with the side pack */
#define RECV_LIGHTER 1     /* the STANDARD box's place; the list starts at 2 */
#define RECV_LIST 2

typedef struct {
	uint8_t id;            /* 0: empty */
	uint8_t kind;          /* the rest of the game's number: what a launcher is loaded with, without end */
	uint16_t count;
} RecvItem;

typedef struct {
	bool playing;          /* a game is on: not the title, a menu or a film before it */
	int who;               /* 0 Claire, 1 Chris, 2 Steve, 3 Wesker */
	int stage, room, health;
	int hand;              /* the place of what's in hand, 0: nothing */
	int places;            /* in the list: 8, or 10 with the side pack */
	float x, y, z;         /* where the player stands in the room, and faces (a turn is 65536) */
	int facing;
	uint32_t flags[12][32];/* the game's marks by their kind, as its map asks for them (8: rooms and floors, 1: events) */
	RecvItem item[RECV_LIST + RECV_SLOTS];
} RecvState;

void recv_read(Emu* e, RecvState* st);

/* A touch is played in the game's own item screen, with its own buttons:
 * nothing is ever written to the game. The screen opening is the game's
 * pause; what is chosen there, the game does itself, by its own rules.
 *
 * Every frame while `phase` isn't RECV_CLOSED, recv_touch gives the pad's
 * keys in the player's place (but for RECV_SHOWING). It presses a button only when the game says
 * it's ready for one, and holds it until the game has seen it. */
typedef enum {
	RECV_CLOSED,
	RECV_OPENING,
	RECV_READY,            /* open, waiting for a choice */
	RECV_ACTING,
	RECV_SHOWING,          /* CHECK: the game shows the item, the player has the buttons */
	RECV_CLOSING
} RecvPhase;
typedef enum { RECV_NOTHING, RECV_EQUIP, RECV_USE, RECV_COMBINE, RECV_CHECK } RecvOp;
typedef enum {
	RECV_DONE,             /* the game did it, or said no by itself */
	RECV_BUSY,             /* the game doesn't open its item screen now */
	RECV_LOST              /* it isn't where it was expected: the player has the buttons */
} RecvEnd;

/* An item as the player saw it: the game sorts the list as its screen
 * opens (weapons two places wide go first), so a place alone isn't safe. */
typedef struct {
	RecvItem item;
	int nth;               /* of those alike, which */
} RecvWhich;

typedef struct {
	RecvPhase phase;
	bool hold;             /* keep the item screen open: a finger is down, or the command box is up */
	RecvEnd end;
	/* the driver's own */
	RecvOp op;
	RecvWhich from, to;
	uint32_t press, bit;   /* the key held now, and how the game sees it */
	int frames, presses;
	bool sent, shown;
} RecvTouch;

bool recv_item_screen(Emu* e); /* the game's item screen is up, or on its way */
bool recv_can_touch(Emu* e);   /* the game would open it now */
void recv_touch_begin(RecvTouch* t);
/* what was chosen: places in the list as `st` had it when the player chose */
void recv_touch_ask(RecvTouch* t, const RecvState* st, RecvOp op, int from, int to);
/* player: the keys the player holds, given on until the game's item screen
 * opens, and while it shows an item */
uint32_t recv_touch(Emu* e, RecvTouch* t, uint32_t player);

#endif
