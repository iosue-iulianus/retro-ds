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
	{ "guide", N_("Home"), N_("the button that opens RetroDS's menu (Home, Menu or Function)"), false },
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

/* --------------------------------------------------------------- drawing */

/* Settings' design (#157, page.h): the glass page over the game list. The buttons as
 * Settings' rows, each with what it was mapped to, the one asked for lit, and the
 * other screen the setup's brand header asking for it (a); or one button a page, as
 * the setup's steps (b): the owner's pick. */
#define C_GOLD ui_accent_color(AC_HI)

typedef struct {
	int step;          /* N_STEPS when done */
	const char* note;  /* amber, under the prompt */
	char noteBuf[200];
	int secondsLeft;   /* auto-skip countdown (no touchscreen), -1 none */
	bool done, saved, nothing, noPad;
	char doneText[480];
	char (*bind)[16];  /* what each step was mapped to ("" skipped or still to come) */
} View_;

static bool as_rows(void) {
	return page_look("mapper") != 'b';
}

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

static SDL_Rect skip_rect(int scr) {
	return page_buttons(scr).middle;
}
static SDL_Rect cancel_rect(int scr) {
	return page_buttons(scr).back;
}
/* the rows: under the words, down to the note over the buttons */
static void rows_area(int scr, int* top, int* bottom) {
	SDL_Rect p = page_panel(scr);
	int px = (int) ui_px(scr);
	*top = page_text_end(scr, p.y + px * 27, tr("Press each button as it's asked for.")) + px * 5;
	*bottom = page_buttons(scr).back.y - px * 16;
}

static void draw_prompt(int scr, const View_* v, SDL_Rect p, int y, bool big) {
	int px = (int) ui_px(scr);
	const Step* st = &steps[v->step];
	char line[96];
	snprintf(line, sizeof(line), st->stick ? "%s" : tr("Press %s"), tr(st->title));
	int cap = big ? px * 14 : px * 8;
	ui_label(scr, p.x + p.w / 2, y, cap, line, PAGE_TEXT);
	if (st->hint[0]) ui_font_text(scr, TF_BODY, p.x + p.w / 2, y + cap + px * 2, px * 5, st->hint, PAGE_DIM, 0);
}

static void draw_note(int scr, const View_* v, int y) {
	char line[96];
	const char* t = v->note;
	if (!t && v->secondsLeft >= 0) snprintf(line, sizeof(line), tr("Skipped in %d s if nothing is pressed."), v->secondsLeft), t = line;
	if (t) page_text(scr, y, t, v->note ? C_GOLD : PAGE_DIM);
}

static void draw(int scr, const View_* v, bool touch) {
	int px = (int) ui_px(scr);
	page_begin(scr, "Map Buttons", 3);
	SDL_Rect p = page_panel(scr);
	PageButtons pb = page_buttons(scr);
	if (v->noPad || v->done) {
		const char* head = v->noPad ? N_("No controller found"): v->saved ? N_("Buttons mapped"): v->nothing ? N_("Nothing mapped"): N_("Couldn't save");
		ui_label(scr, p.x + p.w / 2, p.y + p.h / 2 - px * 24, px * 10, head, PAGE_TEXT);
		const char* body = v->noPad ? N_("Connect a controller and try again."): v->doneText;
		page_text(scr, p.y + p.h / 2 - px * 10, body, PAGE_DIM);
		page_button(scr, v->noPad ? pb.back : pb.next, v->noPad ? "Back" : N_("Done"), true, false, false);
		return;
	}
	if (as_rows()) {
		page_text(scr, p.y + px * 27, tr("Press each button as it's asked for."), PAGE_TEXT);
		int top, bottom;
		rows_area(scr, &top, &bottom);
		int nv = SDL_max(1, (bottom - top) / (px * 18));
		/* (the one asked for kept in view, a row past it showing where there's more) */
		int first = SDL_clamp(v->step - nv + 2, 0, SDL_max(0, N_STEPS - nv));
		for (int s = 0; s < nv && first + s < N_STEPS; ++s) {
			int i = first + s;
			SDL_Rect r = page_row_rect(scr, top, top + nv * px * 18, nv, s);
			bool on = i == v->step;
			if (s + 1 < nv && !on && i + 1 != v->step) page_row_line(scr, r);
			char val[48] = "";
			SDL_Color vc = { 0 };
			if (on) snprintf(val, sizeof(val), "%s", tr(steps[i].stick ? N_("Push it") : N_("Press it")));
			else if (i < v->step && v->bind[i][0]) binding_name(v->bind[i], val, sizeof(val));
			else if (i < v->step) snprintf(val, sizeof(val), "%s", tr("Skipped")), vc = PAGE_DIM;
			page_row(scr, r, steps[i].title, val[0] ? val : NULL, vc, on, 0);
		}
		page_scrollbar(scr, page_row_rect(scr, top, top + nv * px * 18, nv, 0), page_row_rect(scr, top, top + nv * px * 18, nv, nv - 1), first, N_STEPS, nv);
		draw_note(scr, v, bottom + px * 2);
	} else {
		/* one button a page: how far, the prompt large, the note */
		char line[64];
		snprintf(line, sizeof(line), tr("%d of %d"), v->step + 1, N_STEPS);
		ui_font_text(scr, TF_BOLD, p.x + p.w / 2, p.y + px * 27, px * 5, line, PAGE_DIM, 0);
		SDL_Rect bar = { p.x + px * 30, p.y + px * 33, p.w - px * 60, px * 2 };
		ui_fill_round(scr, bar, (SDL_Color) { 60, 56, 84, 255 }, px);
		ui_fill_round(scr, (SDL_Rect) { bar.x, bar.y, bar.w * (v->step + 1) / N_STEPS, bar.h }, ui_accent_color(AC_SEL_MID), px);
		draw_prompt(scr, v, p, p.y + p.h / 2 - px * 10, true);
		draw_note(scr, v, p.y + p.h / 2 + px * 22);
	}
	page_button(scr, pb.back, "Back", false, false, false);
	if (touch) page_button(scr, skip_rect(scr), N_("Skip this button"), false, false, false);
}

/* the other screen: the brand header asking for the button (a), or the list's art (b);
 * no hints in the pill while every button is taken as the mapping's */
static void draw_other(int scr, const View_* v) {
	if (v->noPad || v->done || !as_rows()) {
		if (v->noPad || v->done) page_other(scr, PH_A, N_("Done"), -1);
		else page_other(scr, -1);
		return;
	}
	const Step* st = &steps[v->step];
	char count[64], line[96];
	snprintf(count, sizeof(count), tr("Button %d of %d"), v->step + 1, N_STEPS);
	snprintf(line, sizeof(line), st->stick ? "%s" : tr("Press %s"), tr(st->title));
	page_header(scr, count, line, st->hint[0] ? tr(st->hint) : NULL, -1);
}

/* ------------------------------------------------------------------ run */

void mapper_run(const Config* cfg) {
	bool touch = SDL_GetNumTouchDevices() > 0 || cfg->touchDevice[0];
	char bind[N_STEPS][16];
	memset(bind, 0, sizeof(bind));
	SDL_JoystickID locked = -1;
	View_ v = { 0 };
	v.secondsLeft = -1;
	v.bind = bind;
	/* (RETRODS_MAPPER_TEST: a test's or a mockup's run with no controller: a scripted
	 * button pressed is taken as the controller's, and nothing is kept) */
	bool test = getenv("RETRODS_MAPPER_TEST") != NULL;
	v.noPad = SDL_NumJoysticks() == 0 && !test;
	ui_raw_capture(true);
	take_rest();
	bool waitRelease = true; /* the press that opened the mapper, then each one taken */
	Uint32 releasedAt = 0, promptAt = SDL_GetTicks();
	bool cancelled = false, finished = false;
	fprintf(stderr, "button mapper: %d controller(s)\n", SDL_NumJoysticks());

	while (!finished) {
		if (!ui_events()) break;
		ui_tick();
		ui_read_buttons();
		Uint32 now = SDL_GetTicks();
		Pointer p;
		bool tapped = false, cancel = false;
		while (ui_next_pointer(&p)) {
			if (p.kind != 1) continue;
			touch = true; /* (a mouse, or a touchscreen SDL didn't list) */
			SDL_Rect c = cancel_rect(p.screen), k = skip_rect(p.screen);
			SDL_Point pt = { p.x, p.y };
			bool here = p.screen == ui_touch_screen();
			if (v.noPad || v.done) tapped = true; /* (anywhere closes it) */
			else if (here && SDL_PointInRect(&pt, &c)) cancel = true;
			else if (here && SDL_PointInRect(&pt, &k)) tapped = true; /* (Skip this button) */
		}

		if (v.noPad || v.done) {
			RawInput r;
			while (ui_next_raw(&r)) {
			}
			/* settled: everything had been let go for a moment before this
			 * frame (a press that closes it is held now, so not "now") */
			bool settled = releasedAt && now - releasedAt > 150;
			if (!all_released()) releasedAt = 0;
			else if (!releasedAt) releasedAt = now;
			if (tapped || cancel || (settled && (btn_pressed(B_A) || btn_pressed(B_B) || btn_pressed(B_START)))) finished = true;
		} else if (cancel) {
			cancelled = true;
			finished = true;
		} else {
			bool skip = tapped;
			if (waitRelease) {
				RawInput r;
				while (ui_next_raw(&r)) {
				}
				if (!all_released()) releasedAt = 0;
				else if (!releasedAt) releasedAt = now;
				if (releasedAt && now - releasedAt > 150) waitRelease = false, promptAt = now;
			} else {
				RawInput r;
				const Step* st = &steps[v.step];
				for (int b = 0; test && !skip && b < B_COUNT; ++b) {
					if (!btn_pressed(b)) continue;
					/* (as a controller has them: the D-pad a hat, the stick an axis, the rest buttons) */
					if (st->stick) snprintf(bind[v.step], sizeof(bind[v.step]), "a%d", b == B_UP || b == B_DOWN);
					else if (b >= B_UP) snprintf(bind[v.step], sizeof(bind[v.step]), "h0.%d", b == B_UP ? SDL_HAT_UP : b == B_DOWN ? SDL_HAT_DOWN : b == B_LEFT ? SDL_HAT_LEFT : SDL_HAT_RIGHT);
					else snprintf(bind[v.step], sizeof(bind[v.step]), "b%d", b);
					fprintf(stderr, "button mapper: %s = %s (test)\n", st->key, bind[v.step]);
					break;
				}
				while (test && ui_next_raw(&r)) {
				}
				while (!test && !skip && ui_next_raw(&r)) {
					if (r.kind == 'k') {
						if (r.index == SDL_SCANCODE_ESCAPE || r.index == SDL_SCANCODE_AC_BACK) { /* (Android's BACK) */
							cancelled = finished = true;
							break;
						}
						v.note = N_("That one comes as a keyboard key here: it can't be mapped. Tap to skip.");
						continue;
					}
					if (locked >= 0 && r.which != locked) continue;
					char b[16];
					binding(st, &r, b, sizeof(b));
					if (!b[0]) {
						if (st->stick && r.kind != 'a') v.note = N_("Push the stick: buttons don't count for this one.");
						continue;
					}
					int dup = -1;
					for (int i = 0; i < v.step; ++i) {
						if (!strcmp(bind[i], b)) dup = i;
					}
					if (dup >= 0) {
						snprintf(v.noteBuf, sizeof(v.noteBuf), tr("That one is already %s. Press another, or tap to skip."), tr(steps[dup].title));
						v.note = v.noteBuf;
						continue;
					}
					locked = r.which;
					snprintf(bind[v.step], sizeof(bind[v.step]), "%s", b);
					fprintf(stderr, "button mapper: %s = %s\n", st->key, b);
					break;
				}
				if (bind[v.step][0] || skip) {
					if (skip) fprintf(stderr, "button mapper: %s skipped\n", st->key);
					v.note = NULL;
					++v.step;
					waitRelease = true;
					releasedAt = 0;
				}
				/* no touchscreen: a button the device doesn't have is skipped after a while */
				if (!touch && !finished && v.step < N_STEPS && !waitRelease) {
					int left = 15 - (int) ((now - promptAt) / 1000);
					v.secondsLeft = left;
					if (left <= 0) {
						fprintf(stderr, "button mapper: %s skipped (time)\n", steps[v.step].key);
						v.note = NULL;
						++v.step;
						waitRelease = true;
						releasedAt = 0;
					}
				} else {
					v.secondsLeft = -1;
				}
			}
			if (v.step >= N_STEPS && !finished) {
				/* all asked: build the mapping, use it, keep it */
				v.done = true;
				v.secondsLeft = -1;
				waitRelease = true;
				releasedAt = 0;
				int n = 0;
				for (int i = 0; i < N_STEPS; ++i) n += bind[i][0] != 0;
				SDL_Joystick* j = joy_of(locked);
				if (test && n) {
					v.saved = true;
					snprintf(v.doneText, sizeof(v.doneText), tr("%d of %d set for %s, kept in controllers.txt beside RetroDS's save states. "
					         "The line for it is in retrods.log too: send it in to have it built into RetroDS for this device."), n, N_STEPS, "Test controller");
					fprintf(stderr, "button mapper: %d of %d set (test: nothing kept)\n", n, N_STEPS);
					continue;
				}
				if (!n || !j) {
					v.nothing = true;
					snprintf(v.doneText, sizeof(v.doneText), tr("Every button was skipped, so nothing changed."));
					continue;
				}
				char guid[64], name[128];
				SDL_JoystickGetGUIDString(SDL_JoystickGetGUID(j), guid, sizeof(guid));
				snprintf(name, sizeof(name), "%s", SDL_JoystickName(j) ? SDL_JoystickName(j) : "Controller");
				for (char* c = name; *c; ++c) {
					if (*c == ',') *c = ' ';
				}
				char line[1024];
				int len = snprintf(line, sizeof(line), "%s,%s,", guid, name);
				for (int i = 0; i < N_STEPS; ++i) {
					if (bind[i][0]) len += snprintf(line + len, sizeof(line) - len, "%s:%s,", steps[i].key, bind[i]);
				}
				snprintf(line + len, sizeof(line) - len, "platform:%s,", SDL_GetPlatform());
				char device[300], comment[400], path[600];
				describe_device(device, sizeof(device));
				time_t t = time(NULL);
				char date[16];
				strftime(date, sizeof(date), "%Y-%m-%d", localtime(&t));
				snprintf(comment, sizeof(comment), "%s on %s; RetroDS %s button mapper, %s", name, device, RETRODS_VERSION, date);
				ui_mapping_file(path, sizeof(path));
				if (SDL_GameControllerAddMapping(line) < 0) fprintf(stderr, "button mapper: SDL refused the mapping: %s\n", SDL_GetError());
				ui_mapped_by_user(guid);
				ui_reopen_pads();
				v.saved = save_mapping(path, guid, comment, line);
				fprintf(stderr, "button mapping (%s):\n%s\n", comment, line);
				if (v.saved) {
					snprintf(v.doneText, sizeof(v.doneText),
					         tr("%d of %d set for %s, kept in controllers.txt beside RetroDS's save states. "
					         "The line for it is in retrods.log too: send it in to have it built into RetroDS for this device."),
					         n, N_STEPS, name);
				} else {
					snprintf(v.doneText, sizeof(v.doneText), tr("Set for now, but %s couldn't be written."), path);
				}
			}
		}

		ui_clear();
		for (int s = 0; s < nScreens; ++s) {
			if (nScreens == 1 || s == ui_touch_screen()) draw(s, &v, touch);
			else draw_other(s, &v);
		}
		ui_present();
		SDL_Delay(15);
	}
	if (cancelled) fprintf(stderr, "button mapper: cancelled, nothing changed\n");
	ui_raw_capture(false);
	/* the press that closed it shouldn't do anything in the game list */
	ui_read_buttons();
	ui_read_buttons();
}
