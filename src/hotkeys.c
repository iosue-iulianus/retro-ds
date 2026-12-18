#include "hotkeys.h"
#include "haptics.h"
#include "i18n.h"
#include "page.h"

#include "ui.h"

#include <stdio.h>
#include <string.h>
#include <strings.h>

const char* const hotkeyBtnNames[B_COUNT] = { "a", "b", "x", "y", "start", "select", "home", "l", "r", "l2", "r2", "l3",
	                                          "up", "down", "left", "right" };
/* as players know them (the device's names, as in the wiki's Buttons table;
 * Android keeps HOME for itself, and BACK stands in for it) */
#ifdef __ANDROID__
#define HOME_TITLE "Back"
#else
#define HOME_TITLE "Home"
#endif
static const char* const btnTitles[B_COUNT] = { "A", "B", "X", "Y", "Start", "Select", HOME_TITLE, "L1", "R1", "L2", "R2", "L3",
	                                            N_("Up"), N_("Down"), N_("Left"), N_("Right")};
static const char* const actionTitles[HK_COUNT] = { N_("Close RetroDS"), N_("Quick save state"), N_("Quick load state"), N_("Open the menu"), N_("Swap screens"),
                                                    N_("Scanlines on/off")};

static int btn_by_name(const char* s) {
	for (int b = 0; b < B_COUNT; ++b) {
		if (!strcasecmp(s, hotkeyBtnNames[b])) return b;
	}
	return -1;
}

static int mod_of(const char* h) {
	return !strcasecmp(h, "back") || !strcasecmp(h, "select") ? B_SELECT :
	       !strcasecmp(h, "start")                             ? B_START :
	       !strcasecmp(h, "l3")                                ? B_L3 : B_HOME;
}

void hotkeys_resolve(const Config* cfg, int* mod, int btn[HK_COUNT], bool log) {
	const char* h = cfg->hotkey;
	*mod = mod_of(h);
	if (log && *mod == B_HOME && strcasecmp(h, "home") && strcasecmp(h, "guide")) fprintf(stderr, "hotkey: '%s' isn't a hotkey button, HOME is\n", h);
	for (int i = 0; i < HK_COUNT; ++i) {
		bool none = !strcasecmp(cfg->hotkeyBtn[i], "none");
		int b = none ? -1 : btn_by_name(cfg->hotkeyBtn[i]);
		if (log && b < 0 && !none) fprintf(stderr, "hotkey: hotkey_%s = %s isn't a button\n", hotkeyNames[i], cfg->hotkeyBtn[i]);
		/* (Quit on the hotkey itself: START as the hotkey, Quit's default
		 * START: then it's SELECT, as on most handhelds) */
		if (b == *mod && i == HK_QUIT && *mod == B_START) b = B_SELECT;
		if (b == *mod || b == B_HOME) b = -1; /* (HOME is the menu's) */
		for (int j = 0; j < i && b >= 0; ++j) {
			if (btn[j] == b) {
				if (log) fprintf(stderr, "hotkey: %s is already %s's button\n", hotkeyBtnNames[b], hotkeyNames[j]);
				b = -1;
			}
		}
		btn[i] = b;
	}
}

/* ---------------------------------------------------------------- the screen */

/* Settings' design (#157, docs/MENUS.md): the glass page over the game list, its
 * rows as Settings' (text, a faint line between two, the selected one a key), Back
 * at the bottom left; the list's art and the hint pill on the other screen */
#define C_GOLD ui_accent_color(AC_HI)

/* rows: the hotkey button, the actions, Reset (a row, or a key beside Back), Back */
enum { R_MOD = 0, R_RESET = 1 + HK_COUNT, R_DONE, N_ROWS };

typedef struct {
	int mod, btn[HK_COUNT];
	int sel;
	int listen;          /* the row waiting for a button, or -1 */
	int secondsLeft;     /* no touchscreen: the wait's countdown, or -1 */
	bool touch;
	char note[160];
} View_;

/* Reset to defaults as the rows' last (a), or a key at the bottom right (b): the owner's pick */
static bool reset_row(void) {
	return page_look("hotkeys") != 'b';
}
static const char* intro(void) {
	return tr("In a game, hold the hotkey button and press another.");
}
static SDL_Rect row_rect(int scr, int row) {
	PageButtons pb = page_buttons(scr);
	if (row == R_DONE) return pb.back;
	if (row == R_RESET && !reset_row()) return pb.next;
	SDL_Rect p = page_panel(scr);
	int px = (int) ui_px(scr);
	int top = page_text_end(scr, p.y + px * 27, intro()) + px * 5;
	int n = reset_row() ? R_RESET + 1 : R_RESET;
	int bottom = pb.back.y - px * (reset_row() ? 6 : 26);
	return page_row_rect(scr, top, bottom, n, row);
}

static const char* row_note(const View_* v, char* line, size_t n) {
	if (v->note[0]) return v->note;
	if (v->listen >= 0) {
		if (v->secondsLeft >= 0) return snprintf(line, n, tr("Kept as it was in %d s if nothing is pressed."), v->secondsLeft), line;
		if (v->listen == R_MOD) return snprintf(line, n, tr("%s, Select, Start or L3. Tap to keep it as it is."), HOME_TITLE), line;
		return tr("Tap to set none.");
	}
	if (v->sel == R_MOD) return tr("Select or Start tapped on their own still reach the game.");
	if (v->sel == R_RESET) return snprintf(line, n, tr("%s as the hotkey button, with Start, R1, L1, X, Y and B."), HOME_TITLE), line;
	if (v->sel == R_DONE) return tr("Kept for every game.");
	return NULL;
}

static void draw(int scr, const View_* v) {
	int px = (int) ui_px(scr);
	page_begin(scr, "Hotkeys", 3);
	SDL_Rect p = page_panel(scr);
	page_text(scr, p.y + px * 27, intro(), PAGE_TEXT);
	int last = reset_row() ? R_RESET : R_RESET - 1;
	for (int i = 0; i <= last; ++i) {
		SDL_Rect b = row_rect(scr, i);
		bool on = i == v->sel;
		if (i < last && !on && v->sel != i + 1) page_row_line(scr, b);
		if (i == R_RESET) {
			page_row(scr, b, N_("Reset to defaults"), NULL, (SDL_Color) { 0 }, on, 0);
			continue;
		}
		const char* title = i == R_MOD ? N_("Hotkey button") : actionTitles[i - 1];
		const char* val;
		SDL_Color vc = { 0 };
		char buf[48];
		if (v->listen == i) {
			val = N_("Press a button"), vc = C_GOLD;
		} else if (i == R_MOD) {
			val = btnTitles[v->mod];
		} else if (v->btn[i - 1] < 0) {
			val = N_("None"), vc = PAGE_DIM;
		} else {
			snprintf(buf, sizeof(buf), "%s + %s", tr(btnTitles[v->mod]), tr(btnTitles[v->btn[i - 1]]));
			val = buf;
		}
		page_row(scr, b, title, val, vc, on, PAGE_OPEN);
	}
	PageButtons pb = page_buttons(scr);
	page_button(scr, pb.back, "Back", v->sel == R_DONE, false, false);
	if (!reset_row()) page_button(scr, pb.next, N_("Reset to defaults"), v->sel == R_RESET, false, false);
	char line[200];
	const char* note = row_note(v, line, sizeof(line));
	bool asked = v->note[0] != 0;
	if (reset_row()) {
		page_notes(scr, asked ? NULL : note, asked ? note : NULL);
	} else if (note) {
		SDL_Rect z = row_rect(scr, R_RESET - 1);
		page_text(scr, z.y + z.h + px * 5, note, asked ? C_GOLD : PAGE_DIM);
	}
}

static bool all_released(void) {
	for (int b = 0; b < B_COUNT; ++b) {
		if (btnNow[b]) return false;
	}
	return true;
}

/* gives button b to row (the hotkey button or an action); false (and a
 * note) if it can't have it */
static bool assign(View_* v, int row, int b) {
	if (row == R_MOD) {
		if (b != B_HOME && b != B_SELECT && b != B_START && b != B_L3) {
			snprintf(v->note, sizeof(v->note), tr("The hotkey button can be %s, Select, Start or L3"), HOME_TITLE);
			return false;
		}
		v->mod = b;
		for (int i = 0; i < HK_COUNT; ++i) {
			if (v->btn[i] != b) continue;
			/* (an action on the new hotkey button: Quit on Start goes to
			 * Select, if that's free; the others have none) */
			int to = -1;
			if (i == HK_QUIT && b == B_START) {
				to = B_SELECT;
				for (int j = 0; j < HK_COUNT; ++j) {
					if (v->btn[j] == B_SELECT) to = -1;
				}
			}
			v->btn[i] = to;
			if (to >= 0) snprintf(v->note, sizeof(v->note), tr("%s is now Start + Select"), tr(actionTitles[i]));
			else snprintf(v->note, sizeof(v->note), tr("%s has no button now"), tr(actionTitles[i]));
		}
		return true;
	}
	if (b == B_HOME) {
		snprintf(v->note, sizeof(v->note), tr("%s opens the menu: press another button"), HOME_TITLE);
		return false;
	}
	if (b == v->mod) {
		snprintf(v->note, sizeof(v->note), tr("That's the hotkey button: press another"));
		return false;
	}
	int a = row - 1;
	for (int i = 0; i < HK_COUNT; ++i) {
		if (i != a && v->btn[i] == b) {
			v->btn[i] = -1;
			snprintf(v->note, sizeof(v->note), tr("%s was %s's: that has no button now"), tr(btnTitles[b]), tr(actionTitles[i]));
		}
	}
	v->btn[a] = b;
	return true;
}

static void save(Config* cfg, const View_* v) {
	snprintf(cfg->hotkey, sizeof(cfg->hotkey), "%s", hotkeyBtnNames[v->mod]);
	for (int i = 0; i < HK_COUNT; ++i)
		snprintf(cfg->hotkeyBtn[i], sizeof(cfg->hotkeyBtn[i]), "%s", v->btn[i] >= 0 ? hotkeyBtnNames[v->btn[i]] : "none");
	char path[1100];
	snprintf(path, sizeof(path), "%s/hotkeys.cfg", cfg->stateDir);
	FILE* f = fopen(path, "w");
	if (!f) {
		fprintf(stderr, "hotkeys: can't write %s\n", path);
		return;
	}
	fprintf(f, "# written by Settings > Hotkeys; overrides retrods.cfg (delete this file to use retrods.cfg's again)\n");
	fprintf(f, "hotkey = %s\n", cfg->hotkey);
	for (int i = 0; i < HK_COUNT; ++i) fprintf(f, "hotkey_%s = %s\n", hotkeyNames[i], cfg->hotkeyBtn[i]);
	fclose(f);
	fprintf(stderr, "hotkeys: %s +", cfg->hotkey);
	for (int i = 0; i < HK_COUNT; ++i) fprintf(stderr, " %s %s%s", hotkeyNames[i], cfg->hotkeyBtn[i], i + 1 < HK_COUNT ? "," : "\n");
}

void hotkeys_run(Config* cfg) {
	View_ v = { 0 };
	hotkeys_resolve(cfg, &v.mod, v.btn, false);
	int startMod = v.mod, startBtn[HK_COUNT];
	memcpy(startBtn, v.btn, sizeof(startBtn));
	v.listen = -1;
	v.secondsLeft = -1;
	v.touch = SDL_GetNumTouchDevices() > 0 || cfg->touchDevice[0];
	bool waitRelease = true; /* the press that opened it, then each one taken */
	Uint32 releasedAt = 0, listenAt = 0;
	int held[2] = { 0, 0 };
	bool finished = false;

	while (!finished) {
		if (!ui_events()) break;
		ui_tick();
		ui_read_buttons();
		Uint32 now = SDL_GetTicks();
		int tapped = -2; /* -2 none; a row, or -1 outside them */
		Pointer p;
		while (ui_next_pointer(&p)) {
			if (p.kind != 1 || p.screen != ui_touch_screen()) continue;
			v.touch = true;
			SDL_Point pt = { p.x, p.y };
			tapped = -1;
			for (int i = 0; i < N_ROWS; ++i) {
				SDL_Rect b = row_rect(p.screen, i);
				if (SDL_PointInRect(&pt, &b)) tapped = i;
			}
		}
		if (waitRelease) {
			if (!all_released()) releasedAt = 0;
			else if (!releasedAt) releasedAt = now;
			if (releasedAt && now - releasedAt > 150) waitRelease = false, listenAt = now;
		}

		if (v.listen >= 0) {
			bool stop = false;
			if (tapped != -2) {
				/* a tap: an action has no button; the hotkey button stays */
				if (v.listen != R_MOD) v.btn[v.listen - 1] = -1, v.note[0] = 0;
				stop = true;
			} else if (!waitRelease) {
				for (int b = 0; b < B_COUNT; ++b) {
					if (!btn_pressed(b)) continue;
					v.note[0] = 0;
					stop = assign(&v, v.listen, b);
					if (!stop) waitRelease = true, releasedAt = 0; /* (and ask again) */
					break;
				}
				if (!stop && !v.touch) {
					v.secondsLeft = 10 - (int) ((now - listenAt) / 1000);
					if (v.secondsLeft <= 0) stop = true;
				}
			}
			if (stop) {
				v.listen = -1, v.secondsLeft = -1;
				waitRelease = true, releasedAt = 0;
			}
		} else {
			int act = -1;
			if (tapped >= 0) v.sel = act = tapped;
			if (!waitRelease) {
				for (int k = 0; k < 2; ++k) {
					held[k] = btnNow[k ? B_DOWN : B_UP] ? held[k] + 1 : 0;
					if (held[k] == 1 || (held[k] > 20 && held[k] % 4 == 0)) {
						if (reset_row()) v.sel = (v.sel + (k ? 1 : N_ROWS - 1)) % N_ROWS; /* (down the rows, Reset, then Back) */
						else if (v.sel >= R_RESET) v.sel = k ? v.sel : R_MOD + HK_COUNT;
						else v.sel = k ? v.sel + 1 : (v.sel + N_ROWS - 1) % N_ROWS;
						v.note[0] = 0;
					}
				}
				if (!reset_row() && v.sel >= R_RESET && (btn_pressed(B_LEFT) || btn_pressed(B_RIGHT))) v.sel = v.sel == R_DONE ? R_RESET : R_DONE;
				if (btn_pressed(B_A)) act = v.sel;
				if (btn_pressed(B_B) || btn_pressed(B_START)) act = R_DONE;
			}
			if (act == R_DONE) {
				finished = true;
			} else if (act == R_RESET) {
				Config d;
				config_defaults(&d);
				hotkeys_resolve(&d, &v.mod, v.btn, false);
				snprintf(v.note, sizeof(v.note), tr("Reset to the defaults: %s as the hotkey button"), tr(HOME_TITLE));
			} else if (act >= 0) {
				v.listen = act;
				v.note[0] = 0;
				waitRelease = true, releasedAt = 0;
			}
		}

		haptics_menu(HP_HOTKEYS, v.sel, v.listen >= 0); /* (#109: its row, and a row waiting for its button) */
		ui_clear();
		/* on the game list's screen; the other one keeps the list's art, the hint pill saying the controls
		 * (none while a button is awaited: any is taken) */
		for (int s = 0; s < nScreens; ++s) {
			if (nScreens == 1 || s == ui_touch_screen()) draw(s, &v);
			else if (v.listen >= 0) page_other(s, -1);
			else page_other(s, PH_A, N_("Change"), PH_B, N_("Back"), -1);
		}
		ui_present();
		SDL_Delay(15);
	}
	if (v.mod != startMod || memcmp(v.btn, startBtn, sizeof(startBtn))) save(cfg, &v);
	/* the press that closed it shouldn't do anything in the game list */
	ui_read_buttons();
	ui_read_buttons();
}
