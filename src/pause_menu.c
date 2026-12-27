/* The pause menu: its pages (Game's buttons, the settings' rows), the
 * screens it opens (cheats, patches, overlays and the colour picker, the bug
 * report's note, the achievements), the card after a screenshot or a clip,
 * drawn and driven from the play session's loop (game.c). What the two
 * share: pause_menu.h. */
#include "pause_menu.h"
#include "game_screens.h"
#include "android.h"
#include "brand.h"
#include "cheats.h"
#include "clip.h"
#include "haptics.h"
#include "hotkeys.h"
#include "i18n.h"
#include "icons.h"
#include "logo.h"
#include "patch.h"
#include "paths.h"
#include "ra.h"
#include "sound.h"
#include "bezel.h"
#include "stb_image_write.h"
#include <dirent.h>
#include <limits.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

/* ---------------------------------------------------------------- menu */

static const char* menuLabels[] = {
	/* title case: drawn in Futura from the built-in images (tools/make_brand.py) */
	[M_RESUME] = N_("Resume"), [M_SWAP] = N_("Swap screens"), [M_SAVE] = N_("Save state"), [M_SCALE] = "", [M_LCD] = "", [M_FPS] = "", [M_FRAMEBUF] = "", [M_OVERLAY] = "", [M_LOGO] = "", [M_MATCH] = "", [M_REWIND] = "", [M_RESTART] = N_("Restart game"),
	[M_LOAD] = N_("Load state"), [M_CHEATS] = "Cheats", [M_PATCHES] = "Patches", [M_BUTTONS] = N_("Buttons"), [M_ACH] = "Achievements", [M_SHOT] = N_("Take screenshot"), [M_CLIP] = N_("Save clip"), [M_LIBRARY] = N_("Close game"), [M_EXIT] = N_("Close RetroDS"),
	[M_AUTOSAVE] = "", [M_AUTOLOAD] = "", [M_BUG] = N_("Submit a bug report"), [M_SLOT] = "", [M_FF] = "", [M_COLOR] = "", [M_GHOST] = "", [M_PIXLOGO] = "", [M_UNDO] = "", [M_DISC] = N_("Change disc"),
};
enum UndoKind undoKind; /* what Undo in the menu would undo (user_undo) */
static int menuItems[PAGE_ITEMS], nMenuItems;
#define ICON_SYSTEM 100 /* a toolbox: Settings > System (not a page) */
int pages[N_PAGES][PAGE_ITEMS], pageLen[N_PAGES], curPage;
#define ROW_VIS 8  /* most shown at once: more scroll */
const char* rowKeys[N_PAGES][ROW_MAX]; /* a settings page's rows: the settings' keys, or "@name" for a button that opens something */
int rowN[N_PAGES];
static int rowSel;     /* 0: the This game / All games bar; 1...: the rows */
static int rowTop;     /* the first row shown (0-based; the rows before it are scrolled off) */
static bool scopeAll;  /* the bar: changes go to all games */
static int rowPressed = -1;
static int rowDragY;       /* where a finger last moved the list from */
static bool rowDragged;    /* the finger scrolled the list: not a tap */
static bool page_is_rows(int p) {
	return p >= PG_SCREENS;
}
static const char* pageNames[N_PAGES] = { "Game", N_("Screens"), N_("Look"), "Controls", "Fast forward", "System", N_("This game") };
/* the tabs shown, in order: page numbers */
static int n_tabs(void) {
	return rowN[PG_THISGAME] ? N_PAGES : N_PAGES - 1;
}
static int tab_page(int t) {
	static const int with[N_PAGES] = { PG_GAME, PG_THISGAME, PG_SCREENS, PG_LOOK, PG_CONTROLS, PG_FF, PG_SYSTEM };
	return rowN[PG_THISGAME] ? with[t] : t;
}
static int page_tab(int p) {
	for (int t = 0; t < n_tabs(); ++t)
		if (tab_page(t) == p) return t;
	return 0;
}
/* Restart Game, Close Game and Close RetroDS ask first: chosen once, the
 * button asks ("Load Slot 2?", in red; the note says what happens); chosen again,
 * it's done. Another page, another button or closing the menu calls it off. */
static int armedItem = -1;
/* Change disc (#259): the one it would put in, the next there is after the
 * disc in the drive till left or right picks another; 0: none there */
static int discPick;
static int disc_step(int from, int d) {
	for (int k = 1; discSet && k <= DISC_SET_MAX; ++k) {
		int at = ((from - 1 + d * k) % DISC_SET_MAX + DISC_SET_MAX) % DISC_SET_MAX + 1;
		if (at != discIn && discSet->path[at - 1][0]) return at;
	}
	return 0;
}
static bool disc_choice(void) { return discset_there(discSet) > 2; }
int stateSlot;
static bool confirm_item(int item) {
	/* (and Load, and Save over a state: the owner, Dec 7, 2026) */
	return item == M_RESTART || item == M_DISC || item == M_LIBRARY || item == M_EXIT || item == M_LOAD || (item == M_SAVE && file_exists(gp.slot[stateSlot]));
}
bool menuOpen;
/* The card after a screenshot or a clip saved from the menu (the owner,
 * Dec 3, 2026): its picture (a clip's: what was on the screens as it was
 * saved, its last moment) and Share / Cancel / Save (as the face buttons sit), on the game screen with
 * the game paused (it's a state of the open menu), by touch or the pad: B
 * Cancel (the file goes), Y Share, A or START Save (the owner, Dec 7, 2026).
 * Captures asked for from outside (remote_capture) get no card. */
MenuCard card;
unsigned char* cardPx; /* the picture waiting for its card (half size, RGBA) */
int cardPxW, cardPxH;
bool shotCard, clipCard, clipPreview; /* a card wanted for this screenshot / clip; the clip's picture to take */
static void draw_card(int scr);
static void card_tap(int scr, int x, int y);
static void card_act(int which);
static int menuSel;
static int menuPressed = -1;      /* item under a finger that went down in the menu */
static int pagePress = -1;        /* the same on the Game page */
bool ignorePointerUp;      /* the tap that opened the menu */
char menuNote[200];

#define C_BTN ui_accent_color(AC_BTN)
#define C_BTN_SEL ui_accent_color(AC_BTN_SEL)
#define C_BTN_EDGE ui_accent_color(AC_EDGE)
static const SDL_Color C_DIS = { 100, 100, 120, 255 };
#define C_GOLD ui_accent_color(AC_HI)

Cheats cheats;
static SDL_Rect tab_rect(int scr, int t);
static SDL_Rect ach_area(int scr);
static SDL_Rect ach_box(int scr, int i);
static RaHead ach_head(int scr);
static SDL_Color pause_dim(void);
/* a short line over the game's picture ("Saved for this game", the cheats'
 * count): on a plain key, which follows the theme (#87: no grey reads on
 * every game's picture) */
static void over_game_text(int scr, int x, int y, int cap, const char* text, int align) {
	int w = ui_font_width(TF_BODY, cap, text) + cap * 2, h = cap * 2;
	int x0 = align < 0 ? x - cap : align > 0 ? x - w + cap : x - w / 2;
	ui_key(scr, (SDL_Rect) { x0, y - h / 2, w, h }, h / 2, KEY_PLAIN);
	ui_font_text(scr, TF_BODY, x, y, cap, text, C_TEXT, align);
}

/* Every label a pause-menu button can show, for sizing the text so the
 * widest fits (item_label gives the current one). */
static const char* const allLabels[] = {
	N_("Resume"), N_("Restart game"), N_("Are you sure?"), N_("Save state"), N_("Load state"), "Cheats", "Patches", "Achievements",
	N_("Take screenshot"), N_("Close game"), N_("Close RetroDS"), N_("Submit a bug report"),
	"\u2039   Slot 0: Sep 30, 12:59 PM   \u203A", /* (the slot row, with its arrows) */
};
/* the labels of the half-width buttons, which fit in half the width */
static const char* const halfLabels[] = {
	N_("Save state"), N_("Load state"), "Save state 0", "Load state 0", N_("Resume"), N_("Restart game"), N_("Are you sure?"),
	"Cheats", "Patches", N_("Take screenshot"), N_("Submit a bug report"),
};

/* The pause menu's layout: buttons across the whole screen (a small margin
 * at the edges), all the same size on every page, as tall as the page with
 * the most buttons allows (with the page tabs above and a line for notes
 * below), and the text as big as the button height and the widest label
 * allow. */
typedef struct {
	int margin, w, h, gap; /* buttons: x = margin, width w, height h, gap between them */
	int tabY, top;         /* the tab row's y; the first button's y */
	int cap, tabCap, noteCap, pad, rad;
	int prompt;            /* L1 / R1 prompt width, beside the tabs */
} MenuGeom;

static MenuGeom menu_geom(int scr) {
	static MenuGeom cache;
	static int cw = -1, ch = -1, cn = -1, ct = -1; /* (the screen, the most rows, the tabs) */
	SDL_Rect r = screens[scr].rect;
	int n = 1;
	for (int p = 0; p < N_PAGES; ++p) {
		int row[PAGE_ITEMS], side[PAGE_ITEMS];
		/* (the Game page's buttons fill the screen below the tabs: item_rect) */
		if (page_is_rows(p)) n = SDL_max(n, SDL_min(rowN[p], ROW_VIS) + 1);
		(void) row, (void) side;
	}
	if (r.w == cw && r.h == ch && n == cn && n_tabs() == ct) return cache;
	MenuGeom g;
	float px = ui_px(scr);
	g.margin = px * 4;
	g.w = r.w - g.margin * 2;
	/* margin, tab row (h), gap (h * 0.4), n rows (h) with gaps (h * 0.2),
	 * the note line (h * 0.7), margin */
	g.h = (int) ((r.h - g.margin * 2) / (1.0 + 0.4 + n + 0.2 * (n - 1) + 0.7));
	g.gap = g.h / 5;
	g.tabY = g.margin;
	g.top = g.tabY + g.h + g.h * 2 / 5;
	g.pad = g.h / 3;
	g.rad = SDL_max(2, g.h / 5);
	/* text: capitals at most 40% of the button, and the widest label fits */
	int ref = 100, widest = 1;
	for (size_t i = 0; i < sizeof(allLabels) / sizeof(*allLabels); ++i)
		widest = SDL_max(widest, ui_label_width(scr, ref, allLabels[i]));
	g.cap = SDL_min(g.h * 2 / 5, (g.w - g.pad * 2) * ref / widest);
	widest = 1;
	for (size_t i = 0; i < sizeof(halfLabels) / sizeof(*halfLabels); ++i)
		widest = SDL_max(widest, ui_label_width(scr, ref, halfLabels[i]));
	for (int k = 0; k < 2; ++k) { /* (the slot buttons: "Save state 0", "Load state 0" in the language's words) */
		char b[96];
		snprintf(b, sizeof(b), k ? tr("Load state %d") : tr("Save state %d"), 0);
		widest = SDL_max(widest, ui_label_width(scr, ref, b));
	}
	g.cap = SDL_min(g.cap, ((g.w - g.gap) / 2 - g.pad * 2) * ref / widest);
	g.noteCap = g.cap * 4 / 5;
	/* the tabs share the row between the L1 / R1 prompts, each as wide as its name needs */
	g.prompt = g.h * 9 / 10;
	int nt = n_tabs(), tabsW = g.w - (g.prompt + g.gap) * 2 - g.gap * (nt - 1), names = 0;
	for (int t = 0; t < nt; ++t) names += ui_label_width(scr, ref, pageNames[tab_page(t)]);
	/* each tab: its name plus pad on both sides */
	g.tabCap = SDL_min(g.cap, (tabsW - g.pad * 2 * nt) * ref / SDL_max(1, names));
	g.rad = SDL_max(2, g.h / 5);
	cache = g, cw = r.w, ch = r.h, cn = n, ct = n_tabs();
	return g;
}

/* The pause menu's save slot (0-9): Save State and Load State use it.
 * At start, the slot saved to last (or 0). */
int stateSlot;
void slot_pick_newest(void) {
	time_t best = 0;
	stateSlot = 0;
	for (int i = 0; i < 10; ++i) {
		struct stat st;
		if (stat(gp.slot[i], &st) == 0 && st.st_mtime > best) best = st.st_mtime, stateSlot = i;
	}
}
/* What's in a slot shared with RetroArch (issue #39), looked at again
 * only when the file changes */
static StateFileKind slot_kind(int i, const struct stat* st, bool* fromRetrods) {
	static struct {
		char path[1024];
		time_t time;
		off_t size;
		StateFileKind kind;
		bool retrods;
	} seen[10];
	if (strcmp(seen[i].path, gp.slot[i]) || seen[i].time != st->st_mtime || seen[i].size != st->st_size) {
		snprintf(seen[i].path, sizeof(seen[i].path), "%s", gp.slot[i]);
		seen[i].time = st->st_mtime, seen[i].size = st->st_size;
		seen[i].kind = emu_state_file_kind(&emu, gp.slot[i], &seen[i].retrods);
	}
	*fromRetrods = seen[i].retrods;
	return seen[i].kind;
}
/* When slot i was saved ("Today, 1:45 PM", "Oct 31, 1:45 PM", "Oct 31,
 * 2025"; shared with RetroArch, also who saved it: ", RetroArch", or
 * "Another emulator's"): false if it's empty */
static bool slot_when(int i, char* buf, size_t n) {
	struct stat st;
	if (stat(gp.slot[i], &st) != 0) {
		snprintf(buf, n, "%s", tr("Empty"));
		return false;
	}
	const char* by = "";
	if (gp.raDir[0]) {
		bool fromRetrods;
		StateFileKind k = slot_kind(i, &st, &fromRetrods);
		if (k == STATE_FILE_OTHER_CORE || k == STATE_FILE_UNREADABLE) {
			snprintf(buf, n, "%s", k == STATE_FILE_OTHER_CORE ? tr("Another emulator's"): tr("Can't be read"));
			return true;
		}
		if (!fromRetrods) by = N_(", RetroArch");
	}
	struct tm t, now;
	time_t tn = time(NULL);
	localtime_r(&st.st_mtime, &t);
	localtime_r(&tn, &now);
	static const char* const mon[12] = { N_("Jan"), N_("Feb"), N_("Mar"), N_("Apr"), N_("May"), N_("Jun"), N_("Jul"), N_("Aug"), N_("Sep"), N_("Oct"), N_("Nov"), N_("Dec")};
	char hm[24];
	snprintf(hm, sizeof(hm), "%d:%02d %s", (t.tm_hour + 11) % 12 + 1, t.tm_min, t.tm_hour < 12 ? tr("AM"): tr("PM"));
	if (t.tm_year != now.tm_year) snprintf(buf, n, "%s %d, %d%s", tr(mon[t.tm_mon]), t.tm_mday, t.tm_year + 1900, tr(by));
	else if (t.tm_yday == now.tm_yday) snprintf(buf, n, tr("Today, %s%s"), hm, tr(by));
	else snprintf(buf, n, "%s %d, %s%s", tr(mon[t.tm_mon]), t.tm_mday, hm, tr(by));
	return true;
}

/* Each slot's picture: the game as it was saved, kept beside the state as
 * <state>.png (where RetroArch keeps its own). Read when the menu opens
 * (slot_pics_dirty), each made with round corners for the size it's shown
 * at. A state saved before pictures were kept has none (the game's logo
 * stands in). */
static struct {
	bool known, has, pic;   /* looked at; a state in it; its picture read */
	char when[64];
	SDL_Surface* src;
	SDL_Texture* tex[2];
	int texW, texRad;
} slotInfo[10];
void slot_pic_path(const char* state, char* out, size_t n) {
	snprintf(out, n, "%s.png", state);
}
void slot_pics_dirty(void) {
	for (int i = 0; i < 10; ++i) slotInfo[i].known = false;
}
void slot_pics_free(void) {
	for (int i = 0; i < 10; ++i) {
		ui_free_image(slotInfo[i].tex);
		if (slotInfo[i].src) SDL_FreeSurface(slotInfo[i].src);
		slotInfo[i].src = NULL;
		slotInfo[i].known = false;
	}
}
SDL_Surface* image_load(const char* path); /* image.c */
static void slot_look(int i) {
	if (slotInfo[i].known) return;
	ui_free_image(slotInfo[i].tex);
	if (slotInfo[i].src) SDL_FreeSurface(slotInfo[i].src);
	slotInfo[i].src = NULL;
	slotInfo[i].known = true;
	slotInfo[i].has = slot_when(i, slotInfo[i].when, sizeof(slotInfo[i].when));
	slotInfo[i].pic = false;
	if (!slotInfo[i].has) return;
	char f[1200];
	slot_pic_path(gp.slot[i], f, sizeof(f));
	SDL_Surface* s = file_exists(f) ? image_load(f) : NULL;
	if (s) slotInfo[i].src = SDL_ConvertSurfaceFormat(s, SDL_PIXELFORMAT_RGBA32, 0), SDL_FreeSurface(s);
	slotInfo[i].pic = slotInfo[i].src != NULL;
}
/* slot i's picture shown w pixels wide with corners of radius rad (NULL: none) */
static SDL_Texture** slot_pic(int i, int w, int rad, int* pw, int* ph) {
	slot_look(i);
	SDL_Surface* src = slotInfo[i].src;
	if (!src) return NULL;
	if (!slotInfo[i].tex[0] && !slotInfo[i].tex[1]) slotInfo[i].texW = 0;
	if (slotInfo[i].texW != w || slotInfo[i].texRad != rad) {
		ui_free_image(slotInfo[i].tex);
		SDL_Surface* c = SDL_ConvertSurfaceFormat(src, SDL_PIXELFORMAT_RGBA32, 0);
		if (!c) return NULL;
		float rs = (float) rad * c->w / SDL_max(1, w), rsy = (float) rad * c->h / SDL_max(1, w * 3 / 4);
		for (int y = 0; y < c->h; ++y) {
			Uint8* p = (Uint8*) c->pixels + y * c->pitch;
			float cy = y < rsy ? (rsy - y - 0.5f) / rsy : y >= c->h - rsy ? (y - (c->h - rsy) + 0.5f) / rsy : 0;
			if (cy <= 0) continue;
			for (int x = 0; x < c->w; ++x, p += 4) {
				float cx = x < rs ? (rs - x - 0.5f) / rs : x >= c->w - rs ? (x - (c->w - rs) + 0.5f) / rs : 0;
				if (cx <= 0) continue;
				float d = sqrtf(cx * cx + cy * cy); /* (1: the corner's edge) */
				float a = SDL_clamp((1.f - d) * rad + 0.5f, 0.f, 1.f);
				p[3] = (Uint8) (p[3] * a);
			}
		}
		slotInfo[i].texW = w, slotInfo[i].texRad = rad;
		ui_load_surface(c, slotInfo[i].tex, pw, ph, true);
	}
	*pw = src->w, *ph = src->h;
	return slotInfo[i].tex;
}
/* the picture for a state just saved: the game's picture now */
int stbi_write_png(char const* filename, int w, int h, int comp, const void* data, int stride_in_bytes);
void slot_pic_write(const char* state) {
	char f[1200];
	slot_pic_path(state, f, sizeof(f));
	remove(f);
	if (!emu.fb || emu.w <= 0 || emu.h <= 0) return;
	unsigned char* px = malloc((size_t) emu.w * emu.h * 4);
	if (!px) return;
	for (int i = 0; i < emu.w * emu.h; ++i) {
		uint32_t c = emu.fb[i];
		px[i * 4] = c & 0xFF, px[i * 4 + 1] = (c >> 8) & 0xFF, px[i * 4 + 2] = (c >> 16) & 0xFF, px[i * 4 + 3] = 255;
	}
	if (!stbi_write_png(f, emu.w, emu.h, 4, px, emu.w * 4)) remove(f);
	free(px);
}
static void slot_step(int d) {
	stateSlot = (stateSlot + d + 10) % 10;
	menuNote[0] = 0;
}

static bool item_enabled(int item) {
	if (item == M_CHEATS) return cheats.n > 0;
	if (item == M_DISC) return discset_there(discSet) > 1;
	if (item == M_UNDO) return undoKind != UNDO_NONE;  /* (always there, so nothing moves when it can be used) */
	return item != M_LOAD || file_exists(gp.slot[stateSlot]);
}

/* ---------------------------------------------------------------- cheats screen
 *
 * "Cheats" on the Game page opens a list of the game's cheats with an On/Off
 * pill each: D-pad / A to toggle, L/R a page at a time, B (or the Back box)
 * back to the menu. Touch: tap a cheat to toggle it, drag to scroll. */
bool cheatsOpen;
/* "Achievements" (RetroAchievements signed in): the list from ra.c, under
 * the same Back / title boxes. D-pad scrolls, L/R a page, B back. */
static bool achOpen;
static bool achPressed; /* (a finger down on the page, not the header) */
static int cheatSel;                 /* row index */
static int cheatScroll;              /* pixels */
static int cheatRows[CHEAT_MAX_FILES + 1024], nCheatRows; /* >= 0 cheat index, < 0 file header (-1 - file) */
static int cheatPressRow = -1, cheatPressY, cheatPressScroll;
static bool cheatDragging;

static void build_cheat_rows(void) {
	nCheatRows = 0;
	for (int f = 0; f < cheats.nFiles; ++f) {
		if (cheats.nFiles > 1) cheatRows[nCheatRows++] = -1 - f;
		for (int i = 0; i < cheats.n && nCheatRows < (int) SDL_arraysize(cheatRows); ++i) {
			if (cheats.items[i].file == f) cheatRows[nCheatRows++] = i;
		}
	}
}

typedef struct {
	float px;
	int tpx, top, rowH, gap, x, w, listH, footY;
} CheatGeom;

static CheatGeom cheat_geom(int scr) {
	CheatGeom g;
	SDL_Rect r = screens[scr].rect;
	g.px = ui_px(scr);
	g.tpx = SDL_max(2, g.px * 3 / 4);
	g.top = g.px * 26;
	g.rowH = g.tpx * 7 + g.px * 5;
	g.gap = g.px * 2;
	g.x = g.px * 4; /* the pause menu's margin */
	g.w = r.w - g.px * 8;
	g.footY = r.h - g.tpx * 9 * 2 - g.px * 5;
	g.listH = g.footY - g.px * 6 - g.top;
	return g;
}

static int cheat_max_scroll(const CheatGeom* g) {
	return SDL_max(0, nCheatRows * (g->rowH + g->gap) - g->gap - g->listH);
}

static void cheat_keep_visible(int scr) {
	CheatGeom g = cheat_geom(scr);
	int y = cheatSel * (g.rowH + g.gap);
	if (y < cheatScroll) cheatScroll = y;
	if (y + g.rowH > cheatScroll + g.listH) cheatScroll = y + g.rowH - g.listH;
	cheatScroll = SDL_clamp(cheatScroll, 0, cheat_max_scroll(&g));
}

static void cheat_move(int dir) {
	int i = cheatSel;
	for (int k = 0; k < nCheatRows; ++k) {
		i += dir;
		if (i < 0 || i >= nCheatRows) return;
		if (cheatRows[i] >= 0) {
			cheatSel = i;
			cheat_keep_visible(ui_touch_screen());
			return;
		}
	}
}

static void open_cheats(void) {
	build_cheat_rows();
	cheatsOpen = true;
	cheatSel = 0;
	cheatScroll = 0;
	if (nCheatRows && cheatRows[0] < 0) cheat_move(1);
	cheatPressRow = -1;
}

/* the player's cheats, then a game's own codes (YI-18) */
void game_cheats_apply(void) {
	cheats_apply(&cheats, &emu);
	if (gm->cheat_codes) gm->cheat_codes(&emu);
}

static void toggle_cheat(int row) {
	if (row < 0 || row >= nCheatRows || cheatRows[row] < 0) return;
	Cheat* c = &cheats.items[cheatRows[row]];
	c->on = !c->on;
	haptics_tick(); /* (#109) */
	game_cheats_apply();
	cheats_save(&cheats);
}

/* row under screen-local y, or -1 */
static int cheat_row_at(int scr, int x, int y) {
	CheatGeom g = cheat_geom(scr);
	if (y < g.top || y >= g.top + g.listH || x < g.x || x >= g.x + g.w) return -1;
	int ly = y - g.top + cheatScroll;
	int row = ly / (g.rowH + g.gap);
	if (ly % (g.rowH + g.gap) >= g.rowH || row >= nCheatRows) return -1;
	return row;
}

/* fits s into maxChars, ending in "..." when cut */
/* s in Barlow, cut short with "..." if it's wider than maxW. */
static void fit_text(char* out, size_t size, int font, int capPx, const char* s, int maxW) {
	snprintf(out, size, "%s", s);
	if (ui_font_width(font, capPx, out) <= maxW) return;
	size_t n = strlen(out);
	while (n > 0) {
		do --n; while (n > 0 && ((unsigned char) out[n] & 0xC0) == 0x80); /* whole UTF-8 characters */
		snprintf(out, size, "%.*s...", (int) n, s);
		if (ui_font_width(font, capPx, out) <= maxW) return;
	}
}

static void draw_cheats(int scr) {
	CheatGeom g = cheat_geom(scr);
	SDL_Rect r = screens[scr].rect;
	float px = g.px;
	int rad = menu_geom(scr).rad, cap = menu_geom(scr).cap;
	/* top: Back box (where the Game tab is) and the title */
	SDL_Rect b = tab_rect(scr, 0), t = tab_rect(scr, 1);
	ui_fill_round(scr, b, C_BTN, rad);
	ui_label(scr, b.x + b.w / 2, b.y + b.h / 2, cap, "Back", ui_ink_on(C_BTN));
	ui_fill_round(scr, t, C_BTN_EDGE, rad);
	ui_label(scr, t.x + t.w / 2, t.y + t.h / 2, cap, "Cheats", ui_ink_on(C_BTN_EDGE));
	/* (the list on a glass panel: rows as text, a faint line between them) */
	ui_panel(scr, (SDL_Rect) { g.x - (int) (px * 2), g.top - (int) (px * 2), g.w + (int) (px * 4), g.listH + (int) (px * 4) }, rad);
	SDL_Rect clip = { screens[scr].rect.x, screens[scr].rect.y + g.top, r.w, g.listH };
	ui_clip(scr, &clip);
	int tcap = g.tpx * 5; /* Barlow capitals, about the pixel font's height */
	int pillW = ui_label_width(scr, tcap, "Off") + px * 8;
	int nameW = g.w - pillW - px * 10;
	for (int i = 0; i < nCheatRows; ++i) {
		int y = g.top + i * (g.rowH + g.gap) - cheatScroll;
		if (y + g.rowH <= g.top || y >= g.top + g.listH) continue;
		char line[300];
		if (cheatRows[i] < 0) {
			const CheatFile* f = &cheats.files[-1 - cheatRows[i]];
			fit_text(line, sizeof(line), TF_BOLD, tcap, f->label, g.w - px * 4);
			ui_font_text(scr, TF_BOLD, g.x + px * 2, y + g.rowH / 2, tcap, line, C_GOLD, -1);
			continue;
		}
		const Cheat* c = &cheats.items[cheatRows[i]];
		bool sel = i == cheatSel;
		SDL_Rect row = { g.x, y, g.w, g.rowH };
		if (sel) ui_key(scr, row, rad, KEY_SEL);
		if (i + 1 < nCheatRows && !sel && i + 1 != cheatSel) ui_group_line(scr, g.x + px * 4, y + g.rowH + g.gap / 2, g.w - px * 8);
		fit_text(line, sizeof(line), TF_BODY, tcap, c->desc, nameW);
		ui_font_text(scr, TF_BODY, g.x + px * 4, y + g.rowH / 2, tcap, line, C_TEXT, -1);
		SDL_Rect pill = { g.x + g.w - pillW - px * 3, y + px * 2, pillW, g.rowH - px * 4 };
		/* (On green, Off dark, or pale in the light theme; each pill's ink
		 * as given, not the light theme's ink for text on its panel: #87) */
		bool pale = !c->on && ui_theme_light();
		SDL_Color pc = c->on ? (SDL_Color) { 64, 168, 112, 255 } : pale ? (SDL_Color) { 205, 206, 214, 255 } : (SDL_Color) { 60, 56, 84, 255 };
		ui_fill_round(scr, pill, pc, px * 2);
		if (!pale) ui_dark_layer(scr, pill);
		ui_label(scr, pill.x + pill.w / 2, pill.y + pill.h / 2, tcap, c->on ? "On" : "Off",
		         c->on || pale ? ui_ink_on(pc) : (SDL_Color) { 160, 156, 184, 255 });
	}
	ui_clip(scr, NULL);
	/* scroll bar */
	int maxS = cheat_max_scroll(&g);
	if (maxS > 0) {
		int total = g.listH + maxS;
		int bh = SDL_max(px * 6, g.listH * g.listH / total);
		int by = g.top + (g.listH - bh) * cheatScroll / maxS;
		ui_fill_round(scr, (SDL_Rect) { r.w - px * 4, by, px * 2, bh }, C_BTN_EDGE, px);
	}
	/* footer: the selected cheat's whole name when the row had to cut it */
	if (cheatSel >= 0 && cheatSel < nCheatRows && cheatRows[cheatSel] >= 0 &&
	    ui_font_width(TF_BODY, tcap, cheats.items[cheatRows[cheatSel]].desc) > nameW) {
		ui_font_wrap(scr, TF_BODY, px * 6, g.footY - tcap / 2, r.w - px * 12, tcap, cheats.items[cheatRows[cheatSel]].desc,
		             C_GOLD);
	}
	char count[48];
	snprintf(count, sizeof(count), tr("%d on"), cheats_on(&cheats));
	over_game_text(scr, r.w - px * 4, r.h - g.tpx * 5, tcap, count, 1);
}

/* ---------------------------------------------------------------- patches screen (GEN-9)
 *
 * "Patches" on the Extras page: the game's patches folder's files with an
 * On/Off pill each, the file beside the ROM (always on, applied first), and
 * two switches for the patched game's own battery save and states. The ones
 * on come first, numbered in the order they're applied; X (or a tap on the
 * number) picks one up to move it. Switching a patch asks first: A again
 * restarts the game with the change, Y keeps it for later, B calls it off;
 * while the choice isn't what the game started with, a "Restart" row at the
 * top does it. Each patch is tried on the ROM as the list opens, and the
 * ones on are tried together, in order, so the list can say which can't
 * follow which (a UPS, BPS or xdelta is made for the unchanged ROM) and which
 * change the same bytes. */
PatchChoice patchChoice;  /* as chosen (saved as it changes) */
PatchChoice patchStarted; /* as the game started */
char patchDir[1024];
bool patchReload; /* the game restarted for a patch switched on or off: no auto-load */
bool patchReloadNext;
/* (GEN-9) a change that can't upset the saves: the moment saved here before
 * the game reopens with it, and loaded straight back, so it carries on */
bool patchHandoffNext;
char patchHandoff[1100];
enum { PR_RESTART, PR_SAVE, PR_STATES, PR_HEADER, PR_SUMMARY, PR_BESIDE, PR_PATCH, PR_EMPTY };
/* what each file does to the ROM on its own (worked out as the list opens) */
typedef struct {
	uint32_t from, to; /* [from, to) */
} ByteRange;
typedef struct {
	char file[256];
	char note[300];
	bool usable;       /* applies to this ROM on its own */
	ByteRange* ranges; /* (usable) the bytes it changes */
	int nRanges;
	/* a patch RetroDS knows (src/dumps_data.h: none since Dec 8, 2026), the ROMs it's made for, and
	 * what to say when it goes on one of them (an optional patch: on
	 * another patch's result, found when they're tried together) */
	const KnownPatch* known;
	uint32_t bases[8];
	int nBases;
	bool baseOk; /* made for this ROM (or for any of its release's) */
	char okNote[300];
} PatchInfo;
#define PATCH_ROWS 70
static PatchInfo patchInfo[PATCH_ROWS];
static int nPatchInfo;
static bool patchBesideAt0; /* patchInfo[0] is the file beside the ROM */
typedef struct {
	int kind;
	char file[256]; /* (PR_PATCH, PR_BESIDE) its file name */
	char label[300];
	char note[600]; /* the footer's text when it's selected */
	bool usable;    /* (PR_PATCH) can be switched on */
	int order;      /* (PR_PATCH) its place among the ones on, from 0, or -1 */
	int chain;      /* (on) 0 applies, 1 applies but shares bytes with one above, 2 fails where it is */
} PatchRow;
static PatchRow patchRows[PATCH_ROWS + 8];
static int nPatchRows, patchSel, patchScroll, patchArmed = -1;
bool patchesOpen, patchMoving;
static char patchNote[300];
static int patchPressRow = -1, patchPressY, patchPressScroll;
static bool patchDragging;

static PatchRow* patch_row_add(int kind, const char* file, const char* label, const char* note, bool usable) {
	if (nPatchRows >= PATCH_ROWS + 8) return NULL;
	PatchRow* r = &patchRows[nPatchRows++];
	memset(r, 0, sizeof(*r));
	r->kind = kind;
	r->order = -1;
	snprintf(r->file, sizeof(r->file), "%s", file ? file : "");
	snprintf(r->label, sizeof(r->label), "%s", label);
	snprintf(r->note, sizeof(r->note), "%s", note ? note : "");
	r->usable = usable;
	return r;
}

static int patch_name_cmp(const void* a, const void* b) {
	return strcasecmp((const char*) a, (const char*) b);
}

static uint8_t* patch_file_read(const char* path, size_t* n) {
	*n = 0;
	uint8_t* p = NULL;
	FILE* f = fopen(path, "rb");
	if (!f) return NULL;
	fseek(f, 0, SEEK_END);
	long len = ftell(f);
	rewind(f);
	if (len > 0 && len <= 64L * 1024 * 1024 && (p = malloc((size_t) len)) && fread(p, 1, (size_t) len, f) == (size_t) len)
		*n = (size_t) len;
	else {
		free(p);
		p = NULL;
	}
	fclose(f);
	return p;
}

/* the bytes out changes from rom (gaps under 16 bytes joined; past rom's end, all) */
static void patch_ranges(const uint8_t* rom, size_t romN, const uint8_t* out, size_t outN, PatchInfo* pi) {
	int cap = 0;
	size_t n = romN < outN ? romN : outN;
	for (size_t i = 0; i < n;) {
		if (rom[i] == out[i]) {
			++i;
			continue;
		}
		size_t j = i + 1, same = 0;
		while (j < n && same < 16) {
			same = rom[j] == out[j] ? same + 1 : 0;
			++j;
		}
		ByteRange br = { (uint32_t) i, (uint32_t) (j - same) };
		if (pi->nRanges == cap) {
			cap = cap ? cap * 2 : 64;
			ByteRange* nr = realloc(pi->ranges, sizeof(ByteRange) * (size_t) cap);
			if (!nr) return;
			pi->ranges = nr;
		}
		pi->ranges[pi->nRanges++] = br;
		i = j;
	}
	if (outN > romN) {
		ByteRange* nr = realloc(pi->ranges, sizeof(ByteRange) * (size_t) (pi->nRanges + 1));
		if (!nr) return;
		pi->ranges = nr;
		pi->ranges[pi->nRanges++] = (ByteRange) { (uint32_t) romN, (uint32_t) outN };
	}
}

static bool patch_overlap(const PatchInfo* a, const PatchInfo* b) {
	int i = 0, j = 0;
	while (i < a->nRanges && j < b->nRanges) {
		if (a->ranges[i].to <= b->ranges[j].from) ++i;
		else if (b->ranges[j].to <= a->ranges[i].from) ++j;
		else return true;
	}
	return false;
}

/* what a ROM the patches made is ("Tested romhack: ..." / "Untested ...") */
static void patch_result_text(const uint8_t* out, size_t outN, char* note, size_t size) {
	const char* name = NULL;
	switch (profile_dump(emu.gameCode, emu_crc32(0, out, outN), &name)) {
	case DUMP_MOD_TESTED: snprintf(note, size, tr("Tested romhack: %s"), name); break;
	case DUMP_MOD: snprintf(note, size, tr("Known romhack: %s, untested"), name); break;
	case DUMP_TESTED:
	case DUMP_OFFICIAL: snprintf(note, size, tr("Turns this ROM into another official release: %s"), name ? name : ""); break;
	default: snprintf(note, size, tr("Untested: the second screen may not work with it")); break;
	}
}

/* a known patch's note when it goes on the ROM it's made for */
static void patch_known_text(const KnownPatch* k, const uint8_t* out, size_t outN, char* note, size_t size) {
	const char* name = NULL;
	DumpKind d = out ? profile_dump(emu.gameCode, emu_crc32(0, out, outN), &name) : DUMP_MODIFIED;
	if (d == DUMP_MOD_TESTED) snprintf(note, size, tr("Known %s patch, tested: %s"), k->kind, k->name);
	else snprintf(note, size, tr("Known %s patch, untested: %s. The second screen may not work with it"), k->kind, k->name);
}

/* what a patch does to this ROM, on its own */
static void patch_describe(const uint8_t* rom, size_t romN, uint32_t romCrc, const char* path, PatchInfo* pi) {
	size_t pn = 0;
	uint8_t* p = patch_file_read(path, &pn);
	uint8_t* out = NULL;
	size_t outN = 0;
	int r = pn && rom ? patch_apply(p, pn, rom, romN, &out, &outN) : PATCH_UNREADABLE;
	/* known (src/dumps_data.h: none listed)? Made for this ROM? */
	pi->known = NULL;
	pi->nBases = 0;
	pi->baseOk = false;
	const KnownPatch* k;
	for (int i = 0; pn && (k = profile_patch(p, pn, i)); ++i) {
		if (strcmp(k->code, emu.gameCode) && k->code[0]) continue; /* (another game's, with the same file) */
		if (!pi->known) pi->known = k;
		if (!k->base || k->base == romCrc) pi->baseOk = true, pi->known = k;
		else if (pi->nBases < 8) pi->bases[pi->nBases++] = k->base;
	}
	bool compressed = pn && patch_xdelta_compressed(p, pn);
	free(p);
	pi->usable = r == PATCH_APPLIED;
	if (pi->known && r == PATCH_APPLIED) patch_known_text(pi->known, out, outN, pi->okNote, sizeof(pi->okNote));
	if (r == PATCH_WRONG_ROM && pi->known) {
		snprintf(pi->note, sizeof(pi->note), tr("Known %s patch: %s, made for %s: it can't be switched on for this ROM"), pi->known->kind,
		         pi->known->name, pi->known->baseName);
	} else if (r == PATCH_WRONG_ROM) {
		snprintf(pi->note, sizeof(pi->note), tr("Made for another version of the game: it can't be switched on for this ROM"));
	} else if (r != PATCH_APPLIED && compressed) {
		snprintf(pi->note, sizeof(pi->note),
		         tr("An xdelta made with compression, which RetroDS can't read: patch the ROM with it beforehand, or make it again without (xdelta3 -S none)"));
	} else if (r != PATCH_APPLIED) {
		snprintf(pi->note, sizeof(pi->note), tr("Can't be read: not a patch, or damaged"));
	} else if (pi->known && !pi->baseOk) {
		/* an IPS can't say which ROM it's for: the list knows */
		snprintf(pi->note, sizeof(pi->note), tr("Known %s patch: %s, made for %s. This ROM is another version: it may break the game"),
		         pi->known->kind, pi->known->name, pi->known->baseName);
	} else if (pi->known) {
		snprintf(pi->note, sizeof(pi->note), "%s", pi->okNote);
	} else {
		patch_result_text(out, outN, pi->note, sizeof(pi->note));
	}
	if (r == PATCH_APPLIED) patch_ranges(rom, romN, out, outN, pi);
	free(out);
}

static PatchInfo* patch_info(const char* file) {
	for (int i = patchBesideAt0 ? 1 : 0; i < nPatchInfo; ++i)
		if (!strcmp(patchInfo[i].file, file)) return &patchInfo[i];
	return NULL;
}

static void patch_title_type(const char* file, char* out, size_t size) {
	char title[256], type[8] = "";
	patch_title(file, title, sizeof(title));
	const char* ext = strrchr(file, '.');
	if (ext && (!strcasecmp(ext, ".xdelta") || !strcasecmp(ext, ".vcdiff"))) snprintf(type, sizeof(type), "xdelta");
	else
		for (int k = 0; ext && ext[k + 1] && k < 3; ++k) type[k] = (char) toupper((unsigned char) ext[k + 1]);
	snprintf(out, size, "%s (%s)", title, type);
}

/* The rows, from patchInfo and the choice; the selection kept on the same
 * row. With more than one patch to apply, they're tried together. */
static void patch_rebuild(void) {
	int selKind = patchSel >= 0 && patchSel < nPatchRows ? patchRows[patchSel].kind : PR_SAVE;
	char selFile[256];
	snprintf(selFile, sizeof(selFile), "%s", patchSel >= 0 && patchSel < nPatchRows ? patchRows[patchSel].file : "");
	nPatchRows = 0;
	if (!patch_choice_same(&patchChoice, &patchStarted))
		patch_row_add(PR_RESTART, NULL, "Patches changed since the game started",
		              "The patches aren't as the game started: restart it to play with them (or they're used from the next start)", true);
	patch_row_add(PR_SAVE, NULL, "Separate battery save",
	              "With a patch on, the game keeps its own battery save (\"<game> + <patch>\"): off, it uses the original's", true);
	patch_row_add(PR_STATES, NULL, "Separate save states",
	              "With a patch on, the game keeps its own save states: off, it uses the original's (a state can come out garbled in the other)", true);
	char folder[300];
	const char* slash = strrchr(patchDir, '/');
	snprintf(folder, sizeof(folder), tr("In patches/%s"), slash ? slash + 1 : patchDir);
	patch_row_add(PR_HEADER, NULL, folder, NULL, false);
	int summaryAt = nPatchRows;
	int nApply = (patchBesideAt0 ? 1 : 0) + patchChoice.nOn;
	if (nApply > 1) patch_row_add(PR_SUMMARY, NULL, "", NULL, false);
	if (patchBesideAt0) {
		PatchInfo* pi = &patchInfo[0];
		char label[300], full[600];
		snprintf(label, sizeof(label), tr("%s (beside the ROM)"), pi->file);
		snprintf(full, sizeof(full), tr("Always on, applied first (RetroArch's way: a patch named as the ROM). %s"), pi->note);
		patch_row_add(PR_BESIDE, pi->file, label, full, false);
	}
	/* the ones on, in order */
	for (int i = 0; i < patchChoice.nOn; ++i) {
		PatchInfo* pi = patch_info(patchChoice.on[i]);
		char label[300], t[280];
		patch_title_type(patchChoice.on[i], t, sizeof(t));
		if (nApply > 1) snprintf(label, sizeof(label), "%d. %s", i + 1, t);
		else snprintf(label, sizeof(label), "%s", t);
		PatchRow* r = patch_row_add(PR_PATCH, patchChoice.on[i], label,
		                            pi ? pi->note : "Not in the folder anymore: it's left out", pi && pi->usable);
		if (r) r->order = i;
	}
	/* the rest, by name */
	int first = patchBesideAt0 ? 1 : 0;
	for (int i = first; i < nPatchInfo; ++i) {
		if (patch_choice_find(&patchChoice, patchInfo[i].file) >= 0) continue;
		char t[280];
		patch_title_type(patchInfo[i].file, t, sizeof(t));
		patch_row_add(PR_PATCH, patchInfo[i].file, t, patchInfo[i].note, patchInfo[i].usable);
	}
	if (nPatchInfo == first) {
		char note[1300];
		snprintf(note, sizeof(note), tr("Put .ips, .ups, .bps or .xdelta files in %s"), patchDir);
		patch_row_add(PR_EMPTY, NULL, "No patches here yet", note, false);
	}
	/* together, in order, as the game will apply them */
	if (nApply > 1) {
		size_t romN = 0;
		uint8_t* rom = emu_rom_read_all(romPath, &romN);
		const PatchInfo* appliedInfo[PATCH_ON_MAX + 1];
		const char* appliedName[PATCH_ON_MAX + 1];
		int nApplied = 0;
		for (int k = 0; rom && k < nApply; ++k) {
			bool beside = patchBesideAt0 && k == 0;
			const char* file = beside ? patchInfo[0].file : patchChoice.on[k - (patchBesideAt0 ? 1 : 0)];
			PatchInfo* pi = beside ? &patchInfo[0] : patch_info(file);
			PatchRow* row = NULL;
			for (int j = 0; j < nPatchRows; ++j)
				if ((patchRows[j].kind == (beside ? PR_BESIDE : PR_PATCH)) && !strcmp(patchRows[j].file, file)) row = &patchRows[j];
			char path[1400];
			if (beside) patch_find(romPath, path, sizeof(path));
			else snprintf(path, sizeof(path), "%s/%s", patchDir, file);
			size_t pn = 0;
			uint8_t* p = pi ? patch_file_read(path, &pn) : NULL;
			uint8_t* out = NULL;
			size_t outN = 0;
			int r = pn ? patch_apply(p, pn, rom, romN, &out, &outN) : PATCH_UNREADABLE;
			free(p);
			/* a known patch made for another patch's result (an optional one, after its main patch): fine here */
			if (r == PATCH_APPLIED && row && pi && pi->known && !pi->baseOk) {
				uint32_t here = emu_crc32(0, rom, romN);
				for (int b = 0; b < pi->nBases; ++b)
					if (pi->bases[b] == here) snprintf(row->note, sizeof(row->note), "%s", pi->okNote);
			}
			if (r == PATCH_APPLIED) {
				free(rom);
				rom = out, romN = outN;
				for (int a = 0; pi && row && a < nApplied; ++a) {
					if (!appliedInfo[a] || !patch_overlap(pi, appliedInfo[a])) continue;
					row->chain = 1;
					char other[280];
					if (appliedName[a]) patch_title_type(appliedName[a], other, sizeof(other));
					else snprintf(other, sizeof(other), tr("the patch beside the ROM"));
					snprintf(row->note, sizeof(row->note),
					         tr("Changes some of the same bytes as %s, and goes over it there: they may not work together"), other);
					break;
				}
				appliedInfo[nApplied] = pi;
				appliedName[nApplied++] = beside ? NULL : patchChoice.on[k - (patchBesideAt0 ? 1 : 0)];
			} else {
				free(out);
				if (row && pi && pi->usable) {
					row->chain = 2;
					snprintf(row->note, sizeof(row->note),
					         tr("Left out where it is: it's made for the unchanged ROM, so it has to be first (only one such patch "
					         "can be on). Move it up with X"));
				} else if (row) {
					row->chain = 2;
				}
			}
		}
		char res[300] = "";
		if (rom) patch_result_text(rom, romN, res, sizeof(res));
		free(rom);
		snprintf(patchRows[summaryAt].label, sizeof(patchRows[0].label), tr("Together: %s"), res);
		snprintf(patchRows[summaryAt].note, sizeof(patchRows[0].note), "%s", res);
	}
	/* the selection where it was */
	patchSel = -1;
	for (int i = 0; i < nPatchRows && patchSel < 0; ++i)
		if (patchRows[i].kind == selKind && !strcmp(patchRows[i].file, selFile)) patchSel = i;
	for (int i = 0; i < nPatchRows && patchSel < 0; ++i)
		if (patchRows[i].kind == PR_SAVE) patchSel = i;
}

static void open_patches(void) {
	for (int i = 0; i < nPatchInfo; ++i) free(patchInfo[i].ranges);
	memset(patchInfo, 0, sizeof(patchInfo));
	nPatchInfo = 0;
	nPatchRows = 0;
	patchSel = patchScroll = 0;
	patchArmed = -1;
	patchMoving = false;
	patchNote[0] = 0;
	patchPressRow = -1;
	size_t romN = 0;
	uint8_t* rom = emu_rom_read_all(romPath, &romN);
	uint32_t romCrc = rom ? emu_crc32(0, rom, romN) : 0;
	char beside[1024];
	patchBesideAt0 = patch_find(romPath, beside, sizeof(beside));
	if (patchBesideAt0) {
		PatchInfo* pi = &patchInfo[nPatchInfo++];
		snprintf(pi->file, sizeof(pi->file), "%s", patch_name(beside));
		patch_describe(rom, romN, romCrc, beside, pi);
	}
	char names[PATCH_ROWS][256];
	int n = 0;
	DIR* d = opendir(patchDir);
	struct dirent* e;
	while (d && (e = readdir(d)) && n < PATCH_ROWS - 2) {
		const char* ext = strrchr(e->d_name, '.');
		if (e->d_name[0] != '.' && ext &&
		    (!strcasecmp(ext, ".ips") || !strcasecmp(ext, ".ups") || !strcasecmp(ext, ".bps") || !strcasecmp(ext, ".xdelta") ||
		     !strcasecmp(ext, ".vcdiff")))
			snprintf(names[n++], sizeof(names[0]), "%s", e->d_name);
	}
	if (d) closedir(d);
	qsort(names, (size_t) n, sizeof(names[0]), patch_name_cmp);
	for (int i = 0; i < n; ++i) {
		char path[1300];
		snprintf(path, sizeof(path), "%s/%s", patchDir, names[i]);
		PatchInfo* pi = &patchInfo[nPatchInfo++];
		snprintf(pi->file, sizeof(pi->file), "%s", names[i]);
		patch_describe(rom, romN, romCrc, path, pi);
	}
	free(rom);
	patch_rebuild();
	patchSel = 0;
	patchesOpen = true;
}

static bool patch_is_on(const PatchRow* r) {
	if (r->kind == PR_SAVE) return patchChoice.sepSave;
	if (r->kind == PR_STATES) return patchChoice.sepStates;
	if (r->kind == PR_BESIDE) return true;
	return r->kind == PR_PATCH && r->order >= 0;
}

static bool patch_row_text_only(int kind) {
	return kind == PR_HEADER || kind == PR_SUMMARY || kind == PR_EMPTY;
}

static int patch_max_scroll(const CheatGeom* g) {
	return SDL_max(0, nPatchRows * (g->rowH + g->gap) - g->gap - g->listH);
}

static void patch_keep_visible(int scr) {
	CheatGeom g = cheat_geom(scr);
	int y = patchSel * (g.rowH + g.gap);
	if (y < patchScroll) patchScroll = y;
	if (y + g.rowH > patchScroll + g.listH) patchScroll = y + g.rowH - g.listH;
	patchScroll = SDL_clamp(patchScroll, 0, patch_max_scroll(&g));
}

/* the one picked up (X) a place up or down among the ones on */
static void patch_shift(int dir) {
	if (patchSel < 0 || patchSel >= nPatchRows) return;
	int i = patchRows[patchSel].order, j = i + dir;
	if (i < 0 || j < 0 || j >= patchChoice.nOn) return;
	char t[256];
	memcpy(t, patchChoice.on[i], sizeof(t));
	memcpy(patchChoice.on[i], patchChoice.on[j], sizeof(t));
	memcpy(patchChoice.on[j], t, sizeof(t));
	patch_choice_save(gp.patches, &patchChoice);
	fprintf(stderr, "patches: %s moved to %d\n", t, j + 1);
	patch_rebuild();
	patch_keep_visible(ui_touch_screen());
}

static void patch_move(int dir) {
	if (patchMoving) {
		patch_shift(dir);
		return;
	}
	for (int i = patchSel + dir; i >= 0 && i < nPatchRows; i += dir) {
		if (!patch_row_text_only(patchRows[i].kind)) {
			patchSel = i;
			break;
		}
	}
	patchArmed = -1;
	patchNote[0] = 0;
	patch_keep_visible(ui_touch_screen());
}

/* X (or a tap on its number): pick the selected patch up to move it, or put it down */
static void patch_pick_up(void) {
	patchArmed = -1;
	if (patchMoving) {
		patchMoving = false;
		snprintf(patchNote, sizeof(patchNote), "%s",
		         patch_choice_same(&patchChoice, &patchStarted) ? tr("As the game started"): tr("Restart from the top row to play with this order"));
		return;
	}
	const PatchRow* r = patchSel >= 0 && patchSel < nPatchRows ? &patchRows[patchSel] : NULL;
	if (!r || r->kind != PR_PATCH || r->order < 0) return;
	if (patchChoice.nOn < 2) {
		snprintf(patchNote, sizeof(patchNote), tr("Only patches that are on have an order, and this is the only one"));
		return;
	}
	patchMoving = true;
	snprintf(patchNote, sizeof(patchNote), tr("Moving it: Up / Down or tap where it goes, then A (or tap it again). The one lower in the list is applied later"));
}

/* Can the game carry on from this moment with the patches as chosen (GEN-9)?
 * The patched ROM the same size as the one playing, and the battery save and
 * save states the same files. */
static bool patch_live_ok(void) {
	char code[GAME_CODE_N] = "????????";
	emu_rom_code(romPath, code);
	size_t nowN = 0, newN = 0;
	int nowR = PATCH_NONE, newR = PATCH_NONE;
	free(emu_rom_read_played(romPath, &nowN, &nowR, NULL, NULL));
	char files[PATCH_ON_MAX + 1][1024];
	int n = patch_plan(cfg, romPath, code, &patchChoice, files, PATCH_ON_MAX + 1);
	free(emu_rom_read_patched(romPath, files, n, &newN, &newR, NULL));
	if (!nowN || nowN != newN) return false;
	GamePaths a, b;
	game_paths(cfg, romPath, &a);
	game_paths(cfg, romPath, &b);
	if (nowR == PATCH_APPLIED || nowR == PATCH_PARTIAL) game_paths_patched(cfg, &a, &patchStarted);
	if (newR == PATCH_APPLIED || newR == PATCH_PARTIAL) game_paths_patched(cfg, &b, &patchChoice);
	return !strcmp(a.sav, b.sav) && !strcmp(a.quick, b.quick) && !strcmp(a.autoState, b.autoState);
}

/* the restart for a change: carrying on from this moment when it can */
static bool patch_restart(void) {
	patchReloadNext = true;
	patchHandoffNext = false;
	if (patch_live_ok()) {
		snprintf(patchHandoff, sizeof(patchHandoff), "%s/%s.patch-switch.state", cfg->stateDir, gp.base);
		patchHandoffNext = state_save(patchHandoff);
	}
	fprintf(stderr, "patches: %s\n", patchHandoffNext ? "carrying on with the change" : "restarting with the change");
	return true;
}

/* A on a row (or a tap). Returns true when the game is to restart (GEN-9). */
static bool patch_choose(int row, bool later) {
	if (row < 0 || row >= nPatchRows) return false;
	PatchRow* r = &patchRows[row];
	if (patchMoving) {
		patch_pick_up();
		return false;
	}
	if (r->kind == PR_SAVE || r->kind == PR_STATES) {
		bool* v = r->kind == PR_SAVE ? &patchChoice.sepSave : &patchChoice.sepStates;
		*v = !*v;
		patch_choice_save(gp.patches, &patchChoice);
		snprintf(patchNote, sizeof(patchNote), "%s", patchChoice.nOn ? tr("Used from the next time the game starts"): tr("Saved for when a patch is on"));
		return false;
	}
	if (r->kind == PR_RESTART) {
		if (later) return false;
		if (patchArmed != row) {
			patchArmed = row;
			snprintf(patchNote, sizeof(patchNote), "%s",
			         patch_live_ok() ? tr("Are you sure? A: use them now and carry on from here. B: call it off"): tr("Are you sure? Save your game first. A: restart now. B: call it off"));
			return false;
		}
		patchArmed = -1;
		return patch_restart();
	}
	if (r->kind != PR_PATCH) return false;
	bool on = patch_is_on(r);
	if (!on && !r->usable) {
		snprintf(patchNote, sizeof(patchNote), "%s", r->note);
		return false;
	}
	if (!on && patchChoice.nOn >= PATCH_ON_MAX) {
		snprintf(patchNote, sizeof(patchNote), tr("Up to %d patches can be on at once"), PATCH_ON_MAX);
		return false;
	}
	if (patchArmed != row) {
		patchArmed = row;
		/* (what A would do: tried on a copy of the choice) */
		PatchChoice keep = patchChoice;
		if (on) {
			for (int k = r->order; k + 1 < patchChoice.nOn; ++k) memcpy(patchChoice.on[k], patchChoice.on[k + 1], sizeof(patchChoice.on[0]));
			--patchChoice.nOn;
		} else {
			snprintf(patchChoice.on[patchChoice.nOn++], sizeof(patchChoice.on[0]), "%s", r->file);
		}
		bool live = patch_live_ok();
		patchChoice = keep;
		if (live)
			snprintf(patchNote, sizeof(patchNote), tr("Are you sure? A: switch it %s now and carry on from here. Y: not yet (more changes first). B: call it off"),
			         on ? tr("off"): tr("on"));
		else
			snprintf(patchNote, sizeof(patchNote),
			         tr("Are you sure? Save your game first. A: restart %s it now. Y: not yet (more changes first). B: call it off"),
			         on ? tr("without"): tr("with"));
		return false;
	}
	patchArmed = -1;
	char file[256];
	snprintf(file, sizeof(file), "%s", r->file);
	if (on) {
		int i = r->order;
		for (int k = i; k + 1 < patchChoice.nOn; ++k) memcpy(patchChoice.on[k], patchChoice.on[k + 1], sizeof(patchChoice.on[0]));
		--patchChoice.nOn;
	} else {
		snprintf(patchChoice.on[patchChoice.nOn++], sizeof(patchChoice.on[0]), "%s", file); /* (applied last) */
	}
	patch_choice_save(gp.patches, &patchChoice);
	fprintf(stderr, "patches: %s %s%s\n", file, on ? "switched off" : "switched on", later ? ", for later" : "");
	if (later) {
		patch_rebuild();
		patch_keep_visible(ui_touch_screen());
		snprintf(patchNote, sizeof(patchNote), "%s", patch_choice_same(&patchChoice, &patchStarted) ? tr("As the game started"): tr("Restart from the top row to play with it (or it's used from the next start)"));
		return false;
	}
	return patch_restart();
}

/* is screen-local x on the number of a patch that's on (to pick it up) */
static bool patch_on_number(int scr, int row, int x) {
	CheatGeom g = cheat_geom(scr);
	return row >= 0 && row < nPatchRows && patchRows[row].kind == PR_PATCH && patchRows[row].order >= 0 && patchChoice.nOn > 1 &&
	       x < g.x + g.px * 14;
}

/* row under screen-local y, or -1 */
static int patch_row_at(int scr, int x, int y) {
	CheatGeom g = cheat_geom(scr);
	if (y < g.top || y >= g.top + g.listH || x < g.x || x >= g.x + g.w) return -1;
	int ly = y - g.top + patchScroll;
	int row = ly / (g.rowH + g.gap);
	if (ly % (g.rowH + g.gap) >= g.rowH || row >= nPatchRows) return -1;
	return row;
}

static void draw_patches(int scr) {
	CheatGeom g = cheat_geom(scr);
	SDL_Rect r = screens[scr].rect;
	float px = g.px;
	int rad = menu_geom(scr).rad, cap = menu_geom(scr).cap;
	SDL_Rect b = tab_rect(scr, 0), t = tab_rect(scr, 1);
	ui_fill_round(scr, b, C_BTN, rad);
	ui_label(scr, b.x + b.w / 2, b.y + b.h / 2, cap, "Back", ui_ink_on(C_BTN));
	ui_fill_round(scr, t, C_BTN_EDGE, rad);
	ui_label(scr, t.x + t.w / 2, t.y + t.h / 2, cap, "Patches", ui_ink_on(C_BTN_EDGE));
	/* (the list on a glass panel: rows as text, a faint line between them) */
	ui_panel(scr, (SDL_Rect) { g.x - (int) (px * 2), g.top - (int) (px * 2), g.w + (int) (px * 4), g.listH + (int) (px * 4) }, rad);
	SDL_Rect clip = { screens[scr].rect.x, screens[scr].rect.y + g.top, r.w, g.listH };
	ui_clip(scr, &clip);
	int tcap = g.tpx * 5;
	int pillW = ui_label_width(scr, tcap, "Restart") + px * 8;
	int nameW = g.w - pillW - px * 10;
	for (int i = 0; i < nPatchRows; ++i) {
		int y = g.top + i * (g.rowH + g.gap) - patchScroll;
		if (y + g.rowH <= g.top || y >= g.top + g.listH) continue;
		const PatchRow* pr = &patchRows[i];
		char line[300];
		if (patch_row_text_only(pr->kind)) {
			fit_text(line, sizeof(line), pr->kind == PR_HEADER ? TF_BOLD : TF_BODY, tcap, pr->label, g.w - px * 4);
			ui_font_text(scr, pr->kind == PR_HEADER ? TF_BOLD : TF_BODY, g.x + px * 2, y + g.rowH / 2, tcap, line,
			             pr->kind == PR_HEADER ? C_GOLD : pr->kind == PR_SUMMARY ? C_TEXT : C_DIS, -1);
			continue;
		}
		bool sel = i == patchSel;
		SDL_Rect row = { g.x, y, g.w, g.rowH };
		if (sel) ui_key(scr, row, rad, KEY_SEL);
		if (i + 1 < nPatchRows && !sel && i + 1 != patchSel) ui_group_line(scr, g.x + px * 4, y + g.rowH + g.gap / 2, g.w - px * 8);
		bool on = patch_is_on(pr);
		bool dim = pr->kind == PR_PATCH && !pr->usable && !on;
		bool moving = sel && patchMoving;
		fit_text(line, sizeof(line), TF_BODY, tcap, pr->label, nameW);
		/* (a patch that shares bytes with one above it: its name in gold) */
		ui_font_text(scr, TF_BODY, g.x + px * 4, y + g.rowH / 2, tcap, line, dim ? C_DIS : on && pr->chain == 1 ? C_GOLD : C_TEXT, -1);
		const char* pill = i == patchArmed ? N_("Sure?"): moving        ? N_("Move"): pr->kind == PR_RESTART ? "Restart"
		                   : pr->kind == PR_BESIDE  ? (pr->chain == 2 ? N_("Fails"): N_("Always"))
		                   : dim                    ? "-"
		                   : on && pr->chain == 2   ? N_("Fails"): on                     ? "On"
		                                            : "Off";
		bool gold = i == patchArmed || moving || pr->kind == PR_RESTART;
		SDL_Rect pl = { g.x + g.w - pillW - px * 3, y + px * 2, pillW, g.rowH - px * 4 };
		SDL_Color pc = gold                   ? C_GOLD
		               : on && pr->chain == 2 ? (SDL_Color) { 176, 72, 72, 255 }
		               : on                   ? (SDL_Color) { 64, 168, 112, 255 }
		                                      : (SDL_Color) { 60, 56, 84, 255 };
		ui_fill_round(scr, pl, pc, px * 2);
		ui_label(scr, pl.x + pl.w / 2, pl.y + pl.h / 2, tcap, pill,
		         gold ? (SDL_Color) { 20, 16, 36, 255 } : on ? C_TEXT : (SDL_Color) { 160, 156, 184, 255 });
	}
	ui_clip(scr, NULL);
	int maxS = patch_max_scroll(&g);
	if (maxS > 0) {
		int total = g.listH + maxS;
		int bh = SDL_max(px * 6, g.listH * g.listH / total);
		int by = g.top + (g.listH - bh) * patchScroll / maxS;
		ui_fill_round(scr, (SDL_Rect) { r.w - px * 4, by, px * 2, bh }, C_BTN_EDGE, px);
	}
	/* footer: what was just done or asked, else what the selected row is */
	const char* foot = patchNote[0] ? patchNote : (patchSel >= 0 && patchSel < nPatchRows ? patchRows[patchSel].note : "");
	if (foot[0]) ui_font_wrap(scr, TF_BODY, px * 6, g.footY - tcap / 2, r.w - px * 12, tcap, foot, C_GOLD);
}


/* box t of n across the top of the menu: the page tabs (n = n_tabs()), or
 * Back and the title on the cheats / achievements screens (n = 2) */
static SDL_Rect top_box(int scr, int t, int n) {
	MenuGeom g = menu_geom(scr);
	if (n > 2) {
		/* the page tabs (icons, drawn by draw_tab_icon) between the L1 / R1 prompts, sharing the width */
		int x = g.margin + g.prompt + g.gap, avail = g.w - (g.prompt + g.gap) * 2 - g.gap * (n - 1);
		int x0 = x + t * avail / n + t * g.gap, x1 = x + (t + 1) * avail / n + t * g.gap;
		return (SDL_Rect) { x0, g.tabY, x1 - x0, g.h };
	}
	int tw = (g.w - g.gap * (n - 1)) / n;
	return (SDL_Rect) { g.margin + t * (tw + g.gap), g.tabY, tw, g.h };
}

static SDL_Rect tab_rect(int scr, int t) {
	return top_box(scr, t, 2);
}

/* ---------------------------------------------------------------- bug report note
 *
 * After the bug button (the quick bar's, or Extras > Submit a Bug Report),
 * the game paused: a note for the report, typed on a keyboard on the
 * touchscreen (or with the D-pad and A), written at the top of the
 * report's info file. Skip, or Done with nothing typed, saves it without
 * one. The report is the moment the button was pressed: its files are
 * gathered then (bug_report), and zipped with the note (bug_finish). */
bool noteOpen;
static bool noteFromBar;   /* the quick bar's button: done closes the menu too */
char noteText[241];
static int noteLen;
static bool noteAndroid; /* the note is being typed in Android's own text box (its keyboard: voice typing and all), not on RetroDS's keys */
#define TEXT_NOTE 4      /* (android_text_dialog's id) */
static bool noteShift;
static int noteRow, noteCol; /* the key the D-pad is on */
static int notePressKey = -1;

/* the keys: rows of labels, "\x01" Shift, "\x02" Del, "\x03" Space, "\x04" Done */
#define NOTE_ROWS 5
static const char* const noteKeys[NOTE_ROWS][11] = {
	{ "1", "2", "3", "4", "5", "6", "7", "8", "9", "0" },
	{ "q", "w", "e", "r", "t", "y", "u", "i", "o", "p" },
	{ "a", "s", "d", "f", "g", "h", "j", "k", "l", "'" },
	{ "\x01", "z", "x", "c", "v", "b", "n", "m", ",", ".", "\x02" },
	{ "\x03", "\x04" },
};
static const char* const noteShifted[10] = { "!", "?", "\"", "-", ":", ";", "/", "(", ")", "&" };
static int note_row_len(int r) {
	int n = 0;
	while (n < 11 && noteKeys[r][n]) ++n;
	return n;
}
/* a key's width in twelfths of the row: Shift and Del a half wider, Space most of the last row */
static int note_key_units(int r, int c) {
	const char* k = noteKeys[r][c];
	if (k[0] == '\x01' || k[0] == '\x02') return 15;
	if (k[0] == '\x03') return 80;
	if (k[0] == '\x04') return 40;
	return 10;
}
typedef struct { SDL_Rect field; int top, rowH, gap; } NoteGeom;
static NoteGeom note_geom(int scr) {
	MenuGeom mg = menu_geom(scr);
	SDL_Rect r = screens[scr].rect;
	NoteGeom g;
	g.gap = mg.gap;
	g.field = (SDL_Rect) { mg.margin, mg.top, mg.w, mg.h * 9 / 4 };
	g.top = g.field.y + g.field.h + mg.gap * 2;
	g.rowH = (r.h - mg.margin - g.top - g.gap * (NOTE_ROWS - 1)) / NOTE_ROWS;
	return g;
}
static SDL_Rect note_key_rect(int scr, int r, int c) {
	MenuGeom mg = menu_geom(scr);
	NoteGeom g = note_geom(scr);
	int n = note_row_len(r), units = 0, before = 0;
	for (int i = 0; i < n; ++i) units += note_key_units(r, i), before += i < c ? note_key_units(r, i) : 0;
	int avail = mg.w - g.gap * (n - 1);
	int x0 = mg.margin + before * avail / units + c * g.gap, x1 = mg.margin + (before + note_key_units(r, c)) * avail / units + c * g.gap;
	return (SDL_Rect) { x0, g.top + r * (g.rowH + g.gap), x1 - x0, g.rowH };
}
static const char* note_key_label(int r, int c) {
	const char* k = noteKeys[r][c];
	static char up[4];
	switch (k[0]) {
	case '\x01': return noteShift ? "ABC" : "abc";
	case '\x02': return N_("Del");
	case '\x03': return N_("Space");
	case '\x04': return noteLen ? N_("Done"): N_("Done (No Note)");
	}
	if (!noteShift) return k;
	if (r == 0) return noteShifted[c];
	if (k[0] >= 'a' && k[0] <= 'z') return up[0] = (char) (k[0] - 32), up[1] = 0, up;
	return k;
}
static void note_type(const char* s) {
	size_t n = strlen(s);
	if (noteLen + n < sizeof(noteText)) memcpy(noteText + noteLen, s, n), noteLen += (int) n, noteText[noteLen] = 0;
}
/* a key pressed (touch or A) */
static void note_press(int r, int c) {
	const char* k = noteKeys[r][c];
	switch (k[0]) {
	case '\x01': noteShift = !noteShift; return;
	case '\x02': if (noteLen) noteText[--noteLen] = 0; return;
	case '\x03': note_type(" "); return;
	case '\x04': note_done(true); return;
	}
	note_type(note_key_label(r, c));
	noteShift = false; /* (one letter, as on a phone) */
}
static bool note_key_at(int scr, int x, int y, int* r, int* c) {
	for (int i = 0; i < NOTE_ROWS; ++i) {
		for (int j = 0; j < note_row_len(i); ++j) {
			SDL_Rect k = note_key_rect(scr, i, j);
			if (x >= k.x && x < k.x + k.w && y >= k.y && y < k.y + k.h) return *r = i, *c = j, true;
		}
	}
	return false;
}
/* the D-pad: across a row (round at the ends), or to the key above / below nearest across */
static void note_move(int scr, int dr, int dc) {
	if (dc) {
		int n = note_row_len(noteRow);
		noteCol = (noteCol + dc + n) % n;
		return;
	}
	SDL_Rect k = note_key_rect(scr, noteRow, noteCol);
	int cx = k.x + k.w / 2;
	noteRow = (noteRow + dr + NOTE_ROWS) % NOTE_ROWS;
	int best = 0, bd = INT_MAX;
	for (int j = 0; j < note_row_len(noteRow); ++j) {
		SDL_Rect o = note_key_rect(scr, noteRow, j);
		int d = abs(o.x + o.w / 2 - cx);
		if (d < bd) bd = d, best = j;
	}
	noteCol = best;
}
static void draw_note(int scr) {
	MenuGeom mg = menu_geom(scr);
	NoteGeom g = note_geom(scr);
	int rad = mg.rad, cap = mg.cap;
	/* (on a plain backdrop: the game's picture behind the keys made them hard to read) */
	ui_fill(scr, (SDL_Rect) { 0, 0, screens[scr].rect.w, screens[scr].rect.h }, (SDL_Color) { 12, 10, 22, 255 });
	SDL_Rect b = tab_rect(scr, 0), t = tab_rect(scr, 1);
	ui_fill_round(scr, b, C_BTN, rad);
	ui_label(scr, b.x + b.w / 2, b.y + b.h / 2, cap, "Skip", C_TEXT);
	ui_fill_round(scr, t, C_BTN_EDGE, rad);
	ui_label(scr, t.x + t.w / 2, t.y + t.h / 2, cap, "Bug Report", ui_ink_on(C_BTN_EDGE));
	/* the note so far, with a cursor; the hint while it's empty */
	ui_fill_round(scr, g.field, (SDL_Color) { 30, 26, 50, 255 }, rad);
	int tc = SDL_max(4, g.field.h / 6), pad = mg.pad;
	SDL_Rect clip = { screens[scr].rect.x + g.field.x, screens[scr].rect.y + g.field.y, g.field.w, g.field.h };
	ui_clip(scr, &clip);
	if (!noteLen) {
		ui_font_wrap(scr, TF_BODY, g.field.x + pad, g.field.y + pad / 2, g.field.w - pad * 2, tc,
		             "Add a note (optional): what happened, and what you expected to happen.", C_DIS);
	} else {
		char shown[sizeof(noteText) + 4];
		snprintf(shown, sizeof(shown), "%s%s", noteText, (ui_clock_ms() / 500) & 1 ? "|" : "");
		ui_font_wrap(scr, TF_BODY, g.field.x + pad, g.field.y + pad / 2, g.field.w - pad * 2, tc, shown, C_TEXT);
	}
	ui_clip(scr, NULL);
	/* the keys */
	int kc = SDL_min(cap, g.rowH * 2 / 5);
	for (int r = 0; r < NOTE_ROWS; ++r) {
		for (int c = 0; c < note_row_len(r); ++c) {
			SDL_Rect k = note_key_rect(scr, r, c);
			bool sel = r == noteRow && c == noteCol;
			bool special = noteKeys[r][c][0] < ' ';
			bool lit = noteKeys[r][c][0] == '\x01' && noteShift;
			(void) special; /* (the special keys look like the others) */
			ui_key(scr, k, rad, sel ? KEY_SEL : lit ? KEY_LIT : KEY_PLAIN);
			ui_label(scr, k.x + k.w / 2, k.y + k.h / 2, kc, note_key_label(r, c), lit ? ui_ink_on(ui_key_mid(KEY_LIT)) : C_TEXT);
		}
	}
}

/* The device's battery, 0-100, or -1 if unknown: the battery in
 * /sys/class/power_supply (ROCKNIX), else SDL's (Android). Read at most
 * every 5 seconds. */
int battery_percent(void) {
	static int pct = -1;
	static Uint32 last;
	static bool read;
	Uint32 now = ui_clock_ms();
	if (read && now - last < 5000) return pct;
	read = true;
	last = now;
	pct = -1;
#ifndef __ANDROID__
	DIR* d = opendir("/sys/class/power_supply");
	if (d) {
		struct dirent* de;
		while (pct < 0 && (de = readdir(d))) {
			if (de->d_name[0] == '.') continue;
			char path[512], type[32] = "";
			snprintf(path, sizeof(path), "/sys/class/power_supply/%s/type", de->d_name);
			FILE* f = fopen(path, "r");
			if (!f) continue;
			if (!fgets(type, sizeof(type), f)) type[0] = 0;
			fclose(f);
			if (strncmp(type, "Battery", 7)) continue;
			snprintf(path, sizeof(path), "/sys/class/power_supply/%s/capacity", de->d_name);
			f = fopen(path, "r");
			if (!f) continue;
			int v;
			if (fscanf(f, "%d", &v) == 1 && v >= 0 && v <= 100) pct = v;
			fclose(f);
		}
		closedir(d);
	}
#endif
	if (pct < 0) {
		int p = -1;
		SDL_PowerState st = SDL_GetPowerInfo(NULL, &p);
		if (st != SDL_POWERSTATE_UNKNOWN && st != SDL_POWERSTATE_NO_BATTERY && p >= 0) pct = p;
	}
	return pct;
}

/* "Paused" in the middle of the other screen, on a key */
static void draw_paused_label(int o) {
	/* a glass pill as the game list's hints (the owner, Dec 7, 2026): two
	 * bars and the word, in the middle of the screen */
	float px = ui_px(o) + 1;
	const char* word = tr("Paused");
	int cap = px * 6, tw = ui_font_width(TF_BOLD, cap, word), bar = cap * 3 / 10, ih = cap * 3 / 2, iw = bar * 3;
	int padX = px * 9, h = cap * 3 + px * 2, w = padX * 2 + iw + cap + tw;
	SDL_Rect r = screens[o].rect;
	SDL_Rect k = { (r.w - w) / 2, (r.h - h) / 2, w, h };
	ui_key(o, k, h / 2, KEY_PLAIN);
	SDL_Color ink = ui_theme_light() ? (SDL_Color) { 52, 54, 70, 255 } : C_TEXT;
	int x = k.x + padX, cy = k.y + h / 2;
	ui_fill_round(o, (SDL_Rect) { x, cy - ih / 2, bar, ih }, ink, bar / 3);
	ui_fill_round(o, (SDL_Rect) { x + bar * 2, cy - ih / 2, bar, ih }, ink, bar / 3);
	ui_font_text(o, TF_BOLD, x + iw + cap, cy, cap, word, ink, -1);
}

/* Status text while paused, on a key: align -1 at the left, 1 at the
 * right. At the top of the top (first) screen; with the game on it, at the
 * bottom of the bottom screen, a little smaller, under the menu there (the
 * owner, Dec 7, 2026: not over the game). */
static void draw_status(const char* text, int align) {
	bool below = nScreens > 1 && game_screen() == 0;
	int s = below ? 1 : 0;
	float px = ui_px(s);
	int cap = below ? px * 4 : px * 5;
	int tw = ui_font_width(TF_BOLD, cap, text), padX = px * 4, h = cap * 2 + px * 3;
	int x = align < 0 ? (int) (px * 5) : screens[s].rect.w - (int) (px * 5);
	int cy = below ? screens[s].rect.h - h / 2 - (int) px : (int) (px * 7);
	/* on a key, so it shows over the game's picture (dark or light, as the menus) */
	SDL_Rect k = { align < 0 ? x - padX : x - tw - padX, cy - h / 2, tw + padX * 2, h };
	ui_key(s, k, px * 3, KEY_PLAIN);
	ui_font_text(s, TF_BOLD, x, cy, cap, text, C_TEXT, align);
}

/* While paused: the time (24-hour HH:MM) at the top left of the screen
 * without the game (the top one if neither has) and the battery level at
 * its top right. */
static void draw_battery(void) {
	char buf[16];
	time_t now = time(NULL);
	struct tm tm;
	if (localtime_r(&now, &tm)) {
		snprintf(buf, sizeof(buf), "%02d:%02d", tm.tm_hour, tm.tm_min);
		draw_status(buf, -1);
	}
	int pct = battery_percent();
	if (pct >= 0) {
		snprintf(buf, sizeof(buf), "%d%%", pct);
		draw_status(buf, 1);
	}
}

void set_page(int page) {
	if (menuOpen && page != curPage) fprintf(stderr, "menu: page %s\n", pageNames[page]); /* (for the tests) */
	curPage = page;
	nMenuItems = pageLen[page];
	memcpy(menuItems, pages[page], sizeof(int) * nMenuItems);
	menuSel = 0;
	menuPressed = -1;
	pagePress = -1;
	menuNote[0] = 0;
	armedItem = -1;
	rowSel = page_is_rows(page) ? 1 : 0; /* (This game: its first row, there's no bar) */
	rowTop = 0;
	rowPressed = -1;
}

/* D-pad up / down: the row above or below (round at the ends), the same side of a split row */
static int tab_at(int scr, int x, int y, int n) {
	for (int t = 0; t < n; ++t) {
		SDL_Rect r = top_box(scr, t, n);
		if (x >= r.x && x < r.x + r.w && y >= r.y && y < r.y + r.h) return t;
	}
	return -1;
}

/* ---------------------------------------------------------------- Display > Overlays
 *
 * A screen of its own (like Cheats): Back and the title on top, then the
 * rows: Overlays (Off / Generated / Custom (in /overlays)), Which Screen
 * (not when Off), and for Generated the logo, the two bezel colours and
 * Reset the bezel. D-pad / A (LEFT / RIGHT also cycle), B back; touch taps.
 * The colours open the picker; its Y (or a tap on the hex value) the hex
 * keypad. The game screen isn't dimmed meanwhile, so the bezel shows as it
 * will be, the picker's colour too as it's picked (draw_bezel). */
static bool ovlOpen;
static int ovlSel, ovlPress = -1;
enum { OR_MODE, OR_SCREENS, OR_LOGO, OR_INNER, OR_OUTER, OR_RESET };

static int ovl_rows(int* rows) {
	int n = 0;
	rows[n++] = OR_MODE;
	if (cfg->overlays != OVL_OFF) rows[n++] = OR_SCREENS;
	if (cfg->overlays != OVL_OFF && cfg->overlayMode == OVM_GENERATED) rows[n++] = OR_LOGO, rows[n++] = OR_INNER, rows[n++] = OR_OUTER, rows[n++] = OR_RESET;
	return n;
}
static SDL_Rect ovl_row_rect(int scr, int i) {
	MenuGeom g = menu_geom(scr);
	return (SDL_Rect) { g.margin, g.top + i * (g.h + g.gap), g.w, g.h };
}
static const char* ovl_row_label(int row) {
	switch (row) {
	case OR_MODE: return cfg->overlays == OVL_OFF ? N_("Overlays: Off"): cfg->overlays == OVL_TOP ? N_("Overlays: Top screen"):
	                     cfg->overlays == OVL_BOTTOM ? N_("Overlays: Bottom screen"): N_("Overlays: Both screens");
	case OR_SCREENS: return cfg->overlayMode == OVM_CUSTOM ? N_("Overlay style: Custom"): N_("Overlay style: Generated");
	case OR_LOGO: return cfg->bezelLogo ? N_("Bezel logo: On"): N_("Bezel logo: Off");
	case OR_INNER: return N_("Inner bezel color");
	case OR_OUTER: return N_("Outer bezel color");
	default: return N_("Reset the bezel");
	}
}

/* -------- the colour picker: hue / saturation / value, as the bezel shows it */
int pickWhich = -1; /* 0 inner, 1 outer; -1 closed */
static float pickH, pickS, pickV;
static int pickPreset = -1; /* the last preset X stepped to */
static int pickDrag;        /* finger on 1 the square, 2 the hue strip */
static SDL_Texture* pickSqTex[2], *pickHueTex[2];
static float pickSqHue = -1;
static int pickTexW, pickTexH;
static const uint32_t pickPresets[2][8] = {
	{ 0x1A1A1A, 0x000000, 0x2B2B2B, 0x3C3C3C, 0x102060, 0x2A1F55, 0x3A1020, 0xE8E6E3 },
	{ 0x102060, 0x4B3A8C, 0x000000, 0x9FB7C9, 0xC9C9C9, 0xB03A7A, 0xD66A1E, 0xE8E6E3 },
};

static uint32_t hsv_rgb(float h, float s, float v) {
	float c = v * s, x = c * (1 - fabsf(fmodf(h / 60, 2) - 1)), m = v - c, r = 0, g = 0, b = 0;
	if (h < 60) r = c, g = x;
	else if (h < 120) r = x, g = c;
	else if (h < 180) g = c, b = x;
	else if (h < 240) g = x, b = c;
	else if (h < 300) r = x, b = c;
	else r = c, b = x;
	return ((uint32_t) lroundf((r + m) * 255) << 16) | ((uint32_t) lroundf((g + m) * 255) << 8) | (uint32_t) lroundf((b + m) * 255);
}
static void rgb_hsv(uint32_t rgb, float* h, float* s, float* v) {
	float r = ((rgb >> 16) & 0xFF) / 255.0f, g = ((rgb >> 8) & 0xFF) / 255.0f, b = (rgb & 0xFF) / 255.0f;
	float mx = fmaxf(r, fmaxf(g, b)), mn = fminf(r, fminf(g, b)), d = mx - mn;
	float hh = 0;
	if (d > 0) {
		if (mx == r) hh = fmodf((g - b) / d, 6);
		else if (mx == g) hh = (b - r) / d + 2;
		else hh = (r - g) / d + 4;
		hh *= 60;
		if (hh < 0) hh += 360;
	}
	*h = hh, *s = mx > 0 ? d / mx : 0, *v = mx;
}
uint32_t pick_rgb(void) {
	return hsv_rgb(pickH, pickS, pickV);
}
static SDL_Color rgb_color(uint32_t rgb) {
	return (SDL_Color) { (rgb >> 16) & 0xFF, (rgb >> 8) & 0xFF, rgb & 0xFF, 255 };
}
static void pick_open(int which) {
	pickWhich = which;
	rgb_hsv(hex_rgb(which ? cfg->bezelOuter : cfg->bezelInner), &pickH, &pickS, &pickV);
	pickPreset = -1;
	pickDrag = 0;
}
static void pick_close(bool keep) {
	if (keep && pickWhich >= 0) {
		snprintf(pickWhich ? cfg->bezelOuter : cfg->bezelInner, 8, "%06X", (unsigned) pick_rgb());
		save_prefs();
	}
	pickWhich = -1;
	pickDrag = 0;
}

typedef struct {
	SDL_Rect title, sq, hue, now, next, presets[8], hex, cancel, ok;
	int hintY, cap, small;
} PickGeom;
static PickGeom pick_geom(int scr) {
	MenuGeom mg = menu_geom(scr);
	SDL_Rect r = screens[scr].rect;
	PickGeom p;
	int m = mg.margin, gap = mg.gap * 2;
	p.cap = mg.cap;
	p.small = mg.cap * 2 / 3;
	p.title = (SDL_Rect) { m, mg.tabY, mg.w, mg.h };
	int bh = mg.h, hw = (mg.w - mg.gap) / 2;
	p.cancel = (SDL_Rect) { m, r.h - m - bh, hw, bh };
	p.ok = (SDL_Rect) { m + mg.w - hw, r.h - m - bh, hw, bh };
	p.hintY = p.cancel.y - mg.gap * 2 - p.small;
	int top = p.title.y + p.title.h + gap, bot = p.hintY - p.small - mg.gap;
	int side = SDL_min(bot - top, mg.w * 9 / 20);
	p.sq = (SDL_Rect) { m, top, side, side };
	p.hue = (SDL_Rect) { m + side + gap, top, SDL_max(8, side / 9), side };
	int rx = p.hue.x + p.hue.w + gap, rw = m + mg.w - rx;
	int prevH = side / 5;
	p.now = (SDL_Rect) { rx, top, rw / 2, prevH };
	p.next = (SDL_Rect) { rx + rw / 2, top, rw - rw / 2, prevH };
	int hexH = SDL_min(mg.h, side / 5);
	p.hex = (SDL_Rect) { rx, top + side - hexH, rw, hexH };
	int py = p.now.y + prevH + gap, ph = (p.hex.y - gap - py - mg.gap) / 2, pw = (rw - mg.gap * 3) / 4;
	for (int i = 0; i < 8; ++i) p.presets[i] = (SDL_Rect) { rx + (i % 4) * (pw + mg.gap), py + (i / 4) * (ph + mg.gap), pw, ph };
	return p;
}
static bool in_rect(SDL_Rect r, int x, int y) {
	return x >= r.x && x < r.x + r.w && y >= r.y && y < r.y + r.h;
}
static void pick_touch(int scr, int x, int y) {
	PickGeom p = pick_geom(scr);
	if (pickDrag == 1) {
		pickS = SDL_clamp((float) (x - p.sq.x) / p.sq.w, 0.0f, 1.0f);
		pickV = SDL_clamp(1 - (float) (y - p.sq.y) / p.sq.h, 0.0f, 1.0f);
	} else if (pickDrag == 2) {
		pickH = SDL_clamp((float) (y - p.hue.y) / p.hue.h * 360, 0.0f, 359.9f);
	}
}
/* the textures: the square for the current hue (made again when it moves), the hue strip once */
static void pick_textures(void) {
	const int n = 64;
	if (!pickHueTex[0] && !pickHueTex[1]) {
		SDL_Surface* s = SDL_CreateRGBSurfaceWithFormat(0, 1, 360, 32, SDL_PIXELFORMAT_RGBA32);
		if (s) {
			uint8_t* px = s->pixels;
			for (int y = 0; y < 360; ++y) {
				uint32_t c = hsv_rgb((float) y, 1, 1);
				uint8_t* q = px + y * s->pitch;
				q[0] = c >> 16, q[1] = c >> 8, q[2] = c, q[3] = 255;
			}
			int w, h;
			ui_load_surface(s, pickHueTex, &w, &h, true);
		}
	}
	if (pickSqHue != pickH) {
		ui_free_image(pickSqTex);
		pickSqHue = pickH;
		SDL_Surface* s = SDL_CreateRGBSurfaceWithFormat(0, n, n, 32, SDL_PIXELFORMAT_RGBA32);
		if (s) {
			uint8_t* px = s->pixels;
			for (int y = 0; y < n; ++y) {
				for (int x = 0; x < n; ++x) {
					uint32_t c = hsv_rgb(pickH, x / (float) (n - 1), 1 - y / (float) (n - 1));
					uint8_t* q = px + y * s->pitch + x * 4;
					q[0] = c >> 16, q[1] = c >> 8, q[2] = c, q[3] = 255;
				}
			}
			ui_load_surface(s, pickSqTex, &pickTexW, &pickTexH, true);
		}
	}
}
/* a ring marker centred on (x, y) */
static void draw_ring(int scr, int x, int y, int r, SDL_Color fill) {
	ui_fill_round(scr, (SDL_Rect) { x - r - 2, y - r - 2, r * 2 + 4, r * 2 + 4 }, (SDL_Color) { 0, 0, 0, 255 }, r + 2);
	ui_fill_round(scr, (SDL_Rect) { x - r, y - r, r * 2, r * 2 }, (SDL_Color) { 255, 255, 255, 255 }, r);
	int k = SDL_max(1, r * 2 / 3);
	ui_fill_round(scr, (SDL_Rect) { x - k, y - k, k * 2, k * 2 }, fill, k);
}
/* a small button prompt ("A", "L1") and its words after it; returns the x after them */
static int draw_btn_hint(int scr, int x, int cy, int cap, const char* btn, const char* words) {
	int bw = ui_label_width(scr, cap, btn) + cap;
	ui_fill_round(scr, (SDL_Rect) { x, cy - cap, bw, cap * 2 }, C_TEXT, cap / 2);
	ui_label(scr, x + bw / 2, cy, cap, btn, (SDL_Color) { 20, 16, 36, 255 });
	ui_font_text(scr, TF_BODY, x + bw + cap / 2, cy, cap, words, C_DIS, -1);
	return x + bw + cap / 2 + ui_font_width(TF_BODY, cap, words) + cap * 2;
}
static int hint_width(int scr, int cap, const char* btn, const char* words) {
	return ui_label_width(scr, cap, btn) + cap + cap / 2 + ui_font_width(TF_BODY, cap, words) + cap * 2;
}

/* -------- the hex keypad (Y in the picker, or a tap on the hex value) */
static bool hexOpen;
static char hexText[8];
static int hexLen, hexRow, hexCol, hexPress = -1;
static const char* const hexKeys[3][8] = {
	{ "0", "1", "2", "3", "4", "5", "6", "7" },
	{ "8", "9", "A", "B", "C", "D", "E", "F" },
	{ N_("Del"), N_("Done")},
};
static int hex_row_len(int r) {
	return r == 2 ? 2 : 8;
}
static SDL_Rect hex_field(int scr) {
	MenuGeom mg = menu_geom(scr);
	return (SDL_Rect) { mg.margin, mg.top, mg.w, mg.h * 3 / 2 };
}
static SDL_Rect hex_key_rect(int scr, int r, int c) {
	MenuGeom mg = menu_geom(scr);
	SDL_Rect f = hex_field(scr);
	int top = f.y + f.h + mg.gap * 2, rowH = (screens[scr].rect.h - mg.margin - top - mg.gap * 2) / 3;
	int n = hex_row_len(r), kw = (mg.w - mg.gap * (n - 1)) / n;
	return (SDL_Rect) { mg.margin + c * (kw + mg.gap), top + r * (rowH + mg.gap), c == n - 1 ? mg.margin + mg.w - (mg.margin + c * (kw + mg.gap)) : kw, rowH };
}
static bool hex_key_at(int scr, int x, int y, int* r, int* c) {
	for (int i = 0; i < 3; ++i)
		for (int j = 0; j < hex_row_len(i); ++j)
			if (in_rect(hex_key_rect(scr, i, j), x, y)) return *r = i, *c = j, true;
	return false;
}
static void hex_open(void) {
	hexOpen = true;
	hexLen = 0, hexText[0] = 0;
	hexRow = 0, hexCol = 0;
	hexPress = -1;
}
/* Done: six digits (or three, #ABC = #AABBCC) become the picker's colour */
static void hex_done(void) {
	if (hexLen != 6 && hexLen != 3) return;
	char full[sizeof(hexText)];
	if (hexLen == 3) snprintf(full, sizeof(full), "%c%c%c%c%c%c", hexText[0], hexText[0], hexText[1], hexText[1], hexText[2], hexText[2]);
	else snprintf(full, sizeof(full), "%s", hexText);
	rgb_hsv(hex_rgb(full), &pickH, &pickS, &pickV);
	hexOpen = false;
}
static void hex_press(int r, int c) {
	if (r == 2) {
		if (c == 0) {
			if (hexLen) hexText[--hexLen] = 0;
		} else {
			hex_done();
		}
		return;
	}
	if (hexLen < 6) hexText[hexLen++] = hexKeys[r][c][0], hexText[hexLen] = 0;
}
static void hex_move(int dr, int dc) {
	if (dc) {
		int n = hex_row_len(hexRow);
		hexCol = (hexCol + dc + n) % n;
		return;
	}
	int from = hex_row_len(hexRow);
	hexRow = (hexRow + dr + 3) % 3;
	int n = hex_row_len(hexRow);
	hexCol = SDL_min(n - 1, hexCol * n / from);
}

/* -------- drawing */
static void draw_ovl_menu(int scr) {
	MenuGeom mg = menu_geom(scr);
	int rad = mg.rad, cap = mg.cap;
	SDL_Rect b = tab_rect(scr, 0), t = tab_rect(scr, 1);
	ui_fill_round(scr, b, C_BTN, rad);
	ui_label(scr, b.x + b.w / 2, b.y + b.h / 2, cap, "Back", ui_ink_on(C_BTN));
	ui_fill_round(scr, t, C_BTN_EDGE, rad);
	ui_label(scr, t.x + t.w / 2, t.y + t.h / 2, cap, "Overlays", ui_ink_on(C_BTN_EDGE));
	int rows[8], n = ovl_rows(rows);
	if (ovlSel >= n) ovlSel = n - 1;
	/* (the rows on a glass panel, as text with a faint line between them) */
	if (n > 0) {
		SDL_Rect a = ovl_row_rect(scr, 0), z = ovl_row_rect(scr, n - 1);
		int pad = mg.pad / 2;
		ui_panel(scr, (SDL_Rect) { a.x - pad, a.y - pad, a.w + pad * 2, z.y + z.h - a.y + pad * 2 }, rad);
		for (int i = 0; i + 1 < n; ++i) {
			SDL_Rect r0 = ovl_row_rect(scr, i), r1 = ovl_row_rect(scr, i + 1);
			if (i != ovlSel && i + 1 != ovlSel) ui_group_line(scr, r0.x + mg.pad, (r0.y + r0.h + r1.y) / 2, r0.w - mg.pad * 2);
		}
	}
	for (int i = 0; i < n; ++i) {
		SDL_Rect r = ovl_row_rect(scr, i);
		bool sel = i == ovlSel;
		if (sel) ui_key(scr, r, rad, KEY_SEL);
		const char* label = ovl_row_label(rows[i]);
		int lc = SDL_min(cap, cap * (r.w - mg.pad * 2) / SDL_max(1, ui_label_width(scr, cap, label)));
		if (rows[i] == OR_INNER || rows[i] == OR_OUTER) {
			/* the label, its swatch and the hex value, centred together */
			const char* hex = rows[i] == OR_INNER ? cfg->bezelInner : cfg->bezelOuter;
			char hv[10];
			snprintf(hv, sizeof(hv), "#%s", hex);
			int sw = mg.h * 3 / 5, hc = cap * 4 / 5, gap = mg.pad / 2;
			int lw = ui_label_width(scr, cap, label), hw = ui_label_width(scr, hc, hv);
			int x = r.x + (r.w - (lw + gap + sw + gap + hw)) / 2, cy = r.y + r.h / 2;
			ui_label(scr, x + lw / 2, cy, cap, label, C_TEXT);
			x += lw + gap;
			int e2 = SDL_max(2, sw / 12);
			ui_fill_round(scr, (SDL_Rect) { x, cy - sw / 2, sw, sw }, C_TEXT, SDL_max(2, sw / 6));
			ui_fill_round(scr, (SDL_Rect) { x + e2, cy - sw / 2 + e2, sw - e2 * 2, sw - e2 * 2 }, rgb_color(hex_rgb(hex)), SDL_max(1, sw / 8));
			x += sw + gap;
			ui_label(scr, x + hw / 2, cy, hc, hv, (SDL_Color) { 185, 179, 211, 255 });
		} else {
			ui_label(scr, r.x + r.w / 2, r.y + r.h / 2, lc, label, C_TEXT);
		}
	}
	if (cfg->overlayMode == OVM_CUSTOM) {
		SDL_Rect last = ovl_row_rect(scr, n - 1);
		ui_font_wrap(scr, TF_BODY, mg.margin + mg.pad, last.y + last.h + mg.gap * 2, mg.w - mg.pad * 2, mg.noteCap,
		             "Your own PNGs in the overlays folder. A screen without one gets the generated bezel in its default colors.", C_DIS);
	}
}

static void draw_picker(int scr) {
	PickGeom p = pick_geom(scr);
	MenuGeom mg = menu_geom(scr);
	SDL_Rect r = screens[scr].rect;
	ui_fill(scr, (SDL_Rect) { 0, 0, r.w, r.h }, (SDL_Color) { 12, 10, 22, 255 });
	ui_fill_round(scr, p.title, C_BTN_EDGE, mg.rad);
	ui_label(scr, p.title.x + p.title.w / 2, p.title.y + p.title.h / 2, p.cap, pickWhich ? "Outer bezel color" : "Inner bezel color", ui_ink_on(C_BTN_EDGE));
	pick_textures();
	ui_image(scr, pickSqTex, pickTexW, pickTexH, "stretch", &p.sq);
	ui_image(scr, pickHueTex, 1, 360, "stretch", &p.hue);
	uint32_t now = pick_rgb();
	int rr = SDL_max(6, p.sq.w / 28);
	draw_ring(scr, p.sq.x + (int) lroundf(pickS * p.sq.w), p.sq.y + (int) lroundf((1 - pickV) * p.sq.h), rr, rgb_color(now));
	int hy = p.hue.y + (int) lroundf(pickH / 360 * p.hue.h);
	ui_fill_round(scr, (SDL_Rect) { p.hue.x - 6, hy - 6, p.hue.w + 12, 12 }, (SDL_Color) { 0, 0, 0, 255 }, 5);
	ui_fill_round(scr, (SDL_Rect) { p.hue.x - 4, hy - 4, p.hue.w + 8, 8 }, (SDL_Color) { 255, 255, 255, 255 }, 3);
	/* now / new */
	uint32_t was = hex_rgb(pickWhich ? cfg->bezelOuter : cfg->bezelInner);
	ui_fill(scr, p.now, rgb_color(was));
	ui_fill(scr, p.next, rgb_color(now));
	ui_font_text(scr, TF_BOLD, p.now.x + mg.pad / 2, p.now.y + p.now.h - p.small, p.small, "Now", C_TEXT, -1);
	ui_font_text(scr, TF_BOLD, p.next.x + mg.pad / 2, p.next.y + p.next.h - p.small, p.small, "New", C_TEXT, -1);
	for (int i = 0; i < 8; ++i) {
		uint32_t c = pickPresets[pickWhich][i];
		SDL_Rect q = p.presets[i];
		bool on = c == now;
		int e = on ? SDL_max(3, q.h / 10) : 2;
		ui_fill_round(scr, q, on ? C_TEXT : (SDL_Color) { 58, 54, 80, 255 }, mg.rad);
		ui_fill_round(scr, (SDL_Rect) { q.x + e, q.y + e, q.w - e * 2, q.h - e * 2 }, rgb_color(c), SDL_max(1, mg.rad - e));
	}
	char hv[12];
	snprintf(hv, sizeof(hv), "#%06X", (unsigned) now);
	ui_fill_round(scr, p.hex, (SDL_Color) { 30, 26, 50, 255 }, mg.rad);
	ui_label(scr, p.hex.x + p.hex.w / 2, p.hex.y + p.hex.h / 2, SDL_min(p.cap, p.hex.h * 2 / 5), hv, C_TEXT);
	/* the buttons, centred in a line */
	const char* btn[4] = { N_("D-pad"), "L1 R1", "X", "Y" };
	const char* words[4] = { N_("color"), N_("hue"), N_("presets"), N_("hex")};
	int hc = p.small, tw = 0;
	for (int i = 0; i < 4; ++i) tw += hint_width(scr, hc, btn[i], words[i]);
	if (tw > mg.w) hc = hc * mg.w / tw, tw = mg.w;
	int x = (r.w - tw) / 2;
	for (int i = 0; i < 4; ++i) x = draw_btn_hint(scr, x, p.hintY, hc, btn[i], words[i]);
	ui_key(scr, p.cancel, mg.rad, KEY_PLAIN);
	ui_label(scr, p.cancel.x + p.cancel.w / 2, p.cancel.y + p.cancel.h / 2, p.cap, "Cancel", C_TEXT);
	ui_key(scr, p.ok, mg.rad, KEY_SEL);
	ui_label(scr, p.ok.x + p.ok.w / 2, p.ok.y + p.ok.h / 2, p.cap, "OK", C_TEXT);
}

static void draw_hex(int scr) {
	MenuGeom mg = menu_geom(scr);
	SDL_Rect r = screens[scr].rect;
	ui_fill(scr, (SDL_Rect) { 0, 0, r.w, r.h }, (SDL_Color) { 12, 10, 22, 255 });
	SDL_Rect b = tab_rect(scr, 0), t = tab_rect(scr, 1);
	ui_fill_round(scr, b, C_BTN, mg.rad);
	ui_label(scr, b.x + b.w / 2, b.y + b.h / 2, mg.cap, "Back", ui_ink_on(C_BTN));
	ui_fill_round(scr, t, C_BTN_EDGE, mg.rad);
	ui_label(scr, t.x + t.w / 2, t.y + t.h / 2, mg.cap, "Hex color", ui_ink_on(C_BTN_EDGE));
	SDL_Rect f = hex_field(scr);
	ui_fill_round(scr, f, (SDL_Color) { 30, 26, 50, 255 }, mg.rad);
	char shown[16];
	snprintf(shown, sizeof(shown), "#%s%s", hexText, hexLen < 6 && (ui_clock_ms() / 500) & 1 ? "|" : "");
	ui_label(scr, f.x + f.w / 2, f.y + f.h / 2, mg.cap * 3 / 2, shown, hexLen ? C_TEXT : C_DIS);
	bool canDone = hexLen == 6 || hexLen == 3;
	for (int i = 0; i < 3; ++i) {
		for (int j = 0; j < hex_row_len(i); ++j) {
			SDL_Rect k = hex_key_rect(scr, i, j);
			bool sel = i == hexRow && j == hexCol;
			ui_key(scr, k, mg.rad, sel ? KEY_SEL : KEY_PLAIN);
			bool dim = i == 2 && j == 1 && !canDone;
			ui_label(scr, k.x + k.w / 2, k.y + k.h / 2, SDL_min(mg.cap, k.h * 2 / 5), hexKeys[i][j], dim ? C_DIS : C_TEXT);
		}
	}
}

/* -------- what a row does (dir: -1 LEFT, else forward) */
static void ovl_activate(int i, int dir) {
	int rows[8], n = ovl_rows(rows);
	if (i < 0 || i >= n) return;
	haptics_tick(); /* (#109) */
	switch (rows[i]) {
	case OR_MODE: {
		static const int order[4] = { OVL_OFF, OVL_BOTH, OVL_TOP, OVL_BOTTOM };
		int k = cfg->overlays == OVL_BOTH ? 1 : cfg->overlays == OVL_TOP ? 2 : cfg->overlays == OVL_BOTTOM ? 3 : 0;
		cfg->overlays = order[(k + (dir < 0 ? 3 : 1)) % 4];
		break;
	}
	case OR_SCREENS:
		cfg->overlayMode = cfg->overlayMode == OVM_CUSTOM ? OVM_GENERATED : OVM_CUSTOM;
		break;
	case OR_LOGO:
		cfg->bezelLogo = !cfg->bezelLogo;
		break;
	case OR_INNER:
	case OR_OUTER:
		pick_open(rows[i] == OR_OUTER);
		return;
	case OR_RESET:
		cfg->bezelLogo = true;
		snprintf(cfg->bezelInner, sizeof(cfg->bezelInner), "%06X", BEZEL_INNER_DEFAULT);
		snprintf(cfg->bezelOuter, sizeof(cfg->bezelOuter), "%06X", BEZEL_OUTER_DEFAULT);
		break;
	}
	commit_current("overlays"); /* (the layer in force) */
	commit_current("overlay_style");
	commit_current("bezel_logo");
	save_prefs();
}
void ovl_close_all(void) {
	ovlOpen = false;
	hexOpen = false;
	pickWhich = -1;
	pickDrag = 0;
}

/* ---------------------------------------------------------------- settings pages
 *
 * Display, Screens, Controls, Speed and Map are rows of settings (config.c's
 * table), each changed for this game (A, or a tap with "This game" lit) or
 * for all games (Y, or "All games" lit): this game's go to states/<game>.cfg,
 * all games' to states/prefs.cfg. A row with a value of its own for this game
 * wears a "Game" tag; X (or a tap on the tag) takes it away. Row 0 is the
 * This game / All games bar. */
char gameKeys[48][40]; /* the keys states/<game>.cfg holds */
int nGameKeys;
static bool game_has_key(const char* k) {
	for (int i = 0; i < nGameKeys; ++i)
		if (!strcmp(gameKeys[i], k)) return true;
	return false;
}
/* a row that's always for all games, whichever of This game / All games is
 * lit: Pause menu, the app's, not a game's. A game's file can't hold it
 * (config.c's perGameKeys), so one left there is no value of the game's
 * own: no Game tag, nothing for X to take away. */
static bool row_all_games(const char* k) {
	return !strcmp(k, "pause_menu");
}
bool game_has(const Setting* st) {
	if (row_all_games(st->key)) return false;
	return st->field == SF_FF ? game_has_key("fast_forward") || game_has_key("ff_speed") : game_has_key(st->key);
}

/* row i (0 the bar, 1... the settings) on screen; a row scrolled off sits above or below the rows shown */
static SDL_Rect srow_rect(int scr, int i) {
	MenuGeom g = menu_geom(scr);
	if (i == 0) return (SDL_Rect) { g.margin, g.top, g.w, g.h }; /* (the This game / All games bar) */
	/* the rows, on their panel: in from the screen's sides, a little closer
	 * together than the buttons, a gap between the bar and the panel (the
	 * owner, Dec 7, 2026: more room) */
	int slot = i - rowTop - 1, in = (int) (ui_px(scr) * 5), pitch = (g.h + g.gap) * 9 / 10, h = g.h * 9 / 10;
	return (SDL_Rect) { g.margin + in, g.top + g.h + g.gap * 2 + g.pad / 2 + slot * pitch, g.w - in * 2, h };
}
static bool srow_shown(int i) {
	return i == 0 || (i > rowTop && i <= rowTop + ROW_VIS);
}
/* the selected row kept on screen */
static void rows_scroll_to_sel(void) {
	if (rowSel >= 1 && rowSel <= rowTop) rowTop = rowSel - 1;
	if (rowSel > rowTop + ROW_VIS) rowTop = rowSel - ROW_VIS;
	rowTop = SDL_clamp(rowTop, 0, SDL_max(0, rowN[curPage] - ROW_VIS));
}
/* the bar's halves, between the L2 and R2 keys at its ends (#123) */
static SDL_Rect scope_rect(int scr, int half) {
	MenuGeom g = menu_geom(scr);
	SDL_Rect r = srow_rect(scr, 0);
	int in = g.prompt + g.gap;
	r.x += in, r.w -= in * 2;
	int hw = (r.w - g.gap) / 2;
	return (SDL_Rect) { r.x + half * (r.w - hw), r.y, hw, r.h };
}
/* The shoulder keys (#123): L1 / R1 by the tabs, their letters in the
 * menus' colour on a white key (light mode: the plain key's face), as the
 * A and B prompts; L2 / R2 at the bar's ends, grey; all four Barlow Bold
 * Italic (the owner, Dec 13, 2026, from a mockup of italic and upright).
 * Made again when the colours change. */
static SDL_Texture* shoulderTex[4][2]; /* L1, R1, L2, R2, per view */
static int shoulderW, shoulderH;
static SDL_Color shoulderInkFor;
static int shoulderLightFor = -1; /* (-1: to be made again) */
static void shoulder_textures(void) {
	SDL_Color ink = ui_accent_color(AC_SEL_MID);
	bool light = ui_theme_light();
	if (shoulderLightFor == (int) light && !memcmp(&ink, &shoulderInkFor, sizeof(ink))) return;
	shoulderLightFor = light, shoulderInkFor = ink;
	static const int ids[4] = { BRAND_BTN_L1, BRAND_BTN_R1, BRAND_BTN_L2, BRAND_BTN_R2 };
	SDL_Color disc = light ? ui_key_mid(KEY_PLAIN) : (SDL_Color) { 255, 255, 255, 255 };
	SDL_Color grey = light ? (SDL_Color) { 92, 94, 112, 255 } : (SDL_Color) { 150, 152, 168, 255 };
	SDL_Color greyInk = light ? (SDL_Color) { 255, 255, 255, 255 } : (SDL_Color) { 20, 16, 36, 255 };
	for (int k = 0; k < 4; ++k) {
		ui_free_image(shoulderTex[k]);
		ui_load_brand_inked(ids[k], k < 2 ? disc : grey, k < 2 ? ink : greyInk, shoulderTex[k], &shoulderW, &shoulderH);
	}
}

/* The menu's own pictures let go (a renderer reset, a game's end): each is
 * made again the next time it's drawn. */
void menu_textures_free(void) {
	for (int k = 0; k < 4; ++k) ui_free_image(shoulderTex[k]);
	shoulderLightFor = -1;
	ui_free_image(pickSqTex);
	ui_free_image(pickHueTex);
	pickSqHue = -1;
}

static SDL_Rect rowTag[ROW_MAX + 1], rowBack[ROW_MAX + 1]; /* where the last drawing put each row's Game tag and left arrow (for touch) */
static bool rowTagOn[ROW_MAX + 1];

/* why a row can't be changed here, or NULL */
static const char* row_disabled(const char* key) {
	if (!strcmp(key, "map_scale") && gm->fitsScreen) return N_("RetroDS draws this game's second screen to fit");
	if (!strcmp(key, "overlay_style") && cfg->overlays == OVL_OFF) return N_("Overlays are off");
	if (!strcmp(key, "lcd_strength") && cfg->shader == SH_OFF) return N_("The shader is off");
	if (!strcmp(key, "lcd_strength") && !SHADER_IS_PATTERN(cfg->shader)) return N_("Only for Basic scanlines");
	if (!strcmp(key, "clip_fps") && cfg->clipSeconds == 0) return N_("Video clips are off");
	if (!strcmp(key, "frame_buffer") && cfg->runAhead > 0) return N_("Off while Run-ahead is on: it would add back a frame of delay");
	/* (a system whose games use L2 and R2 themselves: rewind_on, ff_on) */
	if ((!strncmp(key, "rewind", 6) || !strcmp(key, "fast_forward") || !strcmp(key, "ff_speed")) && emu.sys && !emu.sys->rewindKeys)
		return N_("Super Nintendo games only: PlayStation games use L2 and R2");
	return NULL;
}

/* A settings page's note under its panel (what the row does, or what just
 * happened, gold): a glass capsule as the menu hint and the Paused label, as
 * wide as the panel (the owner, Dec 7, 2026). Text too long for one line at
 * a readable size goes on two, split at a sentence, a comma or a space
 * nearest the middle, rather than past the capsule's ends. */
static void draw_row_note(int scr, const MenuGeom* mg, SDL_Rect last, const char* note, bool gold) {
	const char* t = tr(note);
	float px = ui_px(scr);
	int in = px * 7, room = last.w - in * 2, cap = mg->noteCap;
	char line[2][400];
	int lines = 1;
	snprintf(line[0], sizeof(line[0]), "%s", t);
	int w = ui_font_width(TF_BOLD, cap, t);
	if (w > room && w * 4 > room * 5) {
		/* two lines: the best break near the middle */
		size_t len = strlen(t), best = 0;
		long bestScore = 1L << 30;
		for (size_t i = 1; i + 1 < len; ++i) {
			if (t[i] != ' ') continue;
			long score = labs((long) i - (long) len / 2) * 4;
			if (t[i - 1] == '.' || t[i - 1] == ':') score /= 4;
			else if (t[i - 1] == ',' || t[i - 1] == ';') score /= 2;
			if (score < bestScore) bestScore = score, best = i;
		}
		if (best) {
			snprintf(line[0], sizeof(line[0]), "%.*s", (int) best, t);
			snprintf(line[1], sizeof(line[1]), "%s", t + best + 1);
			lines = 2;
			w = SDL_max(ui_font_width(TF_BOLD, cap, line[0]), ui_font_width(TF_BOLD, cap, line[1]));
		}
	}
	if (w > room && w > 0) cap = SDL_max(cap / 2, cap * room / w);
	int lh = cap * 2, h = cap + lh * (lines - 1) + (int) (px * 7);
	int y = last.y + last.h + mg->pad / 2 + mg->gap;
	/* Under a page of eight rows (Android's System page, with Run-ahead:
	 * #135) there's room for one line and a little more: two lines go
	 * closer together, and smaller if they still pass the screen's bottom
	 * (on the Duo the second line sat on its edge). */
	int roomH = screens[scr].rect.h - y - (int) (px * 2);
	if (lines == 2 && h > roomH) {
		lh = cap * 8 / 5, h = cap + lh + (int) (px * 5);
		if (h > roomH) {
			cap = SDL_max(cap * 2 / 3, (roomH - (int) (px * 5)) * 5 / 13);
			lh = cap * 8 / 5, h = cap + lh + (int) (px * 5);
		}
	}
	SDL_Rect b = { last.x, y, last.w, h };
	ui_key(scr, b, lines == 1 ? h / 2 : SDL_min(h / 2, mg->rad * 2), KEY_PLAIN);
	bool light = ui_theme_light();
	SDL_Color ink = gold ? (light ? (SDL_Color) { 150, 96, 0, 255 } : C_GOLD) : light ? (SDL_Color) { 52, 54, 70, 255 } : (SDL_Color) { 214, 212, 226, 255 };
	int cy = b.y + b.h / 2 - lh * (lines - 1) / 2;
	for (int i = 0; i < lines; ++i) ui_font_text(scr, TF_BOLD, b.x + b.w / 2, cy + lh * i, cap, line[i], ink, 0);
}

static void draw_rows_page(int scr, const MenuGeom* mg) {
	int cap = mg->cap, rad = mg->rad, n = rowN[curPage];
	/* the bar (This game's rows are kept for this game: a line saying so) */
	if (curPage == PG_THISGAME) {
		SDL_Rect r = srow_rect(scr, 0);
		over_game_text(scr, r.x + r.w / 2, r.y + r.h / 2, cap, tr("Saved for this game"), 0);
	}
	for (int h = 0; h < 2 && curPage != PG_THISGAME; ++h) {
		SDL_Rect r = scope_rect(scr, h);
		bool on = (h == 1) == scopeAll;
		ui_key(scr, r, rad, on ? (rowSel == 0 ? KEY_SEL : KEY_LIT) : KEY_PLAIN);
		ui_label(scr, r.x + r.w / 2, r.y + r.h / 2, cap, h ? "All games" : "This game", on ? (rowSel == 0 ? C_TEXT : ui_ink_on(ui_key_mid(KEY_LIT))) : pause_dim());
		/* its key at the bar's end, L2 This game, R2 All games (#123), the
		 * L1 / R1 keys' size, grey (shoulder_textures) */
		SDL_Rect bar = srow_rect(scr, 0);
		int gw = mg->prompt, gh = gw * 16 / 25;
		SDL_Rect g = { h ? bar.x + bar.w - gw : bar.x, bar.y + (bar.h - gh) / 2, gw, gh };
		shoulder_textures();
		ui_image(scr, shoulderTex[2 + h], shoulderW, shoulderH, "stretch", &g);
	}
	const char* note = NULL;
	bool noteGold = false;
	rowTop = SDL_clamp(rowTop, 0, SDL_max(0, n - ROW_VIS));
	/* the rows on a glass panel, as text with a faint line between them,
	 * the selected one a key (as Settings on the game list) */
	{
		int first = -1, last = -1;
		for (int i = 1; i <= n; ++i)
			if (srow_shown(i)) last = i, first = first < 0 ? i : first;
		if (first > 0) {
			SDL_Rect a = srow_rect(scr, first), z = srow_rect(scr, last);
			int pad = mg->pad / 2, side = (int) (ui_px(scr) * 3);
			ui_panel(scr, (SDL_Rect) { a.x - side, a.y - pad, a.w + side * 2, z.y + z.h - a.y + pad * 2 }, rad);
			for (int i = first; i < last; ++i) {
				SDL_Rect r0 = srow_rect(scr, i), r1 = srow_rect(scr, i + 1);
				if (i != rowSel && i + 1 != rowSel) ui_group_line(scr, r0.x + mg->pad, (r0.y + r0.h + r1.y) / 2, r0.w - mg->pad * 2);
			}
		}
	}
	for (int i = 1; i <= n; ++i) {
		rowTagOn[i] = false;
		if (!srow_shown(i)) continue;
		SDL_Rect r = srow_rect(scr, i);
		bool sel = i == rowSel;
		if (sel) ui_key(scr, r, rad, KEY_SEL);
		const char* key = rowKeys[curPage][i - 1];
		int cy = r.y + r.h / 2, lc = cap * 9 / 10;
		if (key[0] == '@') {
			/* a button: it opens something (Look's overlay colors; System's bug report) */
			bool bug = !strcmp(key, "@bug");
			ui_font_text(scr, TF_BOLD, r.x + mg->pad, cy, lc, bug ? "Submit a bug report" : "Overlay colors and logo", C_TEXT, -1);
			ui_font_text(scr, TF_BOLD, r.x + r.w - mg->pad, cy, cap, "›", sel ? C_TEXT : C_DIS, 1);
			if (sel) note = bug ? N_("The last 10 seconds of play, your settings and the log, with a note from you. Saved in bug-reports.")
			                    : N_("The bezel's colors and logo, for this game or all games");
			continue;
		}
		const Setting* st = config_setting(key);
		if (!st) continue;
		const char* off = row_disabled(key);
		char val[48];
		config_setting_text(cfg, st, val, sizeof(val));
		if (off && !strcmp(key, "frame_buffer")) snprintf(val, sizeof(val), "%s", tr("Off"));
		bool has = game_has(st);
		SDL_Color vc = off ? C_DIS : ui_value_color(sel);
		ui_inactive(off != NULL);
		ui_font_text(scr, TF_BOLD, r.x + mg->pad, cy, lc, st->label, off ? C_DIS : C_TEXT, -1);
		int lw = ui_font_width(TF_BOLD, lc, st->label);
		int ax = r.x + r.w - mg->pad;
		ui_font_text(scr, TF_BOLD, ax, cy, cap, "›", sel ? C_TEXT : C_DIS, 1);
		int vw = ui_font_width(TF_BOLD, lc, val);
		ui_font_text(scr, TF_BOLD, ax - cap, cy, lc, val, vc, 1);
		int bx = ax - cap * 2 - vw;
		ui_font_text(scr, TF_BOLD, bx, cy, cap, "‹", sel ? C_TEXT : C_DIS, 1);
		ui_inactive(false);
		rowBack[i] = (SDL_Rect) { bx - cap * 2, r.y, cap * 3, r.h };
		if (has) {
			/* the Game tag, after the label */
			int tc = SDL_max(6, cap * 5 / 8), tw = ui_font_width(TF_BOLD, tc, "Game") + mg->pad;
			rowTag[i] = (SDL_Rect) { r.x + mg->pad + lw + mg->pad / 2, cy - tc, tw, tc * 2 };
			ui_fill_round(scr, rowTag[i], C_GOLD, tc / 2);
			ui_font_text(scr, TF_BOLD, rowTag[i].x + tw / 2, cy, tc, "Game", (SDL_Color) { 20, 16, 36, 255 }, 0);
			rowTagOn[i] = true;
		}
		if (sel) {
			note = off ? off : has ? N_("This game has its own value. X or tap Game: use the all-games value"): config_setting_note(cfg, st);
			if (!off && row_all_games(key)) {
				/* (Pause menu: the app's, not a game's; said before what the row does) */
				static char both[400];
				snprintf(both, sizeof(both), "%s %s", tr("Always for all games."), tr(st->note));
				note = both;
			}
			/* On the Duo, Run-ahead: the games that need more than its lowest
			 * performance mode for it say so themselves (the owner, Dec 17,
			 * 2026, from the Duo's runs and from playing): their module's
			 * run_ahead_note (Yoshi's Island's, Symphony of the Night's). */
			const char* device;
			int mm;
			if (!off && !strcmp(key, "run_ahead") && gm->run_ahead_note && ui_known_gap(&device, &mm) && !strcmp(device, "Duo")) {
				/* (the module's own note for the Duo, where it has one now) */
				const char* own = gm->run_ahead_note();
				if (own) note = own;
			}
		}
	}
	if (menuNote[0]) note = menuNote, noteGold = true;
	else if (rowSel == 0) note = scopeAll ? N_("Changes here are saved for all games") : N_("Changes here are saved for this game only");
	if (n > ROW_VIS) {
		/* more rows than fit: a bar at the right edge, where the rows are in the list */
		SDL_Rect a = srow_rect(scr, rowTop + 1), z = srow_rect(scr, rowTop + ROW_VIS);
		int bw = SDL_max(2, mg->margin / 2), bx = screens[scr].rect.w - mg->margin + (mg->margin - bw) / 2;
		int th = z.y + z.h - a.y;
		ui_fill_round(scr, (SDL_Rect) { bx, a.y, bw, th }, (SDL_Color) { 60, 56, 84, 255 }, bw / 2);
		int bh = SDL_max(bw * 3, th * ROW_VIS / n), by = a.y + (th - bh) * rowTop / SDL_max(1, n - ROW_VIS);
		ui_fill_round(scr, (SDL_Rect) { bx, by, bw, bh }, ui_value_color(false), bw / 2);
	}
	if (note) draw_row_note(scr, mg, srow_rect(scr, SDL_min(n, rowTop + ROW_VIS)), note, noteGold);
}

/* The tabs' pictures, drawn from rectangles on a 24 x 24 grid (nothing to
 * load): Game a handheld, Tools a toolbox, Display a monitor, Screens two
 * screens, Controls a gamepad, Speed fast forward, Map a pin. fg is the
 * picture, bg what's behind it (its cut-outs). */
static void icon_fill(int scr, SDL_Rect box, int size, float gx, float gy, float gw, float gh, float gr, SDL_Color c) {
	float u = size / 24.0f;
	int x0 = box.x + (box.w - size) / 2, y0 = box.y + (box.h - size) / 2;
	int ix = x0 + (int) lroundf(gx * u), iy = y0 + (int) lroundf(gy * u);
	int iw = SDL_max(1, (int) lroundf((gx + gw) * u) - (int) lroundf(gx * u)), ih = SDL_max(1, (int) lroundf((gy + gh) * u) - (int) lroundf(gy * u));
	ui_fill_round(scr, (SDL_Rect) { ix, iy, iw, ih }, c, (int) lroundf(gr * u));
}
/* a triangle pointing right (dir 1) or down (dir 2), as one-row strips */
static void icon_tri(int scr, SDL_Rect box, int size, float gx, float gy, float gw, float gh, int dir, SDL_Color c) {
	float u = size / 24.0f;
	int x0 = box.x + (box.w - size) / 2, y0 = box.y + (box.h - size) / 2;
	int ix = x0 + (int) lroundf(gx * u), iy = y0 + (int) lroundf(gy * u), iw = (int) lroundf(gw * u), ih = (int) lroundf(gh * u);
	if (dir == 1) {
		for (int r = 0; r < ih; ++r) {
			float t = fabsf((r + 0.5f) / ih * 2 - 1);
			int w = SDL_max(1, (int) lroundf(iw * (1 - t)));
			ui_fill(scr, (SDL_Rect) { ix, iy + r, w, 1 }, c);
		}
	} else {
		for (int r = 0; r < ih; ++r) {
			int w = SDL_max(1, (int) lroundf(iw * (1 - (r + 0.5f) / ih)));
			ui_fill(scr, (SDL_Rect) { ix + (iw - w) / 2, iy + r, w, 1 }, c);
		}
	}
}
static void draw_tab_icon(int scr, int page, SDL_Rect box, SDL_Color fg, SDL_Color bg) {
	int size = SDL_min(box.h * 68 / 100, box.w * 80 / 100);
	SDL_Rect b = box;
#define F(x, y, w, h, r, c) icon_fill(scr, b, size, x, y, w, h, r, c)
	/* (pictures, the owner's, Dec 7, 2026: a cartridge between the North
	 * American and the Japanese / European ones, a palette, a gear) */
	SDL_Rect pic = { box.x + (box.w - size) / 2, box.y + (box.h - size) / 2, size, size };
	switch (page) {
	case PG_GAME: /* the Game page, Settings > In-game */
		ui_icon(scr, ICON_IN_GAME, pic, fg);
		break;
	case ICON_SYSTEM: /* Settings > System, and the System page */
	case PG_SYSTEM:
		ui_icon(scr, ICON_SYSTEM_GEAR, pic, fg);
		break;
	case PG_SCREENS: /* two screens, one over the other */
		F(4, 1.5f, 16, 9.5f, 1.5f, fg);
		F(6, 3.5f, 12, 5.5f, 0.5f, bg);
		F(4, 13, 16, 9.5f, 1.5f, fg);
		F(6, 15, 12, 5.5f, 0.5f, bg);
		break;
	case PG_LOOK: /* a painter's palette: the Look page, Settings > Look and Feel */
		ui_icon(scr, ICON_APPEARANCE, pic, fg);
		break;
	case PG_CONTROLS: /* a gamepad */
		F(1, 6.5f, 22, 12, 6, fg);
		F(4.5f, 11.6f, 6, 1.8f, 0.5f, bg);
		F(6.6f, 9.5f, 1.8f, 6, 0.5f, bg);
		F(14.2f, 9.2f, 3.2f, 3.2f, 1.6f, bg);
		F(17.4f, 12.2f, 3.2f, 3.2f, 1.6f, bg);
		break;
	case PG_THISGAME: /* this game's own: two screens, the second one lit (its settings are that screen's for now) */
		F(4, 1.5f, 16, 9.5f, 1.5f, fg);
		F(4, 13, 16, 9.5f, 1.5f, fg);
		F(6, 15, 12, 5.5f, 0.5f, bg);
		break;
	case PG_FF: /* fast forward */
		icon_tri(scr, b, size, 2.5f, 5, 9.5f, 14, 1, fg);
		icon_tri(scr, b, size, 12, 5, 9.5f, 14, 1, fg);
		break;
	case GAME_ICON_INTEGRATIONS: /* a plug: Settings > Integrations (other apps) */
		F(7, 1.5f, 2.8f, 6.5f, 1, fg);
		F(14.2f, 1.5f, 2.8f, 6.5f, 1, fg);
		F(4, 7, 16, 8.5f, 3, fg);
		F(8, 14, 8, 4.5f, 2, fg);
		F(10.6f, 17.5f, 2.8f, 5, 1, fg);
		break;
	}
#undef F
}

void game_page_icon(int scr, int icon, SDL_Rect box, SDL_Color fg, SDL_Color bg) {
	draw_tab_icon(scr, icon, box, fg, bg);
}

/* ---------------------------------------------------------------- the Game page
 *
 * Two layouts (the owner, Dec 7, 2026: both, as the pause_menu setting).
 * "compact", the default: on the left a card with the slot's picture,
 * its name and time, a dot for each slot, Save, Load and Undo; on the
 * right Resume and Restart, the tools, and the two Close buttons, as lists.
 * "gallery": Restart and Resume along the top, the slots as a strip of
 * pictures with Save, Load and Undo under them, the rest as round buttons
 * along the bottom. The D-pad goes to the nearest button that way (greyed
 * out ones skipped); on the slot, left and right change it. */

static bool activate(int item, enum GameExit* exitTo);


/* the on-screen message just set gets the menu's icon for what was done (draw_osd) */
int osdIcon = PI_NONE;
char osdIconFor[256];
void osd_icon(int id) {
	const char* t = ui_osd_text();
	osdIcon = id;
	snprintf(osdIconFor, sizeof(osdIconFor), "%s", t ? t : "");
}

/* a triangle on the icons' 24 x 24 grid: dir 0 left, 1 right, 2 down, 3 up */
static void icon_tri4(int scr, SDL_Rect box, int size, float gx, float gy, float gw, float gh, int dir, SDL_Color c) {
	float u = size / 24.0f;
	int x0 = box.x + (box.w - size) / 2, y0 = box.y + (box.h - size) / 2;
	int ix = x0 + (int) lroundf(gx * u), iy = y0 + (int) lroundf(gy * u), iw = (int) lroundf(gw * u), ih = (int) lroundf(gh * u);
	for (int r = 0; r < ih; ++r) {
		float f = (r + 0.5f) / ih;
		if (dir <= 1) {
			int w = SDL_max(1, (int) lroundf(iw * (1 - fabsf(f * 2 - 1))));
			ui_fill(scr, (SDL_Rect) { dir == 1 ? ix : ix + iw - w, iy + r, w, 1 }, c);
		} else {
			int w = SDL_max(1, (int) lroundf(iw * (dir == 2 ? 1 - f : f)));
			ui_fill(scr, (SDL_Rect) { ix + (iw - w) / 2, iy + r, w, 1 }, c);
		}
	}
}

/* the Game page's pictures, from rectangles as the tabs' (bg: what's behind, for the cut-outs) */
void pause_icon(int scr, int id, SDL_Rect b, int size, SDL_Color fg, SDL_Color bg) {
#define F(x, y, w, h, r, c) icon_fill(scr, b, size, x, y, w, h, r, c)
#define T(x, y, w, h, d) icon_tri4(scr, b, size, x, y, w, h, d, fg)
	switch (id) {
	case PI_PLAY: T(6, 3.5f, 14, 17, 1); break;                      /* play */
	case PI_RESTART: F(4, 4, 3, 16, 1, fg); T(7.5f, 4, 12.5f, 16, 0); break; /* back to the start */
	case PI_SAVE:                                                     /* an arrow into a tray, out of it */
	case PI_LOAD:
		F(3, 13, 2.6f, 8, 1, fg), F(18.4f, 13, 2.6f, 8, 1, fg), F(3, 18.4f, 18, 2.6f, 1, fg);
		if (id == PI_SAVE) F(10.7f, 2, 2.6f, 8, 0, fg), T(6, 9, 12, 7, 2);
		else T(6, 1.5f, 12, 7, 3), F(10.7f, 8, 2.6f, 8.5f, 0, fg);
		break;
	case PI_UNDO:                                                     /* an arrow turning back */
		F(8, 5, 13, 14.5f, 7.25f, fg), F(10.6f, 7.6f, 7.8f, 9.3f, 4.6f, bg), F(4, 7.6f, 9, 9.3f, 0, bg);
		F(5, 16.9f, 6, 2.6f, 0, fg);
		T(1.5f, 1, 8, 12.5f, 0);
		break;
	case PI_KEY:                                                      /* a key: cheats */
		F(1.5f, 6.5f, 11, 11, 5.5f, fg), F(4.5f, 9.5f, 5, 5, 2.5f, bg);
		F(11, 10.7f, 11.5f, 2.6f, 0, fg), F(16.5f, 12, 2.6f, 5, 0.5f, fg), F(19.9f, 12, 2.6f, 4, 0.5f, fg);
		break;
	case PI_CAMERA:
		F(8, 3.5f, 8, 5, 1.5f, fg), F(1.5f, 6.5f, 21, 14, 3, fg);
		F(7, 8.5f, 10, 10, 5, bg), F(9.4f, 10.9f, 5.2f, 5.2f, 2.6f, fg);
		break;
	case PI_CLIP: F(1.5f, 6, 14, 12, 3, fg); T(14.5f, 6.5f, 8, 11, 0); break; /* a video camera */
	case PI_TROPHY:
		F(5.5f, 2.5f, 13, 11, 5.5f, fg), F(5.5f, 2.5f, 13, 5, 1, fg);
		F(1.5f, 3.5f, 5, 6.5f, 2.5f, fg), F(3.5f, 5.5f, 2.5f, 2.5f, 1, bg);
		F(17.5f, 3.5f, 5, 6.5f, 2.5f, fg), F(18, 5.5f, 2.5f, 2.5f, 1, bg);
		F(5.5f, 3.5f, 13, 4, 1, fg);
		F(10.7f, 13, 2.6f, 4.5f, 0, fg), F(6.5f, 17.5f, 11, 3.5f, 1.2f, fg);
		break;
	case PI_GRID:                                                     /* the game list */
		F(2.5f, 2.5f, 8.5f, 8.5f, 2, fg), F(13, 2.5f, 8.5f, 8.5f, 2, fg), F(2.5f, 13, 8.5f, 8.5f, 2, fg), F(13, 13, 8.5f, 8.5f, 2, fg);
		break;
	case PI_DISC:
		F(2, 2, 20, 20, 10, fg), F(8, 8, 8, 8, 4, bg), F(10.4f, 10.4f, 3.2f, 3.2f, 1.6f, fg);
		break;
	case PI_POWER:
		F(2.5f, 3.5f, 19, 19, 9.5f, fg), F(5.2f, 6.2f, 13.6f, 13.6f, 6.8f, bg), F(8.2f, 1, 7.6f, 11, 0, bg);
		F(10.7f, 1.5f, 2.6f, 10.5f, 1.3f, fg);
		break;
	}
#undef F
#undef T
}
static int item_icon(int item) {
	switch (item) {
	case M_RESUME: return PI_PLAY;
	case M_RESTART: return PI_RESTART;
	case M_SAVE: return PI_SAVE;
	case M_LOAD: return PI_LOAD;
	case M_UNDO: return PI_UNDO;
	case M_CHEATS: return PI_KEY;
	case M_SHOT: return PI_CAMERA;
	case M_CLIP: return PI_CLIP;
	case M_ACH: return PI_TROPHY;
	case M_DISC: return PI_DISC;
	case M_LIBRARY: return PI_GRID;
	case M_EXIT: return PI_POWER;
	}
	return PI_NONE;
}
/* the lists' groups ("compact"): 0 Resume, Restart and Change disc, 1 the tools, 2 the
 * Close buttons; -1 the slot's own (on the card) */
static int item_group(int item) {
	if (item == M_RESUME || item == M_RESTART || item == M_DISC) return 0;
	if (item == M_LIBRARY || item == M_EXIT) return 2;
	if (item == M_SAVE || item == M_LOAD || item == M_UNDO || item == M_SLOT) return -1;
	return 1;
}

/* gallery: the round buttons along the bottom */
static bool round_button(int item) {
	return item_group(item) >= 1 || item == M_DISC;
}

typedef struct {
	bool gallery;
	SDL_Rect r[PAGE_ITEMS];   /* each item's key (the slot: its picture, or the strip) */
	SDL_Rect hit[PAGE_ITEMS]; /* where a finger finds it */
	SDL_Rect card, panel;     /* compact: the slot's card; gallery: the slots' panel */
	SDL_Rect group[3];        /* compact: the lists' panels (w 0: none) */
	SDL_Rect arrow[2];        /* compact: ‹ › over the picture's sides */
	int infoY, dotsY, dotsX;  /* compact: the slot's name and time, its dots (centres); gallery: the title row */
	int cardW, cardH, step, nVis; /* gallery: the strip's pictures, one every step pixels, nVis at once */
	int noteY, cap, rad, picRad, pad, px;
} PauseGeom;

static float stripFirst, stripShown; /* gallery: the first slot shown in the strip, and where it is on its way there */
static int stripFollow = -1;         /* the slot the strip last moved to show */

static PauseGeom pause_geom(int scr) {
	PauseGeom g;
	memset(&g, 0, sizeof(g));
	MenuGeom mg = menu_geom(scr);
	int px = (int) ui_px(scr);
	int W = screens[scr].rect.w, H = screens[scr].rect.h, m = mg.margin, gap = px * 4;
	int top = mg.top, bot = H - m - mg.h * 7 / 10; /* (the note line under it all) */
	g.noteY = (bot + H) / 2;
	g.cap = mg.cap, g.rad = mg.rad, g.pad = px * 5, g.px = px;
	g.picRad = mg.rad * 3 / 2;
	g.gallery = !strcmp(cfg->pauseMenu, "gallery");
	int p = g.pad;
	if (!g.gallery) {
		SDL_Rect L = { m, top, (W - m * 2 - gap) * 47 / 100, bot - top };
		SDL_Rect R = { L.x + L.w + gap, top, W - m - (L.x + L.w + gap), bot - top };
		g.card = L;
		int undoH = px * 14, keyH = px * 20, infoH = g.cap * 2 + px * 2, dotsH = px * 8;
		int below = infoH + dotsH + gap * 2 + keyH + gap + undoH + p;
		int pw = L.w - p * 2, ph = SDL_min(pw * 3 / 4, L.h - p - below);
		int picW = ph * 4 / 3;
		SDL_Rect pic = { L.x + (L.w - picW) / 2, L.y + p, picW, ph };
		g.infoY = pic.y + pic.h + infoH / 2 + px;
		g.dotsY = pic.y + pic.h + infoH + dotsH / 2;
		g.dotsX = L.x + L.w / 2;
		int ad = px * 13;
		g.arrow[0] = (SDL_Rect) { pic.x + px * 3, pic.y + (pic.h - ad) / 2, ad, ad };
		g.arrow[1] = (SDL_Rect) { pic.x + pic.w - ad - px * 3, pic.y + (pic.h - ad) / 2, ad, ad };
		SDL_Rect u = { L.x + p, L.y + L.h - p - undoH, pw, undoH };
		int kw = (pw - gap) / 2;
		SDL_Rect sv = { L.x + p, u.y - gap - keyH, kw, keyH }, ld = { L.x + p + kw + gap, u.y - gap - keyH, pw - kw - gap, keyH };
		/* the lists: as many rows as there are, as tall as they fit (at most px * 24), the groups spread down the column */
		int nRows = 0, nIn[3] = { 0 };
		for (int i = 0; i < nMenuItems; ++i)
			if (item_group(menuItems[i]) >= 0) ++nIn[item_group(menuItems[i])], ++nRows;
		int ng = (nIn[0] > 0) + (nIn[1] > 0) + (nIn[2] > 0), gpad = px * 2;
		int rh = SDL_min(px * 24, (R.h - gap * (ng - 1) - gpad * 2 * ng) / SDL_max(1, nRows));
		int spare = R.h - rh * nRows - gpad * 2 * ng - gap * (ng - 1);
		int gg = gap + (ng > 1 ? spare / (ng - 1) : 0);
		int y = R.y, at[3];
		for (int k = 0; k < 3; ++k) {
			if (!nIn[k]) continue;
			g.group[k] = (SDL_Rect) { R.x, y, R.w, rh * nIn[k] + gpad * 2 };
			at[k] = y + gpad;
			y += g.group[k].h + gg;
		}
		for (int i = 0; i < nMenuItems; ++i) {
			int it = menuItems[i], k = item_group(it);
			if (k >= 0) {
				g.r[i] = (SDL_Rect) { R.x + gpad, at[k], R.w - gpad * 2, rh };
				at[k] += rh;
			} else if (it == M_SLOT) g.r[i] = pic;
			else if (it == M_SAVE) g.r[i] = sv;
			else if (it == M_LOAD) g.r[i] = ld;
			else if (it == M_UNDO) g.r[i] = u;
			g.hit[i] = g.r[i];
			if (it == M_SLOT) g.hit[i] = (SDL_Rect) { L.x, pic.y, L.w, g.dotsY + dotsH / 2 + px * 2 - pic.y }; /* (and its name and dots) */
		}
		return g;
	}
	/* gallery: Restart and Resume along the top, the round buttons along the bottom, the slots between */
	int rh = px * 20;
	SDL_Rect rst = { m, top, (W - m * 2 - gap) * 36 / 100, rh };
	SDL_Rect res = { rst.x + rst.w + gap, top, W - m - (rst.x + rst.w + gap), rh };
	int nb = 0;
	for (int i = 0; i < nMenuItems; ++i) nb += round_button(menuItems[i]);
	int colW = (W - m * 2) / SDL_max(1, nb), bd = SDL_min(px * 22, colW * 4 / 5), cc = g.cap * 7 / 10;
	int by = bot - cc * 2 - px * 2 - bd;
	g.panel = (SDL_Rect) { m, top + rh + gap, W - m * 2, by - px * 3 - (top + rh + gap) };
	SDL_Rect P = g.panel;
	g.infoY = P.y + p + g.cap / 2; /* (the title row) */
	int kh = px * 18, ky = P.y + P.h - p - kh;
	int uw = (P.w - p * 2) * 24 / 100, kw = (P.w - p * 2 - uw - gap * 2) / 2;
	SDL_Rect sv = { P.x + p, ky, kw, kh }, ld = { sv.x + kw + gap, ky, kw, kh }, u = { ld.x + kw + gap, ky, P.x + P.w - p - (ld.x + kw + gap), kh };
	int y0 = g.infoY + g.cap / 2 + p, labelH = g.cap * 2 + px * 4, cg = px * 4, sw = P.w - p * 2;
	g.nVis = 5;
	g.cardW = SDL_min((sw - cg * (g.nVis - 1)) / g.nVis, (ky - gap - y0 - labelH) * 4 / 3);
	g.cardH = g.cardW * 3 / 4;
	g.step = (sw - g.cardW) / (g.nVis - 1);
	SDL_Rect strip = { P.x + p, y0, sw, g.cardH + labelH };
	int bi = 0;
	for (int i = 0; i < nMenuItems; ++i) {
		int it = menuItems[i];
		if (it == M_RESUME) g.r[i] = res;
		else if (it == M_RESTART) g.r[i] = rst;
		else if (it == M_SLOT) g.r[i] = strip;
		else if (it == M_SAVE) g.r[i] = sv;
		else if (it == M_LOAD) g.r[i] = ld;
		else if (it == M_UNDO) g.r[i] = u;
		g.hit[i] = g.r[i];
		if (round_button(it)) {
			int cx = m + colW * bi + colW / 2;
			g.r[i] = (SDL_Rect) { cx - bd / 2, by, bd, bd };
			g.hit[i] = (SDL_Rect) { m + colW * bi, by - px * 2, colW, bot - by + px * 2 };
			++bi;
		}
	}
	return g;
}

static int item_index(int item) {
	for (int i = 0; i < nMenuItems; ++i)
		if (menuItems[i] == item) return i;
	return -1;
}
/* gallery: slot i's picture in the strip, as it's shown now */
static SDL_Rect strip_card(const PauseGeom* g, int i) {
	SDL_Rect s = g->r[item_index(M_SLOT)];
	return (SDL_Rect) { s.x + (int) lroundf((i - stripShown) * g->step), s.y, g->cardW, g->cardH };
}
/* the strip moved to show slot i (when the slot changes) */
static void strip_show(int i, int nVis) {
	if (i < stripFirst) stripFirst = i;
	if (i > stripFirst + nVis - 1) stripFirst = i - nVis + 1;
	stripFollow = i;
}

/* the dots: one per slot, the chosen one long; cell i is centred at x0 + cell * (i + 0.5) */
static int dots_cell(int px) { return px * 5; }
static void draw_dots(int scr, int cx, int cy, int px) {
	int cell = dots_cell(px), d = px * 2, x0 = cx - cell * 5;
	for (int i = 0; i < 10; ++i) {
		slot_look(i);
		int w = i == stateSlot ? d * 2 + px : d, x = x0 + cell * i + (cell - w) / 2;
		SDL_Color c = i == stateSlot ? ui_key_mid(KEY_SEL)
		            : slotInfo[i].has ? (ui_theme_light() ? (SDL_Color) { 120, 122, 140, 255 } : (SDL_Color) { 200, 200, 212, 255 })
		            : (ui_theme_light() ? (SDL_Color) { 205, 206, 214, 255 } : (SDL_Color) { 70, 70, 84, 255 });
		ui_fill_round(scr, (SDL_Rect) { x, cy - d / 2, w, d }, c, d / 2);
	}
}

/* ink for a key's text and picture */
static SDL_Color pause_ink(bool sel, bool en, bool red) {
	if (!en) return C_DIS;
	if (sel) return ui_ink_on(ui_key_mid(KEY_SEL));
	if (red) return ui_theme_light() ? (SDL_Color) { 200, 44, 44, 255 } : (SDL_Color) { 255, 112, 112, 255 };
	return ui_theme_light() ? (SDL_Color) { 52, 54, 70, 255 } : C_TEXT;
}
static SDL_Color pause_dim(void) {
	return ui_theme_light() ? (SDL_Color) { 108, 110, 128, 255 } : (SDL_Color) { 150, 152, 168, 255 };
}

/* the label a Game page button shows now */
static const char* item_text(int item, bool gallery) {
	static char buf[2][48];
	static int k;
	if (item == armedItem) {
		/* (asking first: what's about to happen, as a question, in red; the owner, Dec 7, 2026) */
		k ^= 1;
		if (item == M_LOAD) snprintf(buf[k], sizeof(buf[k]), tr("Load Slot %d?"), stateSlot);
		else if (item == M_SAVE) snprintf(buf[k], sizeof(buf[k]), tr("Save over Slot %d?"), stateSlot);
		else if (item == M_DISC) snprintf(buf[k], sizeof(buf[k]), tr("Put in Disc %d?"), discPick);
		else snprintf(buf[k], sizeof(buf[k]), "%s", item == M_RESTART ? tr("Restart?") : item == M_LIBRARY ? tr("Close game?") : tr("Close RetroDS?"));
		return buf[k];
	}
	if (item == M_UNDO) return tr(undoKind == UNDO_LOAD ? N_("Undo load"): undoKind == UNDO_SAVE ? N_("Undo save"): undoKind == UNDO_DISC ? N_("Undo disc change"): N_("Undo"));
	if (gallery && (item == M_SAVE || item == M_LOAD)) {
		k ^= 1;
		snprintf(buf[k], sizeof(buf[k]), item == M_SAVE ? tr("Save to Slot %d") : tr("Load Slot %d"), stateSlot);
		return buf[k];
	}
	if (item == M_SAVE) return tr("Save");
	if (item == M_LOAD) return tr("Load");
	if (gallery && item == M_SHOT) return tr("Screenshot");
	return tr(menuLabels[item]);
}

/* an icon and a label: from x, or centred in r (x < 0); the text made
 * smaller when it doesn't fit */
static void icon_label(int scr, SDL_Rect r, int x, int icon, int isz, int cap, const char* label, SDL_Color fg, SDL_Color bg, int pad) {
	int gap = icon >= 0 ? isz / 2 : 0, iw = icon >= 0 ? isz : 0;
	int room = r.w - pad * 2 - iw - gap - (x >= 0 ? x - r.x - pad : 0);
	int lw = ui_font_width(TF_BOLD, cap, label);
	if (lw > room) cap = SDL_max(4, cap * room / SDL_max(1, lw)), lw = ui_font_width(TF_BOLD, cap, label);
	if (x < 0) x = r.x + (r.w - (iw + gap + lw)) / 2;
	if (icon >= 0) pause_icon(scr, icon, (SDL_Rect) { x, r.y + (r.h - isz) / 2, isz, isz }, isz, fg, bg);
	ui_font_text(scr, TF_BOLD, x + iw + gap, r.y + r.h / 2, cap, label, fg, -1);
}

/* a key on the Game page: selected (the accent), else plain, or flat on a panel */
static void pause_key(int scr, const PauseGeom* g, int i, int cap, int isz, bool onPanel) {
	int it = menuItems[i];
	bool armed = it == armedItem, sel = i == menuSel && !armed, en = item_enabled(it);
	/* (asking first: amber, its text dark red; the owner, Dec 7, 2026) */
	int st = armed ? KEY_WARN : sel ? KEY_SEL : onPanel ? KEY_FLAT : KEY_PLAIN;
	ui_key(scr, g->r[i], g->rad, st);
	ui_inactive(!en);
	icon_label(scr, g->r[i], -1, armed ? PI_NONE : item_icon(it), isz, cap, item_text(it, g->gallery), armed ? UI_WARN_INK : pause_ink(sel, en, false),
	           sel ? ui_key_mid(KEY_SEL) : onPanel ? ui_accent_color(AC_HEADER) : ui_key_mid(KEY_PLAIN), g->pad);
	ui_inactive(false);
}

/* a slot's picture in r: the state's picture, the game's logo for a state
 * without one, or "Empty"; ring: the slot chosen (2: and selected) */
static void draw_slot_pic(int scr, const PauseGeom* g, int i, SDL_Rect r, int ring, bool bigEmpty) {
	slot_look(i);
	int px = g->px, rad = g->picRad;
	if (ring) {
		int o = ring == 2 ? px * 2 : px;
		SDL_Color c = ui_key_mid(KEY_SEL);
		if (ring == 1) c.a = 200;
		ui_fill_round(scr, (SDL_Rect) { r.x - o, r.y - o, r.w + o * 2, r.h + o * 2 }, c, rad + o);
	}
	int w, h;
	SDL_Texture** t = slotInfo[i].pic ? slot_pic(i, r.w, rad, &w, &h) : NULL;
	if (t) {
		ui_image(scr, t, w, h, "stretch", &r);
		return;
	}
	SDL_Color plate = ui_theme_light() ? (SDL_Color) { 222, 223, 230, 255 } : (SDL_Color) { 30, 30, 40, 255 };
	ui_fill_round(scr, r, plate, rad);
	if (slotInfo[i].has) {
		/* (saved before pictures were kept: the game's logo) */
		SDL_Rect in = { r.x + r.w / 8, r.y + r.h / 6, r.w * 3 / 4, r.h * 2 / 3 };
		if (logoTex[0] || logoTex[1]) ui_image(scr, logoTex, logoW, logoH, "fit", &in);
		return;
	}
	int c = bigEmpty ? g->cap : g->cap * 4 / 5;
	SDL_Color ink = pause_dim(); /* (the menu's secondary grey: #87) */
	ui_font_text(scr, TF_BOLD, r.x + r.w / 2, r.y + r.h / 2 - (bigEmpty ? c : 0), c, tr("Empty"), ink, 0);
	if (bigEmpty) {
		/* (between the arrows) */
		const char* hint = tr("Save here to come back to this moment");
		int hc = c * 3 / 4, room = r.w - px * 40, hw = ui_font_width(TF_BODY, hc, hint);
		if (hw > room) hc = hc * room / hw;
		ui_font_text(scr, TF_BODY, r.x + r.w / 2, r.y + r.h / 2 + c, hc, hint, ink, 0);
	}
}

/* compact: the middle of Change disc's ‹ (d 0) and › (1) on its row r */
static int disc_arrow(SDL_Rect r, int pad, int d) {
	return r.x + r.w - pad * (d ? 3 : 8) / 2;
}

static void draw_game_page(int scr) {
	PauseGeom g = pause_geom(scr);
	int px = g.px, cap = g.cap, gap = px * 4;
	int si = item_index(M_SLOT);
	char name[32];
	snprintf(name, sizeof(name), tr("Slot %d"), stateSlot);
	if (!g.gallery) {
		/* the slot's card */
		ui_panel(scr, g.card, g.rad);
		SDL_Rect pic = g.r[si];
		draw_slot_pic(scr, &g, stateSlot, pic, menuSel == si ? 2 : 0, true);
		for (int k = 0; k < 2; ++k) {
			ui_key(scr, g.arrow[k], g.rad, KEY_PLAIN);
			ui_font_text(scr, TF_BOLD, g.arrow[k].x + g.arrow[k].w / 2, g.arrow[k].y + g.arrow[k].h / 2, cap * 6 / 5, k ? "›" : "‹", pause_ink(false, true, false), 0);
		}
		ui_font_text(scr, TF_BOLD, pic.x + px * 2, g.infoY, cap, name, pause_ink(false, true, false), -1);
		{
			/* the date smaller where a long slot name and date would meet (French: "Emplacement 0", "Aujourd'hui, ...") */
			int room = pic.w - (int) (px * 4) - ui_font_width(TF_BOLD, cap, name) - (int) (px * 3);
			int wc = cap * 4 / 5, ww = ui_font_width(TF_BODY, wc, slotInfo[stateSlot].when);
			if (ww > room && ww > 0) wc = SDL_max(cap * 2 / 5, (int) ((long long) wc * room / ww));
			ui_font_text(scr, TF_BODY, pic.x + pic.w - px * 2, g.infoY, wc, slotInfo[stateSlot].when, pause_dim(), 1);
		}
		draw_dots(scr, g.dotsX, g.dotsY, px);
		for (int i = 0; i < nMenuItems; ++i) {
			int it = menuItems[i];
			if (it == M_SAVE || it == M_LOAD) pause_key(scr, &g, i, cap, cap * 3 / 2, true);
			if (it == M_UNDO) pause_key(scr, &g, i, cap * 9 / 10, cap * 5 / 4, true);
		}
		/* the lists */
		for (int k = 0; k < 3; ++k) {
			if (!g.group[k].w) continue;
			ui_panel(scr, g.group[k], g.rad);
			int prev = -1;
			for (int i = 0; i < nMenuItems; ++i) {
				if (item_group(menuItems[i]) != k) continue;
				SDL_Rect r = g.r[i];
				bool sel = i == menuSel && menuItems[i] != armedItem, en = item_enabled(menuItems[i]);
				if (sel) ui_key(scr, r, g.rad, KEY_SEL);
				else if (menuItems[i] == armedItem) ui_key(scr, r, g.rad, KEY_WARN);
				else if (prev >= 0 && prev != menuSel) ui_group_line(scr, r.x + g.pad, r.y, r.w - g.pad * 2);
				bool red = menuItems[i] == M_EXIT || menuItems[i] == armedItem;
				bool armed = menuItems[i] == armedItem;
				ui_inactive(!en);
				icon_label(scr, r, r.x + g.pad, item_icon(menuItems[i]), cap * 3 / 2, cap, item_text(menuItems[i], false), armed ? UI_WARN_INK : pause_ink(sel, en, red),
				           armed ? UI_WARN : sel ? ui_key_mid(KEY_SEL) : ui_accent_color(AC_HEADER), g.pad);
				if (menuItems[i] == M_DISC) {
					/* the disc that's in at its right; asking, with more than one to pick from, ‹ › */
					char in[60];
					int c = cap * 9 / 10;
					if (armed && disc_choice()) {
						for (int d = 0; d < 2; ++d) ui_font_text(scr, TF_BOLD, disc_arrow(r, g.pad, d), r.y + r.h / 2, cap * 6 / 5, d ? "›" : "‹", UI_WARN_INK, 0);
					} else if (!armed) {
						snprintf(in, sizeof(in), en ? tr("Disc %d") : tr("Only Disc %d here"), discIn);
						int room = r.w - g.pad * 3 - cap * 9 / 4 - ui_font_width(TF_BOLD, cap, item_text(M_DISC, false)), w = ui_font_width(TF_BODY, c, in);
						if (w > room && w > 0) c = c * SDL_max(1, room) / w;
						ui_font_text(scr, TF_BODY, r.x + r.w - g.pad, r.y + r.h / 2, c, in, sel ? pause_ink(sel, en, false) : pause_dim(), 1);
					}
				}
				ui_inactive(false);
				prev = i;
			}
		}
	} else {
		for (int i = 0; i < nMenuItems; ++i) {
			int it = menuItems[i];
			if (it == M_RESUME) pause_key(scr, &g, i, cap * 6 / 5, cap * 8 / 5, false);
			if (it == M_RESTART) pause_key(scr, &g, i, cap, cap * 3 / 2, false);
		}
		/* the slots */
		ui_panel(scr, g.panel, g.rad);
		SDL_Rect P = g.panel, S = g.r[si];
		ui_font_text(scr, TF_BOLD, P.x + g.pad + px * 2, g.infoY, cap * 4 / 5, tr("Save states"), pause_dim(), -1);
		draw_dots(scr, P.x + P.w - g.pad - px * 2 - dots_cell(px) * 5, g.infoY, px);
		if (stripFollow != stateSlot) strip_show(stateSlot, g.nVis);
		stripFirst = SDL_clamp(stripFirst, 0, 10 - g.nVis);
		stripShown += (stripFirst - stripShown) * 0.35f;
		if (fabsf(stripFirst - stripShown) < 0.01f) stripShown = stripFirst;
		int o = px * 3;
		SDL_Rect clip = { P.x + px + screens[scr].rect.x, S.y - o + screens[scr].rect.y, P.w - px * 2, S.h + o * 2 }; /* (ui_clip's are the window's) */
		ui_clip(scr, &clip);
		for (int i = 0; i < 10; ++i) {
			SDL_Rect c = strip_card(&g, i);
			if (c.x + c.w < P.x || c.x > P.x + P.w) continue;
			draw_slot_pic(scr, &g, i, c, i == stateSlot ? (menuSel == si ? 2 : 1) : 0, false);
			char nm[32];
			snprintf(nm, sizeof(nm), tr("Slot %d"), i);
			int ly = c.y + c.h + px * 3 + cap * 4 / 10;
			ui_font_text(scr, TF_BOLD, c.x + c.w / 2, ly, cap * 8 / 10, nm, i == stateSlot ? pause_ink(false, true, false) : pause_dim(), 0);
			if (slotInfo[i].has) {
				int tc = cap * 6 / 10, tw = ui_font_width(TF_BODY, tc, slotInfo[i].when);
				if (tw > c.w) tc = tc * c.w / tw;
				ui_font_text(scr, TF_BODY, c.x + c.w / 2, ly + cap * 13 / 10, tc, slotInfo[i].when, pause_dim(), 0);
			}
		}
		ui_clip(scr, NULL);
		for (int i = 0; i < nMenuItems; ++i) {
			int it = menuItems[i];
			if (it == M_SAVE || it == M_LOAD) pause_key(scr, &g, i, cap, cap * 3 / 2, true);
			if (it == M_UNDO) pause_key(scr, &g, i, cap * 9 / 10, cap * 5 / 4, true);
		}
		/* the round buttons, their names under them */
		for (int i = 0; i < nMenuItems; ++i) {
			int it = menuItems[i];
			if (!round_button(it)) continue;
			SDL_Rect c = g.r[i];
			bool sel = i == menuSel && it != armedItem, en = item_enabled(it), red = it == M_EXIT || it == armedItem;
			bool armed = it == armedItem;
			ui_key(scr, c, c.h / 2, armed ? KEY_WARN : sel ? KEY_SEL : KEY_PLAIN);
			ui_inactive(!en);
			pause_icon(scr, item_icon(it), c, c.w * 45 / 100, armed ? UI_WARN_INK : pause_ink(sel, en, red && !sel), armed ? UI_WARN : sel ? ui_key_mid(KEY_SEL) : ui_key_mid(KEY_PLAIN));
			int cc = cap * 7 / 10;
			const char* nm = item_text(it, true);
			char arrows[60];
			if (it == M_DISC && armed && disc_choice()) snprintf(arrows, sizeof(arrows), "‹  %s  ›", nm), nm = arrows; /* (a tap on either end: another disc) */
			int nw = ui_font_width(TF_BOLD, cc, nm), room = g.hit[i].w - px * 2;
			if (nw > room) cc = cc * room / nw;
			/* (under the buttons, on the darkened game: light in either theme) */
			SDL_Color ink = !en ? C_DIS : red ? (SDL_Color) { 255, 112, 112, 255 } : (SDL_Color) { 214, 214, 226, 255 };
			ui_font_text(scr, TF_BOLD, c.x + c.w / 2, c.y + c.h + px * 2 + cap * 7 / 10, cc, nm, ink, 0);
			ui_inactive(false);
		}
	}
	(void) gap;
	if (menuNote[0]) {
		MenuGeom mg = menu_geom(scr);
		int nc = SDL_min(mg.noteCap, mg.noteCap * mg.w / SDL_max(1, ui_font_width(TF_BOLD, mg.noteCap, menuNote)));
		ui_font_text(scr, TF_BOLD, screens[scr].rect.w / 2, g.noteY, nc, menuNote, C_GOLD, 0);
	}
}

/* the D-pad on the Game page: the nearest button that way that can be used
 * (on the slot, left and right change it: the caller) */
static void game_page_move(int dx, int dy) {
	PauseGeom g = pause_geom(ui_touch_screen());
	SDL_Rect c = g.r[menuSel];
	if (g.gallery && menuItems[menuSel] == M_SLOT) c = strip_card(&g, stateSlot); /* (from the strip: where its slot is) */
	int best = -1;
	long bestCost = LONG_MAX;
	for (int i = 0; i < nMenuItems; ++i) {
		SDL_Rect r = g.r[i];
		if (i == menuSel || !r.w || !item_enabled(menuItems[i])) continue;
		int prim, lat, centre;
		if (dy) {
			prim = dy > 0 ? r.y - (c.y + c.h) : c.y - (r.y + r.h);
			if ((dy > 0 && r.y + r.h / 2 <= c.y + c.h / 2) || (dy < 0 && r.y + r.h / 2 >= c.y + c.h / 2)) continue;
			lat = SDL_max(0, SDL_max(r.x - (c.x + c.w), c.x - (r.x + r.w)));
			centre = abs((r.x + r.w / 2) - (c.x + c.w / 2));
		} else {
			prim = dx > 0 ? r.x - (c.x + c.w) : c.x - (r.x + r.w);
			if ((dx > 0 && r.x + r.w / 2 <= c.x + c.w / 2) || (dx < 0 && r.x + r.w / 2 >= c.x + c.w / 2)) continue;
			lat = SDL_max(0, SDL_max(r.y - (c.y + c.h), c.y - (r.y + r.h)));
			centre = abs((r.y + r.h / 2) - (c.y + c.h / 2));
		}
		long cost = (long) SDL_max(0, prim) + lat * 3L + centre / 8;
		if (cost < bestCost) bestCost = cost, best = i;
	}
	if (best >= 0) menuSel = best;
}

/* fingers on the Game page: true if the session should end (*exitTo) */
static int pagePressX, pagePressY;
static float pagePressFirst;
static bool pageDragged;
static bool game_page_touch(const Pointer* p, enum GameExit* exitTo) {
	PauseGeom g = pause_geom(p->screen);
	int it = -1;
	for (int i = 0; i < nMenuItems; ++i)
		if (g.hit[i].w && in_rect(g.hit[i], p->x, p->y)) it = i;
	int si = item_index(M_SLOT);
	if (p->kind == 1) {
		ignorePointerUp = false;
		pagePress = it, pagePressX = p->x, pagePressY = p->y, pageDragged = false;
		pagePressFirst = stripFirst;
		if (it >= 0 && item_enabled(menuItems[it])) menuSel = it;
		return false;
	}
	if (p->kind == 3) {
		if (pagePress >= 0 && pagePress == si) {
			int dx = p->x - pagePressX;
			if (g.gallery) {
				if (abs(dx) > g.px * 4) pageDragged = true;
				if (pageDragged) stripShown = stripFirst = SDL_clamp(pagePressFirst - (float) dx / SDL_max(1, g.step), 0.f, 10.f - g.nVis);
			} else if (abs(dx) > g.px * 16) {
				slot_step(dx < 0 ? 1 : -1); /* (a swipe on the picture: the next slot that way) */
				pagePressX = p->x, pageDragged = true;
			}
		} else if (pagePress >= 0 && it >= 0 && item_enabled(menuItems[it])) menuSel = it;
		return false;
	}
	if (p->kind != 2) return false;
	bool done = false;
	if (pagePress == si && pageDragged && g.gallery) stripFirst = roundf(stripShown);
	if (!ignorePointerUp && !pageDragged && it >= 0 && it == pagePress) {
		if (it == si) {
			if (!g.gallery) {
				if (in_rect(g.arrow[0], p->x, p->y)) slot_step(-1);
				else if (in_rect(g.arrow[1], p->x, p->y)) slot_step(1);
				else if (abs(p->y - g.dotsY) < g.px * 6) {
					int cell = dots_cell(g.px), k = (p->x - (g.dotsX - cell * 5)) / cell;
					if (k >= 0 && k < 10) stateSlot = k, menuNote[0] = 0;
				}
			} else {
				for (int k = 0; k < 10; ++k)
					if (in_rect(strip_card(&g, k), p->x, p->y)) stateSlot = k, stripFollow = k, menuNote[0] = 0;
			}
		} else if (menuItems[it] == M_DISC && armedItem == M_DISC && disc_choice() && g.gallery && p->y > g.r[it].y + g.r[it].h) {
			discPick = disc_step(discPick, p->x > g.r[it].x + g.r[it].w / 2 ? 1 : -1);
		} else if (menuItems[it] == M_DISC && armedItem == M_DISC && disc_choice() && !g.gallery && p->x > disc_arrow(g.r[it], g.pad, 0) - g.pad * 2) {
			discPick = disc_step(discPick, p->x > (disc_arrow(g.r[it], g.pad, 0) + disc_arrow(g.r[it], g.pad, 1)) / 2 ? 1 : -1);
		} else done = activate(menuItems[it], exitTo);
	}
	pagePress = -1;
	ignorePointerUp = false;
	return done;
}

void draw_menu(void) {
	shoulder_textures();
	int scr = ui_touch_screen();
	/* (Overlays: the other screens undimmed, to show the bezel as it is) */
	bool preview = ovlOpen || pickWhich >= 0 || hexOpen;
	for (int s = 0; s < nScreens; ++s) if (!preview || s == scr) ui_dim(s, 170);
	draw_battery();
	float px = ui_px(scr);
	int cap = px * 11 / 2;   /* Futura capital height */
	int rad = px * 3;        /* box corner radius */
	if (card.open) {
		draw_card(scr);
		if (nScreens > 1) draw_paused_label(ui_other_screen());
		return;
	}
	if (achOpen) {
		/* the achievements page (#84): Back, then All / Unlocked / Locked
		 * between L1 and R1 (or the title, with no list to filter) */
		RaHead head = ach_head(scr);
		ra_page_head_draw(scr, &head, shoulderTex[0], shoulderTex[1], shoulderW, shoulderH);
		ra_page_draw(scr, ach_area(scr));
		if (nScreens > 1) {
			int o = ui_other_screen();
			if (!ra_page_draw_other(o)) draw_paused_label(o);
		}
		return;
	}
	if (noteOpen && !noteAndroid) { /* (Android's text box: the menu stays as it was under it) */
		draw_note(scr);
		if (nScreens > 1) {
			int o = ui_other_screen();
			draw_paused_label(o);
		}
		return;
	}
	if (patchesOpen) {
		draw_patches(scr);
		if (nScreens > 1) {
			int o = ui_other_screen();
			draw_paused_label(o);
		}
		return;
	}
	if (preview) {
		if (hexOpen) draw_hex(scr);
		else if (pickWhich >= 0) draw_picker(scr);
		else draw_ovl_menu(scr);
		return;
	}
	if (cheatsOpen) {
		draw_cheats(scr);
		if (nScreens > 1) {
			int o = ui_other_screen();
			draw_paused_label(o);
		}
		return;
	}
	/* (moved off the button that asked: called off, by the D-pad or a finger) */
	if (armedItem >= 0 && menuItems[menuSel] != armedItem) armedItem = -1, menuNote[0] = 0;
	MenuGeom mg = menu_geom(scr);
	cap = mg.cap;
	rad = mg.rad;
	for (int t = 0; t < n_tabs(); ++t) {
		SDL_Rect r = top_box(scr, t, n_tabs());
		bool on = tab_page(t) == curPage;
		ui_key(scr, r, rad, on ? KEY_LIT : KEY_PLAIN);
		draw_tab_icon(scr, tab_page(t), r, on ? ui_ink_on(ui_key_mid(KEY_LIT)) : ui_theme_light() ? (SDL_Color) { 92, 94, 112, 255 } : (SDL_Color) { 150, 152, 168, 255 }, ui_key_mid(on ? KEY_LIT : KEY_PLAIN));
	}
	SDL_Rect t0 = top_box(scr, 0, n_tabs()), t1 = top_box(scr, n_tabs() - 1, n_tabs());
	/* L1 / R1 button prompts beside the tabs (the prompt art is 25:16) */
	int gw = mg.prompt, gh = gw * 16 / 25;
	SDL_Rect g0 = { mg.margin, t0.y + (t0.h - gh) / 2, gw, gh };
	SDL_Rect g1 = { mg.margin + mg.w - gw, t1.y + (t1.h - gh) / 2, gw, gh };
	if (shoulderTex[0][0] || shoulderTex[0][1]) {
		ui_image(scr, shoulderTex[0], shoulderW, shoulderH, "stretch", &g0);
		ui_image(scr, shoulderTex[1], shoulderW, shoulderH, "stretch", &g1);
	} else {
		ui_text(scr, t0.x - px * 14, t0.y + (t0.h - px * 7) / 2, px, "L1", C_DIS);
		ui_text(scr, t1.x + t1.w + px * 3, t1.y + (t1.h - px * 7) / 2, px, "R1", C_DIS);
	}
	if (page_is_rows(curPage)) {
		draw_rows_page(scr, &mg);
		if (nScreens > 1) {
			int o = ui_other_screen();
			draw_paused_label(o);
		}
		return;
	}
	draw_game_page(scr);
	if (nScreens > 1) {
		int o = ui_other_screen();
		draw_paused_label(o);
	}
}

void note_open(bool fromBar) {
	noteOpen = true;
	noteFromBar = fromBar;
	noteLen = 0, noteText[0] = 0;
	noteShift = true; /* (a capital first) */
	noteRow = 1, noteCol = 0;
	notePressKey = -1;
	menuNote[0] = 0;
	noteAndroid = false;
#ifdef __ANDROID__
	/* Android: its own text box, as the game list's report (the owner, Dec 8,
	 * 2026: the keyboard's voice typing works there). Not in a test's script,
	 * whose keys reach RetroDS's own (till its SYSTEM_TEXT line) */
	if (!ui_script_text_here() && android_note_dialog(TEXT_NOTE, tr("Submit a bug report"), tr("What went wrong? A few words help; you can leave it empty."), tr("Note")))
		noteAndroid = true;
#endif
}
/* each turn while Android's text box has the note: OK saves the report with
 * what was typed (nothing is fine), Cancel saves it without a note: the
 * moment is already taken and can't be had again */
void note_poll(void) {
#ifdef __ANDROID__
	if (!noteOpen || !noteAndroid) return;
	char t[256] = "";
	int st = android_take_text(TEXT_NOTE, t, sizeof(t));
	if (!st) return;
	noteAndroid = false;
	if (st > 0) snprintf(noteText, sizeof(noteText), "%s", t), noteLen = (int) strlen(noteText);
	note_done(st > 0);
#endif
}
/* Done (keep: with what's typed) or Skip: the report saved; back to the
 * menu, or (from the quick bar) to the game */
void note_done(bool keep) {
	char out[200];
	bool ok = bug_finish(keep ? noteText : "", out, sizeof(out));
	noteOpen = false;
	if (noteFromBar) {
		menuOpen = false;
		ui_osd(ok ? "Bug report saved in bug-reports." : "%s", out);
	} else {
		snprintf(menuNote, sizeof(menuNote), "%s", ok ? tr("Bug report saved in bug-reports"): out);
	}
}

static void close_ach(void) {
	if (achOpen) ra_page_close(), fprintf(stderr, "menu: achievements closed\n");
	achOpen = false;
}

/* the page's header and its area below it: ra.c's (a game's page in the game list draws the same
 * one, #170), with this menu's own numbers */
static RaHead ach_head(int scr) {
	MenuGeom mg = menu_geom(scr);
	return (RaHead) { mg.margin, mg.w, mg.h, mg.gap, mg.tabY, mg.top, mg.cap, mg.rad, mg.pad, mg.prompt };
}
static SDL_Rect ach_area(int scr) {
	RaHead head = ach_head(scr);
	return ra_page_head_area(scr, &head);
}
/* the header's boxes: 0 Back, 1 to 3 the filters (between the L1 / R1 prompts) */
static SDL_Rect ach_box(int scr, int i) {
	RaHead head = ach_head(scr);
	return ra_page_head_box(&head, i);
}

void open_menu(void) {
	haptics_tick(); /* (opened from the game: a tick, #109) */
	bar_close();
	barShown = 0;
	cheatsOpen = false;
	patchesOpen = false;
	ovl_close_all();
	close_ach();
	scopeAll = false;
	set_page(0);
	menuOpen = true;
	fprintf(stderr, "menu: opened\n"); /* (for the tests) */
	menuSel = 0;
	menuPressed = -1;
	menuNote[0] = 0;
	armedItem = -1;
	slot_pics_dirty(); /* (looked at again: RetroArch may have saved one) */
	stripFollow = -1;
	stripShown = stripFirst;
}


static void rows_note(const char* what, bool all, bool kept) {
	if (menuNote[0] && !strncmp(menuNote, "Takes", 5)) return;
	snprintf(menuNote, sizeof(menuNote), "%s", kept ? tr("Saved for all games: this game keeps its own value") : all ? tr("Saved for all games"): tr("Saved for this game"));
	(void) what;
}

/* step row `key` by dir, for all games or this game. Either way the whole
 * list goes round, in the same order both ways; for this game, landing on
 * the value for all games takes this game's own away (row_reset), so there's
 * nothing left over to keep. (GBA DS's list had a hidden extra place, "same
 * as all games", where a step past either end went instead: going right
 * never reached what was left of the all-games value, going left nothing
 * right of it.) */

static void row_reset(const char* key);
static void row_change(const char* key, int dir, bool all) {
	menuNote[0] = 0;
	haptics_tick(); /* (a value stepped: a tick, as a move, #109) */
	/* (SMW-20, YI-9: one game's rows, kept for it: its module's settingsOwn) */
	for (const char* const* k = gm->settingsOwn ? gm->settings : NULL; k && *k; ++k) {
		if (!strcmp(key, *k)) all = false;
	}
	if (row_all_games(key)) all = true;
	if (!strcmp(key, "@overlay")) {
		ovlOpen = true;
		ovlSel = 0;
		ovlPress = -1;
		return;
	}
	if (!strcmp(key, "@bug")) {
		/* the moment the menu opened and the 10 seconds before it (the game
		 * has stood still since); then a note, and it's saved (note_done) */
		char what[200];
		bool ok = bug_report(what, sizeof(what));
		fprintf(stderr, "menu: Submit a bug report chosen: %s\n", ok ? "the note next" : what);
		if (ok) note_open(false);
		else snprintf(menuNote, sizeof(menuNote), "%s", what);
		return;
	}
	const Setting* st = config_setting(key);
	if (!st) return;
	const char* off = row_disabled(key);
	if (off) {
		snprintf(menuNote, sizeof(menuNote), "%s", off);
		return;
	}
	char path[1100];
	if (all) {
		if (!config_setting_step(&uniCfg, st, dir)) return;
		prefs_file(path, sizeof(path));
		write_setting(path, prefsHeader, &uniCfg, st);
		bool kept = game_has(st);
		if (!kept) {
			config_setting_copy(cfg, &uniCfg, st);
			setting_applied(st);
		}
		rows_note(key, true, kept);
	} else {
		bool had = game_has(st);
		if (!config_setting_step(cfg, st, dir)) return;
		const char *mine = (const char*) cfg + st->off, *theirs = (const char*) &uniCfg + st->off;
		if (st->field == SF_STR ? !strcmp(mine, theirs) : !memcmp(mine, theirs, st->size)) {
			/* (the value for all games again: this game needs none of its own) */
			if (had) row_reset(key);
			else setting_applied(st);
			return;
		}
		write_setting(gp.settings, gameHeader, cfg, st);
		game_keys_reload();
		setting_applied(st);
		rows_note(key, false, false);
	}
	fprintf(stderr, "setting: %s = %s (%s)\n", key, st->choices ? st->choices[config_setting_index(cfg, st) < 0 ? 0 : config_setting_index(cfg, st)].value : "?", all ? "all games" : "this game");
}

/* X: this game goes back to the value for all games */
static void row_reset(const char* key) {
	menuNote[0] = 0;
	const Setting* st = config_setting(key);
	if (!st) return;
	haptics_tick();
	if (!game_has(st)) {
		snprintf(menuNote, sizeof(menuNote), tr("Already the value for all games"));
		return;
	}
	char lines[2][2][24];
	const char* keys[2];
	int n = config_setting_lines(cfg, st, lines);
	for (int i = 0; i < n; ++i) keys[i] = lines[i][0];
	config_kv_remove(gp.settings, n, keys);
	game_keys_reload();
	config_setting_copy(cfg, &uniCfg, st);
	setting_applied(st);
	snprintf(menuNote, sizeof(menuNote), tr("Same as all games again"));
}

/* the controller on a settings page (the bar, then the rows) */
static bool row_skipped(int i) { /* (a greyed-out row: the selector goes past it) */
	return i > 0 && i <= rowN[curPage] && row_disabled(rowKeys[curPage][i - 1]);
}

static void rows_input(void) {
	int n = rowN[curPage];
	int step = btn_pressed(B_DOWN) ? 1 : btn_pressed(B_UP) ? n : 0;
	if (step) menuNote[0] = 0;
	for (int tries = 0; tries <= n + 1; ++tries) {
		/* (one step, then on past the greyed-out rows; the page's first row,
		 * when the selection rests on one, too) */
		if (step || tries) rowSel = (rowSel + (step ? step : 1)) % (n + 1);
		if (curPage == PG_THISGAME && rowSel == 0) rowSel = step == n ? n : 1; /* (no bar to stop on) */
		if (!row_skipped(rowSel)) break;
		if (!step && !tries) step = 1;
	}
	rows_scroll_to_sel();
	if (rowSel == 0) {
		if (btn_pressed(B_LEFT)) scopeAll = false;
		if (btn_pressed(B_RIGHT)) scopeAll = true;
		if (btn_pressed(B_A)) scopeAll = !scopeAll;
		return;
	}
	const char* key = rowKeys[curPage][rowSel - 1];
	bool all = scopeAll || btnNow[B_Y]; /* (Y held with a button: all games) */
	int dir = btn_pressed(B_LEFT) ? -1 : (btn_pressed(B_RIGHT) || btn_pressed(B_A)) ? 1 : 0;
	if (!dir && btn_pressed(B_Y)) dir = 1, all = true;
	if (dir) row_change(key, dir, all);
	if (btn_pressed(B_X) && key[0] != '@') row_reset(key);
}

/* a touch on a settings page, on its own: the bar sets which it changes, a row is
 * changed when the finger lifts on it (the left arrow steps back, the Game tag
 * takes this game's value away, the rest steps forward) */
static void rows_touch(const Pointer* p) {
	int n = rowN[curPage];
	if (p->kind == 1) {
		ignorePointerUp = false;
		rowPressed = -1;
		for (int h = 0; h < 2 && curPage != PG_THISGAME; ++h)
			if (in_rect(scope_rect(p->screen, h), p->x, p->y)) scopeAll = h == 1, rowSel = 0, menuNote[0] = 0, ignorePointerUp = true;
		for (int i = 1; i <= n; ++i)
			if (srow_shown(i) && !row_skipped(i) && in_rect(srow_rect(p->screen, i), p->x, p->y)) rowPressed = i, rowSel = i, rowDragY = p->y, rowDragged = false;
		if (rowPressed < 0) rowDragY = p->y, rowDragged = false;
	} else if (p->kind == 3 && n > ROW_VIS) {
		/* a finger dragged up or down moves the list a row at a time, and no longer counts as a tap */
		int step = SDL_max(1, srow_rect(p->screen, 2).y - srow_rect(p->screen, 1).y);
		if (abs(p->y - rowDragY) >= step) {
			rowTop = SDL_clamp(rowTop + (p->y < rowDragY ? 1 : -1), 0, n - ROW_VIS);
			rowDragY = p->y, rowDragged = true;
			ignorePointerUp = true;
		}
	} else if (p->kind == 2) {
		int i = rowPressed;
		if (!ignorePointerUp && !rowDragged && i >= 1 && srow_shown(i) && in_rect(srow_rect(p->screen, i), p->x, p->y)) {
			const char* key = rowKeys[curPage][i - 1];
			if (key[0] != '@' && rowTagOn[i] && in_rect(rowTag[i], p->x, p->y)) row_reset(key);
			else row_change(key, key[0] != '@' && in_rect(rowBack[i], p->x, p->y) ? -1 : 1, scopeAll);
		}
		rowPressed = -1;
		ignorePointerUp = false;
	}
}

/* Returns true if the session should end (*exitTo set). */
static bool activate(int item, enum GameExit* exitTo) {
	if (confirm_item(item) && item_enabled(item) && armedItem != item) {
		armedItem = item;
		if (item == M_DISC) discPick = disc_step(discIn, 1);
		if (item == M_DISC) snprintf(menuNote, sizeof(menuNote), "%s", tr("Only when the game asks for a disc: at any other time it restarts"));
		else if (item == M_RESTART) snprintf(menuNote, sizeof(menuNote), tr("Choose it again to restart: unsaved progress is lost"));
		else if (item == M_SAVE) snprintf(menuNote, sizeof(menuNote), "%s", tr("Choose it again to replace it: Undo brings it back"));
		else if (item == M_LOAD) snprintf(menuNote, sizeof(menuNote), "%s", tr("Choose it again to load it: Undo comes back here"));
		else if (item == M_EXIT) snprintf(menuNote, sizeof(menuNote), "%s", cfg->autoSave ? tr("Choose it again to close RetroDS: your place is saved") : tr("Choose it again to close RetroDS: unsaved progress is lost"));
		else snprintf(menuNote, sizeof(menuNote), "%s", cfg->autoSave ? tr("Choose it again to close the game: your place is saved") : tr("Choose it again to close the game: unsaved progress is lost"));
		return false;
	}
	armedItem = -1;
	switch (item) {
	case M_RESUME:
		menuOpen = false;
		break;
	case M_SHOT:
		menuOpen = false; /* taken from the next frame, without the menu */
		shotPending = true;
		shotCard = true;
		break;
	case M_CLIP:
		menuOpen = false;
		if (save_clip()) clipCard = clipPreview = true; /* (its picture from the next frame, without the menu) */
		break;
	case M_ACH:
		ra_page_open();
		achOpen = true;
		achPressed = false;
		break;
	case M_CHEATS:
		if (!cheats.n) snprintf(menuNote, sizeof(menuNote), tr("No cheats found (see Cheats in the wiki)"));
		else open_cheats();
		break;
	case M_PATCHES:
		open_patches();
		break;
	case M_SLOT:
		slot_step(1);
		break;
	case M_SAVE:
		if (user_save(gp.slot[stateSlot])) {
			char m[40];
			snprintf(m, sizeof(m), tr("State saved to slot %d"), stateSlot);
			ui_osd(m);
			osd_icon(PI_SAVE);
			menuOpen = false;
		} else {
			snprintf(menuNote, sizeof(menuNote), tr("Save failed"));
		}
		break;
	case M_UNDO: {
		if (undoKind == UNDO_NONE) break;
		bool wasLoad = undoKind != UNDO_SAVE; /* (or a disc changed: the game is somewhere else) */
		bool ok = user_undo();
		if (wasLoad && ok) {
			menuOpen = false;
			return false;
		}
		set_page(curPage);
		/* (the menu stays open, which hides the on-screen message: the note instead) */
		snprintf(menuNote, sizeof(menuNote), "%s", ok ? tr("The state saved over is back") : tr("Undo failed"));
		break;
	}
	case M_LOAD:
		if (!item_enabled(M_LOAD)) {
			snprintf(menuNote, sizeof(menuNote), tr("Nothing saved in slot %d yet"), stateSlot);
		} else if (user_load(gp.slot[stateSlot])) {
			char m[40];
			snprintf(m, sizeof(m), tr("Slot %d loaded"), stateSlot);
			if (!stateWarned) ui_osd(m), osd_icon(PI_LOAD);
			menuOpen = false;
			return false;
		} else if (stateLoadKind == STATE_FILE_OTHER_CORE) {
			/* (RetroArch's, from another of its GBA cores: issue #39) */
			/* (Settings > Save States says RetroArch's core has to be mGBA) */
			snprintf(menuNote, sizeof(menuNote), tr("Saved by another emulator: can't load it"));
		} else if (stateLoadKind == STATE_FILE_UNREADABLE) {
			snprintf(menuNote, sizeof(menuNote), tr("This state can't be read"));
		} else if (stateWhy[0]) {
			snprintf(menuNote, sizeof(menuNote), "%s", stateWhy);
		} else {
			snprintf(menuNote, sizeof(menuNote), tr("Load failed"));
		}
		break;
	case M_BUG: {
		/* the moment the menu opened, and the 10 seconds before it */
		char what[200];
		if (bug_report(what, sizeof(what))) note_open(false); /* (a note, then it's saved) */
		else snprintf(menuNote, sizeof(menuNote), "%s", what);
		break;
	}
	case M_RESTART:
		emu_reset(&emu);
		aheadReady = false;
		bug_reset();
		ra_reset();
		mapShownIdx = -1; /* back to the logo until the next map */
		if (gm->restart) gm->restart(); /* (the module's own, the same) */
		menuOpen = false;
		ui_osd("Game restarted");
		break;
	case M_DISC:
		if (user_disc(discPick)) {
			char m[60];
			snprintf(m, sizeof(m), tr("Disc %d is in"), discPick);
			ui_osd(m);
			menuOpen = false;
		} else {
			snprintf(menuNote, sizeof(menuNote), tr("Disc %d couldn't be read"), discPick);
		}
		break;
	case M_LIBRARY:
		*exitTo = GAME_TO_LIBRARY;
		return true;
	case M_EXIT:
		*exitTo = GAME_QUIT_APP;
		return true;
	}
	return false;
}

void card_close(void) {
	for (int v = 0; v < 2; ++v) {
		if (card.tex[v]) SDL_DestroyTexture(card.tex[v]);
		card.tex[v] = NULL;
	}
	card.open = false;
}

/* the card for a file just written, with the picture waiting in cardPx */
void card_open(const char* path, bool video, double seconds) {
	card_close();
	if (!cardPx) return;
	snprintf(card.path, sizeof(card.path), "%s", path);
	card.video = video, card.seconds = seconds, card.w = cardPxW, card.h = cardPxH;
	for (int v = 0; v < nViews; ++v) {
		card.tex[v] = SDL_CreateTexture(views[v].ren, SDL_PIXELFORMAT_ABGR8888, SDL_TEXTUREACCESS_STATIC, card.w, card.h);
		if (card.tex[v]) SDL_UpdateTexture(card.tex[v], NULL, cardPx, card.w * 4);
	}
	free(cardPx);
	cardPx = NULL;
	card.open = true;
	menuOpen = true; /* (the game paused while it's up) */
}

/* the card's parts on screen scr: the panel, the picture, the buttons (Share, Cancel, Save) */
/* the card's buttons, left to right (Share only on Android: its share sheet); Save lit */
#ifdef __ANDROID__
enum { CARD_SHARE, CARD_CANCEL, CARD_SAVE, CARD_N }; /* (as the face buttons sit: Y left, B bottom, A right; the owner, Dec 7, 2026) */
#else
enum { CARD_CANCEL, CARD_SAVE, CARD_N, CARD_SHARE = -1 };
#endif
static int card_rects(int scr, SDL_Rect* panel, SDL_Rect* pic, SDL_Rect* btn) {
	SDL_Rect r = screens[scr].rect;
	MenuGeom g = menu_geom(scr);
	int n = CARD_N;
	*panel = (SDL_Rect) { g.margin, g.margin, r.w - 2 * g.margin, r.h - 2 * g.margin };
	int by = panel->y + panel->h - g.pad - g.h;
	int bw = (panel->w - 2 * g.pad - (n - 1) * g.gap) / n;
	for (int i = 0; i < n; ++i) btn[i] = (SDL_Rect) { panel->x + g.pad + i * (bw + g.gap), by, bw, g.h };
	int top = panel->y + g.pad + g.h * 7 / 10 + g.gap;
	*pic = (SDL_Rect) { panel->x + g.pad, top, panel->w - 2 * g.pad, by - g.gap - top };
	return n;
}

static void draw_card(int scr) {
	SDL_Rect panel, pic, btn[3];
	int n = card_rects(scr, &panel, &pic, btn);
	MenuGeom g = menu_geom(scr);
	ui_fill_round(scr, panel, (SDL_Color) { 24, 24, 30, 255 }, g.rad);
	char title[96];
	if (card.video) snprintf(title, sizeof(title), "%s  %d:%02d", tr("Clip saved"), (int) (card.seconds + 0.5) / 60, (int) (card.seconds + 0.5) % 60);
	else snprintf(title, sizeof(title), "%s", tr("Screenshot saved"));
	ui_label(scr, panel.x + panel.w / 2, panel.y + g.pad + g.h * 7 / 20, g.cap, title, C_TEXT);
	ui_image(scr, card.tex, card.w, card.h, "fit", &pic);
	for (int i = 0; i < n; ++i) {
		const char* label = i == CARD_SAVE ? N_("Save (A)"): i == CARD_SHARE ? N_("Share (Y)"): N_("Cancel (B)");
		ui_key(scr, btn[i], g.rad, i == CARD_SAVE ? KEY_SEL : KEY_PLAIN);
		ui_label(scr, btn[i].x + btn[i].w / 2, btn[i].y + btn[i].h / 2, g.cap, label, C_TEXT);
	}
}

/* CARD_CANCEL deletes it, CARD_SAVE keeps it (it's saved already: the card
 * goes), CARD_SHARE keeps it and shares it */
static void card_act(int which) {
	const char* mime = card.video ? "video/mp4" : "image/png";
	if (which == CARD_CANCEL) {
		bool gone = unlink(card.path) == 0;
#ifdef __ANDROID__
		if (gone) android_media_scan(card.path, mime); /* (the gallery forgets it) */
#endif
		fprintf(stderr, "card: %s %s\n", gone ? "deleted" : "couldn't delete", card.path);
		ui_osd(gone ? (card.video ? "Clip deleted" : "Screenshot deleted") : "Couldn't delete it");
	} else if (which == CARD_SHARE) {
#ifdef __ANDROID__
		android_share(card.path, mime);
#endif
	}
	(void) mime;
	card_close();
	menuOpen = false;
}

static void card_tap(int scr, int x, int y) {
	SDL_Rect panel, pic, btn[3];
	int n = card_rects(scr, &panel, &pic, btn);
	SDL_Point pt = { x, y };
	for (int i = 0; i < n; ++i) {
		if (SDL_PointInRect(&pt, &btn[i])) card_act(i);
	}
}

/* Save Clip on the Game page, after Take Screenshot, while clips are on */
void clip_item(void) {
	int* p = pages[PG_GAME];
	int n = pageLen[PG_GAME], at = -1, shot = -1;
	for (int i = 0; i < n; ++i) {
		if (p[i] == M_CLIP) at = i;
		if (p[i] == M_SHOT) shot = i; /* (Take Screenshot, Save Clip, Achievements: the owner, Dec 7, 2026) */
	}
	bool want = clip_available() && cfg->clipSeconds > 0;
	if (want && at < 0 && shot >= 0 && n < PAGE_ITEMS) {
		memmove(p + shot + 2, p + shot + 1, sizeof(int) * (size_t) (n - shot - 1));
		p[shot + 1] = M_CLIP;
		++pageLen[PG_GAME];
	} else if (!want && at >= 0) {
		memmove(p + at, p + at + 1, sizeof(int) * (size_t) (n - at - 1));
		--pageLen[PG_GAME];
	}
}

/* Menu haptics (#109): what's selected in the pause menu, told once a frame
 * while it's open (haptics_menu): the card's buttons, a key of the note's
 * or the color's keyboard, a patch, a cheat, an achievement, a row, or the
 * Game page's item and slot. */
void menu_haptics(void) {
	if (card.open) {
		haptics_menu(HP_CARD, 0, 0);
	} else if (achOpen) {
		int part, row, col;
		ra_page_where(&part, &row, &col);
		haptics_menu(HP(HP_ACHIEVEMENTS, part) | HP_ROLL, row, col); /* (each set's selection is kept) */
	} else if (noteOpen) {
		haptics_menu(HP_NOTE, noteRow, noteCol);
	} else if (patchesOpen) {
		haptics_menu(HP(HP_PATCHES, patchMoving), patchSel, 0);
	} else if (hexOpen) {
		haptics_menu(HP_KEYPAD, hexRow, hexCol);
	} else if (pickWhich >= 0) {
		haptics_menu(HP(HP_COLOR, pickWhich), pickPreset, 0); /* (a preset; the color itself slides) */
	} else if (ovlOpen) {
		haptics_menu(HP_OVERLAYS, ovlSel, 0);
	} else if (cheatsOpen) {
		haptics_menu(HP_CHEATS, cheatSel, 0);
	} else if (page_is_rows(curPage)) {
		haptics_menu(HP(HP_PAUSE, curPage), rowSel, rowSel == 0 && scopeAll);
	} else {
		haptics_menu(HP(HP_PAUSE, curPage), menuSel, stateSlot);
	}
}

/* A touch in the pause menu, on the touchscreen: the card, the
 * achievements, the note's keys, the patches, the hex keys, the colour
 * picker, the overlays, the cheats, the tabs, then the page. True when
 * the session ends (*exitTo set). */
bool menu_touch(Pointer p, enum GameExit* exitTo) {
	bool done = false;
	if (card.open) {
		if (p.kind == 2) card_tap(p.screen, p.x, p.y);
		ignorePointerUp = false;
		return done;
	}
	if (achOpen) {
		SDL_Point q = { p.x, p.y };
		if (p.kind == 1) {
			SDL_Rect bk = ach_box(p.screen, 0);
			if (SDL_PointInRect(&q, &bk)) {
				close_ach(); /* Back */
				ignorePointerUp = true;
				return done;
			}
			char labels[3][48];
			bool tabs = ra_page_tabs(labels) >= 0;
			for (int t = 1; t <= 3 && tabs; ++t) {
				SDL_Rect k = ach_box(p.screen, t);
				if (SDL_PointInRect(&q, &k)) ra_page_filter(t - 1), tabs = false, ignorePointerUp = true;
			}
			if (!tabs) return done;
			achPressed = true;
		}
		if (!achPressed) return done;
		if (p.kind == 2) achPressed = false, ignorePointerUp = false;
		int r = ra_page_touch(p.screen, ach_area(p.screen), p.kind, p.x, p.y, nScreens > 1);
		if (r == RA_PAGE_CLOSE) close_ach();
		if (r == RA_PAGE_INTEGRATIONS) {
			*exitTo = GAME_TO_INTEGRATIONS;
			done = true;
		}
		return done;
	}
	if (noteOpen && noteAndroid) return done; /* (Android's text box has the note) */
	if (noteOpen) {
		int r, c;
		if (p.kind == 1) {
			ignorePointerUp = false;
			notePressKey = -1;
			if (tab_at(p.screen, p.x, p.y, 2) == 0) {
				note_done(false); /* Skip */
				ignorePointerUp = true;
				return done;
			}
			if (note_key_at(p.screen, p.x, p.y, &r, &c)) notePressKey = r * 16 + c, noteRow = r, noteCol = c;
		} else if (p.kind == 2) {
			if (!ignorePointerUp && note_key_at(p.screen, p.x, p.y, &r, &c) && r * 16 + c == notePressKey) note_press(r, c);
			notePressKey = -1;
			ignorePointerUp = false;
		}
		return done;
	}
	if (patchesOpen) {
		float px = ui_px(p.screen);
		if (p.kind == 1) {
			if (tab_at(p.screen, p.x, p.y, 2) == 0) {
				patchesOpen = false; /* Back */
				ignorePointerUp = true;
				return done;
			}
			patchPressRow = patch_row_at(p.screen, p.x, p.y);
			patchPressY = p.y;
			patchPressScroll = patchScroll;
			patchDragging = false;
			ignorePointerUp = false;
		} else if (p.kind == 3 && patchPressRow != -2) {
			if (abs(p.y - patchPressY) > px * 4) patchDragging = true;
			if (patchDragging) {
				CheatGeom g = cheat_geom(p.screen);
				patchScroll = SDL_clamp(patchPressScroll - (p.y - patchPressY), 0, patch_max_scroll(&g));
			}
		} else if (p.kind == 2) {
			int row = patch_row_at(p.screen, p.x, p.y);
			if (!ignorePointerUp && !patchDragging && row >= 0 && row == patchPressRow && patchMoving) {
				/* moving one: where it goes (another that's on), else put it down */
				int to = patchRows[row].kind == PR_PATCH ? patchRows[row].order : -1;
				int from = patchRows[patchSel].order;
				if (to >= 0 && to != from) {
					for (int k = 0; k < abs(to - from); ++k) patch_shift(to > from ? 1 : -1);
				} else {
					patch_pick_up();
				}
			} else if (!ignorePointerUp && !patchDragging && row >= 0 && row == patchPressRow &&
			           !patch_row_text_only(patchRows[row].kind)) {
				if (row != patchSel) patchArmed = -1, patchNote[0] = 0;
				patchSel = row;
				if (patch_on_number(p.screen, row, p.x)) {
					patch_pick_up(); /* (its number: picked up to move) */
				} else if (patch_choose(row, false)) {
					*exitTo = GAME_RELOAD;
					done = true;
				}
			}
			patchPressRow = -2;
			patchDragging = false;
			ignorePointerUp = false;
		}
		return done;
	}
	if (hexOpen) {
		int r, c;
		if (p.kind == 1) {
			ignorePointerUp = false;
			hexPress = -1;
			if (tab_at(p.screen, p.x, p.y, 2) == 0) {
				hexOpen = false; /* Back */
				ignorePointerUp = true;
				return done;
			}
			if (hex_key_at(p.screen, p.x, p.y, &r, &c)) hexPress = r * 16 + c, hexRow = r, hexCol = c;
		} else if (p.kind == 2) {
			if (!ignorePointerUp && hex_key_at(p.screen, p.x, p.y, &r, &c) && r * 16 + c == hexPress) hex_press(r, c);
			hexPress = -1;
			ignorePointerUp = false;
		}
		return done;
	}
	if (pickWhich >= 0) {
		PickGeom pg = pick_geom(p.screen);
		if (p.kind == 1) {
			ignorePointerUp = false;
			if (in_rect(pg.sq, p.x, p.y)) pickDrag = 1;
			else if (in_rect((SDL_Rect) { pg.hue.x - pg.hue.w / 2, pg.hue.y, pg.hue.w * 2, pg.hue.h }, p.x, p.y)) pickDrag = 2;
			else {
				for (int i = 0; i < 8; ++i)
					if (in_rect(pg.presets[i], p.x, p.y)) rgb_hsv(pickPresets[pickWhich][i], &pickH, &pickS, &pickV), pickPreset = i;
				if (in_rect(pg.hex, p.x, p.y)) hex_open();
				else if (in_rect(pg.cancel, p.x, p.y)) pick_close(false);
				else if (in_rect(pg.ok, p.x, p.y)) pick_close(true);
				ignorePointerUp = true;
			}
			pick_touch(p.screen, p.x, p.y);
		} else if (p.kind == 3) {
			pick_touch(p.screen, p.x, p.y);
		} else if (p.kind == 2) {
			pick_touch(p.screen, p.x, p.y);
			pickDrag = 0;
			ignorePointerUp = false;
		}
		return done;
	}
	if (ovlOpen) {
		if (p.kind == 1) {
			ignorePointerUp = false;
			ovlPress = -1;
			if (tab_at(p.screen, p.x, p.y, 2) == 0) {
				ovlOpen = false; /* Back */
				ignorePointerUp = true;
				return done;
			}
			int rows[8], n = ovl_rows(rows);
			for (int i = 0; i < n; ++i)
				if (in_rect(ovl_row_rect(p.screen, i), p.x, p.y)) ovlPress = i, ovlSel = i;
		} else if (p.kind == 2) {
			int rows[8], n = ovl_rows(rows);
			for (int i = 0; i < n; ++i)
				if (!ignorePointerUp && i == ovlPress && in_rect(ovl_row_rect(p.screen, i), p.x, p.y)) ovl_activate(i, 1);
			ovlPress = -1;
			ignorePointerUp = false;
		}
		return done;
	}
	if (cheatsOpen) {
		float px = ui_px(p.screen);
		if (p.kind == 1) {
			if (tab_at(p.screen, p.x, p.y, 2) == 0) {
				cheatsOpen = false; /* Back */
				ignorePointerUp = true;
				return done;
			}
			cheatPressRow = cheat_row_at(p.screen, p.x, p.y);
			cheatPressY = p.y;
			cheatPressScroll = cheatScroll;
			cheatDragging = false;
			ignorePointerUp = false;
		} else if (p.kind == 3 && cheatPressRow != -2) {
			if (abs(p.y - cheatPressY) > px * 4) cheatDragging = true;
			if (cheatDragging) {
				CheatGeom g = cheat_geom(p.screen);
				cheatScroll = SDL_clamp(cheatPressScroll - (p.y - cheatPressY), 0, cheat_max_scroll(&g));
			}
		} else if (p.kind == 2) {
			int row = cheat_row_at(p.screen, p.x, p.y);
			if (!ignorePointerUp && !cheatDragging && row >= 0 && row == cheatPressRow && cheatRows[row] >= 0) {
				cheatSel = row;
				toggle_cheat(row);
			}
			cheatPressRow = -2;
			cheatDragging = false;
			ignorePointerUp = false;
		}
		return done;
	}
	if (p.kind == 1) {
		int t = tab_at(p.screen, p.x, p.y, n_tabs());
		if (t >= 0) {
			if (tab_page(t) != curPage) set_page(tab_page(t));
			ignorePointerUp = true;
			return done;
		}
	}
	if (page_is_rows(curPage)) {
		rows_touch(&p);
		return done;
	}
	if (game_page_touch(&p, exitTo)) done = true;
	return done;
}

/* The pad in the pause menu: the card, the achievements, the note's
 * keys, the patches, the hex keys, the colour picker, the overlays, the
 * cheats, then the pages (comboOpened: START just opened it). True when
 * the loop ends now (*exitTo set); *done when it ends after this frame. */
bool menu_pad(bool comboOpened, bool wasMenu, bool back, SDL_AudioDeviceID audio, enum GameExit* exitTo, bool* done) {
	/* B, or the device's Back (HOME's release, which the loop passes in while
	 * the menu is open, #124): a step back on whatever is open, the menu
	 * itself closing from its pages */
	bool bk = btn_pressed(B_B) || back;
	if (menuOpen && card.open) {
		if (bk) card_act(CARD_CANCEL);
		else if (btn_pressed(B_A) || btn_pressed(B_START)) card_act(CARD_SAVE);
#ifdef __ANDROID__
		else if (btn_pressed(B_Y)) card_act(CARD_SHARE);
#endif
	} else if (menuOpen && achOpen) {
		/* the achievements page (#84): the D-pad repeating while held, as the Game page's */
		static int held[4];
		static const int dirs[4] = { B_UP, B_DOWN, B_LEFT, B_RIGHT }, keys[4] = { RA_KEY_UP, RA_KEY_DOWN, RA_KEY_LEFT, RA_KEY_RIGHT };
		int r = RA_PAGE_USED;
		bool two = nScreens > 1;
		for (int k = 0; k < 4; ++k) {
			held[k] = btnNow[dirs[k]] ? held[k] + 1 : 0;
			if (held[k] == 1 || (held[k] > 20 && held[k] % 4 == 0)) r = ra_page_key(keys[k], two);
		}
		static const int btns[7] = { B_L, B_R, B_L2, B_R2, B_Y, B_A, B_B },
		                 bkeys[7] = { RA_KEY_L1, RA_KEY_R1, RA_KEY_L2, RA_KEY_R2, RA_KEY_Y, RA_KEY_A, RA_KEY_B };
		for (int k = 0; k < 7 && r == RA_PAGE_USED; ++k)
			if (btn_pressed(btns[k])) r = ra_page_key(bkeys[k], two);
		if (back && r == RA_PAGE_USED) r = ra_page_key(RA_KEY_B, two); /* (the device's Back: as B) */
		if (r == RA_PAGE_CLOSE) close_ach();
		if (btn_pressed(B_START)) close_ach(), menuOpen = false;
		if (r == RA_PAGE_INTEGRATIONS) {
			*exitTo = GAME_TO_INTEGRATIONS;
			return true;
		}
	} else if (menuOpen && noteOpen && noteAndroid) {
		/* (Android's text box has the note: nothing here till it answers) */
	} else if (menuOpen && noteOpen) {
		/* D-pad (repeating while held) and A on the keys; B deletes (or,
		 * with nothing typed, skips), X a space, SELECT Shift, START done */
		static int held[4];
		const int dirs[4] = { B_UP, B_DOWN, B_LEFT, B_RIGHT };
		for (int k = 0; k < 4; ++k) {
			held[k] = btnNow[dirs[k]] ? held[k] + 1 : 0;
			if (held[k] == 1 || (held[k] > 20 && held[k] % 4 == 0))
				note_move(ui_touch_screen(), k == 0 ? -1 : k == 1 ? 1 : 0, k == 2 ? -1 : k == 3 ? 1 : 0);
		}
		if (btn_pressed(B_A)) note_press(noteRow, noteCol);
		else if (bk) {
			if (noteLen) noteText[--noteLen] = 0;
			else note_done(false);
		} else if (btn_pressed(B_X)) note_type(" ");
		else if (btn_pressed(B_SELECT)) noteShift = !noteShift;
		else if (btn_pressed(B_START)) note_done(true);
	} else if (menuOpen && patchesOpen) {
		static int pheld[2];
		for (int k = 0; k < 2; ++k) {
			int b = k ? B_DOWN : B_UP;
			pheld[k] = btnNow[b] ? pheld[k] + 1 : 0;
			if (pheld[k] == 1 || (pheld[k] > 20 && pheld[k] % 4 == 0)) patch_move(k ? 1 : -1);
		}
		CheatGeom g = cheat_geom(ui_touch_screen());
		int page = SDL_max(1, g.listH / (g.rowH + g.gap) - 1);
		if (!patchMoving && btn_pressed(B_L)) for (int k = 0; k < page; ++k) patch_move(-1);
		if (!patchMoving && btn_pressed(B_R)) for (int k = 0; k < page; ++k) patch_move(1);
		bool later = patchArmed >= 0 && btn_pressed(B_Y);
		if (btn_pressed(B_X)) patch_pick_up(); /* (pick a patch that's on up to move it, or put it down) */
		else if ((btn_pressed(B_A) || later) && patch_choose(patchSel, later)) {
			*exitTo = GAME_RELOAD;
			*done = true;
		}
		if (bk) {
			if (patchMoving) patch_pick_up();
			else if (patchArmed >= 0) patchArmed = -1, patchNote[0] = 0;
			else patchesOpen = false;
		}
		if (btn_pressed(B_START)) patchMoving = false, patchesOpen = false, menuOpen = false;
	} else if (menuOpen && hexOpen) {
		/* D-pad (repeating) and A on the keys; B deletes (or, with nothing typed, goes back), START Done */
		static int held[4];
		const int dirs[4] = { B_UP, B_DOWN, B_LEFT, B_RIGHT };
		for (int k = 0; k < 4; ++k) {
			held[k] = btnNow[dirs[k]] ? held[k] + 1 : 0;
			if (held[k] == 1 || (held[k] > 20 && held[k] % 4 == 0)) hex_move(k == 0 ? -1 : k == 1 ? 1 : 0, k == 2 ? -1 : k == 3 ? 1 : 0);
		}
		if (btn_pressed(B_A)) hex_press(hexRow, hexCol);
		else if (bk) {
			if (hexLen) hexText[--hexLen] = 0;
			else hexOpen = false;
		} else if (btn_pressed(B_START)) hex_done();
	} else if (menuOpen && pickWhich >= 0) {
		/* D-pad: saturation (across) and brightness (up / down); L1 / R1 the
		 * hue; held, a step at a time, then faster. X the next preset, Y
		 * the hex keypad, A OK, B Cancel, START OK and back to the game. */
		static int held[6];
		const int keys[6] = { B_LEFT, B_RIGHT, B_UP, B_DOWN, B_L, B_R };
		for (int k = 0; k < 6; ++k) {
			held[k] = btnNow[keys[k]] ? held[k] + 1 : 0;
			if (held[k] != 1 && held[k] <= 15) continue;
			float step = held[k] == 1 ? 0.01f : held[k] > 60 ? 0.03f : 0.01f;
			if (k == 0) pickS = SDL_max(0.0f, pickS - step);
			if (k == 1) pickS = SDL_min(1.0f, pickS + step);
			if (k == 2) pickV = SDL_min(1.0f, pickV + step);
			if (k == 3) pickV = SDL_max(0.0f, pickV - step);
			if (k >= 4) pickH = fmodf(pickH + (k == 4 ? -1 : 1) * step * 200 + 360, 360);
		}
		if (btn_pressed(B_X)) pickPreset = (pickPreset + 1) % 8, rgb_hsv(pickPresets[pickWhich][pickPreset], &pickH, &pickS, &pickV);
		else if (btn_pressed(B_Y)) hex_open();
		else if (btn_pressed(B_A)) pick_close(true);
		else if (bk) pick_close(false);
		else if (btn_pressed(B_START)) pick_close(true), ovl_close_all(), menuOpen = false;
	} else if (menuOpen && ovlOpen) {
		int rows[8], n = ovl_rows(rows);
		if (btn_pressed(B_DOWN)) ovlSel = SDL_min(n - 1, ovlSel + 1);
		if (btn_pressed(B_UP)) ovlSel = SDL_max(0, ovlSel - 1);
		bool cycles = rows[ovlSel] == OR_MODE || rows[ovlSel] == OR_SCREENS || rows[ovlSel] == OR_LOGO;
		if (cycles && btn_pressed(B_LEFT)) ovl_activate(ovlSel, -1);
		else if (cycles && btn_pressed(B_RIGHT)) ovl_activate(ovlSel, 1);
		else if (btn_pressed(B_A)) ovl_activate(ovlSel, 1);
		else if (bk) ovlOpen = false;
		else if (btn_pressed(B_START)) ovl_close_all(), menuOpen = false;
	} else if (menuOpen && cheatsOpen) {
		/* D-pad repeats while held */
		static int held[2];
		for (int k = 0; k < 2; ++k) {
			int b = k ? B_DOWN : B_UP;
			held[k] = btnNow[b] ? held[k] + 1 : 0;
			if (held[k] == 1 || (held[k] > 20 && held[k] % 4 == 0)) cheat_move(k ? 1 : -1);
		}
		CheatGeom g = cheat_geom(ui_touch_screen());
		int page = SDL_max(1, g.listH / (g.rowH + g.gap) - 1);
		if (btn_pressed(B_L)) for (int k = 0; k < page; ++k) cheat_move(-1);
		if (btn_pressed(B_R)) for (int k = 0; k < page; ++k) cheat_move(1);
		if (btn_pressed(B_A)) toggle_cheat(cheatSel);
		if (bk) cheatsOpen = false;
		if (btn_pressed(B_START)) cheatsOpen = false, menuOpen = false;
	} else if (menuOpen) {
		if (!comboOpened) { /* (START just opened it: not also a close) */
			/* L1 / R1 the tabs, round from the last to the first (#123) */
			int nt = n_tabs();
			if (btn_pressed(B_L)) set_page(tab_page((page_tab(curPage) + nt - 1) % nt));
			if (btn_pressed(B_R)) set_page(tab_page((page_tab(curPage) + 1) % nt));
			if (page_is_rows(curPage)) {
				/* L2 / R2 where a change goes: L2 This game, R2 All games (#123;
				 * only here, in play they're the game's) */
				bool was = scopeAll;
				if (curPage != PG_THISGAME && btn_pressed(B_L2)) scopeAll = false;
				if (curPage != PG_THISGAME && btn_pressed(B_R2)) scopeAll = true;
				if (scopeAll != was) {
					menuNote[0] = 0;
					fprintf(stderr, "menu: changes for %s\n", scopeAll ? "all games" : "this game");
				}
				rows_input();
				if (bk || btn_pressed(B_START)) menuOpen = false;
			} else {
			if (btn_pressed(B_DOWN)) game_page_move(0, 1);
			if (btn_pressed(B_UP)) game_page_move(0, -1);
			if (menuItems[menuSel] == M_SLOT && (btn_pressed(B_LEFT) || btn_pressed(B_RIGHT))) slot_step(btn_pressed(B_LEFT) ? -1 : 1);
			else if (armedItem == M_DISC && disc_choice() && (btn_pressed(B_LEFT) || btn_pressed(B_RIGHT))) discPick = disc_step(discPick, btn_pressed(B_LEFT) ? -1 : 1);
			else if (btn_pressed(B_LEFT) || btn_pressed(B_RIGHT)) game_page_move(btn_pressed(B_LEFT) ? -1 : 1, 0);
			if (bk || btn_pressed(B_START)) menuOpen = false;
			else if (btn_pressed(B_A) && activate(menuItems[menuSel], exitTo)) return true;
			}
		}
		if (menuOpen && !wasMenu && audio) {
			SDL_PauseAudioDevice(audio, 1);
			SDL_ClearQueuedAudio(audio);
		}
	}
	return false;
}

