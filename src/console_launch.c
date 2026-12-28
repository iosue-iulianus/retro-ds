/* The start animation with the game's console: see console_launch.h. */
#include "console_launch.h"
#include "con3d.h"
#include "console_pose.h"
#include "discset.h"
#include "gamepic.h"
#include "sgdb.h"
#include "system.h"
#include "ui.h"

#include <math.h>
#include <pthread.h>
#include <stdio.h>
#include <string.h>

SDL_Surface* image_load(const char* path); /* image.c */

static int kind = -1;
static bool reading;
static pthread_t reader;
static SDL_Texture* logoTex[2];
static int logoW, logoH;
/* the logo as the list last drew it */
static int fromScr = -1;
static SDL_Rect fromRect;
static char logoPath[1100];

static int kind_of(const char* rom) {
	const System* s = system_for_path(rom);
	if (!s) return -1;
	return s->id == SYS_DC ? CON_DREAMCAST : s->id == SYS_PSX ? CON_PLAYSTATION : s->id == SYS_SNES ? CON_SNES_US : -1;
}

bool console_launch_wanted(const Config* c, const char* rom) {
	if (!strcmp(c->startAnim, "off") || (ui_scripted() && !c->startAnimTest) || nScreens < 1) return false;
	return kind_of(rom) >= 0 && ui_con3d_can(0);
}

/* the game's own disc or label, or one made of its logo */
static char gameCode[64], gameRom[1100], logoFile[1100];
static char picCode[64], picRom[1100]; /* (whose picture: a game on more than one disc, the disc's that goes in or comes out, #259) */
static void load_picture(void) {
	bool cart = kind == CON_SNES_US, own = false;
	SDL_Surface* face = gamepic_load(picCode, picRom, logoFile, &own);
	SDL_Surface* fold = NULL;
	if (face && cart) {
		/* (the label's own top edge, on over the top of the cartridge) */
		fold = SDL_CreateRGBSurfaceWithFormat(0, face->w, 1, 32, SDL_PIXELFORMAT_RGBA32);
		if (fold) memcpy(fold->pixels, (Uint8*) face->pixels + face->pitch, (size_t) face->w * 4);
	}
	con3d_picture(face, fold);
	if (strcmp(picCode, gameCode)) fprintf(stderr, "console: the picture of the disc %s\n", picCode);
	fprintf(stderr, "console: the game's picture: %s\n", own ? "its own" : logoFile[0] ? "made of its logo" : "none");
	SDL_FreeSurface(face), SDL_FreeSurface(fold);
}

/* all that's slow and isn't the GPU's */
static void* read_thread(void* arg) {
	(void) arg;
	load_picture();
	con3d_read(kind);
	return NULL;
}
static bool begin(const Config* c, const char* rom, const char* code, bool closing) {
	console_launch_end();
	if (!console_launch_wanted(c, rom)) return false;
	kind = kind_of(rom);
	snprintf(gameCode, sizeof gameCode, "%s", code ? code : ""), snprintf(gameRom, sizeof gameRom, "%s", rom);
	snprintf(picCode, sizeof picCode, "%s", gameCode), snprintf(picRom, sizeof picRom, "%s", rom);
	const DiscSet* set = discset_of(rom);
	if (set) {
		int d = set->names ? discset_disc(set, rom) : closing ? discset_in(c, set) : discset_start(c, set);
		char dc[16];
		snprintf(picCode, sizeof picCode, "%s", discset_code(set, d, dc)), snprintf(picRom, sizeof picRom, "%s", set->path[d - 1]);
	}
	gamepic_init(c); /* (from a frontend: the list, which does, wasn't there) */
	/* (its logo, for one with no picture: the list's art, else the ROM's own) */
	if (!c->sgdbOn || !sgdb_logo_file(gameCode, logoFile, sizeof logoFile)) ui_logo_source(c, rom, gameCode, logoFile, sizeof logoFile);
	reading = pthread_create(&reader, NULL, read_thread, NULL) == 0;
	if (!reading) load_picture(); /* (con3d_draw reads the console itself) */
	return true;
}

bool console_launch_begin(const Config* c, const char* rom, const char* code) {
	if (!begin(c, rom, code, false)) return false;
	if (fromScr >= 0 && logoPath[0]) {
		SDL_Surface* s = image_load(logoPath);
		if (s) ui_load_surface(s, logoTex, &logoW, &logoH, true);
	}
	return true;
}

void console_launch_logo(int screen, SDL_Rect at, const char* path) {
	fromScr = path ? screen : -1, fromRect = at;
	snprintf(logoPath, sizeof logoPath, "%s", path ? path : "");
}

double console_launch_wipe_at(void) {
	return console_wipe_at(kind);
}

SDL_Color console_launch_color(void) {
	static const SDL_Color c[CON_COUNT] = { { 228, 100, 10, 255 }, { 31, 95, 214, 255 }, { 224, 13, 29, 255 } };
	return c[kind < 0 ? 0 : kind];
}

static float ease(double t) {
	float v = t < 0 ? 0 : t > 1 ? 1 : (float) t;
	return v * v * (3 - 2 * v);
}

float console_launch_list(double t) {
	return 1 - ease(t / 0.34);
}

void console_launch_draw(double t) {
	if (kind < 0) return;
	SDL_Rect r = screens[0].rect;
	/* (from the first frame, black until it comes up: all that's slow is over before anything moves) */
	if (reading) pthread_join(reader, NULL), reading = false;
	Con3DPose p = console_pose(kind, t);
	ui_con3d(0, (SDL_Rect) { 0, 0, r.w, r.h }, &p);
	/* the game's logo: to the middle, then gone as the console comes up */
	if ((logoTex[0] || logoTex[1]) && t < 0.68 && fromScr == 0 && logoW > 0) {
		float m = ease(t / 0.38), g = ease((t - 0.38) / 0.3);
		float w = fromRect.w * (1 + 0.12f * m) * (1 - 0.35f * g), h = w * logoH / logoW;
		float cx = (fromRect.x + fromRect.w / 2.f) * (1 - m) + r.w / 2.f * m, cy = (fromRect.y + fromRect.h / 2.f) * (1 - m) + r.h / 2.f * m;
		SDL_Rect at = { (int) lroundf(cx - w / 2), (int) lroundf(cy - h / 2), (int) lroundf(w), (int) lroundf(h) };
		ui_image_alpha(0, logoTex, logoW, logoH, "stretch", &at, (Uint8) (255 * (1 - g)));
	}
}

bool console_launch_close(const Config* c, const char* rom, const char* code) {
	return begin(c, rom, code, true);
}

double console_launch_close_len(void) {
	return console_close_len(kind) + 0.2;
}

float console_launch_close_list(double t) {
	return ease((t - console_close_len(kind) + 0.1) / 0.3);
}

void console_launch_close_draw(double t, float rush) {
	if (kind < 0) return;
	SDL_Rect r = screens[0].rect;
	if (reading) pthread_join(reader, NULL), reading = false;
	float list = console_launch_close_list(t), left = 1 - ease(rush);
	ui_fill(0, (SDL_Rect) { 0, 0, r.w, r.h }, (SDL_Color) { 0, 0, 0, (Uint8) (255 * (1 - list) * left) });
	Con3DPose p = console_pose_close(kind, t);
	p.exposure *= left, p.floor *= left;
	if (p.exposure > 0) ui_con3d(0, (SDL_Rect) { 0, 0, r.w, r.h }, &p);
}

void console_launch_end(void) {
	if (reading) pthread_join(reader, NULL), reading = false;
	if (kind >= 0) con3d_keep(kind);
	ui_free_image(logoTex);
	kind = -1;
}
