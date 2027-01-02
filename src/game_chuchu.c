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
	int col, row;
	uint32_t key; /* 0: the cursor alone */
} Act;

static ChuState st;
static Act acts[8];      /* to do, the first one now */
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
	uint32_t steps[8];
	int nSteps, frames, walks;
	uint32_t key;     /* pressed at the end, 0 for nothing */
} ask;
static int pageFrames;    /* since the menu came up */
static int touched;       /* what a finger came down on, 0 nothing */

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
			keep(&lastTry, chu_board(wide(), &tile));
		}
	}
	if (st.menu == CHU_CLEARED && !leaving) keep(&times, (ChuRect) { TIMES.x + wide() / 2 - 320, TIMES.y, TIMES.w, TIMES.h });
	if (st.page != CHU_TITLE) kept_drop(&plain);
	else if (!line_there() && pageFrames > 10) keep(&plain, (ChuRect) { LINE.x + wide() / 2 - 320, LINE.y, LINE.w, LINE.h });
	if (!st.game || st.menu == CHU_CARD) kept_drop(&field), kept_drop(&meter); /* (another game begins) */
	if (st.game && !st.menu && frameCount % 12 == 0) {
		ChuRect tile;
		keep(&field, chu_board(wide(), &tile));
	}
	if (st.play && st.game != CHU_PUZZLE && frameCount % 6 == 0) keep(&meter, (ChuRect) { wide() / 2 - 320 + METER.x, METER.y, METER.w, METER.h });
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
/* ---- CCR-19: a button as the game's rockets: yellow goes on, blue goes back */
static const SDL_Color NAVY = { 57, 41, 121, 255 }, WHITE = { 255, 255, 255, 255 };
#define ROCKET_W 178.0f
#define ROCKET_H 37.0f
typedef struct { int say; uint32_t key; bool on; float x, y, k; } Rocket; /* x, y: its middle; on: yellow */

/* The game's bars that say what A, B and the rest do, each touched word a
 * rocket instead. Where the D-pad still chooses, its "Select" stays beside */
static const struct {
	ChuPage page;
	float x0, x1, y;    /* the game's bar is there: orange along this line */
	ChuRect panel;      /* what's covered */
	int n;
	Rocket rocket[3];
} BARS[] = {
	{ CHU_VMU, 120, 528, 412.5f, { 270, 405, 268, 44 }, 2, { { CA_SAY_CANCEL, K_A, false, 338, 427, 0.68f }, { CA_SAY_ENTER, K_B, true, 469, 427, 0.68f } } },
	{ CHU_WHO, 27, 612, 413.5f, { 302, 406, 320, 46 }, 2, { { CA_SAY_PREVIOUS, K_A, false, 384, 429, 0.83f }, { CA_SAY_START_GAME, K_START, true, 541, 429, 0.83f } } },
	{ CHU_STAGES, 22, 338, 409.5f, { 13, 404, 335, 53 }, 2, { { CA_SAY_PREVIOUS, K_A, false, 98, 430.5f, 0.87f }, { CA_SAY_START, K_B, true, 263, 430.5f, 0.87f } } },
	{ CHU_OPTIONS, 22, 408, 410.5f, { 160, 405, 258, 46 }, 2, { { CA_SAY_PREVIOUS, K_A, false, 227, 428, 0.68f }, { CA_SAY_ENTER, K_B, true, 352, 428, 0.68f } } },
	{ CHU_HELP, 22, 136, 324.5f, { 14, 353, 132, 70 }, 2, { { CA_SAY_ENTER, K_B, true, 80, 372, 0.68f }, { CA_SAY_PREVIOUS, K_A, false, 80, 404, 0.68f } } },
	{ CHU_HELP, 95, 560, 412.5f, { 85, 403, 487, 42 }, 3, { { CA_SAY_PREVIOUS, K_A, false, 169, 424, 0.84f }, { CA_SAY_HELP, K_Y, false, 328, 424, 0.84f }, { CA_SAY_NEXT, K_B, true, 487, 424, 0.84f } } },
};
static bool barsCovered; /* the game's screen has its covers */
/* the bar that's up with its rockets, -1 none (in Japanese the game's own stay) */
static int bar_up(float* light) {
	if (!barsCovered || !art || !art->at[CA_SAY_START].w) return -1;
	for (int i = 0; i < (int) (sizeof BARS / sizeof *BARS); ++i) {
		if (BARS[i].page == st.page && (*light = bar_light(BARS[i].x0, BARS[i].x1, BARS[i].y, 9)) > 0) return i;
	}
	return -1;
}
/* how large a word is on a rocket of size k: as the game's own, or what fits */
static float say_k(int say, float k) {
	return fminf(k * 1.05f, ROCKET_W * k * 0.76f / art->at[say].w);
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
		const int id = CA_ROCKET + o->on, w = art->at[o->say].w, h = art->at[o->say].h;
		const float k = say_k(o->say, o->k);
		ui_image_part_smooth(s, artTex, (SDL_Rect) { art->at[id].x, art->at[id].y, (int) ROCKET_W, (int) ROCKET_H }, over_picture(img, o->x - ROCKET_W * o->k / 2, o->y - ROCKET_H * o->k / 2, ROCKET_W * o->k, ROCKET_H * o->k));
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

static void put_rocket(const Page* p, const Rocket* o, float down) {
	const float k = say_k(o->say, o->k), w = art->at[o->say].w * k, h = art->at[o->say].h * k;
	put_part(p, CA_ROCKET + o->on, (SDL_Rect) { 0, 0, (int) ROCKET_W, (int) ROCKET_H }, o->x - ROCKET_W * o->k / 2, o->y - ROCKET_H * o->k / 2 + down, o->k);
	put(p, o->say, o->x - w / 2, o->y - h / 2 + down, k);
}
static ChuRect rocket_rect(const Rocket* o) {
	return (ChuRect) { o->x - ROCKET_W * o->k / 2, o->y - ROCKET_H * o->k / 2, ROCKET_W * o->k, ROCKET_H * o->k };
}

/* CCR-14: the buttons on a puzzle's page. In Japanese the game's own two */
#define PAUSE_K 1.62f
static const ChuRect PAUSE = { 206 - 95 * PAUSE_K / 2, 394, 95 * PAUSE_K, 28 * PAUSE_K };
static const Rocket GO = { CA_SAY_DASH, K_R, true, 640, 330, 1.95f }, STOP = { CA_SAY_STOP, K_L, false, 640, 420, 1.95f };
static bool rockets(void) {
	return art && art->at[CA_SAY_DASH].w;
}
#define TRIGGER_K 1.3f
static const ChuRect DASH = { 660, 292, 111 * TRIGGER_K, 106 * TRIGGER_K }, CANCEL = { 462, 319, 111 * TRIGGER_K, 64 * TRIGGER_K };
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
	/* (one pressed sits a little lower; solved, the second screen has the buttons: CCR-13) */
	if (st.menu != CHU_SOLVED && rockets()) {
		put_rocket(p, &GO, button.key == K_R ? 3 : 0);
		put_rocket(p, &STOP, button.key == K_L ? 3 : 0);
		/* (framed as the game has its white buttons) */
		static const struct { float more; SDL_Color c; } FRAME[] = { { 11, { 58, 8, 104, 255 } }, { 9.5f, { 132, 84, 190, 255 } }, { 7, { 255, 252, 244, 255 } } };
		const float y = PAUSE.y + (button.key == K_START ? 3 : 0);
		for (int i = 0; i < 3; ++i) ui_fill_round(p->s, on_page(p, PAUSE.x - FRAME[i].more, y - FRAME[i].more, PAUSE.w + 2 * FRAME[i].more, PAUSE.h + 2 * FRAME[i].more), FRAME[i].c, (int) lroundf((FRAME[i].more - 3) * p->k));
		put(p, CA_PAUSE, PAUSE.x, y, PAUSE_K);
	} else if (st.menu != CHU_SOLVED) {
		put(p, CA_DASH, DASH.x, DASH.y + (button.key == K_R ? 3 : 0), TRIGGER_K);
		put(p, CA_CANCEL, CANCEL.x, CANCEL.y + (button.key == K_L ? 3 : 0), TRIGGER_K);
	}
	/* the last try, while there's one to learn from; else the VMU, in a frame as the game's */
	if (lastTry.px && !over) {
		put_kept(p, &lastTry, 18, 96, 373, 280);
		return;
	}
	const SDL_Rect room = on_page(p, 20, 104, 372, 262);
	const int edge = SDL_max(2, (int) lroundf(4 * p->k)), dot = SDL_min((room.w - 4 * edge) / VMU_W, (room.h - 4 * edge) / VMU_H);
	const SDL_Rect glass = { room.x + (room.w - dot * VMU_W) / 2, room.y + (room.h - dot * VMU_H) / 2, dot * VMU_W, dot * VMU_H };
	for (int i = 2; i; --i) ui_fill_round(p->s, (SDL_Rect) { glass.x - i * edge, glass.y - i * edge, glass.w + 2 * i * edge, glass.h + 2 * i * edge }, i == 2 ? NAVY : WHITE, i * edge);
	draw_vmu_at(p->s, glass.x, glass.y, dot);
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

/* a page for what's going on: the last challenge has none of its own */
static bool page_up(void) {
	if (nScreens != 2) return false;
	switch (st.game) {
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
	if (nActs < (int) (sizeof acts / sizeof *acts)) acts[nActs++] = (Act) { finger.col, finger.row, key };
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
static int ask_at(void) {
	return ask.page == CHU_MODES ? st.mode : st.stage % CHU_SET;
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
		if (f < walked + STEP_OFF) return 0; /* (the last step seen by the game) */
		if (ask_at() != ask.target) {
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
	if (ask.page) return ask_keys(keys);
	if (answer.menu) return answer_keys(keys);
	if (button.key) {
		if (st.game != CHU_PUZZLE || st.menu || (!button.on && button.frames >= PRESS)) button.key = 0;
		else ++button.frames, keys |= button.key;
	}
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

/* CCR-13: a menu answered stays as it was until the game's own, which lies
 * elsewhere, has gone from its picture too. That's a few frames behind its
 * memory; and quit from its pause, it shows that while it leaves */
static bool menu_stays(const ChuState* was) {
	if (was->menu < CHU_PAUSED || was->menu == CHU_CARD || was->menu == CHU_WINNER || st.menu == was->menu || st.page || (!st.game && !st.menu)) return false;
	if (was->menu == CHU_PAUSED && !st.live) return true;
	return leaving < PICTURE_LATE;
}
static void cr_tick(void) {
	const ChuState then = st;
	const ChuMenu was = st.menu;
	const ChuPage before = st.page;
	chu_read(&emu, &st);
	if (menu_stays(&then)) st = then, ++leaving;
	else leaving = 0;
	pageFrames = st.page && st.page == before ? pageFrames + 1 : 0;
	if (!pageFrames) touched = 0;
	menuFrames = st.menu && st.menu == was ? menuFrames + 1 : 0;
	if (!menuFrames) answer.on = -1;
	if (st.ours && nScreens == 2) art_ready(), keep_up();
}

static bool board_up(void) {
	return nScreens == 2 && st.game;
}

/* where the game's whole picture goes on screen s for the board to fill it:
 * box, the board's place there; k, screen pixels to one of the picture's lines */
static SDL_Rect place(int s, SDL_Rect* box, ChuRect* tile, float* k) {
	const SDL_Rect r = screens[s].rect;
	const ChuRect b = chu_board(wide(), tile);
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
#define ROCKET_X ((MENU_W - ROCKET_W * ROCKET_K) / 2)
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
/* Next and Stage Select as rockets, under a puzzle's or a challenge's end */
static Rocket end_rocket(int i) {
	const bool puzzle = st.menu == CHU_SOLVED;
	return (Rocket) { i ? CA_STAGE_SELECT : CA_SAY_NEXT, 0, !i, MENU_W / 2, puzzle ? 295 + 92 * i : 346 + 74 * i, puzzle ? ROCKET_K : 1.7f };
}
/* where an option is touched: a little more than what's drawn */
static ChuRect option_at(int i) {
	const float more = 8;
	ChuRect r;
	if (st.menu == CHU_PAUSED) {
		r = (ChuRect) { PAUSED_X + (i ? 249 : 2) * PAUSED_K, PAUSED_Y + 55 * PAUSED_K, 124 * PAUSED_K, 44 * PAUSED_K };
	} else if (st.menu == CHU_FAILED) {
		r = (ChuRect) { ROCKET_X, 244 + 92 * i, 178 * ROCKET_K, 36 * ROCKET_K };
	} else if (rockets()) {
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
		put_rocket(p, &o, 0);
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
			const float y = 244 + 92 * i, k = ROCKET_K;
			const int text = i ? CA_STAGE_SELECT : CA_TRY_AGAIN;
			put(p, CA_ROCKET + (st.lit == i), ROCKET_X, y, k);
			put(p, text, ROCKET_X + (178 - art->at[text].w) * k / 2, y + 6 * k, k);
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
	const bool menu = menu_drawn();
	if (!menu) game_picture_whole(s, whole);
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
static bool over_button(const Page* page, ChuRect b, const Pointer* p) {
	const float more = 12, x = (p->x - page->x) / page->k, y = (p->y - page->y) / page->k;
	return x >= b.x - more && y >= b.y - more && x < b.x + b.w + more && y < b.y + b.h + more;
}
static void button_touch(const Pointer* p) {
	if (p->kind == 2) button.on = false;
	if (p->kind != 1 || st.game != CHU_PUZZLE || st.menu || !st.play || !page_up()) return;
	const Page page = page_place(p->screen, screens[p->screen].rect.w, screens[p->screen].rect.h);
	const ChuRect go = rockets() ? rocket_rect(&GO) : DASH, stop = rockets() ? rocket_rect(&STOP) : CANCEL;
	const uint32_t key = over_button(&page, go, p) ? K_R : over_button(&page, stop, p) ? K_L : rockets() && over_button(&page, PAUSE, p) ? K_START : 0;
	if (key) button = (Button) { .key = key, .on = true };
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
	const int bar = bar_up(&light);
	for (int i = 0; bar >= 0 && i < BARS[bar].n; ++i) {
		const ChuRect r = rocket_rect(&BARS[bar].rocket[i]), b = BARS[bar].panel;
		/* (the panel's edge, and halfway to the next one) */
		if (x >= r.x - 7 && x < r.x + r.w + 7 && y >= fmaxf(b.y, r.y - 9) && y < fminf(b.y + b.h, r.y + r.h + 9)) return ITEMS + (int) BARS[bar].rocket[i].key;
	}
	if (bar >= 0 && st.page != CHU_STAGES) return 0;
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
		ask.page = st.page, ask.frames = ask.walks = 0;
		ask.target = at < ITEMS ? at - 1 : -1;
		ask.key = at >= ITEMS ? (uint32_t) (at - ITEMS) : st.page == CHU_MODES ? K_B : 0; /* (a mode is entered, a stage only chosen) */
		ask_plan();
		fprintf(stderr, "CCR-17: menu %d, %s %d\n", (int) st.page, at < ITEMS ? "item" : "button", at < ITEMS ? at - 1 : at - ITEMS);
	}
	touched = 0;
}

/* every touch is the game's: none opens RetroDS's menu (CCR-15) */
static int cr_touch(const Pointer* p) {
	if (nScreens != 2) return 0;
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
	.help = N_("The board, large, and played by touch: put a finger on a tile and slide the way the mice should go. In a puzzle, tap an arrow to take it back. The game's screen has the rest, large: the arrows left and your last failed try, or the clock and the scores; in a puzzle, touch Start Dash, Cancel and Pause there. The game's own buttons all still work. In this game a touch never opens RetroDS's menu: use Back."),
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
