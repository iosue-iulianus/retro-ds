#include "folderpick.h"
#include "haptics.h"
#include "i18n.h"
#include "page.h"
#include "scroll.h"
#include "system.h"

#include "ui.h"

#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <unistd.h>

/* Settings' design (#157, page.h): the glass page over the game list, the folders as
 * Settings' rows, Back at the bottom left and Use this folder lit at the right */
#define C_GOLD ui_accent_color(AC_HI)

#define MAX_DIRS 2048
#define MAX_STORAGES 8
#define INTERNAL "/storage/emulated/0"
enum { BTN_CANCEL, BTN_AUTO, BTN_USE, N_BTNS };

typedef struct {
	const FolderAsk* ask;
	char path[1024];          /* the folder shown ("": the storages) */
	char* names[MAX_DIRS];
	int n;                    /* folders in it (or storages) */
	char storage[MAX_STORAGES][256]; /* the storages' own folders, at the storages */
	bool up;                  /* the first row goes up a folder */
	/* the count of what it holds, a little each frame (count_some, #260) */
	int counted;              /* the files of the kind asked, so far */
	struct { char* path; int depth; }* todo; /* the folders to read: it, then the ones in it */
	int nTodo, capTodo, at;   /* (at: the one being read) */
	DIR* reading;
	int looked, turns;        /* files and folders looked at, and the frames it took (the log) */
	int sel;                  /* a list row, or -1: the buttons */
	int btn;                  /* the button picked when sel is -1 */
	Scroll scroll;
	int press;                /* the row a finger came down on (-1: none), opened when it's let go there */
	char note[200];
} View_;

static int rows(const View_* v) {
	return v->n + (v->up ? 1 : 0);
}

static int cmp_names(const void* a, const void* b) {
	return strcasecmp(*(char* const*) a, *(char* const*) b);
}

static bool is_dir(const char* p) {
	struct stat st;
	return stat(p, &st) == 0 && S_ISDIR(st.st_mode);
}

static void clear(View_* v) {
	for (int i = 0; i < v->n; ++i) free(v->names[i]);
	v->n = 0;
}

/* a folder's entry that's a folder: as its listing says, asked only when that doesn't (a link; some drives) */
static bool entry_is_dir(const struct dirent* e, const char* full) {
#ifdef DT_DIR
	if (e->d_type == DT_DIR) return true;
	if (e->d_type != DT_UNKNOWN && e->d_type != DT_LNK) return false;
#endif
	return is_dir(full);
}

static void count_stop(View_* v) {
	if (v->reading) closedir(v->reading);
	v->reading = NULL;
	for (int i = 0; i < v->nTodo; ++i) free(v->todo[i].path);
	free(v->todo);
	v->todo = NULL;
	v->nTodo = v->capTodo = v->at = 0;
}
static void count_folder(View_* v, const char* path, int depth) {
	if (v->nTodo == v->capTodo) {
		int cap = v->capTodo ? v->capTodo * 2 : 32;
		void* t = realloc(v->todo, sizeof(*v->todo) * (size_t) cap);
		if (!t) return;
		v->todo = t, v->capTodo = cap;
	}
	v->todo[v->nTodo].path = strdup(path);
	v->todo[v->nTodo++].depth = depth;
}
/* the folder just opened: its count from nothing */
static void count_start(View_* v) {
	count_stop(v);
	v->counted = v->looked = v->turns = 0;
	if (v->ask->count != FC_NONE) count_folder(v, v->path, 0);
}
static bool counting(const View_* v) {
	return v->at < v->nTodo;
}

/* where the rows go: under the folder's path, down to the note over the buttons */
static void rows_area(int scr, int* top, int* bottom) {
	SDL_Rect p = page_panel(scr);
	int px = (int) ui_px(scr);
	*top = p.y + page_head_h(scr) + px * 14;
	*bottom = page_buttons(scr).back.y - px * 14;
}
/* the rows that fit */
static int vis(void) {
	int top, bottom, px = (int) ui_px(ui_touch_screen());
	rows_area(ui_touch_screen(), &top, &bottom);
	return SDL_max(1, (bottom - top) / (px * 18));
}
#define VIS vis()

/* the rows' places, where the list is scrolled to */
static ScrollRows places(View_* v) {
	int scr = ui_touch_screen(), top, bottom, step = (int) ui_px(scr) * 18, n = VIS;
	rows_area(scr, &top, &bottom);
	ScrollRows r = { scr, page_row_rect(scr, top, top + n * step, n, 0), step, rows(v), SDL_min(n, SDL_max(1, rows(v))) };
	scroll_rows(&v->scroll, &r);
	return r;
}
/* the chosen row in view: at once as a folder opens, else gliding */
static void keep_in_view(View_* v, bool glide) {
	ScrollRows r = places(v);
	scroll_row_show(&v->scroll, &r, v->sel);
	if (!glide) scroll_set(&v->scroll, scroll_target(&v->scroll));
}

/* the storages (Android): internal storage, then each SD card or drive in /storage
 * (not "emulated" and "self": internal storage's own names) */
static bool at_storages(const View_* v) {
	return v->ask->storages && !v->path[0];
}
static int storage_of(const char* path) {
	if (!strncmp(path, INTERNAL, strlen(INTERNAL)) && (!path[strlen(INTERNAL)] || path[strlen(INTERNAL)] == '/')) return 0;
	if (!strncmp(path, "/storage/", 9) && strncmp(path + 9, "emulated", 8) && strncmp(path + 9, "self", 4)) return 1;
	return -1;
}
/* a storage's top folder: going up from it shows the storages */
static bool storage_top(const View_* v) {
	if (!v->ask->storages) return false;
	if (!strcmp(v->path, INTERNAL)) return true;
	return !strncmp(v->path, "/storage/", 9) && !strchr(v->path + 9, '/') && storage_of(v->path) == 1;
}
static void load_storages(View_* v, const char* select) {
	clear(v);
	count_stop(v);
	v->path[0] = 0, v->up = false, v->counted = 0, v->sel = 0, v->press = -1;
	scroll_set(&v->scroll, 0);
	snprintf(v->storage[0], sizeof(v->storage[0]), "%s", INTERNAL);
	v->names[v->n++] = strdup(tr("Internal storage"));
	DIR* d = opendir("/storage");
	struct dirent* e;
	while (d && (e = readdir(d)) != NULL && v->n < MAX_STORAGES) {
		if (e->d_name[0] == '.' || !strcmp(e->d_name, "emulated") || !strcmp(e->d_name, "self")) continue;
		char full[300], name[300];
		snprintf(full, sizeof(full), "/storage/%s", e->d_name);
		if (!is_dir(full)) continue;
		snprintf(v->storage[v->n], sizeof(v->storage[v->n]), "%s", full);
		snprintf(name, sizeof(name), tr("SD card (%s)"), e->d_name);
		v->names[v->n++] = strdup(name);
	}
	if (d) closedir(d);
	for (int i = 0; select && i < v->n; ++i) {
		if (!strcmp(v->storage[i], select)) v->sel = i;
	}
}

/* a file the folder's count is about: a RetroArch state, or a game of the system asked
 * (a disc's .bin tracks aside: its .cue counts) */
static bool counted(FolderCount c, const char* name, const char* full) {
	size_t l = strlen(name);
	const char* ext = strrchr(name, '.');
	if (c == FC_STATES) return strstr(name, ".state") && (l < 4 || strcasecmp(name + l - 4, ".png"));
	if (c == FC_XBOX) return ext && (!strcasecmp(ext, ".xiso") || !strcasecmp(ext, ".iso"));
	if (c != FC_SNES && c != FC_PSX && c != FC_DC) return false;
	if (ext && !strcasecmp(ext, ".bin")) return false;
	const System* s = system_for_path(full); /* (the whole path: a .chd is the PlayStation's or the Dreamcast's by what's in it) */
	if (!s) return false;
	return s->id == (c == FC_SNES ? SYS_SNES : c == FC_PSX ? SYS_PSX : SYS_DC);
}

/* how many folders deep the count goes, as deep as what reads that folder does: the game list's
 * scan (library.c's scan_dir), RetroDX's games (retrodx.c's); RetroArch's states are read from
 * the folder itself */
static int count_depth(FolderCount c) {
	return c == FC_STATES ? 0 : c == FC_XBOX ? 2 : 3;
}

/* A little more of the count: a few milliseconds of it a frame, so a folder of thousands of
 * files, or one on a slow card, never holds the page up (#260) */
#define COUNT_MS 4
#define COUNT_ENTRIES 500
static void count_some(View_* v) {
	if (!counting(v)) return;
	FolderCount c = v->ask->count;
	const char* sync = getenv("RETRODS_SYNC"); /* (tests: the same frames every time, by entries alone) */
	bool timed = !(sync && atoi(sync));
	Uint32 t0 = SDL_GetTicks();
	++v->turns;
	for (int i = 0; i < COUNT_ENTRIES && counting(v) && !(timed && SDL_GetTicks() - t0 >= COUNT_MS); ++i) {
		const char* path = v->todo[v->at].path;
		int depth = v->todo[v->at].depth;
		if (!v->reading) v->reading = opendir(path);
		struct dirent* e = v->reading ? readdir(v->reading) : NULL;
		if (!e) {
			if (v->reading) closedir(v->reading);
			v->reading = NULL;
			++v->at;
			continue;
		}
		if (e->d_name[0] == '.') continue;
		++v->looked;
		char full[2048];
		snprintf(full, sizeof(full), "%s/%s", strcmp(path, "/") ? path : "", e->d_name);
		if (!entry_is_dir(e, full)) {
			v->counted += counted(c, e->d_name, full);
		} else if (depth < count_depth(c) && (c == FC_XBOX || (strcasecmp(e->d_name, "images") && strcasecmp(e->d_name, "videos") && strcasecmp(e->d_name, "manuals")))) {
			count_folder(v, full, depth + 1); /* (path isn't read after this: the list may have moved) */
		}
	}
	if (!counting(v)) fprintf(stderr, "folder picker: %d counted in %s, %d files and folders looked at in %d frames\n", v->counted, v->path, v->looked, v->turns);
}

/* the folders in path; the row of the folder named
 * select picked, if given */
static void load(View_* v, const char* path, const char* select) {
	clear(v);
	snprintf(v->path, sizeof(v->path), "%s", path);
	v->up = strcmp(path, "/") != 0;
	v->sel = 0, v->press = -1;
	scroll_set(&v->scroll, 0);
	count_start(v);
	DIR* d = opendir(path);
	if (!d) {
		snprintf(v->note, sizeof(v->note), "%s", tr("This folder can't be opened"));
		return;
	}
	struct dirent* e;
	char full[2048];
	while ((e = readdir(d)) != NULL) {
		if (e->d_name[0] == '.') continue; /* (., .. and hidden folders) */
		snprintf(full, sizeof(full), "%s/%s", strcmp(path, "/") ? path : "", e->d_name);
		if (v->n < MAX_DIRS && entry_is_dir(e, full)) v->names[v->n++] = strdup(e->d_name);
	}
	closedir(d);
	qsort(v->names, (size_t) v->n, sizeof(v->names[0]), cmp_names);
	if (!rows(v)) v->sel = -1; /* (nothing to pick: the buttons) */
	for (int i = 0; select && i < v->n; ++i) {
		if (!strcmp(v->names[i], select)) v->sel = i + (v->up ? 1 : 0);
	}
	keep_in_view(v, false);
}

static void go_up(View_* v) {
	v->note[0] = 0;
	if (storage_top(v)) {
		char was[1024];
		snprintf(was, sizeof(was), "%s", v->path);
		load_storages(v, was);
		return;
	}
	char parent[1024], child[256] = "";
	snprintf(parent, sizeof(parent), "%s", v->path);
	char* slash = strrchr(parent, '/');
	if (!slash) return;
	snprintf(child, sizeof(child), "%s", slash + 1);
	if (slash == parent) slash[1] = 0; /* ("/") */
	else *slash = 0;
	load(v, parent, child);
}

static void open_row(View_* v, int row) {
	v->note[0] = 0;
	if (at_storages(v)) {
		load(v, v->storage[row], NULL);
		return;
	}
	if (v->up && row == 0) {
		go_up(v);
		return;
	}
	char next[1024];
	snprintf(next, sizeof(next), "%s/%s", strcmp(v->path, "/") ? v->path : "", v->names[row - (v->up ? 1 : 0)]);
	load(v, next, NULL);
}

/* ---------------------------------------------------------------- the screen */

static SDL_Rect btn_rect(int scr, int b) {
	PageButtons pb = page_buttons(scr);
	if (b == BTN_CANCEL) return pb.back;
	if (b == BTN_USE) return pb.next;
	return pb.middle; /* (Automatic, when there) */
}

/* the folder shown as players know it: Android's storages by name */
static void shown_path(const View_* v, char* out, size_t n) {
	if (at_storages(v)) {
		snprintf(out, n, "%s", tr("Storage"));
	} else if (v->ask->storages && storage_of(v->path) == 0) {
		snprintf(out, n, "%s%s", tr("Internal storage"), v->path + strlen(INTERNAL));
	} else if (v->ask->storages && storage_of(v->path) == 1) {
		const char* rest = strchr(v->path + 9, '/');
		char card[64];
		snprintf(card, sizeof(card), "%.*s", (int) (rest ? rest - (v->path + 9) : (long) strlen(v->path + 9)), v->path + 9);
		snprintf(out, n, tr("SD card (%s)"), card);
		size_t l = strlen(out);
		snprintf(out + l, n - l, "%s", rest ? rest : "");
	} else {
		snprintf(out, n, "%s", v->path);
	}
}

/* the line over the buttons: what was refused, or what the folder and the ones in it hold. Until
 * it's all counted, "12+ PlayStation games here", and nothing while none is found: never "No games"
 * before that's known */
static void foot_text(const View_* v, char* out, size_t n) {
	int c = v->counted;
	if (at_storages(v)) {
		snprintf(out, n, "%s", tr("Choose where to look."));
		return;
	}
	if (!c && counting(v)) {
		out[0] = 0;
		return;
	}
	switch (v->ask->count) {
	case FC_STATES: snprintf(out, n, c ? trn("%d RetroArch state here", "%d RetroArch states here", c) : tr("No RetroArch states here"), c); break;
	case FC_SNES: snprintf(out, n, c ? trn("%d Super Nintendo game here", "%d Super Nintendo games here", c) : tr("No Super Nintendo games here"), c); break;
	case FC_PSX: snprintf(out, n, c ? trn("%d PlayStation game here", "%d PlayStation games here", c) : tr("No PlayStation games here"), c); break;
	case FC_DC: snprintf(out, n, c ? trn("%d Dreamcast game here", "%d Dreamcast games here", c) : tr("No Dreamcast games here"), c); break;
	case FC_XBOX: snprintf(out, n, c ? trn("%d Xbox game here", "%d Xbox games here", c) : tr("No Xbox games here"), c); break;
	default: out[0] = 0;
	}
	char num[16];
	snprintf(num, sizeof(num), "%d", c);
	char* at = counting(v) ? strstr(out, num) : NULL;
	size_t l = strlen(out);
	if (at && l + 2 <= n) {
		at += strlen(num);
		memmove(at + 1, at, strlen(at) + 1);
		*at = '+';
	}
}

static void draw(int scr, View_* v) {
	int px = (int) ui_px(scr);
	page_begin(scr, v->ask->title, 100 /* (GAME_ICON_SYSTEM) */);
	SDL_Rect p = page_panel(scr);
	/* the folder shown, its start left out (…/) when it's too long */
	char whole[1100];
	shown_path(v, whole, sizeof(whole));
	int maxW = p.w - px * 20;
	const char* path = whole;
	while (ui_font_width(TF_BOLD, px * 9 / 2, path) > maxW && strchr(path + 1, '/')) path = strchr(path + 1, '/');
	char shown[1100];
	snprintf(shown, sizeof(shown), "%s%s", path != whole ? "\xe2\x80\xa6" : "", path);
	ui_font_text(scr, TF_BOLD, p.x + px * 10, p.y + page_head_h(scr) + px * 7, px * 9 / 2, shown, C_GOLD, -1);

	ScrollRows sr = places(v);
	scroll_rows_clip(&v->scroll, &sr, true);
	for (int i = 0; i < sr.n; ++i) {
		if (!scroll_row_seen(&v->scroll, &sr, i)) continue;
		SDL_Rect b = scroll_row(&v->scroll, &sr, i);
		bool on = i == v->sel;
		if (scroll_row_seen(&v->scroll, &sr, i + 1) && !on && v->sel != i + 1) page_row_line(scr, b);
		SDL_Rect clip = { b.x + screens[scr].rect.x, b.y + screens[scr].rect.y, b.w, b.h }; /* (ui_clip: the window's coordinates) */
		if (v->up && i == 0) {
			char up[300];
			if (storage_top(v)) {
				snprintf(up, sizeof(up), "%s", tr("Up to Storage"));
			} else {
				char shownUp[1100], * slash;
				shown_path(v, shownUp, sizeof(shownUp));
				slash = strrchr(shownUp, '/');
				if (slash) *slash = 0;
				slash = strrchr(shownUp, '/');
				snprintf(up, sizeof(up), tr("Up to %s"), slash ? slash + 1 : shownUp[0] ? shownUp : "/");
			}
			page_row(scr, b, up, NULL, (SDL_Color) { 0 }, on, 0);
		} else {
			if (on) ui_key(scr, b, px * 3, KEY_SEL);
			/* (a long name cut at its row's end, and with the row while that's cut too) */
			int listTop = screens[scr].rect.y + sr.first.y - px * 2, listEnd = listTop + sr.shown * sr.pitch + px * 2;
			clip.h = SDL_min(clip.y + clip.h, listEnd), clip.y = SDL_max(clip.y, listTop), clip.h = SDL_max(1, clip.h - clip.y);
			ui_clip(scr, &clip);
			ui_font_text(scr, TF_BOLD, b.x + px * 6, b.y + b.h / 2, px * 5, v->names[i - (v->up ? 1 : 0)], PAGE_TEXT, -1);
			ui_clip(scr, NULL);
			scroll_rows_clip(&v->scroll, &sr, true);
			ui_font_text(scr, TF_BOLD, b.x + b.w - px * 6, b.y + b.h / 2, px * 6, "›", on ? PAGE_TEXT : PAGE_DIM, 1);
		}
	}
	scroll_rows_clip(&v->scroll, &sr, false);
	if (!v->n) ui_font_text(scr, TF_BODY, p.x + p.w / 2, sr.first.y + (v->up ? sr.pitch : 0) + px * 8, px * 4, "No folders in this one", PAGE_DIM, 0);
	scroll_rows_bar(&v->scroll, &sr, p.x + p.w - px * 4, px * 2);

	char foot[220];
	if (v->note[0]) snprintf(foot, sizeof(foot), "%s", v->note);
	else foot_text(v, foot, sizeof(foot));
	if (foot[0]) ui_font_text(scr, TF_BODY, p.x + px * 10, page_buttons(scr).back.y - px * 7, px * 4, foot, v->note[0] ? C_GOLD : PAGE_DIM, -1);

	page_button(scr, btn_rect(scr, BTN_CANCEL), "Back", v->sel < 0 && v->btn == BTN_CANCEL, false, false);
	if (v->ask->autoLabel) page_button(scr, btn_rect(scr, BTN_AUTO), v->ask->autoLabel, v->sel < 0 && v->btn == BTN_AUTO, false, false);
	page_button(scr, btn_rect(scr, BTN_USE), "Use this folder", v->sel < 0 && v->btn == BTN_USE, true, at_storages(v));
}

static bool all_released(void) {
	for (int b = 0; b < B_COUNT; ++b) {
		if (btnNow[b]) return false;
	}
	return true;
}

FolderPick folder_pick(const FolderAsk* ask, char* out, size_t n) {
	View_* v = calloc(1, sizeof(View_));
	if (!v) return FOLDER_CANCEL;
	/* (RETRODS_TEST_FOLDER_COUNT, the tests: another system's folder; the desktop's picker is only for RetroArch's states) */
	FolderAsk asked = *ask;
	const char* kind = getenv("RETRODS_TEST_FOLDER_COUNT");
	if (kind) asked.count = !strcmp(kind, "snes") ? FC_SNES : !strcmp(kind, "psx") ? FC_PSX : !strcmp(kind, "dc") ? FC_DC : !strcmp(kind, "xbox") ? FC_XBOX : ask->count;
	ask = &asked;
	v->ask = ask;
	v->scroll.name = "the folders", v->press = -1;
	v->btn = BTN_USE;
	/* the nearest folder of start that's there, else home (on Android, internal storage) */
	char at[1024];
	snprintf(at, sizeof(at), "%s", ask->start && ask->start[0] == '/' ? ask->start : "");
	while (at[0] && !is_dir(at)) {
		char* slash = strrchr(at, '/');
		if (!slash || slash == at) snprintf(at, sizeof(at), "/");
		else *slash = 0;
	}
	if (ask->storages && storage_of(at) < 0) snprintf(at, sizeof(at), "%s", INTERNAL);
	if (!at[0] || !strcmp(at, "/")) {
		const char* home = getenv("HOME");
		snprintf(at, sizeof(at), "%s", home && is_dir(home) ? home : "/");
	}
	size_t al = strlen(at);
	while (al > 1 && at[al - 1] == '/') at[--al] = 0;
	load(v, at, NULL);
	fprintf(stderr, "folder picker: %s, at %s\n", ask->title, at);

	FolderPick result = FOLDER_CANCEL;
	bool waitRelease = true, finished = false;
	Uint32 releasedAt = 0;
	int held[2] = { 0, 0 };

	while (!finished) {
		if (!ui_events()) break;
		ui_tick();
		ui_read_buttons();
		Uint32 now = SDL_GetTicks();
		int act = -2; /* -2 nothing; a list row to open; or -10 - a button */
		Pointer p;
		while (ui_next_pointer(&p)) {
			if (p.screen != ui_touch_screen()) continue;
			/* a tap on a row opens it, a drag scrolls the list */
			SDL_Point pt = { p.x, p.y };
			ScrollRows sr = places(v);
			if (p.kind == 1) {
				scroll_down(&v->scroll, p.y);
				v->press = scroll_row_hit(&v->scroll, &sr, p.x, p.y);
			} else if (p.kind == 3) {
				scroll_move(&v->scroll, p.y);
			} else if (p.kind == 2 && v->scroll.down) {
				if (scroll_up(&v->scroll, p.y)) continue;
				int hit = scroll_row_hit(&v->scroll, &sr, p.x, p.y);
				if (hit >= 0 && hit == v->press) v->sel = hit, act = v->sel;
				for (int b = 0; b < N_BTNS; ++b) {
					SDL_Rect br = btn_rect(p.screen, b);
					if ((b != BTN_AUTO || ask->autoLabel) && SDL_PointInRect(&pt, &br)) v->sel = -1, v->btn = b, act = -10 - b;
				}
			}
		}
		if (waitRelease) {
			if (!all_released()) releasedAt = 0;
			else if (!releasedAt) releasedAt = now;
			if (releasedAt && now - releasedAt > 150) waitRelease = false;
		}
		if (!waitRelease) {
			int nr = rows(v);
			for (int k = 0; k < 2; ++k) {
				held[k] = btnNow[k ? B_DOWN : B_UP] ? held[k] + 1 : 0;
				if (held[k] == 1 || (held[k] > 20 && held[k] % 3 == 0)) {
					if (k) v->sel = v->sel < 0 ? v->sel : v->sel + 1 >= nr ? -1 : v->sel + 1;
					else v->sel = v->sel < 0 ? nr - 1 : v->sel > 0 ? v->sel - 1 : v->sel;
					keep_in_view(v, true);
				}
			}
			/* L1 / R1: a screenful at a time */
			if (nr && (btn_pressed(B_L) || btn_pressed(B_R))) {
				int s = v->sel < 0 ? nr - 1 : v->sel;
				s += btn_pressed(B_R) ? VIS : -VIS;
				v->sel = s < 0 ? 0 : s >= nr ? nr - 1 : s;
				keep_in_view(v, true);
			}
			if (v->sel < 0 && (btn_pressed(B_LEFT) || btn_pressed(B_RIGHT))) {
				int d = btn_pressed(B_RIGHT) ? 1 : N_BTNS - 1;
				do v->btn = (v->btn + d) % N_BTNS;
				while (v->btn == BTN_AUTO && !ask->autoLabel);
			}
			if (btn_pressed(B_A)) act = v->sel >= 0 ? v->sel : -10 - v->btn;
			if (btn_pressed(B_B)) {
				if (v->up || storage_top(v)) go_up(v);
				else act = -10 - BTN_CANCEL;
			}
			if (btn_pressed(B_START)) act = -10 - BTN_USE;
		}
		if (act >= 0 && act < rows(v)) {
			open_row(v, act);
		} else if (act == -10 - BTN_CANCEL) {
			finished = true;
		} else if (act == -10 - BTN_AUTO) {
			result = FOLDER_AUTO, finished = true;
		} else if (act == -10 - BTN_USE && !at_storages(v)) {
			if (ask->needWrite && access(v->path, W_OK) != 0) {
				snprintf(v->note, sizeof(v->note), "%s", tr("RetroDS can't save in this folder: choose another"));
			} else {
				snprintf(out, n, "%s", v->path);
				result = FOLDER_CHOSEN, finished = true;
				fprintf(stderr, "folder picker: chose %s\n", v->path);
			}
		}

		count_some(v);
		haptics_menu(HP_FOLDER_PICKER, v->sel, v->sel < 0 ? v->btn : 0); /* (#109: a folder's row, or a button under them) */
		ui_clear();
		/* on the game list's screen; the other one keeps what it shows, the hint pill saying the controls */
		for (int s = 0; s < nScreens; ++s) {
			if (nScreens == 1 || s == ui_touch_screen()) draw(s, v);
			else page_other(s, PH_A, v->sel >= 0 ? N_("Open") : N_("Choose"), PH_B, v->up || storage_top(v) ? N_("Up") : N_("Back"), -1);
		}
		page_present();
		SDL_Delay(15);
	}
	clear(v);
	count_stop(v);
	free(v);
	/* the press that closed it shouldn't do anything in the game list */
	ui_read_buttons();
	ui_read_buttons();
	return result;
}
