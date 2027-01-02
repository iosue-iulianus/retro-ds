/* Resident Evil Code: Veronica: the game's memory, and a touch played
 * through its own item screen (recv.h). */
#include "recv.h"

#include <string.h>

/* the game's structures, at fixed places (tools/labels/T1204N.txt) */
#define SYS 0x8C215EDCu    /* the game's state: flags, the room, the items */
#define SYS_ON (SYS + 0x54)
#define SYS_TASKS (SYS + 0x58)
#define SYS_GAME (SYS + 0x5C)
#define SYS_PAUSE (SYS + 0x40)
#define SYS_STATUS (SYS + 0x60)
#define SYS_CALLS (SYS + 0x64)
#define SYS_WHO (SYS + 0x84)
#define SYS_ITEMS (SYS + 0x270)
#define SYS_PAD_ON (SYS + 0x1B0B0) /* the buttons as the game reads them, a bit an action */
#define SYS_LAYOUT (SYS + 0x0C)    /* the player's button layout, A to D */
#define PLAYER 0x8C241464u
#define PLAYER_AT (PLAYER + 0x10)
#define PLAYER_TURN (PLAYER + 0x20)
#define PLAYER_HP (PLAYER + 0x41C)
#define LAYOUTS 0x8C1413F4u        /* four tables: the pad's buttons for each action */
#define MENU 0x8C327C40u           /* the item screen */
#define MENU_FLAGS (MENU + 0x48)
#define MENU_STEP (MENU + 0x4C)
#define MENU_MODE (MENU + 0x5E)
#define MENU_CURSOR (MENU + 0x64)
#define MENU_COMMAND (MENU + 0x7C)
#define MENU_SUB (MENU + 0x7D)

#define ON_PLAYING 0x80u           /* a game is being played (and not its title) */
#define GAME_SIDE_PACK 0x8000000u
#define TASK_PLAY 0x200u           /* set in play */
#define TASK_MENU 0x80u            /* set while the item screen is up */
#define TASK_CHECKS 0x1000u        /* the game looks for the button that opens it */
#define STATUS_ITEMS 0x8u          /* it has taken the button, until its screen has closed */
#define STATUS_OTHERS 0x1C040000u  /* the map, the options, the computer, the typewriter */
#define STATUS_MESSAGE 0x200u      /* a line of text waits for a button */
#define FLAG_OPENING 0x40u
#define FLAG_HEALING 0x20u
#define FLAG_LEAVING 0x4u
#define FLAG_BOX_CLOSING 0x800000u
enum { MODE_LIST = 1, MODE_COMMAND = 4, MODE_SHOW = 8 };

/* what the game calls its buttons, by their place in a layout's table */
enum { DO_UP, DO_DOWN, DO_LEFT, DO_RIGHT, DO_CONFIRM = 11, DO_CANCEL = 12, DO_ITEMS = 14 };

#define PATIENCE 240   /* frames without the game moving on */
#define LOWERS_GUN 60  /* frames to wait for the game to take the button: a gun being lowered, the last touch ending */
#define MOST_PRESSES 40 /* for one choice: the longest way through a full list is 27 */

static float read_float(Emu* e, uint32_t addr) {
	const uint32_t v = emu_read32(e, addr);
	float f;
	memcpy(&f, &v, sizeof f);
	return f;
}

void recv_read(Emu* e, RecvState* st) {
	memset(st, 0, sizeof *st);
	st->who = emu_read8(e, SYS_WHO);
	st->stage = emu_read8(e, SYS_WHO + 1);
	st->room = emu_read8(e, SYS_WHO + 2);
	st->health = (int32_t) emu_read32(e, PLAYER_HP);
	st->playing = (emu_read32(e, SYS_ON) & ON_PLAYING) && st->who < 4;
	if (!st->playing) return;
	st->places = emu_read32(e, SYS_GAME) & GAME_SIDE_PACK ? 10 : 8;
	st->x = read_float(e, PLAYER_AT), st->y = read_float(e, PLAYER_AT + 4), st->z = read_float(e, PLAYER_AT + 8);
	st->facing = (int) (emu_read32(e, PLAYER_TURN) & 0xFFFF);
	/* (each kind's place in the game's state, and its words: bhFlagCk) */
	static const uint16_t MARKS[12][2] = { [1] = { 0x90, 32 }, [2] = { 0x210, 16 }, [3] = { 0x190, 32 }, [4] = { 0x68, 1 }, [5] = { 0x60, 1 }, [6] = { 0x70, 1 }, [7] = { 0x110, 16 }, [8] = { 0x250, 8 }, [9] = { 0x150, 16 }, [11] = { 0x5C, 1 } };
	for (int k = 0; k < 12; ++k) {
		for (int i = 0; i < MARKS[k][1]; ++i) st->flags[k][i] = emu_read32(e, SYS + MARKS[k][0] + (uint32_t) i * 4);
	}
	const uint32_t list = SYS_ITEMS + (uint32_t) st->who * 64;
	st->hand = (int) (emu_read32(e, list) & 15);
	for (int i = RECV_LIGHTER; i < RECV_LIST + RECV_SLOTS; ++i) {
		const uint32_t v = emu_read32(e, list + (uint32_t) i * 4);
		st->item[i] = (RecvItem) { (uint8_t) (v >> 16), (uint8_t) (v >> 24), (uint16_t) v };
	}
}

bool recv_item_screen(Emu* e) {
	const uint32_t status = emu_read32(e, SYS_STATUS);
	return (status & STATUS_ITEMS) || ((emu_read32(e, SYS_TASKS) & TASK_MENU) && !(status & STATUS_OTHERS) && !(emu_read32(e, SYS_PAUSE) & 0x80000000u));
}

/* (the game's own test, bhCheckSubTask: no scene, door, message, pause or
 * other screen, and the player not in the middle of something) */
bool recv_can_touch(Emu* e) {
	const uint32_t tasks = emu_read32(e, SYS_TASKS), status = emu_read32(e, SYS_STATUS), calls = emu_read32(e, SYS_CALLS);
	return (tasks & TASK_CHECKS) && (tasks & TASK_PLAY) && !(tasks & TASK_MENU) && !(emu_read32(e, SYS_PAUSE) & 0x80000000u)
	    && !(status & (STATUS_OTHERS | STATUS_ITEMS | 0x4u | STATUS_MESSAGE)) && !(calls & 0x2000007u) && !(emu_read32(e, PLAYER) & 6u);
}

/* the key that does `action` in the layout the player chose */
static uint32_t key_for(Emu* e, int action) {
	static const struct {
		uint32_t pad, key;
	} keys[] = { { 0x2, K_A }, { 0x4, K_B }, { 0x8, K_START }, { 0x10, K_UP }, { 0x20, K_DOWN }, { 0x40, K_LEFT }, { 0x80, K_RIGHT }, { 0x200, K_X }, { 0x400, K_Y }, { 0x10000, K_R }, { 0x20000, K_L } };
	const uint32_t table = emu_read32(e, LAYOUTS + (emu_read8(e, SYS_LAYOUT) & 3u) * 4);
	const uint32_t pad = emu_read32(e, table + (uint32_t) action * 4);
	for (size_t i = 0; i < sizeof keys / sizeof keys[0]; ++i) {
		if (pad & keys[i].pad) return keys[i].key;
	}
	return 0;
}

void recv_touch_begin(RecvTouch* t) {
	*t = (RecvTouch) { .phase = RECV_OPENING, .hold = true };
}

static bool alike(RecvItem a, RecvItem b) {
	return a.id == b.id && a.kind == b.kind && a.count == b.count;
}

static RecvWhich which(const RecvState* st, int place) {
	RecvWhich w = { .item = st->item[place] };
	for (int i = RECV_LIST; i < place; ++i) w.nth += alike(st->item[i], w.item);
	return w;
}

/* where it is now, 0: nowhere */
static int place_of(Emu* e, RecvWhich w) {
	RecvState st;
	recv_read(e, &st);
	if (alike(st.item[RECV_LIGHTER], w.item) && !w.nth) return RECV_LIGHTER;
	for (int i = RECV_LIST; i < RECV_LIST + RECV_SLOTS; ++i) {
		if (alike(st.item[i], w.item) && !w.nth--) return i;
	}
	return 0;
}

void recv_touch_ask(RecvTouch* t, const RecvState* st, RecvOp op, int from, int to) {
	const int last = RECV_LIST + RECV_SLOTS - 1;
	if (from < RECV_LIGHTER || from > last || !st->item[from].id) return;
	if (op == RECV_COMBINE && (from < RECV_LIST || to < RECV_LIST || to > last || to == from || !st->item[to].id)) return;
	t->op = op;
	t->from = which(st, from);
	if (op == RECV_COMBINE) t->to = which(st, to);
}

static uint32_t press(Emu* e, RecvTouch* t, int action) {
	t->frames = 0;
	++t->presses;
	t->bit = 1u << action;
	return t->press = key_for(e, action);
}

static uint32_t over(RecvTouch* t, RecvEnd end) {
	t->end = end;
	t->phase = RECV_CLOSED;
	return t->press = 0;
}

/* one button towards what was asked, the list or its command box waiting */
static uint32_t act(Emu* e, RecvTouch* t, bool list, bool second) {
	const int cursor = (int) emu_read32(e, MENU_CURSOR);
	if (t->presses > MOST_PRESSES) t->sent = true; /* (it can't be reached: back out) */
	if (t->sent) { /* the game has done it, or said no: out of the choice, and the box */
		if (!list) return press(e, t, DO_CANCEL);
		t->op = RECV_NOTHING;
		t->phase = RECV_READY;
		return 0;
	}
	if (list || second) {
		const int at = place_of(e, second ? t->to : t->from);
		if (!at) {
			t->sent = true;
			return 0;
		}
		if (cursor < at) return press(e, t, DO_RIGHT);
		if (cursor > at) return press(e, t, cursor > RECV_LIST ? DO_LEFT : DO_UP); /* (the lighter is above the list) */
		t->sent = second;
		return press(e, t, DO_CONFIRM);
	}
	/* the command box: EQUIP or USE first, then CHECK, then COMBINE */
	const int want = t->op == RECV_COMBINE ? 2 : t->op == RECV_CHECK ? 1 : 0;
	if ((int) emu_read8(e, MENU_COMMAND) != want) return press(e, t, DO_DOWN);
	t->sent = t->op != RECV_COMBINE;
	if (t->op == RECV_CHECK) t->phase = RECV_SHOWING;
	return press(e, t, DO_CONFIRM);
}

uint32_t recv_touch(Emu* e, RecvTouch* t, uint32_t player) {
	if (t->phase == RECV_CLOSED) return 0;
	const uint32_t seen = emu_read32(e, SYS_PAD_ON);
	/* (the pause and map screens set the menu's task too: only the item screen's own flag says it's opening) */
	const bool up = t->phase == RECV_OPENING ? (emu_read32(e, SYS_STATUS) & STATUS_ITEMS) != 0 : recv_item_screen(e);
	++t->frames;
	if (t->press) { /* a button stays down until the game has read it */
		if (!(seen & t->bit) && t->frames <= 20) return t->press;
		t->press = 0;
		t->frames = 0;
	}

	if (t->phase == RECV_SHOWING && up) { /* the player looks, turns it, goes on in its text, and leaves it */
		const int mode = emu_read16(e, MENU_MODE);
		if (mode == MODE_SHOW) t->shown = true;
		if (!t->shown || mode != MODE_LIST) return t->shown ? player : 0;
		t->phase = RECV_READY;
		t->op = RECV_NOTHING;
		t->hold = false;
		t->frames = 0;
	}
	if (!up) {
		if (t->phase != RECV_OPENING) { /* closed, or an item used where it belongs: the game leaves its screen by itself, and the scene goes on */
			return (emu_read32(e, SYS_TASKS) & TASK_PLAY) || t->frames > PATIENCE ? over(t, RECV_DONE) : 0;
		}
		if (t->presses && t->frames < 4) return player; /* (it takes the button in the frame it reads it) */
		/* (until the game takes it, it goes on, and the buttons are the player's: a zombie has them, say) */
		if (seen & 1u << DO_ITEMS || !recv_can_touch(e)) return t->frames > LOWERS_GUN ? over(t, RECV_BUSY) : player;
		return t->presses == 3 ? over(t, RECV_BUSY) : press(e, t, DO_ITEMS);
	}
	if (t->frames > PATIENCE) return over(t, RECV_LOST);
	if (seen) return 0; /* (the next button waits until the last is seen let go) */

	const uint32_t flags = emu_read32(e, MENU_FLAGS);
	const int mode = emu_read16(e, MENU_MODE), step = emu_read16(e, MENU_STEP);
	if (!(emu_read32(e, SYS_TASKS) & TASK_MENU) || (flags & FLAG_LEAVING)) return 0;
	if (emu_read32(e, SYS_STATUS) & STATUS_MESSAGE) return t->presses > 2 * MOST_PRESSES ? 0 : press(e, t, DO_CONFIRM);
	if (flags & (FLAG_OPENING | FLAG_HEALING | FLAG_BOX_CLOSING)) return 0;
	const bool list = mode == MODE_LIST && step == 1;
	const bool second = mode == MODE_COMMAND && step == 2 && emu_read8(e, MENU_SUB) == 1;
	if (!list && !second && !(mode == MODE_COMMAND && step == 1)) return 0;

	if (t->phase == RECV_OPENING) t->phase = RECV_READY;
	if (t->phase == RECV_READY && t->op != RECV_NOTHING) {
		t->phase = RECV_ACTING;
		t->presses = 0;
		t->sent = false;
	}
	if (t->phase == RECV_ACTING) return act(e, t, list, second);
	if (t->phase == RECV_READY && t->hold) return t->frames = 0;
	t->phase = RECV_CLOSING;
	return press(e, t, list ? DO_ITEMS : DO_CANCEL);
}
