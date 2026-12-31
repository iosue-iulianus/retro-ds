/* ChuChu Rocket!'s second screen in a play session (CCR-1 on,
 * docs/games/chuchu-rocket.md): while a board is up, that board, cut from
 * the game's own picture and as large as fits. A finger put on a tile brings
 * player 1's cursor there; slid, it lays an arrow that way: the game's own
 * button, pressed with its cursor held on that tile. Elsewhere the VMU. */
#include "chuchu.h"
#include "game_screens.h"
#include "i18n.h"

#include <math.h>
#include <string.h>

#define ARROW_KEYS (K_X | K_B | K_Y | K_A) /* the pad's Y, A, X and B: up, down, left, right */
/* The game looks at the pad and its cursor every other frame: an arrow's
 * button is held for three of ours, and let go for two before the next */
#define PRESS 3
#define APART 2
#define POINT 2
/* how far a finger slides, in tiles, before it says a way; nearly diagonal, it has to go further */
#define SLIDE 0.3f
#define SLIDE_SURE 0.7f
#define CLEAR_WAY 1.25f
/* frames after a board goes that a touch is still taken for one of its last (CCR-6) */
#define AFTER 60

typedef struct {
	int col, row;
	uint32_t key; /* 0: the cursor alone */
} Act;

static ChuState st;
static Act acts[8];      /* to do, the first one now */
static int nActs, held;  /* held: frames the first one has had */
static int apart = APART;/* frames since an arrow's button was down */
static int after;        /* frames left of AFTER */
static struct {
	bool down, used;     /* used: this touch has laid its arrow */
	float x, y;          /* where it came down, in tiles */
	int col, row;
} finger;

static void forget(void) {
	nActs = held = 0, apart = 0, after = 0;
	memset(&finger, 0, sizeof finger);
}

static bool cr_open(const char* rom, const char* code) {
	(void) rom, (void) code;
	memset(&st, 0, sizeof st);
	forget();
	fprintf(stderr, "second screen: ChuChu Rocket!'s board, played by touch\n");
	return true;
}

static void cr_close(void) {
	memset(&st, 0, sizeof st);
	forget();
}

static void act(uint32_t key) {
	if (nActs < (int) (sizeof acts / sizeof *acts)) acts[nActs++] = (Act) { finger.col, finger.row, key };
}

static void act_done(void) {
	memmove(acts, acts + 1, (size_t) --nActs * sizeof *acts);
	held = 0;
}

/* the keys before the game gets them (game.c): CCR-3, CCR-4 */
static uint32_t cr_keys(uint32_t keys) {
	if (!st.play) {
		nActs = held = 0;
	} else if (nActs) {
		const Act a = acts[0];
		if (a.key && !held && apart < APART) {
			keys &= ~(uint32_t) ARROW_KEYS;
		} else {
			Write w[CHU_WRITES];
			int nOk, n = chu_cursor(&emu, a.col, a.row, w);
			const WriteRange* ok = chu_write_ranges(&nOk);
			if (n) emu_apply(&emu, "CCR-3 the cursor to the finger's tile", w, n, ok, nOk);
			if (a.key) keys = (keys & ~(uint32_t) ARROW_KEYS) | a.key;
			if (++held >= (a.key ? PRESS : POINT)) act_done();
		}
	}
	apart = keys & ARROW_KEYS ? 0 : apart + 1;
	return keys;
}

static void cr_tick(void) {
	chu_read(&emu, &st);
	after = st.board ? AFTER : after > 0 ? after - 1 : 0;
}

static bool board_up(void) {
	return nScreens == 2 && st.board;
}

/* where the game's whole picture goes on screen s for the board to fill it:
 * box, the board's place there; k, screen pixels to one of the picture's lines */
static SDL_Rect place(int s, SDL_Rect* box, ChuRect* tile, float* k) {
	const SDL_Rect r = screens[s].rect;
	const float wide = 480.0f * picW / picH;
	const ChuRect b = chu_board(wide, tile);
	*k = fminf(r.w / b.w, r.h / b.h);
	const float x = (r.w - b.w * *k) / 2, y = (r.h - b.h * *k) / 2;
	*box = (SDL_Rect) { (int) lroundf(x), (int) lroundf(y), (int) lroundf(b.w * *k), (int) lroundf(b.h * *k) };
	return (SDL_Rect) { (int) lroundf(x - b.x * *k), (int) lroundf(y - b.y * *k), (int) lroundf(wide * *k), (int) lroundf(480 * *k) };
}

/* CCR-2 */
static bool cr_draw(int s) {
	if (!board_up()) return false;
	SDL_Rect box;
	ChuRect tile;
	float k;
	const SDL_Rect whole = place(s, &box, &tile, &k), r = screens[s].rect;
	ui_fill(s, (SDL_Rect) { 0, 0, r.w, r.h }, borderColor);
	box.x += r.x, box.y += r.y; /* (a clip is the window's) */
	ui_clip(s, &box);
	game_picture_whole(s, whole);
	ui_clip(s, NULL);
	return true;
}

/* the way a finger has slid, as the game's button; 0: not far enough to say */
static uint32_t way(float dx, float dy) {
	const float ax = fabsf(dx), ay = fabsf(dy), far = fmaxf(ax, ay);
	if (far < SLIDE || (far < SLIDE_SURE && far < CLEAR_WAY * fminf(ax, ay))) return 0;
	return ax > ay ? dx > 0 ? K_A : K_Y : dy > 0 ? K_B : K_X;
}

static int cr_touch(const Pointer* p) {
	if (nScreens != 2 || p->screen != 1 - game_screen()) return 0;
	if (!st.board) {
		/* (not RetroDS's menu, which a touch on the VMU opens) */
		const bool last = after > 0 || finger.down;
		if (p->kind == 2) finger.down = false;
		return last;
	}
	SDL_Rect box;
	ChuRect tile;
	float k;
	const SDL_Rect whole = place(p->screen, &box, &tile, &k);
	const float x = ((p->x - whole.x) / k - tile.x) / tile.w, y = ((p->y - whole.y) / k - tile.y) / tile.h;
	if (!st.play) {
		finger.down = false; /* CCR-6 */
	} else if (p->kind == 1) {
		finger.down = x >= 0 && y >= 0 && x < CHU_COLS && y < CHU_ROWS;
		finger.used = false;
		finger.x = x, finger.y = y;
		if (finger.down) finger.col = (int) x, finger.row = (int) y, act(0); /* CCR-3 */
	} else if (finger.down && (p->kind == 2 || p->kind == 3)) {
		const uint32_t key = finger.used ? 0 : way(x - finger.x, y - finger.y);
		if (key) {
			finger.used = true;
			act(key); /* CCR-4 */
		} else if (p->kind == 2 && !finger.used && st.puzzle && chu_arrow(&emu, finger.col, finger.row)) {
			act(K_X); /* CCR-5 (any arrow's button takes back the one that's there) */
		}
		if (p->kind == 2) finger.down = false;
	}
	return 1;
}

/* another moment of the game: what a finger asked was for the one before */
static void cr_state_load(const uint8_t* b, size_t n, bool replay) {
	(void) b, (void) n, (void) replay;
	forget();
}

const GameModule chuchuModule = {
	.sys = SYS_DC,
	.ids = { "MK-51049" }, /* USA */
	.name = "ChuChu Rocket!",
	.title = "ChuChu Rocket!",
	.helpTitle = "ChuChu Rocket!",
	.help = N_("The board, large, and played by touch: put a finger on a tile and slide the way the mice should go. In a puzzle, tap an arrow to take it back. The game's own buttons all still work."),
	.secondScreen = true,
	.logoScreen = true,
	.open = cr_open,
	.close = cr_close,
	.keys = cr_keys,
	.tick = cr_tick,
	.draw = cr_draw,
	.shows_picture = board_up,
	.touch = cr_touch,
	.state_load = cr_state_load,
	.restart = forget,
};
