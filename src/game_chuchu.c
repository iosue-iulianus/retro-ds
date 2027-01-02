/* ChuChu Rocket!'s two screens in a play session (CCR-1 on,
 * docs/games/chuchu-rocket.md): while a board is up, that board on the second
 * screen, cut from the game's own picture and as large as fits. A finger put on
 * a tile brings player 1's cursor there; slid, it lays an arrow that way: the
 * game's own button, pressed with its cursor held on that tile. The game's
 * screen then has what else the game shows (CCR-9 on), put together from the
 * disc's pictures (chuchu_art.c). Elsewhere the game as it is, and the VMU. */
#include "chuchu.h"
#include "chuchu_art.h"
#include "game_screens.h"
#include "i18n.h"

#include <math.h>
#include <stdlib.h>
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

typedef struct {
	ChuCursor on;
	int col, row;
	uint32_t key; /* 0: the cursor alone */
	int tool;     /* the editor's it's for */
} Act;

static ChuState st;
static Act acts[64];     /* to do, the first one now (a wall drawn in one go is many) */
static int nActs, held;  /* held: frames the first one has had */
static int apart = APART;/* frames since an arrow's button was down */
static struct {
	bool down, used;     /* used: this touch has laid its arrow */
	float x, y;          /* where it came down, in tiles */
	int col, row;
} finger;

/* CCR-13: a menu's option touched, pressed as the game's buttons until the
 * menu goes: to the option first, where there are two to go between */
static struct {
	ChuMenu menu;     /* being answered */
	int option;
	int frames;
	uint32_t key;
	int on;           /* the option a finger is on, -1 none */
} answer = { .on = -1 };
static int menuFrames;    /* since the menu that's up came up */
static int leaving;       /* frames it's been kept up after the game was done with it */
#define PICTURE_LATE 3
#define MENU_SETTLED 20   /* ... before it takes a touch: one meant for the board isn't an answer */
#define ANSWER_EVERY 10   /* frames from one press to the next, if it's still up */
#define ANSWER_MOST 240

/* CCR-14: Start Dash or Cancel on the game's screen, under a finger: the
 * trigger is down while the finger is, and for PRESS frames at least */
typedef struct {
	uint32_t key; /* 0: neither */
	bool on;      /* the finger is still there */
	int frames;
} Button;
static Button button;

/* CCR-17: what a touch in the game's own menus asks for: a button, or the item
 * touched, walked to with the D-pad (and entered) */
#define STEP_ON 2         /* frames a step is held, and let go: the game counts each at that */
#define STEP_OFF 2
#define WALK_MOST 3       /* walks to one item, if the game went elsewhere meanwhile */
static struct {
	ChuPage page;     /* where it was asked; none: nothing is */
	int target;       /* the item, -1 for a button alone */
	uint32_t steps[24];
	int nSteps, frames, walks;
	uint32_t key;     /* pressed at the end, 0 for nothing */
} ask;
static int pageFrames;    /* since the menu came up */
static int touched;       /* what a finger came down on, 0 nothing */

/* CCR-20: a finger building on Puzzle Edit's board */
static struct {
	bool down, used;
	int vx, vy;          /* the corner of tiles the finger is nearest to */
	bool begun, clears;  /* walls: this stroke has one, and takes them away */
	uint32_t done[CHU_ROWS + 1]; /* the walls of this stroke: a bit across, and one down from 16 on */
	float x, y, fromX, fromY;
} build;

/* ---- the game's screen (CCR-9) */
static char disc[1100];
static ChuArt* art;
static int artLanguage = -1; /* the one loaded, or tried */
static SDL_Texture* artTex[2];
/* A piece of the game's picture kept after it has gone from there: a puzzle's
 * name, and the board as a run failed (CCR-10) */
typedef struct {
	uint32_t* px;
	int w, h;
	SDL_Texture* tex[2];
	bool old[2];  /* px is newer than the texture */
} Kept;
static Kept name, lastTry;
static Kept plain;           /* the title's picture where its blinking line is, without it (CCR-18) */
static Kept meter;           /* as it was: an ending's banner lies over it */
static Kept times;           /* a challenge's, in the panels of its end: the picture's own (CCR-13) */
static Kept field;           /* the board as it was before a menu came up over it (CCR-13) */
static int shownStage = -1;  /* the stage they're of */
static bool tryKept;         /* this failed run's */
#define CIRCLED 45           /* frames after a run fails: the game's red circle has closed in */
static int computer;         /* a bit a player's box that says it's the computer's */

static void kept_drop(Kept* k) {
	free(k->px);
	k->px = NULL;
}
static void kept_textures_drop(Kept* k) {
	ui_free_image(k->tex);
	k->old[0] = k->old[1] = true;
}
/* a rectangle of the game's picture, in its own pixels */
static SDL_Rect in_picture(ChuRect r) {
	const float k = emu.h / 480.0f, kx = k * ((float) emu.w / emu.h) / ((float) picW / picH);
	SDL_Rect p = { (int) lroundf(r.x * kx), (int) lroundf(r.y * k), (int) lroundf(r.w * kx), (int) lroundf(r.h * k) }, all = { 0, 0, emu.w, emu.h }, in;
	return SDL_IntersectRect(&p, &all, &in) ? in : (SDL_Rect) { 0 };
}
static void keep(Kept* k, ChuRect r) {
	const SDL_Rect p = in_picture(r);
	if (!emu.fb || p.w <= 0 || p.h <= 0) return;
	if (!k->px || k->w != p.w || k->h != p.h) {
		kept_drop(k), kept_textures_drop(k);
		if (!(k->px = malloc((size_t) p.w * p.h * 4))) return;
		k->w = p.w, k->h = p.h;
	}
	for (int y = 0; y < p.h; ++y) memcpy(k->px + (size_t) y * p.w, emu.fb + (size_t) (p.y + y) * emu.w + p.x, (size_t) p.w * 4);
	for (size_t i = 0; i < (size_t) p.w * p.h; ++i) k->px[i] |= 0xFF000000u;
	k->old[0] = k->old[1] = true;
}
static bool kept_ready(Kept* k) {
	for (int i = 0; k->px && i < nViews; ++i) {
		if (!k->tex[i]) k->tex[i] = native_texture(i, k->w, k->h, SDL_BLENDMODE_BLEND), k->old[i] = true;
		if (!k->tex[i]) return false;
		if (k->old[i]) ui_update_texture(k->tex[i], k->px, k->w * 4), k->old[i] = false;
	}
	return k->px != NULL;
}

/* how wide the game's picture is in its 480 lines */
static float wide(void) {
	return 480.0f * picW / picH;
}
/* a pixel of it, at a place of its 640 (the middle stays the middle in widescreen) */
static uint32_t pixel(float x, float y) {
	const SDL_Rect p = in_picture((ChuRect) { wide() / 2 - 320 + x, y, 2, 2 });
	return emu.fb && p.w > 0 ? emu.fb[(size_t) p.y * emu.w + p.x] : 0;
}
static bool near_color(uint32_t p, int r, int g, int b) {
	return abs((int) (p & 255) - r) < 40 && abs((int) (p >> 8 & 255) - g) < 40 && abs((int) (p >> 16 & 255) - b) < 40;
}

/* the clock and the meter: the picture's own, where nothing lies over them while it's played */
static const ChuRect CLOCK = { 0, 21, 128, 102 }, METER = { 38, 152, 64, 284 };
/* a challenge's times, one under the other */
static const ChuRect TIMES = { 387, 249, 121, 127 };
/* the puzzle's name in its frame, where the game has it while it's played */
static const ChuRect NAME = { 316, 365, 278, 34 };
/* it's there and nothing lies over it: its dark blue frame is whole */
static bool name_clear(void) {
	if (!st.play || !st.planning || st.row > CHU_ROWS - 3) return false;
	for (int i = 0; i < 12; ++i) {
		const float x = NAME.x + 24 + i * 21;
		if (!near_color(pixel(x, NAME.y + 1), 57, 41, 121) || !near_color(pixel(x, NAME.y + 32), 57, 41, 121)) return false;
	}
	return true;
}

/* what's round its rounded frame, the board's fence and the arrows' panel, left out */
static void name_keep(void) {
	keep(&name, (ChuRect) { NAME.x + wide() / 2 - 320, NAME.y, NAME.w, NAME.h });
	for (int y = 0; name.px && y < name.h; ++y) {
		uint32_t* row = name.px + (size_t) y * name.w;
		for (int x = 0; x < name.w / 8 && !near_color(row[x], 57, 41, 121); ++x) row[x] = 0;
		for (int x = name.w - 1; x > name.w - name.w / 8 && !near_color(row[x], 57, 41, 121); --x) row[x] = 0;
	}
}

/* ---- CCR-18: the title's line, and the hint under a list of stages */
static const ChuRect LINE = { 172, 358, 274, 38 }, HINT = { 16, 372, 328, 30 };
/* the title's line blinks: 1 it's there, 0 it isn't, -1 something in between */
static int line_there(void) {
	static const short INK[][2] = { { 182, 376 }, { 214, 376 }, { 280, 379 }, { 324, 379 }, { 341, 376 }, { 417, 376 } };
	const int n = (int) (sizeof INK / sizeof *INK);
	int dark = 0;
	for (int i = 0; i < n; ++i) dark += near_color(pixel(INK[i][0], INK[i][1]), 0, 0, 0);
	return dark == n ? 1 : dark ? -1 : 0;
}
/* how light the game has a bar just now, 0 to 1: its orange at n places of a
 * line of it, all alike (it fades in and out with its page); 0: it isn't there */
static float bar_light(float x0, float x1, float y, int n) {
	float light = 0;
	for (int i = 0; i < n; ++i) {
		const uint32_t c = pixel(x0 + (x1 - x0) * i / (n - 1), y);
		const int r = (int) (c & 255), g = (int) (c >> 8 & 255), b = (int) (c >> 16 & 255);
		if (r < 12 || abs(g - r * 180 / 246) > 12 || b > 45) return 0;
		const float l = fminf(1, r / 244.0f);
		if (i && fabsf(l - light) > 0.06f) return 0;
		light = l;
	}
	return light;
}
/* the board in the picture, whichever is up */
static ChuRect board_rect(ChuRect* tile) {
	return st.game == CHU_EDIT ? chu_edit_board(wide(), tile) : chu_board(wide(), tile);
}
/* the pieces kept, and what the boxes say, as the game goes on */
static void keep_up(void) {
	const int stage = st.game == CHU_PUZZLE ? st.stage : -1;
	if (stage != shownStage) shownStage = stage, kept_drop(&name), kept_drop(&lastTry);
	if (stage >= 0) {
		if (!name.px && name_clear()) name_keep();
		if (!st.failed) tryKept = false;
		if (st.failed >= CIRCLED && !tryKept) {
			tryKept = true;
			ChuRect tile;
			keep(&lastTry, board_rect(&tile));
		}
	}
	if (st.menu == CHU_CLEARED && !leaving) keep(&times, (ChuRect) { TIMES.x + wide() / 2 - 320, TIMES.y, TIMES.w, TIMES.h });
	if (st.page != CHU_TITLE) kept_drop(&plain);
	else if (!line_there() && pageFrames > 10) keep(&plain, (ChuRect) { LINE.x + wide() / 2 - 320, LINE.y, LINE.w, LINE.h });
	if (!st.game || st.menu == CHU_CARD) kept_drop(&field), kept_drop(&meter); /* (another game begins) */
	if (st.game && !st.menu && !st.asks && frameCount % 12 == 0) {
		ChuRect tile;
		keep(&field, board_rect(&tile));
	}
	if (st.play && st.game != CHU_PUZZLE && st.game != CHU_EDIT && frameCount % 6 == 0) keep(&meter, (ChuRect) { wide() / 2 - 320 + METER.x, METER.y, METER.w, METER.h });
	if (st.game != CHU_BATTLE && st.game != CHU_TEAM) {
		computer = 0;
	} else if (st.play) {
		/* (a light plate under the name; the crowns and cursors over it come and go) */
		static const short AT[2][CHU_PLAYERS][2] = { { { 150, 376 }, { 272, 376 }, { 394, 376 }, { 516, 376 } }, { { 140, 392 }, { 500, 392 }, { 140, 425 }, { 500, 425 } } };
		for (int i = 0; i < CHU_PLAYERS; ++i) {
			int light = 0;
			for (int k = 0; k < 7; ++k) light += near_color(pixel(AT[st.game == CHU_TEAM][i][0] + k * 10, AT[st.game == CHU_TEAM][i][1]), 232, 232, 240);
			if (light >= 4) computer |= 1 << i;
		}
	}
}

/* the art in the game's language; false: it can't be had */
static bool art_ready(void) {
	if (artLanguage != st.language) {
		const Uint64 t0 = SDL_GetPerformanceCounter();
		ui_free_image(artTex);
		chu_art_free(art);
		art = chu_art_load(disc, artLanguage = st.language);
		fprintf(stderr, "ChuChu Rocket!: its pictures %s from the disc (language %d), %.0f ms\n", art ? "read" : "can't be read", artLanguage, (SDL_GetPerformanceCounter() - t0) * 1000.0 / SDL_GetPerformanceFrequency());
	}
	for (int i = 0; art && i < nViews; ++i) {
		if (artTex[i]) continue;
		if (!(artTex[i] = native_texture(i, art->w, art->h, SDL_BLENDMODE_BLEND))) return false;
		ui_update_texture(artTex[i], art->px, art->w * 4);
	}
	return art != NULL;
}

/* a part of the picture's 640, on the screen it's shown on at img */
static SDL_Rect over_picture(SDL_Rect img, float x, float y, float w, float h) {
	const float kx = img.w / wide(), ky = img.h / 480.0f, x0 = img.x + (wide() / 2 - 320 + x) * kx, y0 = img.y + y * ky;
	return (SDL_Rect) { (int) lroundf(x0), (int) lroundf(y0), (int) lroundf(x0 + w * kx) - (int) lroundf(x0), (int) lroundf(y0 + h * ky) - (int) lroundf(y0) };
}
/* ---- CCR-19: a button as the game's rockets: yellow goes on, blue goes back
 * (and flies that way, where it's the page before) */
enum { BLUE, YELLOW, BACK };
static const SDL_Color NAVY = { 57, 41, 121, 255 }, WHITE = { 255, 255, 255, 255 };
#define ROCKET_W 178.0f
#define ROCKET_H 37.0f
#define ROCKET_IN (ROCKET_W / 2 + CA_ROCKET_LEFT) /* its middle, in the piece: the two start at the same place, the yellow one is a little shorter */
typedef struct { int say; uint32_t key; int look; float x, y, k; } Rocket; /* x, y: its middle */

/* The game's bars that say what A, B and the rest do, each touched word a
 * rocket instead. Where the D-pad still chooses, its "Select" stays beside */
static const struct {
	ChuPage page;
	float x0, x1, y;    /* the game's bar is there: orange along this line */
	ChuRect panel;      /* what's covered */
	int n;
	Rocket rocket[3];
} BARS[] = {
	{ CHU_VMU, 120, 528, 412.5f, { 270, 405, 268, 44 }, 2, { { CA_SAY_CANCEL, K_A, BACK, 339, 427, 0.68f }, { CA_SAY_ENTER, K_B, YELLOW, 469, 427, 0.68f } } },
	{ CHU_WHO, 27, 612, 413.5f, { 302, 406, 320, 46 }, 2, { { CA_SAY_PREVIOUS, K_A, BACK, 385, 429, 0.83f }, { CA_SAY_START_GAME, K_START, YELLOW, 542, 429, 0.83f } } },
	{ CHU_STAGES, 22, 338, 409.5f, { 13, 404, 335, 53 }, 2, { { CA_SAY_PREVIOUS, K_A, BACK, 99, 430.5f, 0.87f }, { CA_SAY_START, K_B, YELLOW, 264, 430.5f, 0.87f } } },
	{ CHU_OPTIONS, 22, 408, 410.5f, { 160, 405, 258, 46 }, 2, { { CA_SAY_PREVIOUS, K_A, BACK, 226.5f, 428, 0.66f }, { CA_SAY_ENTER, K_B, YELLOW, 353, 428, 0.66f } } },
	{ CHU_HELP, 22, 136, 324.5f, { 14, 353, 132, 70 }, 2, { { CA_SAY_ENTER, K_B, YELLOW, 80, 372, 0.68f }, { CA_SAY_PREVIOUS, K_A, BACK, 80, 404, 0.68f } } },
	{ CHU_HELP, 95, 560, 412.5f, { 85, 403, 487, 42 }, 3, { { CA_SAY_PREVIOUS, K_A, BACK, 169, 424, 0.84f }, { CA_SAY_HELP, K_Y, BLUE, 328, 424, 0.84f }, { CA_SAY_NEXT, K_B, YELLOW, 487, 424, 0.84f } } },
	/* Puzzle Edit's: its questions come first, a list is behind them */
	{ CHU_CHECKING, 488, 598, 415, { 472, 404, 146, 43 }, 1, { { CA_SAY_CANCEL, K_A, BACK, 545, 425.5f, 0.72f } } },
	{ CHU_FILES, 388, 482, 269.5f, { 360, 264, 150, 78 }, 2, { { CA_SAY_YES, K_B, YELLOW, 436, 286, 0.72f }, { CA_SAY_NO, K_A, BACK, 434, 320, 0.72f } } },
	{ CHU_FILES, 396, 490, 269.5f, { 368, 264, 150, 78 }, 2, { { CA_SAY_YES, K_B, YELLOW, 444, 286, 0.72f }, { CA_SAY_NO, K_A, BACK, 442, 320, 0.72f } } },
	{ CHU_FILES, 450, 509, 323.5f, { 406, 314, 146, 43 }, 1, { { CA_SAY_ENTER, K_B, YELLOW, 480, 335.5f, 0.72f } } },
	{ CHU_FILES, 520, 616, 368.5f, { 494, 394, 142, 68 }, 2, { { CA_SAY_ENTER, K_B, YELLOW, 566, 412.5f, 0.68f }, { CA_SAY_CANCEL, K_A, BACK, 564, 443.5f, 0.68f } } },
	{ CHU_EDITOR, 354, 490, 285.5f, { 345, 281, 154, 85 }, 2, { { CA_SAY_YES, K_B, YELLOW, 423, 304, 0.75f }, { CA_SAY_NO, K_A, BACK, 421, 342.5f, 0.75f } } },
	{ CHU_EDITOR, 405, 490, 268.5f, { 372, 262, 146, 46 }, 1, { { CA_SAY_ENTER, K_B, YELLOW, 446, 285, 0.74f } } },
};
static bool barsCovered; /* the game's screen has its covers */
/* the bar that's up, -1 none */
static int bar_there(float* light) {
	for (int i = 0; i < (int) (sizeof BARS / sizeof *BARS); ++i) {
		if (BARS[i].page == st.page && (*light = bar_light(BARS[i].x0, BARS[i].x1, BARS[i].y, 9)) > 0) return i;
	}
	return -1;
}
/* ... with its rockets (in Japanese the game's own stay) */
static int bar_up(float* light) {
	if (!art || !art->at[CA_SAY_START].w || (!barsCovered && st.page != CHU_EDITOR)) return -1;
	return bar_there(light);
}
/* how large a word is on a rocket of size k: as the game's own, or what fits */
static float say_k(int say, float k) {
	return fminf(k * 1.05f, ROCKET_W * k * 0.76f / art->at[say].w);
}
static float rocket_in(const Rocket* o) {
	return o->look == BACK ? art->at[CA_ROCKET + BACK].w - ROCKET_IN : ROCKET_IN;
}
static void bar_over_game(int s, SDL_Rect img) {
	float light = 0;
	const int i = bar_up(&light);
	if (i < 0 || !art_ready()) return;
	const ChuRect b = BARS[i].panel;
	const SDL_Rect r = over_picture(img, b.x, b.y, b.w, b.h);
	const int edge = over_picture(img, 0, 0, 2.5f, 1).w, round = over_picture(img, 0, 0, 7, 1).w;
	ui_fill_round(s, r, NAVY, round);
	ui_fill_round(s, (SDL_Rect) { r.x + edge, r.y + edge, r.w - 2 * edge, r.h - 2 * edge }, WHITE, round - edge);
	for (int n = 0; n < BARS[i].n; ++n) {
		const Rocket* o = &BARS[i].rocket[n];
		const int id = CA_ROCKET + o->look, rw = art->at[id].w, rh = art->at[id].h, w = art->at[o->say].w, h = art->at[o->say].h;
		const float k = say_k(o->say, o->k);
		ui_image_part_smooth(s, artTex, (SDL_Rect) { art->at[id].x, art->at[id].y, rw, rh }, over_picture(img, o->x - rocket_in(o) * o->k, o->y - rh * o->k / 2, rw * o->k, rh * o->k));
		ui_image_part_smooth(s, artTex, (SDL_Rect) { art->at[o->say].x, art->at[o->say].y, w, h }, over_picture(img, o->x - w * k / 2, o->y - h * k / 2, w * k, h * k));
	}
	if (light < 1) ui_fill_round(s, r, (SDL_Color) { 0, 0, 0, (uint8_t) lroundf(255 * (1 - light)) }, round);
}
static void cr_over_game(int s, SDL_Rect img, bool covers) {
	barsCovered = covers;
	if (!covers || !art || nScreens != 2) return;
	int id = -1;
	float x = HINT.x, y = HINT.y, light = 1;
	bar_over_game(s, img);
	if (st.page == CHU_TITLE && line_there() == 1 && kept_ready(&plain)) {
		ui_image_part_smooth(s, plain.tex, (SDL_Rect) { 0, 0, plain.w, plain.h }, over_picture(img, LINE.x, LINE.y, LINE.w, LINE.h));
		id = CA_TAP_START, x = 320 - art->at[id].w / 2.0f, y = 361;
	} else if (st.page == CHU_STAGES && (light = bar_light(HINT.x + 8, HINT.x + 320, HINT.y + 25, 9)) > 0) {
		if (st.mode == CHU_MODE_PUZZLE) id = CA_TAP_SET;
		else if (st.mode != CHU_MODE_CHALLENGE) id = CA_TAP_POINTS;
	}
	if (id < 0 || !art->at[id].w || !art_ready()) return;
	ui_image_part_smooth(s, artTex, (SDL_Rect) { art->at[id].x, art->at[id].y, art->at[id].w, art->at[id].h }, over_picture(img, x, y, art->at[id].w, art->at[id].h));
	if (light < 1) ui_fill_round(s, over_picture(img, x, y, art->at[id].w, art->at[id].h), (SDL_Color) { 0, 0, 0, (uint8_t) lroundf(255 * (1 - light)) }, over_picture(img, 0, 0, 5, 5).w);
}

/* A page is laid out on PAGE_W x PAGE_H, in the middle of its screen and as large as fits */
#define PAGE_W 853.0f
#define PAGE_H 480.0f
typedef struct { int s; float x, y, k; } Page;
static SDL_Rect on_page(const Page* p, float x, float y, float w, float h) {
	const int x0 = (int) lroundf(p->x + x * p->k), y0 = (int) lroundf(p->y + y * p->k);
	return (SDL_Rect) { x0, y0, (int) lroundf(p->x + (x + w) * p->k) - x0, (int) lroundf(p->y + (y + h) * p->k) - y0 };
}
static void put(const Page* p, int id, float x, float y, float k) {
	const int w = art->at[id].w, h = art->at[id].h;
	ui_image_part_smooth(p->s, artTex, (SDL_Rect) { art->at[id].x, art->at[id].y, w, h }, on_page(p, x, y, w * k, h * k));
}
/* a part of a piece, x and y from the piece's corner */
static void put_part(const Page* p, int id, SDL_Rect part, float x, float y, float k) {
	ui_image_part_smooth(p->s, artTex, (SDL_Rect) { art->at[id].x + part.x, art->at[id].y + part.y, part.w, part.h }, on_page(p, x, y, part.w * k, part.h * k));
}
/* a white piece on white: without its outermost pixels, which smoothing would mix with what's beside it in the art */
static void put_inside(const Page* p, int id, float x, float y, float k) {
	put_part(p, id, (SDL_Rect) { 1, 1, art->at[id].w - 2, art->at[id].h - 2 }, x + k, y + k, k);
}
static void put_kept(const Page* p, Kept* k, float x, float y, float w, float h) {
	if (kept_ready(k)) ui_image_part_smooth(p->s, k->tex, (SDL_Rect) { 0, 0, k->w, k->h }, on_page(p, x, y, w, h));
}
/* a part of the game's picture as it is now, at a place of its 640 */
static void put_live(const Page* p, ChuRect r, float x, float y, float k) {
	game_picture_lines(p->s, (SDL_FRect) { wide() / 2 - 320 + r.x, r.y, r.w, r.h }, on_page(p, x, y, r.w * k, r.h * k));
}
/* the stars over all of a screen */
static void put_sky(int s, int w, int h) {
	const SDL_Rect sky = { art->at[CA_SKY].x, art->at[CA_SKY].y, art->at[CA_SKY].w, art->at[CA_SKY].h };
	const float k = fmaxf((float) w / sky.w, (float) h / sky.h);
	ui_image_part_smooth(s, artTex, sky, (SDL_Rect) { 0, 0, (int) ceilf(sky.w * k), (int) ceilf(sky.h * k) });
}
/* three digits, as the boxes have them */
static void put_score(const Page* p, int n, float x, float y, float k) {
	n = n < 0 ? 0 : n > 999 ? 999 : n;
	for (int i = 2; i >= 0; --i, n /= 10) put(p, CA_SCORE + n % 10, x + i * 31 * k, y, k);
}
static void put_meter(const Page* p, float x, float y, float k) {
	if (meter.px) put_kept(p, &meter, x, y, METER.w * k, METER.h * k);
	else if (!st.menu || st.menu == CHU_CARD) put_live(p, METER, x, y, k);
}

static void put_rocket(const Page* p, const Rocket* o) {
	const float k = say_k(o->say, o->k), w = art->at[o->say].w * k, h = art->at[o->say].h * k;
	const int id = CA_ROCKET + o->look;
	put(p, id, o->x - rocket_in(o) * o->k, o->y - art->at[id].h * o->k / 2, o->k);
	put(p, o->say, o->x - w / 2, o->y - h / 2, k);
}
static ChuRect rocket_rect(const Rocket* o) {
	return (ChuRect) { o->x - ROCKET_W * o->k / 2, o->y - ROCKET_H * o->k / 2, ROCKET_W * o->k, ROCKET_H * o->k };
}

static bool rockets(void) {
	return art && art->at[CA_SAY_NEXT].w;
}

/* CCR-14: the white buttons on a puzzle's page */
typedef struct { int id; uint32_t key; float x, y, k; } White;
static const White WHITES[] = { { CA_DASH, K_R, 648, 294, 1.85f }, { CA_CANCEL, K_L, 452, 330, 1.62f }, { CA_PAUSE, K_START, 129, 394, 1.62f } };
#define N_WHITES (sizeof WHITES / sizeof *WHITES)
/* framed as the game has them; one pressed sits a little lower (Pause: w 0 in Japanese) */
static void put_white(const Page* p, const White* b) {
	static const struct { float more; SDL_Color c; } FRAME[] = { { 11, { 58, 8, 104, 255 } }, { 9.5f, { 132, 84, 190, 255 } }, { 7, { 255, 252, 244, 255 } } };
	const float w = art->at[b->id].w * b->k, h = art->at[b->id].h * b->k, y = b->y + (button.key == b->key ? 3 : 0);
	if (!w) return;
	for (int i = 0; i < 3; ++i) ui_fill_round(p->s, on_page(p, b->x - FRAME[i].more, y - FRAME[i].more, w + 2 * FRAME[i].more, h + 2 * FRAME[i].more), FRAME[i].c, (int) lroundf((FRAME[i].more - 3) * p->k));
	put(p, b->id, b->x, y, b->k);
}

/* the VMU as the game draws it, in a frame as the game's, at a page's left */
static void put_vmu(const Page* p) {
	const SDL_Rect room = on_page(p, 20, 104, 372, 262);
	const int edge = SDL_max(2, (int) lroundf(4 * p->k)), dot = SDL_min((room.w - 4 * edge) / VMU_W, (room.h - 4 * edge) / VMU_H);
	const SDL_Rect glass = { room.x + (room.w - dot * VMU_W) / 2, room.y + (room.h - dot * VMU_H) / 2, dot * VMU_W, dot * VMU_H };
	for (int i = 2; i; --i) ui_fill_round(p->s, (SDL_Rect) { glass.x - i * edge, glass.y - i * edge, glass.w + 2 * i * edge, glass.h + 2 * i * edge }, i == 2 ? NAVY : WHITE, i * edge);
	draw_vmu_at(p->s, glass.x, glass.y, dot);
}

/* CCR-10: a puzzle. What's touched is on the right, under the thumb, each
 * trigger on its own side */
static void puzzle_page(const Page* p) {
	const float left = 413;
	const int set = st.stage / CHU_SET, number = st.stage % CHU_SET;
	const bool own = set >= CHU_SETS, over = !st.live && !st.failed; /* (not live while a failed run is shown either) */
	put(p, CA_STAGE, left + 2, 46, 1.5f);
	put(p, CA_DIGIT + (number + 1) / 10, left + 200, 48, 1.3f);
	put(p, CA_DIGIT + (number + 1) % 10, left + 254, 48, 1.3f);
	const int pill = own ? 4 : set;
	if (set <= CHU_SETS) {
		const SDL_Rect r = on_page(p, left + 318, 64, 98, 24);
		const int edge = SDL_max(2, (int) lroundf(3 * p->k));
		ui_fill_round(p->s, (SDL_Rect) { r.x - edge, r.y - edge, r.w + 2 * edge, r.h + 2 * edge }, (SDL_Color) { 57, 41, 121, 255 }, edge * 2);
		ui_fill_round(p->s, r, (SDL_Color) { 255, 255, 255, 255 }, edge);
		put_inside(p, CA_SET + pill, left + 318 + (98 - 144 * 0.66f) / 2, 64 + (24 - 28 * 0.66f) / 2, 0.66f);
	}
	/* the arrows left, by their way, as the game lists them */
	const float k = 0.885f, top = 178;
	put(p, CA_PANEL, left, top, k);
	float x = left + 9 * k;
	for (int way = 0; way < 4; ++way) {
		for (int i = 0; i < st.left[way] && i < 13; ++i, x += 34 * k) put(p, CA_ARROW + way, x, top + 31 * k, k * 33 / 64);
	}
	put_kept(p, &name, left + (NAME.x - 131) * k, top + (NAME.y - 371) * k, NAME.w * k, NAME.h * k);
	/* (solved, the second screen has the buttons: CCR-13) */
	for (size_t i = 0; i < N_WHITES && st.menu != CHU_SOLVED; ++i) put_white(p, &WHITES[i]);
	/* the last try, while there's one to learn from; else the VMU, in a frame as the game's */
	if (lastTry.px && !over) {
		put_kept(p, &lastTry, 18, 96, 373, 280);
		return;
	}
	put_vmu(p);
}

/* the plate with a computer player's name */
static void computer_plate(const Page* p, float x, float y, float w, float h, float k) {
	ui_fill_round(p->s, on_page(p, x, y, w, h), (SDL_Color) { 232, 232, 240, 255 }, SDL_max(1, (int) lroundf(3 * p->k)));
	put(p, CA_COMPUTER, x + (w - 90 * k) / 2, y + (h - 20 * k) / 2, k);
}

/* CCR-11: a battle */
static void battle_page(const Page* p) {
	put_live(p, CLOCK, 146, 36, 2.3f);
	put_meter(p, 592, 36, 0.86f);
	const SDL_Color black = { 0, 0, 0, 255 };
	if (st.game == CHU_TEAM) {
		const float k = 1.62f, y = 318;
		for (int i = 0; i < 2; ++i) {
			const float x = i ? 440 : 40, hole = i ? 7 : 124;
			ui_fill(p->s, on_page(p, x + (hole - 1) * k, y + 10 * k, 102 * k, 55 * k), black);
			put_score(p, st.team[i], x + (hole + 5) * k, y + 23 * k, k);
			put(p, CA_TEAM + i, x, y, k);
			for (int row = 0; row < 2; ++row) {
				if (computer >> (i + 2 * row) & 1) computer_plate(p, x + (i ? 114 : 8) * k, y + (row ? 40 : 7) * k, 108 * k, 23 * k, k);
			}
			if (st.team[0] || st.team[1]) put(p, CA_CROWN + (st.teamRank[i] ? 1 : 0), x + (i ? 84 : 196) * k, y - 28 * k, 0.8f * k);
		}
		return;
	}
	const float k = 1.58f, y = 322;
	const bool begun = st.score[0] || st.score[1] || st.score[2] || st.score[3];
	for (int i = 0; i < CHU_PLAYERS; ++i) {
		const float x = 34 + i * 201;
		ui_fill(p->s, on_page(p, x + 6 * k, y + 27 * k, 102 * k, 40 * k), black);
		put_score(p, st.score[i], x + 13 * k, y + 32 * k, k);
		put(p, CA_BOX + i, x, y, k);
		if (computer >> i & 1) computer_plate(p, x + 14 * k, y + 4 * k, 86 * k, 21 * k, 0.9f * k);
		if (begun && st.rank[i] >= 0 && st.rank[i] < 4) put(p, CA_CROWN + st.rank[i], x + 78 * k, y - 30 * k, 0.72f * k);
	}
}

/* CCR-12: a challenge */
static void challenge_page(const Page* p) {
	const int kind = st.stage % 5, number = st.stage / 5;
	const bool mice = kind == 3, soccer = kind == 4;
	const float y = mice || soccer ? 40 : 112;
	put_live(p, CLOCK, 20, y + 20, 1.9f);
	put_meter(p, 280, y + 2, 0.9f);
	put(p, CA_CARD + kind, 356, y, 1.24f);
	put_inside(p, CA_CARD_NUMBER + number, 356 + 254 * 1.24f, y + 35 * 1.24f, 1.24f);
	const SDL_Color black = { 0, 0, 0, 255 };
	const float k = 1.62f, by = 320;
	if (mice) {
		const float x = 168;
		ui_fill(p->s, on_page(p, x + 9 * k, by + 28 * k, 102 * k, 44 * k), black);
		put_score(p, st.score[0], x + 16 * k, by + 34 * k, k);
		put(p, CA_MICE, x, by, k);
	} else if (soccer) {
		const float x = 50;
		put(p, CA_PLAYER_BOX, x, by, k);
		put(p, CA_COMPUTER_BOX, x + 232 * k, by, k);
		put_score(p, st.goals[0], x + 130 * k, by + 32 * k, k);
		put_score(p, st.goals[1], x + (232 + 14) * k, by + 32 * k, k);
	}
}

/* ---- CCR-20: Puzzle Edit. Its tools on the game's screen, and what File and
 * Play do once they're chosen; its board on the second */
static const SDL_Color PANEL = { 255, 128, 0, 255 }, GREEN = { 189, 230, 222, 255 }, DARK = { 20, 16, 70, 255 }, RED = { 240, 20, 20, 255 };
enum { ON_TOOL = 1, ON_EXIT = ON_TOOL + CHU_TOOLS, ON_DO };
static ChuRect tool_rect(int i) {
	return (ChuRect) { 427 + 196.5f * (i % 2), 31 + 81.0f * (i / 2), 189, 73 };
}
static const ChuRect EXIT = { 117, 388, 178, 58 };
static int does(void) {
	return st.tool == CHU_FILE ? 4 : st.tool == CHU_RUN ? 3 : 0;
}
static ChuRect do_rect(int i) {
	const float w = (385 - 7.0f * (does() - 1)) / does();
	return (ChuRect) { 427 + (w + 7) * i, 383, w, 67 };
}
static uint32_t do_key(int i) {
	static const uint32_t FILE_KEY[] = { K_B, K_A, K_Y, K_X }; /* (new, delete, load, save; play, stop, faster: the pad's A, B, X, Y) */
	return FILE_KEY[i];
}
static void put_box(const Page* p, ChuRect r, int label, float k, SDL_Color paper, bool lit) {
	const int edge = SDL_max(1, (int) lroundf(1.8f * p->k)), round = (int) lroundf(6 * p->k);
	if (lit) ui_fill_round(p->s, on_page(p, r.x - 3.5f, r.y - 3.5f, r.w + 7, r.h + 7), RED, round + edge);
	const SDL_Rect box = on_page(p, r.x, r.y, r.w, r.h);
	ui_fill_round(p->s, box, NAVY, round);
	ui_fill_round(p->s, (SDL_Rect) { box.x + edge, box.y + edge, box.w - 2 * edge, box.h - 2 * edge }, paper, round - edge);
	put_inside(p, label, r.x + (r.w - art->at[label].w * k) / 2, r.y + (r.h - art->at[label].h * k) / 2, k);
}
static void put_panel(const Page* p, float x, float y, float w, float h) {
	ui_fill_round(p->s, on_page(p, x, y, w, h), DARK, (int) lroundf(11 * p->k));
	ui_fill_round(p->s, on_page(p, x + 2.5f, y + 2.5f, w - 5, h - 5), PANEL, (int) lroundf(9 * p->k));
}
static int tool_now(void) { /* (the one being gone to, if one was just touched) */
	return ask.page == CHU_EDITOR && ask.target >= 0 ? ask.target : st.tool;
}
static void edit_page(const Page* p) {
	put_vmu(p);
	put_box(p, EXIT, CA_EXIT, 1.55f, GREEN, false);
	if (st.solved) put(p, CA_SAVE_OK, 24, 417 - art->at[CA_SAVE_OK].h * 0.7f, 1.4f);
	put_panel(p, 413, 17, 413, 341);
	for (int i = 0; i < CHU_TOOLS; ++i) put_box(p, tool_rect(i), CA_TOOL + i, 1.6f, GREEN, i == tool_now());
	if (!does()) return;
	put_panel(p, 413, 371, 413, 91);
	for (int i = 0; i < does(); ++i) put_box(p, do_rect(i), (st.tool == CHU_RUN ? CA_DO_PLAY : CA_DO_FILE) + i, st.tool == CHU_RUN ? 1.45f : 1.1f, WHITE, false);
}

/* a page for what's going on: the last challenge has none of its own */
static bool page_up(void) {
	if (nScreens != 2) return false;
	switch (st.game) {
	case CHU_EDIT:
	case CHU_PUZZLE: return true;
	case CHU_BATTLE:
	case CHU_TEAM: return st.live;
	case CHU_CHALLENGE: return st.stage < CHU_SET - 1;
	default: return false;
	}
}
/* the page on a screen w x h */
static Page page_place(int s, int w, int h) {
	Page p = { .s = s, .k = fminf(w / PAGE_W, h / PAGE_H) };
	p.x = (w - PAGE_W * p.k) / 2, p.y = (h - PAGE_H * p.k) / 2;
	return p;
}
static bool cr_draw_game(int s) {
	if (!page_up() || !art_ready()) return false;
	const SDL_Rect full = { 0, 0, screens[s].rect.w, screens[s].rect.h };
	/* (a CRT shader reads a picture of the console's lines, as the game's own) */
	const int lines = 480, across = full.h > 0 ? full.w * lines / full.h : 0;
	const bool crt = SHADER_IS_CRT(cfg->shader) && ui_crt_begin(s, across, lines, full);
	const int w = crt ? across : full.w, h = crt ? lines : full.h;
	const Page p = page_place(s, w, h);
	put_sky(s, w, h);
	if (st.game == CHU_PUZZLE) puzzle_page(&p);
	else if (st.game == CHU_EDIT) edit_page(&p);
	else if (st.game == CHU_CHALLENGE) challenge_page(&p);
	else battle_page(&p);
	if (crt) ui_crt_end(s);
	else if (SHADER_ON) ui_shader_over(s, full, 240);
	return true;
}

static void forget(void) {
	nActs = held = 0, apart = 0;
	button = (Button) { 0 };
	ask.page = CHU_NO_PAGE, touched = 0;
	memset(&finger, 0, sizeof finger);
	memset(&build, 0, sizeof build);
	answer.menu = CHU_NO_MENU, answer.on = -1;
}

static bool cr_open(const char* rom, const char* code) {
	(void) code;
	snprintf(disc, sizeof disc, "%s", rom);
	memset(&st, 0, sizeof st);
	forget();
	fprintf(stderr, "second screen: ChuChu Rocket!'s board, played by touch\n");
	return true;
}

static void cr_textures(void) {
	ui_free_image(artTex);
	kept_textures_drop(&name), kept_textures_drop(&lastTry), kept_textures_drop(&meter), kept_textures_drop(&field), kept_textures_drop(&plain), kept_textures_drop(&times);
}

static void cr_close(void) {
	cr_textures();
	chu_art_free(art);
	art = NULL, artLanguage = -1;
	kept_drop(&name), kept_drop(&lastTry), kept_drop(&meter), kept_drop(&field), kept_drop(&plain), kept_drop(&times);
	shownStage = -1, computer = 0;
	memset(&st, 0, sizeof st);
	forget();
}

static void act(uint32_t key) {
	if (nActs < (int) (sizeof acts / sizeof *acts)) acts[nActs++] = (Act) { CHU_ON_BOARD, finger.col, finger.row, key };
}

static void act_done(void) {
	memmove(acts, acts + 1, (size_t) --nActs * sizeof *acts);
	held = 0;
}

/* (two options to go between; else a button each) */
static bool menu_moves(ChuMenu m) {
	return m == CHU_PAUSED || m == CHU_FAILED;
}
static uint32_t answer_keys(uint32_t keys) {
	if (st.menu != answer.menu || leaving || answer.frames >= ANSWER_MOST) {
		answer.menu = CHU_NO_MENU;
		return keys;
	}
	const int at = answer.frames++ % ANSWER_EVERY;
	if (!at) {
		if (menu_moves(st.menu)) answer.key = st.lit == answer.option ? K_B : st.menu == CHU_PAUSED ? K_RIGHT : K_DOWN;
		else answer.key = answer.option ? K_A : K_B;
	}
	return at < PRESS ? answer.key : 0;
}

/* Where the D-pad goes in a list of stages: across, on to the next row at a
 * row's end, and round; down past the last one to the first, up past the first
 * to the last. (A challenge still locked at the end is passed over: the walk
 * is planned again from where it got to.) */
static int step_from(int at, uint32_t key) {
	const int last = CHU_SET - 1;
	switch (key) {
	case K_RIGHT: return at == last ? 0 : at + 1;
	case K_LEFT: return at ? at - 1 : last;
	case K_DOWN: return at + 5 > last ? 0 : at + 5;
	default: return at < 5 ? last : at - 5;
	}
}
#define FILE_ROWS 12 /* puzzles in sight in a list of them */
/* the one lit: its row is green; -1 none is */
static int file_lit(void) {
	for (int i = 0; i < FILE_ROWS; ++i) {
		const uint32_t c = pixel(36, 126 + 26.1f * i);
		if ((int) (c >> 8 & 255) > 60 && (int) (c & 255) < 40 && (int) (c >> 16 & 255) < 40) return i;
	}
	return -1;
}
static int ask_at(void) {
	return ask.page == CHU_MODES ? st.mode : ask.page == CHU_EDITOR ? st.tool : ask.page == CHU_FILES ? file_lit() : st.stage % CHU_SET;
}
/* the shortest way to the item asked for */
static void ask_plan(void) {
	ask.nSteps = 0;
	if (ask.target < 0) return;
	if (ask.page == CHU_MODES) {
		const int down = (ask.target - st.mode + CHU_MODE_COUNT) % CHU_MODE_COUNT; /* (it goes round) */
		const bool up = down > CHU_MODE_COUNT / 2;
		for (int i = up ? CHU_MODE_COUNT - down : down; i; --i) ask.steps[ask.nSteps++] = up ? K_UP : K_DOWN;
		return;
	}
	if (ask.page == CHU_EDITOR) {
		const int right = (ask.target - st.tool + CHU_TOOLS) % CHU_TOOLS; /* (round, too) */
		const bool left = right > CHU_TOOLS / 2;
		if (st.running && right) ask.steps[ask.nSteps++] = K_A; /* (Stop first) */
		for (int i = left ? CHU_TOOLS - right : right; i; --i) ask.steps[ask.nSteps++] = left ? K_L : K_R;
		return;
	}
	if (ask.page == CHU_FILES) {
		const int lit = file_lit(), down = lit < 0 ? 0 : ask.target - lit;
		for (int i = abs(down); i; --i) ask.steps[ask.nSteps++] = down < 0 ? K_UP : K_DOWN;
		return;
	}
	static const uint32_t WAY[] = { K_RIGHT, K_LEFT, K_DOWN, K_UP };
	int from[CHU_SET], queue[CHU_SET], n = 0;
	uint32_t by[CHU_SET] = { 0 };
	const int start = ask_at();
	for (int i = 0; i < CHU_SET; ++i) from[i] = -1;
	queue[n++] = start, from[start] = start;
	for (int i = 0; i < n; ++i) {
		for (int w = 0; w < 4; ++w) {
			const int to = step_from(queue[i], WAY[w]);
			if (from[to] < 0) from[to] = queue[i], by[to] = WAY[w], queue[n++] = to;
		}
	}
	for (int at = ask.target; at != start; at = from[at]) ++ask.nSteps;
	for (int at = ask.target, i = ask.nSteps; at != start; at = from[at]) ask.steps[--i] = by[at];
}
static uint32_t ask_keys(uint32_t keys) {
	if (st.page != ask.page) {
		ask.page = CHU_NO_PAGE;
		return keys;
	}
	const int f = ask.frames++, step = f / (STEP_ON + STEP_OFF), walked = ask.nSteps * (STEP_ON + STEP_OFF);
	if (step < ask.nSteps) return f % (STEP_ON + STEP_OFF) < STEP_ON ? ask.steps[step] : 0;
	if (ask.target >= 0) {
		/* (the last step seen by the game; in a list of puzzles, by its picture) */
		if (f < walked + (ask.page == CHU_FILES ? 3 * STEP_OFF : STEP_OFF)) return 0;
		if (ask_at() != ask.target && !(ask.page == CHU_FILES && ask.target >= FILE_ROWS)) {
			/* (one it can't go to, a challenge still locked; or a button was pressed besides) */
			if (++ask.walks >= WALK_MOST) ask.page = CHU_NO_PAGE;
			ask_plan(), ask.frames = 0;
			return 0;
		}
	}
	if (!ask.key || f >= walked + STEP_OFF + PRESS) {
		ask.page = CHU_NO_PAGE;
		return 0;
	}
	return ask.key;
}

/* the keys before the game gets them (game.c): CCR-3, CCR-4 */
static uint32_t cr_keys(uint32_t keys) {
	/* (what was touched on the editor's board comes before the next tool, unless that's begun) */
	if (ask.page && (ask.frames || !nActs)) return ask_keys(keys);
	if (answer.menu) return answer_keys(keys);
	if (button.key) {
		if (st.game != CHU_PUZZLE || st.menu || (!button.on && button.frames >= PRESS)) button.key = 0;
		else ++button.frames, keys |= button.key;
	}
	if (!st.play && st.page != CHU_KEYS) {
		nActs = held = 0;
	} else if (nActs) {
		const Act a = acts[0];
		if (a.on == CHU_ON_EDITOR && st.tool != a.tool) {
			act_done(); /* (another tool after all: its buttons do something else) */
		} else if (a.key && !held && apart < APART) {
			keys &= ~(uint32_t) ARROW_KEYS;
		} else {
			Write w[CHU_WRITES];
			int nOk, n = chu_cursor(&emu, a.on, a.col, a.row, w);
			const WriteRange* ok = chu_write_ranges(&nOk);
			if (n) emu_apply(&emu, a.on == CHU_ON_BOARD ? "CCR-3 the cursor to the finger's tile" : "CCR-20 the cursor to the finger's place", w, n, ok, nOk);
			if (a.key) keys = (keys & ~(uint32_t) ARROW_KEYS) | a.key;
			if (++held >= (a.key ? PRESS : POINT)) act_done();
		}
	}
	apart = keys & ARROW_KEYS ? 0 : apart + 1;
	return keys;
}

/* CCR-13: a menu answered stays as it was until the game's own, which lies
 * elsewhere, has gone from its picture too. That's a few frames behind its
 * memory; and quit from its pause, it shows that while it leaves */
static bool menu_stays(const ChuState* was) {
	if (was->menu < CHU_PAUSED || was->menu == CHU_CARD || was->menu == CHU_WINNER || st.menu == was->menu || (st.page && st.page != CHU_EDITOR) || (!st.game && !st.menu)) return false;
	if (was->menu == CHU_PAUSED && !st.live) return true;
	return leaving < PICTURE_LATE;
}
/* Puzzle Edit says what it's on before its picture has it, and still when it
 * isn't up at all: it's what the picture shows */
static bool edit_seen(void) {
	static const float AT[][2] = { { 108, 200 }, { 108, 300 }, { 300, 404.5f }, { 600, 404.5f } }; /* (the orange between its parts) */
	for (int i = 0; i < 4; ++i) {
		const uint32_t c = pixel(AT[i][0], AT[i][1]);
		const int r = (int) (c & 255), g = (int) (c >> 8 & 255), b = (int) (c >> 16 & 255);
		if (r < 90 || abs(g - r / 2) > 16 || b > 40) return false;
	}
	return true;
}
static void edit_look(void) {
	if (st.game == CHU_EDIT && !edit_seen()) {
		st.game = CHU_NONE, st.menu = CHU_NO_MENU;
		st.live = st.play = st.asks = st.running = false;
		st.page = CHU_CHECKING;
	}
	if (st.page == CHU_FILES && st.saving && bar_light(502, 609, 329, 9) > 0) st.page = CHU_KEYS;
}
static void cr_tick(void) {
	const ChuState then = st;
	const ChuMenu was = st.menu;
	const ChuPage before = st.page;
	chu_read(&emu, &st);
	edit_look();
	if (menu_stays(&then)) st = then, ++leaving;
	else leaving = 0;
	pageFrames = st.page && st.page == before ? pageFrames + 1 : 0;
	if (!pageFrames) touched = 0;
	menuFrames = st.menu && st.menu == was ? menuFrames + 1 : 0;
	if (!menuFrames) answer.on = -1;
	if (st.ours && nScreens == 2) art_ready(), keep_up();
}

static bool board_up(void) {
	return nScreens == 2 && (st.game || st.page == CHU_KEYS);
}

/* where the game's whole picture goes on screen s for the board to fill it:
 * box, the board's place there; k, screen pixels to one of the picture's lines */
static SDL_Rect place(int s, SDL_Rect* box, ChuRect* tile, float* k) {
	const SDL_Rect r = screens[s].rect;
	const ChuRect b = board_rect(tile);
	*k = fminf(r.w / b.w, r.h / b.h);
	const float x = (r.w - b.w * *k) / 2, y = (r.h - b.h * *k) / 2;
	*box = (SDL_Rect) { (int) lroundf(x), (int) lroundf(y), (int) lroundf(b.w * *k), (int) lroundf(b.h * *k) };
	return (SDL_Rect) { (int) lroundf(x - b.x * *k), (int) lroundf(y - b.y * *k), (int) lroundf(wide() * *k), (int) lroundf(480 * *k) };
}

/* ---- CCR-13: a menu over the board, in the middle and large enough to touch,
 * from the game's own art. Its page is MENU_W x MENU_H */
#define MENU_W 640.0f
#define MENU_H 480.0f
#define PAUSED_K 1.55f
#define PAUSED_X ((MENU_W - 377 * PAUSED_K) / 2)
#define PAUSED_Y 92.0f
#define ROCKET_K 2.0f
#define NEXT_W 168.0f
static bool menu_drawn(void) {
	return st.game && st.menu >= CHU_PAUSED && st.menu != CHU_CARD && (st.game != CHU_CHALLENGE || st.stage < CHU_SET - 1 || st.menu == CHU_PAUSED) && art_ready();
}
static float next_k(void) {
	return st.menu == CHU_SOLVED ? 2.1f : 1.7f;
}
static float next_y(void) {
	return st.menu == CHU_SOLVED ? 276 : 324;
}
/* the two rockets under an end: Next and Stage Select; a challenge failed, Try again and Stage Select */
static Rocket end_rocket(int i) {
	if (st.menu == CHU_FAILED) return (Rocket) { i ? CA_STAGE_SELECT : CA_TRY_AGAIN, 0, st.lit == i, MENU_W / 2, 281 + 92 * i, ROCKET_K };
	const bool puzzle = st.menu == CHU_SOLVED;
	return (Rocket) { i ? CA_STAGE_SELECT : CA_SAY_NEXT, 0, !i, MENU_W / 2, puzzle ? 295 + 92 * i : 346 + 74 * i, puzzle ? ROCKET_K : 1.7f };
}
/* where an option is touched: a little more than what's drawn */
static ChuRect option_at(int i) {
	const float more = 8;
	ChuRect r;
	if (st.menu == CHU_PAUSED) {
		r = (ChuRect) { PAUSED_X + (i ? 249 : 2) * PAUSED_K, PAUSED_Y + 55 * PAUSED_K, 124 * PAUSED_K, 44 * PAUSED_K };
	} else if (st.menu == CHU_FAILED || rockets()) {
		const Rocket o = end_rocket(i);
		r = rocket_rect(&o);
	} else {
		/* (the two lines of one box) */
		r = (ChuRect) { (MENU_W - NEXT_W * next_k()) / 2, next_y() + 33 * next_k() * i, NEXT_W * next_k(), 31 * next_k() };
		return (ChuRect) { r.x - more, i ? r.y : r.y - more, r.w + 2 * more, r.h + more + (i ? 0 : 2 * next_k()) };
	}
	return (ChuRect) { r.x - more, r.y - more, r.w + 2 * more, r.h + 2 * more };
}
/* the banner: its band from edge to edge, the words and the stage on it in the middle */
static void banner(const Page* p, float y, float k, int before, int after, int first, int second) {
	put(p, CA_BAND, (MENU_W - art->at[CA_BAND].w * k) / 2, y, k);
	const float w = k * 0.95f, all = (art->at[before].w + 88 + art->at[after].w) * w;
	float x = (MENU_W - all) / 2;
	put(p, before, x, y + 19 * k, w);
	x += art->at[before].w * w;
	put(p, first, x + 2 * w, y + 26 * k, w);
	put(p, second, x + 44 * w, y + 26 * k, w);
	put(p, after, x + 88 * w, y + 19 * k, w);
}
static void put_end(const Page* p) {
	if (!rockets()) put(p, CA_NEXT, (MENU_W - NEXT_W * next_k()) / 2, next_y(), next_k());
	for (int i = 0; rockets() && i < 2; ++i) {
		const Rocket o = end_rocket(i);
		put_rocket(p, &o);
	}
}
static void menu_page(const Page* p) {
	const int number = st.stage % CHU_SET + 1, letter = CA_LETTER + st.stage % 5, row = CA_DIGIT + st.stage / 5 + 1;
	if (st.menu == CHU_PAUSED) {
		const float k = PAUSED_K, x = PAUSED_X, y = PAUSED_Y;
		const int go = st.lit == 0, quit = st.lit == 1;
		put(p, CA_PAUSED, x, y, k);
		put(p, CA_SAYS + go, x, y + 55 * k, k);
		put(p, CA_TAIL_R + go, x + 124 * k, y + 55 * k, k);
		put(p, CA_SAYS + quit, x + 247 * k, y + 55 * k, k);
		put(p, CA_TAIL_L + quit, x + 217 * k, y + 55 * k, k);
		put(p, CA_RESUME, x + 11 * k, y + 62 * k, k);
		put(p, CA_QUIT, x + 264 * k, y + 60 * k, k);
		put(p, CA_CAT, x + 161 * k, y + 53 * k, k);
	} else if (st.menu == CHU_SOLVED) {
		bool spare = false;
		for (int i = 0; i < 4; ++i) spare |= st.left[i] > 0;
		if (spare) put(p, CA_EXCELLENT, (MENU_W - 454 * 0.95f) / 2, 8, 0.95f);
		banner(p, 128, 1.2f, CA_STAGE_WORD, CA_STAGE_CLEARED, CA_DIGIT + number / 10, CA_DIGIT + number % 10);
		put_end(p);
	} else if (st.menu == CHU_CLEARED) {
		banner(p, 10, 1.1f, CA_CHALLENGE_WORD, CA_CHALLENGE_CLEARED, letter, row);
		/* (the times are the picture's own, each in its panel's window) */
		static const struct { float x, y, windowX, windowY, fromY; } T[] = { { 101, 138, 281, 9, 249 }, { 101, 190, 281, 9, 295 }, { 205, 244, 177, 10, 351 } };
		const bool ready = kept_ready(&times);
		for (int i = 0; i < 3; ++i) {
			put(p, CA_TIMES + i, T[i].x, T[i].y, 1);
			if (!ready) continue;
			const float ky = times.h / TIMES.h;
			const SDL_Rect from = { 0, (int) lroundf((T[i].fromY - TIMES.y) * ky), times.w, (int) lroundf(25 * ky) };
			ui_image_part_smooth(p->s, times.tex, from, on_page(p, T[i].x + T[i].windowX, T[i].y + T[i].windowY, TIMES.w, 25));
		}
		put_end(p);
	} else {
		banner(p, 84, 1.2f, CA_CHALLENGE_WORD, CA_CHALLENGE_FAILED, letter, row);
		for (int i = 0; i < 2; ++i) {
			const Rocket o = end_rocket(i);
			put_rocket(p, &o);
		}
	}
}
static Page menu_place(int s) {
	const SDL_Rect r = screens[s].rect;
	Page p = { .s = s, .k = fminf(r.w / MENU_W, r.h / MENU_H) };
	p.x = (r.w - MENU_W * p.k) / 2, p.y = (r.h - MENU_H * p.k) / 2;
	return p;
}

/* a touch while the game waits for an answer */
static void menu_touch(const Pointer* p) {
	int on = -1;
	if (st.menu == CHU_CARD || st.menu == CHU_WINNER) {
		on = 0; /* (anywhere: on with it) */
	} else if (menu_drawn()) {
		const Page m = menu_place(p->screen);
		const float x = (p->x - m.x) / m.k, y = (p->y - m.y) / m.k;
		for (int i = 0; i < 2; ++i) {
			const ChuRect o = option_at(i);
			if (x >= o.x && y >= o.y && x < o.x + o.w && y < o.y + o.h) on = i;
		}
	}
	if (p->kind == 1) answer.on = menuFrames >= MENU_SETTLED && !leaving ? on : -1;
	if (p->kind != 2) return;
	if (on >= 0 && on == answer.on && !answer.menu) {
		fprintf(stderr, "CCR-13: menu %d, option %d\n", (int) st.menu, on);
		answer.menu = st.menu, answer.option = on, answer.frames = 0;
	}
	answer.on = -1;
}

/* CCR-20: the keyboard for a puzzle's comment, with what's been typed, cut
 * from the game's picture and large; under it what its buttons do */
static const ChuRect TYPING = { 20, 180, 472, 284 };
#define TYPING_K (MENU_W / TYPING.w)
#define TYPING_Y 6.0f
static const Rocket TYPED[] = { { CA_SAY_PREVIOUS, K_A, BACK, 112, 437, 1.05f }, { CA_SAY_SYMBOLS, K_L, BLUE, 320, 437, 1.05f }, { CA_SAY_DONE, K_START, YELLOW, 528, 437, 1.05f } };
static bool keys_draw(int s) {
	const SDL_Rect r = screens[s].rect;
	const Page p = menu_place(s);
	ui_fill(s, (SDL_Rect) { 0, 0, r.w, r.h }, (SDL_Color) { 214, 214, 214, 255 });
	put_live(&p, TYPING, 0, TYPING_Y, TYPING_K);
	for (int i = 0; i < 3 && art_ready() && art->at[CA_SAY_DONE].w; ++i) put_rocket(&p, &TYPED[i]);
	return true;
}

/* CCR-2 */
static bool cr_draw(int s) {
	if (!board_up()) return false;
	if (st.page == CHU_KEYS) return keys_draw(s);
	SDL_Rect box;
	ChuRect tile;
	float k;
	const SDL_Rect whole = place(s, &box, &tile, &k), r = screens[s].rect;
	ui_fill(s, (SDL_Rect) { 0, 0, r.w, r.h }, borderColor);
	box.x += r.x, box.y += r.y; /* (a clip is the window's) */
	ui_clip(s, &box);
	const bool menu = menu_drawn();
	if (!menu) game_picture_whole(s, whole);
	if (!menu && st.asks) bar_over_game(s, whole);
	ui_clip(s, NULL);
	if (menu) {
		const Page p = menu_place(s);
		box.x -= r.x, box.y -= r.y;
		ui_clip(s, &r); /* (the banner's band runs over the edges) */
		if (kept_ready(&field)) ui_image_part_smooth(s, field.tex, (SDL_Rect) { 0, 0, field.w, field.h }, box);
		else put_sky(s, r.w, r.h); /* (a state loaded in the middle of it: no board from before) */
		menu_page(&p);
		ui_clip(s, NULL);
	}
	return true;
}

/* CCR-16: a board being played on */
static bool cr_edges(void) {
	return board_up() && st.play;
}

/* the way a finger has slid, as the game's button; 0: not far enough to say */
static uint32_t way(float dx, float dy) {
	const float ax = fabsf(dx), ay = fabsf(dy), far = fmaxf(ax, ay);
	if (far < SLIDE || (far < SLIDE_SURE && far < CLEAR_WAY * fminf(ax, ay))) return 0;
	return ax > ay ? dx > 0 ? K_A : K_Y : dy > 0 ? K_B : K_X;
}

/* CCR-14: the game's screen, where a puzzle has its buttons to touch */
static bool over(const Page* page, ChuRect b, const Pointer* p, float more) {
	const float x = (p->x - page->x) / page->k, y = (p->y - page->y) / page->k;
	return x >= b.x - more && y >= b.y - more && x < b.x + b.w + more && y < b.y + b.h + more;
}
static void button_touch(const Pointer* p) {
	if (p->kind == 2) button.on = false;
	if (p->kind != 1 || st.game != CHU_PUZZLE || st.menu || !st.play || !page_up() || !art) return;
	const Page page = page_place(p->screen, screens[p->screen].rect.w, screens[p->screen].rect.h);
	uint32_t key = 0;
	for (size_t i = 0; i < N_WHITES; ++i) {
		const White* b = &WHITES[i];
		if (art->at[b->id].w && over(&page, (ChuRect) { b->x, b->y, art->at[b->id].w * b->k, art->at[b->id].h * b->k }, p, 12)) key = b->key;
	}
	if (key) button = (Button) { .key = key, .on = true };
}

/* ---- CCR-20: building by touch */
static void edit_act(int col, int row, uint32_t key) {
	if (nActs < (int) (sizeof acts / sizeof *acts)) acts[nActs++] = (Act) { CHU_ON_EDITOR, col, row, key, tool_now() };
}
/* the wall from a corner to the next one right or down, if it isn't the fence */
static void wall(int vx, int vy, bool down) {
	if (down ? vx < 1 || vx >= CHU_COLS || vy < 0 || vy >= CHU_ROWS : vy < 1 || vy >= CHU_ROWS || vx < 0 || vx >= CHU_COLS) return;
	const uint32_t bit = 1u << (vx + (down ? 16 : 0));
	if (build.done[vy] & bit) return;
	build.done[vy] |= bit;
	const bool there = chu_wall(&emu, vx, vy, down ? CHU_LEFT : CHU_UP);
	if (!build.begun) build.begun = true, build.clears = there; /* (the first one says which) */
	if (there == build.clears) edit_act(vx, vy, down ? K_Y : K_X);
}
/* along the lines: a finger gone more than half way to the next corner has drawn the wall to it */
static void walls_to(float x, float y) {
	const float far = fmaxf(fabsf(x - build.x), fabsf(y - build.y));
	const int n = (int) ceilf(far / 0.2f);
	for (int i = 1; i <= n; ++i) {
		const float px = build.x + (x - build.x) * i / n, py = build.y + (y - build.y) * i / n;
		while (fabsf(px - build.vx) > 0.58f || fabsf(py - build.vy) > 0.58f) {
			if (fabsf(px - build.vx) >= fabsf(py - build.vy)) {
				const int to = build.vx + (px > build.vx ? 1 : -1);
				wall(to < build.vx ? to : build.vx, build.vy, false), build.vx = to;
			} else {
				const int to = build.vy + (py > build.vy ? 1 : -1);
				wall(build.vx, to < build.vy ? to : build.vy, true), build.vy = to;
			}
		}
	}
	build.x = x, build.y = y;
}
/* a tap by a wall that's there takes it away */
static void wall_tap(float x, float y) {
	const int col = (int) floorf(x), row = (int) floorf(y);
	const float in[4] = { row + 1 - y, x - col, y - row, col + 1 - x }; /* (down, left, up, right) */
	int side = -1;
	for (int i = 0; i < 4; ++i) {
		if (in[i] < 0.35f && chu_wall(&emu, col, row, i) && (side < 0 || in[i] < in[side])) side = i;
	}
	if (side == CHU_UP && row) wall(col, row, false);
	if (side == CHU_DOWN && row < CHU_ROWS - 1) wall(col, row + 1, false);
	if (side == CHU_LEFT && col) wall(col, row, true);
	if (side == CHU_RIGHT && col < CHU_COLS - 1) wall(col + 1, row, true);
}
static void build_touch(const Pointer* p, float x, float y) {
	static const uint32_t KEY[] = { K_B, K_Y, K_X, K_A }; /* (by the way) */
	const int tool = tool_now();
	if (!st.play || tool < CHU_WALLS) {
		build.down = false;
		return;
	}
	if (p->kind == 1) {
		memset(&build, 0, sizeof build);
		build.down = x >= -0.4f && y >= -0.4f && x < CHU_COLS + 0.4f && y < CHU_ROWS + 0.4f;
		build.x = build.fromX = x, build.y = build.fromY = y;
		build.vx = (int) lroundf(x), build.vy = (int) lroundf(y);
		return;
	}
	if (!build.down) return;
	const int col = (int) floorf(build.fromX), row = (int) floorf(build.fromY);
	const bool on = col >= 0 && row >= 0 && col < CHU_COLS && row < CHU_ROWS;
	if (tool == CHU_WALLS) {
		if (p->kind == 2 || p->kind == 3) walls_to(x, y);
		if (p->kind == 2 && !build.begun && on && fabsf(x - build.fromX) + fabsf(y - build.fromY) < SLIDE) wall_tap(build.fromX, build.fromY);
	} else if (on && !build.used && (p->kind == 2 || p->kind == 3)) {
		const int there = chu_placed(&emu, tool, col, row);
		if (tool < CHU_ROCKETS) {
			const uint32_t key = way(x - build.fromX, y - build.fromY);
			/* (the button of the way it has already would take it away) */
			if (key && (there < 0 || KEY[there] != key)) edit_act(col, row, key);
			else if (!key && p->kind == 2 && there >= 0) edit_act(col, row, KEY[there]);
			build.used = key != 0;
		} else if (p->kind == 2) {
			edit_act(col, row, there < 0 ? K_B : K_A);
		}
	}
	if (p->kind == 2) build.down = false;
}
static int edit_at(const Pointer* p) {
	const Page page = page_place(p->screen, screens[p->screen].rect.w, screens[p->screen].rect.h);
	if (over(&page, EXIT, p, 8)) return ON_EXIT;
	for (int i = 0; i < CHU_TOOLS; ++i) {
		if (over(&page, tool_rect(i), p, 4)) return ON_TOOL + i;
	}
	for (int i = 0; i < does(); ++i) {
		if (over(&page, do_rect(i), p, 3)) return ON_DO + i;
	}
	return 0;
}
static void ask_for(int target, uint32_t key) {
	ask.page = st.page, ask.frames = ask.walks = 0;
	ask.target = target, ask.key = key;
	ask_plan();
}

/* CCR-17: what's at a place of the game's picture (its 640 x 480) in the menu
 * that's up: 1 + an item, or a button's key + ITEMS; 0 nothing */
#define ITEMS 100
static int menu_at(float x, float y) {
	if (st.page == CHU_TITLE) return ITEMS + K_START;
	if (st.page == CHU_MODES) {
		/* (its items' middles, and how far each starts from the left) */
		static const short Y[CHU_MODE_COUNT] = { 101, 143, 183, 223, 263, 304, 344, 384, 427 }, X[CHU_MODE_COUNT] = { 103, 166, 180, 196, 211, 222, 246, 260, 326 };
		for (int i = 0; i < CHU_MODE_COUNT; ++i) {
			if (fabsf(y - Y[i]) <= 20 && x >= X[i] - 20 && x < X[i] + 220) return 1 + i;
		}
		return x >= 10 && x < 156 && y >= 412 && y < 455 ? ITEMS + K_B : 0;
	}
	float light;
	const int bar = st.page >= CHU_CHECKING ? bar_there(&light) : bar_up(&light);
	for (int i = 0; bar >= 0 && i < BARS[bar].n; ++i) {
		const ChuRect r = rocket_rect(&BARS[bar].rocket[i]), b = BARS[bar].panel;
		/* (the panel's edge, and halfway to the next one) */
		if (x >= r.x - 7 && x < r.x + r.w + 7 && y >= fmaxf(b.y, r.y - 9) && y < fminf(b.y + b.h, r.y + r.h + 9)) return ITEMS + (int) BARS[bar].rocket[i].key;
	}
	if (bar >= 0 && st.page != CHU_STAGES && st.page != CHU_FILES) return 0;
	if (st.page == CHU_FILES) {
		/* (a list, unless a question lies over it; its red arrow: on to the next) */
		const int row = (int) floorf((y - 113) / 26.1f);
		return bar < 0 || BARS[bar].x0 < 515 || x < 28 || x > 204 || row < 0 || row > FILE_ROWS ? 0 : 1 + row;
	}
	/* the game's own bars (covers off, or in Japanese): where each page has its words */
	static const struct { short page, x0, x1, y0, y1; uint32_t key; } BAR[] = {
		{ CHU_VMU, 271, 410, 408, 452, K_B }, { CHU_VMU, 410, 536, 408, 452, K_A },
		{ CHU_WHO, 170, 286, 408, 452, K_B }, { CHU_WHO, 286, 472, 408, 452, K_START }, { CHU_WHO, 472, 634, 408, 452, K_A },
		{ CHU_STAGES, 134, 238, 408, 452, K_B }, { CHU_STAGES, 238, 350, 408, 452, K_A },
		{ CHU_OPTIONS, 159, 286, 408, 452, K_B }, { CHU_OPTIONS, 286, 412, 408, 452, K_A },
	};
	for (size_t i = 0; i < sizeof BAR / sizeof *BAR; ++i) {
		if (bar < 0 && BAR[i].page == (short) st.page && x >= BAR[i].x0 && x < BAR[i].x1 && y >= BAR[i].y0 && y < BAR[i].y1) return ITEMS + (int) BAR[i].key;
	}
	if (st.page == CHU_HELP) {
		/* (its menu has a box at the left, its pages a bar below) */
		if (near_color(pixel(22, 395), 246, 180, 0)) return x < 8 || x >= 150 || y < 355 || y >= 425 ? 0 : ITEMS + (y < 389 ? K_B : K_A);
		return y < 402 || y >= 446 || x < 80 || x >= 575 ? 0 : ITEMS + (x < 233 ? K_B : x < 384 ? K_A : K_Y);
	}
	if (st.page != CHU_STAGES) return 0;
	/* a list of stages */
	const int column = (int) floorf((x - 31) / 54), row = (int) floorf((y - 112) / 34);
	if (column >= 0 && column < 5 && row >= 0 && row < 5) return 1 + row * 5 + column;
	if (st.mode == CHU_MODE_CHALLENGE) return 0;
	if (y >= 292 && y < 348) return x >= 6 && x < 130 ? ITEMS + K_L : x >= 200 && x < 336 ? ITEMS + K_R : 0;
	return y >= 368 && y < 405 && x >= 10 && x < 350 ? ITEMS + K_R : 0;
}
static void page_touch(const Pointer* p) {
	float x = -1, y = -1;
	if (p->screen == game_screen()) {
		const SDL_Rect img = game_picture_rect(p->screen);
		if (img.w > 0 && img.h > 0) x = (p->x - img.x) * wide() / img.w - wide() / 2 + 320, y = (p->y - img.y) * 480.0f / img.h;
	}
	const int at = p->screen == game_screen() || st.page == CHU_TITLE ? menu_at(x, y) : 0;
	if (p->kind == 1) touched = pageFrames >= MENU_SETTLED ? at : 0;
	if (p->kind != 2) return;
	if (touched && touched == at && !ask.page) {
		/* (a mode is entered, a stage only chosen) */
		ask_for(at < ITEMS ? at - 1 : -1, at >= ITEMS ? (uint32_t) (at - ITEMS) : st.page == CHU_MODES ? K_B : 0);
		fprintf(stderr, "CCR-17: menu %d, %s %d\n", (int) st.page, at < ITEMS ? "item" : "button", at < ITEMS ? at - 1 : at - ITEMS);
	}
	touched = 0;
}

/* CCR-20: in the editor, and at its keyboard (on either screen) */
static void edit_touch(const Pointer* p) {
	int at = 0;
	if (p->screen == game_screen()) {
		at = edit_at(p);
		if (st.asks) at = 0;
	} else {
		SDL_Rect box;
		ChuRect tile;
		float k;
		const SDL_Rect whole = place(p->screen, &box, &tile, &k);
		const float x = (p->x - whole.x) / k, y = (p->y - whole.y) / k;
		if (st.asks) at = menu_at(x - wide() / 2 + 320, y);
		else build_touch(p, (x - tile.x) / tile.w, (y - tile.y) / tile.h);
	}
	if (p->kind == 1) touched = pageFrames >= MENU_SETTLED || !st.asks ? at : 0;
	if (p->kind != 2) return;
	if (touched && touched == at && !ask.page) {
		if (at >= ITEMS) ask_for(-1, (uint32_t) (at - ITEMS));
		else if (at >= ON_DO) ask_for(-1, do_key(at - ON_DO));
		else if (at == ON_EXIT) ask_for(-1, K_START);
		else ask_for(at - ON_TOOL, 0);
		fprintf(stderr, "CCR-20: touched %d\n", at);
	}
	touched = 0;
}
static void keys_touch(const Pointer* p) {
	float x, y;
	if (p->kind != 1 || pageFrames < MENU_SETTLED) return;
	if (p->screen == game_screen()) {
		const SDL_Rect img = game_picture_rect(p->screen);
		if (img.w <= 0 || img.h <= 0) return;
		x = (p->x - img.x) * wide() / img.w - wide() / 2 + 320, y = (p->y - img.y) * 480.0f / img.h;
	} else {
		const Page page = menu_place(p->screen);
		for (int i = 0; i < 3; ++i) {
			if (over(&page, rocket_rect(&TYPED[i]), p, 8) && !ask.page) {
				ask_for(-1, TYPED[i].key);
				return;
			}
		}
		x = TYPING.x + (p->x - page.x) / page.k / TYPING_K, y = TYPING.y + ((p->y - page.y) / page.k - TYPING_Y) / TYPING_K;
	}
	/* (16 keys across, the last two one where it's wide) */
	int col = (int) floorf((x - 32) / 28);
	const int row = (int) floorf((y - 286) / 28);
	if (col < 0 || row < 0 || col > 15 || row > 5) return;
	if (col == 15 && row != 2 && row != 3) col = 14;
	if (nActs < (int) (sizeof acts / sizeof *acts)) acts[nActs++] = (Act) { CHU_ON_KEYS, col, row, K_B };
}

/* every touch is the game's: none opens RetroDS's menu (CCR-15) */
static int cr_touch(const Pointer* p) {
	if (nScreens != 2) return 0;
	if (st.page == CHU_EDITOR) {
		edit_touch(p);
		return 1;
	}
	if (st.page == CHU_KEYS) {
		keys_touch(p);
		return 1;
	}
	if (st.page) {
		page_touch(p);
		return 1;
	}
	if (p->screen == game_screen()) {
		button_touch(p);
		return 1;
	}
	if (st.menu) {
		finger.down = false;
		menu_touch(p);
		return 1;
	}
	if (!st.game) {
		finger.down = false;
		return 1;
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
		} else if (p->kind == 2 && !finger.used && st.game == CHU_PUZZLE && chu_arrow(&emu, finger.col, finger.row)) {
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
	st.menu = CHU_NO_MENU, leaving = 0;
	shownStage = -1; /* (and the last try isn't this moment's) */
	kept_drop(&meter), kept_drop(&field), kept_drop(&times);
}

const GameModule chuchuModule = {
	.sys = SYS_DC,
	.ids = { "MK-51049" }, /* USA */
	.name = "ChuChu Rocket!",
	.title = "ChuChu Rocket!",
	.helpTitle = "ChuChu Rocket!",
	.help = N_("The board, large, and played by touch: put a finger on a tile and slide the way the mice should go. In a puzzle, tap an arrow to take it back. The game's screen has the rest, large: the arrows left and your last failed try, or the clock and the scores; in a puzzle, touch Start Dash, Cancel and Pause there. In Puzzle Edit choose a tool there, then draw walls along the lines, slide to face a mouse, a cat or an arrow, and tap for a rocket or a hole. The game's own buttons all still work. In this game a touch never opens RetroDS's menu: use Back."),
	.secondScreen = true,
	.logoScreen = true,
	.open = cr_open,
	.close = cr_close,
	.textures = cr_textures,
	.keys = cr_keys,
	.tick = cr_tick,
	.draw = cr_draw,
	.shows_picture = board_up,
	.draw_game = cr_draw_game,
	.draw_over_game = cr_over_game,
	.touch = cr_touch,
	.edges = cr_edges,
	.state_load = cr_state_load,
	.restart = forget,
};
