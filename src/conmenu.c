/* The console menu: see conmenu.h. The look is the owner's pick from
 * ui-mockups/console-menu-269 (Dec 28, 2026: 1A, its name in the corner). */
#include "conmenu.h"

#include "con3d.h"
#include "conlogo.h"
#include "console_pose.h"
#include "i18n.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* (their names, the same in every language) */
static const char* const names[CONSOLE_COUNT] = { "Super Nintendo", "PlayStation", "Dreamcast", "Xbox" };
static const int kinds[CONSOLE_COUNT] = { CON_SNES_US, CON_PLAYSTATION, CON_DREAMCAST, CON_XBOX };

static int have[CONSOLE_COUNT], n, games[CONSOLE_COUNT], chosen;

void conmenu_games(const int g[CONSOLE_COUNT]) {
	n = 0;
	for (int c = 0; c < CONSOLE_COUNT; ++c) {
		games[c] = g[c];
		if (g[c]) have[n++] = c;
	}
	if (n && !games[chosen]) conmenu_choose(have[0]);
}
bool conmenu_there(void) {
	return n > 1;
}
void conmenu_want_logos(void) {
	for (int i = 0; n > 1 && i < n; ++i) conlogo_want(have[i]);
}
int conmenu_console(void) {
	return chosen;
}
int conmenu_place(void) {
	int i = 0;
	while (i < n - 1 && have[i] != chosen) ++i;
	return i;
}
void conmenu_choose(int console) {
	if (console == chosen || !games[console]) return;
	chosen = console;
	conmenu_rest();
	fprintf(stderr, "consoles: %s, %d of %d: %d game(s)\n", names[chosen], conmenu_place() + 1, n, games[chosen]);
}
bool conmenu_move(int dx, int dy) {
	int i = conmenu_place(), col = i % 2 + dx, row = i / 2 + dy, to = row * 2 + col;
	if (col < 0 || col > 1 || row < 0) return false;
	if (dy > 0 && to >= n && row * 2 < n) to = n - 1; /* (three: down from the right one, to the one there is) */
	if (to >= n) return false;
	conmenu_choose(have[to]);
	return true;
}

/* ---- the tiles: as large as the game list's grid has them */
static SDL_Rect tile_at(int scr, int bottom, int i) {
	float px = ui_px(scr);
	int m = px * 4, gap = px * 4, h = px * 40, row = h + gap, w = (screens[scr].rect.w - m * 2 - gap) / 2;
	int y0 = (bottom - ((n + 1) / 2 * row - gap)) / 2;
	return (SDL_Rect) { m + i % 2 * (w + gap), SDL_max(m, y0) + i / 2 * row, w, h };
}
SDL_Rect conmenu_tile(int scr, int bottom) {
	return tile_at(scr, bottom, conmenu_place());
}
int conmenu_hit(int scr, int bottom, int x, int y) {
	SDL_Point p = { x, y };
	for (int i = 0; i < n; ++i) {
		SDL_Rect t = tile_at(scr, bottom, i);
		if (SDL_PointInRect(&p, &t)) return have[i];
	}
	return -1;
}
void conmenu_draw_logo(int scr, SDL_Rect t, int console, int key, float much) {
	Uint8 a = (Uint8) (255 * SDL_clamp(much, 0.f, 1.f));
	SDL_Color ink = ui_ink_on(ui_key_mid(key));
	bool pale = ink.r < 128; /* (KEY_LIT is, in some colors) */
	if (!a || conlogo_draw(scr, console, t, pale ? ON_LIGHT : key == KEY_PLAIN ? ON_DARK : ON_COLOR, a)) return;
	ink.a = a;
	ui_font_text(scr, TF_BOLD, t.x + t.w / 2, t.y + t.h / 2, ui_px(scr) * 6, names[console], ink, 0);
}
void conmenu_draw_tiles(int scr, int bottom, bool away) {
	for (int i = 0; i < n; ++i) {
		SDL_Rect t = tile_at(scr, bottom, i);
		bool on = have[i] == chosen;
		int key = !on ? KEY_PLAIN : away ? KEY_LIT : KEY_SEL;
		ui_key(scr, t, ui_px(scr) * 3, key);
		conmenu_draw_logo(scr, t, have[i], key, 1);
	}
}

/* ---- how it turns: slowly by itself; with a finger, its front under it; on
 * after a flick, slowing down as the lists do (scroll.c's times). Worked out
 * from the time, so it's the same at any rate. */
#define IDLE 0.42f       /* by itself, radians a second: once round in 15 s */
#define SLOW_S 0.5f      /* a flick's speed falls to 1/e in this */
#define FASTEST 25.f
#define LAST_MS 100      /* the finger's speed is that of its last moves, this long before it lifts */
#define STILL_MS 60      /* no move for this long: it had stopped */
#define BACK_S 0.9f      /* let go, the zoom and the tilt go back: to 1/e in this, */
#define BACK_AFTER 700   /* after this long */
#define NEAREST 2.4f
static struct {
	float turn, speed, tilt, zoom;
	int way; /* which way it turns by itself: -1 clockwise from above; then the last flick's */
	bool down, pinch;
	int x, y;
	float span0, zoom0;
	Uint32 left, at; /* when the finger lifted; when it was last worked out */
	struct {
		Uint32 t;
		float turn;
	} last[8];
	int nLast;
} spin = { .zoom = 1, .way = -1 };

void conmenu_rest(void) {
	memset(&spin, 0, sizeof spin);
	spin.zoom = 1, spin.way = -1, spin.speed = -IDLE, spin.at = ui_clock_ms(); /* (clockwise from above: the owner, Dec 29, 2026) */
}
static void spin_now(void) {
	Uint32 now = ui_clock_ms();
	float dt = SDL_min(now - spin.at, 100u) / 1000.f;
	spin.at = now;
	if (spin.down) return;
	float idle = IDLE * spin.way, k = expf(-dt / SLOW_S);
	spin.turn += idle * dt + (spin.speed - idle) * SLOW_S * (1 - k);
	spin.speed = idle + (spin.speed - idle) * k;
	if (spin.left && now - spin.left < BACK_AFTER) return;
	float back = expf(-dt / BACK_S);
	spin.tilt *= back, spin.zoom = 1 + (spin.zoom - 1) * back;
}
static void spin_mark(void) {
	if (spin.nLast == SDL_arraysize(spin.last)) memmove(spin.last, spin.last + 1, sizeof spin.last - sizeof *spin.last), --spin.nLast;
	spin.last[spin.nLast].t = ui_clock_ms(), spin.last[spin.nLast++].turn = spin.turn;
}
void conmenu_touch(const Pointer* p) {
	if (p->kind == 1) {
		spin.down = true, spin.pinch = false, spin.nLast = 0, spin.x = p->x, spin.y = p->y;
		spin_mark();
		return;
	}
	if (!spin.down) return;
	if (p->kind == 2) {
		Uint32 now = ui_clock_ms();
		spin.down = false, spin.left = now ? now : 1, spin.speed = 0;
		int i = spin.nLast - 1;
		if (i >= 0 && now - spin.last[i].t < STILL_MS) {
			int from = i;
			while (from > 0 && now - spin.last[from - 1].t <= LAST_MS) --from;
			Uint32 t = spin.last[i].t - spin.last[from].t;
			if (t) spin.speed = SDL_clamp((spin.last[i].turn - spin.last[from].turn) * 1000 / t, -FASTEST, FASTEST);
		}
		if (fabsf(spin.speed) > IDLE) spin.way = spin.speed < 0 ? -1 : 1;
		fprintf(stderr, "consoles: turned by a finger to %d degrees, let go at %d a second, zoom %.2f\n", (int) lroundf(spin.turn * 57.29578f), (int) lroundf(spin.speed * 57.29578f), spin.zoom);
		return;
	}
	if (p->kind == 4 && !spin.pinch) spin.pinch = true, spin.span0 = p->span, spin.zoom0 = spin.zoom, spin.x = p->x, spin.y = p->y;
	if (p->kind == 5) spin.pinch = false, spin.x = p->x, spin.y = p->y;
	if (p->kind == 4 && spin.span0 > 1) spin.zoom = SDL_clamp(spin.zoom0 * p->span / spin.span0, 1.f, NEAREST);
	/* (a point of its front stays under the finger) */
	float reach = console_menu_reach(kinds[chosen], spin.zoom) * screens[p->screen].rect.h;
	spin.turn += (p->x - spin.x) / reach;
	spin.tilt = SDL_clamp(spin.tilt + (p->y - spin.y) / reach * 0.7f, -0.6f, 0.8f);
	spin.x = p->x, spin.y = p->y;
	spin_mark();
}

/* a run that draws only its pictures' frames has the console whole in the first */
static bool all_at_once(void) {
	static int once = -1;
	if (once < 0) once = getenv("RETRODS_DRAW_SHOTS_ONLY") != NULL;
	return once;
}
void conmenu_draw_console(int scr, float much, float nearer) {
	SDL_Rect r = screens[scr].rect;
	spin_now();
	if (!ui_con3d_can(scr)) {
		/* (nothing here can draw it: its logo, large) */
		SDL_Rect at = { r.w * 24 / 100, r.h * 22 / 100, r.w * 70 / 100, r.h * 40 / 100 };
		conlogo_draw(scr, chosen, at, ON_DARK, (Uint8) (255 * SDL_clamp(much, 0.f, 1.f)));
		return;
	}
	static int waits, was = -1;
	static Uint32 came;
	int kind = kinds[chosen];
	unsigned want = 0;
	bool all = true;
	for (int i = 0; i < n; ++i) want |= 1u << kinds[have[i]], all = all && con3d_ready(kinds[have[i]]);
	con3d_want(want);
	/* it comes out of the dark once it's ready */
	Uint32 now = ui_clock_ms();
	if (kind != was) was = kind, came = 0;
	if (!con3d_ready(kind)) came = 0;
	else if (!came) came = now ? now : 1;
	float in = all_at_once() ? 1 : came ? SDL_min((now - came) / 260.f, 1.f) : 0;
	Con3DPose p = console_pose_menu(kind, spin.turn, spin.tilt, spin.zoom * nearer, (float) r.w / (float) r.h, much * in * in * (3 - 2 * in));
	p.wait = all || all_at_once() ? 0 : ++waits;
	ui_con3d(scr, (SDL_Rect) { 0, 0, r.w, r.h }, &p);
}
void conmenu_draw_words(int scr, float much) {
	SDL_Rect r = screens[scr].rect;
	float px = ui_px(scr);
	/* (close up the console is under them, light as they are: out of its way) */
	much *= 1 - SDL_clamp((spin.zoom - 1.1f) / 0.4f, 0.f, 1.f);
	Uint8 a = (Uint8) (255 * SDL_clamp(much, 0.f, 1.f));
	SDL_Color ink = { 244, 244, 250, a }, dim = { 190, 192, 208, a };
	char line[160];
	int g = games[chosen];
	if (!a) return;
	snprintf(line, sizeof line, chosen == CONSOLE_XBOX ? trn("%d game, plays in RetroDX", "%d games, play in RetroDX", g) : trn("%d game", "%d games", g), g);
	ui_font_text(scr, TF_BOLD, px * 16, r.h - px * 33, px * 13, names[chosen], ink, -1);
	ui_font_text(scr, TF_BODY, px * 16, r.h - px * 18, px * 6, line, dim, -1);
}
void conmenu_close(bool all) {
	con3d_keep(all ? -1 : kinds[chosen]);
	conlogo_free();
}
