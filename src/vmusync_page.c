#include "vmusync_page.h"

#include "gamepage.h"
#include "i18n.h"
#include "page.h"
#include "textfont.h"
#include "ui.h"
#include "vmucard.h"
#include "vmusync.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define MAX_ROWS 64
#define MAX_SAVES 24
enum { DUO, PRO }; /* the two sides */
enum { LAYOUT_LIST, LAYOUT_SCREENS };

typedef struct {
	VmuSyncGame g;
	char id[16], key[24];       /* its VMU Pro id ("MK51117"), its card's record ("MK51117-1") */
	uint8_t* data[2];           /* each side's card (NULL: none there) */
	size_t len[2];
	VmuCard* card[2];
	VmuSide side[2];
	VmuSyncAction act;
	bool never;                 /* never synced (no record) */
	bool chosen;                /* the player chose the way (it asked) */
	SDL_Texture* icon[2][MAX_SAVES][2];
	bool hasIcon[2][MAX_SAVES];
} Row;

static Row* rows;
static int nRows, sel, top, layout;
static bool shown, asking;
static int askSel;
static char address[64], status[200];
/* where the last draw put things, for touches */
static SDL_Rect rowRect[MAX_ROWS], syncRect, backRect, askRect[3];

/* ---------------------------------------------------------------- the test's staging */

static const char* test_value(const char* name, char* out, size_t n) {
	const char* e = getenv("RETRODS_VMUSYNC");
	if (!e) return NULL;
	size_t k = strlen(name);
	for (const char* p = e; *p;) {
		const char* end = strchr(p, ';');
		size_t len = end ? (size_t) (end - p) : strlen(p);
		if (len > k && !strncmp(p, name, k) && p[k] == '=') {
			snprintf(out, n, "%.*s", (int) (len - k - 1), p + k + 1);
			return out;
		}
		p += len + (end ? 1 : 0);
	}
	return NULL;
}

bool vmusync_page_test(void) {
	return getenv("RETRODS_VMUSYNC") && getenv("RETRODS_VMUSYNC")[0];
}

const char* vmusync_page_test_duo(void) {
	static char d[1024];
	return test_value("duo", d, sizeof(d));
}

/* ---------------------------------------------------------------- reading the cards */

static uint8_t* read_card(const char* path, size_t* len) {
	FILE* f = fopen(path, "rb");
	if (!f) return NULL;
	uint8_t* b = malloc(VMU_CARD_BYTES + 1);
	*len = b ? fread(b, 1, VMU_CARD_BYTES + 1, f) : 0;
	fclose(f);
	return b;
}

static void make_icons(Row* r, int s) {
	if (!r->card[s] || !r->card[s]->ok) return;
	for (int i = 0; i < r->card[s]->count && i < MAX_SAVES; ++i) {
		uint32_t px[VMU_ICON * VMU_ICON];
		if (!vmucard_icon(r->data[s], r->len[s], &r->card[s]->files[i], px)) continue;
		SDL_Surface* sf = SDL_CreateRGBSurfaceWithFormat(0, VMU_ICON, VMU_ICON, 32, SDL_PIXELFORMAT_RGBA8888);
		if (!sf) continue;
		for (int y = 0; y < VMU_ICON; ++y) memcpy((uint8_t*) sf->pixels + y * sf->pitch, px + y * VMU_ICON, VMU_ICON * 4);
		int w, h;
		r->hasIcon[s][i] = ui_load_surface(sf, r->icon[s][i], &w, &h, false);
	}
}

/* the VMU Pro's card: in the test, from the folder standing for its SD card */
static uint8_t* read_pro(const char* id, size_t* len) {
	char root[1024], path[1200];
	if (!test_value("pro", root, sizeof(root))) return NULL;
	snprintf(path, sizeof(path), "%s/Dreamcast/%s/%s-1.vmu", root, id, id);
	return read_card(path, len);
}

void vmusync_page_open(const Config* cfg, const VmuSyncGame* games, int n) {
	vmusync_page_close();
	(void) cfg;
	const char* l = getenv("RETRODS_VMUSYNC_LAYOUT");
	layout = l && !strcmp(l, "screens") ? LAYOUT_SCREENS : LAYOUT_LIST;
	if (!test_value("address", address, sizeof(address))) address[0] = 0;
	char recPath[1024];
	VmuSyncRecords* recs = calloc(1, sizeof(*recs));
	if (recs && test_value("records", recPath, sizeof(recPath))) vmusync_records_load(recs, recPath);

	rows = calloc(MAX_ROWS, sizeof(Row));
	nRows = 0;
	for (int i = 0; i < n && rows && nRows < MAX_ROWS; ++i) {
		Row* r = &rows[nRows];
		memset(r, 0, sizeof(*r));
		r->g = games[i];
		/* (a later disc of a set, "MK-51052-2", shares the game's card) */
		char product[24];
		snprintf(product, sizeof(product), "%s", games[i].product);
		char* dash = strrchr(product, '-');
		if (dash && dash[1] >= '2' && dash[1] <= '9' && !dash[2] && strchr(product, '-') != dash) *dash = 0;
		bool dup = false;
		for (int k = 0; k < nRows && !dup; ++k) dup = !strcmp(rows[k].g.product, product);
		if (dup || !vmucard_pro_id(product, r->id, sizeof(r->id))) continue;
		snprintf(r->g.product, sizeof(r->g.product), "%s", product);
		snprintf(r->key, sizeof(r->key), "%s-1", r->id);
		r->data[DUO] = read_card(r->g.duo, &r->len[DUO]);
		r->data[PRO] = read_pro(r->id, &r->len[PRO]);
		fprintf(stderr, "vmusync: %s (%s): the Duo's card %s, the VMU Pro's %s\n", r->g.name, r->g.product, r->data[DUO] ? "there" : "none",
		        r->data[PRO] ? "there" : "none");
		if (!r->data[DUO] && !r->data[PRO]) continue; /* (no card either side: nothing to show) */
		for (int s = 0; s < 2; ++s) {
			vmusync_side(&r->side[s], r->data[s], r->len[s]);
			if (r->data[s] && (r->card[s] = malloc(sizeof(VmuCard)))) vmucard_read(r->data[s], r->len[s], r->card[s]);
			make_icons(r, s);
		}
		const uint8_t* last = recs ? vmusync_last(recs, r->key) : NULL;
		r->never = !last;
		r->act = vmusync_decide(&r->side[DUO], &r->side[PRO], last);
		++nRows;
	}
	free(recs);
	sel = top = 0;
	asking = false;
	status[0] = 0;
	shown = true;
	if (getenv("RETRODS_VMUSYNC_ASK") && atoi(getenv("RETRODS_VMUSYNC_ASK")))
		for (int i = 0; i < nRows; ++i)
			if (rows[i].act == VMUSYNC_ASK) {
				sel = i, asking = true, askSel = 0;
				break;
			}
	fprintf(stderr, "vmusync: the page, %d card(s)\n", nRows);
}

bool vmusync_page_is_open(void) {
	return shown;
}

void vmusync_page_close(void) {
	for (int i = 0; i < nRows; ++i)
		for (int s = 0; s < 2; ++s) {
			for (int k = 0; k < MAX_SAVES; ++k)
				if (rows[i].hasIcon[s][k]) ui_free_image(rows[i].icon[s][k]);
			free(rows[i].data[s]);
			free(rows[i].card[s]);
		}
	free(rows);
	rows = NULL;
	nRows = 0;
	shown = asking = false;
}

/* ---------------------------------------------------------------- words */

static int saves_on(const Row* r, int s) {
	return r->card[s] && r->card[s]->ok ? r->card[s]->count : 0;
}

static const char* action_words(const Row* r) {
	switch (r->act) {
	case VMUSYNC_TO_DUO: return r->chosen ? tr("Copy to the Duo (your choice)") : tr("Copy to the Duo");
	case VMUSYNC_TO_VMUPRO: return r->chosen ? tr("Copy to the VMU Pro (your choice)") : tr("Copy to the VMU Pro");
	case VMUSYNC_ASK: return r->never ? tr("Saves on both: choose") : tr("Changed on both: choose");
	case VMUSYNC_UNREADABLE: return tr("Not a VMU card: left as it is");
	default: return saves_on(r, DUO) || saves_on(r, PRO) ? tr("The same on both") : tr("No saves");
	}
}

static int to_copy(void) {
	int n = 0;
	for (int i = 0; i < nRows; ++i) n += rows[i].act == VMUSYNC_TO_DUO || rows[i].act == VMUSYNC_TO_VMUPRO;
	return n;
}

/* "Dec 19, 4:11 AM", with the year when it isn't this one's */
static void save_date(const VmuFile* f, char* out, size_t n) {
	static const char* const mon[12] = { N_("Jan"), N_("Feb"), N_("Mar"), N_("Apr"), N_("May"), N_("Jun"), N_("Jul"), N_("Aug"), N_("Sep"), N_("Oct"), N_("Nov"), N_("Dec") };
	if (f->month < 1 || f->month > 12) {
		snprintf(out, n, "%s", tr("No date"));
		return;
	}
	time_t now = gamepage_now();
	struct tm t;
	localtime_r(&now, &t);
	char clock[24];
	snprintf(clock, sizeof(clock), "%d:%02d %s", (f->hour + 11) % 12 + 1, f->minute, f->hour < 12 ? tr("AM") : tr("PM"));
	if (f->year == t.tm_year + 1900) snprintf(out, n, "%s %d, %s", tr(mon[f->month - 1]), f->day, clock);
	else snprintf(out, n, "%s %d, %d, %s", tr(mon[f->month - 1]), f->day, f->year, clock);
}

/* ---------------------------------------------------------------- drawing */

/* an icon at whole pixels (nearest), its blocks at its lower right as the
 * Dreamcast's file manager shows them: light figures with a dark edge */
static void icon_cell(int scr, SDL_Texture* const* tex, bool has, int x, int y, int size, int blocks) {
	SDL_Rect d = { x, y, size, size };
	if (has) ui_image_part(scr, tex, (SDL_Rect) { 0, 0, VMU_ICON, VMU_ICON }, d);
	else ui_fill_round(scr, d, (SDL_Color) { 60, 60, 72, 255 }, size / 10);
	char b[12];
	snprintf(b, sizeof(b), "%d", blocks);
	int cap = size * 22 / 100, o = SDL_max(1, size / 32), bx = x + size - size / 16, cy = y + size - cap * 3 / 4;
	static const SDL_Color edge = { 0, 0, 0, 255 }, fig = { 255, 255, 255, 255 };
	for (int dy = -o; dy <= o; dy += o)
		for (int dx = -o; dx <= o; dx += o)
			if (dx || dy) ui_font_text(scr, TF_BOLD, bx + dx, cy + dy, cap, b, edge, 1);
	ui_font_text(scr, TF_BOLD, bx, cy, cap, b, fig, 1);
}

/* a side's icons along a line from x, at most w wide: "+3" when they don't all fit */
static void icon_line(int scr, const Row* r, int s, int x, int y, int w, int size, int px) {
	int n = saves_on(r, s), gap = SDL_max(2, size / 8), fit = SDL_max(1, (w + gap) / (size + gap));
	if (!r->data[s] || !r->card[s]->ok || n == 0) {
		const char* t = !r->data[s] ? tr("No card") : !r->card[s]->ok ? tr("Not a VMU card") : tr("No saves");
		ui_font_text(scr, TF_BODY, x, y + size / 2, px * 4, t, PAGE_DIM, -1);
		return;
	}
	if (n > fit) --fit;
	for (int i = 0; i < n && i < fit && i < MAX_SAVES; ++i)
		icon_cell(scr, r->icon[s][i], r->hasIcon[s][i], x + i * (size + gap), y, size, r->card[s]->files[i].blocks);
	if (n > fit) {
		char more[12];
		snprintf(more, sizeof(more), "+%d", n - fit);
		ui_font_text(scr, TF_BOLD, x + fit * (size + gap) + gap, y + size / 2, px * 5, more, PAGE_DIM, -1);
	}
}

/* an arrow: dir 1 right, -1 left, 2 up, -2 down */
static void arrow(int scr, int cx, int cy, int len, int dir, SDL_Color c) {
	int t = SDL_max(2, len / 9), head = len * 4 / 10, hw = len / 4;
	bool across = dir == 1 || dir == -1;
	int sgn = dir > 0 && across ? 1 : dir < 0 && across ? -1 : dir == 2 ? -1 : 1; /* (up is towards smaller y) */
	float a = (float) -len / 2 * sgn, b = (float) len / 2 * sgn, base = b - (float) head * sgn;
	SDL_FPoint shaft[4], tip[4];
	if (across) {
		shaft[0] = (SDL_FPoint) { cx + a, cy - t / 2.f }, shaft[1] = (SDL_FPoint) { cx + base, cy - t / 2.f };
		shaft[2] = (SDL_FPoint) { cx + base, cy + t / 2.f }, shaft[3] = (SDL_FPoint) { cx + a, cy + t / 2.f };
		tip[0] = (SDL_FPoint) { cx + b, (float) cy }, tip[1] = (SDL_FPoint) { cx + base, (float) cy - hw };
		tip[2] = (SDL_FPoint) { cx + base, (float) cy }, tip[3] = (SDL_FPoint) { cx + base, (float) cy + hw };
	} else {
		shaft[0] = (SDL_FPoint) { cx - t / 2.f, cy + a }, shaft[1] = (SDL_FPoint) { cx - t / 2.f, cy + base };
		shaft[2] = (SDL_FPoint) { cx + t / 2.f, cy + base }, shaft[3] = (SDL_FPoint) { cx + t / 2.f, cy + a };
		tip[0] = (SDL_FPoint) { (float) cx, cy + b }, tip[1] = (SDL_FPoint) { (float) cx - hw, cy + base };
		tip[2] = (SDL_FPoint) { (float) cx, cy + base }, tip[3] = (SDL_FPoint) { (float) cx + hw, cy + base };
	}
	ui_fill_quad(scr, shaft, c);
	ui_fill_quad(scr, tip, c);
}

/* which way a row's card goes, as an arrow's direction (0: none) */
static int row_dir(const Row* r, bool screens) {
	if (r->act == VMUSYNC_TO_VMUPRO) return screens ? 2 : 1;
	if (r->act == VMUSYNC_TO_DUO) return screens ? -2 : -1;
	return 0;
}

/* a whole-number size for a 32-pixel icon about want pixels */
static int icon_px(int want) {
	return SDL_max(VMU_ICON, want / VMU_ICON * VMU_ICON);
}

/* the rows on the list's screen: name and its words on a line, under it
 * the Duo's icons (and in the list, the arrow and the VMU Pro's) */
static void draw_rows(int scr, SDL_Rect area, bool screens) {
	int px = (int) ui_px(scr), rowH = px * 38, vis = SDL_max(1, area.h / rowH);
	if (sel < nRows) {
		if (sel < top) top = sel;
		if (sel >= top + vis) top = sel - vis + 1;
	}
	int size = icon_px(px * 20);
	for (int i = 0; i < MAX_ROWS; ++i) rowRect[i] = (SDL_Rect) { 0, 0, 0, 0 };
	for (int i = top; i < nRows && i < top + vis; ++i) {
		const Row* r = &rows[i];
		SDL_Rect rr = { area.x, area.y + (i - top) * rowH, area.w, rowH - px * 2 };
		rowRect[i] = rr;
		bool on = i == sel && !asking;
		if (on) ui_key(scr, rr, px * 3, KEY_SEL);
		else if (i + 1 < top + vis && i + 1 < nRows && i + 1 != sel) ui_group_line(scr, rr.x + px * 6, rr.y + rr.h + px, rr.w - px * 12);
		int nameY = rr.y + px * 7;
		ui_font_text(scr, TF_BOLD, rr.x + px * 6, nameY, px * 5, r->g.name, PAGE_TEXT, -1);
		SDL_Color vc = r->act == VMUSYNC_ASK ? UI_WARN : ui_value_color(on);
		if (on && r->act != VMUSYNC_ASK) vc = PAGE_TEXT;
		ui_font_text(scr, TF_BOLD, rr.x + rr.w - px * 6, nameY, px * 4, action_words(r), vc, 1);
		int iy = rr.y + px * 13, mid = rr.x + rr.w / 2;
		int dir = row_dir(r, screens);
		if (screens) {
			icon_line(scr, r, DUO, rr.x + px * 6, iy, rr.w - px * 30, size, px);
			if (dir) arrow(scr, rr.x + rr.w - px * 14, iy + size / 2, px * 12, dir, on ? PAGE_TEXT : ui_value_color(false));
		} else {
			icon_line(scr, r, DUO, rr.x + px * 6, iy, mid - px * 12 - (rr.x + px * 6), size, px);
			if (dir) arrow(scr, mid, iy + size / 2, px * 14, dir, on ? PAGE_TEXT : ui_value_color(false));
			icon_line(scr, r, PRO, mid + px * 12, iy, rr.x + rr.w - px * 6 - (mid + px * 12), size, px);
		}
	}
	if (nRows == 0)
		ui_font_wrap(scr, TF_BODY, area.x + px * 6, area.y + px * 4, area.w - px * 12, px * 4,
		             tr("No Dreamcast game has a card here or on the VMU Pro yet."), PAGE_DIM);
}

/* the bottom strip: Back, what will happen, Sync */
static void draw_buttons(int scr) {
	int px = (int) ui_px(scr);
	PageButtons b = page_buttons(scr);
	backRect = b.back, syncRect = b.next;
	page_button(scr, b.back, tr("Back"), false, false, false);
	int n = to_copy();
	char t[200];
	if (status[0]) snprintf(t, sizeof(t), "%s", status);
	else if (n) snprintf(t, sizeof(t), n == 1 ? tr("1 card to copy. What a sync replaces is kept: the newest 5 of each card.")
	                                          : tr("%d cards to copy. What a sync replaces is kept: the newest 5 of each card."), n);
	else snprintf(t, sizeof(t), "%s", tr("Nothing to copy."));
	int h = ui_font_wrap_height(TF_BODY, b.middle.w - px * 4, px * 4, t);
	ui_font_wrap(scr, TF_BODY, b.middle.x + px * 2, b.middle.y + b.middle.h / 2 - h / 2, b.middle.w - px * 4, px * 4, t, PAGE_DIM);
	page_button(scr, b.next, tr("Sync"), sel == nRows && !asking, n > 0, n == 0);
}

/* the list's screen's page: its heading, the link's line, the columns' names */
static SDL_Rect draw_page(int scr, bool screens) {
	int px = (int) ui_px(scr);
	/* (its own heading: the list's host leaves pages' out where the other
	 * screen names them, and here the other screen shows the cards) */
	page_begin(scr, "", -1);
	SDL_Rect p = page_panel(scr);
	ui_label(scr, p.x + p.w / 2, p.y + px * 11, px * 9, screens ? tr("VMU Pro sync: this Duo") : tr("VMU Pro sync"), PAGE_TEXT);
	int y = p.y + px * 22;
	char link[160];
	if (address[0]) snprintf(link, sizeof(link), tr("Connected to the VMU Pro at %s"), address);
	else snprintf(link, sizeof(link), "%s", tr("Not connected to a VMU Pro"));
	ui_font_text(scr, TF_BODY, p.x + p.w / 2, y, px * 4, link, PAGE_DIM, 0);
	y += px * 7;
	if (!screens) {
		int mid = p.x + p.w / 2;
		ui_font_text(scr, TF_BOLD, p.x + px * 12, y, px * 4, tr("On the Duo"), PAGE_DIM, -1);
		ui_font_text(scr, TF_BOLD, mid + px * 12, y, px * 4, tr("On the VMU Pro"), PAGE_DIM, -1);
		y += px * 6;
	}
	PageButtons b = page_buttons(scr);
	return (SDL_Rect) { p.x + px * 6, y, p.w - px * 12, b.back.y - px * 4 - y };
}

/* one save as the Dreamcast's file manager describes it: its icon with
 * its blocks, then its long description; its file's name and its short
 * one; its date and its blocks */
static int save_entry(int scr, const Row* r, int s, int i, int x, int y, int w, int px) {
	const VmuFile* f = &r->card[s]->files[i];
	int size = icon_px(px * 20);
	icon_cell(scr, r->icon[s][i], i < MAX_SAVES && r->hasIcon[s][i], x, y, size, f->blocks);
	int tx = x + size + px * 4, tw = w - size - px * 4, cap = px * 4;
	const char* lines[3];
	char l2[64], l3[64], date[40];
	save_date(f, date, sizeof(date));
	snprintf(l2, sizeof(l2), "%s   %s", f->name, f->title);
	snprintf(l3, sizeof(l3), f->blocks == 1 ? tr("%s   1 block") : tr("%s   %d blocks"), date, f->blocks);
	lines[0] = f->desc[0] ? f->desc : f->name, lines[1] = l2, lines[2] = l3;
	for (int k = 0; k < 3; ++k) {
		int c = cap, lw = ui_font_width(k ? TF_BODY : TF_BOLD, c, lines[k]);
		if (lw > tw && lw > 0) c = SDL_max(c * tw / lw, cap * 6 / 10);
		ui_font_text(scr, k ? TF_BODY : TF_BOLD, tx, y + size * (2 * k + 1) / 6, c, lines[k], k == 2 ? PAGE_DIM : PAGE_TEXT, -1);
	}
	return size + px * 4;
}

/* a side's column on the other screen: its name, its blocks free, its saves */
static void side_column(int scr, const Row* r, int s, SDL_Rect col) {
	int px = (int) ui_px(scr), y = col.y;
	ui_font_text(scr, TF_BOLD, col.x, y, px * 5, s == DUO ? tr("On the Duo") : tr("On the VMU Pro"), PAGE_TEXT, -1);
	y += px * 6;
	char free_[64];
	if (!r->data[s]) snprintf(free_, sizeof(free_), "%s", tr("No card"));
	else if (!r->card[s]->ok) snprintf(free_, sizeof(free_), "%s", tr("Not a VMU card"));
	else snprintf(free_, sizeof(free_), tr("%d of 200 blocks free"), r->card[s]->free_blocks);
	ui_font_text(scr, TF_BODY, col.x, y, px * 4, free_, PAGE_DIM, -1);
	y += px * 7;
	int n = saves_on(r, s);
	for (int i = 0; i < n; ++i) {
		int h = icon_px(px * 20) + px * 4;
		if (y + h > col.y + col.h && i < n - 1) {
			char more[40];
			snprintf(more, sizeof(more), tr("and %d more"), n - i);
			ui_font_text(scr, TF_BODY, col.x, y + px * 3, px * 4, more, PAGE_DIM, -1);
			break;
		}
		y += save_entry(scr, r, s, i, col.x, y, col.w, px);
	}
	if (r->data[s] && r->card[s]->ok && n == 0) ui_font_text(scr, TF_BODY, col.x, y + px * 3, px * 4, tr("No saves"), PAGE_DIM, -1);
}

/* the other screen in the list's layout: the chosen game's saves, each side */
static void draw_detail(int scr) {
	int px = (int) ui_px(scr);
	SDL_Rect sr = screens[scr].rect;
	ui_fill(scr, (SDL_Rect) { 0, 0, sr.w, sr.h }, ui_accent_color(AC_BG));
	SDL_Rect p = page_panel(scr);
	ui_panel(scr, p, px * 4);
	if (nRows == 0) return;
	const Row* r = &rows[sel < nRows ? sel : nRows - 1];
	ui_label(scr, p.x + p.w / 2, p.y + px * 11, px * 9, r->g.name, PAGE_TEXT);
	/* which way it goes, under its name: the arrow, then the words */
	int mid = p.x + p.w / 2, dir = row_dir(r, false), ay = p.y + px * 21;
	SDL_Color ac = r->act == VMUSYNC_ASK ? UI_WARN : ui_value_color(false);
	const char* words = action_words(r);
	int ww = ui_font_width(TF_BOLD, px * 5, words), aw = dir ? px * 14 : 0, gap = dir ? px * 4 : 0;
	int ax = mid - (aw + gap + ww) / 2;
	if (dir) arrow(scr, ax + aw / 2, ay, aw, dir, ac);
	ui_font_text(scr, TF_BOLD, ax + aw + gap, ay, px * 5, words, ac, -1);
	int y = p.y + px * 31;
	SDL_Rect left = { p.x + px * 8, y, mid - px * 6 - (p.x + px * 8), p.y + p.h - px * 6 - y };
	SDL_Rect right = { mid + px * 6, y, p.x + p.w - px * 8 - (mid + px * 6), left.h };
	side_column(scr, r, DUO, left);
	side_column(scr, r, PRO, right);
}

/* the other screen in the screens' layout: the VMU Pro's cards, the same
 * rows as the Duo's below */
static void draw_pro_screen(int scr) {
	int px = (int) ui_px(scr);
	SDL_Rect sr = screens[scr].rect;
	ui_fill(scr, (SDL_Rect) { 0, 0, sr.w, sr.h }, ui_accent_color(AC_BG));
	SDL_Rect p = page_panel(scr);
	ui_panel(scr, p, px * 4);
	ui_label(scr, p.x + p.w / 2, p.y + px * 11, px * 9, tr("The VMU Pro"), PAGE_TEXT);
	int y = p.y + px * 24, rowH = px * 38, size = icon_px(px * 20);
	if (address[0]) {
		char a[96];
		snprintf(a, sizeof(a), tr("At %s"), address);
		ui_font_text(scr, TF_BODY, p.x + p.w / 2, y - px * 3, px * 4, a, PAGE_DIM, 0);
		y += px * 6;
	}
	int vis = SDL_max(1, (p.y + p.h - px * 6 - y) / rowH);
	for (int i = top; i < nRows && i < top + vis; ++i) {
		const Row* r = &rows[i];
		SDL_Rect rr = { p.x + px * 6, y + (i - top) * rowH, p.w - px * 12, rowH - px * 2 };
		if (i == sel) ui_key(scr, rr, px * 3, KEY_SEL);
		ui_font_text(scr, TF_BOLD, rr.x + px * 6, rr.y + px * 7, px * 5, r->g.name, PAGE_TEXT, -1);
		icon_line(scr, r, PRO, rr.x + px * 6, rr.y + px * 13, rr.w - px * 12, size, px);
	}
}

/* the question where both changed: which card both sides keep */
static void draw_ask(int scr) {
	if (!asking || sel >= nRows) return;
	const Row* r = &rows[sel];
	int px = (int) ui_px(scr);
	SDL_Rect p = page_panel(scr);
	ui_dim(scr, 170);
	const char* why = r->never ? tr("Both have saves, and they haven't been synced before. Which card should both have?")
	                           : tr("Both changed since the last sync. Which card should both have?");
	const char* kept = tr("The other one is kept in the backups.");
	int qw = p.w - px * 20, tw = qw - px * 20;
	int th = ui_font_wrap_height(TF_BODY, tw, px * 4, why) + px * 2 + ui_font_wrap_height(TF_BODY, tw, px * 4, kept);
	int qh = px * 20 + th + px * 8 + px * 16 + px * 14;
	SDL_Rect q = { p.x + px * 10, p.y + p.h / 2 - qh / 2, qw, qh };
	ui_panel(scr, q, px * 4);
	ui_label(scr, q.x + q.w / 2, q.y + px * 11, px * 7, r->g.name, PAGE_TEXT);
	int y = ui_font_wrap(scr, TF_BODY, q.x + px * 10, q.y + px * 20, tw, px * 4, why, PAGE_TEXT);
	ui_font_wrap(scr, TF_BODY, q.x + px * 10, y + px * 2, tw, px * 4, kept, PAGE_DIM);
	static const char* const keys[3] = { N_("Keep the Duo's"), N_("Keep the VMU Pro's"), N_("Not now") };
	int gap = px * 4, kw = (q.w - px * 12 - gap * 2) / 3, kh = px * 16, ky = q.y + px * 20 + th + px * 8;
	for (int k = 0; k < 3; ++k) {
		SDL_Rect kr = { q.x + px * 6 + k * (kw + gap), ky, kw, kh };
		askRect[k] = kr;
		page_button(scr, kr, tr(keys[k]), askSel == k, false, false);
		if (k < 2) {
			int s = k == 0 ? DUO : PRO, n = saves_on(r, s);
			char what[80], date[40] = "";
			long long newest = r->card[s] ? vmucard_newest(r->card[s]) : 0;
			for (int i = 0; i < n; ++i) {
				const VmuFile* f = &r->card[s]->files[i];
				long long t = ((((f->year * 100LL + f->month) * 100 + f->day) * 100 + f->hour) * 100 + f->minute) * 100 + f->second;
				if (t == newest) save_date(f, date, sizeof(date));
			}
			if (n == 1) snprintf(what, sizeof(what), tr("1 save, the newest %s"), date);
			else snprintf(what, sizeof(what), tr("%d saves, the newest %s"), n, date);
			ui_font_text(scr, TF_BODY, kr.x + kr.w / 2, ky + kh + px * 6, px * 3, what, PAGE_DIM, 0);
		}
	}
}

void vmusync_page_draw(int ls) {
	if (!shown) return;
	bool screens = layout == LAYOUT_SCREENS;
	SDL_Rect area = draw_page(ls, screens);
	draw_rows(ls, area, screens);
	draw_buttons(ls);
	draw_ask(ls);
	if (nScreens > 1) {
		int os = ui_other_screen();
		if (screens) draw_pro_screen(os);
		else draw_detail(os);
	}
}

/* ---------------------------------------------------------------- input */

static bool hit(SDL_Rect r, int x, int y) {
	return r.w > 0 && x >= r.x && x < r.x + r.w && y >= r.y && y < r.y + r.h;
}

static void choose(int k) {
	Row* r = &rows[sel];
	if (k == 0) r->act = VMUSYNC_TO_VMUPRO, r->chosen = true;
	else if (k == 1) r->act = VMUSYNC_TO_DUO, r->chosen = true;
	asking = false;
}

static void use_selected(void) {
	if (sel < nRows) {
		if (rows[sel].act == VMUSYNC_ASK) asking = true, askSel = 0;
		return;
	}
	/* Sync. (Not yet: the page is the mockups' while the owner picks; it writes nothing) */
	snprintf(status, sizeof(status), "%s", tr("The sync isn't built yet: nothing was copied."));
}

bool vmusync_page_input(int ls) {
	if (!shown) return false;
	Pointer p;
	while (ui_next_pointer(&p)) {
		if (p.kind != 1 || p.screen != ls) continue;
		if (asking) {
			for (int k = 0; k < 3; ++k)
				if (hit(askRect[k], p.x, p.y)) askSel = k, choose(k);
			continue;
		}
		if (hit(backRect, p.x, p.y)) {
			vmusync_page_close();
			return false;
		}
		if (hit(syncRect, p.x, p.y)) sel = nRows, use_selected();
		for (int i = 0; i < nRows && i < MAX_ROWS; ++i)
			if (hit(rowRect[i], p.x, p.y)) {
				if (sel == i) use_selected();
				sel = i;
			}
	}
	if (asking) {
		if (btn_pressed(B_LEFT) && askSel > 0) --askSel;
		if (btn_pressed(B_RIGHT) && askSel < 2) ++askSel;
		if (btn_pressed(B_A)) choose(askSel);
		if (btn_pressed(B_B)) asking = false;
		return true;
	}
	if (btn_pressed(B_UP) && sel > 0) --sel;
	if (btn_pressed(B_DOWN) && sel < nRows) ++sel;
	if (btn_pressed(B_A)) use_selected();
	if (btn_pressed(B_B)) {
		vmusync_page_close();
		return false;
	}
	return true;
}
