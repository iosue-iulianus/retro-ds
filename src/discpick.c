/* Two games' printed discs to choose from: see discpick.h */
#include "discpick.h"
#include "gamepage.h"
#include "gamepic.h"
#include "i18n.h"
#include "page.h"
#include "sgdb.h"
#include "textfont.h"
#include "ui.h"

#include <ctype.h>
#include <math.h>
#include <stdio.h>
#include <string.h>

static SDL_Surface* face[2];     /* the discs' pictures, whole and square */
static SDL_Texture* tex[2][2][2]; /* each made ready at the size it's drawn: in color, dark */
static int madeAt;

/* a disc d pixels across: round, its hole clear, a light line round both; dark: the one that isn't chosen */
static SDL_Surface* disc_cut(const SDL_Surface* from, int d, bool dark) {
	SDL_Surface* s = ui_resample(from, d, d);
	if (!s) return NULL;
	float r = d / 2.f, hole = r * 0.125f, line = SDL_max(1.5f, d / 260.f);
	for (int y = 0; y < d; ++y)
		for (int x = 0; x < d; ++x) {
			Uint8* p = (Uint8*) s->pixels + (size_t) y * s->pitch + x * 4;
			float dx = x + .5f - r, dy = y + .5f - r, at = sqrtf(dx * dx + dy * dy), in = SDL_min(r - at, at - hole);
			float edge = SDL_clamp(line + .5f - in, 0.f, 1.f) * 0.8f, gray = 0.3f * p[0] + 0.59f * p[1] + 0.11f * p[2];
			for (int c = 0; c < 3; ++c) {
				float v = p[c] * p[3] / 255.f + 40 * (1 - p[3] / 255.f); /* (see-through in the player's own .png) */
				v += (205 - v) * edge;
				if (dark) v = (gray + (v - gray) * 0.55f) * 0.32f;
				p[c] = (Uint8) SDL_clamp(v, 0.f, 255.f);
			}
			p[3] = (Uint8) (255 * SDL_clamp(in + .5f, 0.f, 1.f));
		}
	return s;
}

static void drop(void) {
	for (int k = 0; k < 2; ++k)
		for (int dark = 0; dark < 2; ++dark) ui_free_image(tex[k][dark]);
	madeAt = 0;
}

static void make(int d) {
	if (madeAt == d) return;
	drop();
	madeAt = d;
	for (int k = 0; k < 2; ++k)
		for (int dark = 0; dark < 2 && face[k]; ++dark) {
			SDL_Surface* s = disc_cut(face[k], d, dark);
			int w, h;
			if (s) ui_load_surface(s, tex[k][dark], &w, &h, true);
		}
}

static void draw(int scr, const PageAsk* a, int sel, SDL_Rect* keys) {
	int px = (int) ui_px(scr);
	SDL_Rect p = page_panel(scr);
	ui_dim(scr, 170);
	const int head = px * 22, foot = px * 32, gap = px * 9; /* (over the discs, under them, beside and between) */
	int w = p.w - px * 8, d = SDL_min((w - gap * 3) / 2, p.h - px * 4 - head - foot);
	w = SDL_min(w, d * 2 + gap * 5); /* (a wide screen: the box no wider than they need) */
	int h = head + d + foot;
	SDL_Rect q = { p.x + (p.w - w) / 2, p.y + (p.h - h) / 2, w, h };
	ui_panel(scr, q, px * 4);
	ui_label(scr, q.x + w / 2, q.y + px * 11, px * 7, a->title, PAGE_TEXT);
	make(d);
	for (int k = 0; k < 2; ++k) {
		SDL_Rect at = { q.x + w / 2 + (k ? (w - d * 2) / 6 : -(w - d * 2) / 6 - d), q.y + head, d, d };
		bool on = k == sel;
		int ring = SDL_max(3, px);
		keys[k] = (SDL_Rect) { at.x, at.y, d, d + foot - px * 3 };
		if (on) {
			/* (its edge and glow a key's, in the player's Color; the box shows through its hole) */
			SDL_Rect e = { at.x - ring, at.y - ring, d + ring * 2, d + ring * 2 };
			ui_key(scr, e, e.w / 2, KEY_SEL);
			ui_fill_round(scr, (SDL_Rect) { at.x + d * 2 / 5, at.y + d * 2 / 5, d / 5, d / 5 }, ui_theme_light() ? (SDL_Color) { 250, 250, 253, 255 } : (SDL_Color) { 22, 22, 30, 255 }, d / 10);
		}
		ui_image(scr, tex[k][!on], d, d, "stretch", &at);
		int cx = at.x + d / 2, y = at.y + d;
		char name[64];
		snprintf(name, sizeof(name), "%s", a->key[k]);
		for (char* c = name; *c; ++c) *c = (char) toupper((unsigned char) *c);
		ui_font_text(scr, TF_BOLD, cx, y + px * 11, px * 8, name, on ? PAGE_TEXT : PAGE_DIM, 0);
		int cap = px * 7 / 2, tw = ui_font_width(TF_BODY, cap, a->under[k]);
		if (tw > d && tw > 0) cap = cap * d / tw;
		ui_font_text(scr, TF_BODY, cx, y + px * 23, cap, a->under[k], PAGE_DIM, 0);
	}
}

int disc_pick(const Config* cfg, const DiscSet* s, const char* about, const char* code, void (*behind)(int scr), void (*other)(int scr)) {
	PageAsk a = { .title = discset_title(s), .about = about, .n = 2, .sel = discset_in(cfg, s) - 1, .draw = draw };
	char logo[1100] = "", dc[16];
	bool own[2];
	if (!cfg->sgdbOn || !sgdb_logo_file(code, logo, sizeof(logo))) ui_logo_source(cfg, s->path[0], code, logo, sizeof(logo));
	for (int k = 0; k < 2; ++k) face[k] = gamepic_load(discset_code(s, k + 1, dc), s->path[k], logo, &own[k]);
	/* (never a real one beside a made one: both made of its logo, the names tell them apart) */
	for (int k = 0; k < 2; ++k)
		if (own[k] && !own[!k]) SDL_FreeSurface(face[k]), face[k] = gamepic_load("", s->path[k], logo, &own[k]), own[k] = false;
	fprintf(stderr, "discs: %s\n", own[0] && own[1] ? "their own pictures" : "made of the game's logo, both");
	for (int k = 0; k < 2; ++k) {
		time_t when;
		discset_name(s, k + 1, a.key[k], sizeof(a.key[k]));
		if (discset_played(cfg, s->path[k], &when)) gamepage_when(when, a.under[k], sizeof(a.under[k]));
		else snprintf(a.under[k], sizeof(a.under[k]), "%s", tr("Not started yet"));
	}
	int k = page_ask(&a, behind, other);
	drop();
	for (int i = 0; i < 2; ++i) SDL_FreeSurface(face[i]), face[i] = NULL;
	return k < 0 ? 0 : k + 1;
}
