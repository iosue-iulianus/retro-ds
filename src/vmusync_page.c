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
#define MAX_SAVES 64
#define MAX_CH 9     /* channels of a game's card looked for on the VMU Pro */
#define COLS 4       /* a grid's columns, as many rows as it needs */
#define ROWS_SHOWN 3 /* a grid's rows on the screen */
enum { DUO, PRO };   /* the two sides */

/* a card on one side: its bytes, what's on it, its saves' icons */
typedef struct {
	uint8_t* data; /* NULL: none there */
	size_t len;
	VmuCard* card;
	SDL_Texture* icon[MAX_SAVES][2];
	bool hasIcon[MAX_SAVES];
} Card;

/* a game: its card on the Duo, its channels' cards on the VMU Pro */
typedef struct {
	VmuSyncGame g;
	char id[16], key[24];       /* its VMU Pro id ("MK51117"), the record of its card's sync ("MK51117-1") */
	Card duo, pro[MAX_CH];
	int nCh;                    /* channels there on the VMU Pro (1 when none: channel 1, missing) */
	VmuSide side[2];            /* channel 1 and the Duo's card, for the rule */
	VmuSyncAction act;
	bool never, chosen;
} Game;

static Game* games;
static int nGames;
static bool shown, asking, menu;
static int askSel, menuSel;
/* what's chosen: the game on each side (the same unless each side picks
 * its own), the VMU Pro's channel, the side and the save in its grid, or
 * the bottom strip's Sync */
static int cur[2], ch, selSide, selSave, gridTop[2];
static bool onSync, ownPickers;
static char address[64], status[200];
/* where the last draw put things, for touches */
static SDL_Rect cellRect[2][COLS * ROWS_SHOWN], syncRect, backRect, askRect[3], prevRect[2], nextRect[2], tabRect[MAX_CH];
static int cellSave[2][COLS * ROWS_SHOWN];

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

static void card_load(Card* c, uint8_t* data, size_t len) {
	memset(c, 0, sizeof(*c));
	c->data = data, c->len = len;
	if (!data || !(c->card = malloc(sizeof(VmuCard)))) return;
	vmucard_read(data, len, c->card);
	for (int i = 0; c->card->ok && i < c->card->count && i < MAX_SAVES; ++i) {
		uint32_t px[VMU_ICON * VMU_ICON];
		if (!vmucard_icon(data, len, &c->card->files[i], px)) continue;
		SDL_Surface* sf = SDL_CreateRGBSurfaceWithFormat(0, VMU_ICON, VMU_ICON, 32, SDL_PIXELFORMAT_RGBA8888);
		if (!sf) continue;
		for (int y = 0; y < VMU_ICON; ++y) memcpy((uint8_t*) sf->pixels + y * sf->pitch, px + y * VMU_ICON, VMU_ICON * 4);
		int w, h;
		c->hasIcon[i] = ui_load_surface(sf, c->icon[i], &w, &h, false);
	}
}

static void card_free(Card* c) {
	for (int i = 0; i < MAX_SAVES; ++i)
		if (c->hasIcon[i]) ui_free_image(c->icon[i]);
	free(c->data);
	free(c->card);
	memset(c, 0, sizeof(*c));
}

static uint8_t* read_card(const char* path, size_t* len) {
	FILE* f = fopen(path, "rb");
	if (!f) return NULL;
	uint8_t* b = malloc(VMU_CARD_BYTES + 1);
	*len = b ? fread(b, 1, VMU_CARD_BYTES + 1, f) : 0;
	fclose(f);
	return b;
}

/* a channel's card on the VMU Pro: in the test, from the folder standing for its SD card */
static uint8_t* read_pro(const char* id, int channel, size_t* len) {
	char root[1024], path[1200];
	if (!test_value("pro", root, sizeof(root))) return NULL;
	snprintf(path, sizeof(path), "%s/Dreamcast/%s/%s-%d.vmu", root, id, id, channel);
	return read_card(path, len);
}

void vmusync_page_open(const Config* cfg, const VmuSyncGame* list, int n) {
	vmusync_page_close();
	(void) cfg;
	const char* sw = getenv("RETRODS_VMUSYNC_SWITCH");
	ownPickers = sw && !strcmp(sw, "pick");
	if (!test_value("address", address, sizeof(address))) address[0] = 0;
	char recPath[1024];
	VmuSyncRecords* recs = calloc(1, sizeof(*recs));
	if (recs && test_value("records", recPath, sizeof(recPath))) vmusync_records_load(recs, recPath);

	games = calloc(MAX_ROWS, sizeof(Game));
	nGames = 0;
	for (int i = 0; i < n && games && nGames < MAX_ROWS; ++i) {
		Game* g = &games[nGames];
		memset(g, 0, sizeof(*g));
		g->g = list[i];
		/* (a later disc of a set, "MK-51052-2", shares the game's card) */
		char product[24];
		snprintf(product, sizeof(product), "%s", list[i].product);
		char* dash = strrchr(product, '-');
		if (dash && dash[1] >= '2' && dash[1] <= '9' && !dash[2] && strchr(product, '-') != dash) *dash = 0;
		bool dup = false;
		for (int k = 0; k < nGames && !dup; ++k) dup = !strcmp(games[k].g.product, product);
		if (dup || !vmucard_pro_id(product, list[i].date, g->id, sizeof(g->id))) continue;
		snprintf(g->g.product, sizeof(g->g.product), "%s", product);
		snprintf(g->key, sizeof(g->key), "%s-1", g->id);
		size_t len = 0;
		uint8_t* d = read_card(g->g.duo, &len);
		card_load(&g->duo, d, len);
		g->nCh = 1;
		for (int c = 0; c < MAX_CH; ++c) {
			len = 0;
			d = read_pro(g->id, c + 1, &len);
			card_load(&g->pro[c], d, len);
			if (d) g->nCh = c + 1;
		}
		if (!g->duo.data && !g->pro[0].data && g->nCh == 1) {
			card_free(&g->duo);
			continue; /* (no card either side: nothing to show) */
		}
		vmusync_side(&g->side[DUO], g->duo.data, g->duo.len);
		vmusync_side(&g->side[PRO], g->pro[0].data, g->pro[0].len);
		const uint8_t* last = recs ? vmusync_last(recs, g->key) : NULL;
		g->never = !last;
		g->act = vmusync_decide(&g->side[DUO], &g->side[PRO], last);
		fprintf(stderr, "vmusync: %s (%s): the Duo's card %s, the VMU Pro's %d channel(s)\n", g->g.name, g->id,
		        g->duo.data ? "there" : "none", g->nCh);
		++nGames;
	}
	free(recs);
	cur[DUO] = cur[PRO] = ch = selSide = selSave = gridTop[0] = gridTop[1] = 0;
	const char* start = getenv("RETRODS_VMUSYNC_GAME"); /* (a test's: the game shown first, by its id) */
	for (int i = 0; start && i < nGames; ++i)
		if (!strcmp(games[i].id, start)) cur[DUO] = cur[PRO] = i;
	onSync = asking = menu = false;
	status[0] = 0;
	shown = true;
	if (getenv("RETRODS_VMUSYNC_ASK") && atoi(getenv("RETRODS_VMUSYNC_ASK")) && nGames && games[cur[DUO]].act == VMUSYNC_ASK) asking = true;
	if (getenv("RETRODS_VMUSYNC_MENU") && atoi(getenv("RETRODS_VMUSYNC_MENU"))) menu = true, menuSel = 0;
	if (getenv("RETRODS_VMUSYNC_SIDE")) selSide = atoi(getenv("RETRODS_VMUSYNC_SIDE")) ? PRO : DUO;
	if (getenv("RETRODS_VMUSYNC_SAVE")) selSave = atoi(getenv("RETRODS_VMUSYNC_SAVE"));
	fprintf(stderr, "vmusync: the page, %d game(s)\n", nGames);
}

bool vmusync_page_is_open(void) {
	return shown;
}

void vmusync_page_close(void) {
	for (int i = 0; i < nGames; ++i) {
		card_free(&games[i].duo);
		for (int c = 0; c < MAX_CH; ++c) card_free(&games[i].pro[c]);
	}
	free(games);
	games = NULL;
	nGames = 0;
	shown = asking = menu = false;
}

/* ---------------------------------------------------------------- what's shown */

static const Card* side_card(int s) {
	if (!nGames) return NULL;
	const Game* g = &games[cur[s]];
	return s == DUO ? &g->duo : &g->pro[SDL_min(ch, g->nCh - 1)];
}

static int saves_of(const Card* c) {
	return c && c->data && c->card && c->card->ok ? SDL_min(c->card->count, MAX_SAVES) : 0;
}

static const char* action_words(const Game* g) {
	switch (g->act) {
	case VMUSYNC_TO_DUO: return g->chosen ? tr("Copy to the Duo (your choice)") : tr("Copy to the Duo");
	case VMUSYNC_TO_VMUPRO: return g->chosen ? tr("Copy to the VMU Pro (your choice)") : tr("Copy to the VMU Pro");
	case VMUSYNC_ASK: return g->never ? tr("Saves on both: choose") : tr("Changed on both: choose");
	case VMUSYNC_UNREADABLE: return tr("Not a VMU card: left as it is");
	default: return saves_of(&g->duo) || saves_of(&g->pro[0]) ? tr("The same on both") : tr("No saves");
	}
}

static int to_copy(void) {
	int n = 0;
	for (int i = 0; i < nGames; ++i) n += games[i].act == VMUSYNC_TO_DUO || games[i].act == VMUSYNC_TO_VMUPRO;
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

/* a whole-number size for a 32-pixel icon about want pixels */
static int icon_px(int want) {
	return SDL_max(VMU_ICON, want / VMU_ICON * VMU_ICON);
}

/* an icon at whole pixels (nearest), its blocks at its lower right as the
 * Dreamcast's file manager shows them: light figures with a dark edge */
static void icon_cell(int scr, SDL_Texture* const* tex, bool has, SDL_Rect d, int blocks) {
	if (has) ui_image_part(scr, tex, (SDL_Rect) { 0, 0, VMU_ICON, VMU_ICON }, d);
	else ui_fill(scr, d, (SDL_Color) { 40, 40, 48, 255 });
	if (blocks < 0) return;
	char b[12];
	snprintf(b, sizeof(b), "%d", blocks);
	int size = d.w, cap = size * 20 / 100, o = SDL_max(1, size / 40), bx = d.x + size - size / 14, cy = d.y + size - cap * 3 / 4;
	ui_dark_layer(scr, d); /* (the figures keep their colours in the light theme) */
	static const SDL_Color edge = { 0, 0, 0, 255 }, fig = { 255, 255, 255, 255 };
	for (int dy = -o; dy <= o; dy += o)
		for (int dx = -o; dx <= o; dx += o)
			if (dx || dy) ui_font_text(scr, TF_BOLD, bx + dx, cy + dy, cap, b, edge, 1);
	ui_font_text(scr, TF_BOLD, bx, cy, cap, b, fig, 1);
}

/* an arrow: dir 1 right, -1 left */
static void arrow(int scr, int cx, int cy, int len, int dir, SDL_Color c) {
	int t = SDL_max(2, len / 9), head = len * 4 / 10, hw = len / 4;
	float a = (float) -len / 2 * dir, b = (float) len / 2 * dir, base = b - (float) head * dir;
	SDL_FPoint shaft[4] = { { cx + a, cy - t / 2.f }, { cx + base, cy - t / 2.f }, { cx + base, cy + t / 2.f }, { cx + a, cy + t / 2.f } };
	SDL_FPoint tip[4] = { { cx + b, (float) cy }, { cx + base, (float) cy - hw }, { cx + base, (float) cy }, { cx + base, (float) cy + hw } };
	ui_fill_quad(scr, shaft, c);
	ui_fill_quad(scr, tip, c);
}

static int game_dir(const Game* g) {
	return g->act == VMUSYNC_TO_VMUPRO ? 1 : g->act == VMUSYNC_TO_DUO ? -1 : 0;
}

/* a side's grid, as the Dreamcast's file manager: COLS across, its saves'
 * icons with their blocks, the empty places faint; the chosen save on a key */
static void draw_grid(int scr, int s, SDL_Rect area) {
	int px = (int) ui_px(scr);
	const Card* c = side_card(s);
	int n = saves_of(c), gap = px * 2;
	int size = icon_px((area.w - gap * (COLS - 1)) / COLS);
	int gw = COLS * size + (COLS - 1) * gap, x0 = area.x + (area.w - gw) / 2;
	bool chosen = !onSync && !asking && !menu && selSide == s;
	if (chosen) {
		int row = selSave / COLS;
		if (row < gridTop[s]) gridTop[s] = row;
		if (row >= gridTop[s] + ROWS_SHOWN) gridTop[s] = row - ROWS_SHOWN + 1;
	}
	for (int k = 0; k < COLS * ROWS_SHOWN; ++k) {
		int i = gridTop[s] * COLS + k;
		SDL_Rect d = { x0 + (k % COLS) * (size + gap), area.y + (k / COLS) * (size + gap), size, size };
		cellRect[s][k] = d, cellSave[s][k] = i < n ? i : -1;
		if (i < n) {
			if ((chosen || (menu && selSide == s)) && i == selSave) {
				int m = px * 2;
				ui_key(scr, (SDL_Rect) { d.x - m, d.y - m, d.w + 2 * m, d.h + 2 * m }, px * 2, KEY_SEL);
			}
			icon_cell(scr, c->icon[i], c->hasIcon[i], d, c->card->files[i].blocks);
		} else {
			ui_fill_round(scr, d, ui_theme_light() ? (SDL_Color) { 220, 222, 230, 255 } : (SDL_Color) { 34, 36, 46, 255 }, px);
		}
	}
	/* under it: its blocks free, or why there's nothing */
	int y = area.y + ROWS_SHOWN * (size + gap) + px * 3;
	char t[80];
	if (!c || !c->data) snprintf(t, sizeof(t), "%s", tr("No card"));
	else if (!c->card->ok) snprintf(t, sizeof(t), "%s", tr("Not a VMU card"));
	else snprintf(t, sizeof(t), tr("%d of 200 blocks free"), c->card->free_blocks);
	ui_font_text(scr, TF_BODY, x0, y, px * 4, t, PAGE_DIM, -1);
	if (n > COLS * ROWS_SHOWN) {
		char more[40];
		snprintf(more, sizeof(more), tr("%d saves"), n);
		ui_font_text(scr, TF_BODY, x0 + gw, y, px * 4, more, PAGE_DIM, 1);
	}
}

/* a game picker: L1 and R1 at its ends, the game's name between, "1 of 4" under it */
static void draw_picker(int scr, int s, SDL_Rect r) {
	int px = (int) ui_px(scr);
	if (!nGames) return;
	const Game* g = &games[cur[s]];
	int cap = px * 5, w = ui_font_width(TF_BOLD, cap, g->g.name);
	if (w > r.w - px * 4 && w > 0) cap = SDL_max(cap * (r.w - px * 4) / w, cap * 55 / 100);
	ui_font_text(scr, TF_BOLD, r.x + r.w / 2, r.y + r.h / 2 - px * 2, cap, g->g.name, PAGE_TEXT, 0);
	char of[40];
	snprintf(of, sizeof(of), tr("%d of %d"), cur[s] + 1, nGames);
	ui_font_text(scr, TF_BODY, r.x + r.w / 2, r.y + r.h / 2 + px * 5, px * 3, of, PAGE_DIM, 0);
	page_shoulders(scr, r, r);
	int sw = page_shoulder_w(scr, r.h);
	prevRect[s] = (SDL_Rect) { r.x - sw, r.y, sw, r.h }, nextRect[s] = (SDL_Rect) { r.x + r.w, r.y, sw, r.h };
}

/* the VMU Pro's channels as tabs: 1, 2... when the game has more than one */
static void draw_tabs(int scr, SDL_Rect r) {
	int px = (int) ui_px(scr);
	for (int k = 0; k < MAX_CH; ++k) tabRect[k] = (SDL_Rect) { 0, 0, 0, 0 };
	if (!nGames || games[cur[PRO]].nCh < 2) return;
	int n = games[cur[PRO]].nCh, tw = px * 10, gap = px * 2, x = r.x;
	for (int k = 0; k < n; ++k) {
		SDL_Rect t = { x + k * (tw + gap), r.y, tw, r.h };
		tabRect[k] = t;
		char num[4];
		snprintf(num, sizeof(num), "%d", k + 1);
		page_button(scr, t, num, false, k == ch, false);
	}
}

/* the list's screen: the heading, the game, the two grids, which way the card goes, the strip */
static void draw_main(int scr) {
	int px = (int) ui_px(scr);
	page_begin(scr, "", -1); /* (its own heading: the host leaves pages' out where the other screen names them) */
	SDL_Rect p = page_panel(scr);
	ui_label(scr, p.x + p.w / 2, p.y + px * 10, px * 8, tr("VMU cards"), PAGE_TEXT);
	char link[160];
	if (address[0]) snprintf(link, sizeof(link), tr("Connected to the VMU Pro at %s"), address);
	else snprintf(link, sizeof(link), "%s", tr("Not connected to a VMU Pro"));
	ui_font_text(scr, TF_BODY, p.x + p.w / 2, p.y + px * 18, px * 3, link, PAGE_DIM, 0);

	int mid = p.x + p.w / 2, gapMid = px * 14;
	SDL_Rect left = { p.x + px * 6, 0, mid - gapMid / 2 - (p.x + px * 6), 0 };
	SDL_Rect right = { mid + gapMid / 2, 0, p.x + p.w - px * 6 - (mid + gapMid / 2), 0 };
	int y = p.y + px * 24, sw = page_shoulder_w(scr, px * 14);
	if (ownPickers) {
		/* (B: each side picks its own game) */
		draw_picker(scr, DUO, (SDL_Rect) { left.x + sw, y, left.w - 2 * sw, px * 14 });
		draw_picker(scr, PRO, (SDL_Rect) { right.x + sw, y, right.w - 2 * sw, px * 14 });
	} else {
		draw_picker(scr, DUO, (SDL_Rect) { mid - px * 50, y, px * 100, px * 14 }); /* (L1 and R1 close to the name) */
	}
	y += px * 20;
	ui_font_text(scr, TF_BOLD, left.x, y, px * 4, tr("On the Duo"), PAGE_DIM, -1);
	ui_font_text(scr, TF_BOLD, right.x, y, px * 4, tr("On the VMU Pro"), PAGE_DIM, -1);
	int lw = ui_font_width(TF_BOLD, px * 4, tr("On the VMU Pro")) + px * 4; /* (its cards' tabs after it) */
	draw_tabs(scr, (SDL_Rect) { right.x + lw, y - px * 4, right.w - lw, px * 8 });
	y += px * 6;
	left.y = right.y = y;
	PageButtons b = page_buttons(scr);
	left.h = right.h = b.back.y - px * 4 - y;
	draw_grid(scr, DUO, left);
	draw_grid(scr, PRO, right);
	/* which way this game's card goes at the sync (channel 1: the Duo's card's) */
	if (nGames && !ownPickers && ch == 0) {
		const Game* g = &games[cur[DUO]];
		int dir = game_dir(g), size = icon_px((left.w - px * 2 * (COLS - 1)) / COLS);
		SDL_Color ac = g->act == VMUSYNC_ASK ? UI_WARN : ui_value_color(false);
		if (dir) arrow(scr, mid, y + size / 2, gapMid - px * 4, dir, ac);
		else if (g->act == VMUSYNC_ASK) ui_font_text(scr, TF_BOLD, mid, y + size / 2, px * 7, "?", ac, 0);
		else if (g->act == VMUSYNC_NOTHING && (saves_of(&g->duo) || saves_of(&g->pro[0])))
			ui_font_text(scr, TF_BOLD, mid, y + size / 2, px * 7, "=", ac, 0);
	}

	backRect = b.back, syncRect = b.next;
	page_button(scr, b.back, tr("Back"), false, false, false);
	int n = to_copy();
	char t[200];
	if (status[0]) snprintf(t, sizeof(t), "%s", status);
	else if (n) snprintf(t, sizeof(t), n == 1 ? tr("1 game's card to copy. What a sync replaces is kept: the newest 5 of each card.")
	                                          : tr("%d games' cards to copy. What a sync replaces is kept: the newest 5 of each card."), n);
	else snprintf(t, sizeof(t), "%s", tr("Nothing to copy."));
	int cap = px * 4, h;
	while ((h = ui_font_wrap_height(TF_BODY, b.middle.w - px * 4, cap, t)) > b.middle.h + px * 4 && cap > px * 2) cap = cap * 9 / 10; /* (smaller till it fits: the Thor's narrower screen) */
	ui_font_wrap(scr, TF_BODY, b.middle.x + px * 2, b.middle.y + b.middle.h / 2 - h / 2, b.middle.w - px * 4, cap, t, PAGE_DIM);
	page_button(scr, b.next, tr("Sync"), onSync && !asking && !menu, n > 0, n == 0);
}

/* the other screen: the chosen save as the Dreamcast's file manager
 * describes it, large; under it this game's card's way at the sync */
static void draw_detail(int scr) {
	int px = (int) ui_px(scr);
	SDL_Rect sr = screens[scr].rect;
	ui_fill(scr, (SDL_Rect) { 0, 0, sr.w, sr.h }, ui_accent_color(AC_BG));
	SDL_Rect p = page_panel(scr);
	ui_panel(scr, p, px * 4);
	if (!nGames) return;
	const Card* c = side_card(selSide);
	const Game* g = &games[cur[selSide]];
	char where[200];
	if (selSide == DUO) snprintf(where, sizeof(where), tr("%s, on the Duo"), g->g.name);
	else if (g->nCh > 1) snprintf(where, sizeof(where), tr("%s, on the VMU Pro (card %d)"), g->g.name, ch + 1);
	else snprintf(where, sizeof(where), tr("%s, on the VMU Pro"), g->g.name);
	ui_label(scr, p.x + p.w / 2, p.y + px * 11, px * 6, where, PAGE_DIM);
	int n = saves_of(c);
	if (n && selSave < n && !onSync) {
		const VmuFile* f = &c->card->files[selSave];
		int size = icon_px(px * 44), x = p.x + px * 14, y = p.y + px * 26;
		icon_cell(scr, c->icon[selSave], c->hasIcon[selSave], (SDL_Rect) { x, y, size, size }, -1);
		int tx = x + size + px * 10, tw = p.x + p.w - px * 12 - tx;
		char date[40], l2[64], l3[64];
		save_date(f, date, sizeof(date));
		snprintf(l2, sizeof(l2), "%s   %s", f->name, f->title);
		snprintf(l3, sizeof(l3), f->blocks == 1 ? tr("%s   1 block") : tr("%s   %d blocks"), date, f->blocks);
		const char* lines[3] = { f->desc[0] ? f->desc : f->name, l2, l3 };
		int caps[3] = { px * 7, px * 5, px * 5 };
		for (int k = 0; k < 3; ++k) {
			int cap = caps[k], lw = ui_font_width(k ? TF_BODY : TF_BOLD, cap, lines[k]);
			if (lw > tw && lw > 0) cap = SDL_max(cap * tw / lw, caps[k] * 6 / 10);
			ui_font_text(scr, k ? TF_BODY : TF_BOLD, tx, y + size * (2 * k + 1) / 6, cap, lines[k], k == 2 ? PAGE_DIM : PAGE_TEXT, -1);
		}
	} else {
		const char* t = onSync ? tr("Sync copies each game's card the way shown between its grids.")
		              : !c || !c->data ? tr("No card for this game here yet.") : tr("No saves on this card.");
		ui_font_text(scr, TF_BODY, p.x + p.w / 2, p.y + p.h / 2 - px * 10, px * 5, t, PAGE_DIM, 0);
	}
	/* this game's card at the sync */
	int ay = p.y + p.h - px * 16, mid = p.x + p.w / 2;
	const char* words = action_words(g);
	SDL_Color ac = g->act == VMUSYNC_ASK ? UI_WARN : ui_value_color(false);
	int dir = game_dir(g), aw = dir ? px * 14 : 0, gap = dir ? px * 4 : 0, ww = ui_font_width(TF_BOLD, px * 5, words);
	const char* sync = tr("At the sync:");
	int sw = ui_font_width(TF_BODY, px * 5, sync) + px * 4;
	int ax = mid - (sw + aw + gap + ww) / 2;
	ui_font_text(scr, TF_BODY, ax, ay, px * 5, sync, PAGE_DIM, -1);
	if (dir) arrow(scr, ax + sw + aw / 2, ay, aw, dir, ac);
	ui_font_text(scr, TF_BOLD, ax + sw + aw + gap, ay, px * 5, words, ac, -1);
}

/* A on a save: what can be done with it (the organizer, #174) */
static const char* menu_item(int k, char* buf, size_t n) {
	switch (k) {
	case 0: snprintf(buf, n, "%s", selSide == DUO ? tr("Copy to the VMU Pro") : tr("Copy to the Duo")); break;
	case 1: snprintf(buf, n, "%s", selSide == DUO ? tr("Move to the VMU Pro") : tr("Move to the Duo")); break;
	case 2: snprintf(buf, n, "%s", tr("Delete")); break;
	default: snprintf(buf, n, "%s", tr("Cancel")); break;
	}
	return buf;
}

static void draw_menu(int scr) {
	if (!menu || !nGames) return;
	int px = (int) ui_px(scr);
	int k = selSave - gridTop[selSide] * COLS;
	if (k < 0 || k >= COLS * ROWS_SHOWN) return;
	SDL_Rect cell = cellRect[selSide][k], p = page_panel(scr);
	int w = px * 70, rowH = px * 14, h = rowH * 4 + px * 6;
	int x = selSide == DUO ? cell.x + cell.w + px * 4 : cell.x - px * 4 - w;
	x = SDL_max(p.x + px * 4, SDL_min(x, p.x + p.w - px * 4 - w));
	int y = SDL_max(p.y + px * 4, SDL_min(cell.y, p.y + p.h - px * 4 - h));
	ui_panel(scr, (SDL_Rect) { x, y, w, h }, px * 3);
	for (int i = 0; i < 4; ++i) {
		SDL_Rect r = { x + px * 3, y + px * 3 + i * rowH, w - px * 6, rowH - px };
		if (i == menuSel) ui_key(scr, r, px * 3, KEY_SEL);
		char b[64];
		ui_font_text(scr, TF_BOLD, r.x + px * 5, r.y + r.h / 2, px * 5, menu_item(i, b, sizeof(b)), i == 2 && i != menuSel ? UI_WARN : PAGE_TEXT, -1);
	}
}

/* the question where both changed: which card both sides keep */
static void draw_ask(int scr) {
	if (!asking || !nGames) return;
	const Game* g = &games[cur[DUO]];
	int px = (int) ui_px(scr);
	SDL_Rect p = page_panel(scr);
	ui_dim(scr, 170);
	const char* why = g->never ? tr("Both have saves, and they haven't been synced before. Which card should both have?")
	                           : tr("Both changed since the last sync. Which card should both have?");
	const char* kept = tr("The other one is kept in the backups.");
	int qw = p.w - px * 20, tw = qw - px * 20;
	int th = ui_font_wrap_height(TF_BODY, tw, px * 4, why) + px * 2 + ui_font_wrap_height(TF_BODY, tw, px * 4, kept);
	int qh = px * 20 + th + px * 8 + px * 16 + px * 14;
	SDL_Rect q = { p.x + px * 10, p.y + p.h / 2 - qh / 2, qw, qh };
	ui_panel(scr, q, px * 4);
	ui_label(scr, q.x + q.w / 2, q.y + px * 11, px * 7, g->g.name, PAGE_TEXT);
	int y = ui_font_wrap(scr, TF_BODY, q.x + px * 10, q.y + px * 20, tw, px * 4, why, PAGE_TEXT);
	ui_font_wrap(scr, TF_BODY, q.x + px * 10, y + px * 2, tw, px * 4, kept, PAGE_DIM);
	static const char* const keys[3] = { N_("Keep the Duo's"), N_("Keep the VMU Pro's"), N_("Not now") };
	int gap = px * 4, kw = (q.w - px * 12 - gap * 2) / 3, kh = px * 16, ky = q.y + px * 20 + th + px * 8;
	for (int k = 0; k < 3; ++k) {
		SDL_Rect kr = { q.x + px * 6 + k * (kw + gap), ky, kw, kh };
		askRect[k] = kr;
		page_button(scr, kr, tr(keys[k]), askSel == k, false, false);
		if (k < 2) {
			const Card* c = k == 0 ? &g->duo : &g->pro[0];
			int n = saves_of(c);
			char what[80], date[40] = "";
			long long newest = n ? vmucard_newest(c->card) : 0;
			for (int i = 0; i < n; ++i) {
				const VmuFile* f = &c->card->files[i];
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
	draw_main(ls);
	draw_menu(ls);
	draw_ask(ls);
	if (nScreens > 1) draw_detail(ui_other_screen());
}

/* ---------------------------------------------------------------- input */

static bool hit(SDL_Rect r, int x, int y) {
	return r.w > 0 && x >= r.x && x < r.x + r.w && y >= r.y && y < r.y + r.h;
}

static void pick_game(int s, int to) {
	if (!nGames) return;
	to = (to + nGames) % nGames;
	if (ownPickers) cur[s] = to;
	else cur[DUO] = cur[PRO] = to;
	ch = 0, selSave = 0, gridTop[0] = gridTop[1] = 0;
}

static void choose(int k) {
	Game* g = &games[cur[DUO]];
	if (k == 0) g->act = VMUSYNC_TO_VMUPRO, g->chosen = true;
	else if (k == 1) g->act = VMUSYNC_TO_DUO, g->chosen = true;
	asking = false;
}

/* move in the grids: across from one side's last column to the other's first */
static void grid_move(int dx, int dy) {
	int n = saves_of(side_card(selSide)), col = selSave % COLS, row = selSave / COLS;
	if (dx) {
		col += dx;
		if (col < 0 && selSide == PRO) selSide = DUO, col = COLS - 1;
		else if (col >= COLS && selSide == DUO) selSide = PRO, col = 0;
		col = SDL_max(0, SDL_min(COLS - 1, col));
		n = saves_of(side_card(selSide));
		selSave = SDL_min(row * COLS + col, SDL_max(0, n - 1));
		return;
	}
	if (dy > 0 && (row + 1) * COLS >= n) {
		onSync = true;
		return;
	}
	if (dy < 0 && onSync) {
		onSync = false;
		return;
	}
	row = SDL_max(0, row + dy);
	selSave = SDL_min(row * COLS + col, SDL_max(0, n - 1));
}

static void use_selected(void) {
	if (onSync) {
		/* (not yet: the page is the mockups' while the owner picks; it writes nothing) */
		snprintf(status, sizeof(status), "%s", tr("The sync isn't built yet: nothing was copied."));
		return;
	}
	if (nGames && saves_of(side_card(selSide))) menu = true, menuSel = 0;
	else if (nGames && games[cur[DUO]].act == VMUSYNC_ASK) asking = true, askSel = 0;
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
		if (menu) {
			menu = false; /* (a tap anywhere closes it: its actions aren't built yet) */
			continue;
		}
		if (hit(backRect, p.x, p.y)) {
			vmusync_page_close();
			return false;
		}
		if (hit(syncRect, p.x, p.y)) onSync = true, use_selected();
		for (int s = 0; s < 2; ++s) {
			if (hit(prevRect[s], p.x, p.y)) pick_game(s, cur[s] - 1);
			if (hit(nextRect[s], p.x, p.y)) pick_game(s, cur[s] + 1);
			for (int k = 0; k < COLS * ROWS_SHOWN; ++k)
				if (cellSave[s][k] >= 0 && hit(cellRect[s][k], p.x, p.y)) {
					bool again = selSide == s && selSave == cellSave[s][k] && !onSync;
					selSide = s, selSave = cellSave[s][k], onSync = false;
					if (again) use_selected();
				}
		}
		for (int k = 0; k < MAX_CH; ++k)
			if (hit(tabRect[k], p.x, p.y)) ch = k, selSide = PRO, selSave = 0;
	}
	if (asking) {
		if (btn_pressed(B_LEFT) && askSel > 0) --askSel;
		if (btn_pressed(B_RIGHT) && askSel < 2) ++askSel;
		if (btn_pressed(B_A)) choose(askSel);
		if (btn_pressed(B_B)) asking = false;
		return true;
	}
	if (menu) {
		if (btn_pressed(B_UP) && menuSel > 0) --menuSel;
		if (btn_pressed(B_DOWN) && menuSel < 3) ++menuSel;
		if (btn_pressed(B_A)) {
			if (menuSel < 3) snprintf(status, sizeof(status), "%s", tr("Copying, moving and deleting saves aren't built yet."));
			menu = false;
		}
		if (btn_pressed(B_B)) menu = false;
		return true;
	}
	int ps = ownPickers ? selSide : DUO;
	if (btn_pressed(B_L)) pick_game(ps, cur[ps] - 1);
	if (btn_pressed(B_R)) pick_game(ps, cur[ps] + 1);
	if (btn_pressed(B_L2) && ch > 0) --ch, selSave = 0;
	if (btn_pressed(B_R2) && nGames && ch < games[cur[PRO]].nCh - 1) ++ch, selSave = 0;
	if (btn_pressed(B_LEFT) && !onSync) grid_move(-1, 0);
	if (btn_pressed(B_RIGHT) && !onSync) grid_move(1, 0);
	if (btn_pressed(B_UP)) grid_move(0, -1);
	if (btn_pressed(B_DOWN) && !onSync) grid_move(0, 1);
	if (btn_pressed(B_A)) use_selected();
	if (btn_pressed(B_Y) && nGames && games[cur[DUO]].act == VMUSYNC_ASK) asking = true, askSel = 0;
	if (btn_pressed(B_B)) {
		vmusync_page_close();
		return false;
	}
	return true;
}
