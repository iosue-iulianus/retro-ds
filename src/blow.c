/* Blow on the cartridge: see blow.h. The places and times are the owner's
 * approved mockup's (Dec 28, 2026; the workspace's ui-mockups/blow-268).
 * What the microphone heard is never logged: only that it's open, or closed. */
#include "blow.h"
#include "con3d.h"
#include "console_launch.h"
#include "console_pose.h"
#include "gamepage.h"
#include "i18n.h"
#include "library.h"
#include "mic.h"
#include "netgate.h"
#include "paths.h"
#include "system.h"
#include "wipe.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#define ONE_IN 40
#define TV 0.95        /* the television, then the cartridge comes up */
#define WORDS 0.35     /* after it, the words, in as long again */
#define READ 1.5       /* once they're there: Android's question, the first time; then it lies flat */
#define LAY 0.5        /* turned flat, its contacts to the player */
#define ALONE_AT 1.1   /* after it began to, with no microphone: it sways by itself */
#define WAIT 15.0      /* a blow is waited for, once it's flat */
#define QUIET 2.5      /* and the network's end, before it's given up */
#define SWAY 2.2       /* from side to side */
#define UP 0.42        /* upright again */
#define SKIP 0.15
#define RAD (3.14159265f / 180)
static const float cartHome[3] = { 0, 0.3179f, -0.1779f }; /* the cartridge's place in the model */

enum { MIC_WORDS, MIC_ASKING, MIC_OPENING, MIC_LISTENING, MIC_NONE };
static bool asked; /* the code: the start to come */
static struct {
	const Config* cfg;
	bool due, on, over, alone, touched;
	double t; /* seconds since the television came on */
	double lay, sway, skip, since; /* when it turned flat, began to sway, was skipped, and this step of the microphone's began (-1: not yet) */
	float hard;
	int mic;
	bool open; /* (said in the log) */
	Uint64 last;
} S;

static float clamp01(float v) {
	return v < 0 ? 0 : v > 1 ? 1 : v;
}
static float ease(double t) {
	return wipe_ease((float) t);
}
static float mix(float a, float b, float k) {
	return a + (b - a) * k;
}

/* ---- states/surprise.cfg: the day it last came, and a no to the microphone */
static void surprise_file(char* out, size_t n) {
	snprintf(out, n, "%s/surprise.cfg", S.cfg->stateDir);
}
static bool kept(const char* key, const char* want) {
	char f[1300], v[40];
	surprise_file(f, sizeof f);
	return kv_get(f, key, v, sizeof v) && !strcmp(v, want);
}
static void keep(const char* key, const char* v) {
	char f[1300];
	surprise_file(f, sizeof f);
	kv_set(f, key, v, "# written by RetroDS: Easter Eggs");
}
static void today(char out[16]) {
	time_t now = gamepage_now();
	struct tm d;
	localtime_r(&now, &d);
	strftime(out, 16, "%Y-%m-%d", &d);
}

/* ---- a test's microphone (the desktop has none): RETRODS_BLOW_MIC, words with
 * commas: allowed | asks | refuses, then what it hears: blow@S or talk@S,
 * seconds after it opened */
#ifndef __ANDROID__
static double soundAt = -1;
static bool talk;
static void test_mic(void) {
	const char* m = getenv("RETRODS_BLOW_MIC");
	soundAt = -1;
	if (!m || !ui_scripted()) return mic_test(false, false, false);
	mic_test(true, strstr(m, "allowed") != NULL, strstr(m, "asks") != NULL);
	const char* at = strchr(m, '@');
	if (at) soundAt = atof(at + 1), talk = strstr(m, "talk") != NULL;
}
static void test_hear(double dt) {
	static uint32_t seed = 1;
	static float hiss, air;
	int16_t s[1700];
	int n = SDL_min(1700, (int) (dt * 16000));
	double from = S.t - S.since;
	for (int i = 0; i < n; ++i) {
		double t = from + i / 16000.;
		seed = seed * 1664525u + 1013904223u;
		float w = (float) (int32_t) seed / 2147483648.f, v = 0.002f * w;
		if (soundAt >= 0 && t >= soundAt && !talk) air = air * 0.85f + w * 0.08f, hiss += (air - hiss) * 0.4f, v += hiss * 2;
		if (soundAt >= 0 && t >= soundAt && talk) /* (a buzz of 130 a second, in syllables) */
			for (int h = 1; h < 24; ++h) v += (h * 130 > 400 && h * 130 < 900 ? 0.09f : 0.03f) * sinf((float) fmod(h * 130 * t, 1) * 6.2832f) * (0.6f + 0.4f * sinf((float) t * 25));
		s[i] = (int16_t) (32767 * SDL_clamp(v, -1.f, 1.f));
	}
	mic_test_hear(s, n);
}
#define TOLD(...) fprintf(stderr, __VA_ARGS__) /* (what was heard: only of a made-up sound) */
#else
static void test_mic(void) {
}
static void test_hear(double dt) {
	(void) dt;
}
#define TOLD(...) ((void) 0)
#endif

/* ---- when it comes */
void blow_ask_for(void) {
	asked = true;
}

static bool wanted(const Config* c, const char* rom, bool fromList, bool code) {
	const System* s = system_for_path(rom);
	if (!c->easterEggs || !fromList || !s || s->id != SYS_SNES || !ui_con3d_can(0) || (ui_scripted() && !c->startAnimTest)) return false;
	if (code) return true;
	/* (a test asks with RETRODS_BLOW=1: the die falls right, the rest counts) */
	const char* test = getenv("RETRODS_BLOW");
	if (!strcmp(c->startAnim, "none") || !strcmp(c->startAnim, "wipe")) return false;
	if (ui_scripted() ? !test || strcmp(test, "1") : rand() % ONE_IN) return false;
	char day[16], played[1300], v[40];
	today(day);
	if (kept("last", day)) return fprintf(stderr, "easter eggs: one came today already\n"), false;
	GamePaths* gp = malloc(sizeof(GamePaths));
	if (!gp) return false;
	game_paths(c, rom, gp);
	snprintf(played, sizeof played, "%s/%s.played", c->stateDir, gp->base);
	free(gp);
	if (!kv_get(played, "last", v, sizeof v)) return fprintf(stderr, "easter eggs: not at a game's first start\n"), false;
	return true;
}

bool blow_begin(const Config* c, const char* rom, bool fromList) {
	blow_end();
	bool code = asked;
	asked = false;
	memset(&S, 0, sizeof S);
	S.cfg = c, S.lay = S.sway = S.skip = -1;
	S.due = wanted(c, rom, fromList, code);
	if (S.due && (!strcmp(c->startAnim, "none") || !strcmp(c->startAnim, "wipe"))) console_launch_alone_once();
	if (S.due) fprintf(stderr, "easter eggs: one comes with this start%s\n", code ? " (the code)" : "");
	return S.due;
}

/* ---- how it goes */
static double turned(void) { /* since it stood up again; under 0, not yet */
	return S.sway < 0 ? -1 : S.t - S.sway - SWAY - UP;
}
static void clock_on(void) {
	Uint64 n = ui_clock();
	double dt = (double) (n - S.last) / (double) SDL_GetPerformanceFrequency();
	S.last = n;
	dt = SDL_min(dt, 0.1); /* (away, or held up: it goes on from there) */
	S.t += dt;
	if (S.mic == MIC_LISTENING && mic_on()) test_hear(dt);
}
static void step_to(int mic) {
	S.mic = mic, S.since = S.t;
}
static void lie_flat(int mic) {
	S.lay = S.t;
	step_to(mic);
}
static void sway(float hard) {
	S.sway = S.t, S.hard = hard;
}

/* the words read, and the microphone asked about; then flat, and only then it's
 * opened, once the network is quiet, and listened to until a blow or the 15 seconds */
static void listen(void) {
	double w = S.t - TV;
	if (S.sway >= 0 || S.skip >= 0 || w < WORDS * 2 + READ) return;
	switch (S.mic) {
	case MIC_WORDS:
		if (!mic_there()) lie_flat(MIC_NONE);
		else if (mic_allowed()) lie_flat(MIC_OPENING);
		else if (kept("microphone", "no")) lie_flat(MIC_NONE);
		else {
			fprintf(stderr, "easter eggs: Android asks about the microphone\n");
			mic_ask();
			step_to(MIC_ASKING);
		}
		break;
	case MIC_ASKING:
		if (!mic_answer()) break;
		fprintf(stderr, "easter eggs: the microphone is %s\n", mic_answer() > 0 ? "allowed" : "not allowed: never asked about again");
		if (mic_answer() < 0) keep("microphone", "no");
		lie_flat(mic_answer() > 0 ? MIC_OPENING : MIC_NONE);
		break;
	case MIC_OPENING:
		if (S.t - S.lay < LAY) break;
		if (mic_open()) {
			fprintf(stderr, "easter eggs: the microphone is opened\n");
			S.open = true;
			step_to(MIC_LISTENING);
		} else if (S.t - S.since > QUIET) {
			fprintf(stderr, "easter eggs: the microphone stays off (%s)\n", net_quiet() ? "it can't be used now" : "the network is in use");
			step_to(MIC_NONE);
		}
		break;
	case MIC_LISTENING:
		if (mic_blown()) {
			TOLD("easter eggs: a blow, %.1f s after it opened\n", S.t - S.since);
			sway(0.65f + 0.35f * mic_strength()); /* (the hardest: nearly to the picture's edges) */
		} else if (S.t - S.since >= WAIT) {
			TOLD("easter eggs: no blow in %.0f s\n", WAIT);
			mic_close();
			sway(0.85f);
		} else if (!mic_on()) {
			step_to(MIC_NONE); /* (it couldn't open, or RetroDS was left) */
		}
		break;
	case MIC_NONE:
		if (S.t - S.lay >= ALONE_AT) sway(0.85f);
		break;
	}
}

bool blow_holds(void) {
	if (!S.due || S.over) return false;
	if (!S.on) {
		S.on = true, S.alone = !console_launch_glides(), S.last = ui_clock();
		net_hold(); /* (from here: what's going has the time until the words to finish) */
		test_mic();
		char day[16];
		today(day);
		keep("last", day);
		fprintf(stderr, "easter eggs: blow on the cartridge, %s\n", S.alone ? "the cartridge alone" : "with the console");
	}
	clock_on();
	ui_read_buttons();
	bool press = S.touched;
	S.touched = false;
	for (int b = 0; b < B_COUNT; ++b) press |= btn_pressed(b);
	if (press && S.skip < 0 && S.mic != MIC_ASKING) {
		fprintf(stderr, "easter eggs: skipped\n");
		S.skip = S.t;
		mic_close();
	}
	listen();
	if (S.open && !mic_on()) S.open = false, fprintf(stderr, "easter eggs: the microphone is closed\n");
	if (S.skip >= 0 ? S.t - S.skip < SKIP : turned() < (S.alone ? 0.55 : 2.1)) return true;
	/* (never on into the game with it open) */
	if (mic_on()) return mic_close(), true;
	net_release();
	S.over = true;
	return false;
}

bool blow_on(void) {
	return S.on;
}
bool blow_asking(void) {
	return S.on && S.mic == MIC_ASKING;
}
void blow_touched(void) {
	S.touched = true;
}
void blow_end(void) {
	if (S.on) mic_close_now(), net_release(), library_glass_words_end();
	S.due = S.on = false;
}

/* ---- the pictures */
/* the television: a bright line opens to a picture with nothing on it, its glow fading */
static void television(int scr, float t, float much) {
	SDL_Rect r = screens[scr].rect;
	int h = SDL_max(4, r.h / 180);
	SDL_Color c = { 225, 235, 255, (Uint8) (255 * much) };
	if (t >= 0.09f) {
		float k = clamp01((t - 0.09f) / 0.1f), f = expf(-SDL_max(0.f, t - 0.19f) * 6);
		h = SDL_max(h, (int) (r.h * k * k));
		c.r = (Uint8) (13 + 74 * f), c.g = (Uint8) (15 + 80 * f), c.b = (Uint8) (20 + 98 * f);
	}
	ui_fill_round(scr, (SDL_Rect) { 0, (r.h - h) / 2, r.w, h }, c, SDL_min(h / 2, r.h / 14));
	for (int y = (r.h - h) / 2; y < (r.h + h) / 2; y += 6) ui_fill(scr, (SDL_Rect) { 0, y, r.w, 2 }, (SDL_Color) { 0, 0, 0, (Uint8) (40 * much) });
}

/* the cartridge by itself: tipped back, turned, rolled (degrees), at x and y; the eye high degrees up, far away */
static Con3DPose cartridge(float lean, float turn, float roll, float x, float y, float high, float far) {
	Con3DPose p;
	memset(&p, 0, sizeof p);
	p.kind = CON_SNES_US, p.alone = true, p.cart = true, p.cover = p.grow = 1, p.exposure = 0.95f;
	p.lean = lean * RAD, p.turn = turn * RAD, p.roll = roll * RAD, p.at[0] = x, p.at[1] = y;
	p.eye[1] = far * sinf(high * RAD), p.eye[2] = far * cosf(high * RAD);
	return p;
}

/* coming up, waiting, lying flat to be blown on, and upright where the console will have it */
static Con3DPose held(void) {
	const float round = S.alone ? 0 : 14, farUp = S.alone ? 2.49f : 3.35f, yUp = S.alone ? 0.145f : -0.02f, highUp = S.alone ? 0 : 7, farIn = S.alone ? 2.95f : 3.35f;
	double w = S.t - TV, f = S.sway < 0 ? -1 : S.t - S.sway, b = S.sway < 0 ? -1 : f - SWAY;
	float in = ease(w / 0.5), back = b < 0 ? 0 : ease(b / UP), flat = S.lay < 0 ? 0 : ease((S.t - S.lay) / LAY) * (1 - back);
	/* (blown from side to side, without turning or tipping: the owner, Dec 28, 2026) */
	float wide = f < 0 ? 0 : ease(f / 0.4) * ease(-b / 0.4) * S.hard, idle = -10 + 5 * sinf((float) w * 1.3f);
	return cartridge(-90 * flat, mix(idle * (1 - flat), round, back), 0, wide * 0.28f * sinf((float) f * 2 * 3.14159f / (float) SWAY * 2),
	                 mix(-1.4f, mix(-0.09f, yUp, back), in) * (1 - flat), mix(highUp, 17, flat), mix(mix(farIn, farUp, back), 2.05f, flat));
}

/* then: the console comes up from under the picture to it, the eye going to the
 * start's own place, and it goes in, as at the start; alone, it's pushed down */
static Con3DPose home(double u) {
	if (S.alone) return console_pose(CON_SNES_US, true, 0.8 + u);
	float e = ease(u / 0.75), high = 7 * RAD, round = -14 * RAD, far = 3.35f, over = 0.74f, y = cartHome[1] + over + 0.02f;
	double t = 0.75 + SDL_max(0, u - 0.6);
	Con3DPose p = console_pose(CON_SNES_US, false, t);
	const float eye[3] = { far * cosf(high) * sinf(round), y + far * sinf(high), cartHome[2] + far * cosf(high) * cosf(round) }, look[3] = { 0, y, cartHome[2] };
	for (int k = 0; k < 3; ++k) p.eye[k] = mix(eye[k], p.eye[k], e), p.look[k] = mix(look[k], p.look[k], e);
	float down = 2.4f * (1 - e);
	/* (lower over its slot than at the start, or it's out of the picture) */
	p.cartUp += (over - 1.25f) * (1 - ease((t - 0.75) / 0.42)) + down;
	p.sink += down, p.floor *= e, p.exposure = 0.95f, p.cart = true;
	return p;
}

float blow_logo(void) {
	double u = turned();
	return u < 0 ? 0 : ease(u / 0.5);
}

void blow_draw(const float cut[2]) {
	if (S.over) clock_on(); /* (the band is out: nothing asks blow_holds any more) */
	float much = S.skip < 0 ? 1 : 1 - ease((S.t - S.skip) / SKIP);
	SDL_Rect r = screens[0].rect;
	if (S.t < TV) {
		if (!cut) television(0, (float) S.t, much);
		return;
	}
	double u = turned();
	float room = much * (S.sway < 0 ? 1 : 1 - ease((S.t - S.sway - SWAY) / 0.6));
	if (!cut && room > 0) ui_fill(0, (SDL_Rect) { 0, 0, r.w, r.h }, (SDL_Color) { 9, 10, 14, (Uint8) (255 * room) });
	Con3DPose p = u < 0 ? held() : home(u);
	if (cut) memcpy(p.cut, cut, sizeof p.cut);
	ui_con3d(0, (SDL_Rect) { 0, 0, r.w, r.h }, &p);
	float words = ease((S.t - TV - WORDS) / WORDS) * much * (S.sway < 0 ? 1 : 1 - ease((S.t - S.sway) / 0.3));
	if (!cut && words > 0) library_glass_words(0, N_("The game won't start. Blow on the cartridge"), N_("Skip"), words);
}
