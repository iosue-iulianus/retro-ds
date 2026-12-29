/* The VMU in VMU Manager: see vmushow.h. The look is the owner's pick from
 * ui-mockups/vmu-cards-207 (Dec 29, 2026: 2A, 3A, 4A). */
#include "vmushow.h"

#include "con3d.h"
#include "console_pose.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define DOTS_W 48
#define DOTS_H 32
/* the second screen's VMU's two colors (game_dc.c) */
static const SDL_Color GLASS = { 170, 204, 170, 255 }, INK = { 8, 16, 74, 255 };

/* ---- the icon in one color */
static int by_value(const void* a, const void* b) {
	float x = *(const float*) a, y = *(const float*) b;
	return (x > y) - (x < y);
}
void vmushow_dots(const uint32_t icon[VMU_ICON * VMU_ICON], bool dark[VMU_ICON][VMU_ICON]) {
	enum { N = VMU_ICON * VMU_ICON };
	float light[N], sorted[N];
	for (int i = 0; i < N; ++i)
		light[i] = sorted[i] = (0.299f * (icon[i] >> 24) + 0.587f * (icon[i] >> 16 & 255) + 0.114f * (icon[i] >> 8 & 255)) * (icon[i] & 255) / 255.f;
	qsort(sorted, N, sizeof(float), by_value);
	/* (the few lightest and darkest left out, then the parting with the most between its two halves: Otsu's) */
	float lo = sorted[N * 3 / 100], hi = SDL_max(sorted[N - 1 - N * 3 / 100], lo + 1), best = -1, part = 0.5f;
	for (int i = 0; i < N; ++i) light[i] = SDL_clamp((light[i] - lo) / (hi - lo), 0.f, 1.f);
	for (int k = 1; k < 64; ++k) {
		float t = k / 64.f, sum[2] = { 0, 0 };
		int n[2] = { 0, 0 };
		for (int i = 0; i < N; ++i) sum[light[i] >= t] += light[i], ++n[light[i] >= t];
		if (!n[0] || !n[1]) continue;
		float apart = sum[1] / n[1] - sum[0] / n[0], much = (float) n[0] * n[1] * apart * apart;
		if (much > best) best = much, part = t;
	}
	for (int i = 0; i < N; ++i) dark[i / VMU_ICON][i % VMU_ICON] = light[i] < part;
}

/* ---- its screen */
static bool dots[DOTS_H][DOTS_W];
static uint32_t shownIcon[VMU_ICON * VMU_ICON];
static bool shown, made; /* an icon is on it; its picture was given to con3d.c */

/* The picture on the 3D one's glass: the dots with some of the glass round them, and the rim's
 * shadow, as the display lies a little behind its window */
#define GLASS_PX 1024
#define GLASS_WIDE 52         /* the glass's width, in dots */
#define GLASS_SHAPE 1.182f    /* and over its height (make_consoles.py says it) */
static void make_glass(void) {
	SDL_Surface* s = SDL_CreateRGBSurfaceWithFormat(0, GLASS_PX, GLASS_PX, 32, SDL_PIXELFORMAT_RGBA32);
	if (!s) return;
	SDL_FillRect(s, NULL, SDL_MapRGBA(s->format, GLASS.r, GLASS.g, GLASS.b, 255));
	float w = (float) GLASS_PX / GLASS_WIDE, h = w * GLASS_SHAPE, left = (GLASS_WIDE - DOTS_W) / 2.f * w, top = (GLASS_PX - DOTS_H * h) / 2;
	for (int y = 0; y < DOTS_H; ++y)
		for (int x = 0; x < DOTS_W; ++x) {
			if (!dots[y][x]) continue;
			int x0 = (int) lroundf(left + x * w), x1 = (int) lroundf(left + (x + 1) * w), y0 = (int) lroundf(top + y * h), y1 = (int) lroundf(top + (y + 1) * h);
			SDL_FillRect(s, &(SDL_Rect) { x0, y0, x1 - x0, y1 - y0 }, SDL_MapRGBA(s->format, INK.r, INK.g, INK.b, 255));
		}
	float across[GLASS_PX], down[GLASS_PX];
	for (int i = 0; i < GLASS_PX; ++i) {
		float at = (float) i / GLASS_PX;
		across[i] = 0.26f * expf(-at / 0.022f) + 0.16f * expf(-(1 - at) / 0.022f);
		down[i] = 0.42f * expf(-at / 0.035f) + 0.1f * expf(-(1 - at) / 0.03f);
	}
	for (int y = 0; y < GLASS_PX; ++y) {
		Uint8* q = (Uint8*) s->pixels + y * s->pitch;
		for (int x = 0; x < GLASS_PX; ++x, q += 4) {
			float k = SDL_max(1 - across[x] - down[y], 0.3f);
			for (int c = 0; c < 3; ++c) q[c] = (Uint8) (q[c] * k);
		}
	}
	con3d_picture(s, NULL);
	SDL_FreeSurface(s);
	made = true;
}
void vmushow_icon(const uint32_t* icon) {
	if (made && shown == (icon != NULL) && (!icon || !memcmp(icon, shownIcon, sizeof shownIcon))) return;
	memset(dots, 0, sizeof dots);
	shown = icon != NULL;
	if (icon) {
		bool dark[VMU_ICON][VMU_ICON];
		memcpy(shownIcon, icon, sizeof shownIcon);
		vmushow_dots(icon, dark);
		for (int y = 0; y < VMU_ICON; ++y) memcpy(dots[y] + (DOTS_W - VMU_ICON) / 2, dark[y], sizeof dark[y]);
	}
	make_glass();
}

/* ---- how it stands: swaying a little about REST; a finger turns it, its front staying under the
 * finger; let go, it goes on a little and comes back to its front. Worked out from the time. */
#define REST -0.314f  /* radians: a little to the left */
#define SWAY 0.12f    /* that much each way, */
#define SWAY_S 5.7f   /* once in this */
#define SLOW_S 0.35f  /* a flick's speed falls to 1/e in this */
#define BACK_AFTER 700
#define BACK_S 0.38f  /* back to its front: to 1/e in this, after that long */
#define HIGH 0.78f    /* its height, a share of the screen's */
static struct {
	float turn, tilt, speed; /* from where it rests */
	bool down;
	int x, y;
	Uint32 left, at, moved;
} hand;
void vmushow_rest(void) {
	memset(&hand, 0, sizeof hand);
	hand.at = ui_clock_ms();
	made = false; /* (the consoles' starts use the same picture) */
}
void vmushow_close(void) {
	con3d_let_go(CON_VMU);
	con3d_picture(NULL, NULL);
	made = false;
}
static void hand_now(void) {
	Uint32 now = ui_clock_ms();
	float dt = SDL_min(now - hand.at, 100u) / 1000.f;
	hand.at = now;
	if (hand.down) return;
	hand.turn += hand.speed * dt, hand.speed *= expf(-dt / SLOW_S);
	if (hand.left && now - hand.left < BACK_AFTER) return;
	/* (the short way round) */
	hand.turn = remainderf(hand.turn, 2 * (float) M_PI);
	float back = expf(-dt / BACK_S);
	hand.turn *= back, hand.tilt *= back, hand.speed *= back;
}
void vmushow_touch(const Pointer* p) {
	Uint32 now = ui_clock_ms();
	if (p->kind == 1) {
		hand.down = true, hand.speed = 0, hand.x = p->x, hand.y = p->y, hand.moved = now;
	} else if (hand.down && p->kind == 2) {
		hand.down = false, hand.left = now ? now : 1;
		if (now - hand.moved > 60) hand.speed = 0; /* (it had stopped) */
		fprintf(stderr, "vmushow: turned by a finger to %d degrees\n", (int) lroundf(hand.turn * 57.29578f));
	} else if (hand.down && p->kind == 3) {
		float reach = HIGH * 0.3f * screens[p->screen].rect.h, d = (p->x - hand.x) / reach; /* (its half width) */
		hand.turn += d, hand.tilt = SDL_clamp(hand.tilt + (p->y - hand.y) / reach * 0.6f, -0.9f, 0.9f);
		if (now > hand.moved) hand.speed = SDL_clamp(d * 1000 / (now - hand.moved), -12.f, 12.f);
		hand.x = p->x, hand.y = p->y, hand.moved = now;
	}
}

/* ---- where nothing here can draw it in 3D: flat, the same screen */
static void draw_flat(int scr, SDL_Rect r) {
	const SDL_Color body = { 206, 209, 208, 255 }, edge = { 150, 154, 156, 255 }, key = { 138, 146, 178, 255 };
	int h = r.h, w = h * 58 / 100, k = SDL_max(1, w * 64 / 100 / GLASS_WIDE), u = SDL_max(2, w / 60);
	SDL_Rect b = { r.x + (r.w - w) / 2, r.y, w, h };
	ui_fill_round(scr, b, edge, w / 9);
	ui_fill_round(scr, (SDL_Rect) { b.x + u, b.y + u, b.w - u * 2, b.h - u * 2 }, body, w / 9 - u);
	SDL_Rect g = { b.x + (w - GLASS_WIDE * k) / 2, b.y + h * 30 / 100, GLASS_WIDE * k, (int) (GLASS_WIDE * k / GLASS_SHAPE) };
	ui_fill_round(scr, (SDL_Rect) { g.x - u, g.y - u, g.w + u * 2, g.h + u * 2 }, edge, u * 3);
	ui_fill_round(scr, g, GLASS, u * 2);
	for (int y = 0; y < DOTS_H; ++y)
		for (int x = 0, x1; x < DOTS_W; x = x1) {
			for (x1 = x + 1; x1 < DOTS_W && dots[y][x1] == dots[y][x]; ++x1) {
			}
			if (dots[y][x]) ui_fill(scr, (SDL_Rect) { g.x + (x + (GLASS_WIDE - DOTS_W) / 2) * k, g.y + (g.h - DOTS_H * k) / 2 + y * k, (x1 - x) * k, k }, INK);
		}
	int d = w * 28 / 100, cx = b.x + w * 27 / 100, cy = b.y + h * 79 / 100, t = d * 36 / 100, o = w * 14 / 100;
	ui_fill_round(scr, (SDL_Rect) { cx - d / 2, cy - t / 2, d, t }, key, t / 5), ui_fill_round(scr, (SDL_Rect) { cx - t / 2, cy - d / 2, t, d }, key, t / 5);
	ui_fill_round(scr, (SDL_Rect) { b.x + w * 54 / 100, cy, o, o }, key, o / 2), ui_fill_round(scr, (SDL_Rect) { b.x + w * 74 / 100, cy - o / 2, o, o }, key, o / 2);
}

void vmushow_draw(int scr) {
	SDL_Rect r = screens[scr].rect;
	hand_now();
	if (!ui_con3d_can(scr)) {
		draw_flat(scr, (SDL_Rect) { r.w * 52 / 100, r.h * 8 / 100, r.w * 42 / 100, (int) (r.h * HIGH) });
		return;
	}
	if (!made) make_glass();
	/* (got ready a step a frame, it comes out of the dark once it's there; a run that draws only its
	 * pictures' frames has it whole in the first) */
	static int waits;
	static Uint32 came;
	bool once = getenv("RETRODS_DRAW_SHOTS_ONLY") != NULL, ready = con3d_ready(CON_VMU);
	Uint32 now = ui_clock_ms();
	if (!ready) came = 0;
	else if (!came) came = now ? now : 1;
	float in = once ? 1 : came ? SDL_min((now - came) / 260.f, 1.f) : 0;
	con3d_want(1u << CON_VMU);
	float turn = REST + SWAY * sinf(now / 1000.f * 2 * (float) M_PI / SWAY_S) + hand.turn;
	Con3DPose p = console_pose_vmu(turn, 0.105f + hand.tilt, 0.23f, 0.035f, HIGH, (float) r.w / (float) r.h, in * in * (3 - 2 * in));
	p.wait = ready || once ? 0 : ++waits;
	ui_con3d(scr, (SDL_Rect) { 0, 0, r.w, r.h }, &p);
}

/* ---- its sign: the whole VMU, its screen, the D-pad and two buttons */
void vmushow_sign(int scr, SDL_Rect b, SDL_Color ink, SDL_Color mid) {
	int cx = b.x + b.w / 2, cy = b.y + b.h / 2, h = b.h, w = h * 62 / 100, u = SDL_max(1, h / 17);
	ui_fill_round(scr, (SDL_Rect) { cx - w / 2, cy - h / 2, w, h }, ink, w / 5);
	ui_fill_round(scr, (SDL_Rect) { cx - w / 2 + u * 2, cy - h / 2 + h * 20 / 100, w - u * 4, h * 34 / 100 }, mid, u);
	int d = h * 20 / 100, t = SDL_max(2, d * 38 / 100), dx = cx - w * 20 / 100, dy = cy + h * 25 / 100, o = SDL_max(3, h * 11 / 100);
	ui_fill(scr, (SDL_Rect) { dx - d / 2, dy - t / 2, d, t }, mid), ui_fill(scr, (SDL_Rect) { dx - t / 2, dy - d / 2, t, d }, mid);
	ui_fill_round(scr, (SDL_Rect) { cx + w * 8 / 100, dy, o, o }, mid, o / 2), ui_fill_round(scr, (SDL_Rect) { cx + w * 27 / 100, dy - o * 7 / 10, o, o }, mid, o / 2);
}
