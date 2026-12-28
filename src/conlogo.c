/* The consoles' own logos: see conlogo.h. */
#include "conlogo.h"
#include "consoles.h"
#include "http.h"
#include "paths.h"
#include "ui.h"

#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

SDL_Surface* image_load(const char* path); /* image.c */
SDL_Surface* image_scaled(const SDL_Surface* s, SDL_Rect from, int w, int h);

#define UA "RetroDS/" RETRODS_VERSION
#define SERVER "https://commons.wikimedia.org/wiki/Special:FilePath"
#define FETCH_W 960 /* (one of the widths Wikimedia keeps ready) */

/* the pictures there: a console's logo, or its two parts */
static const struct {
	int console;
	const char *kept, *file;
} pictures[] = {
	{ CONSOLE_SNES, "snes", "Super_Nintendo_Entertainment_System_logo.svg" },
	{ CONSOLE_PSX, "psx-symbol", "Playstation_logo_colour.svg" },
	{ CONSOLE_PSX, "psx-name", "PlayStation_wordmark_(1994-2009).svg" },
	{ CONSOLE_DC, "dreamcast", "Dreamcast_logo_NTSC.svg" },
	{ CONSOLE_XBOX, "xbox", "Vectorial_Xbox_logo.svg" },
};

enum { NOT_ASKED, ASKED, READY, NONE };
static pthread_mutex_t L = PTHREAD_MUTEX_INITIALIZER;
static int state[CONSOLE_COUNT];
static SDL_Surface* logo[CONSOLE_COUNT]; /* made ready: its marks beside each other */
static bool running, on;
static char dir[1100], server[200];

/* ---- made ready */
static Uint32* px_at(const SDL_Surface* s, int x, int y) {
	return (Uint32*) ((Uint8*) s->pixels + y * s->pitch) + x;
}
static bool ink_in(const SDL_Surface* s, int x0, int x1, int y0, int y1) {
	for (int y = y0; y < y1; ++y)
		for (int x = x0; x < x1; ++x)
			if (*px_at(s, x, y) >> 24 > 40) return true;
	return false;
}
/* the part of r with anything in it */
static SDL_Rect outline(const SDL_Surface* s, SDL_Rect r) {
	while (r.h > 1 && !ink_in(s, r.x, r.x + r.w, r.y, r.y + 1)) ++r.y, --r.h;
	while (r.h > 1 && !ink_in(s, r.x, r.x + r.w, r.y + r.h - 1, r.y + r.h)) --r.h;
	while (r.w > 1 && !ink_in(s, r.x, r.x + 1, r.y, r.y + r.h)) ++r.x, --r.w;
	while (r.w > 1 && !ink_in(s, r.x + r.w - 1, r.x + r.w, r.y, r.y + r.h)) --r.w;
	return r;
}
/* the same without the small (R) or TM at its right end */
static SDL_Rect without_mark(const SDL_Surface* s) {
	SDL_Rect all = outline(s, (SDL_Rect) { 0, 0, s->w, s->h });
	for (int i = 0; i < 2; ++i) {
		int x = all.x + all.w;
		while (x > all.x && ink_in(s, x - 1, x, all.y, all.y + all.h)) --x;
		SDL_Rect last = outline(s, (SDL_Rect) { x, all.y, all.x + all.w - x, all.h });
		if (x <= all.x || last.h * 10 > all.h * 3) break;
		all = outline(s, (SDL_Rect) { all.x, all.y, x - all.x, all.h });
	}
	return all;
}
/* a mark, and the name to its right: gap, top and the name's height in hundredths of the mark's height */
static SDL_Surface* beside(const SDL_Surface* mark, SDL_Rect m, const SDL_Surface* name, SDL_Rect n, int gap, int top, int high) {
	int h = 300, w = m.w * h / m.h, nh = h * high / 100, nw = n.w * nh / n.h;
	SDL_Surface* o = SDL_CreateRGBSurfaceWithFormat(0, w + h * gap / 100 + nw, h, 32, SDL_PIXELFORMAT_RGBA32);
	SDL_Surface* a = image_scaled(mark, m, w, h);
	SDL_Surface* b = image_scaled(name, n, nw, nh);
	if (o && a && b) {
		SDL_SetSurfaceBlendMode(a, SDL_BLENDMODE_NONE), SDL_SetSurfaceBlendMode(b, SDL_BLENDMODE_NONE);
		SDL_BlitSurface(a, NULL, o, &(SDL_Rect) { 0, 0, w, h });
		SDL_BlitSurface(b, NULL, o, &(SDL_Rect) { o->w - nw, h * top / 100, nw, nh });
	}
	SDL_FreeSurface(a), SDL_FreeSurface(b);
	return o;
}
static SDL_Surface* ready(int console, SDL_Surface* s[2]) {
	if (console == CONSOLE_PSX) {
		/* (its two pictures; the first is its symbol) */
		return beside(s[0], outline(s[0], (SDL_Rect) { 0, 0, s[0]->w, s[0]->h }), s[1], without_mark(s[1]), 15, 18, 62);
	}
	SDL_Rect r = console == CONSOLE_DC ? outline(s[0], (SDL_Rect) { 0, 0, s[0]->w, s[0]->h }) : without_mark(s[0]);
	if (console == CONSOLE_DC && r.h * 3 > r.w) {
		/* (the swirl over its name: beside it here, a tile is wide) */
		int y = r.y + r.h / 2;
		while (y < r.y + r.h && ink_in(s[0], r.x, r.x + r.w, y, y + 1)) ++y;
		SDL_Rect swirl = outline(s[0], (SDL_Rect) { r.x, r.y, r.w, y - r.y }), name = { r.x, y, r.w, r.y + r.h - y };
		if (name.h > 1) return beside(s[0], swirl, s[0], outline(s[0], name), 14, 24, 53);
	}
	return image_scaled(s[0], r, r.w, r.h);
}

/* ---- kept, and fetched */
static bool there(const char* path) {
	struct stat st;
	return stat(path, &st) == 0;
}
static bool none_known(const char* path) {
	char was[40] = "";
	FILE* f = fopen(path, "r");
	if (!f) return false;
	if (!fgets(was, sizeof was, f)) was[0] = 0;
	fclose(f);
	return !strncmp(was, RETRODS_VERSION "\n", sizeof(RETRODS_VERSION));
}
static SDL_Surface* picture(int i, bool fetch, const char* from) {
	char p[1200], none[1200], url[1200], err[200] = "";
	snprintf(p, sizeof p, "%s/%s.png", dir, pictures[i].kept);
	snprintf(none, sizeof none, "%s/%s.none", dir, pictures[i].kept);
	if (!there(p) && fetch && !none_known(none)) {
		mkdirs(dir);
		/* (not among the player's photos in Android's gallery) */
		snprintf(url, sizeof url, "%s/.nomedia", dir);
		FILE* hide = there(url) ? NULL : fopen(url, "w");
		if (hide) fclose(hide);
		snprintf(url, sizeof url, "%s/%s?width=%d", from, pictures[i].file, FETCH_W);
		int code = http_request(url, UA, NULL, 60, p, NULL, NULL, err, sizeof err, NULL);
		SDL_Surface* s = code / 100 == 2 ? image_load(p) : NULL;
		fprintf(stderr, "console logos: %s: %d%s%s%s\n", pictures[i].kept, code, err[0] ? ", " : "", err, code / 100 != 2 ? "" : s ? ", kept" : ", not a picture");
		if (s) return s;
		remove(p);
		/* (not there, or no picture: not asked for again by this version; no answer: when RetroDS next starts) */
		FILE* f = code / 100 == 2 || code == 404 || code == 410 ? fopen(none, "w") : NULL;
		if (f) fprintf(f, "%s\n", RETRODS_VERSION), fclose(f);
		return NULL;
	}
	return there(p) ? image_load(p) : NULL;
}

static void* worker(void* arg) {
	(void) arg;
	pthread_mutex_lock(&L);
	for (;;) {
		int c = 0;
		while (c < CONSOLE_COUNT && state[c] != ASKED) ++c;
		if (c == CONSOLE_COUNT) break;
		bool fetch = on;
		char from[200];
		snprintf(from, sizeof from, "%s", server);
		pthread_mutex_unlock(&L);
		SDL_Surface* s[2] = { NULL, NULL };
		int n = 0, want = 0;
		for (int i = 0; i < (int) SDL_arraysize(pictures); ++i) {
			if (pictures[i].console != c) continue;
			++want;
			if (n == want - 1 && (s[n] = picture(i, fetch, from))) ++n;
		}
		SDL_Surface* made = n == want ? ready(c, s) : NULL;
		SDL_FreeSurface(s[0]), SDL_FreeSurface(s[1]);
		pthread_mutex_lock(&L);
		logo[c] = made, state[c] = made ? READY : NONE;
	}
	running = false;
	pthread_mutex_unlock(&L);
	return NULL;
}

void conlogo_init(const Config* c) {
	const char* test = getenv("RETRODS_CONLOGO_URL"); /* (the tests' own server) */
	pthread_mutex_lock(&L);
	if (!dir[0]) snprintf(dir, sizeof dir, "%s/art/consoles", c->assetDir);
	snprintf(server, sizeof server, "%s", test ? test : SERVER);
	/* (a scripted run asks nobody for anything) */
	bool may = c->launchbox && (test || !ui_scripted());
	for (int i = 0; may && !on && i < CONSOLE_COUNT; ++i)
		if (state[i] == NONE) state[i] = NOT_ASKED;
	on = may;
	pthread_mutex_unlock(&L);
}

void conlogo_want(int console) {
	pthread_mutex_lock(&L);
	if (state[console] == NOT_ASKED) {
		state[console] = ASKED;
		pthread_t t;
		if (!running && (running = pthread_create(&t, NULL, worker, NULL) == 0)) pthread_detach(t);
		if (!running) state[console] = NONE;
	}
	pthread_mutex_unlock(&L);
}

/* ---- drawn */
enum { ON_DARK, ON_LIGHT, ON_COLOR, GROUNDS };
static struct {
	SDL_Texture* tex[2];
	int w, h, forW;
} drawn[CONSOLE_COUNT][GROUNDS];

/* the colors for what it's on: black words are white or nearly black; on its console's own color a
 * logo of one color is white (the PlayStation's keeps its four) */
static void ink_for(SDL_Surface* s, int console, int ground) {
	static const Uint8 xbox[2][3] = { { 146, 206, 42 }, { 94, 146, 20 } };
	for (int y = 0; y < s->h; ++y) {
		for (int x = 0; x < s->w; ++x) {
			Uint8* p = (Uint8*) px_at(s, x, y);
			bool words = p[0] < 70 && p[1] < 70 && p[2] < 70;
			if (words || (ground == ON_COLOR && console != CONSOLE_PSX)) {
				p[0] = p[1] = ground == ON_LIGHT ? 24 : 255, p[2] = ground == ON_LIGHT ? 30 : 255;
			} else if (console == CONSOLE_XBOX) {
				memcpy(p, xbox[ground == ON_LIGHT], 3);
			}
		}
	}
}

bool conlogo_draw(int screen, int console, SDL_Rect tile, bool lit, bool dark, Uint8 alpha) {
	pthread_mutex_lock(&L);
	SDL_Surface* s = state[console] == READY ? logo[console] : NULL; /* (never freed once it's there) */
	pthread_mutex_unlock(&L);
	if (!s) return false;
	static const int wide[CONSOLE_COUNT] = { 62, 74, 72, 56 }; /* (hundredths of a tile: they look alike in size) */
	int w = tile.w * wide[console] / 100, h = w * s->h / s->w;
	if (h > tile.h * 3 / 4) h = tile.h * 3 / 4, w = h * s->w / s->h;
	if (w < 1 || h < 1) return true;
	int ground = lit ? ON_COLOR : dark || !ui_theme_light() ? ON_DARK : ON_LIGHT;
	SDL_Texture** tex = drawn[console][ground].tex;
	if (drawn[console][ground].forW != w || !(tex[0] || tex[1])) {
		ui_free_image(tex);
		SDL_Surface* o = image_scaled(s, (SDL_Rect) { 0, 0, s->w, s->h }, w, h);
		if (!o) return false;
		ink_for(o, console, ground);
		if (!ui_load_surface(o, tex, &drawn[console][ground].w, &drawn[console][ground].h, true)) return false;
		drawn[console][ground].forW = w;
	}
	SDL_Rect at = { tile.x + (tile.w - w) / 2, tile.y + (tile.h - h) / 2, w, h };
	ui_image_alpha(screen, tex, drawn[console][ground].w, drawn[console][ground].h, "stretch", &at, alpha);
	return true;
}

void conlogo_free(void) {
	for (int c = 0; c < CONSOLE_COUNT; ++c)
		for (int g = 0; g < GROUNDS; ++g) ui_free_image(drawn[c][g].tex);
}
