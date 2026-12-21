#include "gamesettings.h"
#include "ff6.h"
#include "haptics.h"
#include "i18n.h"
#include "page.h"
#include "paths.h"
#include "pause_menu.h"
#include "profiles.h"
#include "ui.h"

#include <stdio.h>
#include <string.h>
#include <strings.h>

/* Settings for this game (#170): a game's page in the game list opens the
 * pause menu's settings pages for that game with no game running. The same
 * pages and rows (game.c's game_setting_rows), in Settings' design (page.c).
 * Everything changed here is for this game alone, kept in its own file
 * (<state_dir>/<game>.cfg) as the pause menu keeps it: a row with a value of
 * its own wears the Game tag, X takes it away, and a value stepped round to
 * the one for all games takes it away too (docs/MENUS.md). */

typedef struct {
	Config* all;   /* the settings for all games (the game list's) */
	Config game;   /* with this game's own on top */
	char file[1024];
	char own[48][40]; /* the keys its file holds */
	int nOwn;
	bool psx, fits; /* a PlayStation game; a second screen RetroDS draws to fit */
	const char* keys[N_PAGES][ROW_MAX];
	int n[N_PAGES];
	int tabs[N_PAGES], nTabs; /* the pages shown, in the pause menu's order */
	int tab, sel, top;        /* sel: a row, or the page's count: Back */
	char note[200];           /* what the last press did (amber) */
} View_;

static const char* const pageNames[N_PAGES] = { "Game", N_("Screens"), N_("Look"), "Controls", "Fast forward", "System", N_("This game") };

/* this page's rows: the pause menu's, without its buttons ("@overlay", "@bug") and the one
 * setting that is the app's, not a game's (Pause menu) */
static int rows(const View_* v, int page, const Setting* out[ROW_MAX]) {
	int n = 0;
	for (int i = 0; i < v->n[page]; ++i) {
		const char* key = v->keys[page][i];
		if (key[0] == '@' || !strcmp(key, "pause_menu") || !config_key_per_game(key)) continue;
		const Setting* st = config_setting(key);
		if (st) out[n++] = st;
	}
	return n;
}

static bool has_own(const View_* v, const Setting* st) {
	for (int i = 0; i < v->nOwn; ++i) {
		if (!strcmp(v->own[i], st->key)) return true;
		if (st->field == SF_FF && (!strcmp(v->own[i], "fast_forward") || !strcmp(v->own[i], "ff_speed"))) return true;
	}
	return false;
}

/* why a row can't be changed, or NULL (the pause menu's row_disabled, with no game running) */
static const char* row_off(const View_* v, const char* key) {
	if (!strcmp(key, "map_scale") && v->fits) return N_("RetroDS draws this game's second screen to fit");
	if (!strcmp(key, "overlay_style") && v->game.overlays == OVL_OFF) return N_("Overlays are off");
	if (!strcmp(key, "lcd_strength") && v->game.shader == SH_OFF) return N_("The shader is off");
	if (!strcmp(key, "clip_fps") && v->game.clipSeconds == 0) return N_("Video clips are off");
	if (!strcmp(key, "frame_buffer") && v->game.runAhead > 0) return N_("Off while Run-ahead is on: it would add back a frame of delay");
	if ((!strncmp(key, "rewind", 6) || !strcmp(key, "fast_forward") || !strcmp(key, "ff_speed")) && v->psx)
		return N_("Super Nintendo games only: PlayStation games use L2 and R2");
	return NULL;
}

/* ---- where things are */

#define VISIBLE 7

static SDL_Rect tab_rect(int scr, const View_* v, int t) {
	int px = (int) ui_px(scr);
	SDL_Rect p = page_panel(scr);
	int h = px * 14, sw = page_shoulder_w(scr, h);
	int x0 = p.x + px * 6 + sw, x1 = p.x + p.w - px * 6 - sw, gap = px * 2;
	int w = (x1 - x0 - gap * (v->nTabs - 1)) / v->nTabs;
	return (SDL_Rect) { x0 + t * (w + gap), p.y + page_head_h(scr), w, h };
}

static SDL_Rect row_rect(int scr, const View_* v, int i) {
	int px = (int) ui_px(scr);
	SDL_Rect t = tab_rect(scr, v, 0);
	return page_row_rect(scr, t.y + t.h + px * 4, page_buttons(scr).back.y - px * 5, VISIBLE, i - v->top);
}

static void keep_in_view(View_* v, int n) {
	if (v->sel >= n) return; /* (Back) */
	if (v->sel < v->top) v->top = v->sel;
	if (v->sel >= v->top + VISIBLE) v->top = v->sel - VISIBLE + 1;
	v->top = SDL_clamp(v->top, 0, SDL_max(0, n - VISIBLE));
}

/* ---- the page */

static void draw(int scr, View_* v, const char* name) {
	int px = (int) ui_px(scr);
	page_begin(scr, name, 0);
	/* the pause menu's pages as tabs, L1 and R1 at their ends */
	int cap = px * 4;
	for (int t = 0; t < v->nTabs; ++t) {
		int w = ui_label_width(scr, px * 4, pageNames[v->tabs[t]]), room = tab_rect(scr, v, t).w - px * 3;
		if (w > room) cap = SDL_min(cap, px * 4 * room / w);
	}
	for (int t = 0; t < v->nTabs; ++t) {
		SDL_Rect r = tab_rect(scr, v, t);
		bool on = t == v->tab;
		ui_key(scr, r, px * 3, on ? KEY_SEL : KEY_PLAIN);
		ui_label(scr, r.x + r.w / 2, r.y + r.h / 2, cap, pageNames[v->tabs[t]], on ? ui_ink_on(ui_key_mid(KEY_SEL)) : PAGE_TEXT);
	}
	page_shoulders(scr, tab_rect(scr, v, 0), tab_rect(scr, v, v->nTabs - 1));

	const Setting* st[ROW_MAX];
	int n = rows(v, v->tabs[v->tab], st);
	const char* note = NULL;
	for (int i = v->top; i < n && i < v->top + VISIBLE; ++i) {
		SDL_Rect r = row_rect(scr, v, i);
		bool on = i == v->sel;
		const char* off = row_off(v, st[i]->key);
		char val[80];
		config_setting_text(&v->game, st[i], val, sizeof(val));
		if (i + 1 < n && i + 1 < v->top + VISIBLE && !on && v->sel != i + 1) page_row_line(scr, r);
		ui_inactive(off != NULL);
		page_row(scr, r, st[i]->label, val, off ? PAGE_DIM : (SDL_Color) { 0 }, on, off ? 0 : PAGE_STEP);
		ui_inactive(false);
		if (has_own(v, st[i])) {
			/* the Game tag after its name, as the pause menu's: in the highlight colour, its
			 * word dark on it (X takes this game's value away) */
			int lc = px * 5, lw = ui_font_width(TF_BOLD, lc, tr(st[i]->label)), tc = px * 3, tw = ui_font_width(TF_BOLD, tc, tr("Game")) + px * 4;
			SDL_Rect tg = { r.x + px * 6 + lw + px * 3, r.y + r.h / 2 - tc, tw, tc * 2 };
			if (tg.x + tg.w < r.x + r.w * 45 / 100) {
				ui_fill_round(scr, tg, ui_accent_color(AC_HI), tc / 2);
				ui_font_text(scr, TF_BOLD, tg.x + tg.w / 2, tg.y + tg.h / 2, tc, "Game", ui_accent_color(AC_HI_INK), 0);
			}
		}
		if (on) note = off ? off : config_setting_note(st[i]);
	}
	if (n > VISIBLE) page_scrollbar(scr, row_rect(scr, v, v->top), row_rect(scr, v, v->top + VISIBLE - 1), v->top, n, VISIBLE);
	if (!n) page_text(scr, tab_rect(scr, v, 0).y + px * 22, tr("Nothing on this page can be set for one game."), PAGE_DIM);
	page_button(scr, page_buttons(scr).back, "Back", v->sel >= n, false, false);
	if (v->sel >= n) note = N_("Changes here are saved for this game only.");
	page_notes(scr, note ? tr(note) : NULL, v->note[0] ? v->note : NULL);
}

/* ---- changing a row */

static void reload_own(View_* v) {
	v->nOwn = config_kv_keys(v->file, 48, v->own);
}

/* this game's own value of a setting taken away: the one for all games again */
static void forget(View_* v, const Setting* st) {
	char lines[2][2][24];
	const char* keys[2];
	int n = config_setting_lines(&v->game, st, lines);
	for (int i = 0; i < n; ++i) keys[i] = lines[i][0];
	config_kv_remove(v->file, n, keys);
	config_setting_copy(&v->game, v->all, st);
	reload_own(v);
}

static void step(View_* v, const Setting* st, int dir) {
	if (row_off(v, st->key)) return;
	if (!config_setting_step(&v->game, st, dir)) return;
	char mine[80], theirs[80];
	config_setting_text(&v->game, st, mine, sizeof(mine));
	config_setting_text(v->all, st, theirs, sizeof(theirs));
	if (!strcmp(mine, theirs)) {
		/* (stepped round to the value for all games: no longer this game's own) */
		bool had = has_own(v, st);
		forget(v, st);
		if (had) snprintf(v->note, sizeof(v->note), "%s", tr("Same as all games again"));
	} else {
		mkdirs(v->all->stateDir);
		write_setting(v->file, gameHeader, &v->game, st);
		reload_own(v);
		v->note[0] = 0;
	}
	fprintf(stderr, "game settings: %s = %s%s\n", st->key, mine, has_own(v, st) ? " (this game's own)" : " (as all games)");
	haptics_tick();
}

void gamesettings_run(Config* cfg, const char* rom, const char* code, const char* name) {
	static View_ v; /* (two Configs: not on the stack) */
	memset(&v, 0, sizeof(v));
	v.all = cfg;
	v.game = *cfg;
	GamePaths gp;
	game_paths(cfg, rom, &gp);
	snprintf(v.file, sizeof(v.file), "%s", gp.settings);
	config_load_game_file(&v.game, v.file);
	reload_own(&v);
	/* which game it is, for its own rows (This game) and what can't be set */
	const MapProfile* prof = profile_find(code);
	const char* title = prof && prof->title ? prof->title : "";
	const char* ext = strrchr(rom, '.');
	v.psx = ext && (!strcasecmp(ext, ".cue") || !strcasecmp(ext, ".chd") || !strcasecmp(ext, ".pbp"));
	const bool dc = ext && !strcasecmp(ext, ".gdi"); /* (a Dreamcast game: its own rows, #171) */
	if (dc) v.psx = true; /* (no rewind or fast-forward hotkeys either: L2 and R2 are its triggers, as in the pause menu) */
	v.fits = prof && prof->native != NATIVE_NONE;
	game_setting_rows(!strcmp(title, "Super Mario World"), !strncmp(title, "Super Mario World 2", 19), ff6_is(code), dc, nScreens >= 2, v.keys, v.n);
	static const int order[] = { PG_THISGAME, PG_SCREENS, PG_LOOK, PG_CONTROLS, PG_FF, PG_SYSTEM };
	const Setting* st[ROW_MAX];
	for (size_t i = 0; i < sizeof(order) / sizeof(*order); ++i)
		if (rows(&v, order[i], st) > 0) v.tabs[v.nTabs++] = order[i];
	if (!v.nTabs) return;
	fprintf(stderr, "game settings: %s (%s), %d of its own\n", name, pageNames[v.tabs[0]], v.nOwn);
	int repeat = 0;
	bool waitRelease = true; /* (the press that opened it) */

	for (;;) {
		if (!ui_events()) break;
		ui_tick();
		ui_read_buttons();
		int scr = ui_touch_screen();
		int n = rows(&v, v.tabs[v.tab], st);
		haptics_menu(HP(HP_GAMEPAGE, 1 + v.tab), v.sel, 0);
		if (waitRelease) {
			waitRelease = btnNow[B_A];
		} else {
			int dTab = btn_pressed(B_R) - btn_pressed(B_L);
			int dy = btn_pressed(B_DOWN) - btn_pressed(B_UP);
			bool held = btnNow[B_DOWN] || btnNow[B_UP];
			if (dy) repeat = 0;
			else if (held && ++repeat > 18 && repeat % 6 == 0) dy = btnNow[B_DOWN] ? 1 : -1;
			int dx = btn_pressed(B_RIGHT) - btn_pressed(B_LEFT);
			bool use = btn_pressed(B_A), clear = btn_pressed(B_X), back = btn_pressed(B_B) || btn_released(B_HOME);
			Pointer p;
			while (ui_next_pointer(&p)) {
				if (p.kind != 1 || p.screen != scr) continue;
				SDL_Point pt = { p.x, p.y };
				SDL_Rect panel = page_panel(scr), bk = page_buttons(scr).back;
				if (SDL_PointInRect(&pt, &bk) || !SDL_PointInRect(&pt, &panel)) back = true;
				for (int t = 0; t < v.nTabs; ++t) {
					SDL_Rect r = tab_rect(scr, &v, t);
					if (SDL_PointInRect(&pt, &r)) dTab = t - v.tab;
				}
				for (int i = v.top; i < n && i < v.top + VISIBLE; ++i) {
					SDL_Rect r = row_rect(scr, &v, i);
					if (!SDL_PointInRect(&pt, &r)) continue;
					/* (a tap on the row steps it; on the value's left part, back) */
					v.sel = i;
					dx = p.x > r.x + r.w / 2 && p.x < r.x + r.w * 3 / 4 ? -1 : 1;
				}
			}
			if (back) break;
			if (dTab) {
				v.tab = (v.tab + dTab + v.nTabs) % v.nTabs, v.sel = 0, v.top = 0, v.note[0] = 0;
				fprintf(stderr, "game settings: page %s\n", pageNames[v.tabs[v.tab]]);
				n = rows(&v, v.tabs[v.tab], st);
			}
			if (dy) {
				/* (greyed-out rows are passed over; past the last, Back) */
				int to = v.sel;
				do to += dy;
				while (to >= 0 && to < n && row_off(&v, st[to]->key));
				if (to >= 0 && to <= n) v.sel = to, v.note[0] = 0;
				keep_in_view(&v, n);
			}
			if (v.sel < n) {
				if (use || dx) step(&v, st[v.sel], dx < 0 ? -1 : 1);
				if (clear && has_own(&v, st[v.sel])) {
					forget(&v, st[v.sel]);
					snprintf(v.note, sizeof(v.note), "%s", tr("Same as all games again"));
					fprintf(stderr, "game settings: %s as all games again\n", st[v.sel]->key);
					haptics_tick();
				}
			} else if (use) {
				break;
			}
		}
		ui_clear();
		draw(scr, &v, name);
		bool own = v.sel < n && has_own(&v, st[v.sel]);
		if (nScreens > 1) {
			if (own) page_other(ui_other_screen(), PH_A, v.sel < n ? N_("Change") : N_("Choose"), PH_B, N_("Back"), PH_X, N_("As all games"), PH_LR, N_("Tabs"), -1);
			else page_other(ui_other_screen(), PH_A, v.sel < n ? N_("Change") : N_("Choose"), PH_B, N_("Back"), PH_LR, N_("Tabs"), -1);
		}
		page_present();
		SDL_Delay(15);
	}
	haptics_tick();
	fprintf(stderr, "game settings: closed\n");
}
