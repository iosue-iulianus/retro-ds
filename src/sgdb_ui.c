/* SteamGridDB's picker (issue #37), on the game list's touch screen: Y on
 * the game list. Four tabs: Heroes and Logos (each a grid of SteamGridDB's
 * thumbnails, the one in use marked; the first tile is none, or the logo
 * pulled from the game itself), Layout (this game's own art layout, logo
 * position and size, RetroDS's logo and save-state picture, each as in
 * Settings or its own) and Search (SteamGridDB's games by name, for when
 * RetroDS matched the wrong one or none). L1 and R1 (their keys at either
 * end of the tabs, #107) or a tap switch tabs, the D-pad moves (and on
 * Layout, left and right change), A or a tap chooses, B or Back (bottom
 * left) closes. */
#include "sgdb.h"
#include "haptics.h"

#include "brand.h"
#include "i18n.h"
#include "ui.h"
#ifdef __ANDROID__
#include "android.h"
#endif

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define C_BG ui_accent_color(AC_BG)
#define C_HEADER ui_accent_color(AC_HEADER)
#define C_GOLD ui_accent_color(AC_HI)
static const SDL_Color C_TEXT = { 236, 236, 244, 255 };
static const SDL_Color C_DIM = { 140, 140, 172, 255 };

enum { TAB_HEROES, TAB_LOGOS, TAB_LAYOUT, TAB_SEARCH, TABS };
#define TEXT_SEARCH 2 /* (android_text_dialog's id) */

typedef struct {
	SDL_Texture* tex[2];
	int w, h;
	int state; /* 0 not asked, 1 asked, 2 shown, 3 couldn't be read */
	char path[1100];
} Thumb;

static struct {
	bool open;
	const Config* cfg;
	char code[16], name[160], query[256];
	int tab;
	int sel;        /* the tile, or on Search: 0 the search key, 1.. the results */
	int scroll;     /* the content's, in pixels */
	bool pressed, dragging;
	int pressY, pressScroll;
	SgdbArt art[SGDB_KINDS][50];
	int nArt[SGDB_KINDS], artState[SGDB_KINDS];
	Thumb thumbs[SGDB_KINDS][50];
	SgdbGame found[50];
	int nFound, foundState;
	char term[256];
	bool typing;      /* desktop: the search being typed */
	bool dialog;      /* Android: the search dialog is up */
	bool placed[SGDB_KINDS]; /* the cursor put on the one in use, once its list came */
	/* the game's record (art.cfg), read again only when sgdb.c has news */
	bool has;
	int mid, chosen[SGDB_KINDS];
	char matched[128];
	unsigned seen;    /* sgdb_generation() last read */
} P;

/* the L1 and R1 keys at either end of the tabs (#107), as the pause menu's tab bar has them */
static SDL_Texture* shoulderTex[2][2];
static int shoulderW, shoulderH;

static void free_thumbs(void) {
	for (int k = 0; k < SGDB_KINDS; ++k)
		for (int i = 0; i < 50; ++i) {
			ui_free_image(P.thumbs[k][i].tex);
			memset(&P.thumbs[k][i], 0, sizeof(P.thumbs[k][i]));
		}
}

bool sgdb_picker_is_open(void) {
	return P.open;
}

bool sgdb_picker_where(int* tab, int* item) {
	*tab = P.tab, *item = P.sel;
	return P.open;
}

bool sgdb_picker_on_setting(void) {
	return P.open && P.tab == TAB_LAYOUT;
}

static void refresh(void) {
	for (int k = 0; k < SGDB_KINDS; ++k) {
		P.nArt[k] = sgdb_list_get(k, P.art[k], 50, &P.artState[k]);
		for (int i = 0; i < P.nArt[k]; ++i) {
			Thumb* t = &P.thumbs[k][i];
			if (strcmp(t->path, P.art[k][i].thumb)) {
				ui_free_image(t->tex);
				memset(t, 0, sizeof(*t));
				snprintf(t->path, sizeof(t->path), "%s", P.art[k][i].thumb);
			}
		}
	}
	P.nFound = sgdb_search_get(P.found, 50, &P.foundState);
	P.has = sgdb_game_of(P.code, &P.mid, P.matched, sizeof(P.matched));
	for (int k = 0; k < SGDB_KINDS; ++k) P.chosen[k] = sgdb_chosen(P.code, k);
}

static void start_search(const char* term) {
	snprintf(P.term, sizeof(P.term), "%s", term);
	if (term[0]) sgdb_search(term);
	P.sel = 1, P.scroll = 0;
}

void sgdb_picker_open(const Config* cfg, const char* code, const char* gameName, const char* query) {
	free_thumbs();
	memset(&P, 0, sizeof(P));
	P.open = true;
	P.cfg = cfg;
	snprintf(P.code, sizeof(P.code), "%s", code);
	snprintf(P.name, sizeof(P.name), "%s", gameName);
	snprintf(P.query, sizeof(P.query), "%s", query);
	if (sgdb_game_of(code, NULL, NULL, 0)) {
		sgdb_list(code, SGDB_HEROES);
		sgdb_list(code, SGDB_LOGOS);
		P.tab = TAB_HEROES;
	} else {
		/* no match (yet): its name searched for straight away */
		P.tab = TAB_SEARCH;
		start_search(query);
	}
	refresh();
	P.seen = sgdb_generation();
}

void sgdb_picker_textures_free(void) {
	ui_free_image(shoulderTex[0]);
	ui_free_image(shoulderTex[1]);
}

static void close_picker(void) {
	if (P.typing) ui_text_entry(false, NULL);
	sgdb_list_close();
	free_thumbs();
	ui_free_image(shoulderTex[0]);
	ui_free_image(shoulderTex[1]);
	P.open = false;
}

/* ---------------------------------------------------------------- geometry */

typedef struct {
	SDL_Rect panel, head, tabs[TABS], content, credit, back;
	SDL_Rect shoulder[2]; /* the L1 and R1 keys, left of the first tab and right of the last */
	int px, cols, tileW, tileH, gap, rowH;
} Geom;

static Geom geom(int scr) {
	Geom g;
	SDL_Rect r = screens[scr].rect;
	int px = g.px = SDL_max(1, (int) ui_px(scr));
	int m = px * 2; /* (near the edges: the list behind doesn't show round it) */
	g.panel = (SDL_Rect) { m, m, r.w - m * 2, r.h - m * 2 };
	int in = px * 5, x = g.panel.x + in, w = g.panel.w - in * 2;
	g.head = (SDL_Rect) { x, g.panel.y + in, w, px * 12 };
	/* the tabs between the L1 and R1 keys (25:16, 9/10 of the tabs' height wide) */
	int ty = g.head.y + g.head.h + px * 3, th = px * 16, tg = px * 3, sw = th * 9 / 10, sh = sw * 16 / 25;
	int tx = x + sw + tg, tw = (w - (sw + tg) * 2 - tg * (TABS - 1)) / TABS;
	for (int i = 0; i < TABS; ++i) g.tabs[i] = (SDL_Rect) { tx + i * (tw + tg), ty, tw, th };
	g.shoulder[0] = (SDL_Rect) { x, ty + (th - sh) / 2, sw, sh };
	g.shoulder[1] = (SDL_Rect) { g.tabs[TABS - 1].x + tw + tg, ty + (th - sh) / 2, sw, sh };
	/* Back at the bottom left, as on every Settings page (#107), the credit to its right */
	g.back = (SDL_Rect) { x, g.panel.y + g.panel.h - in - px * 14, px * 40, px * 14 };
	g.credit = (SDL_Rect) { g.back.x + g.back.w + px * 4, g.back.y, w - g.back.w - px * 4, g.back.h };
	int cy = ty + th + px * 4;
	g.content = (SDL_Rect) { x, cy, w, g.back.y - px * 4 - cy };
	g.gap = px * 3;
	if (P.tab == TAB_HEROES) {
		g.cols = 2;
		g.tileW = (w - g.gap) / 2;
		g.tileH = g.tileW * 620 / 1920;
	} else if (P.tab == TAB_LOGOS) {
		g.cols = 3;
		g.tileW = (w - g.gap * 2) / 3;
		g.tileH = px * 30;
	} else {
		g.cols = 1;
		g.tileW = w;
		g.tileH = P.tab == TAB_LAYOUT ? px * 13 : px * 15; /* (Layout's six rows fit without scrolling) */
	}
	g.rowH = g.tileH + g.gap;
	return g;
}

/* items on the tab: tiles (the first is none / the usual logo) or the search key and results */
static int count(void) {
	if (P.tab == TAB_SEARCH) return 1 + P.nFound;
	if (P.tab == TAB_LAYOUT) return SGDB_LOOK_KEYS;
	return 1 + P.nArt[P.tab];
}

static SDL_Rect item_rect(const Geom* g, int i) {
	int row = i / g->cols, col = i % g->cols;
	return (SDL_Rect) { g->content.x + col * (g->tileW + g->gap), g->content.y + row * g->rowH - P.scroll, g->tileW, g->tileH };
}

static int max_scroll(const Geom* g) {
	int rows = (count() + g->cols - 1) / g->cols;
	return SDL_max(0, rows * g->rowH - g->gap - g->content.h);
}

static void keep_visible(const Geom* g) {
	SDL_Rect t = item_rect(g, P.sel);
	if (t.y < g->content.y) P.scroll -= g->content.y - t.y;
	if (t.y + t.h > g->content.y + g->content.h) P.scroll += t.y + t.h - (g->content.y + g->content.h);
	P.scroll = SDL_clamp(P.scroll, 0, max_scroll(g));
}

/* ---------------------------------------------------------------- actions */

static void set_tab(int t) {
	P.tab = (t + TABS) % TABS;
	P.sel = 0, P.scroll = 0;
	if (P.tab < SGDB_KINDS && P.artState[P.tab] == SGDB_IDLE && sgdb_game_of(P.code, NULL, NULL, 0)) sgdb_list(P.code, P.tab);
}

static void open_search(void) {
#ifdef __ANDROID__
	if (android_text_dialog(TEXT_SEARCH, tr("Search SteamGridDB"), tr("The game's name, as SteamGridDB knows it."), tr("Name"), P.term[0] ? P.term : P.query,
	                        false))
		P.dialog = true;
#else
	P.typing = true;
	ui_text_entry(true, P.term[0] ? P.term : P.query);
#endif
}

/* the Layout tab's row i: its choice now (0: as in Settings, else the
 * setting's choice + 1), and how many there are */
static int look_index(int i, const Setting** out, int* n) {
	const Setting* st = config_setting(sgdbLookKeys[i]);
	*out = st;
	*n = st ? st->nChoices + 1 : 1;
	char v[40];
	if (!st || !sgdb_look_get(P.code, sgdbLookKeys[i], v, sizeof(v))) return 0;
	for (int c = 0; c < st->nChoices; ++c)
		if (!strcmp(st->choices[c].value, v)) return c + 1;
	return 0;
}

static void look_step(int i, int dir) {
	const Setting* st;
	int n, at = look_index(i, &st, &n);
	if (!st) return;
	at = (at + dir + n) % n;
	sgdb_look_set(P.code, sgdbLookKeys[i], at ? st->choices[at - 1].value : "");
	haptics_tick(); /* (a value stepped, #109) */
}

static void activate(int i) {
	if (P.tab == TAB_LAYOUT) {
		look_step(i, 1);
		return;
	}
	if (P.tab == TAB_SEARCH) {
		if (i == 0) { /* (after a failed search too: its box again) */
			open_search();
		} else if (i - 1 < P.nFound) {
			const SgdbGame* g = &P.found[i - 1];
			sgdb_set_game(P.code, g->id, g->name);
			sgdb_list(P.code, SGDB_HEROES);
			sgdb_list(P.code, SGDB_LOGOS);
			free_thumbs();
			P.tab = TAB_HEROES, P.sel = 1, P.scroll = 0;
			P.placed[SGDB_HEROES] = P.placed[SGDB_LOGOS] = false;
		}
		return;
	}
	int kind = P.tab;
	if (P.artState[kind] == SGDB_FAILED && P.has) {
		/* (the list didn't come: asked for again) */
		sgdb_list(P.code, kind);
		return;
	}
	if (i == 0) sgdb_choose(P.code, kind, -1);
	else if (i - 1 < P.nArt[kind] && P.art[kind][i - 1].id != P.chosen[kind]) sgdb_choose(P.code, kind, P.art[kind][i - 1].id);
}

bool sgdb_picker_input(int ls) {
	if (!P.open) return false;
	if (sgdb_generation() != P.seen) P.seen = sgdb_generation(), refresh();
	Geom g = geom(ls);
	/* the search being typed (desktop) or in its dialog (Android) */
	if (P.typing) {
		int d = ui_text_done();
		if (d) {
			P.typing = false;
			char term[256];
			snprintf(term, sizeof(term), "%s", ui_text_typed());
			ui_text_entry(false, NULL);
			if (d > 0) start_search(term);
		}
		Pointer p;
		while (ui_next_pointer(&p)) {
		}
		return true;
	}
#ifdef __ANDROID__
	if (P.dialog) {
		char term[256];
		int st = android_take_text(TEXT_SEARCH, term, sizeof(term));
		if (st) P.dialog = false;
		if (st > 0 && term[0]) start_search(term);
		Pointer p;
		while (ui_next_pointer(&p)) {
		}
		return true;
	}
#endif
	int n = count();
	if (btn_pressed(B_B) || btn_released(B_HOME)) {
		close_picker();
		return false;
	}
	if (btn_pressed(B_L)) set_tab(P.tab - 1);
	if (btn_pressed(B_R)) set_tab(P.tab + 1);
	g = geom(ls);
	n = count();
	if (P.tab < SGDB_KINDS && !P.placed[P.tab] && P.artState[P.tab] == SGDB_READY) {
		/* (the list came: the cursor on the one in use) */
		P.placed[P.tab] = true;
		int chosen = P.chosen[P.tab];
		for (int i = 0; i < P.nArt[P.tab]; ++i)
			if (P.art[P.tab][i].id == chosen) P.sel = i + 1;
		keep_visible(&g);
	}
	int dir = 0;
	if (P.tab == TAB_LAYOUT && (btn_pressed(B_RIGHT) || btn_pressed(B_LEFT))) {
		look_step(P.sel, btn_pressed(B_RIGHT) ? 1 : -1);
	} else {
		if (btn_pressed(B_RIGHT)) dir = 1;
		if (btn_pressed(B_LEFT)) dir = -1;
	}
	if (btn_pressed(B_DOWN)) dir = g.cols;
	if (btn_pressed(B_UP)) dir = -g.cols;
	if (dir) {
		P.sel = SDL_clamp(P.sel + dir, 0, n - 1);
		keep_visible(&g);
	}
	if (btn_pressed(B_A) || btn_pressed(B_START)) activate(P.sel);
	Pointer p;
	while (ui_next_pointer(&p)) {
		if (p.screen != ls) continue;
		SDL_Point pt = { p.x, p.y };
		if (p.kind == 1) {
			if (SDL_PointInRect(&pt, &g.back) || !SDL_PointInRect(&pt, &g.panel)) {
				close_picker();
				return false;
			}
			for (int t = 0; t < TABS; ++t)
				if (SDL_PointInRect(&pt, &g.tabs[t])) set_tab(t), g = geom(ls), n = count();
			if (SDL_PointInRect(&pt, &g.content)) P.pressed = true, P.dragging = false, P.pressY = p.y, P.pressScroll = P.scroll;
		} else if (p.kind == 3 && P.pressed) {
			if (abs(p.y - P.pressY) > g.px * 4) P.dragging = true;
			if (P.dragging) P.scroll = SDL_clamp(P.pressScroll - (p.y - P.pressY), 0, max_scroll(&g));
		} else if (p.kind == 2 && P.pressed) {
			P.pressed = false;
			if (P.dragging || !SDL_PointInRect(&pt, &g.content)) continue;
			for (int i = 0; i < n; ++i) {
				SDL_Rect t = item_rect(&g, i);
				if (!SDL_PointInRect(&pt, &t)) continue;
				P.sel = i;
				/* (on Layout, the value's left part steps back, as in Settings) */
				if (P.tab == TAB_LAYOUT && pt.x > t.x + t.w * 45 / 100 && pt.x < t.x + t.w * 60 / 100) look_step(i, -1);
				else activate(i);
			}
		}
	}
	return P.open;
}

/* ---------------------------------------------------------------- drawing */

static void fit_line(char* out, size_t n, int font, int cap, const char* s, int maxW) {
	snprintf(out, n, "%s", s);
	if (ui_font_width(font, cap, out) <= maxW) return;
	size_t k = strlen(out);
	while (k > 0) {
		do --k; while (k > 0 && ((unsigned char) out[k] & 0xC0) == 0x80);
		snprintf(out, n, "%.*s...", (int) k, s);
		if (ui_font_width(font, cap, out) <= maxW) return;
	}
}

/* a thumbnail, asked for when its tile is on screen, shown when decoded */
static void draw_thumb(int scr, int kind, int i, SDL_Rect a) {
	Thumb* t = &P.thumbs[kind][i];
	if (!t->path[0]) return;
	if (t->state == 0) {
		sgdb_load(t->path, kind == SGDB_HEROES ? 640 : 420, kind == SGDB_HEROES ? 0 : 200);
		t->state = 1;
	}
	if (t->state == 1) {
		SDL_Surface* s = sgdb_take(t->path, kind == SGDB_HEROES ? 640 : 420, kind == SGDB_HEROES ? 0 : 200);
		if (s) t->state = ui_load_surface(s, t->tex, &t->w, &t->h, true) ? 2 : 3;
		else if (sgdb_failed(t->path, kind == SGDB_HEROES ? 640 : 420, kind == SGDB_HEROES ? 0 : 200)) t->state = 3;
	}
	if (t->state != 2) return;
	int w = a.w, h = t->h * a.w / t->w;
	if (h > a.h) h = a.h, w = t->w * a.h / t->h;
	SDL_Rect d = { a.x + (a.w - w) / 2, a.y + (a.h - h) / 2, w, h };
	ui_image(scr, t->tex, t->w, t->h, "stretch", &d);
}

void sgdb_picker_draw(int scr) {
	if (!P.open) return;
	Geom g = geom(scr);
	int px = g.px;
	ui_dim(scr, 150); /* (enough of the list behind showing for the glass) */
	ui_panel(scr, g.panel, px * 4);
	SDL_Color text = ui_theme_light() ? ui_key_ink() : C_TEXT;

	/* the heading: the game, and the SteamGridDB game it's matched to */
	if (sgdb_generation() != P.seen) P.seen = sgdb_generation(), refresh();
	char line[400];
	bool has = P.has;
	int mid = P.mid;
	if (has) snprintf(line, sizeof(line), tr("SteamGridDB: %s"), P.matched);
	else snprintf(line, sizeof(line), "%s", tr("Not matched on SteamGridDB yet"));
	int rw = SDL_min(ui_font_width(TF_BODY, px * 4, line), g.head.w / 2);
	char fitted[400];
	fit_line(fitted, sizeof(fitted), TF_BODY, px * 4, line, rw);
	ui_font_text(scr, TF_BODY, g.head.x + g.head.w, g.head.y + g.head.h / 2, px * 4, fitted, C_DIM, 1);
	fit_line(line, sizeof(line), TF_BOLD, px * 6, P.name, g.head.w - rw - px * 6);
	ui_font_text(scr, TF_BOLD, g.head.x, g.head.y + g.head.h / 2, px * 6, line, text, -1);

	static const char* const tabName[TABS] = { N_("Heroes"), N_("Logos"), N_("Layout"), N_("Search") };
	/* (the names at one size, the longest one's when it must be set smaller) */
	int tabCap = px * 5;
	for (int t = 0; t < TABS; ++t) {
		int tw = ui_font_width(TF_BOLD, px * 5, tr(tabName[t])), room = g.tabs[t].w - px * 4;
		if (tw > room && tw > 0) tabCap = SDL_min(tabCap, SDL_max(px * 5 * room / tw, px * 5 * 45 / 100));
	}
	for (int t = 0; t < TABS; ++t) {
		ui_key(scr, g.tabs[t], px * 3, t == P.tab ? KEY_SEL : KEY_PLAIN);
		ui_label(scr, g.tabs[t].x + g.tabs[t].w / 2, g.tabs[t].y + g.tabs[t].h / 2, tabCap, tabName[t], t == P.tab ? ui_ink_on(ui_key_mid(KEY_SEL)) : text);
	}
	for (int k = 0; k < 2; ++k) {
		/* (the pause menu's art; in the light theme the key light grey, where a white one is lost on the white panel) */
		int id = k ? BRAND_BTN_R1 : BRAND_BTN_L1;
		if (!shoulderTex[k][0] && !shoulderTex[k][1]) {
			if (ui_theme_light()) ui_load_brand_inked(id, ui_key_mid(KEY_PLAIN), (SDL_Color) { 16, 32, 96, 255 }, shoulderTex[k], &shoulderW, &shoulderH);
			else ui_load_brand(id, shoulderTex[k], &shoulderW, &shoulderH);
		}
		if (shoulderTex[k][0] || shoulderTex[k][1]) ui_image(scr, shoulderTex[k], shoulderW, shoulderH, "stretch", &g.shoulder[k]);
	}

	/* the tab's items */
	SDL_Rect clip = { g.content.x + screens[scr].rect.x, g.content.y + screens[scr].rect.y, g.content.w, g.content.h }; /* (ui_clip's are the window's) */
	ui_clip(scr, &clip);
	int n = count();
	const char* status = NULL;
	char problem[200];
	sgdb_problem(problem, sizeof(problem));
	if (P.tab == TAB_LAYOUT) {
		for (int i = 0; i < n; ++i) {
			SDL_Rect t = item_rect(&g, i);
			if (t.y + t.h < g.content.y || t.y > g.content.y + g.content.h) continue;
			/* (rows as text, a faint line between them, the selected one a key) */
			if (i == P.sel) ui_key(scr, t, px * 3, KEY_SEL);
			if (i + 1 < n && i != P.sel && i + 1 != P.sel) ui_group_line(scr, t.x + px * 6, t.y + t.h + g.gap / 2, t.w - px * 12);
			SDL_Color ink = i == P.sel ? ui_ink_on(ui_key_mid(KEY_SEL)) : text;
			const Setting* st;
			int nc, at = look_index(i, &st, &nc);
			if (!st) continue;
			char val[120], cur[60];
			if (at) {
				snprintf(val, sizeof(val), "%s", tr(st->choices[at - 1].label));
			} else {
				config_setting_text(P.cfg, st, cur, sizeof(cur));
				snprintf(val, sizeof(val), tr("Default (%s)"), cur);
			}
			int ax = t.x + t.w - px * 6, vw = ui_font_width(TF_BOLD, px * 5, val);
			ui_font_text(scr, TF_BOLD, t.x + px * 6, t.y + t.h / 2, px * 5, st->label, ink, -1);
			ui_font_text(scr, TF_BOLD, ax, t.y + t.h / 2, px * 6, "›", ink, 1);
			ui_font_text(scr, TF_BOLD, ax - px * 8, t.y + t.h / 2, px * 5, val, at ? ui_value_color(i == P.sel) : (i == P.sel ? ink : C_DIM), 1);
			ui_font_text(scr, TF_BOLD, ax - px * 16 - vw, t.y + t.h / 2, px * 6, "‹", ink, 1);
		}
		status = N_("For this game only. Default follows Settings > Look and Feel.");
	} else if (P.tab == TAB_SEARCH) {
		for (int i = 0; i < n; ++i) {
			SDL_Rect t = item_rect(&g, i);
			if (t.y + t.h < g.content.y || t.y > g.content.y + g.content.h) continue;
			/* (the search box a key; the results as text, a faint line between
			 * them, the selected one a key) */
			if (i == 0 || i == P.sel) ui_key(scr, t, px * 3, i == P.sel ? KEY_SEL : KEY_PLAIN);
			if (i > 0 && i + 1 < n && i != P.sel && i + 1 != P.sel) ui_group_line(scr, t.x + px * 6, t.y + t.h + g.gap / 2, t.w - px * 12);
			SDL_Color ink = i == P.sel ? ui_ink_on(ui_key_mid(KEY_SEL)) : text;
			if (i == 0) {
				const char* shown = P.typing ? ui_text_typed() : P.term;
				if (P.typing) snprintf(line, sizeof(line), "%s|", shown);
				else if (shown[0]) snprintf(line, sizeof(line), tr("Search: %s"), shown);
				else snprintf(line, sizeof(line), "%s", tr("Search SteamGridDB..."));
				fit_line(fitted, sizeof(fitted), TF_BOLD, px * 5, line, t.w - px * 12);
				ui_font_text(scr, TF_BOLD, t.x + px * 6, t.y + t.h / 2, px * 5, fitted, ink, -1);
				continue;
			}
			const SgdbGame* sg = &P.found[i - 1];
			char year[16] = "";
			if (sg->year) snprintf(year, sizeof(year), "%d", sg->year);
			int yw = year[0] ? ui_font_width(TF_BODY, px * 4, year) + px * 6 : 0;
			bool cur = has && sg->id == mid;
			int mw = cur ? ui_font_width(TF_BODY, px * 4, tr("In use")) + px * 6 : 0;
			fit_line(fitted, sizeof(fitted), TF_BOLD, px * 5, sg->name, t.w - px * 12 - yw - mw);
			ui_font_text(scr, TF_BOLD, t.x + px * 6, t.y + t.h / 2, px * 5, fitted, ink, -1);
			if (year[0]) ui_font_text(scr, TF_BODY, t.x + t.w - px * 6 - mw, t.y + t.h / 2, px * 4, year, i == P.sel ? ink : C_DIM, 1);
			if (cur) ui_font_text(scr, TF_BODY, t.x + t.w - px * 6, t.y + t.h / 2, px * 4, "In use", C_GOLD, 1);
		}
		if (P.typing) status = N_("Type the name, then Enter (Escape to cancel).");
		else if (P.foundState == SGDB_BUSY) status = N_("Searching...");
		else if (P.foundState == SGDB_FAILED) {
			snprintf(line, sizeof(line), "%s %s", problem[0] ? tr(problem) : tr("The search didn't work."), strcmp(problem, SGDB_KEY_REFUSED) ? tr("A: try again.") : "");
			status = line;
		}
		else if (P.foundState == SGDB_READY && !P.nFound) status = N_("Nothing found by that name.");
		else if (P.foundState == SGDB_READY) status = N_("Choose the game: its art is looked up again.");
	} else {
		int kind = P.tab, chosen = P.chosen[kind];
		for (int i = 0; i < n; ++i) {
			SDL_Rect t = item_rect(&g, i);
			if (t.y + t.h < g.content.y || t.y > g.content.y + g.content.h) continue;
			bool inUse = i == 0 ? chosen <= 0 : P.art[kind][i - 1].id == chosen;
			ui_key(scr, t, px * 3, i == P.sel ? KEY_SEL : KEY_PLAIN);
			SDL_Rect in = { t.x + px * 2, t.y + px * 2, t.w - px * 4, t.h - px * 4 };
			if (i == 0) {
				ui_label(scr, t.x + t.w / 2, t.y + t.h / 2, px * 5, kind == SGDB_HEROES ? "No art" : "The game's own logo", i == P.sel ? ui_ink_on(ui_key_mid(KEY_SEL)) : text);
			} else {
				if (kind == SGDB_HEROES) ui_fill(scr, in, (SDL_Color) { 0, 0, 0, 255 });
				draw_thumb(scr, kind, i - 1, in);
			}
			if (inUse) {
				/* the one in use: a tag in its corner */
				int cap = px * 3, tw = ui_font_width(TF_BOLD, cap, tr("In use")) + px * 5, tagH = px * 8;
				SDL_Rect tag = { t.x + t.w - tw - px * 3, t.y + px * 3, tw, tagH };
				SDL_Color gold = C_GOLD;
				ui_fill_round(scr, tag, gold, tagH / 2);
				ui_font_text(scr, TF_BOLD, tag.x + tag.w / 2, tag.y + tag.h / 2, cap, "In use", ui_ink_on(gold), 0);
			}
		}
		if (!has) status = N_("Not matched on SteamGridDB: find the game on the Search tab.");
		else if (P.artState[kind] == SGDB_BUSY) status = N_("Looking on SteamGridDB...");
		else if (P.artState[kind] == SGDB_FAILED) {
			snprintf(line, sizeof(line), "%s %s", problem[0] ? tr(problem) : tr("SteamGridDB didn't answer."), strcmp(problem, SGDB_KEY_REFUSED) ? tr("A: try again.") : "");
			status = line;
		}
		else if (P.artState[kind] == SGDB_READY && !P.nArt[kind]) status = kind == SGDB_HEROES ? N_("No heroes for this game on SteamGridDB.") : N_("No logos for this game on SteamGridDB.");
	}
	ui_clip(scr, NULL);

	/* the credit, or what's happening */
	char prog[160];
	if (sgdb_progress(P.code, prog, sizeof(prog))) status = prog;
	else if (sgdb_busy(P.code)) status = N_("Downloading...");
	if (!status && P.tab < SGDB_KINDS && P.sel > 0 && P.sel - 1 < P.nArt[P.tab] && P.art[P.tab][P.sel - 1].author[0]) {
		snprintf(line, sizeof(line), tr("By %s, from SteamGridDB (steamgriddb.com)"), P.art[P.tab][P.sel - 1].author);
		status = line;
	}
	if (!status) status = N_("Art from SteamGridDB (steamgriddb.com), by its contributors.");
	fit_line(fitted, sizeof(fitted), TF_BODY, px * 4, tr(status), g.credit.w);
	ui_font_text(scr, TF_BODY, g.credit.x, g.credit.y + g.credit.h / 2, px * 4, fitted, C_DIM, -1);

	ui_key(scr, g.back, px * 3, KEY_PLAIN);
	ui_label(scr, g.back.x + g.back.w / 2, g.back.y + g.back.h / 2, px * 5, "Back", text);
	(void) C_BG;
}
