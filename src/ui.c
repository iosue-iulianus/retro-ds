#include <limits.h>
#include "ui.h"

/* the left stick presses the D-pad (issue #57): game.c turns it off for a game
 * with left_stick_dpad = 0, and on again for its menus and the game list */
static bool stickDpad = true;
/* the left stick as the pad reports it, for a game whose pad has one */
static int stickX, stickY;
void ui_left_stick(int* x, int* y) {
	*x = stickX, *y = stickY;
}
void ui_stick_dpad(bool on) {
	stickDpad = on;
}
#include "android.h"
#include "clip.h"
#include "con3d.h"
#include "mic.h"
#include "crt.h"
#include "brand.h"
#include "icons.h"
#include "font.h"
#include "textfont.h"
#include "fonts_data.h"
#include "logo.h"
#include "modules.h"
#include "paths.h"
#include "profiles.h"
#include "emu.h"
#include "i18n.h"

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <math.h>
#include <string.h>
#include <unistd.h>
#include <dirent.h>
#include <strings.h>
#include <sys/stat.h>
#include <time.h>

View views[2];
int nViews;
Screen screens[2];
int nScreens;
bool btnNow[B_COUNT], btnPrev[B_COUNT];
volatile int uiQuit;

static Config* cfg;
static void key_glass_drop(void); /* (the keys' pictures, made again after a renderer reset) */
static uint64_t ticks;
static SDL_GameController* pads[8];
#ifdef __ANDROID__
/* The GPU second screen shares the game activity's renderer, so its size
 * can't come from SDL: the second display's own (it can differ from the
 * game activity's: Retroid Pocket Duo Lite, 1920x1080 and 1280x960). */
static int secondW, secondH, gameW, gameH;
#endif

/* A view's drawing size. */
static void view_size(int v, int* w, int* h) {
#ifdef __ANDROID__
	if (views[v].offwin && !views[v].surf && secondW > 0) {
		*w = secondW, *h = secondH;
		return;
	}
#endif
	SDL_GetRendererOutputSize(views[v].ren, w, h);
}
static bool padUserMapped[8]; /* its mapping came from the button mapper (controllers.txt) */
static char userGuids[16][40]; /* the controllers.txt GUIDs */
static int nUserGuids;
static SDL_Joystick* rawJoys[8];
static bool debug;
#ifdef __ANDROID__
static int lastTouchScreen = -1; /* the screen touches came from (Android: either display may have the panel) */
#endif

/* Per-view caches for the pixel pipeline. Several entries, because the game
 * and the map can differ in size (e.g. the cropped Metroid maps); a single
 * slot made them evict each other twice per frame. */
#define PIPE_CACHE 6
typedef struct {
	SDL_Texture* tex;
	int w, h, k, strength;
	uint64_t used;
} PipeEntry;
static PipeEntry pipeTargets[2][PIPE_CACHE], pipeGrids[2][PIPE_CACHE];

/* the picture being made for a CRT shader (ui_crt_begin, ui_crt_end) */
#define CRT_PARTS 4
static SDL_Texture* crtTex[2][2]; /* each view's: the game's picture, a page */
static struct {
	bool on;
	bool page;      /* the second screen's page (ui_crt_page_begin) */
	int nParts;     /* what the page said of its lines (ui_shader_over): where, how many */
	struct {
		SDL_Rect r;
		int lines;
	} parts[CRT_PARTS];
	int screen, w, h;
	SDL_Rect dst;
	Screen was;     /* the screen as it is */
	bool clipped;
	SDL_Rect clip;
} crt;
static void crt_free(void) {
	for (int i = 0; i < 4; ++i) {
		SDL_Texture** t = &crtTex[i / 2][i % 2];
		if (*t) SDL_DestroyTexture(*t);
		*t = NULL;
	}
	crt_drop(), con3d_drop();
}
static uint64_t pipeClock;

#define PQ 64
static Pointer pq[PQ];
static int pqHead, pqTail;

static char osdText[256];
static uint64_t osdUntil, osdSince;

/* ------------------------------------------------------------- script */

typedef struct {
	long tick;
	long ran; /* the tick it ran at (the UNTILs before it make that later) */
	uint32_t btns;
	char action[160];
} ScriptLine;
static ScriptLine* script;
static int scriptLen, scriptPos;
static bool scriptSystemText; /* a SYSTEM_TEXT line has run */
static uint32_t scriptBtns;
static long scriptTapUp = -1;
static float tapX, tapY;
/* SWIPE:x0,y0,x1,y1 (fractions of the window): down, 4 moves a tick apart, up */
/* PINCH:x,y,s0,s1 (fractions of the window): two fingers round (x, y), s0 apart going to s1 in 8 ticks, then one lifted and the other */
static float swipe[4];
static int swipeStep = -1;
static char pendingShot[160];
static char pendingShotPng[160]; /* SHOT:file.png: both screens stacked, taken by the play loop (ui_script_shot_png) */
static char pendingLoad[160]; /* LOAD:file in an input script (regression tests) */

/* text typed on a keyboard (desktop: the SteamGridDB search; Android has
 * its own dialog): ui_text_entry */
static bool textOn;
static char textBuf[256];
static int textDone; /* 1 Enter, -1 Escape */

/* UNTIL:ADDR=VAL,ADDR=VAL...[,max=N] holds the script (the buttons as they
 * are) until the game's memory has those bytes (addresses as the CPU sees
 * them, hex; up to N ticks, 3000 if not given), then goes on, every later
 * line's tick that much later: a fresh boot's "press START until the game
 * is playing" without counting frames. With press=BUTTONS[,every=N] those
 * buttons are pressed for 4 ticks of every N (40) while it waits. PEEK:ADDR,N writes N bytes to the
 * log. Both read through the play session's reader (ui_script_reader). */
static bool (*scriptRead)(uint32_t addr, uint8_t* out, int n);
static long scriptShift;      /* ticks the UNTILs so far have taken */
static long untilSince = -1;  /* the tick the UNTIL being waited on began */
static uint32_t (*scriptHash)(void);
void ui_script_reader(bool (*fn)(uint32_t addr, uint8_t* out, int n), uint32_t (*hash)(void)) { scriptRead = fn, scriptHash = hash; }

static void script_joy(const char* a);
static void script_virtual_pad(void);

static uint32_t parse_btns(const char* s) {
	static const char* names[B_COUNT] = { "A", "B", "X", "Y", "START", "SELECT", "HOME", "L", "R", "L2", "R2", "L3",
		                                  "UP", "DOWN", "LEFT", "RIGHT" };
	uint32_t m = 0;
	char buf[128];
	snprintf(buf, sizeof(buf), "%s", s);
	for (char* t = strtok(buf, "+"); t; t = strtok(NULL, "+")) {
		for (int i = 0; i < B_COUNT; ++i) {
			if (!strcmp(t, names[i])) m |= 1u << i;
		}
	}
	return m;
}

void ui_load_script(const char* path) {
	FILE* f = fopen(path, "r");
	if (!f) {
		fprintf(stderr, "cannot open input script %s\n", path);
		return;
	}
	char line[256];
	while (fgets(line, sizeof(line), f)) {
		long t;
		char what[160];
		if (line[0] == '#' || sscanf(line, "%ld %159s", &t, what) != 2) continue;
		script = realloc(script, sizeof(*script) * (scriptLen + 1));
		ScriptLine* s = &script[scriptLen++];
		s->tick = t;
		s->btns = 0;
		s->action[0] = 0;
		if (!strncmp(what, "UNTIL:", 6) || !strncmp(what, "PEEK:", 5) || !strcmp(what, "HASH") || !strcmp(what, "SYSTEM_TEXT") || !strcmp(what, "RA_NOTE") || !strncmp(what, "RA_NOTE:", 8) || !strncmp(what, "THEME:", 6) || !strcmp(what, "REPORT") || !strncmp(what, "PTR:", 4) || !strncmp(what, "TAP:", 4) || !strncmp(what, "TEXT:", 5) || !strncmp(what, "SWIPE:", 6) || !strncmp(what, "PINCH:", 6) || !strncmp(what, "SHOT:", 5) || !strncmp(what, "LOAD:", 5) || !strcmp(what, "QUIT") ||
		    !strncmp(what, "JOY", 3)) {
			snprintf(s->action, sizeof(s->action), "%s", what);
		} else {
			s->btns = parse_btns(what);
		}
	}
	fclose(f);
	script_virtual_pad();
}

/* RETRODS_DRAW_SHOTS_ONLY (tools/look.py, tools/regress.py): nothing needs
 * drawing this frame, as an input script runs. The second screens' slides
 * and glides advance as they're drawn, so what a picture shows depends on
 * the frames drawn before it: drawn are the 120 ticks leading into each
 * screenshot, and from 30 ticks before each button, touch or load line to
 * 90 after it. The long waits between (a boot's UNTIL) aren't. The game,
 * map and HUD pictures are still made every frame; only the screens aren't
 * put together. */
bool ui_scripted(void) { return scriptLen > 0; }
bool ui_script_text_here(void) { return scriptLen > 0 && !scriptSystemText; }

bool ui_script_quiet(void) {
	static int on = -1;
	if (on < 0) on = getenv("RETRODS_DRAW_SHOTS_ONLY") != NULL;
	if (!on || !scriptLen || pendingShot[0] || pendingShotPng[0] || swipeStep >= 0 || scriptTapUp >= 0) return false;
	for (int i = 0; i < scriptLen; ++i) {
		const char* a = script[i].action;
		if (!strcmp(a, "QUIT") || !strcmp(a, "HASH") || !strcmp(a, "REPORT") || !strncmp(a, "PEEK:", 5) || !strncmp(a, "UNTIL:", 6)) continue;
		/* (a line already run: when it ran; one to come: when it's due
		 * now, and while an UNTIL waits nothing after it is due yet) */
		if (i >= scriptPos && untilSince >= 0) continue;
		long d = (i < scriptPos ? script[i].ran : script[i].tick + scriptShift) - (long) ticks;
		if (!strncmp(a, "SHOT:", 5)) {
			if (d >= 0 && d <= 120) return false;
		} else if (d > -90 && d < 30) {
			return false;
		}
	}
	return true;
}

static bool scriptReport;
bool ui_script_report(void) {
	bool r = scriptReport;
	scriptReport = false;
	return r;
}

static char scriptRaNote[32];
static bool scriptRaNoteSet;
const char* ui_script_ra_note(void) {
	if (!scriptRaNoteSet) return NULL;
	scriptRaNoteSet = false;
	return scriptRaNote;
}

bool ui_script_shot_pending(void) {
	return pendingShotPng[0] || pendingShot[0];
}

const char* ui_script_shot_png(void) {
	static char path[160];
	if (!pendingShotPng[0]) return NULL;
	snprintf(path, sizeof(path), "%s", pendingShotPng);
	pendingShotPng[0] = 0;
	return path;
}

const char* ui_script_load(void) {
	static char path[160];
	if (!pendingLoad[0]) return NULL;
	snprintf(path, sizeof(path), "%s", pendingLoad);
	pendingLoad[0] = 0;
	return path;
}

static bool pinchOn;
static float pinchSpan; /* the next kind 4's span, a fraction of the view's width */
static float pinch[4];  /* a script's PINCH: x, y, the spans from and to */
static int pinchStep = -1;
static void queue_pointer(int kind, int view, float px, float py, bool normalized);

/* A script's touches on a screen by name (TAP:top:x,y, SWIPE:bottom:...,
 * PINCH:top:..., fractions of that screen; PTR:kind,screen,x,y[,span] in
 * its pixels: a recorded touch, tools/replay.py): straight into the pointer
 * queue, so the same script runs in one window (the desktop, screens
 * stacked) and on two displays (Android). top is screens[0]. */
static int script_screen(const char** a) {
	if (!strncmp(*a, "top:", 4)) return *a += 4, 0;
	if (!strncmp(*a, "bottom:", 7)) return *a += 7, 1;
	return -1;
}
static void queue_screen_pointer(int kind, int screen, float fx, float fy, float span);
static int tapScreen = -1, swipeScreen = -1, pinchScreen = -1;

static void push_finger(Uint32 type, float x, float y) {
	SDL_Event ev;
	memset(&ev, 0, sizeof(ev));
	ev.type = type;
	ev.tfinger.touchId = 1;
	ev.tfinger.fingerId = 1;
	ev.tfinger.x = x;
	ev.tfinger.y = y;
	ev.tfinger.windowID = SDL_GetWindowID(views[0].win);
	SDL_PushEvent(&ev);
}

/* an UNTIL line's conditions: 1 met, 0 not yet, -1 can't be read */
static int until_met(const char* a, long* max, uint32_t* press, long* every) {
	char buf[160];
	snprintf(buf, sizeof(buf), "%s", a);
	int met = 1;
	char* save = NULL;
	for (char* t = strtok_r(buf, ",", &save); t; t = strtok_r(NULL, ",", &save)) {
		unsigned addr = 0, val = 0;
		if (!strncmp(t, "max=", 4)) {
			*max = atol(t + 4);
		} else if (!strncmp(t, "press=", 6)) {
			*press = parse_btns(t + 6);
		} else if (!strncmp(t, "every=", 6)) {
			*every = SDL_max(8, atol(t + 6));
		} else if (sscanf(t, "%x=%x", &addr, &val) == 2) {
			uint8_t b = 0;
			if (!scriptRead || !scriptRead(addr, &b, 1)) return -1;
			if (b != (uint8_t) val) met = 0;
		}
	}
	return met;
}

static void run_script(void) {
	while (scriptPos < scriptLen && script[scriptPos].tick + scriptShift <= (long) ticks) {
		ScriptLine* s = &script[scriptPos];
		if (!strncmp(s->action, "UNTIL:", 6)) {
			long max = 3000, every = 40;
			uint32_t press = 0;
			int met = until_met(s->action + 6, &max, &press, &every);
			if (untilSince < 0) untilSince = (long) ticks;
			long waited = (long) ticks - untilSince;
			if (met == 0 && waited < max) {
				++scriptShift; /* (this line again next tick, the rest a tick later) */
				/* press=: those buttons for 4 ticks of every `every` meanwhile */
				if (press) scriptBtns = waited % every >= every - 4 ? press : 0;
				break;
			}
			if (press) scriptBtns = 0;
			if (met == 1) fprintf(stderr, "script: %s after %ld ticks\n", s->action, waited);
			else fprintf(stderr, "script: %s NOT MET after %ld ticks%s\n", s->action, waited, met < 0 ? " (no game to read)" : "");
			untilSince = -1;
			s->ran = (long) ticks;
			++scriptPos;
			continue;
		}
		s->ran = (long) ticks;
		++scriptPos;
		if (!strcmp(s->action, "SYSTEM_TEXT")) {
			scriptSystemText = true; /* (from here a note is typed in the system's own text box, as without a script: a Duo run types into it with adb) */
		} else if (!strncmp(s->action, "THEME:", 6)) {
			/* THEME:light-teal: Light/dark mode and Color for what's drawn
			 * from here, as Settings puts them to use, not kept (the theme
			 * check, tools/theme_check.py: one start for all 14) */
			char t[16] = "", acc[16] = "";
			sscanf(s->action + 6, "%15[^-]-%15s", t, acc);
			ui_accent(acc);
			ui_theme(!strcmp(t, "light"));
		} else if (!strncmp(s->action, "RA_NOTE", 7)) {
			/* (a RetroAchievements notice, to see where it's drawn: the play loop
			 * raises it; RA_NOTE:unlock, :game, :done or :note for each kind) */
			snprintf(scriptRaNote, sizeof(scriptRaNote), "%s", s->action[7] == ':' ? s->action + 8 : "");
			scriptRaNoteSet = true;
		} else if (!strcmp(s->action, "REPORT")) {
			scriptReport = true; /* (a bug report of the last seconds, no note: the play loop makes it) */
		} else if (!strcmp(s->action, "HASH")) {
			/* (the game's picture as a number: a replay's end, tools/replay.py) */
			fprintf(stderr, "script: picture hash %08x (tick %ld)\n", scriptHash ? scriptHash() : 0, (long) ticks);
		} else if (!strncmp(s->action, "PEEK:", 5)) {
			unsigned addr = 0;
			int n = 1;
			uint8_t b[32];
			sscanf(s->action + 5, "%x,%d", &addr, &n);
			n = SDL_clamp(n, 1, 32);
			if (scriptRead && scriptRead(addr, b, n)) {
				fprintf(stderr, "script: peek %06X:", addr);
				for (int i = 0; i < n; ++i) fprintf(stderr, " %02X", b[i]);
				fputc('\n', stderr);
			} else {
				fprintf(stderr, "script: peek %06X: no game to read\n", addr);
			}
		} else if (!strncmp(s->action, "TAP:", 4)) {
			const char* a = s->action + 4;
			tapScreen = script_screen(&a);
			sscanf(a, "%f,%f", &tapX, &tapY);
			if (tapScreen >= 0) queue_screen_pointer(1, tapScreen, tapX, tapY, 0);
			else push_finger(SDL_FINGERDOWN, tapX, tapY);
			scriptTapUp = (long) ticks + 2;
		} else if (!strncmp(s->action, "SWIPE:", 6)) {
			const char* a = s->action + 6;
			int sc = script_screen(&a);
			if (sscanf(a, "%f,%f,%f,%f", &swipe[0], &swipe[1], &swipe[2], &swipe[3]) == 4) {
				swipeScreen = sc;
				if (sc >= 0) queue_screen_pointer(1, sc, swipe[0], swipe[1], 0);
				else push_finger(SDL_FINGERDOWN, swipe[0], swipe[1]);
				swipeStep = 0;
			}
		} else if (!strncmp(s->action, "PINCH:", 6)) {
			const char* a = s->action + 6;
			int sc = script_screen(&a);
			if (sscanf(a, "%f,%f,%f,%f", &pinch[0], &pinch[1], &pinch[2], &pinch[3]) == 4) {
				pinchScreen = sc;
				pinchStep = 0;
				/* (the first finger) */
				if (sc >= 0) queue_screen_pointer(1, sc, pinch[0], pinch[1], 0);
				else queue_pointer(1, 0, pinch[0], pinch[1], true);
			}
		} else if (!strncmp(s->action, "PTR:", 4)) {
			int kind = 0, sc = 0, x = 0, y = 0;
			float span = 0;
			if (sscanf(s->action + 4, "%d,%d,%d,%d,%f", &kind, &sc, &x, &y, &span) >= 4 && sc >= 0 && sc < nScreens && (kind < 4 || pinchOn)) {
				Pointer p = { kind, sc, x, y, span };
				int next = (pqTail + 1) % PQ;
				if (next != pqHead) pq[pqTail] = p, pqTail = next;
			}
		} else if (!strncmp(s->action, "SHOT:", 5)) {
			/* .png: both screens' pictures stacked, as Take Screenshot's (on
			 * Android each display's own: a window's .bmp has only one) */
			size_t n = strlen(s->action);
			if (n > 9 && !strcmp(s->action + n - 4, ".png")) snprintf(pendingShotPng, sizeof(pendingShotPng), "%s", s->action + 5);
			else snprintf(pendingShot, sizeof(pendingShot), "%s", s->action + 5);
		} else if (!strncmp(s->action, "LOAD:", 5)) {
			snprintf(pendingLoad, sizeof(pendingLoad), "%s", s->action + 5);
		} else if (!strncmp(s->action, "TEXT:", 5)) {
			/* typed and Enter (_ for a space: a script's words have none) */
			snprintf(textBuf, sizeof(textBuf), "%s", s->action + 5);
			for (char* c = textBuf; *c; ++c)
				if (*c == '_') *c = ' ';
			textDone = 1;
		} else if (!strcmp(s->action, "QUIT")) {
			uiQuit = 1;
		} else if (!strncmp(s->action, "JOY", 3)) {
			script_joy(s->action);
		} else {
			scriptBtns = s->btns;
		}
	}
	if (swipeStep >= 0) {
		float t = ++swipeStep / 4.0f;
		if (t > 1) t = 1;
		float x = swipe[0] + (swipe[2] - swipe[0]) * t, y = swipe[1] + (swipe[3] - swipe[1]) * t;
		if (swipeScreen >= 0) queue_screen_pointer(swipeStep <= 4 ? 3 : 2, swipeScreen, x, y, 0);
		else push_finger(swipeStep <= 4 ? SDL_FINGERMOTION : SDL_FINGERUP, x, y);
		if (swipeStep > 4) swipeStep = -1;
	}
	if (pinchStep >= 0) {
		/* two fingers at (x, y) going from one span apart to the other in
		 * 8 frames, then one lifted (kind 5) and the other (up) */
		int st = ++pinchStep;
		if (st <= 8) {
			pinchSpan = pinch[2] + (pinch[3] - pinch[2]) * st / 8.0f;
			if (pinchScreen >= 0) queue_screen_pointer(4, pinchScreen, pinch[0], pinch[1], pinchSpan);
			else queue_pointer(4, 0, pinch[0], pinch[1], true);
		} else if (st == 9) {
			if (pinchScreen >= 0) queue_screen_pointer(5, pinchScreen, pinch[0], pinch[1], 0);
			else queue_pointer(5, 0, pinch[0], pinch[1], true);
		} else {
			if (pinchScreen >= 0) queue_screen_pointer(2, pinchScreen, pinch[0], pinch[1], 0);
			else queue_pointer(2, 0, pinch[0], pinch[1], true);
			pinchStep = -1;
		}
	}
	if (scriptTapUp >= 0 && (long) ticks >= scriptTapUp) {
		if (tapScreen >= 0) queue_screen_pointer(2, tapScreen, tapX, tapY, 0);
		else push_finger(SDL_FINGERUP, tapX, tapY);
		scriptTapUp = -1;
	}
}

/* ------------------------------------------------------------- setup */

static bool create_view(View* v, int display, const char* title, bool fullscreen, int ww, int wh) {
	Uint32 flags = SDL_WINDOW_RESIZABLE | SDL_WINDOW_ALLOW_HIGHDPI;
	if (fullscreen) flags |= SDL_WINDOW_FULLSCREEN_DESKTOP;
	if (getenv("RETRODS_WINDOW")) sscanf(getenv("RETRODS_WINDOW"), "%dx%d", &ww, &wh);
	v->win = SDL_CreateWindow(title, SDL_WINDOWPOS_CENTERED_DISPLAY(display), SDL_WINDOWPOS_CENTERED_DISPLAY(display),
	                          ww, wh, flags);
	if (!v->win) {
		fprintf(stderr, "SDL_CreateWindow: %s\n", SDL_GetError());
		return false;
	}
	v->ren = SDL_CreateRenderer(v->win, -1, SDL_RENDERER_ACCELERATED | SDL_RENDERER_TARGETTEXTURE |
	                                            (cfg->vsync ? SDL_RENDERER_PRESENTVSYNC : 0));
	if (!v->ren) v->ren = SDL_CreateRenderer(v->win, -1, 0);
	if (!v->ren) {
		fprintf(stderr, "SDL_CreateRenderer: %s\n", SDL_GetError());
		return false;
	}
	{
		/* which renderer, and for OpenGL which GPU driver (a software one,
		 * such as llvmpipe, would mean no GPU at all) */
		SDL_RendererInfo ri;
		const char* gl = NULL;
		if (SDL_GetRendererInfo(v->ren, &ri) == 0 && !strncmp(ri.name, "opengl", 6)) {
			typedef const unsigned char* (*GetString)(unsigned int);
			GetString gs = (GetString) SDL_GL_GetProcAddress("glGetString");
			if (gs) gl = (const char*) gs(0x1F01); /* GL_RENDERER */
		}
		fprintf(stderr, "renderer: %s%s%s\n", SDL_GetRendererInfo(v->ren, &ri) == 0 ? ri.name : "?", gl ? ", " : "", gl ? gl : "");
	}
	SDL_SetRenderDrawBlendMode(v->ren, SDL_BLENDMODE_BLEND);
	SDL_SetRenderDrawColor(v->ren, 0, 0, 0, 255);
	SDL_RenderClear(v->ren);
	SDL_RenderPresent(v->ren);
	return true;
}

static void open_pads(void);

/* ------------------------------------------------------- raw input */

/* The button mapper's view of the controllers: raw buttons, hats and axes
 * (and keys, which it can't map), queued while capturing. */
static bool rawCapture;
static RawInput rawQ[64];
static int rawHead, rawTail;

void ui_raw_capture(bool on) {
	rawCapture = on;
	rawHead = rawTail = 0;
}

static void raw_push(int kind, SDL_JoystickID which, int index, int value) {
	if (!rawCapture || (rawTail + 1) % 64 == rawHead) return;
	rawQ[rawTail] = (RawInput) { kind, which, index, value };
	rawTail = (rawTail + 1) % 64;
}

bool ui_next_raw(RawInput* r) {
	if (rawHead == rawTail) return false;
	*r = rawQ[rawHead];
	rawHead = (rawHead + 1) % 64;
	return true;
}

void ui_mapping_file(char* out, size_t n) {
	snprintf(out, n, "%s/controllers.txt", cfg->stateDir);
}

void ui_mapped_by_user(const char* guid) {
	for (int i = 0; i < nUserGuids; ++i) {
		if (!strcmp(userGuids[i], guid)) return;
	}
	if (nUserGuids < 16) snprintf(userGuids[nUserGuids++], sizeof(userGuids[0]), "%s", guid);
}

/* The GUIDs that controllers.txt has mappings for. */
static void load_user_guids(const char* path) {
	FILE* f = fopen(path, "r");
	if (!f) return;
	char line[1024];
	while (fgets(line, sizeof(line), f)) {
		if (line[0] == '#' || line[0] == '\n' || line[0] == '\r') continue;
		line[strcspn(line, ",")] = 0;
		if (line[0]) ui_mapped_by_user(line);
	}
	fclose(f);
}

static void update_user_mapped(void) {
	for (int i = 0; i < 8; ++i) {
		padUserMapped[i] = false;
		if (!pads[i]) continue;
		char guid[40];
		SDL_JoystickGetGUIDString(SDL_JoystickGetGUID(SDL_GameControllerGetJoystick(pads[i])), guid, sizeof(guid));
		for (int k = 0; k < nUserGuids; ++k) {
			if (!strcmp(userGuids[k], guid)) padUserMapped[i] = true;
		}
	}
}

void ui_reopen_pads(void) {
	open_pads();
	update_user_mapped(); /* (an open controller's mapping changes in place) */
}

/* Input scripts can press a virtual controller's raw inputs (testing the
 * mapper): JOYBTN:n, JOYHAT:v, JOYAXIS:n,v; JOYBTN:- lets go of them all. */
static SDL_Joystick* scriptPad;
static Sint16 scriptPadRest[6];
static void script_virtual_pad(void) {
	bool wanted = false;
	for (int i = 0; i < scriptLen; ++i) wanted |= !strncmp(script[i].action, "JOY", 3);
	if (!wanted) return;
	int idx = SDL_JoystickAttachVirtual(SDL_JOYSTICK_TYPE_GAMECONTROLLER, 6, 20, 1);
	if (idx >= 0) scriptPad = SDL_JoystickOpen(idx);
	SDL_JoystickUpdate();
	for (int i = 0; scriptPad && i < 6; ++i) scriptPadRest[i] = SDL_JoystickGetAxis(scriptPad, i);
	if (!scriptPad) fprintf(stderr, "no virtual controller: %s\n", SDL_GetError());
	open_pads();
}

static void script_joy(const char* a) {
	if (!scriptPad) return;
	int n, v;
	if (!strcmp(a, "JOYBTN:-")) {
		for (int i = 0; i < 20; ++i) SDL_JoystickSetVirtualButton(scriptPad, i, 0);
		SDL_JoystickSetVirtualHat(scriptPad, 0, SDL_HAT_CENTERED);
		for (int i = 0; i < 6; ++i) SDL_JoystickSetVirtualAxis(scriptPad, i, scriptPadRest[i]);
	} else if (sscanf(a, "JOYBTN:%d", &n) == 1) {
		SDL_JoystickSetVirtualButton(scriptPad, n, 1);
	} else if (sscanf(a, "JOYHAT:%d", &v) == 1) {
		SDL_JoystickSetVirtualHat(scriptPad, 0, (Uint8) v);
	} else if (sscanf(a, "JOYAXIS:%d,%d", &n, &v) == 2) {
		SDL_JoystickSetVirtualAxis(scriptPad, n, (Sint16) v);
	}
}

static void open_pads(void) {
	for (int i = 0; i < SDL_NumJoysticks() && i < 8; ++i) {
		if (!pads[i] && SDL_IsGameController(i)) {
			pads[i] = SDL_GameControllerOpen(i);
			if (pads[i]) {
				fprintf(stderr, "controller: %s\n", SDL_GameControllerName(pads[i]));
				char* map = SDL_GameControllerMapping(pads[i]);
				if (map) fprintf(stderr, "  mapping: %s\n", map), SDL_free(map);
			}
		} else if (!pads[i] && rawJoys[i] && SDL_IsGameController(i)) {
			/* mapped since (the button mapper): a controller now */
			SDL_JoystickClose(rawJoys[i]);
			rawJoys[i] = NULL;
			pads[i] = SDL_GameControllerOpen(i);
			if (pads[i]) fprintf(stderr, "controller: %s (mapped)\n", SDL_GameControllerName(pads[i]));
		} else if (!pads[i] && !rawJoys[i]) {
			rawJoys[i] = SDL_JoystickOpen(i);
			if (rawJoys[i]) fprintf(stderr, "joystick without mapping: %s\n", SDL_JoystickName(rawJoys[i]));
		}
	}
	update_user_mapped();
}

bool ui_init(Config* c, bool wantDual) {
	cfg = c;
	debug = getenv("RETRODS_DEBUG") != NULL;
	SDL_SetHint(SDL_HINT_APP_NAME, "RetroDS");
	SDL_SetHint(SDL_HINT_RENDER_SCALE_QUALITY, cfg->smooth ? "linear" : "nearest");
#ifdef __ANDROID__
	SDL_SetHint(SDL_HINT_ORIENTATIONS, "LandscapeLeft");
	SDL_SetHint(SDL_HINT_ANDROID_TRAP_BACK_BUTTON, "1"); /* BACK opens the menu instead of closing the app */
#else
	/* SDL drops controller events while the window isn't focused. Under sway
	 * with both panels (stock ROCKNIX on the RG DS, issue #45) our window may
	 * never get focus, and a tap doesn't give it any: keep the buttons
	 * coming regardless. The environment variable still overrides this. */
	SDL_SetHint(SDL_HINT_JOYSTICK_ALLOW_BACKGROUND_EVENTS, "1");
#endif
	setenv("SDL_VIDEO_WAYLAND_WMCLASS", "retrods", 0);
	const Uint32 audioInit = SDL_INIT_AUDIO;
	if (SDL_Init(SDL_INIT_VIDEO | audioInit | SDL_INIT_GAMECONTROLLER | SDL_INIT_EVENTS) != 0) {
		fprintf(stderr, "SDL_Init: %s\n", SDL_GetError());
		return false;
	}
	SDL_ShowCursor(SDL_DISABLE);
	SDL_GameControllerAddMappingsFromFile("gamecontrollerdb.txt");
	if (getenv("SDL_GAMECONTROLLERCONFIG_FILE")) {
		SDL_GameControllerAddMappingsFromFile(getenv("SDL_GAMECONTROLLERCONFIG_FILE"));
	}
	/* mappings made with the button mapper on this device (they win) */
	char mapFile[600];
	ui_mapping_file(mapFile, sizeof(mapFile));
	if (SDL_GameControllerAddMappingsFromFile(mapFile) > 0) fprintf(stderr, "button mappings: %s\n", mapFile);
	load_user_guids(mapFile);
	open_pads();

#ifdef __ANDROID__
	/* SDL only has the display the activity is on. The other one is a
	 * Presentation window in Java (android.c). It's view 1, drawn at
	 * ui_present: with the GPU (the game screen's renderer, made to draw into
	 * the other window), or failing that with a software renderer. */
	/* (RETRODS_WINDOW: tools/androidtest, a window of that size, as SDL's
	 * offscreen driver makes a full-screen one 1024x768) */
	if (!create_view(&views[0], 0, "RetroDS", !getenv("RETRODS_WINDOW"), 1024, 768)) return false;
	nViews = 1;
	int sw, sh, w0, h0;
	SDL_RendererInfo ri;
	SDL_GetRendererOutputSize(views[0].ren, &w0, &h0);
	bool gles = SDL_GetRendererInfo(views[0].ren, &ri) == 0 && !strncmp(ri.name, "opengles", 8);
	fprintf(stderr, "game screen renderer: %s, %dx%d\n", gles ? ri.name : "not OpenGL ES", w0, h0);
	if (strcmp(cfg->layout, "single") && android_second_size(&sw, &sh) && gles && !getenv("RETRODS_SOFT_SECOND") &&
	    android_second_gpu_init(w0, h0)) {
		views[1].ren = views[0].ren;
		views[1].offwin = views[1].retained = true;
		nViews = 2;
		secondW = sw, secondH = sh, gameW = w0, gameH = h0;
		fprintf(stderr, "second screen: GPU, %dx%d (game screen %dx%d)\n", sw, sh, w0, h0);
	} else if (strcmp(cfg->layout, "single") && android_second_size(&sw, &sh)) {
		fprintf(stderr, "second screen: software\n");
		views[1].offwin = views[1].retained = true;
		views[1].surf = SDL_CreateRGBSurfaceWithFormat(0, sw, sh, 32, SDL_PIXELFORMAT_ABGR8888);
		views[1].ren = views[1].surf ? SDL_CreateSoftwareRenderer(views[1].surf) : NULL;
		if (views[1].ren) {
			SDL_SetRenderDrawBlendMode(views[1].ren, SDL_BLENDMODE_BLEND);
			nViews = 2;
		} else {
			fprintf(stderr, "second screen renderer: %s\n", SDL_GetError());
		}
	}
	views[0].retained = true; /* drawn only when it changes, like the second screen */
	fprintf(stderr, "android: %s\n", nViews == 2 ? "two screens" : "one screen (no second display)");
	ui_layout();
	return true;
#endif
	int displays = SDL_GetNumVideoDisplays();
	const char* driver = SDL_GetCurrentVideoDriver();
	bool underSway = getenv("SWAYSOCK") != NULL;
	bool dual = !strcmp(cfg->layout, "dual") ||
	            (wantDual && !strcmp(cfg->layout, "auto") && displays >= 2 && !underSway);
	bool fullscreen = strcmp(driver, "offscreen") && strcmp(driver, "dummy") && strcmp(driver, "x11") &&
	                  strcmp(driver, "windows") && strcmp(driver, "cocoa") && !getenv("RETRODS_WINDOWED");
	fprintf(stderr, "video driver %s, %d display(s)%s -> %s\n", driver, displays, underSway ? ", sway" : "",
	        dual && displays >= 2 ? "two windows" : "one window");
	for (int i = 0; i < displays && i < 4; ++i) {
		SDL_Rect b = { 0 };
		SDL_GetDisplayBounds(i, &b);
		const char* name = SDL_GetDisplayName(i);
		fprintf(stderr, "  display %d: %s, %dx%d at %d,%d\n", i, name ? name : "?", b.w, b.h, b.x, b.y);
	}
	fprintf(stderr, "touch devices: %d\n", SDL_GetNumTouchDevices());
	if (dual && displays >= 2) {
		nViews = 2;
		if (!create_view(&views[0], 0, "RetroDS", true, 720, 480) ||
		    !create_view(&views[1], 1, "RetroDS map", true, 720, 480)) {
			return false;
		}
	} else {
		nViews = 1;
		bool single = !strcmp(cfg->layout, "single");
		int ww = single ? 720 : 1440, wh = 480;
		if (getenv("SDL_BANANA_PANELS")) {
			/* BananaOS (no compositor): Banana's SDL makes the display both
			 * panels together; the window covers it, and is split like sway's */
			SDL_DisplayMode m;
			if (SDL_GetDesktopDisplayMode(0, &m) == 0 && m.w > 0 && m.h > 0) ww = m.w, wh = m.h;
			fprintf(stderr, "BananaOS: both panels as one window, %dx%d\n", ww, wh);
		}
		if (!create_view(&views[0], 0, "RetroDS", fullscreen, ww, wh)) return false;
	}
	ui_layout();
	return true;
}

static void text_cache_drop(void);
static void disc_drop(void);

/* After a wake (or a renderer reset): the textures ui.c keeps for itself
 * (the scaling pipeline's, the text images, the disc) are let go, to be
 * made again as they're next needed. */
SDL_Surface* image_load_mem(const unsigned char* data, size_t size); /* image.c */
/* The menus' picture icons (icons.h), each colour made once */
#define ICON_TINTS 24
static struct {
	int id;
	SDL_Color c;
	SDL_Texture* tex[2];
	int w, h;
} iconTint[ICON_TINTS];
static int nIconTint;
/* The theme check (issue #86, tools/theme_check.py): with RETRODS_THEME_AUDIT
 * set, what a frame drew that the theme decides (text, icons, keys, panels,
 * fills) is noted, and written beside each SHOT's picture as <picture>.draws,
 * one line each: its kind, screen, rect (in the screen's pixels), colour and
 * what else it has. The check measures each against the picture's own pixels
 * under it. The desktop only; nothing is noted without the variable. */
#ifndef __ANDROID__
#define AUDIT_MAX 4000
typedef struct {
	char kind; /* t text (bitmap font), l label (Barlow), i icon, k key, p panel, g group, f fill, d a dark layer (glass) */
	int screen, state, size, inactive;
	SDL_Rect r;
	SDL_Color c;
	char text[80];
} AuditItem;
static AuditItem* audit;
static int nAudit, auditOn = -1, auditInactive;
static SDL_Rect auditClip; /* (ui_clip's, the window's coordinates; w 0: none) */
static bool audit_on(void) {
	if (auditOn < 0) {
		auditOn = getenv("RETRODS_THEME_AUDIT") != NULL;
		if (auditOn) audit = calloc(AUDIT_MAX, sizeof(*audit));
		if (!audit) auditOn = 0;
	}
	return auditOn;
}
static void audit_add(char kind, int screen, SDL_Rect r, SDL_Color c, int state, int size, const char* text) {
	if (!audit_on() || nAudit >= AUDIT_MAX || screen < 0 || screen >= nScreens) return;
	if (auditClip.w && (kind == 't' || kind == 'l')) {
		/* (a scrolled list's line cut by the list's edge: what's under the rest of it isn't its background, and it's read whole a scroll later) */
		SDL_Rect w = { screens[screen].rect.x + r.x, screens[screen].rect.y + r.y, r.w, r.h }, in;
		if (!SDL_IntersectRect(&w, &auditClip, &in) || in.h < r.h) return;
		r.x += in.x - w.x, r.w = in.w;
	}
	AuditItem* a = &audit[nAudit++];
	a->kind = kind, a->screen = screen, a->r = r, a->c = c, a->state = state, a->size = size, a->inactive = auditInactive;
	a->text[0] = 0;
	if (text) {
		/* (one line, no quotes: the check reads it back by spaces) */
		int n = 0;
		for (const char* p = text; *p && n < (int) sizeof(a->text) - 1; ++p) a->text[n++] = *p == '\n' || *p == '\r' || *p == '\t' ? ' ' : *p;
		a->text[n] = 0;
	}
}
static void audit_write(const char* shot) {
	if (!audit_on()) return;
	char path[600];
	snprintf(path, sizeof(path), "%s.draws", shot);
	FILE* f = fopen(path, "w");
	if (!f) return;
	fprintf(f, "theme %s\n", ui_theme_light() ? "light" : "dark");
	for (int s = 0; s < nScreens; ++s) fprintf(f, "screen %d %d %d %d %d\n", s, screens[s].rect.x, screens[s].rect.y, screens[s].rect.w, screens[s].rect.h);
	for (int i = 0; i < nAudit; ++i) {
		AuditItem* a = &audit[i];
		fprintf(f, "%c %d %d %d %d %d %d %d %d %d %d %d %d %s\n", a->kind, a->screen, a->r.x, a->r.y, a->r.w, a->r.h, a->c.r, a->c.g, a->c.b, a->c.a,
		        a->state, a->size, a->inactive, a->text);
	}
	fclose(f);
}
#define AUDIT(...) audit_add(__VA_ARGS__)
#else
#define AUDIT(...) ((void) 0)
#endif

void ui_inactive(bool on) {
#ifndef __ANDROID__
	auditInactive = on;
#else
	(void) on;
#endif
}

static void icon_drop(void) {
	for (int i = 0; i < nIconTint; ++i) ui_free_image(iconTint[i].tex);
	nIconTint = 0;
}
void ui_icon(int screen, int id, SDL_Rect box, SDL_Color c) {
	if (id < 0 || id >= ICON_COUNT) return;
	AUDIT('i', screen, box, c, id, 0, NULL);
	int k = -1;
	for (int i = 0; i < nIconTint; ++i)
		if (iconTint[i].id == id && iconTint[i].c.r == c.r && iconTint[i].c.g == c.g && iconTint[i].c.b == c.b && iconTint[i].c.a == c.a) k = i;
	if (k < 0) {
		if (nIconTint == ICON_TINTS) icon_drop(); /* (full: made again as they're drawn) */
		SDL_Surface* s = image_load_mem(iconImages[id].png, iconImages[id].size);
		SDL_Surface* t = s ? SDL_ConvertSurfaceFormat(s, SDL_PIXELFORMAT_RGBA32, 0) : NULL;
		if (s) SDL_FreeSurface(s);
		if (!t) return;
		for (int y = 0; y < t->h; ++y) {
			Uint8* p = (Uint8*) t->pixels + y * t->pitch;
			for (int x = 0; x < t->w; ++x, p += 4) p[0] = c.r, p[1] = c.g, p[2] = c.b, p[3] = (Uint8) (p[3] * c.a / 255);
		}
		k = nIconTint++;
		iconTint[k].id = id, iconTint[k].c = c;
		iconTint[k].tex[0] = iconTint[k].tex[1] = NULL;
		if (!ui_load_surface(t, iconTint[k].tex, &iconTint[k].w, &iconTint[k].h, true)) {
			--nIconTint;
			return;
		}
	}
	ui_image(screen, iconTint[k].tex, iconTint[k].w, iconTint[k].h, "stretch", &box);
}

void ui_textures_reset(void) {
	for (int v = 0; v < 2; ++v) {
		for (int i = 0; i < PIPE_CACHE; ++i) {
			if (pipeTargets[v][i].tex) SDL_DestroyTexture(pipeTargets[v][i].tex);
			if (pipeGrids[v][i].tex) SDL_DestroyTexture(pipeGrids[v][i].tex);
			memset(&pipeTargets[v][i], 0, sizeof(pipeTargets[v][i]));
			memset(&pipeGrids[v][i], 0, sizeof(pipeGrids[v][i]));
		}
	}
	text_cache_drop();
	disc_drop();
	key_glass_drop();
	icon_drop();
	crt_free();
}

void ui_shutdown(void) {
	crt_free();
	for (int v = 0; v < 2; ++v) {
		for (int i = 0; i < PIPE_CACHE; ++i) {
			if (pipeTargets[v][i].tex) SDL_DestroyTexture(pipeTargets[v][i].tex);
			if (pipeGrids[v][i].tex) SDL_DestroyTexture(pipeGrids[v][i].tex);
		}
	}
	for (int i = 0; i < nViews; ++i) {
		if (i == 0 || views[i].ren != views[0].ren) SDL_DestroyRenderer(views[i].ren);
		if (views[i].win) SDL_DestroyWindow(views[i].win);
		if (views[i].surf) SDL_FreeSurface(views[i].surf);
		views[i] = (View) { 0 };
	}
	SDL_Quit();
}

static void layout_screens(void);

void ui_layout(void) {
	layout_screens();
	ui_layout_pictures();
}

bool ui_screens_differ(void) {
	if (nScreens < 2) return false;
	double a0 = (double) screens[0].rect.w / SDL_max(1, screens[0].rect.h);
	double a1 = (double) screens[1].rect.w / SDL_max(1, screens[1].rect.h);
	return fabs(a0 - a1) > 0.02 * SDL_max(a0, a1);
}

/* Dual-screen handhelds whose screens' sizes we know (docs/devices.csv): the
 * top and bottom screens' resolutions (either way round) and diagonals in
 * inches, for their pixels per inch, which what Android reports doesn't
 * always match. Two with the same resolutions (the Retroid Pocket Duo and
 * Duo Lite): the one nearer what the system reports, else the first.
 * And the gap between the two screens' pictures in mm, where someone has
 * measured it (0: not known): the Retroid Pocket Duo's 25 (the owner, Nov
 * 22, 2026; the Duo Lite taken as the same), the AYN Thor's 20 (two
 * players with calipers, 20 and 20.4 at its second hinge stop, Dec 9, 2026). */
static const struct {
	const char* name;
	int tw, th; float tin;
	int bw, bh; float bin;
	int gapMm;
	const char* brief; /* its name in a few letters, for the Gap between screens setting's "Automatic (Duo: 25 mm)" */
} knownDevices[] = {
	{ "AYN Thor", 1920, 1080, 6.0f, 1240, 1080, 3.92f, 20, "Thor" },
	{ "Retroid Pocket Duo", 1920, 1080, 5.5f, 1280, 960, 4.5f, 25, "Duo" },
	{ "Retroid Pocket Duo Lite", 1920, 1080, 5.5f, 1280, 960, 4.2f, 25, "Duo Lite" },
	{ "AYANEO Pocket DS", 1920, 1080, 7.0f, 1024, 768, 5.0f, 0, NULL },
	{ "Anbernic RG DDS", 1200, 720, 4.7f, 960, 720, 4.0f, 0, NULL },
	{ "Anbernic RG DS Plus", 1024, 768, 4.3f, 1024, 768, 4.3f, 0, NULL },
	{ "Anbernic RG DS", 640, 480, 4.0f, 640, 480, 4.0f, 0, NULL },
};

static bool same_res(int w, int h, int kw, int kh) {
	return (w == kw && h == kh) || (w == kh && h == kw);
}

/* the system's own figure: Android's DisplayMetrics, or SDL's with a window per display */
static float reported_ppi(int screen) {
	int v = screens[screen].view;
	float ppi = 0;
#ifdef __ANDROID__
	ppi = android_display_ppi(v);
#else
	if (nViews == 2) {
		float d = 0;
		int di = SDL_GetWindowDisplayIndex(views[v].win);
		if (di >= 0 && SDL_GetDisplayDPI(di, &d, NULL, NULL) == 0) ppi = d;
	}
#endif
	return ppi >= 80 && ppi <= 1000 ? ppi : 0; /* (anything else is a made-up value) */
}

/* the known device these two screens are (by their resolutions), or -1 */
static int known_device(void) {
	if (nScreens != 2) return -1;
	const SDL_Rect* t = &screens[0].rect;
	const SDL_Rect* b = &screens[1].rect;
	int pick = -1;
	float best = 1e9f, rb = reported_ppi(1);
	for (int i = 0; i < (int) SDL_arraysize(knownDevices); ++i) {
		if (!same_res(t->w, t->h, knownDevices[i].tw, knownDevices[i].th) || !same_res(b->w, b->h, knownDevices[i].bw, knownDevices[i].bh)) continue;
		float bp = hypotf(knownDevices[i].bw, knownDevices[i].bh) / knownDevices[i].bin;
		float d = rb > 0 ? fabsf(bp - rb) : (pick < 0 ? 0 : 1e9f);
		if (d < best) best = d, pick = i;
	}
	static int logged = -1;
	if (pick >= 0 && logged != pick) {
		logged = pick;
		if (knownDevices[pick].gapMm) fprintf(stderr, "screens: known device, %s (the gap between its screens: %d mm)\n", knownDevices[pick].name, knownDevices[pick].gapMm);
		else fprintf(stderr, "screens: known device, %s\n", knownDevices[pick].name);
	}
	return pick;
}

float ui_screen_ppi(int screen) {
	if (screen < 0 || screen >= nScreens) return 0;
	float top = 0, bottom = 0;
	if (cfg->screenPpi[0] && sscanf(cfg->screenPpi, "%f,%f", &top, &bottom) == 2 && top > 0 && bottom > 0) return screen ? bottom : top;
	int pick = known_device();
	if (pick >= 0) {
		return screen ? hypotf(knownDevices[pick].bw, knownDevices[pick].bh) / knownDevices[pick].bin
		              : hypotf(knownDevices[pick].tw, knownDevices[pick].th) / knownDevices[pick].tin;
	}
	return reported_ppi(screen);
}

bool ui_known_gap(const char** device, int* mm) {
	int pick = known_device();
	if (pick >= 0 && knownDevices[pick].gapMm > 0) {
		*device = knownDevices[pick].brief, *mm = knownDevices[pick].gapMm;
		return true;
	}
#ifdef __ANDROID__
	if (android_screen_gap_mm() > 0) { /* (by the model's name, where the screens' sizes didn't tell: the Duo) */
		*device = "Duo", *mm = android_screen_gap_mm();
		return true;
	}
#endif
	return false;
}

float ui_screen_gap_mm(void) {
	if (cfg->screenGapMm >= 0) return (float) cfg->screenGapMm; /* (the player's: Gap between screens) */
	const char* device;
	int mm;
	return ui_known_gap(&device, &mm) ? (float) mm : 0;
}

/* Each screen's pictures fill it, centred (GBA DS's screen shapes and
 * screen placement are gone: each screen keeps its own shape). */
void ui_layout_pictures(void) {
	for (int i = 0; i < nScreens; ++i) {
		screens[i].pic = (SDL_Rect) { 0, 0, screens[i].rect.w, screens[i].rect.h };
		screens[i].align = 0;
	}
}

static void layout_screens_inner(void);
/* Which screen the game is on (`swap`), until the player picks: the one
 * where a 4:3 picture is physically biggest, by each screen's size (the
 * known devices' table, else what the system reports). Within 10%, or with
 * the sizes unknown, the one closer in shape to 4:3. The Retroid Pocket
 * Duo: the bottom screen (2.7 inches tall either way; the bottom is 4:3).
 * The AYN Thor: the 6" top (2.9 inches tall, against 2.2 on its almost
 * square bottom screen), the map and items below. Two screens of a shape:
 * the first (top or left), as before. */
bool uiGameFirst; /* the game being played wants the first (top) screen (its module's gameFirst) */

static void layout_screens(void) {
	layout_screens_inner();
	if (nScreens < 2 || cfg->swapChosen) return;
	if (uiGameFirst) {
		/* (Final Fantasy VI: the game above, its battle windows and menu
		 * below, as the DS's Chrono Trigger did; FF6-6) */
		if (cfg->swap) fprintf(stderr, "screens: the game on the first screen, as this game wants\n");
		cfg->swap = false;
		return;
	}
	double off[2], tall[2];
	for (int i = 0; i < 2; ++i) {
		const SDL_Rect* r = &screens[i].rect;
		double a = r->h > 0 ? (double) r->w / r->h : 1;
		off[i] = fabs(log(a * 3 / 4));
		float ppi = ui_screen_ppi(i);
		tall[i] = ppi > 0 ? SDL_min(r->h, r->w * 3 / 4) / ppi : 0; /* the 4:3 picture's height, in inches */
	}
	bool sized = tall[0] > 0 && tall[1] > 0 && fabs(tall[0] - tall[1]) > 0.1 * SDL_max(tall[0], tall[1]);
	bool below = sized ? tall[1] > tall[0] : off[1] + 0.05 < off[0];
	if (cfg->swap != below) {
		cfg->swap = below;
		if (sized) fprintf(stderr, "screens: the game on the %s screen, where a 4:3 picture is biggest (%.2f against %.2f inches tall)\n",
		                   below ? "second" : "first", tall[below], tall[!below]);
		else fprintf(stderr, "screens: the game on the %s screen, the one closer to 4:3 (%dx%d, %dx%d)\n", below ? "second" : "first",
		             screens[0].rect.w, screens[0].rect.h, screens[1].rect.w, screens[1].rect.h);
	}
}

static void layout_screens_inner(void) {
	if (nViews == 2) {
		nScreens = 2;
#ifdef __ANDROID__
		/* screens in physical order as on ROCKNIX (0 top: the game; 1 bottom:
		 * the menus). Android doesn't say where its displays are: with two
		 * of a size, the activity's (view 0, display 0) is the bottom one,
		 * as on the RG DS; else the larger one is on top, as on the AYN Thor
		 * (1920x1080 over 1240x1080) and other clamshells. top_screen = app
		 * / second says which instead. */
		int w0, h0, w1, h1;
		view_size(0, &w0, &h0);
		view_size(1, &w1, &h1);
		bool appOnTop = !strcmp(cfg->topScreen, "app") ? true
		                : !strcmp(cfg->topScreen, "second") ? false
		                : (long) w0 * h0 > (long) w1 * h1 * 11 / 10;
		static int logged = -1;
		if (logged != appOnTop) {
			logged = appOnTop;
			fprintf(stderr, "screens: %s on top (%dx%d over %dx%d; top_screen = %s)\n", appOnTop ? "the app's display" : "the second display",
			        appOnTop ? w0 : w1, appOnTop ? h0 : h1, appOnTop ? w1 : w0, appOnTop ? h1 : h0, cfg->topScreen);
		}
#endif
		for (int i = 0; i < 2; ++i) {
			int w, h;
			view_size(i, &w, &h);
#ifdef __ANDROID__
			screens[appOnTop ? i : 1 - i] = (Screen) { i, { 0, 0, w, h } };
#else
			screens[i] = (Screen) { i, { 0, 0, w, h } };
#endif
		}
		return;
	}
	int w, h;
	SDL_GetRendererOutputSize(views[0].ren, &w, &h);
	/* tests: two screens of other sizes stacked in the window (the top one
	 * first), as on devices whose screens differ: RETRODS_SCREENS=1920x1080,1240x1080
	 * (with RETRODS_WINDOW the larger width x the heights together) */
	int tw0, th0, tw1, th1;
	if (getenv("RETRODS_SCREENS") && sscanf(getenv("RETRODS_SCREENS"), "%dx%d,%dx%d", &tw0, &th0, &tw1, &th1) == 4) {
		nScreens = 2;
		screens[0] = (Screen) { 0, { (w - tw0) / 2, 0, tw0, th0 } };
		screens[1] = (Screen) { 0, { (w - tw1) / 2, th0, tw1, th1 } };
		return;
	}
	const char* lay = cfg->layout;
	/* a hinge across the middle of one display (Surface Duo spanned over
	 * both screens, issue #48): a screen each side of it, the hinge's
	 * pixels left out */
	int gap = 0;
#ifdef __ANDROID__
	gap = android_hinge_gap(w, h);
#endif
	if (!strcmp(lay, "auto") || !strcmp(lay, "dual")) {
		if (gap > 0) lay = h > w ? "span-v" : "span-h";
		else lay = w >= h * 18 / 10 ? "span-h" : h >= w * 12 / 10 ? "span-v" : "single";
	}
	static char logged[48];
	char line[48];
	snprintf(line, sizeof(line), "%dx%d %s gap %d", w, h, lay, gap);
	if (strcmp(line, logged)) snprintf(logged, sizeof(logged), "%s", line), fprintf(stderr, "screens: one window, %s\n", line);
	if (!strcmp(lay, "span-h")) {
		nScreens = 2;
		int s = (w - gap) / 2;
		screens[0] = (Screen) { 0, { 0, 0, s, h } };
		screens[1] = (Screen) { 0, { s + gap, 0, w - s - gap, h } };
	} else if (!strcmp(lay, "span-v")) {
		nScreens = 2;
		int s = (h - gap) / 2;
		screens[0] = (Screen) { 0, { 0, 0, w, s } };
		screens[1] = (Screen) { 0, { 0, s + gap, w, h - s - gap } };
	} else {
		nScreens = 1;
		screens[0] = (Screen) { 0, { 0, 0, w, h } };
	}
}

static void sway_span(void) {
	if (!cfg->sway || !getenv("SWAYSOCK") || nViews != 1 || !strcmp(cfg->layout, "single")) return;
	char cmd[256];
	snprintf(cmd, sizeof(cmd), "swaymsg '[pid=%d] fullscreen enable global' >/dev/null 2>&1", (int) getpid());
	if (system(cmd) != 0) fprintf(stderr, "note: swaymsg global fullscreen failed\n");
}

/* The clock animations and timed things run on: SDL's, or, in the tests'
 * exact mode (RETRODS_SYNC=1), one that goes on exactly a game frame each
 * tick, so a slide, a glide or a blink is at the same place at the same
 * tick on every run, however fast the machine runs it. */
static bool clock_sync(void) {
	static int sync = -1;
	if (sync < 0) sync = getenv("RETRODS_SYNC") && atoi(getenv("RETRODS_SYNC"));
	return sync;
}
Uint64 ui_clock(void) {
	if (!clock_sync()) return SDL_GetPerformanceCounter();
	return (Uint64) ((double) ticks * (double) SDL_GetPerformanceFrequency() / 60.0988);
}
Uint32 ui_clock_ms(void) {
	if (!clock_sync()) return SDL_GetTicks();
	return (Uint32) ((double) ticks * 1000.0 / 60.0988);
}

void ui_tick(void) {
	++ticks;
	if (ticks == 2 || ticks == 30 || ticks == 120) sway_span();
	run_script();
	if (cfg->quitAfter && (long) ticks >= cfg->quitAfter) uiQuit = 1;
}

uint64_t ui_ticks(void) {
	return ticks;
}

static bool touchFollows = true;
void ui_touch_follow(bool on) {
	touchFollows = on;
#ifdef __ANDROID__
	if (!on) lastTouchScreen = -1;
#endif
}

int ui_touch_screen(void) {
	if (nScreens < 2) return 0;
#ifdef __ANDROID__
	if (touchFollows && lastTouchScreen >= 0 && lastTouchScreen < nScreens) return lastTouchScreen;
#endif
	return !strcmp(cfg->touchScreen, "first") ? 0 : 1;
}

int ui_other_screen(void) {
	if (nScreens < 2) return 0;
	return 1 - ui_touch_screen();
}

/* ------------------------------------------------------------- input */

static int view_of_window(Uint32 id) {
#ifdef __ANDROID__
	if (id == RETRODS_SECOND_WINDOW_ID) return nViews == 2 ? 1 : -1;
	if (id == RETRODS_MAIN_WINDOW_ID) return 0;
#endif
	for (int i = 0; i < nViews; ++i) {
		if (SDL_GetWindowID(views[i].win) == id) return i;
	}
	return -1;
}

void ui_set_pinch(bool on) {
	pinchOn = on;
}

static void queue_pointer(int kind, int view, float px, float py, bool normalized) {
	if (kind >= 4 && !pinchOn) return;
	Pointer p = { kind, 0, 0, 0, 0 };
	int ts = ui_touch_screen();
	if (normalized && !strcmp(cfg->touchMap, "screen")) {
		/* touch panel coordinates cover just the touch screen (a finger on
		 * its right or bottom edge comes as 1.0, or a little past 0-1 as it
		 * slides off: kept on the screen, so a lift there isn't lost) */
		p.screen = ts;
		p.x = SDL_clamp((int) (px * screens[ts].rect.w), 0, screens[ts].rect.w - 1);
		p.y = SDL_clamp((int) (py * screens[ts].rect.h), 0, screens[ts].rect.h - 1);
		if (kind == 4) p.span = pinchSpan * screens[ts].rect.w;
	} else {
		if (view < 0) view = screens[ts].view;
		int w, h;
		view_size(view, &w, &h);
		int x, y;
		if (normalized) {
			/* (kept in the view: 1.0 at the right or bottom edge, a little
			 * past 0-1 sliding off; dropped, a lift there would be lost) */
			x = SDL_clamp((int) (px * w), 0, w - 1);
			y = SDL_clamp((int) (py * h), 0, h - 1);
			if (kind == 4) p.span = pinchSpan * w;
		} else {
			int ww, wh;
			SDL_GetWindowSize(views[view].win, &ww, &wh);
			x = (int) (px * w / (ww ? ww : 1));
			y = (int) (py * h / (wh ? wh : 1));
		}
		p.screen = -1;
		for (int i = 0; i < nScreens; ++i) {
			SDL_Rect* r = &screens[i].rect;
			if (screens[i].view == view && x >= r->x && x < r->x + r->w && y >= r->y && y < r->y + r->h) {
				p.screen = i;
				p.x = x - r->x;
				p.y = y - r->y;
			}
		}
		if (p.screen < 0) return;
	}
	if (debug) fprintf(stderr, "pointer kind %d screen %d at %d,%d\n", p.kind, p.screen, p.x, p.y);
#ifdef __ANDROID__
	if (p.kind == 1 || p.kind == 2) {
		fprintf(stderr, "touch %s on screen %d (%s display) at %d,%d\n", p.kind == 1 ? "down" : "up", p.screen,
		        screens[p.screen].view == 0 ? "game activity's" : "second", p.x, p.y);
	}
	if (p.kind == 1) lastTouchScreen = p.screen;
#endif
	int next = (pqTail + 1) % PQ;
	if (next != pqHead) {
		pq[pqTail] = p;
		pqTail = next;
	}
}

static void queue_screen_pointer(int kind, int screen, float fx, float fy, float span) {
	if (screen < 0 || screen >= nScreens || (kind >= 4 && !pinchOn)) return;
	const SDL_Rect* r = &screens[screen].rect;
	Pointer p = { kind, screen, SDL_clamp((int) (fx * r->w), 0, r->w - 1), SDL_clamp((int) (fy * r->h), 0, r->h - 1), span * r->w };
	if (debug) fprintf(stderr, "pointer kind %d screen %d at %d,%d (script)\n", p.kind, p.screen, p.x, p.y);
	int next = (pqTail + 1) % PQ;
	if (next != pqHead) {
		pq[pqTail] = p;
		pqTail = next;
	}
}

static uint64_t pointerTick = (uint64_t) -1; /* the tick a pointer event was last handed out */
bool ui_next_pointer(Pointer* p) {
	if (pqHead == pqTail) return false;
	*p = pq[pqHead];
	pqHead = (pqHead + 1) % PQ;
	pointerTick = ticks;
	return true;
}

bool ui_input_now(void) {
	for (int b = 0; b < B_COUNT; ++b)
		if (btnNow[b] || btnPrev[b]) return true;
	return pointerTick == ticks;
}

static bool mouseDown;
static void (*backgroundFn)(void);
#ifdef __ANDROID__
static void retained_invalidate(void);
#endif

void ui_on_background(void (*fn)(void)) {
	backgroundFn = fn;
}

static void (*foregroundFn)(void);

void ui_on_foreground(void (*fn)(void)) {
	foregroundFn = fn;
}

#if defined(__linux__) && !defined(__ANDROID__)
#include <fcntl.h>
#include <linux/input.h>
#include <sys/ioctl.h>
/* touch_device: the touchscreen read straight from its input device. One
 * finger: its position and whether it's down, sent on as SDL's would be. */
static int evTouchFd = -2; /* -2: not opened yet; -1: none */
static int evVolFd = -2;   /* the volume keys' device, the same way */
static struct { int min, max; } evAx[2];
static int evX, evY, evDown, evWasDown, evLogged;
static bool evMoved;

static void evdev_touch_poll(void) {
	if (evTouchFd == -2) {
		evTouchFd = -1;
		if (!cfg->touchDevice[0]) return;
		evTouchFd = open(cfg->touchDevice, O_RDONLY | O_NONBLOCK | O_CLOEXEC);
		if (evTouchFd < 0) {
			fprintf(stderr, "touch device %s: can't open it\n", cfg->touchDevice);
			return;
		}
		for (int a = 0; a < 2; ++a) {
			struct input_absinfo ai = { 0 };
			if (ioctl(evTouchFd, EVIOCGABS(a ? ABS_MT_POSITION_Y : ABS_MT_POSITION_X), &ai) < 0 || ai.maximum <= ai.minimum) {
				ioctl(evTouchFd, EVIOCGABS(a ? ABS_Y : ABS_X), &ai);
			}
			evAx[a].min = ai.minimum, evAx[a].max = ai.maximum;
		}
		if (cfg->touchRotate < 0) cfg->touchRotate = evAx[0].max - evAx[0].min >= evAx[1].max - evAx[1].min ? 0 : 90;
		/* ours alone while RetroDS runs (fails if another program holds it) */
		int grab = ioctl(evTouchFd, EVIOCGRAB, 1);
		char name[64] = "?";
		ioctl(evTouchFd, EVIOCGNAME(sizeof(name)), name);
		fprintf(stderr, "touch device %s (%s): x %d..%d, y %d..%d, turned %d degrees%s\n", cfg->touchDevice, name, evAx[0].min,
		        evAx[0].max, evAx[1].min, evAx[1].max, cfg->touchRotate, grab < 0 ? ", held by another program" : "");
	}
	if (evTouchFd < 0) return;
	struct input_event ie[64];
	ssize_t n;
	while ((n = read(evTouchFd, ie, sizeof(ie))) > 0) {
		for (int i = 0; i < (int) (n / sizeof(ie[0])); ++i) {
			const struct input_event* e = &ie[i];
			static int rawEv;
			if (debug && rawEv < 24 && e->type != EV_SYN) {
				++rawEv;
				fprintf(stderr, "touch device event: type %d code %d value %d\n", e->type, e->code, e->value);
			}
			if (e->type == EV_ABS && (e->code == ABS_MT_POSITION_X || e->code == ABS_X)) evX = e->value, evMoved = true;
			else if (e->type == EV_ABS && (e->code == ABS_MT_POSITION_Y || e->code == ABS_Y)) evY = e->value, evMoved = true;
			else if (e->type == EV_KEY && e->code == BTN_TOUCH) evDown = e->value != 0;
			else if (e->type == EV_ABS && e->code == ABS_MT_TRACKING_ID) evDown = e->value >= 0;
			else if (e->type == EV_SYN && e->code == SYN_REPORT) {
				float fx = (float) (evX - evAx[0].min) / SDL_max(1, evAx[0].max - evAx[0].min);
				float fy = (float) (evY - evAx[1].min) / SDL_max(1, evAx[1].max - evAx[1].min);
				float nx = fx, ny = fy;
				switch (cfg->touchRotate) {
				case 90: nx = fy, ny = 1 - fx; break;
				case 180: nx = 1 - fx, ny = 1 - fy; break;
				case 270: nx = 1 - fy, ny = fx; break;
				}
				nx = SDL_clamp(nx, 0.0f, 1.0f), ny = SDL_clamp(ny, 0.0f, 1.0f);
				int kind = evDown && !evWasDown ? 1 : !evDown && evWasDown ? 2 : evDown && evMoved ? 3 : 0;
				if (kind && kind != 3 && (debug || evLogged < 6)) {
					++evLogged;
					fprintf(stderr, "touch %s: raw %d,%d -> %.3f,%.3f\n", kind == 1 ? "down" : "up", evX, evY, nx, ny);
				}
				if (kind) queue_pointer(kind, -1, nx, ny, true);
				evWasDown = evDown;
				evMoved = false;
			}
		}
	}
}

/* RetroDS's own volume, where the system leaves the volume keys to the
 * program running (launch.sh sets RETRODS_VOLUME to the file that keeps it:
 * the RG DS Plus's Stock Linux OS, whose ports play straight to the sound card).
 * The keys come as key events, from their input device, or as raw joystick
 * buttons (RETRODS_VOLUME_BUTTONS=up,down). */
static int softVolume = -1; /* 0-100; -1: not read yet */

static const char* volume_file(void) {
	return getenv("RETRODS_VOLUME");
}

int ui_volume(void) {
	if (softVolume < 0) {
		softVolume = 100;
		FILE* f = volume_file() ? fopen(volume_file(), "r") : NULL;
		if (f) {
			int v;
			if (fscanf(f, "%d", &v) == 1) softVolume = SDL_clamp(v, 0, 100);
			fclose(f);
		}
	}
	return softVolume;
}

static void volume_key(bool up) {
	if (!volume_file()) return;
	softVolume = SDL_clamp(ui_volume() + (up ? 5 : -5), 0, 100);
	FILE* f = fopen(volume_file(), "w");
	if (f) {
		fprintf(f, "%d\n", softVolume);
		fclose(f);
	}
	static int volLogged;
	if (debug || volLogged++ < 8) fprintf(stderr, "volume %s: %d%%\n", up ? "up" : "down", softVolume);
	ui_osd("Volume %d%%", softVolume);
}

static void volume_button(int button) {
	static int vb[2] = { -2, -2 };
	if (vb[0] == -2) {
		vb[0] = vb[1] = -1;
		const char* e = getenv("RETRODS_VOLUME_BUTTONS");
		if (e) sscanf(e, "%d,%d", &vb[0], &vb[1]);
	}
	if (button >= 0 && button == vb[0]) volume_key(true);
	else if (button >= 0 && button == vb[1]) volume_key(false);
}

#define EVBIT(b, n) ((b)[(n) / 8] & (1 << ((n) % 8)))
static void evdev_volume_poll(void) {
	if (evVolFd == -2) {
		evVolFd = -1;
		if (!volume_file()) return;
		for (int i = 0; i < 32 && evVolFd < 0; ++i) {
			char path[32];
			snprintf(path, sizeof(path), "/dev/input/event%d", i);
			int fd = open(path, O_RDONLY | O_NONBLOCK | O_CLOEXEC);
			if (fd < 0) continue;
			unsigned char keys[KEY_MAX / 8 + 1] = { 0 };
			unsigned char abs[ABS_MAX / 8 + 1] = { 0 };
			ioctl(fd, EVIOCGBIT(EV_KEY, sizeof(keys)), keys);
			ioctl(fd, EVIOCGBIT(EV_ABS, sizeof(abs)), abs);
			bool other = false, anyAbs = false;
			for (int k = 0; k < KEY_MAX; ++k) {
				if (EVBIT(keys, k) && k != KEY_VOLUMEUP && k != KEY_VOLUMEDOWN && k != KEY_MUTE) other = true;
			}
			for (int a = 0; a < ABS_MAX; ++a) anyAbs |= EVBIT(abs, a) != 0;
			if (!EVBIT(keys, KEY_VOLUMEUP) || anyAbs) {
				close(fd);
				continue;
			}
			char name[64] = "?";
			ioctl(fd, EVIOCGNAME(sizeof(name)), name);
			int grab = other ? -1 : ioctl(fd, EVIOCGRAB, 1);
			fprintf(stderr, "volume keys: %s (%s)%s\n", path, name, grab == 0 ? ", ours alone" : other ? ", shared (it has other keys)" : ", shared (held by another program)");
			evVolFd = fd;
		}
		if (evVolFd < 0) fprintf(stderr, "volume keys: no input device has them\n");
	}
	if (evVolFd < 0) return;
	struct input_event ie[16];
	ssize_t n;
	while ((n = read(evVolFd, ie, sizeof(ie))) > 0) {
		for (int i = 0; i < (int) (n / sizeof(ie[0])); ++i) {
			/* presses and auto-repeats */
			if (ie[i].type == EV_KEY && ie[i].value && (ie[i].code == KEY_VOLUMEUP || ie[i].code == KEY_VOLUMEDOWN)) {
				volume_key(ie[i].code == KEY_VOLUMEUP);
			}
		}
	}
}
#else
static void evdev_touch_poll(void) {}
static void evdev_volume_poll(void) {}
static void volume_key(bool up) { (void) up; }
int ui_volume(void) { return 100; }
static void volume_button(int button) { (void) button; }
static const int evVolFd = -1;
#endif

static bool renderReset; /* the renderer lost its textures (SDL told us) */

bool ui_render_reset(void) {
	bool r = renderReset;
	renderReset = false;
	return r;
}

bool ui_events(void) {
	evdev_touch_poll();
	evdev_volume_poll();
	SDL_Event ev;
	while (SDL_PollEvent(&ev)) {
#ifdef __ANDROID__
		/* touches from Java (android.h: their own event type, which SDL's
		 * renderer leaves as they are) */
		if (ev.type && ev.type == android_touch_event()) {
			float tx, ty;
			android_touch_pos(&ev, &tx, &ty);
			static int javaTouchesLogged;
			/* (kind 4: the fingers' distance apart above the kind's four bits) */
			int kind = ev.user.code & 15;
			pinchSpan = (float) ((unsigned) ev.user.code >> 4) / 4096.0f;
			if ((debug || javaTouchesLogged < 6) && (kind == 1 || kind == 2)) {
				++javaTouchesLogged;
				fprintf(stderr, "finger %s %.3f,%.3f window %u\n", kind == 1 ? "down" : "up", tx, ty, ev.user.windowID);
			}
			queue_pointer(kind, view_of_window(ev.user.windowID), tx, ty, true);
			continue;
		}
#endif
		switch (ev.type) {
		case SDL_QUIT:
			uiQuit = 1;
			break;
		case SDL_APP_WILLENTERBACKGROUND:
			/* now: SDL stops this thread at its next event pump (Android) */
			fprintf(stderr, "going to the background\n");
			mic_close_now(); /* (#268: whatever was going on) */
			if (backgroundFn) backgroundFn();
#ifdef __ANDROID__
			android_second_restore(); /* SDL puts its own surfaces away for the pause */
#endif
			break;
		case SDL_RENDER_DEVICE_RESET:
		case SDL_RENDER_TARGETS_RESET:
			fprintf(stderr, "the renderer was reset (%s)\n", ev.type == SDL_RENDER_DEVICE_RESET ? "device" : "targets");
			renderReset = true;
			break;
		case SDL_APP_DIDENTERFOREGROUND:
			fprintf(stderr, "back in the foreground\n");
#ifdef __ANDROID__
			retained_invalidate(); /* SDL's window surface is a new one: redraw both screens */
#endif
			if (foregroundFn) foregroundFn();
			break;
		case SDL_CONTROLLERDEVICEADDED:
		case SDL_JOYDEVICEADDED:
			open_pads();
			break;
		case SDL_WINDOWEVENT:
			if (ev.window.event == SDL_WINDOWEVENT_SIZE_CHANGED || ev.window.event == SDL_WINDOWEVENT_RESIZED) {
				ui_layout();
			}
			break;
		case SDL_JOYHATMOTION:
			if (ev.jhat.value != SDL_HAT_CENTERED) raw_push('h', ev.jhat.which, ev.jhat.hat, ev.jhat.value);
			break;
		case SDL_JOYAXISMOTION:
			raw_push('a', ev.jaxis.which, ev.jaxis.axis, ev.jaxis.value);
			break;
		case SDL_JOYBUTTONDOWN:
			raw_push('b', ev.jbutton.which, ev.jbutton.button, 1);
#ifdef __ANDROID__
			/* buttons outside the standard set (15 L2, 16 R2, 17 C, 18 Z...) */
			if (!debug && ev.jbutton.button >= 15) fprintf(stderr, "raw joystick button %d\n", ev.jbutton.button);
#endif
			{
				static int rawLogged;
				if (debug || rawLogged++ < 8) fprintf(stderr, "raw joystick %d button %d (use home_button = %d to make it HOME)\n",
				                                      (int) ev.jbutton.which, ev.jbutton.button, ev.jbutton.button);
			}
			volume_button(ev.jbutton.button);
			break;
		case SDL_CONTROLLERBUTTONDOWN:
			{
				static int padLogged;
				if (debug || padLogged++ < 8) fprintf(stderr, "controller button %s\n", SDL_GameControllerGetStringForButton(ev.cbutton.button));
			}
			break;
		case SDL_TEXTINPUT:
			if (textOn && strlen(textBuf) + strlen(ev.text.text) < sizeof(textBuf)) strcat(textBuf, ev.text.text);
			break;
		case SDL_KEYDOWN: {
			if (textOn) {
				SDL_Scancode sc = ev.key.keysym.scancode;
				size_t n = strlen(textBuf);
				if (sc == SDL_SCANCODE_BACKSPACE) {
					while (n && ((unsigned char) textBuf[n - 1] & 0xC0) == 0x80) --n; /* (a whole UTF-8 character) */
					if (n) textBuf[n - 1] = 0;
				} else if (sc == SDL_SCANCODE_RETURN || sc == SDL_SCANCODE_KP_ENTER) {
					textDone = 1;
				} else if (sc == SDL_SCANCODE_ESCAPE) {
					textDone = -1;
				} else if (sc == SDL_SCANCODE_V && (ev.key.keysym.mod & KMOD_CTRL) && SDL_HasClipboardText()) {
					/* pasted (an API key is long to type); the clipboard's copy wiped once used */
					char* clip = SDL_GetClipboardText();
					if (clip) {
						size_t k = strlen(clip);
						while (k && (clip[k - 1] == '\n' || clip[k - 1] == '\r' || clip[k - 1] == ' ')) --k;
						if (n + k < sizeof(textBuf)) memcpy(textBuf + n, clip, k), textBuf[n + k] = 0;
						SDL_memset(clip, 0, strlen(clip));
						SDL_free(clip);
					}
				}
				break;
			}
			if (!ev.key.repeat) raw_push('k', -1, ev.key.keysym.scancode, 1);
			static int keysLogged;
			if (debug || keysLogged++ < 6) fprintf(stderr, "key %s\n", SDL_GetKeyName(ev.key.keysym.sym));
#if defined(__linux__) && !defined(__ANDROID__)
			/* the volume keys, where the system leaves them to us */
			SDL_Scancode sc = ev.key.keysym.scancode;
			if ((sc == SDL_SCANCODE_VOLUMEUP || sc == SDL_SCANCODE_VOLUMEDOWN) && evVolFd < 0) volume_key(sc == SDL_SCANCODE_VOLUMEUP);
#endif
			break;
		}
		case SDL_FINGERDOWN:
		case SDL_FINGERUP:
		case SDL_FINGERMOTION:
#if defined(__linux__) && !defined(__ANDROID__)
			if (evTouchFd >= 0) break; /* (touch_device: read there) */
#endif
			static int touchesLogged;
			if ((debug || touchesLogged < 6) && ev.type != SDL_FINGERMOTION) {
				++touchesLogged;
				fprintf(stderr, "finger %s %.3f,%.3f window %u\n", ev.type == SDL_FINGERDOWN ? "down" : "up",
				        ev.tfinger.x, ev.tfinger.y, ev.tfinger.windowID);
			}
			queue_pointer(ev.type == SDL_FINGERDOWN ? 1 : ev.type == SDL_FINGERUP ? 2 : 3,
			              view_of_window(ev.tfinger.windowID), ev.tfinger.x, ev.tfinger.y, true);
			break;
		case SDL_MOUSEBUTTONDOWN:
		case SDL_MOUSEBUTTONUP: {
			static int clicksLogged;
			if (clicksLogged < 6 && ev.type == SDL_MOUSEBUTTONDOWN) {
				++clicksLogged;
				fprintf(stderr, "mouse down %d,%d window %u%s\n", ev.button.x, ev.button.y, ev.button.windowID,
				        ev.button.which == SDL_TOUCH_MOUSEID ? " (from touch)" : "");
			}
		}
			if (ev.button.which == SDL_TOUCH_MOUSEID) break;
			mouseDown = ev.type == SDL_MOUSEBUTTONDOWN;
			queue_pointer(mouseDown ? 1 : 2, view_of_window(ev.button.windowID), ev.button.x, ev.button.y, false);
			break;
		case SDL_MOUSEMOTION:
			if (ev.motion.which == SDL_TOUCH_MOUSEID || !mouseDown) break;
			queue_pointer(3, view_of_window(ev.motion.windowID), ev.motion.x, ev.motion.y, false);
			break;
		}
	}
	return !uiQuit;
}

void ui_read_buttons(void) {
	memcpy(btnPrev, btnNow, sizeof(btnNow));
	memset(btnNow, 0, sizeof(btnNow));
	bool phys[SDL_CONTROLLER_BUTTON_MAX] = { 0 };
	bool l2 = false, r2 = false;
	stickX = stickY = 0;
	for (int p = 0; p < 8; ++p) {
		SDL_GameController* gc = pads[p];
		if (!gc) continue;
		bool pb[SDL_CONTROLLER_BUTTON_MAX];
		for (int b = 0; b < SDL_CONTROLLER_BUTTON_MAX; ++b) pb[b] = SDL_GameControllerGetButton(gc, b);
#ifdef __ANDROID__
		if (!padUserMapped[p]) {
			/* GammaOS reports the face buttons by their printed (Nintendo)
			 * labels, so SDL's A is the right button and B the bottom one.
			 * Everything below works by position (as on ROCKNIX: B right, A
			 * bottom), so swap back. X (top) and Y (left) already match. A
			 * mapping made with the button mapper is by position already. */
			bool a = pb[SDL_CONTROLLER_BUTTON_A];
			pb[SDL_CONTROLLER_BUTTON_A] = pb[SDL_CONTROLLER_BUTTON_B];
			pb[SDL_CONTROLLER_BUTTON_B] = a;
		}
#endif
		for (int b = 0; b < SDL_CONTROLLER_BUTTON_MAX; ++b) {
			if (pb[b]) phys[b] = true;
		}
		if (SDL_GameControllerGetAxis(gc, SDL_CONTROLLER_AXIS_TRIGGERLEFT) > 16000) l2 = true;
		if (SDL_GameControllerGetAxis(gc, SDL_CONTROLLER_AXIS_TRIGGERRIGHT) > 16000) r2 = true;
#ifdef __ANDROID__
		/* digital L2 / R2 keys arrive as raw joystick buttons 15 / 16, which
		 * SDL's Android controller mapping leaves out (it only maps analog
		 * trigger axes) */
		SDL_Joystick* js = padUserMapped[p] ? NULL : SDL_GameControllerGetJoystick(gc); /* (mapped: as the mapping says) */
		if (js && SDL_JoystickGetButton(js, 15)) l2 = true;
		if (js && SDL_JoystickGetButton(js, 16)) r2 = true;
#endif
		int lx = SDL_GameControllerGetAxis(gc, SDL_CONTROLLER_AXIS_LEFTX);
		int ly = SDL_GameControllerGetAxis(gc, SDL_CONTROLLER_AXIS_LEFTY);
		/* (of several pads, the one pushed furthest) */
		if (abs(lx) + abs(ly) > abs(stickX) + abs(stickY)) stickX = lx, stickY = ly;
		if (stickDpad) { /* (left_stick_dpad: off in a game, the stick does nothing there) */
			if (lx < -16000) phys[SDL_CONTROLLER_BUTTON_DPAD_LEFT] = true;
			if (lx > 16000) phys[SDL_CONTROLLER_BUTTON_DPAD_RIGHT] = true;
			if (ly < -16000) phys[SDL_CONTROLLER_BUTTON_DPAD_UP] = true;
			if (ly > 16000) phys[SDL_CONTROLLER_BUTTON_DPAD_DOWN] = true;
		}
	}
	bool rawHome = false;
	if (cfg->homeButton >= 0) {
		for (int p = 0; p < 8; ++p) {
			SDL_Joystick* j = pads[p] ? SDL_GameControllerGetJoystick(pads[p]) : rawJoys[p];
			if (j && cfg->homeButton < SDL_JoystickNumButtons(j) && SDL_JoystickGetButton(j, cfg->homeButton)) rawHome = true;
		}
	}
	/* GBA-style: A is the right face button, B the bottom one */
	btnNow[B_A] = phys[SDL_CONTROLLER_BUTTON_B];
	btnNow[B_B] = phys[SDL_CONTROLLER_BUTTON_A];
	btnNow[B_X] = phys[SDL_CONTROLLER_BUTTON_X];
	btnNow[B_Y] = phys[SDL_CONTROLLER_BUTTON_Y];
	btnNow[B_START] = phys[SDL_CONTROLLER_BUTTON_START];
	btnNow[B_SELECT] = phys[SDL_CONTROLLER_BUTTON_BACK];
	btnNow[B_HOME] = phys[SDL_CONTROLLER_BUTTON_GUIDE] || rawHome;
	btnNow[B_L] = phys[SDL_CONTROLLER_BUTTON_LEFTSHOULDER];
	btnNow[B_R] = phys[SDL_CONTROLLER_BUTTON_RIGHTSHOULDER];
	btnNow[B_L2] = l2;
	btnNow[B_R2] = r2;
	btnNow[B_L3] = phys[SDL_CONTROLLER_BUTTON_LEFTSTICK];
	btnNow[B_UP] = phys[SDL_CONTROLLER_BUTTON_DPAD_UP];
	btnNow[B_DOWN] = phys[SDL_CONTROLLER_BUTTON_DPAD_DOWN];
	btnNow[B_LEFT] = phys[SDL_CONTROLLER_BUTTON_DPAD_LEFT];
	btnNow[B_RIGHT] = phys[SDL_CONTROLLER_BUTTON_DPAD_RIGHT];

	/* keyboard (desktop testing, and devices whose HOME key arrives as a key;
	 * not while text is typed) */
	static const Uint8 none[SDL_NUM_SCANCODES];
	const Uint8* k = textOn ? none : SDL_GetKeyboardState(NULL);
	if (k[SDL_SCANCODE_X]) btnNow[B_A] = true;
	if (k[SDL_SCANCODE_Z]) btnNow[B_B] = true;
	if (k[SDL_SCANCODE_A]) btnNow[B_L] = true;
	if (k[SDL_SCANCODE_S]) btnNow[B_R] = true;
	if (k[SDL_SCANCODE_RETURN]) btnNow[B_START] = true;
	if (k[SDL_SCANCODE_BACKSPACE] || k[SDL_SCANCODE_RSHIFT]) btnNow[B_SELECT] = true;
	if (k[SDL_SCANCODE_UP]) btnNow[B_UP] = true;
	if (k[SDL_SCANCODE_DOWN]) btnNow[B_DOWN] = true;
	if (k[SDL_SCANCODE_LEFT]) btnNow[B_LEFT] = true;
	if (k[SDL_SCANCODE_RIGHT]) btnNow[B_RIGHT] = true;
	if (k[SDL_SCANCODE_TAB]) btnNow[B_L2] = true;
	if (k[SDL_SCANCODE_SPACE]) btnNow[B_R2] = true;
	if (k[SDL_SCANCODE_Q]) btnNow[B_L3] = true;
	if (k[SDL_SCANCODE_ESCAPE] || k[SDL_SCANCODE_F1] || k[SDL_SCANCODE_HOME] || k[SDL_SCANCODE_AC_HOME] ||
	    k[SDL_SCANCODE_MENU] || k[SDL_SCANCODE_APPLICATION]) {
		btnNow[B_HOME] = true;
	}
#ifdef __ANDROID__
	if (k[SDL_SCANCODE_AC_BACK]) btnNow[B_HOME] = true; /* Android keeps HOME; BACK stands in */
#endif

	for (int i = 0; i < B_COUNT; ++i) {
		if (scriptBtns & (1u << i)) btnNow[i] = true;
	}
}

void ui_text_entry(bool on, const char* initial) {
	textOn = on;
	textDone = 0;
	snprintf(textBuf, sizeof(textBuf), "%s", on && initial ? initial : "");
	if (on) SDL_StartTextInput();
	else SDL_StopTextInput();
}

const char* ui_text_typed(void) {
	return textBuf;
}

int ui_text_done(void) {
	int d = textDone;
	textDone = 0;
	return d;
}

/* ------------------------------------------------------------- drawing */

/* Texture contents changed: SDL_UpdateTexture, noted so the software view
 * (below) knows its picture changed. */
#define TEXVER_N 64
static struct {
	SDL_Texture* t;
	uint32_t v;
} texVer[TEXVER_N];

static uint32_t tex_version(SDL_Texture* t) {
	for (int i = 0; i < TEXVER_N; ++i) {
		if (texVer[i].t == t) return texVer[i].v;
	}
	return 0;
}

/* Colour correction: mGBA's GBA Color shader (res/shaders/gba-color.shader,
 * by Pokefan531 and hunterk), as mGBA runs it by default (color_mode 1,
 * sRGB; darken_screen 0.5): each channel to the power 2.5 (target gamma 2.0
 * + 0.5), times the luminance 0.93, clamped, through the colour matrix
 * (GLSL's mat4 is filled column by column: these are its rows), to the
 * power 1 / 2.0 (display gamma). The GBA has 32768 colours: a table, by the
 * 5-bit colour each 8-bit one came from (mGBA: c << 3 | c >> 2). */
static uint32_t* ccLut;
static bool ccOn;              /* pictures go through ccLut */
static bool ccWant;            /* Display > Color Correction */
static int ccGain = 100;       /* brightening, in percent (the subpixel shaders) */
static bool lutCc = false;     /* what ccLut holds */
static int lutGain = -1;
static void cc_build(bool cc, int gain) {
	static const double m[3][3] = {
		{ 0.80, 0.275, -0.075 },
		{ 0.135, 0.64, 0.225 },
		{ 0.195, 0.155, 0.65 },
	};
	if (!ccLut) ccLut = malloc(32768 * sizeof(uint32_t));
	if (!ccLut) return;
	for (int c = 0; c < 32768; ++c) {
		double in[3];
		for (int k = 0; k < 3; ++k) {
			int v5 = c >> (k * 5) & 31;
			double v = ((v5 << 3) | (v5 >> 2)) / 255.0;
			if (cc) v = pow(v, 2.0 + 0.5) * 0.93;
			in[k] = v < 0 ? 0 : v > 1 ? 1 : v;
		}
		double o[3], top = 0;
		for (int k = 0; k < 3; ++k) {
			double v = cc ? m[k][0] * in[0] + m[k][1] * in[1] + m[k][2] * in[2] : in[k];
			v = v < 0 ? 0 : v > 1 ? 1 : v;
			o[k] = cc ? pow(v, 1.0 / 2.0) : v;
			if (o[k] > top) top = o[k];
		}
		/* brightened (the shader's stripes darken it again), all three
		 * channels alike so the colour keeps its hue: as far as the gain,
		 * or as far as the brightest channel can go */
		double f = gain / 100.0;
		if (top > 0 && f * top > 1) f = SDL_max(1.0, 1 / top);
		uint32_t out = 0;
		for (int k = 0; k < 3; ++k) {
			int b = (int) (o[k] * f * 255.0 + 0.5);
			out |= (uint32_t) (b > 255 ? 255 : b) << (k * 8);
		}
		ccLut[c] = out;
	}
	lutCc = cc, lutGain = gain;
}
static void cc_refresh(void) {
	bool want = ccWant || ccGain != 100;
	if (want && (lutCc != ccWant || lutGain != ccGain || !ccLut)) cc_build(ccWant, ccGain);
	ccOn = want && ccLut;
}
void ui_color_correction(bool on) {
	ccWant = on;
	cc_refresh();
}

/* Display > Shader (config.h SH_*): the pattern draw_pixels lays over the
 * pictures, and how much the colour table brightens them first. A pattern
 * can only darken (it's multiplied in), so the subpixel stripes, which take
 * away the most, get the colours brightened back (each keeping its hue,
 * so the brightest can't be brightened much, and look a little darker
 * under the stripes than without them). */
static int uiShader = SH_OFF;
#define SUB_ON (uiShader >= SH_SUB_LIGHT && uiShader <= SH_SUB_STRONG)
static const struct {
	float other, gap, row; /* a stripe's other two colours, the gap column, the bottom row */
	int gain;
} subPresets[3] = {
	{ 0.80f, 0.80f, 0.92f, 112 }, /* light: for dim screens (about 0.9 of the picture's brightness) */
	{ 0.62f, 0.65f, 0.85f, 125 }, /* (about 0.8) */
	{ 0.45f, 0.50f, 0.75f, 140 }, /* strong: for bright screens (about 0.7) */
};
void ui_shader(int sh) {
	uiShader = sh >= 0 && sh < SH_COUNT ? sh : SH_OFF;
	ccGain = SUB_ON ? subPresets[uiShader - SH_SUB_LIGHT].gain : 100;
	cc_refresh();
}
uint32_t ui_color_correct(uint32_t p) {
	if (!ccOn) return p;
	unsigned key = (p >> 3 & 31) | (p >> 11 & 31) << 5 | (p >> 19 & 31) << 10;
	return ccLut[key] | (p & 0xFF000000u);
}

void ui_update_texture(SDL_Texture* t, const void* px, int pitch) {
	if (!t) return;
	if (ccOn) {
		/* (through the colour correction's table, alpha kept) */
		static uint32_t* buf;
		static size_t bufN;
		int w, h;
		if (SDL_QueryTexture(t, NULL, NULL, &w, &h) == 0 && pitch >= w * 4) {
			size_t n = (size_t) (pitch / 4) * h;
			if (n > bufN) {
				uint32_t* nb = realloc(buf, n * sizeof(uint32_t));
				if (nb) buf = nb, bufN = n;
			}
			if (n <= bufN) {
				const uint32_t* src = px;
				for (size_t i = 0; i < n; ++i) {
					uint32_t p = src[i];
					buf[i] = ccLut[(p >> 3 & 31) | (p >> 11 & 31) << 5 | (p >> 19 & 31) << 10] | (p & 0xFF000000u);
				}
				px = buf;
			}
		}
	}
	SDL_UpdateTexture(t, NULL, px, pitch);
	int slot = -1;
	for (int i = 0; i < TEXVER_N && slot < 0; ++i) {
		if (texVer[i].t == t) slot = i;
	}
	for (int i = 0; i < TEXVER_N && slot < 0; ++i) {
		if (!texVer[i].t) slot = i;
	}
	if (slot < 0) slot = (int) ((uintptr_t) t / 16 % TEXVER_N); /* table full: reuse a slot */
	if (texVer[slot].t != t) texVer[slot].t = t, texVer[slot].v = 0;
	++texVer[slot].v;
}

static void font_text_raw(int screen, int font, int x, int cy, int capPx, const char* text, SDL_Color c, int align);

/* Retained views (Android: both screens). A view's draw calls are recorded
 * instead of drawn, and at ui_present they're replayed only if they differ
 * from that view's last frame (same calls, same texture contents), with a
 * full redraw at least once a second in case something slipped through.
 * Nothing changed: nothing is drawn or handed to the display, which keeps
 * showing the last picture. The second screen is drawn by the GPU into the
 * second display's window (android_second_begin/_end) or, failing that, by
 * a software renderer into views[1].surf. */
enum { OP_IMAGE, OP_PIXELS, OP_FILL, OP_ROUND, OP_TEXT, OP_LABEL, OP_CLIP, OP_NOCLIP, OP_PART, OP_QUAD, OP_SHADER, OP_CRT, OP_CRT_END, OP_CON3D };
typedef struct {
	int kind, screen;
	SDL_Texture* const* tex; /* per-view array, as passed in: read again at playback, so it must
	                          * outlive the frame (ui.h's note on ui_image; never a caller's local, #120) */
	SDL_Texture* texv;        /* this view's texture in it (for the frame's signature) */
	uint32_t texVer;
	int a, b, c, d;
	SDL_Rect r;
	bool hasRect;
	SDL_Color col;
	char mode[16];
	char text[256];
	float q[8]; /* OP_QUAD: its four points */
} DrawOp;
#ifdef __ANDROID__
typedef struct {
	DrawOp* ops;
	int nOps, capOps;
	int state;       /* this frame: 0 not decided, 1 drawn, 2 unchanged (not drawn) */
	uint64_t lastSig;
	int sinceDraw;
	Uint64 drawTicks; /* for the log */
	int draws;
} Retained;
static Retained ret[2];
static bool replaying;

static void retained_invalidate(void) {
	for (int i = 0; i < 2; ++i) ret[i].lastSig = 0;
}
#endif

static DrawOp* rec(int screen, int kind) {
#ifndef __ANDROID__
	return NULL; /* only Android has retained views */
#else
	if (replaying || screen < 0 || screen >= nScreens || !views[screens[screen].view].retained) return NULL;
	Retained* rv = &ret[screens[screen].view];
	if (rv->nOps == rv->capOps) {
		rv->capOps = rv->capOps ? rv->capOps * 2 : 64;
		rv->ops = realloc(rv->ops, sizeof(*rv->ops) * rv->capOps);
	}
	DrawOp* o = &rv->ops[rv->nOps++];
	memset(o, 0, sizeof(*o)); /* zeroed padding: ops are hashed bytewise */
	o->kind = kind;
	o->screen = screen;
	return o;
#endif
}

static void rec_tex(DrawOp* o, SDL_Texture* const* tex) {
	o->tex = tex;
	o->texv = tex[screens[o->screen].view];
	o->texVer = tex_version(o->texv);
}

#ifdef __ANDROID__
static uint64_t ops_sig(const Retained* rv) {
	uint64_t h = 1469598103934665603ull;
	const unsigned char* p = (const unsigned char*) rv->ops;
	for (size_t i = 0; i < sizeof(*rv->ops) * rv->nOps; ++i) h = (h ^ p[i]) * 1099511628211ull;
	h = (h ^ (uint64_t) rv->nOps) * 1099511628211ull;
	h = (h ^ (uint64_t) cfg->lcdStrength) * 1099511628211ull;
	h = (h ^ (uint64_t) cfg->shader) * 1099511628211ull;
	return h ^ (cfg->smooth ? 0x9e3779b97f4a7c15ull : 0);
}

/* the clip recorder this frame (clip_frame_mode): 2, a clip frame due */
static int clipMode;
static int clipForced; /* screens drawn again only for a clip frame, for the log */
/* a clip frame is due and a screen of view v changed since it was copied */
static bool clip_wants_view(int v) {
	if (clipMode != 2) return false;
	for (int s = 0; s < nScreens; ++s) {
		if (screens[s].view == v && clip_screen_stale(s)) return true;
	}
	return false;
}

/* a screenshot wants a view's pixels (only readable while it's being drawn) */
static unsigned char* swReadDst;
static SDL_Rect swReadRect;
static int swReadPitch;
static bool swReadOk;

/* Replays view v's recorded calls if they changed (or a screenshot needs
 * them). True if it now shows a new picture. Once per frame per view
 * (ui_present, or earlier for a screenshot). */
#ifdef __ANDROID__
static bool presentTimed;
static int syncApplied, syncEveryApplied;
static void present_time(int view, int every);
#endif

static bool crt_begin(int screen, bool page, int w, int h, SDL_Rect dst);

static bool sw_render(int v) {
	Retained* rv = &ret[v];
	if (rv->state) return rv->state == 1;
	uint64_t sig = ops_sig(rv);
	bool forClip = clip_wants_view(v);
	if (!swReadDst && !forClip && sig == rv->lastSig && ++rv->sinceDraw < 60) {
		rv->state = 2;
		return false;
	}
	if (forClip && sig == rv->lastSig) ++clipForced;
	/* (a snapshot, ui_snapshot_screen: drawn and read back, never shown: shown, the old page then
	 * the new flashed on the Duo before the setup's move between them, #81; ui_present draws it
	 * again and shows it) */
	bool readOnly = swReadDst != NULL;
	Uint64 t0 = SDL_GetPerformanceCounter();
	SDL_Renderer* ren = views[v].ren;
	bool second = views[v].offwin && !views[v].surf; /* the GPU second screen */
	int vpY = 0; /* the second screen's viewport's top, in the game window's coordinates */
	if (second) {
		if (!android_second_begin()) {
			rv->state = 2; /* no window yet: try again next frame (lastSig unchanged) */
			return false;
		}
		/* the second display's size, at the bottom left of the surface: SDL
		 * flips viewport (and clip) y against the game window's height, so
		 * this is GL's (0, 0, secondW, secondH) there */
		int ww = gameW, wh = gameH;
		SDL_GetRendererOutputSize(ren, &ww, &wh); /* (the game window's, now) */
		vpY = wh - secondH;
		SDL_Rect vp = { 0, vpY, secondW, secondH };
		SDL_RenderSetViewport(ren, &vp);
	} else if (!views[v].surf) {
		android_second_restore(); /* SDL's own window surface current again */
	}
	SDL_RenderSetClipRect(ren, NULL);
	SDL_SetRenderDrawColor(ren, 0, 0, 0, 255);
	SDL_RenderClear(ren);
	replaying = true;
	for (int i = 0; i < rv->nOps; ++i) {
		DrawOp* o = &rv->ops[i];
		switch (o->kind) {
		case OP_IMAGE: ui_image_alpha(o->screen, o->tex, o->a, o->b, o->mode, o->hasRect ? &o->r : NULL, o->col.a); break;
		case OP_PIXELS:
			if (o->hasRect) ui_image_pixels_to(o->screen, o->tex, o->a, o->b, o->r, o->d);
			else ui_image_pixels_at(o->screen, o->tex, o->a, o->b, o->mode, o->d, o->c);
			break;
		case OP_FILL: ui_fill(o->screen, o->r, o->col); break;
		case OP_ROUND: ui_fill_round(o->screen, o->r, o->col, o->a); break;
		case OP_TEXT: ui_text(o->screen, o->a, o->b, o->c, o->text, o->col); break;
		case OP_LABEL: font_text_raw(o->screen, o->d & 15, o->a, o->b, o->c, o->text, o->col, (o->d >> 4) - 1); break;
		case OP_CLIP: ui_clip(o->screen, &o->r); break;
		case OP_NOCLIP: ui_clip(o->screen, NULL); break;
		case OP_PART: ui_image_part(o->screen, o->tex, (SDL_Rect) { o->a, o->b, o->c, o->d }, o->r); break;
		case OP_SHADER: ui_shader_over(o->screen, o->r, o->a); break;
		case OP_CRT: crt_begin(o->screen, o->c, o->a, o->b, o->r); break;
		case OP_CRT_END: ui_crt_end(o->screen); break;
		case OP_CON3D: ui_con3d(o->screen, o->r, o->text); break;
		case OP_QUAD: ui_fill_quad(o->screen, (const SDL_FPoint*) o->q, o->col); break;
		}
	}
	replaying = false;
	SDL_RenderSetClipRect(ren, NULL);
	if (clipMode && !views[v].surf && !readOnly) {
		/* the clip's copy of each screen this view shows (clip.c), in GL's
		 * coordinates: from the bottom left of the second display's part of
		 * the surface, or of the game window */
		SDL_RenderFlush(ren);
		int ow = 0, oh = 0;
		if (second) oh = secondH;
		else SDL_GetRendererOutputSize(ren, &ow, &oh);
		for (int s = 0; s < nScreens; ++s) {
			if (screens[s].view != v) continue;
			SDL_Rect r = screens[s].rect;
			clip_grab(s, r.x, oh - r.y - r.h, r.w, r.h);
		}
	}
	if (swReadDst) {
		/* (SDL takes this rect in the window's coordinates, not the viewport's) */
		SDL_Rect rr = swReadRect;
		rr.y += vpY;
		swReadOk = SDL_RenderReadPixels(ren, &rr, SDL_PIXELFORMAT_ABGR8888, swReadDst, swReadPitch) == 0;
	}
	if (second) {
		SDL_RenderFlush(ren);
		if (readOnly) android_second_end_unshown();
		else android_second_end(); /* stays the current surface until the other view draws */
		SDL_RenderSetViewport(ren, NULL); /* (queued: applies on the next draw, the game screen's) */
	} else if (!readOnly) {
#ifdef __ANDROID__
		if (presentTimed && v == syncApplied) present_time(v, syncEveryApplied); /* (the game activity's screen is presented here on Android, issue #21) */
#endif
		SDL_RenderPresent(ren);
	}
	if (readOnly) {
		rv->state = 0; /* (not drawn for the display yet: ui_present's) */
		rv->drawTicks += SDL_GetPerformanceCounter() - t0;
		return true;
	}
	rv->lastSig = sig;
	rv->sinceDraw = 0;
	rv->state = 1;
	rv->drawTicks += SDL_GetPerformanceCounter() - t0;
	++rv->draws;
	return true;
}
#endif

/* At the top of a drawing function: on a retained view, record the call
 * (the block fills in the op) and return instead of drawing. */
#define RECORD(screen, kind) DrawOp* o = rec(screen, kind); if (o)


bool ui_con3d_can(int screen) {
	return screen >= 0 && screen < nScreens && !views[screens[screen].view].surf && con3d_can(views[screens[screen].view].ren);
}

void ui_con3d(int screen, SDL_Rect r, const void* pose) {
	SDL_COMPILE_TIME_ASSERT(pose_fits, sizeof(Con3DPose) <= sizeof(((DrawOp*) 0)->text)); /* (the op carries it: a new moment, a new picture) */
	RECORD(screen, OP_CON3D) {
		o->r = r;
		memcpy(o->text, pose, sizeof(Con3DPose));
		return;
	}
	Con3DPose p;
	memcpy(&p, pose, sizeof p);
	SDL_Rect at = { screens[screen].rect.x + r.x, screens[screen].rect.y + r.y, r.w, r.h };
	con3d_draw(views[screens[screen].view].ren, at, &p);
}

void ui_clip(int screen, const SDL_Rect* clip) {
	RECORD(screen, clip ? OP_CLIP : OP_NOCLIP) {
		if (clip) o->r = *clip;
		return;
	}
	SDL_RenderSetClipRect(views[screens[screen].view].ren, clip);
#ifndef __ANDROID__
	auditClip = clip ? *clip : (SDL_Rect) { 0 };
#endif
}

static int keyCount[2];
static bool inKey;
static void key_layer(int screen, SDL_Rect r, SDL_Color c);
void ui_clear(void) {
	keyCount[0] = keyCount[1] = 0;
#ifndef __ANDROID__
	nAudit = 0;
#endif
	for (int i = 0; i < nViews; ++i) {
		if (views[i].retained) continue; /* keeps its last picture; see sw_render */
		SDL_SetRenderDrawColor(views[i].ren, 0, 0, 0, 255);
		SDL_RenderClear(views[i].ren);
	}
#ifdef __ANDROID__
	for (int i = 0; i < 2; ++i) ret[i].nOps = 0, ret[i].state = 0;
#endif
}

static int lastRedraws;
static double lastPresentMs[2];

int ui_last_redraws(void) {
	return lastRedraws;
}

double ui_last_present_ms(int view) {
	return view >= 0 && view < 2 ? lastPresentMs[view] : 0;
}

#ifdef __ANDROID__
static int syncWant = -1, syncApplied = -2, syncEvery = 1, syncEveryApplied = 1;
#endif
#ifdef __ANDROID__
static int budgetFirst = -1, deferred;
static double viewMs[2]; /* each view's redraw, ms (a running average) */
static Uint64 budgetStart;
static double budgetMs;
static int deferCount; /* for the log */
static int easy; /* a frame waited long in a present: for so many more, the screen without the game isn't redrawn two running */
#define EASY_FRAMES 60
static int restLeft; /* frames it still rests */
static bool budgetNew; /* this frame is the game's: a menu's has no budget of its own */
static int restCount;
#endif
void ui_present_budget(int first, Uint64 frameStart, double ms) {
#ifdef __ANDROID__
	budgetFirst = first;
	budgetStart = frameStart;
	budgetMs = ms;
	budgetNew = true;
#else
	(void) first, (void) frameStart, (void) ms;
#endif
}

/* (a swap interval of `every` on the current GL context, after SDL's 1;
 * false if the driver refused it: the Duo's does, EGL_BAD_PARAMETER) */
static bool sync_every(int every) {
	if (every > 1 && SDL_GL_SetSwapInterval(every) != 0) {
		fprintf(stderr, "swap interval %d: %s\n", every, SDL_GetError());
		return false;
	}
	return true;
}

#ifdef __ANDROID__
/* Refused, a swap interval of 1 showed each frame at the first refresh after
 * it was ready, and the game loop's clock alone kept them two apart: now and
 * then a frame got one refresh, or three (judder at 120 Hz, issue #21). So
 * each frame is given a time to be shown instead, a steady `every` refreshes
 * after the last; a frame later than that starts the steps again from now. */
static bool presentTimed; /* frames are being given a time to be shown (declared above sw_render) */
static int presentRestarts; /* times the steps started again (for the log) */

static void present_time(int view, int every) {
	static int64_t target;
	double hz = ui_display_hz(view);
	if (hz <= 0) return;
	struct timespec ts;
	clock_gettime(CLOCK_MONOTONIC, &ts);
	int64_t now = (int64_t) ts.tv_sec * 1000000000 + ts.tv_nsec, period = (int64_t) (1e9 / hz);
	target += period * every;
	/* (a whole frame ahead when starting again: a frame ready a few ms later
	 * than the last, as emulating and drawing vary, keeps its step; half a
	 * refresh ahead started the steps again at a new phase every few
	 * seconds, a frame shown one refresh and the next three) */
	if (target < now + period / 4) target = now + period * every, ++presentRestarts;
	/* midway between two of the display's refreshes: a frame is shown at the
	 * first refresh after its time, and a time near one (the steps' phase was
	 * anyone's) gave now and then a frame one refresh and the next three */
	int64_t at = android_refresh_time();
	if (at > 0) {
		int64_t off = ((target - at) % period + period) % period;
		target += period / 2 - off;
	}
	android_second_restore(); /* (SDL's surface current) */
	android_present_at(target);
}
#endif

bool ui_present_timed(void) {
#ifdef __ANDROID__
	return presentTimed;
#else
	return false;
#endif
}

void ui_sync_view(int view, int every) {
#ifdef __ANDROID__
	syncWant = view, syncEvery = every;
#else
	/* Present that view in step with its display (vsync), the others not.
	 * Applied when it changes: a call costs a renderer round trip. */
	static int applied = -2, appliedEvery = 1;
	if (view == applied && every == appliedEvery) return;
	for (int i = 0; i < nViews; ++i) {
		if (views[i].ren) SDL_RenderSetVSync(views[i].ren, view == i ? 1 : 0);
		if (views[i].ren && view == i) sync_every(every); /* (its context current after SDL's call) */
	}
	appliedEvery = every;
	if (applied != -2 || view >= 0) {
		fprintf(stderr, "presenting %s in step with its display\n",
		        view < 0 ? "no screen" : view == screens[0].view ? "the top screen" : "the bottom screen");
	}
	applied = view;
#endif
}

/* The refresh rate (Hz) of the display a view is on; 0 if unknown. Under
 * sway, its exact rate (outputs' current modes, in mHz; when the window
 * spans several, the slowest); otherwise SDL's, a whole number. */
double ui_display_hz(int view) {
	static double cached[2] = { -1, -1 }; /* (each view's: they can be on different displays, issue #21) */
	if (view < 0 || view >= nViews || !views[view].win) return 0;
	if (getenv("RETRODS_DISPLAY_HZ")) return atof(getenv("RETRODS_DISPLAY_HZ")); /* testing */
	double hz = 0;
#ifndef __ANDROID__
	if (view < 2 && cached[view] >= 0) return cached[view];
	if (getenv("SWAYSOCK")) {
		FILE* f = popen("swaymsg -r -t get_outputs 2>/dev/null", "r");
		if (f) {
			static char buf[65536];
			size_t n = fread(buf, 1, sizeof(buf) - 1, f);
			buf[n] = 0;
			pclose(f);
			/* each output's "current_mode": { ..., "refresh": 60000, ... } */
			for (char* p = strstr(buf, "\"current_mode\""); p; p = strstr(p + 1, "\"current_mode\"")) {
				char* r = strstr(p, "\"refresh\"");
				char* end = strchr(p, '}');
				if (!r || (end && r > end)) continue;
				r = strchr(r, ':');
				int mhz = r ? atoi(r + 1) : 0;
				fprintf(stderr, "display output: %.3f Hz\n", mhz / 1000.0);
				if (mhz > 0 && (hz == 0 || mhz / 1000.0 < hz)) hz = mhz / 1000.0;
			}
		}
	}
#endif
	if (hz <= 0) {
		SDL_DisplayMode m;
		int d = SDL_GetWindowDisplayIndex(views[view].win);
		if (d >= 0 && SDL_GetCurrentDisplayMode(d, &m) == 0 && m.refresh_rate > 0) hz = m.refresh_rate;
	}
#ifndef __ANDROID__
	if (view < 2) cached[view] = hz;
#else
	(void) cached;
#endif
	return hz;
}


#ifndef __ANDROID__
/* The tests' runs have no screen (SDL's "offscreen" driver), whose present does
 * nothing at all: the graphics driver was never told that a frame was over. WSL's
 * (D3D12) kept every frame's work, ran out after 300 or so with a 3D console on
 * and lost the card: "D3D12: Removing Device", then signal 11 at the next thing
 * drawn (#269). */
static void offscreen_flush(void) {
	static void (*flush)(void);
	static int needed = -1;
	if (needed < 0) {
		const char* driver = SDL_GetCurrentVideoDriver();
		SDL_RendererInfo ri;
		needed = driver && !strcmp(driver, "offscreen") && SDL_GetRendererInfo(views[0].ren, &ri) == 0 && !strncmp(ri.name, "opengl", 6);
		if (needed) *(void**) &flush = SDL_GL_GetProcAddress("glFlush");
	}
	if (needed && flush) flush();
}
#endif

void ui_present(void) {
	{
		/* testing (issue #50): RETRODS_TEST_PRESENT_STALL=MS,EVERY holds every
		 * EVERY-th present up for MS ms, as one player's system did */
		static int stallMs = -1, stallEvery, presents;
		if (stallMs < 0) {
			const char* e = getenv("RETRODS_TEST_PRESENT_STALL");
			stallMs = 0;
			if (e && sscanf(e, "%d,%d", &stallMs, &stallEvery) != 2) stallMs = 0;
		}
		if (stallMs > 0 && stallEvery > 0 && ++presents % stallEvery == 0) SDL_Delay((Uint32) stallMs);
	}
	if (pendingShot[0]) {
		ui_screenshot(pendingShot);
#ifndef __ANDROID__
		audit_write(pendingShot);
#endif
		pendingShot[0] = 0;
	}
#ifdef __ANDROID__
	static Uint64 handover;
	static int frames;
	lastRedraws = 0;
	if (syncWant != syncApplied || syncEvery != syncEveryApplied) {
		/* Swap interval 1: every frame queued is shown on its own refresh, so a
		 * frame that took a bit over 16.7 ms is shown one refresh late instead
		 * of being dropped (interval 0 keeps only the latest at each refresh:
		 * a late frame meant one shown twice and the next one never). The
		 * game loop still keeps time, so this only absorbs uneven frames. */
		android_second_restore(); /* the interval applies to the current surface */
		/* Never on the second display's surface: its buffers come back too
		 * slowly on the RG DS Plus, and with interval 1 the queue filled up
		 * ("max acquired buffer count reached") and the game froze. */
		if (syncWant >= 0 && views[syncWant].offwin) syncWant = -1;
		for (int i = 0; i < nViews; ++i) {
			if (views[i].offwin) android_second_set_interval(0);
			else if (views[i].ren) {
				SDL_RenderSetVSync(views[i].ren, syncWant == i ? 1 : 0);
				/* (SDL's own surface current: android_second_restore above) */
				if (syncWant == i) presentTimed = !sync_every(syncEvery) && syncEvery > 1;
			}
		}
		if (syncWant < 0 || syncEvery <= 1) presentTimed = false;
		fprintf(stderr, "presenting %s in step with its display\n",
		        syncWant < 0 ? "no screen" : syncWant == screens[0].view ? "the top screen" : "the bottom screen");
		if (syncEvery > 1 && syncWant >= 0) fprintf(stderr, "  every %d refreshes%s\n", syncEvery, presentTimed ? ", each frame given its time to be shown" : "");
		syncApplied = syncWant, syncEveryApplied = syncEvery;
	}
	clipMode = clip_frame_mode();
	int order[2] = { 0, 1 };
	if (budgetFirst == 1 && nViews == 2) order[0] = 1, order[1] = 0;
	for (int k = 0; k < nViews; ++k) {
		int i = order[k];
		Uint64 vt0 = SDL_GetPerformanceCounter();
		lastPresentMs[i] = 0;
		/* (a cheap redraw isn't put off: it saves the frame nothing, and a
		 * second screen that moves with the game would move at half its rate) */
		/* (the frame's time so far less the first present's: that one waits for its
		 * display's refresh when in step with it, which is no work, and counted it
		 * put the second screen off on nearly every frame: issue #21) */
		/* (only a frame with a budget of its own: a closed game's left the list and
		 * the start animation measured against it, always over, and the screen
		 * without the game drawn on one frame in four from then on: issue #267) */
		if (k > 0 && budgetNew && budgetFirst >= 0 && views[i].retained && !pendingShot[0] && !clip_wants_view(i) && deferred < 3 && viewMs[i] > 2.0 &&
		    (double) (vt0 - budgetStart) * 1000.0 / (double) SDL_GetPerformanceFrequency() - lastPresentMs[order[0]] > budgetMs &&
		    ops_sig(&ret[i]) != ret[i].lastSig) {
			/* over budget: this view's change waits a frame (lastSig unchanged, so it's redrawn next time) */
			++deferred;
			++deferCount;
			continue;
		}
		/* (a present held the game up: this view rests a frame after each redraw) */
		if (k > 0 && budgetNew && easy > 0 && restLeft > 0 && views[i].retained && !pendingShot[0] && !clip_wants_view(i)) {
			--restLeft;
			if (ops_sig(&ret[i]) != ret[i].lastSig) ++restCount;
			continue;
		}
		if (k > 0) deferred = 0;
		if (!views[i].retained) {
			if (presentTimed && i == syncApplied) present_time(i, syncEveryApplied);
			SDL_RenderPresent(views[i].ren);
			lastRedraws |= 1 << i;
		} else if (sw_render(i) && (lastRedraws |= 1 << i, views[i].surf)) {
			Uint64 t0 = SDL_GetPerformanceCounter();
			android_second_present(views[i].surf);
			handover += SDL_GetPerformanceCounter() - t0;
		}
		lastPresentMs[i] = (double) (SDL_GetPerformanceCounter() - vt0) * 1000.0 / (double) SDL_GetPerformanceFrequency();
		if (lastRedraws & (1 << i)) viewMs[i] += (lastPresentMs[i] - viewMs[i]) * 0.1;
	}
	{
		/* Both screens are sent from this thread, the game's, so a wait on either
		 * is the game's. On the one Duo it was measured on, a redraw right after
		 * another came to wait some 22 ms for a while, on one screen or the
		 * other, then not; why isn't known. The game ran at half its speed for
		 * as long as the second screen changed on every frame (Donkey Kong
		 * Country 3's letters flying, #233). What keeps it at full speed: for a
		 * second after such a frame, the screen without the game rests a frame
		 * after each redraw, and two after one that waited. In step with its
		 * display a frame takes its whole time and no more, however long it
		 * waits: that's left alone. */
		double frame = budgetMs / 0.7, took = (double) (SDL_GetPerformanceCounter() - budgetStart) * 1000.0 / (double) SDL_GetPerformanceFrequency();
		if (budgetNew && budgetFirst >= 0 && nViews == 2 && lastRedraws >> (1 - budgetFirst) & 1) {
			bool waited = lastPresentMs[0] + lastPresentMs[1] > frame * 0.3;
			if (waited && took > frame * 1.1) easy = EASY_FRAMES;
			restLeft = waited ? 2 : 1;
		}
		if (easy > 0) --easy;
		budgetNew = false;
	}
	if (clipMode == 2) clip_compose(nScreens);
	clipMode = 0;
	for (int i = 0; i < 2; ++i) ret[i].nOps = 0, ret[i].state = 0;
	if (++frames == 300) {
		clip_log(frames, clipForced);
		clipForced = 0;
		double ms = 1000.0 / SDL_GetPerformanceFrequency();
		for (int i = 0; i < nViews; ++i) {
			Retained* rv = &ret[i];
			fprintf(stderr, "%s screen: redrawn %d of %d frames, %.2f ms per redraw%s\n",
			        screens[0].view == i ? "top" : "bottom", rv->draws, frames, rv->draws ? rv->drawTicks * ms / rv->draws : 0.0,
			        views[i].offwin ? (views[i].surf ? " (software)" : " (GPU, second display)") : " (GPU, game activity)");
			rv->drawTicks = 0;
			rv->draws = 0;
		}
		if (handover) fprintf(stderr, "software second screen: handing over %.2f ms per frame\n", handover * ms / frames);
		if (deferCount) fprintf(stderr, "%d redraw(s) of the other screen put off a frame (frame over budget)\n", deferCount);
		if (restCount) fprintf(stderr, "%d redraw(s) of the other screen rested a frame (the last one had held the game up)\n", restCount);
		restCount = 0;
		if (presentTimed) fprintf(stderr, "frames given their time to be shown: started again %d time(s)\n", presentRestarts);
		presentRestarts = 0;
		deferCount = 0;
		android_second_log_timing(frames);
		handover = 0;
		frames = 0;
	}
#else
	for (int i = 0; i < nViews; ++i) {
		Uint64 vt0 = SDL_GetPerformanceCounter();
		SDL_RenderPresent(views[i].ren);
		offscreen_flush();
		lastPresentMs[i] = (double) (SDL_GetPerformanceCounter() - vt0) * 1000.0 / (double) SDL_GetPerformanceFrequency();
	}
	lastRedraws = (1 << nViews) - 1;
#endif
}

SDL_Renderer* ui_ren(int screen) {
	return views[screens[screen].view].ren;
}

/* align: where a picture shorter than the area goes (Screen.align) */
static void fit_rect_at(const SDL_Rect* area, int w, int h, const char* mode, int align, SDL_Rect* out) {
	if (!strcmp(mode, "stretch")) {
		*out = *area;
		return;
	}
	if (!strcmp(mode, "4:3")) {
		/* the game as a TV showed it: the largest 4:3 rectangle, whatever
		 * the picture's pixels (256 or 512 wide, 224 or 239 lines) */
		int ow = area->w, oh = area->w * 3 / 4;
		if (oh > area->h) oh = area->h, ow = area->h * 4 / 3;
		*out = (SDL_Rect) { area->x + (area->w - ow) / 2, area->y + (align > 0 ? area->h - oh : align < 0 ? 0 : (area->h - oh) / 2), ow, oh };
		return;
	}
	double s = SDL_min((double) area->w / w, (double) area->h / h);
	if (!strcmp(mode, "integer") && s >= 1.0) s = (int) s;
	out->w = (int) (w * s);
	out->h = (int) (h * s);
	out->x = area->x + (area->w - out->w) / 2;
	out->y = area->y + (align > 0 ? area->h - out->h : align < 0 ? 0 : (area->h - out->h) / 2);
}
static void fit_rect(const SDL_Rect* area, int w, int h, const char* mode, SDL_Rect* out) {
	fit_rect_at(area, w, h, mode, 0, out);
}

void ui_image_part(int screen, SDL_Texture* const* texPerView, SDL_Rect src, SDL_Rect dstLocal) {
	RECORD(screen, OP_PART) {
		rec_tex(o, texPerView);
		o->a = src.x, o->b = src.y, o->c = src.w, o->d = src.h, o->r = dstLocal;
		return;
	}
	Screen* s = &screens[screen];
	SDL_Rect dst = { dstLocal.x + s->rect.x, dstLocal.y + s->rect.y, dstLocal.w, dstLocal.h };
	SDL_SetTextureScaleMode(texPerView[s->view], SDL_ScaleModeNearest);
	SDL_RenderCopy(views[s->view].ren, texPerView[s->view], &src, &dst);
}

/* A quadrilateral (#95's band and what it uncovers): two triangles,
 * clipped to the screen (its points may lie far outside it); with a
 * texture, uv says where each point is in it (0 to 1), c its alpha */
/* one edge of a convex polygon's clip (Sutherland-Hodgman): what's on the
 * inside of the line axis = at (axis 0: x, 1: y; below: the side below it) */
static int quad_clip(const SDL_FPoint* in, int n, SDL_FPoint* out, int axis, float at, bool below) {
	int m = 0;
	for (int i = 0; i < n; ++i) {
		const SDL_FPoint *a = &in[i], *b = &in[(i + 1) % n];
		float da = (axis ? a->y : a->x) - at, db = (axis ? b->y : b->x) - at;
		bool ina = below ? da <= 0 : da >= 0, inb = below ? db <= 0 : db >= 0;
		if (ina) out[m++] = *a;
		if (ina != inb) {
			float t = da / (da - db);
			out[m++] = (SDL_FPoint) { a->x + (b->x - a->x) * t, a->y + (b->y - a->y) * t };
		}
	}
	return m;
}

/* A filled quadrilateral (#95's band), cut to the screen (its points may
 * lie far outside it), drawn as a fan of triangles */
void ui_fill_quad(int screen, const SDL_FPoint p[4], SDL_Color c) {
	RECORD(screen, OP_QUAD) {
		memcpy(o->q, p, sizeof(SDL_FPoint) * 4);
		o->col = c;
		return;
	}
	Screen* s = &screens[screen];
	SDL_FPoint a[12], b[12];
	int n = 4;
	memcpy(a, p, sizeof(SDL_FPoint) * 4);
	n = quad_clip(a, n, b, 0, 0, false);
	n = quad_clip(b, n, a, 0, (float) s->rect.w, true);
	n = quad_clip(a, n, b, 1, 0, false);
	n = quad_clip(b, n, a, 1, (float) s->rect.h, true);
	if (n < 3) return;
	SDL_Vertex v[12];
	int idx[30], k = 0;
	for (int i = 0; i < n; ++i) v[i] = (SDL_Vertex) { { a[i].x + s->rect.x, a[i].y + s->rect.y }, c, { 0, 0 } };
	for (int i = 1; i + 1 < n; ++i) idx[k++] = 0, idx[k++] = i, idx[k++] = i + 1;
	SDL_RenderGeometry(views[s->view].ren, NULL, v, n, idx, k);
}

void ui_image_alpha(int screen, SDL_Texture* const* texPerView, int w, int h, const char* mode, const SDL_Rect* areaLocal, Uint8 alpha) {
	RECORD(screen, OP_IMAGE) {
		rec_tex(o, texPerView);
		o->a = w, o->b = h;
		o->col.a = alpha;
		snprintf(o->mode, sizeof(o->mode), "%s", mode);
		if (areaLocal) o->r = *areaLocal, o->hasRect = true;
		return;
	}
	if (!alpha) return;
	Screen* s = &screens[screen];
	SDL_Rect area = areaLocal ? *areaLocal : (SDL_Rect) { 0, 0, s->rect.w, s->rect.h };
	area.x += s->rect.x;
	area.y += s->rect.y;
	SDL_Rect dst;
	fit_rect(&area, w, h, mode, &dst);
	SDL_Texture* t = texPerView[s->view];
	if (alpha != 255) SDL_SetTextureAlphaMod(t, alpha);
	SDL_RenderCopy(views[s->view].ren, t, NULL, &dst);
	if (alpha != 255) SDL_SetTextureAlphaMod(t, 255);
}

void ui_image(int screen, SDL_Texture* const* texPerView, int w, int h, const char* mode, const SDL_Rect* areaLocal) {
	ui_image_alpha(screen, texPerView, w, h, mode, areaLocal, 255);
}


static PipeEntry* pipe_lookup(PipeEntry* cache, int w, int h, int k, int strength, bool* hit) {
	PipeEntry* victim = &cache[0];
	for (int i = 0; i < PIPE_CACHE; ++i) {
		PipeEntry* e = &cache[i];
		if (e->tex && e->w == w && e->h == h && e->k == k && e->strength == strength) {
			e->used = ++pipeClock;
			*hit = true;
			return e;
		}
		if (!e->tex || e->used < victim->used) victim = e;
	}
	if (victim->tex) SDL_DestroyTexture(victim->tex);
	memset(victim, 0, sizeof(*victim));
	victim->w = w, victim->h = h, victim->k = k, victim->strength = strength;
	victim->used = ++pipeClock;
	*hit = false;
	return victim;
}

static SDL_Texture* pipe_target(int v, int w, int h) {
	bool hit;
	PipeEntry* e = pipe_lookup(pipeTargets[v], w, h, 0, 0, &hit);
	if (!hit) {
		e->tex = SDL_CreateTexture(views[v].ren, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_TARGET, w, h);
		if (e->tex) SDL_SetTextureBlendMode(e->tex, SDL_BLENDMODE_NONE);
	}
	return e->tex;
}

/* A multiply mask: each source pixel becomes a k x k cell whose right column
 * and bottom row are darkened, like the gaps between LCD pixels. Built once. */
static SDL_Texture* pipe_grid(int v, int w, int h, int k, int strength) {
	strength = strength < 0 ? 0 : strength > 100 ? 100 : strength;
	bool hit;
	PipeEntry* e = pipe_lookup(pipeGrids[v], w, h, k, strength, &hit);
	if (hit) return e->tex;
	SDL_Surface* s = SDL_CreateRGBSurfaceWithFormat(0, w * k, h * k, 32, SDL_PIXELFORMAT_ARGB8888);
	if (!s) return NULL;
	Uint8 line = (Uint8) (255 * (100 - strength) / 100);
	Uint8 soft = (Uint8) (255 * (100 - strength / 3) / 100); /* top/left edge: a lighter line for depth */
	for (int y = 0; y < h * k; ++y) {
		Uint32* row = (Uint32*) ((Uint8*) s->pixels + y * s->pitch);
		int cy = y % k;
		for (int x = 0; x < w * k; ++x) {
			int cx = x % k;
			Uint8 c = 255;
			if (cx == k - 1 || cy == k - 1) c = line;
			else if (k >= 5 && (cx == 0 || cy == 0)) c = soft;
			row[x] = 0xFF000000u | (c << 16) | (c << 8) | c;
		}
	}
	e->tex = SDL_CreateTextureFromSurface(views[v].ren, s);
	SDL_FreeSurface(s);
	if (e->tex) {
		SDL_SetTextureBlendMode(e->tex, SDL_BLENDMODE_MOD);
		SDL_SetTextureScaleMode(e->tex, SDL_ScaleModeNearest);
	}
	return e->tex;
}

/* Total gap length in [0, t): cells of size p whose last g * p is gap. */
static double gap_upto(double t, double p, double g) {
	double n = floor(t / p), r = t - n * p, edge = (1 - g) * p;
	return n * g * p + (r > edge ? r - edge : 0);
}

/* The LCD grid for small cells (under 3 screen pixels, e.g. 2x on a 640x480
 * screen), made at the screen's own resolution: gw x gh cells over a
 * dw x dh picture, the gap between cells a quarter of a cell wide (as at 4x),
 * and each screen pixel darkened by how much of it the gap covers. Same
 * overall darkness and texture as the 4x grid, without the blur and uneven
 * lines of drawing a 3x grid and scaling it down. Built once. */
static SDL_Texture* pipe_grid_fine(int v, int dw, int dh, int gw, int gh, int strength) {
	strength = strength < 0 ? 0 : strength > 100 ? 100 : strength;
	bool hit;
	PipeEntry* e = pipe_lookup(pipeGrids[v], dw, dh, -(gw << 12 | gh), strength, &hit);
	if (hit) return e->tex;
	SDL_Surface* s = SDL_CreateRGBSurfaceWithFormat(0, dw, dh, 32, SDL_PIXELFORMAT_ARGB8888);
	if (!s) return NULL;
	const double g = 0.25;
	double px = (double) dw / gw, py = (double) dh / gh;
	float* cx = malloc(sizeof(float) * (size_t) dw);
	if (!cx) {
		SDL_FreeSurface(s);
		return NULL;
	}
	for (int x = 0; x < dw; ++x) cx[x] = (float) (gap_upto(x + 1, px, g) - gap_upto(x, px, g));
	double k = strength / 100.0;
	for (int y = 0; y < dh; ++y) {
		double cy = gap_upto(y + 1, py, g) - gap_upto(y, py, g);
		Uint32* row = (Uint32*) ((Uint8*) s->pixels + y * s->pitch);
		for (int x = 0; x < dw; ++x) {
			double cover = cx[x] + cy - cx[x] * cy; /* share of the pixel in either line */
			Uint8 c = (Uint8) (255 * (1 - k * cover) + 0.5);
			row[x] = 0xFF000000u | (c << 16) | (c << 8) | c;
		}
	}
	free(cx);
	e->tex = SDL_CreateTextureFromSurface(views[v].ren, s);
	SDL_FreeSurface(s);
	if (e->tex) {
		SDL_SetTextureBlendMode(e->tex, SDL_BLENDMODE_MOD);
		SDL_SetTextureScaleMode(e->tex, SDL_ScaleModeNearest);
	}
	return e->tex;
}

/* One of the other shaders' patterns at a point in a cell (u, v in 0..1,
 * across and down), as a multiplier for red, green and blue. */
static void pattern_at(int sh, double u, double v, double k, float out[3]) {
	out[0] = out[1] = out[2] = 1;
	if (sh == SH_SCANLINES) {
		/* the bottom quarter of each row of pixels, darker than the grid's
		 * lines (there are half as many), as mGBA's Scanlines at its 0.5 */
		if (v >= 0.75) out[0] = out[1] = out[2] = (float) (1 - SDL_min(1.0, k * 1.4));
	} else if (sh == SH_SOFT) {
		/* darker toward the cell's edges, most at the corners: zfast_lcd's
		 * falloff (RetroArch's handheld/zfast-lcd) */
		double d = 2 * SDL_max(fabs(u - 0.5), fabs(v - 0.5));
		out[0] = out[1] = out[2] = (float) (1 - SDL_min(1.0, k * 1.3) * d * d * d * d);
	} else if (sh >= SH_SUB_LIGHT && sh <= SH_SUB_STRONG) {
		/* red, green and blue stripes and a gap, a quarter of the cell each
		 * (one screen pixel each at 4x), and a darker bottom row: mGBA's
		 * AGB-001 and RetroArch's lcd3x */
		int p = sh - SH_SUB_LIGHT, col = (int) (u * 4);
		if (col >= 3) {
			out[0] = out[1] = out[2] = subPresets[p].gap;
		} else {
			for (int c = 0; c < 3; ++c) out[c] = c == col ? 1.0f : subPresets[p].other;
		}
		if (v >= 0.75) for (int c = 0; c < 3; ++c) out[c] *= subPresets[p].row;
	}
}

/* A multiply mask for the shaders other than the grid: gw x gh cells over a
 * dw x dh picture (any size: whole screen pixels per cell or not), each
 * pixel the average of the pattern over 4 x 4 points in it, so the pattern
 * is as sharp as the screen allows and keeps its overall darkness. Built
 * once per size. */
static SDL_Texture* pipe_pattern(int v, int dw, int dh, int gw, int gh, int sh, int strength) {
	strength = strength < 0 ? 0 : strength > 100 ? 100 : strength;
	bool hit;
	PipeEntry* e = pipe_lookup(pipeGrids[v], dw, dh, -(gw << 12 | gh), strength + 1000 * sh, &hit);
	if (hit) return e->tex;
	SDL_Surface* s = SDL_CreateRGBSurfaceWithFormat(0, dw, dh, 32, SDL_PIXELFORMAT_ARGB8888);
	if (!s) return NULL;
	enum { N = 4 };
	double px = (double) dw / gw, py = (double) dh / gh, k = strength / 100.0;
	/* three stripes don't fit in under 3 screen pixels (2x on a 640x480
	 * screen): there each pixel gets their average, in grey, so the picture
	 * has the subpixels' texture and darkness without a colour cast */
	bool grey = px < 3 || py < 3;
	for (int y = 0; y < dh; ++y) {
		Uint32* row = (Uint32*) ((Uint8*) s->pixels + y * s->pitch);
		for (int x = 0; x < dw; ++x) {
			float sum[3] = { 0, 0, 0 };
			for (int sy = 0; sy < N; ++sy) {
				double fy = (y + (sy + 0.5) / N) / py, cv = fy - floor(fy);
				for (int sx = 0; sx < N; ++sx) {
					double fx = (x + (sx + 0.5) / N) / px;
					float m[3];
					pattern_at(sh, fx - floor(fx), cv, k, m);
					for (int c = 0; c < 3; ++c) sum[c] += m[c];
				}
			}
			if (grey) sum[0] = sum[1] = sum[2] = (sum[0] + sum[1] + sum[2]) / 3;
			Uint32 r = (Uint32) (255 * sum[0] / (N * N) + 0.5f), g = (Uint32) (255 * sum[1] / (N * N) + 0.5f),
			       b = (Uint32) (255 * sum[2] / (N * N) + 0.5f);
			row[x] = 0xFF000000u | r << 16 | g << 8 | b;
		}
	}
	e->tex = SDL_CreateTextureFromSurface(views[v].ren, s);
	SDL_FreeSurface(s);
	if (e->tex) {
		SDL_SetTextureBlendMode(e->tex, SDL_BLENDMODE_MOD);
		SDL_SetTextureScaleMode(e->tex, SDL_ScaleModeNearest);
	}
	return e->tex;
}

/* The chosen shader's mask for gw x gh cells over a dw x dh picture; kc: the
 * screen pixels per cell when the picture is drawn at a whole multiple
 * (the grid then draws its lines a whole screen pixel each), else 0. */
static SDL_Texture* shader_mask(int v, int dw, int dh, int gw, int gh, int kc) {
	bool small = dw < gw * 3 || dh < gh * 3;
	if (cfg->shader == SH_GRID || cfg->shader <= SH_OFF || cfg->shader >= SH_COUNT || (cfg->shader == SH_SOFT && small)) {
		/* (soft cells have no room for their falloff in under 3 screen
		 * pixels: the fine grid there) */
		return kc > 0 && !(cfg->shader == SH_SOFT && small) ? pipe_grid(v, gw, gh, kc, cfg->lcdStrength) : pipe_grid_fine(v, dw, dh, gw, gh, cfg->lcdStrength);
	}
	return pipe_pattern(v, dw, dh, gw, gh, cfg->shader, cfg->lcdStrength);
}

static void draw_pixels(SDL_Renderer* ren, int v, SDL_Texture* src, int w, int h, const SDL_Rect* dstp, int lcd);

void ui_image_pixels(int screen, SDL_Texture* const* texPerView, int w, int h, const char* mode, int lcd) {
	ui_image_pixels_at(screen, texPerView, w, h, mode, lcd, 0);
}
void ui_image_pixels_at(int screen, SDL_Texture* const* texPerView, int w, int h, const char* mode, int lcd, int dy) {
	RECORD(screen, OP_PIXELS) {
		rec_tex(o, texPerView);
		o->a = w, o->b = h, o->c = dy, o->d = lcd;
		snprintf(o->mode, sizeof(o->mode), "%s", mode);
		return;
	}
	Screen* s = &screens[screen];
	int v = s->view;
	SDL_Renderer* ren = views[v].ren;
	SDL_Texture* src = texPerView[v];
	SDL_Rect dst = ui_image_rect(screen, w, h, mode);
	dst.x += s->rect.x, dst.y += s->rect.y + dy;
	/* (moved down, or bigger than the screen: kept off the other screen) */
	bool clip = dst.x < s->rect.x || dst.y < s->rect.y || dst.x + dst.w > s->rect.x + s->rect.w ||
	            dst.y + dst.h > s->rect.y + s->rect.h;
	SDL_Rect prev;
	bool hadClip = SDL_RenderIsClipEnabled(ren);
	if (hadClip) SDL_RenderGetClipRect(ren, &prev);
	if (clip) {
		SDL_Rect c = s->rect;
		if (hadClip) SDL_IntersectRect(&prev, &s->rect, &c); /* inside an existing ui_clip */
		SDL_RenderSetClipRect(ren, &c);
	}
	draw_pixels(ren, v, src, w, h, &dst, lcd);
	if (clip) SDL_RenderSetClipRect(ren, hadClip ? &prev : NULL);
}

/* The same drawing into a place of the caller's (screen-local, any size,
 * past the screen's edges or not): a picture that carries the game's on
 * (Final Fantasy VI's, FF6-7 to FF6-9) is scaled and patterned as the
 * game's own is, so the two screens look like one. */
void ui_image_pixels_to(int screen, SDL_Texture* const* texPerView, int w, int h, SDL_Rect dstLocal, int lcd) {
	RECORD(screen, OP_PIXELS) {
		rec_tex(o, texPerView);
		o->a = w, o->b = h, o->d = lcd, o->r = dstLocal, o->hasRect = true;
		return;
	}
	Screen* s = &screens[screen];
	int v = s->view;
	SDL_Renderer* ren = views[v].ren;
	SDL_Rect dst = { dstLocal.x + s->rect.x, dstLocal.y + s->rect.y, dstLocal.w, dstLocal.h };
	if (w <= 0 || h <= 0 || dst.w <= 0 || dst.h <= 0) return;
	SDL_Rect prev, c = s->rect;
	bool hadClip = SDL_RenderIsClipEnabled(ren);
	if (hadClip) {
		SDL_RenderGetClipRect(ren, &prev);
		SDL_IntersectRect(&prev, &s->rect, &c);
	}
	SDL_RenderSetClipRect(ren, &c);
	draw_pixels(ren, v, texPerView[v], w, h, &dst, lcd);
	SDL_RenderSetClipRect(ren, hadClip ? &prev : NULL);
}

static void crt_page_lines(SDL_Rect r, int lines);

void ui_shader_over(int screen, SDL_Rect r, int lines) {
	if (!(SHADER_IS_PATTERN(cfg->shader) || ui_crt_page_on()) || lines <= 0 || r.w <= 0 || r.h <= 0) return;
	RECORD(screen, OP_SHADER) {
		o->r = r, o->a = lines;
		return;
	}
	if (ui_crt_page_on()) {
		crt_page_lines(r, lines);
		return;
	}
	Screen* s = &screens[screen];
	/* (scanlines are the same all the way across: a strip of them, stretched,
	 * and only as far as the screen goes: a page sliding in) */
	bool strip = cfg->shader == SH_SCANLINES;
	if (strip) {
		int x1 = SDL_min(r.x + r.w, s->rect.w);
		r.x = SDL_max(r.x, 0), r.w = x1 - r.x;
		if (r.w <= 0) return;
	}
	SDL_Texture* mask = shader_mask(s->view, strip ? 1 : r.w, r.h, strip ? 1 : lines * r.w / r.h, lines, 0);
	SDL_Rect dst = { r.x + s->rect.x, r.y + s->rect.y, r.w, r.h };
	if (mask) SDL_RenderCopy(views[s->view].ren, mask, NULL, &dst);
}

/* The picture a CRT shader reads (ui.h). While it's made its screen is the
 * picture: the screen's own rectangle is put away and given back at the end,
 * so everything drawn in between, recorded (Android) or drawn, works out its
 * place in the game's pixels by itself. */
static SDL_Texture* crt_picture(int v, bool page, int w, int h) {
	SDL_Texture** t = &crtTex[v][page];
	int tw = 0, th = 0;
	if (*t && SDL_QueryTexture(*t, NULL, NULL, &tw, &th) == 0 && tw == w && th == h) return *t;
	if (*t) SDL_DestroyTexture(*t);
	SDL_Renderer* ren = views[v].ren;
	/* (RGBA in memory whatever the renderer: the shader reads it as it is) */
	*t = SDL_RenderTargetSupported(ren) ? SDL_CreateTexture(ren, SDL_PIXELFORMAT_ABGR8888, SDL_TEXTUREACCESS_TARGET, w, h) : NULL;
	if (*t) SDL_SetTextureBlendMode(*t, SDL_BLENDMODE_NONE);
	return *t;
}

static bool crt_begin(int screen, bool page, int w, int h, SDL_Rect dst) {
	Screen* s = &screens[screen];
	SDL_Texture* pic = crt.on || w <= 0 || h <= 0 || dst.w <= 0 || dst.h <= 0 ? NULL : crt_picture(s->view, page, w, h);
	if (!pic) return false;
	crt.on = true, crt.page = page, crt.nParts = 0;
	crt.screen = screen, crt.w = w, crt.h = h, crt.dst = dst;
	crt.was = *s;
	s->rect = (SDL_Rect) { 0, 0, w, h };
	if (!page) s->pic = s->rect, s->align = 0; /* (a page is laid out as without) */
	RECORD(screen, OP_CRT) {
		o->a = w, o->b = h, o->c = page, o->r = dst;
		return true;
	}
	SDL_Renderer* ren = views[s->view].ren;
	crt.clipped = SDL_RenderIsClipEnabled(ren);
	SDL_RenderGetClipRect(ren, &crt.clip);
	SDL_RenderSetClipRect(ren, NULL);
	SDL_SetRenderTarget(ren, pic);
	SDL_SetRenderDrawColor(ren, 0, 0, 0, 255);
	SDL_RenderClear(ren);
	return true;
}

bool ui_crt_begin(int screen, int w, int h, SDL_Rect dst) {
	return crt_begin(screen, false, w, h, dst);
}

bool ui_crt_page_begin(int screen) {
	if (!SHADER_IS_CRT(cfg->shader)) return false;
	/* (RETRODS_CRT_GAME_ONLY: a measurement's, the shader on the game's screen alone beside both) */
	static int gameOnly = -1;
	if (gameOnly < 0 && (gameOnly = getenv("RETRODS_CRT_GAME_ONLY") != NULL)) fprintf(stderr, "shader: on the game's screen alone (RETRODS_CRT_GAME_ONLY)\n");
	if (gameOnly) return false;
	SDL_Rect r = screens[screen].rect;
	bool ok = crt_begin(screen, true, r.w, r.h, (SDL_Rect) { 0, 0, r.w, r.h });
	static bool said;
	if (!ok && !said) said = true, fprintf(stderr, "shader: not drawn on the second screen: no picture to draw its page in (%s)\n", SDL_GetError());
	return ok;
}

bool ui_crt_page_on(void) {
	return crt.on && crt.page;
}

/* The lines of what the page shows in r. Two pictures of a page over or under
 * each other (a list sliding up as a map goes) are on one television: the
 * first one's lines. Two beside each other, one sliding in as the other goes (Symphony
 * of the Night's pages), have their own. */
static void crt_page_lines(SDL_Rect r, int lines) {
	if (lines <= 0 || r.w <= 0 || r.h <= 0 || crt.nParts == CRT_PARTS) return;
	SDL_Rect all = { 0, 0, crt.w, crt.h }, seen;
	if (!SDL_IntersectRect(&r, &all, &seen)) return;
	for (int i = 0; i < crt.nParts; ++i) {
		/* (rounded to pixels, two side by side may share a column or two) */
		SDL_Rect p = crt.parts[i].r;
		if (SDL_min(p.x + p.w, seen.x + seen.w) - SDL_max(p.x, seen.x) > 4) return;
	}
	crt.parts[crt.nParts].r = r, crt.parts[crt.nParts++].lines = lines;
}

static void crt_page_draw(int screen) {
	Screen* s = &screens[screen];
	SDL_Renderer* ren = views[s->view].ren;
	SDL_Texture* pic = crtTex[s->view][1];
	/* the page as it is first: what no shader covers, or can't, stays plain */
	SDL_RenderCopy(ren, pic, NULL, &s->rect);
	static int said = -1;
	if (said != crt.nParts) {
		said = crt.nParts;
		if (!said) fprintf(stderr, "shader: the second screen's page is plain: it doesn't say how many lines it has\n");
		for (int i = 0; i < crt.nParts; ++i) {
			SDL_Rect p = crt.parts[i].r;
			fprintf(stderr, "shader: the second screen's page: %d lines in %d,%d %dx%d of %dx%d\n", crt.parts[i].lines, p.x, p.y, p.w, p.h, crt.w, crt.h);
		}
	}
	for (int i = 0; i < crt.nParts; ++i) {
		SDL_Rect p = crt.parts[i].r, over = { 0, 0, crt.w, crt.h };
		if (crt.nParts > 1) over.x = p.x, over.w = p.w; /* (alone, a page's lines go on to the screen's edges) */
		SDL_Rect all = { 0, 0, crt.w, crt.h };
		if (SDL_IntersectRect(&over, &all, &over))
			crt_draw_page(ren, pic, crt.w, crt.h, (SDL_Point) { s->rect.x, s->rect.y }, over, p, crt.parts[i].lines, cfg->shader - SH_CRT_GDV_MINI);
	}
}

void ui_crt_end(int screen) {
	if (!crt.on || crt.screen != screen) return;
	Screen* s = &screens[screen];
	*s = crt.was;
	crt.on = false;
	RECORD(screen, OP_CRT_END) {
		return;
	}
	int v = s->view;
	SDL_Renderer* ren = views[v].ren;
	SDL_SetRenderTarget(ren, NULL);
	SDL_Rect dst = { crt.dst.x + s->rect.x, crt.dst.y + s->rect.y, crt.dst.w, crt.dst.h }, clip = s->rect;
	if (crt.clipped) SDL_IntersectRect(&clip, &crt.clip, &clip);
	SDL_RenderSetClipRect(ren, &clip); /* (kept off the other screen) */
	if (crt.page) crt_page_draw(screen);
	else if (!crt_draw(ren, crtTex[v][0], crt.w, crt.h, dst, clip, cfg->shader - SH_CRT_GDV_MINI)) draw_pixels(ren, v, crtTex[v][0], crt.w, crt.h, &dst, 0);
	SDL_RenderSetClipRect(ren, crt.clipped ? &crt.clip : NULL);
}

/* ui_image_pixels' drawing, into dst on the current (screen) target. */
static void draw_pixels(SDL_Renderer* ren, int v, SDL_Texture* src, int w, int h, const SDL_Rect* dstp, int lcd) {
	SDL_Rect dst = *dstp;
	if (crt.on && crt.page) { /* (a page keeps its look: the picture drawn as without a shader, and its lines noted) */
		if (lcd) crt_page_lines(dst, h);
		lcd = 0;
	} else if (crt.on) { /* (into the picture a CRT shader reads: pixel for pixel, the shader does the scaling) */
		SDL_SetTextureScaleMode(src, SDL_ScaleModeNearest);
		SDL_RenderCopy(ren, src, NULL, &dst);
		return;
	}
	int k = SDL_max(1, SDL_min(dst.w / w, dst.h / h));
	bool exact = dst.w == w * k && dst.h == h * k;
	int c = lcd > 1 ? lcd : 1; /* source pixels per grid cell, each way */
	int gw = w / c, gh = h / c;
	if (!lcd && (exact || cfg->smooth)) {
		SDL_SetTextureScaleMode(src, cfg->smooth ? SDL_ScaleModeLinear : SDL_ScaleModeNearest);
		SDL_RenderCopy(ren, src, NULL, &dst);
		return;
	}
	if (lcd && exact && k * c >= 3) {
		/* Pixel perfect: draw straight to the screen, grid multiplied on top.
		 * No render-target switch, so tiled GPUs don't have to flush and
		 * reload the whole framebuffer. */
		SDL_SetTextureScaleMode(src, SDL_ScaleModeNearest);
		SDL_RenderCopy(ren, src, NULL, &dst);
		SDL_Texture* grid = shader_mask(v, dst.w, dst.h, gw, gh, k * c);
		if (grid) SDL_RenderCopy(ren, grid, NULL, &dst);
		return;
	}
	if (lcd && (dst.w < gw * 3 || dst.h < gh * 3)) {
		/* small cells (a 640x480 screen): the picture as without the grid,
		 * then a grid made at the screen's resolution on top */
		draw_pixels(ren, v, src, w, h, &dst, 0);
		SDL_Texture* grid = shader_mask(v, dst.w, dst.h, gw, gh, 0);
		if (grid) SDL_RenderCopy(ren, grid, NULL, &dst);
		return;
	}
	SDL_Texture* target = SDL_RenderTargetSupported(ren) ? pipe_target(v, w * k, h * k) : NULL;
	if (!target) {
		/* no render targets: draw directly, grid on top */
		SDL_SetTextureScaleMode(src, SDL_ScaleModeNearest);
		SDL_RenderCopy(ren, src, NULL, &dst);
		if (lcd) {
			SDL_Texture* grid = shader_mask(v, w * k, h * k, gw, gh, k * c);
			if (grid) SDL_RenderCopy(ren, grid, NULL, &dst);
		}
		return;
	}
	SDL_Rect clipRect;
	SDL_RenderGetClipRect(ren, &clipRect);
	bool clipped = SDL_RenderIsClipEnabled(ren);
	SDL_RenderSetClipRect(ren, NULL); /* the clip belongs to the screen, not the pipe target */
	SDL_Texture* into = SDL_GetRenderTarget(ren); /* (the screen, or a page's picture) */
	SDL_SetRenderTarget(ren, target);
	SDL_SetTextureScaleMode(src, SDL_ScaleModeNearest);
	/* a picture with clear parts (A Link to the Past's items over its map):
	 * the target cleared and the picture copied in as it is, alpha and all,
	 * then blended onto the screen; the target is shared by every picture
	 * of a size, and what was left in it (the game's frame, 256 x 224 too)
	 * showed through. Opaque pictures as before. */
	SDL_BlendMode sb = SDL_BLENDMODE_NONE;
	SDL_GetTextureBlendMode(src, &sb);
	bool alpha = sb != SDL_BLENDMODE_NONE;
	if (alpha) {
		SDL_SetRenderDrawColor(ren, 0, 0, 0, 0);
		SDL_RenderClear(ren);
		SDL_SetTextureBlendMode(src, SDL_BLENDMODE_NONE);
	}
	SDL_RenderCopy(ren, src, NULL, NULL);
	if (alpha) SDL_SetTextureBlendMode(src, sb);
	if (lcd) {
		SDL_Texture* grid = shader_mask(v, w * k, h * k, gw, gh, k * c);
		if (grid) SDL_RenderCopy(ren, grid, NULL, NULL);
	}
	SDL_SetRenderTarget(ren, into);
	if (clipped) SDL_RenderSetClipRect(ren, &clipRect);
	SDL_SetTextureScaleMode(target, exact ? SDL_ScaleModeNearest : SDL_ScaleModeLinear);
	SDL_SetTextureBlendMode(target, alpha ? SDL_BLENDMODE_BLEND : SDL_BLENDMODE_NONE);
	SDL_RenderCopy(ren, target, NULL, &dst);
}

/* How far draw_pixels' smoothing carries a pixel's colour past its edge,
 * in the image's pixels: none where it scales by nearest (whole sizes); half
 * a pixel when cfg->smooth scales the image straight up; at the sizes between,
 * half a pixel of the whole-size copy it's smoothed from (1/(2k)). Kept
 * beside draw_pixels: the same choices, in the same order. */
static double pixels_spread(SDL_Renderer* ren, int w, int h, const SDL_Rect* dst, int lcd) {
	int k = SDL_max(1, SDL_min(dst->w / w, dst->h / h));
	bool exact = dst->w == w * k && dst->h == h * k;
	int c = lcd > 1 ? lcd : 1, gw = w / c, gh = h / c;
	if (!lcd && (exact || cfg->smooth)) return cfg->smooth ? 0.5 : 0;
	if (lcd && exact && k * c >= 3) return 0;
	if (lcd && (dst->w < gw * 3 || dst->h < gh * 3)) return pixels_spread(ren, w, h, dst, 0);
	if (!SDL_RenderTargetSupported(ren)) return 0;
	return exact ? 0 : 0.5 / k;
}

double ui_image_pixels_spread(int screen, int w, int h, const char* mode, int lcd) {
	if (crt.on && !crt.page && crt.screen == screen) return 0;
	SDL_Rect dst = ui_image_rect(screen, w, h, mode);
	return w > 0 && h > 0 && dst.w > 0 && dst.h > 0 ? pixels_spread(views[screens[screen].view].ren, w, h, &dst, lcd) : 0;
}

SDL_Rect ui_image_rect(int screen, int w, int h, const char* mode) {
	if (crt.on && !crt.page && crt.screen == screen) return (SDL_Rect) { 0, 0, crt.w, crt.h };
	SDL_Rect area = screens[screen].pic, dst;
	fit_rect_at(&area, w, h, mode, screens[screen].align, &dst);
	return dst;
}

static bool inRound;
void ui_fill(int screen, SDL_Rect r, SDL_Color c) {
	if (!inKey) key_layer(screen, r, c);
	if (!inKey && !inRound) AUDIT('f', screen, r, c, 0, 0, NULL);
	RECORD(screen, OP_FILL) {
		o->r = r, o->col = c;
		return;
	}
	Screen* s = &screens[screen];
	r.x += s->rect.x;
	r.y += s->rect.y;
	SDL_Renderer* ren = views[s->view].ren;
	SDL_SetRenderDrawColor(ren, c.r, c.g, c.b, c.a);
	SDL_RenderFillRect(ren, &r);
}

void ui_dim(int screen, Uint8 alpha) {
	ui_fill(screen, (SDL_Rect) { 0, 0, screens[screen].rect.w, screens[screen].rect.h }, (SDL_Color) { 0, 0, 0, alpha });
}

float ui_px(int screen) {
	return SDL_max(2.0f, screens[screen].rect.h / 192.0f);
}

int ui_text_width(const char* s, int px) {
	int n = (int) strlen(s);
	return n ? n * 6 * px - px : 0;
}

void ui_text(int screen, int x, int y, int px, const char* str, SDL_Color c) {
	AUDIT('t', screen, ((SDL_Rect) { x, y, ui_text_width(str, px), 7 * px }), c, 0, px, str);
	RECORD(screen, OP_TEXT) {
		o->a = x, o->b = y, o->c = px, o->col = c;
		snprintf(o->text, sizeof(o->text), "%s", str);
		return;
	}
	Screen* s = &screens[screen];
	x += s->rect.x;
	y += s->rect.y;
	SDL_Renderer* ren = views[s->view].ren;
	SDL_SetRenderDrawColor(ren, c.r, c.g, c.b, c.a);
	SDL_Rect rects[256];
	int n = 0;
	for (; *str; ++str, x += 6 * px) {
		const uint8_t* g = font_glyph(*str);
		for (int row = 0; row < 7; ++row) {
			for (int col = 0; col < 5; ++col) {
				if ((g[row] >> (4 - col)) & 1) {
					rects[n++] = (SDL_Rect) { x + col * px, y + row * px, px, px };
					if (n == 256) {
						SDL_RenderFillRects(ren, rects, n);
						n = 0;
					}
				}
			}
		}
	}
	if (n) SDL_RenderFillRects(ren, rects, n);
}

void ui_text_center(int screen, int cx, int y, int px, const char* s, SDL_Color c) {
	ui_text(screen, cx - ui_text_width(s, px) / 2, y, px, s, c);
}

SDL_Surface* image_load(const char* path); /* image.c */
const char* image_why(const char* path); /* image.c */

SDL_Surface* image_load_mem(const unsigned char* data, size_t size); /* image.c */

static bool textures_from(SDL_Surface* s, SDL_Texture* out[2], int* w, int* h, bool smooth) {
	out[0] = out[1] = NULL;
	if (!s) return false;
	*w = s->w;
	*h = s->h;
	for (int v = 0; v < nViews; ++v) {
		out[v] = SDL_CreateTextureFromSurface(views[v].ren, s);
		if (out[v]) SDL_SetTextureBlendMode(out[v], SDL_BLENDMODE_BLEND);
		if (out[v] && smooth) SDL_SetTextureScaleMode(out[v], SDL_ScaleModeLinear);
	}
	SDL_FreeSurface(s);
	return true;
}

bool ui_load_image(const char* path, SDL_Texture* out[2], int* w, int* h, bool smooth) {
	return textures_from(image_load(path), out, w, h, smooth);
}

bool ui_load_surface(SDL_Surface* s, SDL_Texture* out[2], int* w, int* h, bool smooth) {
	return textures_from(s, out, w, h, smooth);
}

bool ui_load_png(const unsigned char* png, size_t size, SDL_Texture* out[2], int* w, int* h) {
	return textures_from(image_load_mem(png, size), out, w, h, true);
}

bool ui_load_brand(int id, SDL_Texture* out[2], int* w, int* h) {
	return textures_from(image_load_mem(brandImages[id].png, brandImages[id].size), out, w, h, true);
}

bool ui_load_brand_inked(int id, SDL_Color disc, SDL_Color ink, SDL_Texture* out[2], int* w, int* h) {
	SDL_Surface* s = image_load_mem(brandImages[id].png, brandImages[id].size);
	SDL_Surface* c = s ? SDL_ConvertSurfaceFormat(s, SDL_PIXELFORMAT_RGBA32, 0) : NULL;
	if (s) SDL_FreeSurface(s);
	if (!c) return false;
	/* the prompts are a white disc with a navy letter (tools/make_brand.py:
	 * red 255 and 16), smoothed between them: each pixel is put back as the
	 * same mix of the new two */
	for (int y = 0; y < c->h; ++y) {
		Uint8* p = (Uint8*) c->pixels + y * c->pitch;
		for (int x = 0; x < c->w; ++x, p += 4) {
			float t = SDL_clamp((255 - p[0]) / (255.f - 16.f), 0.f, 1.f);
			p[0] = (Uint8) (disc.r + (ink.r - disc.r) * t + 0.5f);
			p[1] = (Uint8) (disc.g + (ink.g - disc.g) * t + 0.5f);
			p[2] = (Uint8) (disc.b + (ink.b - disc.b) * t + 0.5f);
		}
	}
	return textures_from(c, out, w, h, true);
}

void ui_free_image(SDL_Texture* tex[2]) {
	for (int v = 0; v < 2; ++v) {
		if (tex[v]) SDL_DestroyTexture(tex[v]);
		tex[v] = NULL;
	}
}

static bool file_there(const char* p) {
	FILE* f = fopen(p, "rb");
	if (f) fclose(f);
	return f != NULL;
}

/* The extracted logo's file (whether it exists yet or not). */
static void extracted_path(const Config* c, const char* code, char* path, size_t n) {
	const GameModule* m = module_own(NULL, code);
	if (m && m->logo && m->logo->rev) snprintf(path, n, "%s/logos/%s-r%d.png", c->stateDir, code, m->logo->rev);
	else snprintf(path, n, "%s/logos/%s.png", c->stateDir, code);
}

/* The extracted logo, or NULL. A blank one is taken as missing: versions
 * before #208 kept one when the title didn't come up, and it showed as black
 * in place of the game's name. The file is deleted, so it's made again as any
 * missing one is; never where the player's own logos are kept (asset_dir set
 * to the states folder), where it could be theirs. */
static SDL_Surface* extracted_logo(const Config* c, const char* path) {
	SDL_Surface* s = image_load(path);
	if (!s || !logo_blank(s->pixels, s->w, s->h)) return s;
	struct stat own, made;
	bool shared = stat(c->assetDir, &own) == 0 && stat(c->stateDir, &made) == 0 && own.st_dev == made.st_dev && own.st_ino == made.st_ino;
	if (shared) return s;
	SDL_FreeSurface(s);
	fprintf(stderr, "logo: %s is blank, an older version's: %s\n", path, remove(path) == 0 ? "deleted" : "not used");
	return NULL;
}

/* The player's own logo for the game: <asset_dir>/logos/<CODE>.png|.bmp|.jpg|.webp. */
static bool own_logo(const Config* c, const char* code, char* path, size_t n) {
	const char* exts[] = { "png", "bmp", "jpg", "jpeg", "webp" };
	for (int i = 0; i < 5; ++i) {
		snprintf(path, n, "%s/logos/%s.%s", c->assetDir, code, exts[i]);
		if (file_there(path)) return true;
	}
	return false;
}

/* A name's title: lower case, cut at its first "(" or "[" (the type info:
 * region, revision, dump flags), spaces at its end dropped. */
static void title_key(const char* name, size_t len, char* out, size_t n) {
	size_t o = 0;
	for (size_t i = 0; i < len && name[i] && name[i] != '(' && name[i] != '[' && o + 1 < n; ++i)
		out[o++] = (char) SDL_tolower((unsigned char) name[i]);
	while (o > 0 && (out[o - 1] == ' ' || out[o - 1] == '_')) --o;
	out[o] = 0;
}

/* logo_folder's image files, listed once (and again when it changes). */
static struct {
	char dir[512];
	time_t mtime;
	char** names;
	int n;
} logoDir;

static void logo_dir_list(const char* dir) {
	struct stat st;
	if (stat(dir, &st) != 0) st.st_mtime = 0;
	if (logoDir.names && !strcmp(logoDir.dir, dir) && logoDir.mtime == st.st_mtime) return;
	for (int i = 0; i < logoDir.n; ++i) free(logoDir.names[i]);
	free(logoDir.names);
	logoDir.names = NULL, logoDir.n = 0;
	snprintf(logoDir.dir, sizeof(logoDir.dir), "%s", dir);
	logoDir.mtime = st.st_mtime;
	DIR* d = opendir(dir);
	if (!d) return;
	int cap = 0;
	struct dirent* e;
	while ((e = readdir(d))) {
		const char* dot = strrchr(e->d_name, '.');
		if (!dot || (strcasecmp(dot, ".png") && strcasecmp(dot, ".jpg") && strcasecmp(dot, ".jpeg") && strcasecmp(dot, ".webp"))) continue;
		if (logoDir.n == cap) {
			cap = cap ? cap * 2 : 256;
			char** nn = realloc(logoDir.names, sizeof(char*) * cap);
			if (!nn) break;
			logoDir.names = nn;
		}
		logoDir.names[logoDir.n++] = strdup(e->d_name);
	}
	closedir(d);
}

/* A scraped logo (GEN-11): in logo_folder, the image whose name is the ROM
 * file's, whatever type info either has: "Game Name (USA).png",
 * "Game Name.jpg" and "Game Name-marquee.png" all go with
 * "Game Name (USA) (Rev 1).gba". Best first: the ROM's whole name, then
 * the same title, then the title with -marquee / -wheel / -logo, then with
 * any other -suffix; PNG or WebP before JPG (they can be transparent); then by name. */
static bool scraped_logo(const Config* c, const char* rom, char* path, size_t n) {
	if (!c->logoFolder[0] || !rom || !rom[0]) return false;
	const char* base = strrchr(rom, '/');
	base = base ? base + 1 : rom;
	const char* rdot = strrchr(base, '.');
	size_t rlen = rdot && rdot != base ? (size_t) (rdot - base) : strlen(base);
	char rkey[512];
	title_key(base, rlen, rkey, sizeof(rkey));
	size_t klen = strlen(rkey);
	if (!klen) return false;
	logo_dir_list(c->logoFolder);
	int best = -1, bestScore = 1 << 30;
	for (int i = 0; i < logoDir.n; ++i) {
		const char* f = logoDir.names[i];
		const char* fdot = strrchr(f, '.');
		size_t flen = (size_t) (fdot - f);
		char fkey[512];
		title_key(f, flen, fkey, sizeof(fkey));
		int rank;
		if (flen == rlen && !strncasecmp(f, base, rlen)) rank = 0;
		else if (!strcmp(fkey, rkey)) rank = 1;
		else if (!strncmp(fkey, rkey, klen) && (fkey[klen] == '-' || fkey[klen] == '_' || fkey[klen] == '.')) {
			const char* tail = fkey + klen + 1;
			rank = !strcmp(tail, "marquee") || !strcmp(tail, "wheel") || !strcmp(tail, "logo") ? 2 : 3;
		} else continue;
		int score = rank * 2 + (strcasecmp(fdot, ".png") && strcasecmp(fdot, ".webp") ? 1 : 0); /* PNG and WebP can be transparent */
		if (score < bestScore || (score == bestScore && strcmp(f, logoDir.names[best]) < 0)) best = i, bestScore = score;
	}
	if (best < 0) return false;
	snprintf(path, n, "%s/%s", c->logoFolder, logoDir.names[best]);
	return true;
}

/* A pixel unlike the background: any alpha, or, in a JPEG (no alpha to cut
 * by), a colour away from its top-left corner's (JPEG noise allowed for). */
static bool drawn_px(const uint8_t* p, const uint8_t* bg) {
	if (!bg) return p[3] != 0;
	return abs(p[0] - bg[0]) > 24 || abs(p[1] - bg[1]) > 24 || abs(p[2] - bg[2]) > 24;
}

/* What's drawn, the rest cut away: a PNG's transparent padding, or a
 * JPEG's plain border (its background inside the logo's box stays). A PNG
 * with no transparency is kept whole: its background is the logo's. */
static SDL_Surface* trim_alpha(SDL_Surface* s, bool jpeg) {
	uint8_t corner[4];
	memcpy(corner, s->pixels, 4);
	const uint8_t* bg = jpeg ? corner : NULL;
	int x0 = s->w, y0 = s->h, x1 = -1, y1 = -1;
	for (int y = 0; y < s->h; ++y) {
		const uint8_t* row = (const uint8_t*) s->pixels + (size_t) y * s->pitch;
		for (int x = 0; x < s->w; ++x) {
			if (!drawn_px(row + x * 4, bg)) continue;
			if (x < x0) x0 = x;
			if (x > x1) x1 = x;
			if (y < y0) y0 = y;
			y1 = y;
		}
	}
	if (x1 < 0 || (x0 == 0 && y0 == 0 && x1 == s->w - 1 && y1 == s->h - 1)) return s;
	SDL_Surface* t = SDL_CreateRGBSurfaceWithFormat(0, x1 - x0 + 1, y1 - y0 + 1, 32, SDL_PIXELFORMAT_RGBA32);
	if (!t) return s;
	for (int y = 0; y < t->h; ++y)
		memcpy((uint8_t*) t->pixels + (size_t) y * t->pitch, (const uint8_t*) s->pixels + (size_t) (y0 + y) * s->pitch + (size_t) x0 * 4, (size_t) t->w * 4);
	SDL_FreeSurface(s);
	return t;
}

/* s resampled to w x h: each output pixel the average of the source pixels
 * it covers (weighted by alpha, so transparent edges don't darken), or the
 * nearest one when it's enlarged. RGBA32 in and out. */
SDL_Surface* ui_resample(const SDL_Surface* s, int w, int h) {
	SDL_Surface* o = SDL_CreateRGBSurfaceWithFormat(0, w, h, 32, SDL_PIXELFORMAT_RGBA32);
	if (!o) return NULL;
	for (int y = 0; y < h; ++y) {
		int sy0 = y * s->h / h, sy1 = SDL_max(sy0 + 1, (y + 1) * s->h / h);
		uint8_t* out = (uint8_t*) o->pixels + (size_t) y * o->pitch;
		for (int x = 0; x < w; ++x) {
			int sx0 = x * s->w / w, sx1 = SDL_max(sx0 + 1, (x + 1) * s->w / w);
			double r = 0, g = 0, b = 0, a = 0;
			int cnt = 0;
			for (int yy = sy0; yy < sy1; ++yy) {
				const uint8_t* p = (const uint8_t*) s->pixels + (size_t) yy * s->pitch + (size_t) sx0 * 4;
				for (int xx = sx0; xx < sx1; ++xx, p += 4) {
					r += p[0] * p[3], g += p[1] * p[3], b += p[2] * p[3], a += p[3];
					++cnt;
				}
			}
			uint8_t* q = out + x * 4;
			if (a > 0) {
				q[0] = (uint8_t) lround(r / a), q[1] = (uint8_t) lround(g / a), q[2] = (uint8_t) lround(b / a);
			} else {
				q[0] = q[1] = q[2] = 0;
			}
			q[3] = (uint8_t) lround(a / cnt);
		}
	}
	return o;
}

/* What the last logo choice was, for the log (once per change) and bug
 * reports: which file, or why a custom one wasn't used. */
static char logoNote[1400];
static char logoBad[1200]; /* the last custom logo that couldn't be read */
static void logo_note(const char* fmt, ...) {
	char s[sizeof(logoNote)];
	va_list ap;
	va_start(ap, fmt);
	vsnprintf(s, sizeof(s), fmt, ap);
	va_end(ap);
	if (!strcmp(s, logoNote)) return;
	snprintf(logoNote, sizeof(logoNote), "%s", s);
	fprintf(stderr, "logo: %s\n", s);
}

const char* ui_logo_note(void) {
	return logoNote[0] ? logoNote : "none yet";
}

/* The last scraped logo made, kept: making it means reading a big PNG. */
static struct {
	char src[1200];
	int refH, pixelate;
	SDL_Surface* s;
	int sub;
	bool provisional;
} scrapedCache;
static bool scrapedProvisional;

/* The player's own or a scraped logo sized as the game's own (GEN-11): as
 * tall as the extracted logo (refH GBA pixels; until that exists, within LOGO_BOX_W x LOGO_BOX_H),
 * never wider than the GBA screen. Pixelated: one pixel per GBA pixel (*sub
 * 1); otherwise LOGO_SUB pixels per GBA pixel, the same size on the screen. */
#define LOGO_BOX_W 224
#define LOGO_BOX_H 64
static SDL_Surface* sized_surface(const Config* c, const char* src, const char* code, int* sub) {
	char ref[1200];
	extracted_path(c, code, ref, sizeof(ref));
	int refH = 0;
	SDL_Surface* r = extracted_logo(c, ref);
	if (r) refH = r->h, SDL_FreeSurface(r);
	if (scrapedCache.s && !strcmp(scrapedCache.src, src) && scrapedCache.refH == refH && scrapedCache.pixelate == (c->customLogos == CL_PIXELATED)) {
		*sub = scrapedCache.sub;
		scrapedProvisional = scrapedCache.provisional;
		return SDL_DuplicateSurface(scrapedCache.s);
	}
	SDL_Surface* img = image_load(src);
	if (!img) {
		snprintf(logoBad, sizeof(logoBad), "%s", src);
		logo_note("%s can't be read: %s; the game's own logo instead", src, image_why(src));
		return NULL;
	}
	const char* ext = strrchr(src, '.');
	img = trim_alpha(img, ext && (!strcasecmp(ext, ".jpg") || !strcasecmp(ext, ".jpeg")));
	float gw, gh; /* the size in SNES pixels */
	if (refH > 0) {
		gh = (float) SDL_min(refH, SNES_H);
		gw = (float) img->w * gh / img->h;
		if (gw > SNES_W) gw = SNES_W, gh = (float) img->h * SNES_W / img->w;
	} else {
		float sc = SDL_min((float) LOGO_BOX_W / img->w, (float) LOGO_BOX_H / img->h);
		gw = img->w * sc, gh = img->h * sc;
	}
	int k = c->customLogos == CL_PIXELATED ? 1 : LOGO_SUB;
	int w = SDL_max(1, (int) lroundf(gw * k)), h = SDL_max(1, (int) lroundf(gh * k));
	SDL_Surface* o = ui_resample(img, w, h);
	SDL_FreeSurface(img);
	if (!o) return NULL;
	if (scrapedCache.s) SDL_FreeSurface(scrapedCache.s);
	snprintf(scrapedCache.src, sizeof(scrapedCache.src), "%s", src);
	scrapedCache.refH = refH, scrapedCache.pixelate = c->customLogos == CL_PIXELATED;
	scrapedCache.s = o, scrapedCache.sub = k, scrapedCache.provisional = refH <= 0;
	*sub = k;
	scrapedProvisional = refH <= 0;
	return SDL_DuplicateSurface(o);
}

void ui_logo_folder(const Config* c) {
	char path[1200];
	snprintf(path, sizeof(path), "%s/logos", c->stateDir);
	mkdirs(path);
}

void ui_logo_queue(const Config* c, const char* rom, const char* code) {
	char path[1200];
	extracted_path(c, code, path, sizeof(path));
	if (!file_there(path)) logo_request(rom, code, path);
}

bool ui_logo_provisional(void) {
	return scrapedProvisional;
}

/* The logo's source: the player's own file or a scraped one (path set), or
 * the extracted one (path its file, which may not exist yet). */
int ui_logo_source(const Config* c, const char* rom, const char* code, char* path, size_t n) {
	if (c->customLogos != CL_OFF) {
		/* (one that couldn't be read keeps saying so: sized_surface falls back) */
		if (own_logo(c, code, path, n)) {
			if (strcmp(path, logoBad)) logo_note("own %s", path);
			return LOGO_OWN;
		}
		if (scraped_logo(c, rom, path, n)) {
			if (strcmp(path, logoBad)) logo_note("scraped %s", path);
			return LOGO_SCRAPED;
		}
	}
	if (c->customLogos == CL_OFF) logo_note("the game's own (custom_logos = off)");
	else if (c->logoFolder[0]) {
		struct stat st;
		const char* base = rom ? strrchr(rom, '/') : NULL;
		if (stat(c->logoFolder, &st) != 0 || !S_ISDIR(st.st_mode))
			logo_note("the game's own: logo_folder %s isn't a folder", c->logoFolder);
		else
			logo_note("the game's own: nothing in %s (%d images) named after %s, and no logos/%s.png", c->logoFolder,
			          logoDir.n, base ? base + 1 : rom ? rom : "?", code);
	} else logo_note("the game's own (no logos/%s.png, logo_folder not set)", code);
	extracted_path(c, code, path, n);
	return LOGO_EXTRACTED;
}

bool ui_logo_custom(const Config* c, const char* rom, const char* code) {
	char path[1200];
	return own_logo(c, code, path, sizeof(path)) || scraped_logo(c, rom, path, sizeof(path));
}

SDL_Surface* ui_logo_surface(const Config* c, const char* rom, const char* code, bool* pixelArt, int* sub) {
	char path[1200];
	int one;
	if (!sub) sub = &one;
	*sub = 1;
	scrapedProvisional = false;
	if (ui_logo_source(c, rom, code, path, sizeof(path)) != LOGO_EXTRACTED) {
		/* the player's own or a scraped logo, as tall as the extracted one (GEN-11) */
		SDL_Surface* s = sized_surface(c, path, code, sub);
		if (s) {
			*pixelArt = *sub == 1;
			return s;
		}
		extracted_path(c, code, path, sizeof(path));
	}
	*pixelArt = true;
	return extracted_logo(c, path);
}

bool ui_load_logo(const Config* c, const char* rom, const char* code, SDL_Texture* tex[2], int* w, int* h,
                  bool* pixelArt) {
	char path[1200];
	scrapedProvisional = false;
	/* (made sure of once: 1.3 ms on the Duo, for every tile of the grid, #194) */
	static char made[1024];
	if (strcmp(made, c->stateDir)) ui_logo_folder(c), snprintf(made, sizeof(made), "%s", c->stateDir);
	char ext[1200];
	extracted_path(c, code, ext, sizeof(ext));
	/* the player's own logo, else a scraped one: sized from the extracted
	 * one (made if missing) */
	if (ui_logo_source(c, rom, code, path, sizeof(path)) != LOGO_EXTRACTED) {
		int sub = 1;
		SDL_Surface* s = sized_surface(c, path, code, &sub);
		if (s) {
			if (scrapedProvisional && rom) logo_request(rom, code, ext);
			*pixelArt = sub == 1;
			return textures_from(s, tex, w, h, sub > 1);
		}
	}
	/* otherwise the one extracted from the game's own title screen */
	*pixelArt = true;
	if (textures_from(extracted_logo(c, ext), tex, w, h, false)) return true;
	if (rom) logo_request(rom, code, ext);
	return false;
}

void ui_screenshot(const char* path) {
#ifdef __ANDROID__
	android_second_restore();
#endif
	View* v = &views[0];
	int w, h;
	SDL_GetRendererOutputSize(v->ren, &w, &h);
	SDL_Surface* s = SDL_CreateRGBSurfaceWithFormat(0, w, h, 32, SDL_PIXELFORMAT_ARGB8888);
	if (SDL_RenderReadPixels(v->ren, NULL, SDL_PIXELFORMAT_ARGB8888, s->pixels, s->pitch) == 0) {
		SDL_SaveBMP(s, path);
		fprintf(stderr, "screenshot %dx%d -> %s\n", w, h, path);
	} else {
		fprintf(stderr, "screenshot failed: %s\n", SDL_GetError());
	}
	SDL_FreeSurface(s);
}

/* stb_image_write is compiled in logo.c */
int stbi_write_png(char const* filename, int w, int h, int comp, const void* data, int stride_in_bytes);

bool ui_screenshot_stacked(const char* pngPath) {
	return ui_screenshot_stacked_keep(pngPath, NULL, NULL, NULL);
}

bool ui_snapshot_screen(int screen, SDL_Texture* out[2], int* w, int* h) {
	out[0] = out[1] = NULL;
	if (screen < 0 || screen >= nScreens) return false;
	SDL_Rect r = screens[screen].rect;
	SDL_Surface* sf = SDL_CreateRGBSurfaceWithFormat(0, r.w, r.h, 32, SDL_PIXELFORMAT_ABGR8888);
	if (!sf) return false;
	bool ok;
#ifdef __ANDROID__
	if (views[screens[screen].view].retained) {
		/* drawn now and read back, not shown (ui_present draws and shows it, #81) */
		swReadDst = sf->pixels, swReadRect = r, swReadPitch = sf->pitch, swReadOk = false;
		sw_render(screens[screen].view);
		ok = swReadOk;
		swReadDst = NULL;
	} else
#endif
		ok = SDL_RenderReadPixels(views[screens[screen].view].ren, &r, SDL_PIXELFORMAT_ABGR8888, sf->pixels, sf->pitch) == 0;
	if (!ok) {
		SDL_FreeSurface(sf);
		return false;
	}
	for (int y = 0; y < r.h; ++y) {
		Uint8* px = (Uint8*) sf->pixels + (size_t) y * sf->pitch;
		for (int x = 0; x < r.w; ++x) px[x * 4 + 3] = 255;
	}
	return textures_from(sf, out, w, h, true);
}

bool ui_screenshot_stacked_keep(const char* pngPath, unsigned char** keep, int* keepW, int* keepH) {
	if (keep) *keep = NULL;
	int W = 0, H = 0;
	for (int i = 0; i < nScreens; ++i) {
		W = SDL_max(W, screens[i].rect.w);
		H += screens[i].rect.h + (i ? CLIP_BAND : 0); /* (the band between them, as in clips) */
	}
	if (!W || !H) return false;
	unsigned char* img = calloc((size_t) W * H, 4);
	if (!img) return false;
	bool ok = true;
	int y = 0;
	for (int i = 0; i < nScreens && ok; ++i) {
		if (i) {
			for (size_t p = (size_t) y * W; p < (size_t) (y + CLIP_BAND) * W; ++p) {
				img[p * 4] = CLIP_BAND_RGB >> 16 & 255, img[p * 4 + 1] = CLIP_BAND_RGB >> 8 & 255, img[p * 4 + 2] = CLIP_BAND_RGB & 255;
			}
			y += CLIP_BAND;
		}
		SDL_Rect r = screens[i].rect;
		/* ABGR8888 is R, G, B, A in memory: what the PNG writer wants */
		unsigned char* dst = img + (size_t) y * W * 4 + (size_t) (W - r.w) / 2 * 4;
#ifdef __ANDROID__
		if (views[screens[i].view].retained) {
			/* drawn now (otherwise at ui_present), read back while it's drawn */
			swReadDst = dst, swReadRect = r, swReadPitch = W * 4, swReadOk = false;
			sw_render(screens[i].view);
			ok = swReadOk;
			swReadDst = NULL;
			y += r.h;
			continue;
		}
#endif
		ok = SDL_RenderReadPixels(views[screens[i].view].ren, &r, SDL_PIXELFORMAT_ABGR8888, dst, W * 4) == 0;
		y += r.h;
	}
	for (size_t p = 0; ok && p < (size_t) W * H; ++p) img[p * 4 + 3] = 255;
	if (ok && pngPath) ok = stbi_write_png(pngPath, W, H, 4, img, W * 4) != 0;
	if (pngPath) fprintf(stderr, "screenshot %dx%d -> %s: %s\n", W, H, pngPath, ok ? "ok" : SDL_GetError());
	if (ok && keep) {
		/* (the card's preview: half the size, each pixel the average of four) */
		int w = W / 2, h = H / 2;
		unsigned char* half = malloc((size_t) w * h * 4);
		for (int y = 0; half && y < h; ++y) {
			for (int x = 0; x < w; ++x) {
				const unsigned char* a = img + ((size_t) (2 * y) * W + 2 * x) * 4;
				const unsigned char* b = a + (size_t) W * 4;
				for (int c = 0; c < 4; ++c) half[((size_t) y * w + x) * 4 + c] = (unsigned char) ((a[c] + a[4 + c] + b[c] + b[4 + c] + 2) / 4);
			}
		}
		*keep = half, *keepW = w, *keepH = h;
	}
	free(img);
	return ok;
}

void ui_osd(const char* fmt, ...) {
	va_list ap;
	va_start(ap, fmt);
	vsnprintf(osdText, sizeof(osdText), tr(fmt), ap);
	va_end(ap);
	osdUntil = ticks + 120, osdSince = ticks;
}

void ui_osd_long(const char* fmt, ...) {
	va_list ap;
	va_start(ap, fmt);
	vsnprintf(osdText, sizeof(osdText), tr(fmt), ap);
	va_end(ap);
	osdUntil = ticks + 300, osdSince = ticks;
}

const char* ui_osd_text(void) {
	return ticks < osdUntil ? osdText : NULL;
}

/* how much of the message shows, 0 .. 1: in over its first frames, out over its last */
float ui_osd_fade(void) {
	if (ticks >= osdUntil) return 0;
	float in = (float) (ticks - osdSince + 1) / 8, out = (float) (osdUntil - ticks) / 24;
	return SDL_clamp(SDL_min(in, out), 0.f, 1.f);
}

/* ------------------------------------------------------------ rounded boxes, Futura labels */

#define DISC 64
static SDL_Texture* discTex[2]; /* white anti-aliased disc, per view */

static void disc_drop(void) {
	for (int v = 0; v < 2; ++v) {
		if (discTex[v]) SDL_DestroyTexture(discTex[v]);
		discTex[v] = NULL;
	}
}

static SDL_Texture* disc_texture(int view) {
	if (discTex[view]) return discTex[view];
	SDL_Surface* s = SDL_CreateRGBSurfaceWithFormat(0, DISC, DISC, 32, SDL_PIXELFORMAT_RGBA32);
	if (!s) return NULL;
	for (int y = 0; y < DISC; ++y) {
		for (int x = 0; x < DISC; ++x) {
			/* 4x4 supersampled coverage */
			int in = 0;
			for (int sy = 0; sy < 4; ++sy) {
				for (int sx = 0; sx < 4; ++sx) {
					float dx = x + (sx + 0.5f) / 4 - DISC / 2.0f, dy = y + (sy + 0.5f) / 4 - DISC / 2.0f;
					in += dx * dx + dy * dy <= (DISC / 2.0f) * (DISC / 2.0f);
				}
			}
			((Uint32*) s->pixels)[y * (s->pitch / 4) + x] = SDL_MapRGBA(s->format, 255, 255, 255, (Uint8) (in * 255 / 16));
		}
	}
	discTex[view] = SDL_CreateTextureFromSurface(views[view].ren, s);
	SDL_FreeSurface(s);
	if (discTex[view]) {
		SDL_SetTextureBlendMode(discTex[view], SDL_BLENDMODE_BLEND);
		SDL_SetTextureScaleMode(discTex[view], SDL_ScaleModeLinear);
	}
	return discTex[view];
}

void ui_fill_round(int screen, SDL_Rect r, SDL_Color c, int radius) {
	if (!inKey) key_layer(screen, r, c);
	if (!inKey) AUDIT('f', screen, r, c, 1, 0, NULL);
	RECORD(screen, OP_ROUND) {
		o->r = r, o->col = c, o->a = radius;
		return;
	}
	radius = SDL_min(radius, SDL_min(r.w, r.h) / 2);
	inRound = true;
	if (radius <= 0) {
		ui_fill(screen, r, c);
		inRound = false;
		return;
	}
	/* the middle as three non-overlapping rects (so translucent fills stay even) */
	ui_fill(screen, (SDL_Rect) { r.x + radius, r.y, r.w - 2 * radius, r.h }, c);
	ui_fill(screen, (SDL_Rect) { r.x, r.y + radius, radius, r.h - 2 * radius }, c);
	ui_fill(screen, (SDL_Rect) { r.x + r.w - radius, r.y + radius, radius, r.h - 2 * radius }, c);
	inRound = false;
	Screen* s = &screens[screen];
	SDL_Texture* t = disc_texture(s->view);
	if (!t) return;
	SDL_SetTextureColorMod(t, c.r, c.g, c.b);
	SDL_SetTextureAlphaMod(t, c.a);
	int h = DISC / 2;
	SDL_Rect src[4] = { { 0, 0, h, h }, { h, 0, h, h }, { 0, h, h, h }, { h, h, h, h } };
	int ox = s->rect.x + r.x, oy = s->rect.y + r.y;
	SDL_Rect dst[4] = { { ox, oy, radius, radius }, { ox + r.w - radius, oy, radius, radius },
		                { ox, oy + r.h - radius, radius, radius }, { ox + r.w - radius, oy + r.h - radius, radius, radius } };
	for (int i = 0; i < 4; ++i) SDL_RenderCopy(views[s->view].ren, t, &src[i], &dst[i]);
}


/* ---------------------------------------------------------- keys and the theme
 * The menus' buttons look like a GBA's: a raised key with an edge under it.
 * Dark (the default): dark grey keys with a light rim and a heavy dark edge.
 * Light: pale grey keys. Text on a plain key in the light
 * theme is drawn in dark ink: ui_key notes where the keys are, and
 * ui_font_text turns light colours inside one into ink. */
static int themeLight;
static int accentIdx;
static SDL_Color accentSet[AC_COUNT];
static bool accentValid;

/* Purple is the original look; the other colours are its colours turned to
 * another hue, then darkened where needed so white text and the highlight read
 * on what's selected (and a little deeper still in the light theme, whose keys
 * are pale). The highlight is a pale tint of the hue (a light purple on purple). */
static const SDL_Color accBase[AC_COUNT] = {
	[AC_BG] = { 14, 14, 26, 255 }, [AC_HEADER] = { 30, 26, 52, 255 }, [AC_ROW] = { 22, 22, 38, 255 },
	[AC_BTN] = { 34, 30, 58, 240 }, [AC_BTN_SEL] = { 92, 52, 140, 250 }, [AC_EDGE] = { 150, 120, 210, 255 },
	[AC_HI] = { 232, 200, 120, 255 }, [AC_HI_INK] = { 122, 82, 0, 255 },
	[AC_SEL_MID] = { 102, 55, 153, 255 }, [AC_LIT_MID] = { 168, 145, 227, 255 },
	[AC_SEL_HI] = { 118, 66, 172, 255 }, [AC_SEL_LO] = { 90, 47, 138, 255 }, [AC_SEL_EDGE] = { 44, 22, 80, 255 },
	[AC_SEL_BORDER] = { 20, 0, 40, 255 }, [AC_SEL_RING] = { 169, 139, 224, 255 },
	[AC_LIT_BORDER] = { 60, 40, 110, 255 }, [AC_LIT_HI] = { 188, 166, 240, 255 }, [AC_LIT_LO] = { 154, 130, 216, 255 },
	[AC_LIT_EDGE] = { 75, 58, 130, 255 },
};
static const struct { const char* id; float hue; } accents[ACCENT_COUNT + 1] = {
	{ "purple", 268 }, { "blue", 215 }, { "teal", 175 }, { "green", 135 }, { "red", 355.5f }, { "orange", 24 }, { "pink", 322 },
	/* RetroDX's, on RetroDS's screens for NFL 2K5 (#128): not one of the player's Colors (config.c's chAccent) */
	{ "retrodx", 85 },
};

static void rgb_to_hsl(SDL_Color c, float* h, float* s, float* l) {
	float r = c.r / 255.f, g = c.g / 255.f, b = c.b / 255.f;
	float mx = SDL_max(r, SDL_max(g, b)), mn = SDL_min(r, SDL_min(g, b)), d = mx - mn;
	*l = (mx + mn) / 2;
	*s = d == 0 ? 0 : d / (1 - SDL_fabsf(2 * *l - 1));
	if (d == 0) *h = 0;
	else if (mx == r) *h = 60 * fmodf((g - b) / d + 6, 6);
	else if (mx == g) *h = 60 * ((b - r) / d + 2);
	else *h = 60 * ((r - g) / d + 4);
}
static SDL_Color hsl_to_rgb(float h, float s, float l, int a) {
	float c = (1 - SDL_fabsf(2 * l - 1)) * s, hp = fmodf(h + 720, 360) / 60, x = c * (1 - SDL_fabsf(fmodf(hp, 2) - 1)), r = 0, g = 0, b = 0;
	if (hp < 1) r = c, g = x; else if (hp < 2) r = x, g = c; else if (hp < 3) g = c, b = x;
	else if (hp < 4) g = x, b = c; else if (hp < 5) r = x, b = c; else r = c, b = x;
	float m = l - c / 2;
	return (SDL_Color) { (Uint8) SDL_clamp((int) ((r + m) * 255 + .5f), 0, 255), (Uint8) SDL_clamp((int) ((g + m) * 255 + .5f), 0, 255),
	                     (Uint8) SDL_clamp((int) ((b + m) * 255 + .5f), 0, 255), (Uint8) a };
}
static float rel_lum(SDL_Color c) {
	float v[3] = { c.r / 255.f, c.g / 255.f, c.b / 255.f };
	for (int i = 0; i < 3; ++i) v[i] = v[i] <= 0.03928f ? v[i] / 12.92f : powf((v[i] + 0.055f) / 1.055f, 2.4f);
	return 0.2126f * v[0] + 0.7152f * v[1] + 0.0722f * v[2];
}
static float contrast(SDL_Color a, SDL_Color b) {
	float la = rel_lum(a), lb = rel_lum(b);
	return (SDL_max(la, lb) + 0.05f) / (SDL_min(la, lb) + 0.05f);
}
/* a colour turned to a hue (shift degrees) with its lightness scaled */
static SDL_Color accent_turn(SDL_Color c, float shift, float lScale) {
	float h, s, l;
	rgb_to_hsl(c, &h, &s, &l);
	return hsl_to_rgb(h + shift, s, SDL_min(1.f, l * lScale), c.a);
}

static void accent_build(void) {
	float shift = accents[accentIdx].hue - accents[0].hue;
	/* the selected key's family: a lightness scale small enough for white text and the highlight to read on its body */
	float f = themeLight ? 0.92f : 1.f;
	SDL_Color hi, hiInk;
	hi = hsl_to_rgb(accents[accentIdx].hue, 0.85f, 0.80f, 255);
	hiInk = hsl_to_rgb(accents[accentIdx].hue, 0.80f, 0.24f, 255);
	SDL_Color white = { 255, 255, 255, 255 };
	for (;;) {
		SDL_Color body = accent_turn(accBase[AC_SEL_LO], shift, f);
		if ((contrast(white, body) >= 6.f && contrast(hi, body) >= 4.8f) || f < 0.4f) break;
		f *= 0.96f;
	}
	for (int i = 0; i < AC_COUNT; ++i) {
		bool sel = i == AC_BTN_SEL || i == AC_SEL_MID || i == AC_SEL_HI || i == AC_SEL_LO || i == AC_SEL_EDGE || i == AC_SEL_BORDER || i == AC_SEL_RING;
		accentSet[i] = !accentIdx && !themeLight ? accBase[i] : accent_turn(accBase[i], shift, sel ? f : 1.f);
	}
	accentSet[AC_HI] = hi;
	accentSet[AC_HI_INK] = hiInk;
	/* the surfaces are neutral whatever the colour: OLED black with a dark
	 * grey header, or white with a light grey one */
	if (themeLight) {
		accentSet[AC_BG] = (SDL_Color) { 255, 255, 255, 255 };
		accentSet[AC_HEADER] = (SDL_Color) { 234, 234, 238, 255 };
		accentSet[AC_ROW] = (SDL_Color) { 242, 242, 245, 255 };
		accentSet[AC_BTN] = (SDL_Color) { 222, 222, 228, 240 };
	} else {
		accentSet[AC_BG] = (SDL_Color) { 0, 0, 0, 255 };
		accentSet[AC_HEADER] = (SDL_Color) { 28, 28, 31, 255 };
		accentSet[AC_ROW] = (SDL_Color) { 18, 18, 20, 255 };
		accentSet[AC_BTN] = (SDL_Color) { 36, 36, 40, 240 };
	}
	/* The colors that are a picked one, not purple turned: RetroDX's green (the owner's pick, Dec 14, 2026, B of
	 * ui-mockups/retrodx-green: "closer to OG and 360"): the logo's paint's own; the
	 * Dreamcast's orange (turned, it was brown; a hair deeper than its band's, 228, 100, 10, so a row's text on it is 3:1) and the PlayStation's blue (5.7:1) (Dec 27, 2026,
	 * #194). Deep, their lit tones deeper still, no pastel, as red's */
	static const struct { const char* id; SDL_Color base; } picked[] = {
		{ "retrodx", { 94, 146, 20, 255 } }, { "orange", { 220, 95, 9, 255 } }, { "blue", { 31, 95, 214, 255 } },
	};
	for (size_t k = 0; k < sizeof(picked) / sizeof(picked[0]); ++k) {
		if (strcmp(accents[accentIdx].id, picked[k].id)) continue;
		SDL_Color base = picked[k].base;
		float h, sat, l;
		rgb_to_hsl(base, &h, &sat, &l);
		if (themeLight) l -= 0.03f, base = hsl_to_rgb(h, sat, l, 255); /* (white on it 3:1 on the light theme's brighter key) */
		accentSet[AC_SEL_MID] = accentSet[AC_BTN_SEL] = base;
		accentSet[AC_SEL_HI] = hsl_to_rgb(h, sat, l + 0.08f, 255);
		accentSet[AC_SEL_LO] = base;
		accentSet[AC_SEL_EDGE] = hsl_to_rgb(h, sat, l * 0.45f, 255);
		accentSet[AC_SEL_BORDER] = hsl_to_rgb(h, sat, l * 0.2f, 255);
		accentSet[AC_SEL_RING] = accentSet[AC_EDGE] = hsl_to_rgb(h, sat, 0.55f, 255);
		accentSet[AC_LIT_MID] = hsl_to_rgb(h, sat, 0.28f, 255);
		accentSet[AC_LIT_HI] = hsl_to_rgb(h, sat, 0.32f, 255);
		accentSet[AC_LIT_LO] = hsl_to_rgb(h, sat, 0.28f, 255);
		accentSet[AC_LIT_BORDER] = hsl_to_rgb(h, sat, 0.08f, 255);
		accentSet[AC_LIT_EDGE] = hsl_to_rgb(h, sat, 0.16f, 255);
	}
	if (!strcmp(accents[accentIdx].id, "red")) {
		/* red is the logo's own (assets/brand/retrods-logo.png, as
		 * tools/logo_transparent.py prints it): what's selected is that red,
		 * a touch lighter at the top, in both themes
		 * (white on it: 4.9:1) */
		static const SDL_Color logoRed = { 224, 13, 29, 255 };
		float h, sat, l;
		rgb_to_hsl(logoRed, &h, &sat, &l);
		accentSet[AC_SEL_MID] = accentSet[AC_BTN_SEL] = logoRed;
		accentSet[AC_SEL_HI] = hsl_to_rgb(h, sat, l + 0.08f, 255); /* (ui_key: the face is the low tone, a little lighter at the top) */
		accentSet[AC_SEL_LO] = logoRed;
		accentSet[AC_SEL_EDGE] = hsl_to_rgb(h, sat, l * 0.45f, 255);
		accentSet[AC_SEL_BORDER] = hsl_to_rgb(h, sat, l * 0.2f, 255);
		/* no pale tints (pale red is pink): the ring, edges and what's lit
		 * (the page tab) in deeper or brighter reds, the highlight gold */
		accentSet[AC_SEL_RING] = accentSet[AC_EDGE] = hsl_to_rgb(h, sat, 0.58f, 255);
		accentSet[AC_LIT_MID] = hsl_to_rgb(h, sat, 0.36f, 255);
		accentSet[AC_LIT_HI] = hsl_to_rgb(h, sat, 0.40f, 255);
		accentSet[AC_LIT_LO] = hsl_to_rgb(h, sat, 0.36f, 255);
		accentSet[AC_LIT_BORDER] = hsl_to_rgb(h, sat, 0.10f, 255);
		accentSet[AC_LIT_EDGE] = hsl_to_rgb(h, sat, 0.20f, 255);
		accentSet[AC_HI] = (SDL_Color) { 240, 200, 96, 255 };
		accentSet[AC_HI_INK] = (SDL_Color) { 122, 82, 0, 255 };
	}
	accentValid = true;
}
void ui_accent(const char* id) {
	int n = 0;
	for (int i = 0; i < ACCENT_COUNT; ++i) if (!strcmp("red", accents[i].id)) n = i; /* the default */
	for (int i = 0; id && i < ACCENT_COUNT + 1; ++i) if (!strcmp(id, accents[i].id)) n = i;
	accentIdx = n;
	accentValid = false;
}
const char* ui_accent_id(void) {
	return accents[accentIdx].id;
}
SDL_Color ui_accent_color(int role) {
	if (!accentValid) accent_build();
	return accentSet[SDL_clamp(role, 0, AC_COUNT - 1)];
}
void ui_theme(int light) {
	themeLight = light != 0;
	accentValid = false;
}
bool ui_theme_light(void) {
	return themeLight;
}
SDL_Color ui_value_color(bool selected) {
	/* the highlight (a pale tint of the colour: light purple on purple),
	 * except red's, which is gold (pale red is pink): there the value is red,
	 * and white on the selected row, red on red not reading
	 * (and white on the Dreamcast's orange too, bright enough for its tint not to read on it) */
	SDL_Color tint = ui_accent_color(AC_HI);
	if (strcmp(accents[accentIdx].id, "red") && !(selected && contrast(tint, ui_accent_color(AC_SEL_MID)) < 3)) return tint;
	if (selected) return (SDL_Color) { 255, 255, 255, 255 };
	return themeLight ? ui_accent_color(AC_SEL_MID) : ui_accent_color(AC_SEL_RING);
}

SDL_Color ui_key_ink(void) {
	return themeLight ? (SDL_Color) { 69, 71, 90, 255 } : (SDL_Color) { 238, 240, 255, 255 };
}
SDL_Color ui_ink_on(SDL_Color bg) {
	return rel_lum(bg) > 0.3f ? (SDL_Color) { 20, 16, 36, 255 } : (SDL_Color) { 255, 255, 255, 255 };
}
SDL_Color ui_key_mid(int state) {
	if (state == KEY_SEL) return ui_accent_color(AC_SEL_MID);
	if (state == KEY_LIT) return ui_accent_color(AC_LIT_MID);
	/* (the glass key's face over the list's background) */
	return themeLight ? (SDL_Color) { 247, 247, 250, 255 } : (SDL_Color) { 14, 14, 19, 255 };
}

/* What was drawn this frame that decides how text on it is coloured, in drawing
 * order: plain keys (ink on them in the light theme) and anything else big
 * enough to be what the text is on (a panel, a selected key): the last one under
 * the text wins, so a panel over the game list isn't "a key" for its text. */
#define KEYS_MAX 240
enum { LAYER_DARK, LAYER_PLAIN, LAYER_SEL };
typedef struct { SDL_Rect r; int kind; } KeyLayer;
static KeyLayer keyRects[2][KEYS_MAX];

static void key_add_kind(int screen, SDL_Rect r, int kind) {
	if (screen < 0 || screen > 1) return;
	if (keyCount[screen] >= KEYS_MAX) return;
	keyRects[screen][keyCount[screen]++] = (KeyLayer) { r, kind };
}
static void key_add(int screen, SDL_Rect r, bool plain) {
	key_add_kind(screen, r, plain ? LAYER_PLAIN : LAYER_DARK);
}
void ui_dark_layer(int screen, SDL_Rect r) {
	key_add_kind(screen, r, LAYER_DARK);
	/* (the theme check: glass over what was drawn before it, #140) */
	AUDIT('d', screen, r, (SDL_Color) { 0, 0, 0, 255 }, 0, 0, NULL);
}
/* a big opaque fill that isn't a key: a panel, the dimming */
static void key_layer(int screen, SDL_Rect r, SDL_Color c) {
	/* (the light theme's surfaces are pale: text on them in ink, as on a key) */
	static const int pale[] = { AC_BG, AC_HEADER, AC_ROW };
	for (int i = 0; i < 3; ++i) {
		SDL_Color p = ui_accent_color(pale[i]);
		if (c.r == p.r && c.g == p.g && c.b == p.b && c.a == p.a) {
			key_add(screen, r, true);
			return;
		}
	}
	if (c.a >= 190 && r.w * r.h > 90000) key_add(screen, r, false);
}

static SDL_Color key_text_color(int screen, int x, int y, SDL_Color c) {
	if (screen < 0 || screen > 1) return c;
	int kind = -1;
	for (int i = keyCount[screen] - 1; i >= 0; --i) {
		SDL_Rect r = keyRects[screen][i].r;
		if (x >= r.x - 2 && x <= r.x + r.w + 2 && y >= r.y && y <= r.y + r.h) {
			kind = keyRects[screen][i].kind;
			break;
		}
	}
	if (kind == LAYER_SEL) {
		/* grey on the selected key (a tile's second line, a dim arrow):
		 * white, in either theme (the owner, Dec 7, 2026: grey on red
		 * didn't read) */
		int hi = SDL_max(c.r, SDL_max(c.g, c.b)), lo = SDL_min(c.r, SDL_min(c.g, c.b)), lum = (c.r + c.g + c.b) / 3;
		if (hi - lo < 48 && lum >= 80 && lum < 225) return (SDL_Color) { 240, 240, 246, c.a };
		return c;
	}
	if (!themeLight) return c;
	bool in = kind == LAYER_PLAIN;
	if (!in) return c;
	int lum = (c.r + c.g + c.b) / 3;
	SDL_Color hiC = ui_accent_color(AC_HI);
	if (c.r == hiC.r && c.g == hiC.g && c.b == hiC.b) return (SDL_Color) { ui_accent_color(AC_HI_INK).r, ui_accent_color(AC_HI_INK).g, ui_accent_color(AC_HI_INK).b, c.a }; /* the highlight */
	if (c.r > 190 && c.g > 140 && c.b < 150 && c.r - c.b > 70) return (SDL_Color) { 122, 82, 0, c.a }; /* gold */
	if (lum >= 170) return (SDL_Color) { 69, 71, 90, c.a };
	if (lum >= 90) return (SDL_Color) { 108, 110, 128, c.a }; /* (the ink itself, at 77, stays) */
	return c;
}

/* ---- keys (buttons) as glass (the owner, Dec 7, 2026: the bevelled keys
 * looked dated): a capsule (or, tall, a card with large round corners) of
 * tinted glass, a soft light along its top, a thin bright rim fading down;
 * the selected one in the accent colour with a soft halo. Each look and
 * size made as a picture once (keyGlass), drawn with ui_image. */

int ui_key_radius(SDL_Rect r, int radius) {
	return r.h <= 140 ? r.h / 2 : SDL_max(radius * 2, r.h / 6);
}

#define KEY_GLASS 96
static struct {
	SDL_Texture* tex[2];
	int w, h, rad, state, light;
	SDL_Color base;
	uint64_t used;
} keyGlass[KEY_GLASS];

/* the selected key's glow: its shape in the accent colour, fading out over
 * g pixels round it; made once per size and colour */
#define KEY_GLOWS 16
static struct {
	SDL_Texture* tex[2];
	int w, h, rad, g;
	SDL_Color c;
	uint64_t used;
} keyGlow[KEY_GLOWS];

static void key_glass_drop(void) {
	for (int i = 0; i < KEY_GLASS; ++i) {
		ui_free_image(keyGlass[i].tex);
		memset(&keyGlass[i], 0, sizeof(keyGlass[i]));
	}
	for (int i = 0; i < KEY_GLOWS; ++i) {
		ui_free_image(keyGlow[i].tex);
		memset(&keyGlow[i], 0, sizeof(keyGlow[i]));
	}
}

/* (straight-alpha "over": colour c at alpha a onto the pixel) */
static void glass_over(Uint8* p, float r, float g, float b, float a) {
	float da = p[3] / 255.f, oa = a + da * (1 - a);
	if (oa <= 0) return;
	p[0] = (Uint8) SDL_clamp((r * a + p[0] * da * (1 - a)) / oa, 0.f, 255.f);
	p[1] = (Uint8) SDL_clamp((g * a + p[1] * da * (1 - a)) / oa, 0.f, 255.f);
	p[2] = (Uint8) SDL_clamp((b * a + p[2] * da * (1 - a)) / oa, 0.f, 255.f);
	p[3] = (Uint8) SDL_clamp(oa * 255.f, 0.f, 255.f);
}

static SDL_Texture* const* key_glass(int w, int h, int rad, int state, SDL_Color base) {
	int light = themeLight;
	int victim = -1;
	for (int i = 0; i < KEY_GLASS; ++i) {
		if ((keyGlass[i].tex[0] || keyGlass[i].tex[1]) && keyGlass[i].w == w && keyGlass[i].h == h && keyGlass[i].rad == rad && keyGlass[i].state == state &&
		    keyGlass[i].light == light && !memcmp(&keyGlass[i].base, &base, sizeof(base))) {
			keyGlass[i].used = ticks + 1;
			return keyGlass[i].tex;
		}
		/* (the least recently drawn goes; never one drawn this frame, which a
		 * recorded view may still draw) */
		if (keyGlass[i].used <= ticks && (victim < 0 || keyGlass[i].used < keyGlass[victim].used)) victim = i;
	}
	if (victim < 0) return NULL;
	ui_free_image(keyGlass[victim].tex);
	SDL_Surface* s = SDL_CreateRGBSurfaceWithFormat(0, w, h, 32, SDL_PIXELFORMAT_RGBA32);
	if (!s) return NULL;
	float rim = state == KEY_PANEL ? 2.0f : state == KEY_PLAIN && !light ? SDL_max(1.5f, h / 40.f) : SDL_max(1.2f, h / 60.f); /* (a panel's thin; a plain key's as the hint pill's) */
	float band = SDL_min(h * 0.5f, 140.f) / h; /* (a panel's light along its top: a band, not half of it) */
	bool sel = state != KEY_PLAIN && state != KEY_PANEL && state != KEY_FLAT;
	for (int y = 0; y < h; ++y) {
		Uint8* row = (Uint8*) s->pixels + (size_t) y * s->pitch;
		float fy = (y + 0.5f) / h;
		float cy = SDL_clamp(y + 0.5f, (float) rad, (float) (h - rad));
		for (int x = 0; x < w; ++x) {
			/* the distance inside the edge (a box with round corners) */
			float cx = SDL_clamp(x + 0.5f, (float) rad, (float) (w - rad));
			float dx = x + 0.5f - cx, dy = y + 0.5f - cy;
			float in = rad - SDL_sqrtf(dx * dx + dy * dy);
			if (dx == 0 && dy == 0) in = SDL_min(SDL_min(x + 0.5f, w - x - 0.5f), SDL_min(y + 0.5f, h - y - 0.5f));
			else if (dx == 0) in = SDL_min(in, SDL_min(x + 0.5f, w - x - 0.5f));
			else if (dy == 0) in = SDL_min(in, SDL_min(y + 0.5f, h - y - 0.5f));
			float cover = SDL_clamp(in + 0.5f, 0.f, 1.f);
			Uint8* p = row + x * 4;
			p[0] = p[1] = p[2] = p[3] = 0;
			if (cover <= 0) continue;
			float edge = SDL_clamp(rim + 0.5f - in, 0.f, 1.f);
			if (state == KEY_FLAT) {
				/* a plain key on a panel: as the hint pill's glass, no rim (as
				 * the panel's rows, which have none) */
				if (light) {
					glass_over(p, 40, 44, 60, 0.07f);
					if (fy < 0.45f) glass_over(p, 255, 255, 255, 0.35f * (1 - fy / 0.45f));
				} else {
					glass_over(p, 255, 255, 255, 0.07f);
					if (fy < 0.55f) glass_over(p, 255, 255, 255, 0.10f * (1 - fy / 0.55f));
				}
			} else if (state == KEY_PANEL) {
				/* a panel as the hint pill: tinted glass with what's behind
				 * showing, a soft light along its top, a thin bright rim */
				/* (solid: the owner chose it over see-through, Dec 7, 2026) */
				if (light) glass_over(p, 250, 250, 253, 1.0f);
				else glass_over(p, 22, 22, 30, 1.0f);
				if (fy < band) glass_over(p, 255, 255, 255, (light ? 0.30f : 0.14f) * (1 - fy / band));
				if (edge > 0) {
					if (light) glass_over(p, 40, 44, 60, (0.14f + 0.10f * fy) * edge);
					else glass_over(p, 255, 255, 255, (0.50f - 0.34f * fy) * edge);
				}
			} else if (sel) {
				glass_over(p, base.r, base.g, base.b, 0.94f);                               /* the accent glass */
				if (fy < 0.5f) glass_over(p, 255, 255, 255, 0.20f * (1 - fy / 0.5f));      /* light along its top */
				if (edge > 0) glass_over(p, 255, 255, 255, (0.55f - 0.35f * fy) * edge);   /* its rim */
			} else if (light) {
				glass_over(p, 255, 255, 255, 0.78f);                                       /* frosted white */
				if (edge > 0) glass_over(p, 40, 44, 60, (0.10f + 0.14f * fy) * edge);      /* a faint edge, darker below */
				if (fy < 0.45f) glass_over(p, 255, 255, 255, 0.35f * (1 - fy / 0.45f));
			} else {
				/* the hint pill's glass (the owner, Dec 7, 2026: the same colour):
				 * a dark tint, a soft light along its top, a thin bright rim */
				glass_over(p, 22, 22, 30, 0.46f);
				if (fy < 0.55f) glass_over(p, 255, 255, 255, 0.16f * (1 - fy / 0.55f));
				if (edge > 0) glass_over(p, 255, 255, 255, (0.50f - 0.34f * fy) * edge);
			}
			p[3] = (Uint8) (p[3] * cover);
		}
	}
	int tw, th;
	if (!textures_from(s, keyGlass[victim].tex, &tw, &th, true)) return NULL;
	keyGlass[victim].w = w, keyGlass[victim].h = h, keyGlass[victim].rad = rad, keyGlass[victim].state = state;
	keyGlass[victim].light = light, keyGlass[victim].base = base, keyGlass[victim].used = ticks + 1;
	return keyGlass[victim].tex;
}

static SDL_Texture* const* key_glow(int w, int h, int rad, int g, SDL_Color c) {
	int victim = -1;
	for (int i = 0; i < KEY_GLOWS; ++i) {
		if ((keyGlow[i].tex[0] || keyGlow[i].tex[1]) && keyGlow[i].w == w && keyGlow[i].h == h && keyGlow[i].rad == rad && keyGlow[i].g == g &&
		    !memcmp(&keyGlow[i].c, &c, sizeof(c))) {
			keyGlow[i].used = ticks + 1;
			return keyGlow[i].tex;
		}
		if (keyGlow[i].used <= ticks && (victim < 0 || keyGlow[i].used < keyGlow[victim].used)) victim = i;
	}
	if (victim < 0) return NULL;
	ui_free_image(keyGlow[victim].tex);
	int W = w + g * 2, H = h + g * 2;
	SDL_Surface* s = SDL_CreateRGBSurfaceWithFormat(0, W, H, 32, SDL_PIXELFORMAT_RGBA32);
	if (!s) return NULL;
	for (int y = 0; y < H; ++y) {
		Uint8* row = (Uint8*) s->pixels + (size_t) y * s->pitch;
		float cy = SDL_clamp(y + 0.5f - g, (float) rad, (float) (h - rad));
		for (int x = 0; x < W; ++x) {
			float cx = SDL_clamp(x + 0.5f - g, (float) rad, (float) (w - rad));
			float dx = x + 0.5f - g - cx, dy = y + 0.5f - g - cy;
			float out = SDL_sqrtf(dx * dx + dy * dy) - rad; /* (outside the key's shape) */
			float t = SDL_clamp(1 - out / g, 0.f, 1.f);
			Uint8* p = row + x * 4;
			p[0] = c.r, p[1] = c.g, p[2] = c.b;
			p[3] = (Uint8) (255 * t * t * t * 0.85f);
		}
	}
	int tw, th;
	if (!textures_from(s, keyGlow[victim].tex, &tw, &th, true)) return NULL;
	keyGlow[victim].w = w, keyGlow[victim].h = h, keyGlow[victim].rad = rad, keyGlow[victim].g = g;
	keyGlow[victim].c = c, keyGlow[victim].used = ticks + 1;
	return keyGlow[victim].tex;
}

/* the panels drawn this frame, per screen: a plain key on one is KEY_FLAT */
#define PANELS_MAX 8
static SDL_Rect panelRects[2][PANELS_MAX];
static int nPanelRects[2];
static uint64_t panelTick;

static bool on_panel(int screen, SDL_Rect r) {
	if (panelTick != ticks) return false;
	int s = screen & 1;
	for (int i = 0; i < nPanelRects[s]; ++i) {
		SDL_Rect p = panelRects[s][i];
		if (r.x >= p.x && r.y >= p.y && r.x + r.w <= p.x + p.w && r.y + r.h <= p.y + p.h) return true;
	}
	return false;
}

void ui_panel(int screen, SDL_Rect r, int radius) {
	if (r.w <= 0 || r.h <= 0) return;
	if (panelTick != ticks) nPanelRects[0] = nPanelRects[1] = 0, panelTick = ticks;
	if (nPanelRects[screen & 1] < PANELS_MAX) panelRects[screen & 1][nPanelRects[screen & 1]++] = r;
	inKey = true;
	/* (rounder than asked: the owner, Dec 7, 2026, once the glass showed it) */
	int rad = SDL_min(radius * 5 / 2, SDL_min(r.w, r.h) / 2);
	SDL_Color base = ui_accent_color(AC_HEADER);
	AUDIT('p', screen, r, base, KEY_PANEL, 0, NULL);
	/* a soft shadow under it */
	int g = SDL_clamp(r.h / 24, 8, 28);
	SDL_Texture* const* sh = key_glow(r.w, r.h, rad, g, (SDL_Color) { 0, 0, 0, 255 });
	SDL_Rect sr = { r.x - g, r.y - g + g / 3, r.w + g * 2, r.h + g * 2 };
	if (sh) ui_image_alpha(screen, sh, sr.w, sr.h, "stretch", &sr, themeLight ? 70 : 160);
	SDL_Texture* const* t = key_glass(r.w, r.h, rad, KEY_PANEL, base);
	if (t) ui_image(screen, t, r.w, r.h, "stretch", &r);
	else ui_fill_round(screen, r, base, rad);
	inKey = false;
	key_add(screen, r, true); /* (text on it as on the panel it was: ink in the light theme) */
}

void ui_group(int screen, SDL_Rect r, int radius) {
	if (r.w <= 0 || r.h <= 0) return;
	inKey = true;
	int rad = SDL_min(radius, SDL_min(r.w, r.h) / 2);
	SDL_Color base = { 58, 59, 70, 255 };
	AUDIT('g', screen, r, ui_key_mid(KEY_PLAIN), KEY_PLAIN, 0, NULL);
	SDL_Texture* const* t = key_glass(r.w, r.h, rad, KEY_PLAIN, base);
	if (t) ui_image(screen, t, r.w, r.h, "stretch", &r);
	else ui_fill_round(screen, r, base, rad);
	inKey = false;
	key_add(screen, r, true); /* (text on it as on a plain key: ink in the light theme) */
}

void ui_group_line(int screen, int x, int y, int w) {
	ui_fill(screen, (SDL_Rect) { x, y, w, SDL_max(1, (int) (ui_px(screen) / 3)) },
	        themeLight ? (SDL_Color) { 40, 44, 60, 30 } : (SDL_Color) { 255, 255, 255, 22 });
}

void ui_group_vline(int screen, int x, int y, int h) {
	ui_fill(screen, (SDL_Rect) { x, y, SDL_max(1, (int) (ui_px(screen) / 3)), h },
	        themeLight ? (SDL_Color) { 40, 44, 60, 30 } : (SDL_Color) { 255, 255, 255, 22 });
}

void ui_key(int screen, SDL_Rect r, int radius, int state) {
	if (r.w <= 0 || r.h <= 0) return;
	AUDIT('k', screen, r, state == KEY_WARN ? UI_WARN : ui_key_mid(state), state, 0, NULL);
	inKey = true;
	int rad = SDL_min(ui_key_radius(r, radius), SDL_min(r.w, r.h) / 2);
	SDL_Color base;
	int layer = state == KEY_SEL ? LAYER_SEL : state == KEY_PLAIN || state == KEY_FLAT ? LAYER_PLAIN : LAYER_DARK;
	if (state == KEY_SEL || state == KEY_WARN) {
		/* a soft glow round the selected one, slowly breathing (amber: asking first) */
		int g = SDL_clamp(r.h / 4, 8, 40);
		SDL_Texture* const* gt = key_glow(r.w, r.h, rad, g, state == KEY_WARN ? UI_WARN : ui_accent_color(AC_SEL_RING));
		float t = (float) (ui_clock_ms() % 2400) / 2400.f;
		float pulse = 0.55f + 0.45f * (0.5f + 0.5f * sinf(t * 6.2831853f));
		SDL_Rect gr = { r.x - g, r.y - g, r.w + g * 2, r.h + g * 2 };
		if (gt) ui_image_alpha(screen, gt, gr.w, gr.h, "stretch", &gr, (Uint8) (255 * pulse));
		base = state == KEY_WARN ? UI_WARN : ui_accent_color(AC_SEL_MID);
		state = KEY_SEL; /* (the same glass, in amber) */
	} else if (state == KEY_LIT) {
		base = ui_accent_color(AC_LIT_MID);
	} else {
		base = (SDL_Color) { 58, 59, 70, 255 };
		if (on_panel(screen, r)) state = KEY_FLAT;
	}
	SDL_Texture* const* t = key_glass(r.w, r.h, rad, state, base);
	if (t) ui_image(screen, t, r.w, r.h, "stretch", &r);
	else ui_fill_round(screen, r, base, rad);
	inKey = false;
	key_add_kind(screen, r, layer);
}

/* ---------------------------------------------------------- text in Barlow
 * Rasterized by textfont.c, kept as white textures (tinted when drawn), per
 * view; the least recently drawn are dropped when the cache is full. */
typedef struct {
	char* text;
	int view, font, cap;
	SDL_Texture* tex; /* NULL: nothing to draw (empty, or rendering failed) */
	int w, h, baseline, left;
	uint64_t used;
} TextEntry;
#define TEXT_CACHE 192
static TextEntry textCache[TEXT_CACHE];

static void text_cache_drop(void) {
	for (int i = 0; i < TEXT_CACHE; ++i) {
		if (textCache[i].tex) SDL_DestroyTexture(textCache[i].tex);
		free(textCache[i].text);
		memset(&textCache[i], 0, sizeof(textCache[i]));
	}
}
static uint64_t textUse;

static TextEntry* text_entry(int view, int font, int cap, const char* text) {
	TextEntry* slot = NULL;
	for (int i = 0; i < TEXT_CACHE; ++i) {
		TextEntry* e = &textCache[i];
		if (e->text && e->view == view && e->font == font && e->cap == cap && !strcmp(e->text, text)) {
			e->used = ++textUse;
			return e;
		}
		if (!slot || !e->text || (slot->text && e->used < slot->used)) slot = e;
	}
	if (slot->text) {
		if (slot->tex) SDL_DestroyTexture(slot->tex);
		free(slot->text);
	}
	memset(slot, 0, sizeof(*slot));
	slot->text = strdup(text);
	slot->view = view, slot->font = font, slot->cap = cap;
	slot->used = ++textUse;
	TfBitmap b;
	if (slot->text && tf_render(font, cap, text, &b)) {
		SDL_Surface* surf = SDL_CreateRGBSurfaceWithFormat(0, b.w, b.h, 32, SDL_PIXELFORMAT_ARGB8888);
		if (surf) {
			for (int y = 0; y < b.h; ++y) {
				Uint32* row = (Uint32*) ((Uint8*) surf->pixels + y * surf->pitch);
				for (int x = 0; x < b.w; ++x) row[x] = ((Uint32) b.alpha[y * b.w + x] << 24) | 0xFFFFFFu;
			}
			slot->tex = SDL_CreateTextureFromSurface(views[view].ren, surf);
			SDL_FreeSurface(surf);
			if (slot->tex) SDL_SetTextureBlendMode(slot->tex, SDL_BLENDMODE_BLEND);
			slot->w = b.w, slot->h = b.h, slot->baseline = b.baseline, slot->left = b.left;
		}
		tf_free(&b);
	}
	return slot;
}

/* Text widths, remembered: measuring Barlow text (kerning for every pair of
 * letters) costs real time on the handhelds' small cores, and the same
 * strings are measured every frame (centred labels, wrapped text, the
 * achievement popups fitting their lines). Direct-mapped by hash. */
#define WIDTH_CACHE 1024
static struct {
	uint64_t hash;
	char* text;
	int font, cap, w;
} widthCache[WIDTH_CACHE];

static int text_width(int font, int capPx, const char* text) {
	uint64_t h = 1469598103934665603ull ^ (uint64_t) (font * 131 + capPx);
	for (const unsigned char* p = (const unsigned char*) text; *p; ++p) h = (h ^ *p) * 1099511628211ull;
	unsigned slot = (unsigned) (h ^ (h >> 32)) % WIDTH_CACHE;
	if (widthCache[slot].text && widthCache[slot].hash == h && widthCache[slot].font == font &&
	    widthCache[slot].cap == capPx && !strcmp(widthCache[slot].text, text)) {
		return widthCache[slot].w;
	}
	int w = tf_width(font, capPx, text);
	char* copy = strdup(text);
	if (copy) {
		free(widthCache[slot].text);
		widthCache[slot].hash = h, widthCache[slot].text = copy;
		widthCache[slot].font = font, widthCache[slot].cap = capPx, widthCache[slot].w = w;
	}
	return w;
}

int ui_font_width(int font, int capPx, const char* text) {
	return text_width(font, capPx, tr(text));
}

/* Text as it is: ui_font_text (what the interface says: translated) and
 * ui_title_block (a game's title: the player's own) both end here. */
static void font_text_raw(int screen, int font, int x, int cy, int capPx, const char* text, SDL_Color c, int align) {
	if (!text || !text[0] || capPx <= 0) return;
#ifdef __ANDROID__
	/* (played back: its colour was worked out as it was recorded; the fills played back before it
	 * add their layers again, after the keys', and the light theme's ink went onto selected keys) */
	if (!replaying)
#endif
		c = key_text_color(screen, x, cy, c);
#ifndef __ANDROID__
	if (audit_on()) {
		int w = text_width(font, capPx, text);
		int left = align < 0 ? x : align > 0 ? x - w : x - w / 2;
		AUDIT('l', screen, ((SDL_Rect) { left, cy - capPx / 2, w, capPx }), c, font, capPx, text);
	}
#endif
	RECORD(screen, OP_LABEL) {
		o->a = x, o->b = cy, o->c = capPx, o->d = font | ((align + 1) << 4), o->col = c;
		snprintf(o->text, sizeof(o->text), "%s", text);
		return;
	}
	Screen* s = &screens[screen];
	TextEntry* e = text_entry(s->view, font, capPx, text);
	if (!e->tex) return;
	int w = align < 0 ? 0 : text_width(font, capPx, text);
	int left = align < 0 ? x : align > 0 ? x - w : x - w / 2;
	/* capitals centred on cy */
	SDL_Rect dst = { s->rect.x + left - e->left, s->rect.y + cy + capPx / 2 - e->baseline, e->w, e->h };
	SDL_SetTextureColorMod(e->tex, c.r, c.g, c.b);
	SDL_SetTextureAlphaMod(e->tex, c.a);
	SDL_RenderCopy(views[s->view].ren, e->tex, NULL, &dst);
}

void ui_font_text(int screen, int font, int x, int cy, int capPx, const char* text, SDL_Color c, int align) {
	font_text_raw(screen, font, x, cy, capPx, tr(text), c, align);
}

/* The language changed (i18n_set): the pictures and widths of the old text are
 * dropped, and the fonts the new language's script needs are the fallbacks. */
void ui_language_changed(void) {
	text_cache_drop();
	for (int i = 0; i < WIDTH_CACHE; ++i) {
		free(widthCache[i].text);
		memset(&widthCache[i], 0, sizeof(widthCache[i]));
	}
	tf_fallback_for_script(i18n_script());
}

void ui_title_block(int screen, SDL_Rect area, const char* text, int capMax, SDL_Color c) {
	if (!text || !text[0] || area.w <= 0 || area.h <= 0) return;
	/* one line if it fits at a good size, else the break that leaves the
	 * longer line shortest ("Tactics Ogre: / The Knight of Lodis") */
	char one[256], two[2][256];
	snprintf(one, sizeof(one), "%s", text);
	int best = -1, bestW = 0;
	for (int i = 1; one[i]; ++i) {
		if (one[i] != ' ') continue;
		snprintf(two[0], sizeof(two[0]), "%.*s", i, one);
		int w = SDL_max(text_width(TF_BOLD, 100, two[0]), text_width(TF_BOLD, 100, one + i + 1));
		if (best < 0 || w < bestW) best = i, bestW = w;
	}
	/* a subtitle after a colon goes on its own line */
	const char* colon = strstr(one, ": ");
	if (colon) {
		best = (int) (colon - one) + 1;
		snprintf(two[0], sizeof(two[0]), "%.*s", best, one);
		bestW = SDL_max(text_width(TF_BOLD, 100, two[0]), text_width(TF_BOLD, 100, one + best + 1));
	}
	int oneW = text_width(TF_BOLD, 100, one);
	/* capitals at most capMax, a line's width at most the area's; two lines
	 * need 3.2 capitals of height */
	int capOne = SDL_min(capMax, SDL_min(area.w * 100 / SDL_max(1, oneW), area.h * 10 / 18));
	int capTwo = best < 0 ? 0 : SDL_min(capMax, SDL_min(area.w * 100 / SDL_max(1, bestW), area.h * 10 / 32));
	int cx = area.x + area.w / 2, cy = area.y + area.h / 2;
	if (capOne >= capTwo * 9 / 10 || best < 0) {
		font_text_raw(screen, TF_BOLD, cx, cy, capOne, one, c, 0);
		return;
	}
	snprintf(two[0], sizeof(two[0]), "%.*s", best, one);
	snprintf(two[1], sizeof(two[1]), "%s", one + best + 1);
	int gap = capTwo * 8 / 10;
	font_text_raw(screen, TF_BOLD, cx, cy - (capTwo + gap) / 2, capTwo, two[0], c, 0);
	font_text_raw(screen, TF_BOLD, cx, cy + (capTwo + gap) / 2, capTwo, two[1], c, 0);
}

int ui_label_width(int screen, int capPx, const char* text) {
	(void) screen;
	return text_width(TF_BOLD, capPx, tr(text));
}

void ui_label(int screen, int cx, int cy, int capPx, const char* text, SDL_Color c) {
	ui_font_text(screen, TF_BOLD, cx, cy, capPx, text, c, 0);
}

int ui_font_wrap(int screen, int font, int x, int y, int width, int capPx, const char* text, SDL_Color c) {
	return ui_font_wrap_around(screen, font, x, y, width, capPx, text, c, INT_MAX, width);
}

/* Line breaking: a Latin word is one piece, a Chinese character (with the closing punctuation that
 * may not start a line after it, and an opening mark with the character it opens) is one piece. */
static int utf8_cp(const char* p, int* len) {
	unsigned char c = (unsigned char) p[0];
	int n = c < 0x80 ? 1 : c < 0xE0 ? 2 : c < 0xF0 ? 3 : 4, cp = n == 1 ? c : c & (0xFF >> (n + 1));
	for (int i = 1; i < n; ++i) {
		if (!p[i]) { n = i; break; }
		cp = cp << 6 | (p[i] & 0x3F);
	}
	*len = n;
	return cp;
}
static bool cp_cjk(int cp) { return (cp >= 0x2E80 && cp <= 0xA4CF) || (cp >= 0xF900 && cp <= 0xFAFF) || (cp >= 0xFE30 && cp <= 0xFE4F) || (cp >= 0xFF00 && cp <= 0xFFEF); }
static bool cp_no_start(int cp) { /* closing and sentence punctuation, which stays with the character before */
	switch (cp) {
		case 0x3001: case 0x3002: case 0xFF0C: case 0xFF0E: case 0xFF1A: case 0xFF1B: case 0xFF1F: case 0xFF01: case 0xFF09:
		case 0x3009: case 0x300B: case 0x300D: case 0x300F: case 0x3011: case 0x2026: case 0x2014: case 0xFF05: case 0x30FC:
		case 0x201D: case 0x2019: case 0x00B7: case 0x203A:
		/* Japanese: the long-vowel mark, the middle dot and the small kana stay with the kana before them */
		case 0x30FB: case 0x3041: case 0x3043: case 0x3045: case 0x3047: case 0x3049: case 0x3063: case 0x3083: case 0x3085:
		case 0x3087: case 0x308E: case 0x30A1: case 0x30A3: case 0x30A5: case 0x30A7: case 0x30A9: case 0x30C3: case 0x30E3:
		case 0x30E5: case 0x30E7: case 0x30EE: case 0x301C:
			return true;
	}
	return false;
}
static bool cp_no_end(int cp) { /* opening marks, which stay with the character after */
	return cp == 0xFF08 || cp == 0x3008 || cp == 0x300A || cp == 0x300C || cp == 0x300E || cp == 0x3010 || cp == 0x201C || cp == 0x2018;
}
static int piece_end(const char* p, int n) {
	int len, cp = utf8_cp(p + n, &len);
	int e = n;
	if (cp_cjk(cp) || cp_no_end(cp)) {
		e = n + len;
		while (p[e]) { /* closing marks join; an opening mark needs the next character too */
			int l2, c2 = utf8_cp(p + e, &l2);
			if (cp_no_start(c2)) e += l2;
			else if (cp_no_end(cp) && cp_cjk(c2) && e == n + len) { e += l2; cp = 0; }
			else break;
		}
		return e;
	}
	while (p[e] && p[e] != ' ') {
		int l2, c2 = utf8_cp(p + e, &l2);
		if (e > n && cp_cjk(c2) && !cp_no_start(c2)) break; /* a Latin word ends where Chinese starts */
		e += l2;
	}
	return e;
}

static int wrap_impl(int screen, int font, int x, int y, int width, int capPx, const char* text, SDL_Color c, int narrowY, int narrowW, bool draw) {
	int lineH = capPx * 2, fullW = width;
	char line[512];
	const char* p = tr(text); /* (the lines below are drawn as they are) */
	while (*p) {
		/* a line whose box reaches the one on the right is narrower */
		width = y + lineH > narrowY ? narrowW : fullW;
		/* as many words as fit */
		int n = 0, fit = 0;
		while (p[n]) {
			int e = piece_end(p, n);
			if (e >= (int) sizeof(line)) break;
			memcpy(line, p, e);
			line[e] = 0;
			if (fit && text_width(font, capPx, line) > width) break;
			fit = e;
			n = e;
			while (p[n] == ' ') ++n;
		}
		if (!fit) fit = n ? n : (int) strlen(p);
		snprintf(line, sizeof(line), "%.*s", fit, p);
		if (draw) font_text_raw(screen, font, x, y + capPx / 2, capPx, line, c, -1);
		y += lineH;
		p += fit;
		while (*p == ' ') ++p;
	}
	return y;
}
int ui_font_wrap_around(int screen, int font, int x, int y, int width, int capPx, const char* text, SDL_Color c, int narrowY, int narrowW) {
	return wrap_impl(screen, font, x, y, width, capPx, text, c, narrowY, narrowW, true);
}
int ui_font_wrap_height(int font, int width, int capPx, const char* text) {
	return wrap_impl(0, font, 0, 0, width, capPx, text, (SDL_Color) { 0, 0, 0, 0 }, 0, width, false);
}
