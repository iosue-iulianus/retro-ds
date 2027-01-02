/* Mr. Driller's second screen in a play session (DRILL-1 on,
 * docs/games/mr-driller.md): the shaft above the game's picture, on the
 * upper screen, with the game below. src/drill.c reads the game and draws
 * from the disc's art; nothing is written to the game. The rest of a
 * Dreamcast game's session (its picture, options, its VMU outside a run) is
 * game_dc.c's. */
#include "drill.h"
#include "game_screens.h"
#include "i18n.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

static DrillArt* art;
/* the game's memory of the last frames, the newest last: its picture is behind it */
#define KEPT (DRILL_LAG + 2)
static DrillState last[KEPT];
static int ago = DRILL_LAG;        /* how many frames, as the picture last said */
static int said, saidWhich = -1;  /* another number it has said, how often in a row */

/* the picture as last drawn */
static uint32_t* px;
static int top, lines;
static DrillState drawn;
static SDL_Texture* tex[2];
static bool texNew[2];

/* DRILL-8: the title's backdrop round the VMU, made once for a size */
static uint32_t *backPx, *overPx, *ballPx;
static int titleW, titleH, titleDot;
static bool titleNone; /* the disc's pieces can't be read */
static SDL_Texture *backTex[2], *overTex[2], *ballTex[2];

static void dr_textures(void) {
	texNew[0] = texNew[1] = true;
	ui_free_image(tex);
	ui_free_image(backTex);
	ui_free_image(overTex);
	ui_free_image(ballTex);
}

static void forget(void) {
	for (int i = 0; i < KEPT; ++i) last[i].on = false;
	ago = DRILL_LAG, said = 0, saidWhich = -1;
}

static void dr_close(void) {
	dr_textures();
	drill_art_free(art);
	art = NULL;
	free(px), free(backPx), free(overPx), free(ballPx);
	px = backPx = overPx = ballPx = NULL;
	lines = titleW = titleH = 0;
	titleNone = false;
	drawn.on = false;
	forget();
}

/* False: another version, or files that can't be read: its VMU, as every
 * Dreamcast game's */
static bool dr_open(const char* rom, const char* code) {
	(void) code;
	dr_close();
	const uint64_t t0 = SDL_GetPerformanceCounter();
	art = drill_art_open(rom);
	if (!art) {
		fprintf(stderr, "Mr. Driller: the disc isn't the one the shaft is made for: the VMU only\n");
		return false;
	}
	fprintf(stderr, "second screen: drawn by RetroDS (Mr. Driller's shaft; read in %.0f ms)\n", (double) (SDL_GetPerformanceCounter() - t0) * 1000 / (double) SDL_GetPerformanceFrequency());
	return true;
}

static void dr_tick(void) {
	if (!art) return;
	memmove(last, last + 1, sizeof last - sizeof last[0]);
	drill_read(&emu, &last[KEPT - 1]);
}

/* what the game's picture shows now; NULL: no run in it */
static const DrillState* shown(void) {
	if (!last[KEPT - 1].on) return NULL;
	/* The picture is two frames behind the memory, or none to three: it depends
	 * on how the game was started or its state loaded, and now and then a frame
	 * comes late. The blocks in it tell; what they said three times over holds
	 * where nothing moves. */
	const DrillState* st[KEPT];
	for (int i = 0; i < KEPT; ++i) st[i] = &last[KEPT - 1 - i]; /* (0 to 3 frames ago) */
	const int other = drill_moment(art, st, KEPT, ago, emu.fb, emu.w, emu.h);
	said = other >= 0 && other == saidWhich ? said + 1 : other >= 0;
	saidWhich = other;
	if (said >= 3) ago = other, said = 0;
	const DrillState* now = st[other >= 0 ? other : ago];
	/* (a state just loaded, a run just begun: the oldest there is) */
	for (int i = KEPT - 1; i >= 0 && !now->on; --i) now = st[i];
	return now;
}

/* DRILL-2, DRILL-3: how the game's picture goes on on the upper screen: its
 * left edge there, this screen's pixels to one of its own (640 x 480) each
 * way, and which of its lines is at the screen's lower edge */
typedef struct {
	float x, kx, ky, bottom;
} Place;
static bool place(int s, Place* p) {
	const int g = game_screen();
	const SDL_Rect img = ui_image_rect(g, picW, picH, gm->scale ? gm->scale() : cfg->scale), r = screens[s].rect;
	if (img.w <= 0 || img.h <= 0 || picW <= 0) return false;
	const float here = ui_screen_ppi(s), there = ui_screen_ppi(g), ratio = here > 0 && there > 0 ? here / there : 1;
	/* (with Widescreen the picture is wider: the game's own in its middle) */
	p->kx = (float) img.w * ratio / (float) (picW * 2), p->ky = (float) img.h * ratio / DRILL_H;
	p->x = (float) r.w / 2 + ((float) img.x + (float) img.w / 2 - (float) screens[g].rect.w / 2) * ratio - DRILL_W / 2.0f * p->kx;
	const char* device;
	int mm = cfg->drillGapMm;
	if (mm < 0 && !ui_known_gap(&device, &mm)) mm = 0;
	const float gap = here > 0 ? (float) mm / 25.4f * here : 0;
	/* (the black above the game's picture is part of the way, but with no gap: straight on) */
	p->bottom = gap > 0 ? -(gap + (float) img.y * ratio) / p->ky : 0;
	return p->kx > 0 && p->ky > 0;
}

/* DRILL-8: the title's backdrop made for screen s, if it isn't yet: how many
 * pixels to each of the VMU's own, 0 when it can't be or isn't wanted */
static int title_ready(int s) {
	const SDL_Rect r = screens[s].rect;
	if (!art || !cfg->dcPad || titleNone || nScreens != 2 || r.w < 1 || r.h < 1) return 0;
	const float k = (float) r.h / DRILL_H;
	/* the VMU at its size, no larger than the ring can be round it */
	int dot = dc_vmu_dot(s, r.w, r.h);
	float ring;
	for (;; --dot) {
		const float x = (float) VMU_W / 2 * (float) dot / (DRILL_RING_IN * DRILL_RING_WIDE * k), y = (float) VMU_H / 2 * (float) dot / (DRILL_RING_IN * k);
		ring = fmaxf(1, sqrtf(x * x + y * y) / 0.81f);
		if (dot <= 1 || ring * DRILL_RING_OUT * k <= (float) r.h * 0.48f) break;
	}
	if (titleW == r.w && titleH == r.h && titleDot == dot) return dot;
	const Uint64 t0 = SDL_GetPerformanceCounter();
	const size_t ball = (size_t) ((int) (DRILL_BALL_W * k) * DRILL_BALLS) * (size_t) (DRILL_BALL_H * k);
	free(backPx), free(overPx), free(ballPx);
	backPx = malloc((size_t) r.w * r.h * 4), overPx = malloc((size_t) r.w * r.h * 4), ballPx = malloc(ball * 4);
	ui_free_image(backTex), ui_free_image(overTex), ui_free_image(ballTex);
	titleNone = !backPx || !overPx || !ballPx || !drill_title(art, r.w, r.h, k, ring, DRILL_RING_WIDE, backPx, overPx, ballPx);
	titleW = r.w, titleH = r.h, titleDot = dot;
	SDL_Log("second screen: Mr. Driller's title round the VMU, %d x %d, %s in %.0f ms", r.w, r.h, titleNone ? "not made" : "made", (double) (SDL_GetPerformanceCounter() - t0) * 1000 / (double) SDL_GetPerformanceFrequency());
	return titleNone ? 0 : dot;
}

/* DRILL-8: outside a run, the title's own backdrop with the VMU in its ring.
 * The balls drift to the left behind the waves, swaying, as they do there. */
static bool draw_title(int s) {
	const SDL_Rect r = screens[s].rect;
	const int dot = title_ready(s);
	if (!dot) return false;
	const float k = (float) r.h / DRILL_H;
	const int bw = (int) (DRILL_BALL_W * k), bh = (int) (DRILL_BALL_H * k);
	const int v = screens[s].view;
	struct { SDL_Texture** t; const uint32_t* px; int w, h; SDL_BlendMode blend; } layer[] = {
		{ &backTex[v], backPx, r.w, r.h, SDL_BLENDMODE_NONE }, { &overTex[v], overPx, r.w, r.h, SDL_BLENDMODE_BLEND }, { &ballTex[v], ballPx, bw * DRILL_BALLS, bh, SDL_BLENDMODE_BLEND } };
	for (int i = 0; i < 3; ++i) {
		if (*layer[i].t) continue;
		*layer[i].t = native_texture(v, layer[i].w, layer[i].h, layer[i].blend);
		if (*layer[i].t) ui_update_texture(*layer[i].t, layer[i].px, layer[i].w * 4);
	}
	const SDL_Rect all = { 0, 0, r.w, r.h };
	ui_image_part(s, backTex, all, all);
	const float span = (float) r.w / k + 2 * DRILL_BALL_W; /* (a crossing, in the picture's pixels: 2.5 a frame) */
	for (int i = 0; i < DRILL_BALLS; ++i) {
		const float way = (float) (frameCount % 1000000) * 2.5f + span * (float) i / DRILL_BALLS;
		const int turn = (int) (way / span);
		const float x = (float) r.w / k + DRILL_BALL_W - fmodf(way, span);
		const float y = (float) (190 + (i * 97 + turn * 61) % 130) + 46 * sinf((float) (frameCount % 128) * (float) M_PI / 64 + (float) i);
		const int of = i == DRILL_BALLS - 1 ? i : (i + turn) % (DRILL_BALLS - 1);
		ui_image_part(s, ballTex, (SDL_Rect) { of * bw, 0, bw, bh }, (SDL_Rect) { (int) lroundf(x * k) - bw / 2, (int) lroundf(y * k) - bh / 2, bw, bh });
	}
	ui_image_part(s, overTex, all, all);
	const SDL_Rect g = { (r.w - VMU_W * dot) / 2, (r.h - VMU_H * dot) / 2, VMU_W * dot, VMU_H * dot };
	ui_fill_round(s, (SDL_Rect) { g.x - dot, g.y - dot, g.w + 2 * dot, g.h + 2 * dot }, (SDL_Color) { 30, 24, 34, 255 }, dot * 3 / 2);
	draw_vmu_at(s, g.x, g.y, dot);
	if (SHADER_ON) ui_shader_over(s, all, DRILL_H);
	return true;
}

static bool dr_draw(int s) {
	const DrillState* now = art && cfg->drillShaft && nScreens == 2 && game_screen() == 1 && s == 0 ? shown() : NULL;
	Place p;
	if (!now || !place(s, &p)) return draw_title(s);
	title_ready(s); /* (for the run's end: made with the first picture, not then) */
	const SDL_Rect r = screens[s].rect;
	const int from = (int) floorf(p.bottom - (float) r.h / p.ky), to = (int) ceilf(p.bottom), n = to - from;
	if (n < 1 || n > 4096) return false;
	if (n != lines) {
		free(px);
		px = malloc((size_t) DRILL_W * n * 4);
		lines = px ? n : 0;
		ui_free_image(tex);
		drawn.on = false;
	}
	if (!px) return false;
	if (from != top || memcmp(now, &drawn, sizeof drawn)) {
		top = from, drawn = *now;
		drill_draw(art, now, top, lines, true, px);
		texNew[0] = texNew[1] = true;
	}
	for (int i = 0; i < nViews; ++i) {
		if (!tex[i]) tex[i] = native_texture(i, DRILL_W, lines, SDL_BLENDMODE_NONE), texNew[i] = true;
		if (tex[i] && texNew[i]) ui_update_texture(tex[i], px, DRILL_W * 4), texNew[i] = false;
	}
	ui_fill(s, (SDL_Rect) { 0, 0, r.w, r.h }, (SDL_Color) { 0, 0, 0, 255 });
	const int x = (int) lroundf(p.x), y = (int) lroundf((float) r.h - (p.bottom - (float) top) * p.ky);
	const SDL_Rect to_ = { x, y, (int) lroundf(p.x + DRILL_W * p.kx) - x, (int) lroundf((float) lines * p.ky) };
	ui_image_pixels_to(s, tex, DRILL_W, lines, to_, SHADER_ON);
	/* DRILL-5: the VMU on the panel, as large as it lets it */
	const int w = (int) (DRILL_PANEL_W * p.kx), k = SDL_max(1, w * 23 / 25 / VMU_W), b = SDL_max(2, k / 2);
	const int vx = x + (int) lroundf(DRILL_PANEL_X * p.kx) + (w - VMU_W * k) / 2, vy = (r.h - VMU_H * k) / 2;
	ui_fill(s, (SDL_Rect) { vx - b, vy - b, VMU_W * k + 2 * b, VMU_H * k + 2 * b }, (SDL_Color) { 20, 20, 24, 255 });
	draw_vmu_at(s, vx, vy, k);
	/* (it comes in from black and goes out to it with the game's picture) */
	if (now->lit < 255) ui_fill(s, (SDL_Rect) { 0, 0, r.w, r.h }, (SDL_Color) { 0, 0, 0, (Uint8) (255 - now->lit) });
	return true;
}

static void dr_state_load(const uint8_t* b, size_t n, bool replay) {
	(void) b, (void) n, (void) replay;
	forget(); /* (another moment: none of the frames before it) */
}

/* ---- the module (modules.h) */
static const char* const drillSettings[] = { "drill_shaft", NULL };
const GameModule drillModule = {
	.sys = SYS_DC,
	.ids = { "T1402N" }, /* USA */
	.name = "Mr. Driller",
	.title = "Mr. Driller",
	.helpTitle = "Mr. Driller",
	.help = N_("The game is on the lower screen, and the upper one shows the shaft above you: what is about to fall, long before the game shows it. It goes straight on from one screen to the other; Gap between screens, in the pause menu, can have it go on behind the hinge. Shaft above, in this game's settings, turns it off for a run like the console's."),
	.secondScreen = true,
	.logoScreen = true,
	.screenKey = "drill_game_screen", /* DRILL-7 */
	.gapKey = "drill_gap_mm", /* DRILL-3 */
	.settings = drillSettings,
	.open = dr_open,
	.close = dr_close,
	.textures = dr_textures,
	.tick = dr_tick,
	.draw = dr_draw,
	.state_load = dr_state_load,
	.restart = forget,
};
