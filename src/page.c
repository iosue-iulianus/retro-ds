#include "page.h"
#include "game.h"
#include "haptics.h"
#include "i18n.h"
#include "textfont.h"
#include "ui.h"

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

const SDL_Color PAGE_TEXT = { 236, 236, 244, 255 };
const SDL_Color PAGE_DIM = { 140, 140, 172, 255 };

/* (library.c's: BACK_W, BACK_H) */
#define BACK_W 40
#define BACK_H 14

static PageHost host;
void page_host(const PageHost* h) {
	host = *h;
}

SDL_Rect page_panel(int scr) {
	SDL_Rect r = screens[scr].rect;
	int m = (int) ui_px(scr) * 2; /* (near the edges: the list's tiles and dock don't show round it) */
	return (SDL_Rect) { m, m, r.w - m * 2, r.h - m * 2 };
}

int page_head_h(int scr) {
	int pad = host.head_pad ? host.head_pad() : -1;
	return (int) ui_px(scr) * (pad < 0 ? 22 : pad);
}

void page_heading(int scr, SDL_Rect p, const char* title, int icon) {
	if (host.head_pad && host.head_pad() >= 0) return;
	int px = (int) ui_px(scr), cap = px * 10;
	/* (the picture before it is two caps wide and half a cap from it: the whole set smaller to fit) */
	int w = ui_label_width(scr, cap, title) + (icon >= 0 ? cap * 5 / 2 : 0), maxW = p.w - px * 12;
	if (w > maxW) cap = cap * maxW / w;
	int tx = p.x + p.w / 2;
	if (icon >= 0) {
		/* the pause menu's picture for the page, before the title */
		int is = cap * 2, gap = cap / 2, tw = ui_label_width(scr, cap, title);
		SDL_Rect ib = { tx - (tw + gap + is) / 2, p.y + px * 11 - is / 2, is, is };
		game_page_icon(scr, icon, ib, ui_theme_light() ? ui_key_ink() : PAGE_TEXT, ui_accent_color(AC_HEADER)); /* (ink on the light theme's pale panel) */
		tx = ib.x + is + gap + tw / 2;
	}
	ui_label(scr, tx, p.y + px * 11, cap, title, PAGE_TEXT);
}

static const char* curTitle;
static int curIcon = -1;
const char* page_title(int* icon) {
	if (icon) *icon = curIcon;
	return curTitle;
}

void page_begin(int scr, const char* title, int icon) {
	curTitle = title, curIcon = icon;
	int px = (int) ui_px(scr);
	SDL_Rect p = page_panel(scr);
	if (host.behind) host.behind(scr);
	ui_dim(scr, 150); /* (enough of the list behind showing for the glass) */
	ui_panel(scr, p, px * 4);
	page_heading(scr, p, title, icon);
}

void page_shoulders(int scr, SDL_Rect first, SDL_Rect last) {
	if (host.shoulders) host.shoulders(scr, false, first, last);
}
void page_shoulders2(int scr, SDL_Rect first, SDL_Rect last) {
	if (host.shoulders) host.shoulders(scr, true, first, last);
}
int page_shoulder_w(int scr, int tabH) {
	return tabH * 9 / 10 + (int) ui_px(scr) * 3;
}

PageButtons page_buttons(int scr) {
	PageButtons b;
	int px = (int) ui_px(scr);
	SDL_Rect p = page_panel(scr);
	int h = px * BACK_H, y = p.y + p.h - px * 5 - h, gap = px * 3;
	b.back = (SDL_Rect) { p.x + px * 6, y, px * BACK_W, h };
	b.next = (SDL_Rect) { p.x + p.w - px * 6 - px * 52, y, px * 52, h };
	int sx = b.back.x + b.back.w + gap;
	b.middle = (SDL_Rect) { sx, y, b.next.x - gap - sx, h };
	return b;
}

void page_button(int scr, SDL_Rect r, const char* label, bool sel, bool lit, bool off) {
	int px = (int) ui_px(scr);
	ui_inactive(off);
	ui_key(scr, r, px * 3, sel ? KEY_SEL : lit ? KEY_LIT : KEY_PLAIN);
	SDL_Color ink = off ? (SDL_Color) { 100, 100, 120, 255 } : lit && !sel ? ui_ink_on(ui_key_mid(KEY_LIT)) : PAGE_TEXT;
	int cap = px * 5, w = ui_label_width(scr, cap, label), room = r.w - px * 6;
	if (w > room && w > 0) cap = SDL_max(cap * room / w, cap * 55 / 100);
	ui_label(scr, r.x + r.w / 2, r.y + r.h / 2, cap, label, ink);
	ui_inactive(false);
}

SDL_Rect page_row_rect(int scr, int top, int bottom, int n, int i) {
	int px = (int) ui_px(scr);
	SDL_Rect p = page_panel(scr);
	int step = SDL_min(px * 18, (bottom - top) / SDL_max(1, n)), h = step - px * 2;
	return (SDL_Rect) { p.x + px * 6, top + i * step, p.w - px * 12, h };
}

void page_row_line(int scr, SDL_Rect r) {
	int px = (int) ui_px(scr);
	ui_group_line(scr, r.x + px * 6, r.y + r.h + px, r.w - px * 12);
}

static int fit(int face, int cap, int maxW, const char* text) {
	int w = ui_font_width(face, cap, text), c = cap;
	if (w > maxW && w > 0) c = (int) ((long long) cap * maxW / w);
	return SDL_max(c, cap * 45 / 100);
}

void page_row(int scr, SDL_Rect r, const char* label, const char* value, SDL_Color vc, bool sel, int arrows) {
	int px = (int) ui_px(scr), ax = r.x + r.w - px * 6;
	if (sel) ui_key(scr, r, px * 3, KEY_SEL);
	int vx = arrows ? ax - px * 8 : ax;
	SDL_Color c = vc.a ? vc : ui_value_color(sel);
	if (sel && vc.a) c = PAGE_TEXT; /* (on the selected key: its own ink) */
	int vcap = value ? fit(TF_BOLD, px * 5, r.w * 55 / 100, tr(value)) : 0;
	int vw = value ? ui_font_width(TF_BOLD, vcap, tr(value)) : 0;
	int lx = r.x + px * 6, room = vx - vw - px * (arrows == PAGE_STEP ? 16 : 8) - lx;
	ui_font_text(scr, TF_BOLD, lx, r.y + r.h / 2, fit(TF_BOLD, px * 5, room, tr(label)), label, PAGE_TEXT, -1);
	if (arrows) ui_font_text(scr, TF_BOLD, ax, r.y + r.h / 2, px * 6, "\u203A", sel ? PAGE_TEXT : PAGE_DIM, 1);
	if (arrows == PAGE_STEP) ui_font_text(scr, TF_BOLD, vx - px * 8 - vw, r.y + r.h / 2, px * 6, "\u2039", sel ? PAGE_TEXT : PAGE_DIM, 1);
	if (value) ui_font_text(scr, TF_BOLD, vx, r.y + r.h / 2, vcap, value, c, 1);
}

void page_scrollbar(int scr, SDL_Rect a, SDL_Rect z, int top, int n, int nv) {
	if (n <= nv) return;
	int px = (int) ui_px(scr);
	SDL_Rect p = page_panel(scr);
	int bw = px * 2, bx = p.x + p.w - px * 4, th = z.y + z.h - a.y;
	ui_fill_round(scr, (SDL_Rect) { bx, a.y, bw, th }, (SDL_Color) { 60, 56, 84, 255 }, px);
	int bh = SDL_max(bw * 3, th * nv / n), by = a.y + (th - bh) * top / SDL_max(1, n - nv);
	ui_fill_round(scr, (SDL_Rect) { bx, by, bw, bh }, ui_value_color(false), px);
}

void page_notes(int scr, const char* t1, const char* t2) {
	int px = (int) ui_px(scr), cap = px * 4;
	SDL_Rect panel = page_panel(scr), back = page_buttons(scr).back;
	int x = back.x + back.w + px * 4, w = panel.x + panel.w - px * 8 - x;
	int gap = t1 && t2 ? px * 3 : 0;
	/* (centred on Back's height, using the room down to the panel's edge: a
	 * longer text, as in German, is set smaller until it fits) */
	int room = 2 * (panel.y + panel.h - px * 4 - (back.y + back.h / 2));
	int h1 = 0, h2 = 0;
	for (int c = cap;; c = c * 9 / 10) {
		cap = c;
		h1 = t1 ? ui_font_wrap_height(TF_BODY, w, cap, t1) : 0;
		h2 = t2 ? ui_font_wrap_height(TF_BODY, w, cap, t2) : 0;
		if (h1 + gap + h2 <= room || c * 100 < px * 4 * 55) break;
	}
	int y = back.y + back.h / 2 - (h1 + gap + h2) / 2;
	if (t1) y = ui_font_wrap(scr, TF_BODY, x, y, w, cap, t1, PAGE_DIM) + gap;
	if (t2) ui_font_wrap(scr, TF_BODY, x, y, w, cap, t2, ui_accent_color(AC_HI));
}

int page_text(int scr, int y, const char* text, SDL_Color c) {
	int px = (int) ui_px(scr);
	SDL_Rect p = page_panel(scr);
	return ui_font_wrap(scr, TF_BODY, p.x + px * 10, y, p.w - px * 20, px * 4, text, c);
}

int page_text_end(int scr, int y, const char* text) {
	int px = (int) ui_px(scr);
	SDL_Rect p = page_panel(scr);
	return y + ui_font_wrap_height(TF_BODY, p.w - px * 20, px * 4, text);
}

static void hints(va_list ap) {
	for (;;) {
		int key = va_arg(ap, int);
		if (key < 0) break;
		const char* word = va_arg(ap, const char*);
		if (host.hint) host.hint(key, word);
	}
}

void page_other(int scr, ...) {
	va_list ap;
	va_start(ap, scr);
	hints(ap);
	va_end(ap);
	if (host.other) host.other(scr);
}

void page_header(int scr, const char* topRight, const char* title, const char* sub, ...) {
	va_list ap;
	va_start(ap, sub);
	hints(ap);
	va_end(ap);
	if (host.header) host.header(scr, topRight, title, sub);
}

SDL_Rect page_pill(int scr, ...) {
	va_list ap;
	va_start(ap, scr);
	hints(ap);
	va_end(ap);
	return host.pill ? host.pill(scr) : (SDL_Rect) { screens[scr].rect.w, screens[scr].rect.h, 0, 0 };
}

int page_pill_tapped(const Pointer* p) {
	return host.tapped ? host.tapped(p) : -1;
}

void page_present(void) {
	const char* sp = ui_script_shot_png();
	if (sp) fprintf(stderr, "script: shot %s %s (a page)\n", sp, ui_screenshot_stacked(sp) ? "saved" : "FAILED");
	ui_present();
}

/* ---------------------------------------------------------------- a question over the page */

SDL_Rect page_question(int scr, const char* title, const char* why, const char* note, int* keysY) {
	int px = (int) ui_px(scr);
	SDL_Rect p = page_panel(scr);
	ui_dim(scr, 170);
	int qw = p.w - px * 20, tw = qw - px * 20;
	int th = (why ? ui_font_wrap_height(TF_BODY, tw, px * 4, why) : 0) + (note ? px * 2 + ui_font_wrap_height(TF_BODY, tw, px * 4, note) : 0);
	int qh = px * 20 + th + px * 8 + px * 16 + px * 14;
	SDL_Rect q = { p.x + px * 10, p.y + p.h / 2 - qh / 2, qw, qh };
	ui_panel(scr, q, px * 4);
	int cap = px * 7, w = ui_label_width(scr, cap, title), room = qw - px * 12;
	if (w > room && w > 0) cap = cap * room / w; /* (a long one smaller, inside the box) */
	ui_label(scr, q.x + q.w / 2, q.y + px * 11, cap, title, PAGE_TEXT);
	int y = q.y + px * 20;
	if (why) y = ui_font_wrap(scr, TF_BODY, q.x + px * 10, y, tw, px * 4, why, PAGE_TEXT);
	if (note) ui_font_wrap(scr, TF_BODY, q.x + px * 10, y + px * 2, tw, px * 4, note, PAGE_DIM);
	*keysY = q.y + px * 20 + th + px * 8;
	return q;
}

static SDL_Rect askKey[PAGE_ASK_KEYS];

/* the box: the title, the question and its note when it has them, the keys side by side, a line under each */
static void ask_draw(int scr, const PageAsk* a, int sel) {
	int px = (int) ui_px(scr), ky;
	SDL_Rect q = page_question(scr, a->title, a->why, a->note, &ky);
	int gap = px * 4, kw = (q.w - px * 12 - gap * (a->n - 1)) / a->n, kh = px * 16;
	for (int k = 0; k < a->n; ++k) {
		askKey[k] = (SDL_Rect) { q.x + px * 6 + k * (kw + gap), ky, kw, kh };
		page_button(scr, askKey[k], a->key[k], sel == k, false, false);
		if (!a->under[k][0]) continue;
		int cap = px * 3, w = ui_font_width(TF_BODY, cap, a->under[k]);
		if (w > kw && w > 0) cap = cap * kw / w;
		ui_font_text(scr, TF_BODY, askKey[k].x + kw / 2, ky + kh + px * 6, cap, a->under[k], PAGE_DIM, 0);
	}
}

int page_ask(const PageAsk* a, void (*behind)(int scr), void (*other)(int scr)) {
	int sel = SDL_clamp(a->sel, 0, a->n - 1), said = -2;
	bool waitRelease = true; /* (the press that asked) */
	const char* about = a->about ? a->about : a->title;
	fprintf(stderr, "asked: %s: %s%s%s%s%s, %s chosen first\n", about, a->key[0], a->n > 1 ? " / " : "", a->n > 1 ? a->key[1] : "", a->n > 2 ? " / " : "",
	        a->n > 2 ? a->key[2] : "", a->key[sel]);
	while (said == -2) {
		if (!ui_events()) return -1;
		ui_tick();
		ui_read_buttons();
		int scr = ui_touch_screen();
		haptics_menu(HP(HP_GAMEPAGE, 9), sel, 0);
		Pointer p;
		while (ui_next_pointer(&p)) {
			if (p.kind != 1 || p.screen != scr || waitRelease) continue;
			SDL_Point pt = { p.x, p.y };
			for (int k = 0; k < a->n; ++k)
				if (SDL_PointInRect(&pt, &askKey[k])) said = sel = k;
		}
		if (waitRelease) {
			waitRelease = btnNow[B_A] || btnNow[B_X];
		} else if (said == -2) {
			if (btn_pressed(B_LEFT) && sel > 0) --sel;
			if (btn_pressed(B_RIGHT) && sel < a->n - 1) ++sel;
			if (btn_pressed(B_A)) said = sel;
			else if (btn_pressed(B_B) || btn_released(B_HOME)) said = -1;
		}
		ui_clear();
		ui_inactive(true); /* (under a question the page can't be used) */
		if (behind) behind(scr);
		else ui_fill(scr, (SDL_Rect) { 0, 0, screens[scr].rect.w, screens[scr].rect.h }, (SDL_Color) { 0, 0, 0, 255 });
		ui_inactive(false);
		if (a->draw) a->draw(scr, a, sel, askKey);
		else ask_draw(scr, a, sel);
		if (nScreens > 1 && other) other(ui_other_screen());
		page_present();
		SDL_Delay(15);
	}
	fprintf(stderr, "asked: %s: %s\n", about, said < 0 ? "no answer" : a->key[said]);
	return said;
}
