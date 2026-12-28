/* Starting and closing a game (#95): see wipe.h. The motion follows the
 * owner's mockups (the workspace's ui-mockups/game-start-wipe/make2.py to
 * make6.py): the band leans as the reels' does (its top 12 degrees to the
 * right), the underline either drops flat and then skews into the band at
 * the left edge, or turns to the band's slant as it falls, then stretches
 * into it; picked at random each time. */
#include "wipe.h"
#include "console_launch.h"
#include "startvoice.h"

#include "brand.h"
#include "ui.h"

#include <math.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

SDL_Surface* image_load_mem(const unsigned char* data, size_t size); /* image.c */

#define LEAN 0.21255656f /* tan(12 degrees): the band's sides, from upright */
#define LOGO_RED ((SDL_Color) { 224, 13, 29, 255 }) /* the underline as the logo has it */
/* the underline in the logo's picture (assets/brand/retrods-logo.png,
 * 1826 x 734): its top edge from x 18 to 1175 at y 563, its bottom from 8 to
 * 1165 at y 620 (it leans a little, as the band does) */
#define LOGO_W 1826.f
#define LOGO_H 734.f
static const SDL_FPoint underline[4] = { { 18, 563 }, { 1175, 563 }, { 1165, 620 }, { 8, 620 } };

/* 1 s in all: the fall and the change into the band, the wipe */
#define PRE_LEN 0.625
#define WIPE_LEN 0.375
#define FADE_LEN 0.21 /* from a frontend: the logo fading in first */

enum { W_IDLE, W_START, W_CLOSE };
static int kind = W_IDLE;
static Config* wcfg;
static bool animate;     /* drawn (the setting isn't Off) */
static bool turning;     /* drop and turn (else drop, then skew) */
static bool fromList;
static Uint64 t0;        /* the press (ui_clock) */
static Uint64 pressReal; /* the press (the real clock: the load's length, for the log) */
static double pre, wipeLen, fade;
static double wipeAt = -1; /* when the wipe began (seconds from t0); -1 not yet */
static bool warmed;      /* the wipe's first frame drawn, the band still: the clock starts after it */
static bool pulsing;
static int drawnSince;   /* frames of the start drawn since its clock started */     /* the band waits for the core to open: its edge pulses (not while the main thread works) */
static bool snapDue;
static SDL_Texture* snap[2][2];
static int snapW[2], snapH[2];
static bool brandBare;
/* where the list last drew RetroDS's logo, and the underline taken from it */
static int brandScr = -1;
static SDL_Rect brandRect;
static int barScr = -1;
static SDL_Rect barLogo; /* the logo's rect the bar was taken from (or goes back to) */
static char romName[256];
static bool timed; /* the load's length still to be logged */
static double openMs;

static bool console; /* the start (or the closing) is the game's console's (#267), not the band's */
#define CONSOLE_WIPE 0.6
static char gameRom[1024], gameCode[64]; /* the game started last, for its closing */
static double rushAt = -1;               /* a button on the list: the rest of the closing is cut short from here */
static double now_s(void) {
	return (double) (ui_clock() - t0) / (double) SDL_GetPerformanceFrequency();
}
static float clamp01(float t) {
	return t < 0 ? 0 : t > 1 ? 1 : t;
}
static float ease(float t) { /* smooth in and out */
	t = clamp01(t);
	return t * t * (3 - 2 * t);
}
float wipe_ease(float t) {
	return ease(t);
}
static float ease_in(float t) { /* a fall: slow, then fast */
	t = clamp01(t);
	return t * t;
}
static float lerpf(float a, float b, float k) {
	return a + (b - a) * k;
}
static SDL_Color mix_color(SDL_Color a, SDL_Color b, float k) {
	return (SDL_Color) { (Uint8) lerpf(a.r, b.r, k), (Uint8) lerpf(a.g, b.g, k), (Uint8) lerpf(a.b, b.b, k), 255 };
}

/* ---- the plane: both screens in millimetres, centred on each other, the
 * gap between them (as ALTTP-14's sword crosses it) */
typedef struct {
	float x0, y0, mm; /* the screen's top left in the plane, mm per pixel */
} Place;
static Place place[2];
static float planeL, planeR, planeH;

static void plane_update(void) {
	float ppi[2];
	bool known = true;
	for (int s = 0; s < nScreens && s < 2; ++s) {
		ppi[s] = ui_screen_ppi(s);
		if (ppi[s] <= 0) known = false;
	}
	float y = 0;
	planeL = 0, planeR = 0;
	for (int s = 0; s < nScreens && s < 2; ++s) {
		float mm = known ? 25.4f / ppi[s] : 0.1f; /* (not known: the same pitch for both) */
		float w = screens[s].rect.w * mm, h = screens[s].rect.h * mm;
		if (s) y += ui_screen_gap_mm();
		place[s] = (Place) { -w / 2, y, mm };
		planeL = SDL_min(planeL, -w / 2), planeR = SDL_max(planeR, w / 2);
		y += h;
	}
	planeH = y;
}
static SDL_FPoint to_screen(int s, SDL_FPoint p) {
	return (SDL_FPoint) { (p.x - place[s].x0) / place[s].mm, (p.y - place[s].y0) / place[s].mm };
}
static SDL_FPoint to_plane(int s, SDL_FPoint p) {
	return (SDL_FPoint) { place[s].x0 + p.x * place[s].mm, place[s].y0 + p.y * place[s].mm };
}
static void quad_on_screens(const SDL_FPoint q[4], SDL_Color c) {
	for (int s = 0; s < nScreens && s < 2; ++s) {
		SDL_FPoint p[4];
		for (int i = 0; i < 4; ++i) p[i] = to_screen(s, q[i]);
		ui_fill_quad(s, p, c);
	}
}
/* The kept pictures on one side of a slanted edge (the band's: top and
 * bottom, in the plane), right of it (right) or left: in strips, each
 * reaching under the band by its slant, so the band drawn over them hides
 * their steps (no textured triangles: SDL's software renderer drops some) */
#define STRIP 12
static bool snapsBlack; /* (black in place of the kept pictures: a console's list has faded) */
static void snap_beside(SDL_FPoint top, SDL_FPoint bottom, bool right) {
	for (int s = 0; s < nScreens && s < 2; ++s) {
		SDL_FPoint a = to_screen(s, top), b = to_screen(s, bottom);
		SDL_Rect r = screens[s].rect;
		bool kept = !snapsBlack && (snap[s][0] || snap[s][1]);
		for (int y = 0; y < r.h; y += STRIP) {
			int h = SDL_min(STRIP, r.h - y);
			/* the edge's x at the strip's top and bottom (it leans: lower is further left) */
			float x0 = a.x + (b.x - a.x) * (y - a.y) / (b.y - a.y), x1 = a.x + (b.x - a.x) * (y + h - a.y) / (b.y - a.y);
			int x = right ? (int) floorf(SDL_min(x0, x1)) : (int) ceilf(SDL_max(x0, x1));
			SDL_Rect d = right ? (SDL_Rect) { SDL_max(0, x), y, r.w - SDL_max(0, x), h } : (SDL_Rect) { 0, y, SDL_min(r.w, x), h };
			if (d.w <= 0) continue;
			if (kept) ui_image_part(s, snap[s], (SDL_Rect) { d.x * snapW[s] / r.w, d.y * snapH[s] / r.h, d.w * snapW[s] / r.w, d.h * snapH[s] / r.h }, d);
			else ui_fill(s, d, (SDL_Color) { 0, 0, 0, 255 });
		}
	}
}

/* the band: its width and how far it reaches past the plane's top and bottom */
static float band_w(void) {
	return (planeR - planeL) * 0.177f; /* (340 of the mockups' 1920) */
}
static float over(void) {
	return planeH * 0.07f;
}
/* a parallelogram from x0 to x1 (measured at height yc), y0 to y1, leaning as the band */
static void para(float x0, float x1, float y0, float y1, float yc, SDL_FPoint q[4]) {
	float a = -(y0 - yc) * LEAN, b = -(y1 - yc) * LEAN;
	q[0] = (SDL_FPoint) { x0 + a, y0 }, q[1] = (SDL_FPoint) { x1 + a, y0 };
	q[2] = (SDL_FPoint) { x1 + b, y1 }, q[3] = (SDL_FPoint) { x0 + b, y1 };
}
/* the tall band with its left edge at the plane's left edge (at mid height), moved dx */
static void tall(float dx, float extraW, SDL_FPoint q[4]) {
	para(planeL + dx, planeL + dx + band_w() + extraW, -over(), planeH + over(), planeH / 2, q);
}
/* a bar centred at cx, cy, turned phi from flat (anticlockwise as seen) */
static void bar_at(float cx, float cy, float len, float th, float phi, SDL_FPoint q[4]) {
	float ux = cosf(phi), uy = -sinf(phi), px = sinf(phi), py = cosf(phi);
	float hl = len / 2, ht = th / 2;
	q[0] = (SDL_FPoint) { cx + ux * hl - px * ht, cy + uy * hl - py * ht };
	q[1] = (SDL_FPoint) { cx + ux * hl + px * ht, cy + uy * hl + py * ht };
	q[2] = (SDL_FPoint) { cx - ux * hl + px * ht, cy - uy * hl + py * ht };
	q[3] = (SDL_FPoint) { cx - ux * hl - px * ht, cy - uy * hl - py * ht };
}
static void mix_quad(const SDL_FPoint a[4], const SDL_FPoint b[4], float k, SDL_FPoint q[4]) {
	for (int i = 0; i < 4; ++i) q[i] = (SDL_FPoint) { lerpf(a[i].x, b[i].x, k), lerpf(a[i].y, b[i].y, k) };
}

/* the underline as drawn on the list (in the plane): its four corners,
 * false with no logo shown */
static bool underline_quad(int scr, SDL_Rect logo, SDL_FPoint q[4]) {
	if (scr < 0 || scr >= nScreens || logo.w <= 0) return false;
	for (int i = 0; i < 4; ++i) {
		SDL_FPoint p = { logo.x + underline[i].x * logo.w / LOGO_W, logo.y + underline[i].y * logo.h / LOGO_H };
		q[i] = to_plane(scr, p);
	}
	return true;
}

/* The start's band leaves from a key, the one the game was started with (#170; the owner's pick,
 * Dec 19, 2026, and "one start animation everywhere": Continue's key or a save state's on a game's
 * page, the game's row or tile on the list), not from the logo's underline. Said just before wipe_start. */
static int keyScr = -1, keyNext = -1; /* (keyNext: said for the start to come) */
static SDL_Rect keyRect;
void wipe_from_key(int scr, SDL_Rect key) {
	keyNext = key.w > 0 ? scr : -1, keyRect = key;
}
bool wipe_key_out(void) {
	return kind == W_START && animate && keyScr >= 0;
}

/* The band before the wipe, k from 0 (the underline in the logo) to 1 (the
 * tall band at the left edge); held: past 1, its edge pulsing. */
static void band_before(float k, double held, SDL_FPoint q[4], SDL_Color* c) {
	SDL_Color ac = ui_accent_color(AC_SEL_MID);
	SDL_FPoint u[4];
	float pulse = held > 0 ? band_w() * 0.05f * (0.5f - 0.5f * cosf((float) held * 2 * (float) M_PI / 1.2f)) : 0;
	SDL_FPoint t[4];
	tall(0, pulse, t);
	if (keyScr >= 0 && keyScr < nScreens) {
		/* (the key grows into the band, in the player's Color all the way) */
		SDL_FPoint kq[4] = { to_plane(keyScr, (SDL_FPoint) { keyRect.x, keyRect.y }), to_plane(keyScr, (SDL_FPoint) { keyRect.x + keyRect.w, keyRect.y }),
		                     to_plane(keyScr, (SDL_FPoint) { keyRect.x + keyRect.w, keyRect.y + keyRect.h }), to_plane(keyScr, (SDL_FPoint) { keyRect.x, keyRect.y + keyRect.h }) };
		mix_quad(kq, t, ease(k), q);
		*c = ac;
		return;
	}
	if (!underline_quad(barScr, barLogo, u)) {
		/* no logo: the band comes in from the left edge on its own */
		tall(-(band_w() + over() * LEAN * 2 + planeH * LEAN) * (1 - ease(k)), pulse, q);
		*c = ac;
		return;
	}
	*c = mix_color(LOGO_RED, ac, ease(k * 2));
	float split = turning ? 0.69f : 0.62f; /* (the fall; the rest the change into the band) */
	float uyc = (u[0].y + u[3].y) / 2;
	if (!turning) {
		/* drops flat to low on its screen, then skews into the band */
		Place* pl = &place[barScr];
		float drop = pl->y0 + screens[barScr].rect.h * pl->mm * (980.f / 1080.f) - uyc;
		/* (and crosses to the left edge as it falls, where it starts from a logo on the right) */
		float ucx = (u[0].x + u[1].x + u[2].x + u[3].x) / 4, len = (u[1].x - u[0].x + u[2].x - u[3].x) / 2;
		float across = SDL_min(0.f, planeL + band_w() * 0.1f + len / 2 - (uyc + drop - planeH / 2) * LEAN - ucx);
		if (k < split) {
			float f = k / split, d = drop * ease_in(f), x = across * ease(f);
			for (int i = 0; i < 4; ++i) q[i] = (SDL_FPoint) { u[i].x + x, u[i].y + d };
		} else {
			SDL_FPoint dropped[4];
			for (int i = 0; i < 4; ++i) dropped[i] = (SDL_FPoint) { u[i].x + across, u[i].y + drop };
			mix_quad(dropped, t, ease((k - split) / (1 - split)), q);
		}
		return;
	}
	/* turns to the band's slant as it falls, drifting to the left edge, then stretches into the band */
	float bcx = (u[0].x + u[1].x + u[2].x + u[3].x) / 4, len = (u[1].x - u[0].x + u[2].x - u[3].x) / 2, th = u[3].y - u[0].y;
	/* (it lands low on its own screen, on the band's middle line: the
	 * plane's middle is in the gap between the screens) */
	Place* pl = &place[barScr];
	float ecy = pl->y0 + screens[barScr].rect.h * pl->mm * 0.8f;
	float ecx = planeL + band_w() / 2 - (ecy - planeH / 2) * LEAN;
	const float slant = (float) M_PI / 2 - 12 * (float) M_PI / 180;
	if (k < split) {
		float f = k / split;
		bar_at(lerpf(bcx, ecx, ease(f)), lerpf(uyc, ecy, ease_in(f)), len, th, slant * ease(f), q);
	} else {
		SDL_FPoint turned[4];
		bar_at(ecx, ecy, len, th, slant, turned);
		mix_quad(turned, t, ease((k - split) / (1 - split)), q);
	}
}

/* how far the band has gone in the wipe (k 0 to 1): off the right edge at 1 */
static float wipe_dx(float k) {
	/* (gone: its left edge past each screen's right edge, at that screen's
	 * bottom, where the lean puts it furthest left) */
	float end = 0;
	for (int s = 0; s < nScreens && s < 2; ++s) {
		float right = place[s].x0 + screens[s].rect.w * place[s].mm, bottom = place[s].y0 + screens[s].rect.h * place[s].mm;
		end = SDL_max(end, right - planeL + (bottom - planeH / 2) * LEAN);
	}
	return end * ease(k);
}

/* ---- the logo's picture without its underline */
SDL_Surface* wipe_bare_logo(bool light) {
	const BrandImage* b = &brandImages[light ? BRAND_LOGO_LIGHT : BRAND_LOGO];
	SDL_Surface* s = image_load_mem(b->png, b->size);
	SDL_Surface* c = s ? SDL_ConvertSurfaceFormat(s, SDL_PIXELFORMAT_RGBA32, 0) : NULL;
	if (s) SDL_FreeSurface(s);
	if (!c) return NULL;
	float ky = c->h / LOGO_H, kx = c->w / LOGO_W;
	int y0 = (int) (556 * ky), y1 = (int) ceilf(626 * ky), x1 = (int) ceilf(1190 * kx);
	for (int y = SDL_max(0, y0); y < SDL_min(c->h, y1); ++y) {
		Uint8* p = (Uint8*) c->pixels + (size_t) y * c->pitch;
		for (int x = 0; x < SDL_min(c->w, x1); ++x) p[x * 4 + 3] = 0;
	}
	return c;
}

void wipe_brand_at(int screen, SDL_Rect logo) {
	brandScr = screen, brandRect = logo;
}
bool wipe_brand_where(int* screen, SDL_Rect* logo) {
	*screen = brandScr, *logo = brandRect;
	return brandScr >= 0;
}
bool wipe_brand_bare(void) {
	if (kind == W_START) return snapDue && keyScr < 0 && !console; /* (a console's start leaves the logo whole) */
	return kind == W_CLOSE && animate && !console;
}

/* ---- frame times (the log's "frames:" lines, device runs): each frame
 * drawn, the time since the one before; late, half a refresh over */
typedef struct {
	Uint64 last;
	int n, late;
	double sum, worst;
} FrameStat;
static FrameStat fsBefore, fsWipe, fsClose, fsExit;
static double frame_period(void);
/* (a late frame said with where the animation was: what moved, what stood still) */
static const char* fsWhere;
static void fs_note(FrameStat* f) {
	Uint64 n = SDL_GetPerformanceCounter();
	if (f->last) {
		double ms = (double) (n - f->last) * 1000.0 / SDL_GetPerformanceFrequency();
		f->sum += ms, ++f->n;
		if (ms > f->worst) f->worst = ms;
		if (ms > frame_period() * 1000.0 * 1.5) {
			if (++f->late <= 6) fprintf(stderr, "frames: late, %.1f ms, %s\n", ms, fsWhere ? fsWhere : "");
		}
	}
	f->last = n;
}
static void fs_report(FrameStat* f, const char* what) {
	if (f->n) {
		fprintf(stderr, "frames: %s, %d drawn for a %.0f Hz display, %.1f ms apart on average, worst %.1f ms, %d late\n", what, f->n + 1,
		        1.0 / frame_period(), f->sum / f->n, f->worst, f->late);
	}
	memset(f, 0, sizeof *f);
}

static void free_snaps(void) {
	for (int s = 0; s < 2; ++s) ui_free_image(snap[s]);
}
static void anim_sync(bool on);

/* The logo as from a frontend, or where the list hasn't drawn one: the top
 * left (always: the owner, Dec 11, 2026) at Settings' size (Off: no height) */
static SDL_Rect logo_place(const Config* c, int scr) {
	float px = ui_px(scr);
	int m = (int) (px * 6), full = (int) (px * 18 * 3 / 2);
	int h = config_brand_on(c) ? (int) (full * 4 / 5 * SDL_clamp(c->sgdbBrandSize, 0, 100) / 100) : 0;
	return (SDL_Rect) { m, c->sgdbBrandSize < 100 ? m : m + SDL_max(0, (full - h) / 2), (int) (h * LOGO_W / LOGO_H), h };
}
/* RetroDS's logo stays over a game's console, where the list has it (the
 * owner, Dec 28, 2026: "we need that around still") */
static SDL_Texture* logoTex[2];
static int logoW, logoH;
static void logo_over_console(Uint8 alpha) {
	SDL_Rect at = brandScr == 0 ? brandRect : logo_place(wcfg, 0);
	if (!config_brand_on(wcfg) || at.h <= 0 || !alpha) return;
	if (!logoTex[0] && !logoTex[1]) ui_load_brand(BRAND_LOGO, logoTex, &logoW, &logoH);
	if (logoTex[0] || logoTex[1]) ui_image_alpha(0, logoTex, logoW, logoH, "stretch", &at, alpha);
}
static void finish(void) {
	anim_sync(false);
	kind = W_IDLE;
	if (console) console_launch_end(), ui_free_image(logoTex);
	console = false;
	keyScr = -1;
	free_snaps();
	brandBare = false;
}

static void lengths(bool start) {
	pre = PRE_LEN, wipeLen = WIPE_LEN;
	fade = start && !fromList ? FADE_LEN : 0;
}

/* which way this time: at random (a test picks with RETRODS_WIPE_WAY=turn or drop) */
static bool pick_turning(Config* c) {
	static bool seeded;
	if (!seeded) seeded = true, srand((unsigned) time(NULL) ^ (unsigned) SDL_GetPerformanceCounter());
	const char* w = getenv("RETRODS_WIPE_WAY");
	if (c->startAnimTest && w) return !strcmp(w, "turn");
	return rand() & 1;
}

static bool scripted_off(Config* c) {
	return ui_scripted() && !c->startAnimTest;
}

bool wipe_logo_out(void) {
	return console && kind == W_START && snapDue && console_launch_glides();
}
void wipe_start(Config* c, const char* rom, bool list) {
	wipe_start_code(c, rom, NULL, list);
}
void wipe_start_code(Config* c, const char* rom, const char* code, bool list) {
	finish();
	console = false;
	wcfg = c;
	fromList = list;
	const char* base = strrchr(rom, '/') ? strrchr(rom, '/') + 1 : rom;
	snprintf(romName, sizeof romName, "%s", base);
	snprintf(gameRom, sizeof gameRom, "%s", rom), snprintf(gameCode, sizeof gameCode, "%s", code ? code : "");
	t0 = ui_clock(), drawnSince = 0;
	pressReal = SDL_GetPerformanceCounter();
	timed = true;
	openMs = 0;
	animate = strcmp(c->startAnim, "none") && !scripted_off(c) && nScreens >= 1;
	kind = W_START;
	wipeAt = -1, warmed = pulsing = false;
	turning = pick_turning(c);
	keyScr = list ? keyNext : -1, keyNext = -1; /* (the key it was started with, said just before) */
	plane_update();
	lengths(true);
	snapDue = animate && list;
	barScr = -1;
	if (animate && console_launch_begin(c, rom, code, list)) {
		console = true, keyScr = -1, fade = 0, pre = console_launch_wipe_at(), wipeLen = 0.7;
		fprintf(stderr, "start: %s, %.2f s, then the band\n", console_launch_glides() ? "the game's console" : "the game's disc or cartridge", pre);
		return;
	}
	if (animate && !list) {
		/* from a frontend: black, the logo at the top left (always: the owner,
		 * Dec 11, 2026) at Settings' size (Off: none) */
		int scr = 0;
		SDL_Rect logo = logo_place(c, scr);
		int h = logo.h;
		SDL_Rect r = screens[scr].rect;
		SDL_Surface* pic = SDL_CreateRGBSurfaceWithFormat(0, r.w, r.h, 32, SDL_PIXELFORMAT_RGBA32);
		SDL_Surface* s = h > 0 ? wipe_bare_logo(false) : NULL;
		if (pic) {
			/* (kept as the list's picture is: black, the logo without its underline) */
			SDL_FillRect(pic, NULL, SDL_MapRGBA(pic->format, 0, 0, 0, 255));
			if (s) {
				barScr = scr, barLogo = (SDL_Rect) { logo.x, logo.y, s->w * h / s->h, h };
				SDL_SetSurfaceBlendMode(s, SDL_BLENDMODE_BLEND);
				SDL_BlitScaled(s, NULL, pic, &barLogo);
			}
			ui_load_surface(pic, snap[scr], &snapW[scr], &snapH[scr], true);
		}
		if (s) SDL_FreeSurface(s);
	}
	if (animate) fprintf(stderr, "start: the band, %s, %.2f s to the band and %.2f s wiping\n", keyScr >= 0 ? "from the key pressed" : turning ? "drop and turn" : "drop, then skew", pre, wipeLen);
}

bool wipe_snapshot_due(void) {
	return kind == W_START && snapDue;
}

void wipe_snapshot(void) {
	if (!snapDue) return;
	snapDue = false;
	for (int s = 0; s < nScreens && s < 2; ++s) ui_snapshot_screen(s, snap[s], &snapW[s], &snapH[s]);
	barScr = brandScr, barLogo = brandRect;
	if (keyScr >= 0) barScr = -1; /* (the band leaves from a key: no underline leaves the logo) */
	t0 = ui_clock(), drawnSince = 0; /* (the fall starts from the picture kept) */
}

void wipe_cancel(void) {
	if (kind == W_START) finish();
}

bool wipe_active(void) {
	return kind != W_IDLE && animate;
}

bool wipe_speaks(void) {
	return kind == W_START && animate && console;
}

/* the start, until the wipe: the kept list (or black and the logo), the band */
void wipe_draw_full(void) {
	if (kind != W_START || !animate) return;
	fs_note(&fsBefore);
	++drawnSince;
	plane_update();
	/* (a console's first frame also hands it to the GPU, the list still standing there: its clock starts after) */
	if (console && drawnSince <= 2) t0 = ui_clock();
	double t = now_s();
	/* (from a frontend, the logo fades in: its picture over black) */
	Uint8 a = fade > 0 ? (Uint8) (255 * ease((float) (t / fade))) : 255;
	if (console) a = (Uint8) (255 * console_launch_list(t));
	for (int s = 0; s < nScreens && s < 2; ++s) {
		SDL_Rect r = screens[s].rect;
		ui_fill(s, (SDL_Rect) { 0, 0, r.w, r.h }, (SDL_Color) { 0, 0, 0, 255 });
		/* (the screen without the console: the list fades out slowly, or it's black for seconds) */
		Uint8 k = console && s ? (Uint8) (255 * console_launch_below(t)) : a;
		if (snap[s][0] || snap[s][1]) ui_image_alpha(s, snap[s], snapW[s], snapH[s], "stretch", &(SDL_Rect) { 0, 0, r.w, r.h }, k);
	}
	if (console) {
		static char at[48];
		snprintf(at, sizeof at, "the console at %.2f s", t);
		fsWhere = at;
		console_launch_draw(t, NULL);
		logo_over_console(255);
		return;
	}
	double k = (t - fade) / pre;
	SDL_FPoint q[4];
	SDL_Color c;
	if (k < 0) {
		/* (fading in: the underline still in the logo) */
		SDL_FPoint u[4];
		if (underline_quad(barScr, barLogo, u)) {
			c = LOGO_RED;
			c.a = (Uint8) (255 * ease((float) (t / fade)));
			quad_on_screens(u, c);
		}
		return;
	}
	static char where[64];
	snprintf(where, sizeof where, k < 0 ? "the logo fading in" : k < 1 ? "the band moving (%.0f%% there)" : "the band standing at the left edge", k * 100);
	fsWhere = where;
	band_before((float) SDL_min(k, 1.0), k > 1 && pulsing ? (t - fade - pre) : 0, q, &c);
	quad_on_screens(q, c);
}

/* a frame of the start now, presented; with a script, its tick goes on
 * (tick: not while the core opens, whose length isn't the same twice) */
static void frame_ticked(bool tick) {
	Pointer p;
	if (!ui_events()) uiQuit = 1;
	while (ui_next_pointer(&p)) {
	}
	if (tick && ui_scripted()) ui_tick();
	ui_clear();
	wipe_draw_full();
	const char* sp = ui_script_shot_png();
	if (sp) fprintf(stderr, "script: shot %s %s (the game's start)\n", sp, ui_screenshot_stacked(sp) ? "saved" : "FAILED");
	ui_present();
}
static void frame(void) {
	frame_ticked(true);
}
static double frame_period(void) {
	double hz = nScreens ? ui_display_hz(screens[0].view) : 0;
	return 1.0 / (hz >= 30 ? hz : 60);
}
static void sleep_until(Uint64 at) {
	Uint64 n = SDL_GetPerformanceCounter();
	if (at <= n) return;
	double s = (double) (at - n) / SDL_GetPerformanceFrequency();
	struct timespec ts = { 0, (long) (s * 1e9) };
	nanosleep(&ts, NULL);
}
/* the tests' clock (RETRODS_SYNC: a game frame a tick): no waiting for real time */
static bool test_clock(void) {
	static int sync = -1;
	if (sync < 0) sync = getenv("RETRODS_SYNC") && atoi(getenv("RETRODS_SYNC"));
	return sync;
}
/* An animation frame's wait, after its present: in step with the top
 * screen's refresh (the game activity's: the second display's window can't
 * wait for one), as the play loop presents; where the present didn't wait
 * (no vsync), the rest of a refresh by the clock. Off again with
 * anim_sync(false) for the game list, which doesn't. */
static bool synced;
static void anim_sync(bool on) {
	if (on == synced) return;
	synced = on;
	ui_sync_view(on && nScreens ? screens[0].view : -1, 1);
}
static void frame_wait(Uint64* last) {
	Uint64 n = SDL_GetPerformanceCounter(), per = (Uint64) (frame_period() * SDL_GetPerformanceFrequency());
	if (!test_clock() && *last && n - *last < per * 6 / 10) sleep_until(*last + per), n = SDL_GetPerformanceCounter();
	*last = n;
}

static Uint64 nextFrame;
void wipe_pump(void) {
	if (kind != W_START || !animate) return;
	Uint64 n = SDL_GetPerformanceCounter();
	if (n < nextFrame && !ui_scripted()) return;
	frame();
	nextFrame = SDL_GetPerformanceCounter() + (Uint64) (frame_period() * SDL_GetPerformanceFrequency() * 0.9);
}

typedef struct {
	Emu* e;
	const char* rom;
	const char* sav;
	bool ok;
	volatile bool done;
} OpenJob;
static void* open_thread(void* arg) {
	OpenJob* j = arg;
	j->ok = emu_open(j->e, j->rom, j->sav, true);
	__atomic_store_n(&j->done, true, __ATOMIC_RELEASE);
	return NULL;
}

bool wipe_emu_open(Emu* e, const char* rom, const char* savePath) {
	Uint64 a = SDL_GetPerformanceCounter();
	bool ok;
	pthread_t th;
	OpenJob j = { e, rom, savePath, false, false };
	if (kind == W_START && animate && pthread_create(&th, NULL, open_thread, &j) == 0) {
		Uint64 last = 0;
		anim_sync(true);
		/* (reading the screens back and the list's hand-over to the game held
		 * the first frames: none of the fall drawn yet, it starts from here) */
		if (!drawnSince) t0 = ui_clock();
		pulsing = true;
		while (!__atomic_load_n(&j.done, __ATOMIC_ACQUIRE)) {
			frame_ticked(false);
			frame_wait(&last);
		}
		pulsing = false;
		/* the band's fall and change played out before the game's
		 * main-thread start (its logo, its second screen, its state, the
		 * sound): a frame those hold up is one where the band stands still
		 * at the left edge, not one where it moves */
		while (now_s() < fade + pre && !uiQuit) {
			frame_ticked(true);
			frame_wait(&last);
		}
		pthread_join(th, NULL);
		ok = j.ok;
		nextFrame = last + (Uint64) (frame_period() * SDL_GetPerformanceFrequency() * 0.9);
	} else {
		ok = emu_open(e, rom, savePath, true);
	}
	openMs = (double) (SDL_GetPerformanceCounter() - a) * 1000.0 / SDL_GetPerformanceFrequency();
	if (!ok && kind == W_START) finish();
	return ok;
}

typedef struct {
	void (*work)(void*);
	void* arg;
	volatile bool done;
} BesideJob;
static void* beside_thread(void* arg) {
	BesideJob* j = arg;
	j->work(j->arg);
	__atomic_store_n(&j->done, true, __ATOMIC_RELEASE);
	return NULL;
}
void wipe_beside(void (*work)(void*), void* arg) {
	pthread_t th;
	BesideJob j = { work, arg, false };
	/* (a test's clock goes by its frames: the same number of them every time) */
	if (kind != W_START || !animate || test_clock() || pthread_create(&th, NULL, beside_thread, &j)) {
		work(arg);
		return;
	}
	Uint64 last = 0;
	while (!__atomic_load_n(&j.done, __ATOMIC_ACQUIRE)) {
		frame();
		frame_wait(&last);
	}
	pthread_join(th, NULL);
}

void wipe_wait_band(void) {
	if (kind != W_START) return;
	if (timed) {
		/* the game is loaded (its first frame next): the load's length from
		 * the press, the band's wait not in it */
		timed = false;
		double ms = (double) (SDL_GetPerformanceCounter() - pressReal) * 1000.0 / SDL_GetPerformanceFrequency();
		fprintf(stderr, "start: %s loaded %.0f ms after it was chosen (the core opened in %.0f ms)\n", romName, ms, openMs);
	}
	if (!animate) return;
	Uint64 last = 0;
	anim_sync(true);
	/* (a game's own voice, #263: its last words fall in the wipe) */
	do { /* (one at least: what's before it and the game's first frame aren't one long stop) */
		frame();
		frame_wait(&last);
	} while ((now_s() < fade + pre || startvoice_holds(wipeLen)) && !uiQuit);
}

/* the console, or its disc alone, going on right of the band (a still picture of it
 * here stopped a spinning disc dead: the owner, Dec 28, 2026), RetroDS's logo with it */
static void console_beside(double t, SDL_FPoint top, SDL_FPoint bottom) {
	SDL_Rect r = screens[0].rect;
	SDL_FPoint a = to_screen(0, top), b = to_screen(0, bottom);
	float per = (b.x - a.x) / (b.y - a.y), x0 = a.x - a.y * per; /* the edge at the screen's top */
	const float cut[2] = { x0 / r.w, (x0 + r.h * per) / r.w };
	console_launch_draw(t, cut);
	SDL_Rect at = brandScr == 0 ? brandRect : logo_place(wcfg, 0);
	for (int y = at.y; y < at.y + at.h; y += STRIP) {
		int x = SDL_max(0, (int) (x0 + (y + STRIP) * per));
		if (x >= at.x + at.w) continue;
		ui_clip(0, &(SDL_Rect) { x, y, r.w - x, SDL_min(STRIP, at.y + at.h - y) });
		logo_over_console(255);
	}
	ui_clip(0, NULL);
}

/* The wipe over the game's first frame (held: the game starts when the
 * band's gone), at the display's rate: each frame draw() draws the game,
 * then the band and the list right of it. Ends with the plain game drawn,
 * not yet presented. */
static bool wipe_over_game(void) {
	fsWhere = "the wipe";
	double t = now_s();
	if (wipeAt < 0 && warmed) wipeAt = t;
	/* (the first frame with the game behind: its textures' first use, the
	 * band still; the wipe's clock starts at the next) */
	if (!warmed) warmed = true, fs_note(&fsBefore), fsWipe.last = fsBefore.last, fs_report(&fsBefore, "the start, until the wipe");
	else fs_note(&fsWipe);
	float k = wipeAt < 0 ? 0 : (float) ((t - wipeAt) / wipeLen);
	if (k >= 1) {
		fs_report(&fsWipe, "the start's wipe");
		finish();
		return false;
	}
	plane_update();
	SDL_FPoint b[4];
	/* (after a console the band comes in from off the left edge; else it stands there) */
	float in = console ? band_w() + (over() + planeH) * LEAN * 1.5f : 0;
	tall(wipe_dx(k) - in * (1 - ease(k)), 0, b);
	snapsBlack = console;
	snap_beside(b[1], b[2], true); /* (what's still the list: right of the band) */
	snapsBlack = false;
	if (console) console_beside(t, b[1], b[2]);
	quad_on_screens(b, console ? console_launch_color() : ui_accent_color(AC_SEL_MID));
	return true;
}

bool wipe_wipe_due(void) {
	if (kind != W_START) return false;
	if (!animate) {
		finish();
		return false;
	}
	return true;
}

void wipe_play_over_game(void (*draw)(void)) {
	Uint64 last = 0;
	anim_sync(true);
	for (;;) {
		Pointer p;
		if (!ui_events()) uiQuit = 1;
		while (ui_next_pointer(&p)) {
		}
		ui_clear();
		draw();
		if (!wipe_over_game() || uiQuit) return;
		const char* sp = ui_script_shot_png();
		if (sp) fprintf(stderr, "script: shot %s %s (the game's start)\n", sp, ui_screenshot_stacked(sp) ? "saved" : "FAILED");
		ui_present();
		if (ui_scripted()) ui_tick();
		frame_wait(&last);
	}
}

void wipe_pace(void) {
	static Uint64 last;
	anim_sync(true);
	frame_wait(&last);
}

/* ---- closing a game */
void wipe_close(Config* c) {
	finish();
	wcfg = c;
	animate = strcmp(c->startAnim, "none") && !scripted_off(c);
	if (!animate) return;
	fromList = true;
	turning = pick_turning(c);
	lengths(false);
	for (int s = 0; s < nScreens && s < 2; ++s) ui_snapshot_screen(s, snap[s], &snapW[s], &snapH[s]);
	kind = W_CLOSE;
	t0 = 0; /* (from the list's first frame) */
	drawnSince = 0, rushAt = -1;
	if (console_launch_close(c, gameRom, gameCode)) {
		console = true, wipeLen = CONSOLE_WIPE;
		fprintf(stderr, "close: the band back to %s, %.2f s in all\n", console_launch_glides() ? "the game's console" : "the game's disc or cartridge", console_launch_close_len());
		return;
	}
	fprintf(stderr, "close: the band back, %s\n", turning ? "turning" : "skewing");
}

/* the game's console: the band goes back over it, off the left edge; what the
 * start did is undone, and the console spins away to the list, which can be
 * used all the while */
static void close_console(void) {
	/* (its first frames, the game's picture still standing: the GPU is given what it needs,
	 * and the list's art is made; it moves once two in a row came on time, 0.4 s at most) */
	static Uint64 last;
	static int steady; /* frames on time in a row */
	static bool moving;
	if (!drawnSince) steady = 0, moving = false;
	++drawnSince;
	Uint64 n = SDL_GetPerformanceCounter();
	steady = (double) (n - last) / SDL_GetPerformanceFrequency() < frame_period() * 1.25 ? steady + 1 : 0;
	last = n;
	if (!moving) {
		t0 = ui_clock();
		moving = drawnSince > 2 && (steady >= 2 || drawnSince > 24 || test_clock());
	}
	double t = now_s();
	static char at[48];
	snprintf(at, sizeof at, "closing, %.2f s", t);
	fsWhere = at;
	if (t > wipeLen && rushAt < 0)
		for (int b = 0; b < B_COUNT; ++b)
			if (btn_pressed(b)) rushAt = t;
	float rush = rushAt < 0 ? 0 : (float) ((t - rushAt) / 0.25);
	if (t >= console_launch_close_len() || rush >= 1) {
		fs_report(&fsClose, "closing a game (the list's frames)");
		finish();
		return;
	}
	console_launch_close_draw(t, rush);
	/* (the light theme's list has a logo of its own to come back to) */
	logo_over_console(ui_theme_light() ? (Uint8) (255 * (1 - console_launch_close_list(t)) * (1 - ease(rush))) : 255);
	if (t >= wipeLen) return;
	SDL_FPoint b[4];
	float k = 1 - (float) (t / wipeLen), out = band_w() + (over() + planeH) * LEAN * 1.5f;
	tall(wipe_dx(k) - out * (1 - ease(k)), 0, b);
	snap_beside(b[0], b[3], false);
	quad_on_screens(b, console_launch_color());
}

void wipe_draw_over_list(void) {
	if (kind != W_CLOSE) return;
	if (!t0) t0 = ui_clock();
	fs_note(&fsClose);
	plane_update();
	if (console) {
		close_console();
		return;
	}
	double t = now_s();
	SDL_Color ac = ui_accent_color(AC_SEL_MID);
	if (t < wipeLen) {
		/* the band wipes back, right to left: the game left of it */
		SDL_FPoint b[4];
		tall(wipe_dx(1 - (float) (t / wipeLen)), 0, b);
		snap_beside(b[0], b[3], false);
		quad_on_screens(b, ac);
		return;
	}
	double k = 1 - (t - wipeLen) / pre;
	if (k <= 0) {
		fs_report(&fsClose, "closing a game (the list's frames)");
		finish();
		return;
	}
	/* then back into the logo where the list draws it (or out at the left, with none) */
	barScr = brandScr, barLogo = brandRect;
	SDL_FPoint q[4];
	SDL_Color c;
	band_before((float) k, 0, q, &c);
	quad_on_screens(q, c);
}

/* ---- the setup's end: the band wipes it away, left to right, the game list behind */
#define SETUP_END_S 1.0 /* (the owner, Dec 13, 2026: "1 s in all") */
void wipe_setup_end(Config* c, void (*draw)(void)) {
	wipe_band_across(c, draw, "setup: done, the band wipes it away to the game list");
}

bool wipe_band_across(Config* c, void (*draw)(void), const char* line) {
	if (!strcmp(c->startAnim, "none") || scripted_off(c) || !nScreens) return false;
	finish();
	wcfg = c;
	fromList = true;
	for (int s = 0; s < nScreens && s < 2; ++s) ui_snapshot_screen(s, snap[s], &snapW[s], &snapH[s]);
	fprintf(stderr, "%s\n", line);
	plane_update();
	/* from the left edge, where a game's start has the band standing (shown at once, the owner,
	 * Dec 13, 2026), to off the right edge, in a second */
	float from = wipe_dx(0), to = wipe_dx(1);
	double len = SETUP_END_S;
	Uint64 start = ui_clock(), last = 0;
	anim_sync(true);
	for (;;) {
		double t = (double) (ui_clock() - start) / SDL_GetPerformanceFrequency();
		if (t > len) break;
		if (!ui_events()) uiQuit = 1;
		if (ui_scripted()) ui_tick();
		ui_clear();
		draw();
		SDL_FPoint b[4];
		tall(lerpf(from, to, ease((float) (t / len))), 0, b);
		snap_beside(b[1], b[2], true); /* (the setup, right of the band; the list left of it) */
		quad_on_screens(b, ui_accent_color(AC_SEL_MID));
		const char* sp = ui_script_shot_png();
		if (sp) fprintf(stderr, "script: shot %s %s (the band across)\n", sp, ui_screenshot_stacked(sp) ? "saved" : "FAILED");
		ui_present();
		frame_wait(&last);
	}
	free_snaps();
	anim_sync(false);
	return true;
}

/* ---- closing RetroDS: the band wipes it away, right to left */
void wipe_exit(Config* c) {
	if (!strcmp(c->startAnim, "none") || scripted_off(c) || !nScreens) return;
	finish();
	wcfg = c;
	fromList = true;
	lengths(false);
	for (int s = 0; s < nScreens && s < 2; ++s) ui_snapshot_screen(s, snap[s], &snapW[s], &snapH[s]);
	fprintf(stderr, "closing: the band wipes RetroDS away\n");
	plane_update();
	/* from off the right edge to off the left one, at the wipe's speed */
	float from = wipe_dx(1), to = -(band_w() + (over() + planeH) * LEAN * 1.5f);
	double len = wipeLen * (from - to) / from;
	Uint64 start = ui_clock(), last = 0;
	anim_sync(true);
	for (;;) {
		double t = (double) (ui_clock() - start) / SDL_GetPerformanceFrequency();
		if (t > len) break;
		fs_note(&fsExit);
		if (!ui_events()) uiQuit = 1;
		if (ui_scripted()) ui_tick();
		ui_clear();
		SDL_FPoint b[4];
		tall(lerpf(from, to, ease((float) (t / len))), 0, b);
		for (int s = 0; s < nScreens && s < 2; ++s) {
			SDL_Rect r = screens[s].rect;
			ui_fill(s, (SDL_Rect) { 0, 0, r.w, r.h }, (SDL_Color) { 0, 0, 0, 255 });
		}
		snap_beside(b[0], b[3], false); /* (what was there, left of the band; black behind it) */
		quad_on_screens(b, ui_accent_color(AC_SEL_MID));
		const char* sp = ui_script_shot_png();
		if (sp) fprintf(stderr, "script: shot %s %s (closing RetroDS)\n", sp, ui_screenshot_stacked(sp) ? "saved" : "FAILED");
		ui_present();
		frame_wait(&last);
	}
	fs_report(&fsExit, "closing RetroDS");
	free_snaps();
	ui_clear();
	ui_present();
}
