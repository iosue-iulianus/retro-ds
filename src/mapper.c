#include "mapper.h"
#include "i18n.h"
#include "page.h"

#include "ui.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#ifdef __ANDROID__
#include <sys/system_properties.h>
#endif

/* What RetroDS asks for, in order. stick: an analog stick direction (only
 * an axis will do); otherwise a button, a hat direction or half an axis. */
typedef struct {
	const char* key; /* SDL's name for it in a mapping */
	const char* title;
	const char* hint;
	bool stick;
} Step;

static const Step steps[] = {
	{ "dpup", N_("Up"), N_("on the D-pad"), false },
	{ "dpdown", N_("Down"), N_("on the D-pad"), false },
	{ "dpleft", N_("Left"), N_("on the D-pad"), false },
	{ "dpright", N_("Right"), N_("on the D-pad"), false },
	{ "b", "A", N_("the right face button"), false },
	{ "a", "B", N_("the bottom face button"), false },
	{ "x", "X", N_("the top face button"), false },
	{ "y", "Y", N_("the left face button"), false },
	{ "leftshoulder", "L", N_("the left shoulder button"), false },
	{ "rightshoulder", "R", N_("the right shoulder button"), false },
	{ "lefttrigger", "L2", N_("the second left shoulder button"), false },
	{ "righttrigger", "R2", N_("the second right shoulder button"), false },
	{ "back", "Select", "", false },
	{ "start", "Start", "", false },
#ifndef __ANDROID__ /* (Android keeps its Home button: it goes to Android's home screen, never to RetroDS; the owner, Dec 18, 2026) */
	{ "guide", N_("Home"), N_("the button that opens RetroDS's menu (Home, Menu or Function)"), false },
#endif
	{ "leftstick", "L3", N_("press the left stick in"), false },
	{ "lefty", N_("Left stick: up"), N_("push the left stick up"), true },
	{ "leftx", N_("Left stick: left"), N_("push the left stick left"), true },
};
#define N_STEPS ((int) (sizeof(steps) / sizeof(*steps)))

#define MAX_AXES 16

static SDL_Joystick* joy_of(SDL_JoystickID id) {
	return id >= 0 ? SDL_JoystickFromInstanceID(id) : NULL;
}

/* Every open joystick's axes at rest (taken when the mapper starts). */
static struct {
	SDL_JoystickID id;
	Sint16 axes[MAX_AXES];
} rest[8];
static int nRest;

static void take_rest(void) {
	nRest = 0;
	for (int i = 0; i < SDL_NumJoysticks() && nRest < 8; ++i) {
		SDL_JoystickID id = SDL_JoystickGetDeviceInstanceID(i);
		SDL_Joystick* j = joy_of(id);
		if (!j) continue;
		rest[nRest].id = id;
		for (int a = 0; a < MAX_AXES; ++a) rest[nRest].axes[a] = a < SDL_JoystickNumAxes(j) ? SDL_JoystickGetAxis(j, a) : 0;
		++nRest;
	}
}

static int rest_axis(SDL_JoystickID id, int axis) {
	for (int i = 0; i < nRest; ++i) {
		if (rest[i].id == id && axis < MAX_AXES) return rest[i].axes[axis];
	}
	return 0;
}

/* Nothing held: no button, hat or axis away from rest, on any controller. */
static bool all_released(void) {
	for (int i = 0; i < SDL_NumJoysticks(); ++i) {
		SDL_JoystickID id = SDL_JoystickGetDeviceInstanceID(i);
		SDL_Joystick* j = joy_of(id);
		if (!j) continue;
		for (int b = 0; b < SDL_JoystickNumButtons(j); ++b) {
			if (SDL_JoystickGetButton(j, b)) return false;
		}
		for (int h = 0; h < SDL_JoystickNumHats(j); ++h) {
			if (SDL_JoystickGetHat(j, h) != SDL_HAT_CENTERED) return false;
		}
		for (int a = 0; a < SDL_JoystickNumAxes(j) && a < MAX_AXES; ++a) {
			if (abs(SDL_JoystickGetAxis(j, a) - rest_axis(id, a)) > 12000) return false;
		}
	}
	return true;
}

/* The binding for a raw input, as a mapping writes it ("" if it isn't one
 * for this step). */
static void binding(const Step* st, const RawInput* r, char* out, size_t n) {
	out[0] = 0;
	if (r->kind == 'a') {
		int base = rest_axis(r->which, r->index);
		if (abs(r->value - base) < 20000) return;
		if (st->stick) {
			snprintf(out, n, "a%d%s", r->index, r->value < base ? "" : "~"); /* left / up is the axis's low end */
		} else if (base < -16000 || base > 16000) {
			snprintf(out, n, "a%d%s", r->index, r->value > base ? "" : "~"); /* a trigger, resting at one end */
		} else {
			snprintf(out, n, "%ca%d", r->value > 0 ? '+' : '-', r->index);
		}
	} else if (st->stick) {
		return;
	} else if (r->kind == 'b') {
		snprintf(out, n, "b%d", r->index);
	} else if (r->kind == 'h') {
		int v = r->value;
		if (v == SDL_HAT_UP || v == SDL_HAT_DOWN || v == SDL_HAT_LEFT || v == SDL_HAT_RIGHT) snprintf(out, n, "h%d.%d", r->index, v);
	}
}

static void read_line(const char* path, const char* key, char* out, size_t n) {
	out[0] = 0;
	FILE* f = fopen(path, "r");
	if (!f) return;
	char line[512];
	size_t kl = strlen(key);
	while (fgets(line, sizeof(line), f)) {
		if (!strncmp(line, key, kl)) {
			char* v = line + kl;
			v[strcspn(v, "\r\n")] = 0;
			if (*v == '"') {
				++v;
				v[strcspn(v, "\"")] = 0;
			}
			snprintf(out, n, "%s", v);
			break;
		}
	}
	fclose(f);
}

/* The device and system, for the mapping's comment. */
static void describe_device(char* out, size_t n) {
	char model[128] = "", os[128] = "";
#if defined(__linux__) && !defined(__ANDROID__)
	FILE* f = fopen("/proc/device-tree/model", "r");
	if (!f) f = fopen("/sys/devices/virtual/dmi/id/product_name", "r");
	if (f) {
		size_t k = fread(model, 1, sizeof(model) - 1, f);
		model[k] = 0;
		model[strcspn(model, "\r\n")] = 0;
		fclose(f);
	}
	read_line("/etc/os-release", "PRETTY_NAME=", os, sizeof(os));
#elif defined(__ANDROID__)
	char maker[PROP_VALUE_MAX] = "", name[PROP_VALUE_MAX] = "", rel[PROP_VALUE_MAX] = "", build[PROP_VALUE_MAX] = "";
	__system_property_get("ro.product.manufacturer", maker);
	__system_property_get("ro.product.model", name);
	__system_property_get("ro.build.version.release", rel);
	__system_property_get("ro.build.display.id", build);
	snprintf(model, sizeof(model), "%s%s%s", maker, maker[0] ? " " : "", name);
	snprintf(os, sizeof(os), "Android %s (%s)", rel, build);
#endif
	snprintf(out, n, "%s, %s", model[0] ? model : "unknown device", os[0] ? os : SDL_GetPlatform());
}

/* Replaces the mapping for guid in the file (and the comment above it). */
static bool save_mapping(const char* path, const char* guid, const char* comment, const char* line) {
	char* old = NULL;
	size_t len = 0;
	FILE* f = fopen(path, "r");
	if (f) {
		fseek(f, 0, SEEK_END);
		long sz = ftell(f);
		fseek(f, 0, SEEK_SET);
		if (sz > 0 && sz < 1 << 20) {
			old = calloc(1, sz + 1);
			if (old) len = fread(old, 1, sz, f);
		}
		fclose(f);
	}
	char tmp[700];
	snprintf(tmp, sizeof(tmp), "%s.tmp", path);
	f = fopen(tmp, "w");
	if (!f) {
		free(old);
		return false;
	}
	char pending[512] = ""; /* a comment line, written unless the mapping under it is replaced */
	for (char* p = old; p && p < old + len && *p;) {
		char* e = strchr(p, '\n');
		size_t ll = e ? (size_t) (e - p) : strlen(p);
		char l[512];
		snprintf(l, sizeof(l), "%.*s", (int) (ll < sizeof(l) - 1 ? ll : sizeof(l) - 1), p);
		p += ll + (e ? 1 : 0);
		if (l[0] == '#') {
			if (pending[0]) fprintf(f, "%s\n", pending);
			snprintf(pending, sizeof(pending), "%s", l);
			continue;
		}
		if (!strncmp(l, guid, strlen(guid)) && l[strlen(guid)] == ',') {
			pending[0] = 0; /* this one's comment goes with it */
			continue;
		}
		if (pending[0]) fprintf(f, "%s\n", pending), pending[0] = 0;
		if (l[0]) fprintf(f, "%s\n", l);
	}
	if (pending[0]) fprintf(f, "%s\n", pending);
	fprintf(f, "# %s\n%s\n", comment, line);
	free(old);
	bool ok = fclose(f) == 0;
	return ok && rename(tmp, path) == 0;
}

/* --------------------------------------------------------------- the page */

/* Settings' design (#157, page.h; the owner's picks, Dec 18, 2026): every button as
 * Settings' rows with what it's mapped to, any one remapped alone (the rest kept), and
 * at the top Map all buttons, which asks for each in turn, one a page, as RetroArch's
 * Set All Controls does. The mapping is the controller's: the one last pressed. */
#define C_GOLD ui_accent_color(AC_HI)

enum { M_LIST, M_ONE, M_ALL, M_DONE, M_NOPAD };
#define R_ALL 0               /* the rows: Map all buttons, then each button (step + 1) */
#define N_ROWS (N_STEPS + 1)
#define R_BACK N_ROWS         /* (sel: Back, under them) */

typedef struct {
	int mode;
	int sel, top;            /* the list's row chosen, the first shown */
	int step;                /* the button asked for (M_ONE, M_ALL) */
	const char* note;        /* under the prompt, or beside Back */
	char noteBuf[400];
	bool amber;              /* the note says what just happened */
	int secondsLeft;         /* no touchscreen: the wait's countdown, or -1 */
	char bind[N_STEPS][16];  /* what each button is mapped to ("" none) */
	char before[N_STEPS][16];/* as they were when Map all buttons began (Back puts them back) */
	char extra[600];         /* the mapping's other parts (the right stick...), kept as they are */
	char guid[64], name[128];
	SDL_JoystickID joy;
	bool test;
	char doneText[480];
	bool saved;
} View_;

/* a mapping's binding as players read it: "Button 3", "D-pad up", "Axis 2" */
static void binding_name(const char* b, char* out, size_t n) {
	if (b[0] == 'b') snprintf(out, n, tr("Button %d"), atoi(b + 1));
	else if (b[0] == 'h') {
		int v = atoi(strchr(b, '.') ? strchr(b, '.') + 1 : "0");
		snprintf(out, n, "%s", tr(v == SDL_HAT_UP ? N_("D-pad up") : v == SDL_HAT_DOWN ? N_("D-pad down") : v == SDL_HAT_LEFT ? N_("D-pad left") : N_("D-pad right")));
	} else {
		const char* a = strchr(b, 'a');
		snprintf(out, n, tr("Axis %d"), a ? atoi(a + 1) : 0);
	}
}

/* the controller to map, and what SDL maps it to now (its own mapping, or one built in) */
static void take_controller(View_* v, SDL_JoystickID id) {
	v->joy = id;
	memset(v->bind, 0, sizeof(v->bind));
	v->extra[0] = 0;
	SDL_Joystick* j = joy_of(id);
	if (!j) {
		snprintf(v->guid, sizeof(v->guid), "test");
		snprintf(v->name, sizeof(v->name), "Test controller");
		return;
	}
	SDL_JoystickGetGUIDString(SDL_JoystickGetGUID(j), v->guid, sizeof(v->guid));
	snprintf(v->name, sizeof(v->name), "%s", SDL_JoystickName(j) ? SDL_JoystickName(j) : "Controller");
	for (char* c = v->name; *c; ++c) {
		if (*c == ',') *c = ' ';
	}
	char* m = SDL_GameControllerMappingForGUID(SDL_JoystickGetGUID(j));
	if (!m) return;
	/* "guid,name,a:b0,b:b1,...": each step's part, the rest kept (not the platform: written again) */
	int field = 0;
	for (char* p = strtok(m, ","); p; p = strtok(NULL, ","), ++field) {
		if (field < 2) continue;
		char* colon = strchr(p, ':');
		if (!colon) continue;
		*colon = 0;
		bool mine = false;
		for (int i = 0; i < N_STEPS; ++i) {
			if (!strcmp(p, steps[i].key)) snprintf(v->bind[i], sizeof(v->bind[i]), "%s", colon + 1), mine = true;
		}
		size_t l = strlen(v->extra);
		if (!mine && strcmp(p, "platform") && l + strlen(p) + strlen(colon + 1) + 3 < sizeof(v->extra))
			snprintf(v->extra + l, sizeof(v->extra) - l, "%s:%s,", p, colon + 1);
	}
	SDL_free(m);
	fprintf(stderr, "button mapper: %s (%s)\n", v->name, v->guid);
}

/* the mapping as it is now: used, and kept in controllers.txt; false if it couldn't be written */
static bool keep(View_* v, int* set) {
	int n = 0;
	for (int i = 0; i < N_STEPS; ++i) n += v->bind[i][0] != 0;
	*set = n;
	char line[1400];
	int len = snprintf(line, sizeof(line), "%s,%s,", v->guid, v->name);
	for (int i = 0; i < N_STEPS && len < (int) sizeof(line); ++i) {
		if (v->bind[i][0]) len += snprintf(line + len, sizeof(line) - len, "%s:%s,", steps[i].key, v->bind[i]);
	}
	if (len < (int) sizeof(line)) len += snprintf(line + len, sizeof(line) - len, "%s", v->extra);
	if (len < (int) sizeof(line)) snprintf(line + len, sizeof(line) - len, "platform:%s,", SDL_GetPlatform());
	if (v->test) {
		fprintf(stderr, "button mapping (test: nothing kept):\n%s\n", line);
		return true;
	}
	char device[300], comment[400], path[600];
	describe_device(device, sizeof(device));
	time_t t = time(NULL);
	char date[16];
	strftime(date, sizeof(date), "%Y-%m-%d", localtime(&t));
	snprintf(comment, sizeof(comment), "%s on %s; RetroDS %s button mapper, %s", v->name, device, RETRODS_VERSION, date);
	ui_mapping_file(path, sizeof(path));
	if (SDL_GameControllerAddMapping(line) < 0) fprintf(stderr, "button mapper: SDL refused the mapping: %s\n", SDL_GetError());
	ui_mapped_by_user(v->guid);
	ui_reopen_pads();
	fprintf(stderr, "button mapping (%s):\n%s\n", comment, line);
	return save_mapping(path, v->guid, comment, line);
}

/* the rows: under the controller's name, down to Back */
static void rows_area(int scr, int* top, int* nv) {
	SDL_Rect p = page_panel(scr);
	int px = (int) ui_px(scr);
	*top = p.y + page_head_h(scr) + px * 14;
	*nv = SDL_max(1, (page_buttons(scr).back.y - px * 6 - *top) / (px * 18));
}
static SDL_Rect row_rect(int scr, int s) {
	int top, nv;
	rows_area(scr, &top, &nv);
	return page_row_rect(scr, top, top + nv * (int) ui_px(scr) * 18, nv, s);
}
static void keep_in_view(View_* v, int nv) {
	int sel = SDL_min(v->sel, N_ROWS - 1);
	if (sel < v->top) v->top = sel;
	if (sel >= v->top + nv) v->top = sel - nv + 1;
}

static const char* prompt(const Step* st, char* out, size_t n) {
	snprintf(out, n, st->stick ? "%s" : tr("Press %s"), tr(st->title));
	return out;
}

static void draw_list(int scr, const View_* v) {
	int px = (int) ui_px(scr);
	SDL_Rect p = page_panel(scr);
	char line[200];
	snprintf(line, sizeof(line), tr("Controller: %s"), v->name);
	ui_font_text(scr, TF_BOLD, p.x + px * 10, p.y + page_head_h(scr) + px * 7, px * 9 / 2, line, C_GOLD, -1);
	int top, nv;
	rows_area(scr, &top, &nv);
	for (int s = 0; s < nv && v->top + s < N_ROWS; ++s) {
		int i = v->top + s;
		SDL_Rect r = row_rect(scr, s);
		bool on = i == v->sel;
		if (s + 1 < nv && i + 1 < N_ROWS && !on && v->sel != i + 1) page_row_line(scr, r);
		if (i == R_ALL) {
			page_row(scr, r, N_("Map all buttons"), NULL, (SDL_Color) { 0 }, on, PAGE_OPEN);
			continue;
		}
		const Step* st = &steps[i - 1];
		char val[48];
		SDL_Color vc = { 0 };
		if (v->mode == M_ONE && v->step == i - 1) snprintf(val, sizeof(val), "%s", tr(st->stick ? N_("Push it") : N_("Press it")));
		else if (v->bind[i - 1][0]) binding_name(v->bind[i - 1], val, sizeof(val));
		else snprintf(val, sizeof(val), "%s", tr("Not set")), vc = PAGE_DIM;
		page_row(scr, r, st->title, val, vc, on, PAGE_OPEN);
	}
	page_scrollbar(scr, row_rect(scr, 0), row_rect(scr, nv - 1), v->top, N_ROWS, nv);
	page_button(scr, page_buttons(scr).back, "Back", v->sel == R_BACK && v->mode == M_LIST, false, false);
	/* beside Back: what just happened (amber), the wait's, or the chosen row's note */
	const char* note = v->note;
	char wait[120];
	if (!note && v->mode == M_ONE) {
		if (v->secondsLeft >= 0) snprintf(wait, sizeof(wait), tr("Kept as it was in %d s if nothing is pressed."), v->secondsLeft), note = wait;
		else note = tr("Tap to keep it as it is.");
	}
	if (!note && v->sel == R_ALL) note = tr("Asks for every button in turn, one a page.");
	if (!note && v->sel == R_BACK) note = tr("Kept in controllers.txt beside RetroDS's save states.");
	page_notes(scr, v->amber ? NULL : note, v->amber ? note : NULL);
}

static void draw_all(int scr, const View_* v, bool touch) {
	int px = (int) ui_px(scr);
	SDL_Rect p = page_panel(scr);
	char line[96];
	/* one button a page: how far (a bar in the player's Color), the button asked for large, the note */
	snprintf(line, sizeof(line), tr("%d of %d"), v->step + 1, N_STEPS);
	ui_font_text(scr, TF_BOLD, p.x + p.w / 2, p.y + page_head_h(scr) + px * 5, px * 5, line, PAGE_DIM, 0);
	SDL_Rect bar = { p.x + px * 30, p.y + page_head_h(scr) + px * 11, p.w - px * 60, px * 2 };
	ui_fill_round(scr, bar, (SDL_Color) { 60, 56, 84, 255 }, px);
	ui_fill_round(scr, (SDL_Rect) { bar.x, bar.y, bar.w * (v->step + 1) / N_STEPS, bar.h }, ui_accent_color(AC_SEL_MID), px);
	const Step* st = &steps[v->step];
	int y = p.y + p.h / 2 - px * 10, cap = px * 14;
	ui_label(scr, p.x + p.w / 2, y, cap, prompt(st, line, sizeof(line)), PAGE_TEXT);
	if (st->hint[0]) ui_font_text(scr, TF_BODY, p.x + p.w / 2, y + cap + px * 2, px * 5, st->hint, PAGE_DIM, 0);
	const char* note = v->note;
	if (!note && v->secondsLeft >= 0) snprintf(line, sizeof(line), tr("Skipped in %d s if nothing is pressed."), v->secondsLeft), note = line;
	if (note) page_text(scr, p.y + p.h / 2 + px * 22, note, v->note ? C_GOLD : PAGE_DIM);
	PageButtons pb = page_buttons(scr);
	page_button(scr, pb.back, "Back", false, false, false);
	if (touch) page_button(scr, pb.middle, N_("Skip this button"), false, false, false);
}

static void draw(int scr, const View_* v, bool touch) {
	int px = (int) ui_px(scr);
	page_begin(scr, "Map Buttons", 3);
	SDL_Rect p = page_panel(scr);
	PageButtons pb = page_buttons(scr);
	if (v->mode == M_NOPAD || v->mode == M_DONE) {
		bool none = v->mode == M_NOPAD;
		const char* head = none ? N_("No controller found") : v->saved ? N_("Buttons mapped") : N_("Couldn't save");
		ui_label(scr, p.x + p.w / 2, p.y + p.h / 2 - px * 24, px * 10, head, PAGE_TEXT);
		page_text(scr, p.y + p.h / 2 - px * 10, none ? tr("Connect a controller and try again.") : v->doneText, PAGE_DIM);
		page_button(scr, none ? pb.back : pb.next, none ? "Back" : N_("Done"), true, false, false);
		return;
	}
	if (v->mode == M_ALL) draw_all(scr, v, touch);
	else draw_list(scr, v);
}

/* the other screen: the list's art and the pill on the list; the brand header asking for one
 * button; the art with no hints while Map all buttons asks (every button is taken as the mapping's) */
static void draw_other(int scr, const View_* v) {
	if (v->mode == M_ONE) {
		const Step* st = &steps[v->step];
		char line[96];
		page_header(scr, v->name, prompt(st, line, sizeof(line)), st->hint[0] ? tr(st->hint) : NULL, -1);
	} else if (v->mode == M_LIST) {
		page_other(scr, PH_A, N_("Change"), PH_B, N_("Back"), -1);
	} else if (v->mode == M_DONE) {
		page_other(scr, PH_A, N_("Done"), -1);
	} else if (v->mode == M_NOPAD) {
		page_other(scr, PH_B, N_("Back"), -1);
	} else {
		page_other(scr, -1);
	}
}

/* ------------------------------------------------------------------ run */

/* A press taken as a binding for step st, from the controller being mapped: "" if it isn't one
 * (a key, another controller, a button for a stick). note: why, if it says. */
static void take_press(View_* v, const Step* st, const RawInput* r, char* out, size_t n, const char** note) {
	out[0] = 0;
	if (r->kind == 'k') {
		*note = N_("That one comes as a keyboard key here: it can't be mapped. Tap to skip.");
		return;
	}
	if (r->which != v->joy) return;
	binding(st, r, out, n);
	if (!out[0] && st->stick && r->kind != 'a') *note = N_("Push the stick: buttons don't count for this one.");
}

/* (test: a scripted button as a controller has it: the D-pad a hat, the stick an axis, the rest buttons) */
static bool test_press(const Step* st, char* out, size_t n) {
	for (int b = 0; b < B_COUNT; ++b) {
		if (!btn_pressed(b)) continue;
		if (st->stick) snprintf(out, n, "a%d", b == B_UP || b == B_DOWN);
		else if (b >= B_UP) snprintf(out, n, "h0.%d", b == B_UP ? SDL_HAT_UP : b == B_DOWN ? SDL_HAT_DOWN : b == B_LEFT ? SDL_HAT_LEFT : SDL_HAT_RIGHT);
		else snprintf(out, n, "b%d", b);
		return true;
	}
	return false;
}

void mapper_run(const Config* cfg) {
	bool touch = SDL_GetNumTouchDevices() > 0 || cfg->touchDevice[0];
	View_* v = calloc(1, sizeof(View_));
	if (!v) return;
	v->secondsLeft = -1;
	/* (RETRODS_MAPPER_TEST: a test's or a mockup's run with no controller: a scripted
	 * button pressed is taken as the controller's, and nothing is kept) */
	v->test = getenv("RETRODS_MAPPER_TEST") != NULL;
	v->mode = SDL_NumJoysticks() == 0 && !v->test ? M_NOPAD : M_LIST;
	take_controller(v, SDL_NumJoysticks() ? SDL_JoystickGetDeviceInstanceID(0) : -1);
	ui_raw_capture(true);
	take_rest();
	bool waitRelease = true; /* the press that opened it, then each one taken */
	Uint32 releasedAt = 0, promptAt = SDL_GetTicks();
	int held[2] = { 0, 0 };
	bool finished = false;
	fprintf(stderr, "button mapper: %d controller(s)\n", SDL_NumJoysticks());

	while (!finished) {
		if (!ui_events()) break;
		ui_tick();
		ui_read_buttons();
		Uint32 now = SDL_GetTicks();
		int ls = ui_touch_screen(), top, nv;
		rows_area(ls, &top, &nv);
		Pointer p;
		int tapRow = -2; /* -2 none; a row, R_BACK, Skip (-3), or -1 elsewhere */
		while (ui_next_pointer(&p)) {
			if (p.kind != 1) continue;
			touch = true; /* (a mouse, or a touchscreen SDL didn't list) */
			SDL_Point pt = { p.x, p.y };
			tapRow = -1;
			if (p.screen != ls) continue;
			PageButtons pb = page_buttons(ls);
			if (SDL_PointInRect(&pt, &pb.back)) tapRow = R_BACK;
			else if (v->mode == M_ALL && SDL_PointInRect(&pt, &pb.middle)) tapRow = -3;
			for (int s = 0; v->mode == M_LIST && s < nv && v->top + s < N_ROWS; ++s) {
				SDL_Rect r = row_rect(ls, s);
				if (SDL_PointInRect(&pt, &r)) tapRow = v->top + s;
			}
		}
		if (waitRelease) {
			RawInput r;
			while (ui_next_raw(&r)) {
			}
			if (!all_released()) releasedAt = 0;
			else if (!releasedAt) releasedAt = now;
			if (releasedAt && now - releasedAt > 150) waitRelease = false, promptAt = now;
		}

		if (v->mode == M_NOPAD || v->mode == M_DONE) {
			bool go = tapRow != -2 || (!waitRelease && (btn_pressed(B_A) || btn_pressed(B_B) || btn_pressed(B_START)));
			if (go && v->mode == M_NOPAD) finished = true;
			else if (go) v->mode = M_LIST, waitRelease = true, releasedAt = 0;
		} else if (v->mode == M_LIST) {
			RawInput r;
			while (!waitRelease && ui_next_raw(&r)) {
				/* a button on another controller: that one's mapping */
				if (r.kind == 'b' && r.which != v->joy && joy_of(r.which)) {
					take_controller(v, r.which);
					v->note = NULL, v->amber = false;
				}
			}
			int act = -1;
			if (tapRow >= 0) v->sel = act = tapRow;
			if (!waitRelease) {
				for (int k = 0; k < 2; ++k) {
					held[k] = btnNow[k ? B_DOWN : B_UP] ? held[k] + 1 : 0;
					if (held[k] == 1 || (held[k] > 20 && held[k] % 4 == 0)) {
						v->sel = (v->sel + (k ? 1 : R_BACK)) % (R_BACK + 1); /* (down the rows, then Back) */
						v->note = NULL, v->amber = false;
					}
				}
				if (btn_pressed(B_A)) act = v->sel;
				if (btn_pressed(B_B)) act = R_BACK;
			}
			keep_in_view(v, nv);
			if (act == R_BACK) {
				finished = true;
			} else if (act == R_ALL) {
				memcpy(v->before, v->bind, sizeof(v->bind));
				memset(v->bind, 0, sizeof(v->bind));
				v->mode = M_ALL, v->step = 0, v->note = NULL, v->amber = false;
				waitRelease = true, releasedAt = 0;
			} else if (act > R_ALL) {
				v->mode = M_ONE, v->step = act - 1, v->note = NULL, v->amber = false;
				waitRelease = true, releasedAt = 0;
			}
		} else if (!waitRelease) {
			/* M_ONE, M_ALL: a press is the button asked for */
			const Step* st = &steps[v->step];
			bool cancel = (v->mode == M_ALL && tapRow == R_BACK) || (v->mode == M_ONE && tapRow != -2);
			bool skip = v->mode == M_ALL && tapRow == -3;
			char b[16] = "";
			RawInput r;
			if (v->test && !cancel && !skip) test_press(st, b, sizeof(b));
			while (ui_next_raw(&r)) {
				if (v->test || cancel || skip || b[0]) continue;
				if (r.kind == 'k' && (r.index == SDL_SCANCODE_ESCAPE || r.index == SDL_SCANCODE_AC_BACK)) { /* (Android's BACK) */
					cancel = true;
					continue;
				}
				take_press(v, st, &r, b, sizeof(b), &v->note);
			}
			if (b[0]) {
				int dup = -1;
				for (int i = 0; i < N_STEPS; ++i) {
					if (i != v->step && !strcmp(v->bind[i], b)) dup = i;
				}
				if (v->mode == M_ALL && dup >= 0) {
					/* (asked for each in turn: one already given this time isn't another's) */
					snprintf(v->noteBuf, sizeof(v->noteBuf), tr("That one is already %s. Press another, or tap to skip."), tr(steps[dup].title));
					v->note = v->noteBuf;
					b[0] = 0;
				} else {
					if (dup >= 0) v->bind[dup][0] = 0; /* (one row: it moves here, the other has none) */
					snprintf(v->bind[v->step], sizeof(v->bind[v->step]), "%s", b);
					fprintf(stderr, "button mapper: %s = %s%s\n", st->key, b, v->test ? " (test)" : "");
					if (v->mode == M_ONE) {
						int n;
						bool ok = keep(v, &n);
						char name[48];
						binding_name(b, name, sizeof(name));
						if (!ok) snprintf(v->noteBuf, sizeof(v->noteBuf), "%s", tr("Set for now, but controllers.txt couldn't be written."));
						else if (dup >= 0) snprintf(v->noteBuf, sizeof(v->noteBuf), tr("%s is %s now. %s has none."), tr(st->title), name, tr(steps[dup].title));
						else snprintf(v->noteBuf, sizeof(v->noteBuf), tr("%s is %s now."), tr(st->title), name);
						v->note = v->noteBuf, v->amber = true;
						v->mode = M_LIST;
					} else {
						v->note = NULL;
						++v->step;
					}
					waitRelease = true, releasedAt = 0;
				}
			}
			if (skip) {
				fprintf(stderr, "button mapper: %s skipped\n", st->key);
				v->note = NULL;
				++v->step;
				waitRelease = true, releasedAt = 0;
			}
			if (cancel) {
				if (v->mode == M_ALL) memcpy(v->bind, v->before, sizeof(v->bind)); /* (as they were) */
				fprintf(stderr, "button mapper: %s cancelled, nothing changed\n", v->mode == M_ALL ? "Map all buttons" : st->key);
				v->note = tr("Nothing changed."), v->amber = true;
				v->mode = M_LIST;
				waitRelease = true, releasedAt = 0;
			}
			/* no touchscreen: one row kept as it was, or a button the device doesn't have skipped, after a while */
			if (!touch && !cancel && (v->mode == M_ONE || v->mode == M_ALL) && !waitRelease) {
				int wait = v->mode == M_ONE ? 10 : 15, left = wait - (int) ((now - promptAt) / 1000);
				v->secondsLeft = left;
				if (left <= 0 && v->mode == M_ONE) {
					v->mode = M_LIST, v->note = tr("Nothing changed."), v->amber = true, waitRelease = true, releasedAt = 0;
				} else if (left <= 0) {
					fprintf(stderr, "button mapper: %s skipped (time)\n", st->key);
					++v->step;
					waitRelease = true, releasedAt = 0;
				}
			} else {
				v->secondsLeft = -1;
			}
			if (v->mode == M_ALL && v->step >= N_STEPS) {
				/* all asked: use it, keep it */
				int n;
				v->saved = keep(v, &n);
				if (!n) memcpy(v->bind, v->before, sizeof(v->bind)), v->saved = false;
				if (!n) snprintf(v->doneText, sizeof(v->doneText), "%s", tr("Every button was skipped, so nothing changed."));
				else if (v->saved)
					snprintf(v->doneText, sizeof(v->doneText),
					         tr("%d of %d set for %s, kept in controllers.txt beside RetroDS's save states. "
					         "The line for it is in retrods.log too: send it in to have it built into RetroDS for this device."),
					         n, N_STEPS, v->name);
				else snprintf(v->doneText, sizeof(v->doneText), "%s", tr("Set for now, but controllers.txt couldn't be written."));
				v->mode = M_DONE, v->note = NULL, v->secondsLeft = -1;
				waitRelease = true, releasedAt = 0;
			}
		}

		ui_clear();
		for (int s = 0; s < nScreens; ++s) {
			if (nScreens == 1 || s == ui_touch_screen()) draw(s, v, touch);
			else draw_other(s, v);
		}
		page_present();
		SDL_Delay(15);
	}
	free(v);
	ui_raw_capture(false);
	/* the press that closed it shouldn't do anything in the game list */
	ui_read_buttons();
	ui_read_buttons();
}
