/* Menu haptics (#109, haptics.h). What's asked for here was measured on the
 * Duo from the best of Android's frontends (the owner, Dec 11, 2026): every
 * vibration Android's built-in tick; one move, one tick; the selection
 * passing several items at once, six to eight ticks 40 to 55 ms apart, each
 * cutting off the one before. */
#include "haptics.h"

#include "ui.h"
#ifdef __ANDROID__
#include "android.h"
#endif

#include <stdio.h>
#include <stdlib.h>

#define TICK_GAP_MS 45 /* between the ticks of one change */
#define TICK_MIN_MS 40 /* never two closer than this */
#define TICK_MAX 8     /* the most for one change */

static const Config* cfg;
static bool told; /* a menu was told last frame: where, row, col are its */
static int where, row, col;
static int want; /* ticks asked for since the last frame (haptics_tick) */
/* The last ticks sent: n of them still to play, the next at nextAt, then
 * every TICK_GAP_MS; and when the last one played (played: there was one).
 * Android plays them from a timer of its own (a frame here is too coarse);
 * this is the same sum, so a new change knows what has played. */
static int leftN;
static Uint32 nextAt, lastAt;
static bool played;

void haptics_init(const Config* c) {
	cfg = c;
}

bool haptics_available(void) {
	const char* e = getenv("RETRODS_HAPTICS");
	if (e && *e) return atoi(e) != 0;
#ifdef __ANDROID__
	return android_has_vibrator();
#else
	return ui_scripted();
#endif
}

static void settle(Uint32 now) {
	while (leftN > 0 && (Sint32) (now - nextAt) >= 0) lastAt = nextAt, played = true, nextAt += TICK_GAP_MS, --leftN;
}

static void send(int n) {
	if (!cfg || !cfg->haptics || !haptics_available()) return;
	Uint32 now = ui_clock_ms();
	settle(now);
	int wait = played && now - lastAt < TICK_MIN_MS ? (int) (TICK_MIN_MS - (now - lastAt)) : 0;
	leftN = n, nextAt = now + (Uint32) wait;
	/* (a scripted run: for the tests, on the PC and on a device) */
	if (ui_scripted()) fprintf(stderr, "haptics: %d tick%s%s (menu %d.%d, item %d,%d)\n", n, n == 1 ? "" : "s", wait ? ", held back" : "", where & 0xFF, where >> 8,
	                           row, col);
#ifdef __ANDROID__
	android_menu_ticks(n, wait, TICK_GAP_MS);
#endif
}

void haptics_tick(void) {
	if (want < 1) want = 1;
}

void haptics_menu(int w, int r, int c) {
	bool roll = (w & HP_ROLL) != 0;
	w &= ~HP_ROLL;
	int n = want;
	want = 0;
	/* (what changed with nothing pressed or touched isn't the player's move: a list that came, a notice that opened) */
	bool moved = told && ui_input_now();
	if (moved && w != where) {
		/* another menu, page or tab: one tick, or onto the row it was left on, one for each row down to it */
		n = SDL_max(n, roll ? SDL_clamp(r + c, 1, TICK_MAX) : 1);
	} else if (moved && (r != row || c != col)) {
		/* a move: one tick, however far it went (round from the last row to the first, past greyed-out
		 * rows); a page's jump (L1 / R1), one for each row and column passed */
		bool jump = btn_pressed(B_L) || btn_pressed(B_R);
		n = SDL_max(n, jump ? SDL_min(abs(r - row) + abs(c - col), TICK_MAX) : 1);
	}
	told = true, where = w, row = r, col = c;
	if (n > 0) send(n);
}

void haptics_none(void) {
	want = 0;
	if (!told) return;
	told = false;
	settle(ui_clock_ms());
	if (leftN > 0) {
		leftN = 0;
		if (ui_scripted()) fprintf(stderr, "haptics: stopped\n");
#ifdef __ANDROID__
		android_menu_ticks(0, 0, 0);
#endif
	}
}
