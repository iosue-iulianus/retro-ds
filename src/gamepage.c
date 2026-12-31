#include "gamepage.h"
#include "discset.h"
#include "folders.h"
#include "android.h"
#include "i18n.h"
#include "paths.h"
#include "clip.h"
#include "system.h"
#include "ui.h"
#include "vmushow.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <dirent.h>
#include <sys/stat.h>
#include <time.h>

SDL_Surface* image_load(const char* path); /* image.c */

static const SDL_Color P_TEXT = { 236, 236, 244, 255 };
static const SDL_Color P_DIM = { 140, 140, 172, 255 };

/* a save state the page shows: the quit save (where the game was left),
 * the quick save, or one of the pause menu's ten slots */
enum { ST_QUIT = -1, ST_QUICK = -2 };
typedef struct {
	char path[1024], pic[1100];
	int slot; /* 0 to 9, ST_QUIT or ST_QUICK */
	time_t when;
	SDL_Surface* src; /* its picture (RGBA32), NULL: none kept with it */
	bool looked;
	SDL_Texture* tex[2]; /* as drawn: at madeW x madeH, its corners round */
	int texW, texH, madeW, madeH, madeRad;
} PageState;

/* an achievement as the page shows it: its badge (a file in art/retroachievements), its title, and
 * for one not unlocked yet how far it is, in its own words ("8/10") and as a share */
typedef struct {
	char title[120], badge[1200], progress[32];
	int percent;
	SDL_Texture* tex[2];
	int w, h;
	bool looked;
} Ach;
#define ACH_RECENT 5
#define ACH_CLOSE 3

/* a clip or a screenshot of the game (Pictures/RetroDS on Android, <state_dir>/clips and
 * /screenshots elsewhere: <game>-DATE-TIME.mp4 or .png); a clip's picture is kept apart, in
 * art/clips (not beside it: Android's own gallery would list it) */
typedef struct {
	char path[1300], pic[1400];
	bool video;
	int seconds; /* a clip's length, 0: not known */
	float crop[4]; /* the game's picture's place in a clip's frame (shares of it: x, y, w, h); w 0: not known */
	time_t when;
	SDL_Surface* src;
	bool looked;
	SDL_Texture* tex[2], *big[2];
	int texW, texH, madeW, madeH, bigW, bigH;
} Media;
#define MAX_MEDIA 48

#define MAX_STATES 12
#define MAX_STRIP 6
static struct {
	bool open;
	const Config* cfg;
	char name[200];
	PageState st[MAX_STATES]; /* newest first */
	int n;
	int cont;              /* Continue's state (an index), -1: none, the game starts */
	int strip[MAX_STRIP];  /* the states shown as pictures: indexes, newest first */
	int nStrip;
	bool hasSave;          /* the game's own save is there */
	time_t saveWhen;
	char achFile[1300];    /* its whole set as it stood when the game last closed (ra.c's: the Achievements page); "": none kept */
	bool vmu;              /* a Dreamcast game: its VMU card key (#175) */
	long played;           /* seconds, 0: not recorded yet */
	time_t lastPlayed;
	int achGot, achOf;     /* achOf 0: none known */
	Ach recent[ACH_RECENT]; /* the latest unlocked, newest first */
	int nRecent;
	Ach close[ACH_CLOSE];   /* the locked ones nearest to unlocked, nearest first */
	int nClose;
	Media media[MAX_MEDIA]; /* newest first */
	int nMedia;
	bool gallery; /* its clips and screenshots are open over the page */
	int gsel;
	int sel;
	int bare; /* the key that isn't drawn: it is out, as the start's band (-1: none) */
	PageMotion mo;
	SDL_Rect contRect, contPic;
	/* the keys as last drawn: Continue, the strip's tiles, the buttons (GP_ACH, GP_SETTINGS, GP_GALLERY; w 0: not there) */
	SDL_Rect tileAt[MAX_STRIP], btnAt[4];
	int nTileAt;
	/* the gallery's, as last drawn */
	SDL_Rect gTile[16], gBack;
	int gFirst, gShown, gCols;
} pg = { .mo = { 1, 1, 1, { 0 }, 1 } };

static void state_free(PageState* s) {
	ui_free_image(s->tex);
	if (s->src) SDL_FreeSurface(s->src);
	memset(s, 0, sizeof(*s));
}

static void state_add(const char* path, const char* pic, int slot) {
	struct stat sb;
	if (pg.n >= MAX_STATES || stat(path, &sb) != 0) return;
	int k = pg.n++;
	while (k > 0 && pg.st[k - 1].when < sb.st_mtime) pg.st[k] = pg.st[k - 1], --k;
	PageState* s = &pg.st[k];
	memset(s, 0, sizeof(*s));
	snprintf(s->path, sizeof(s->path), "%s", path);
	snprintf(s->pic, sizeof(s->pic), "%s", pic);
	s->slot = slot, s->when = sb.st_mtime;
}

void gamepage_close(void) {
	for (int i = 0; i < MAX_STATES; ++i) state_free(&pg.st[i]);
	for (int i = 0; i < ACH_RECENT; ++i) ui_free_image(pg.recent[i].tex);
	for (int i = 0; i < ACH_CLOSE; ++i) ui_free_image(pg.close[i].tex);
	for (int i = 0; i < MAX_MEDIA; ++i) {
		ui_free_image(pg.media[i].tex);
		ui_free_image(pg.media[i].big);
		if (pg.media[i].src) SDL_FreeSurface(pg.media[i].src);
		memset(&pg.media[i], 0, sizeof(pg.media[i]));
	}
	pg.n = pg.nRecent = pg.nClose = pg.nMedia = 0, pg.open = pg.gallery = false;
}

bool gamepage_is_open(void) {
	return pg.open;
}

/* the game's clips or screenshots in dir, newest first */
static void media_scan(const Config* cfg, const char* dir, const char* base, bool video) {
	DIR* d = opendir(dir);
	if (!d) return;
	size_t bn = strlen(base);
	struct dirent* e;
	while ((e = readdir(d))) {
		const char* ext = strrchr(e->d_name, '.');
		if (!ext || strcmp(ext, video ? ".mp4" : ".png") || strncmp(e->d_name, base, bn) || e->d_name[bn] != '-') continue;
		char path[1300];
		struct stat sb;
		snprintf(path, sizeof(path), "%s/%s", dir, e->d_name);
		if (stat(path, &sb) != 0) continue;
		if (pg.nMedia >= MAX_MEDIA && pg.media[MAX_MEDIA - 1].when >= sb.st_mtime) continue;
		int k = pg.nMedia < MAX_MEDIA ? pg.nMedia++ : MAX_MEDIA - 1;
		while (k > 0 && pg.media[k - 1].when < sb.st_mtime) pg.media[k] = pg.media[k - 1], --k;
		Media* m = &pg.media[k];
		memset(m, 0, sizeof(*m));
		snprintf(m->path, sizeof(m->path), "%s", path);
		m->video = video, m->when = sb.st_mtime;
		if (video) {
			char pic[300], v[96];
			snprintf(pic, sizeof(pic), "%s.png", e->d_name);
			art_clip(pic, m->pic, sizeof(m->pic));
			if (art_clip_length(e->d_name, v, sizeof(v))) {
				int c[4] = { 0 };
				if (sscanf(v, "%d %d %d %d %d", &m->seconds, &c[0], &c[1], &c[2], &c[3]) == 5 && c[2] > 0 && c[3] > 0)
					for (int k = 0; k < 4; ++k) m->crop[k] = c[k] / 10000.f;
			}
		} else {
			snprintf(m->pic, sizeof(m->pic), "%s", path);
		}
	}
	closedir(d);
}

void gamepage_open(const Config* cfg, const PageGame* g) {
	gamepage_close();
	pg.open = true, pg.cfg = cfg;
	snprintf(pg.name, sizeof(pg.name), "%s", g->name);
	{
		const System* sys = system_for_path(g->rom);
		pg.vmu = sys && sys->id == SYS_DC; /* (a Dreamcast game: its VMU cards, #175) */
	}
	GamePaths gp;
	game_paths(cfg, g->rom, &gp);
	char pic[1100];
	/* (the quit save's picture is the list's: the game as it was left) */
	if (cfg->autoSave) state_add(gp.autoState, gp.thumb, ST_QUIT);
	snprintf(pic, sizeof(pic), "%s.png", gp.quick);
	state_add(gp.quick, pic, ST_QUICK);
	for (int i = 0; i < 10; ++i) {
		snprintf(pic, sizeof(pic), "%s.png", gp.slot[i]);
		state_add(gp.slot[i], pic, i);
	}
	/* Continue: what starting the game resumes from (game.c's resume_newest): the quit save
	 * with Save on quit, else the newest slot */
	pg.cont = -1;
	for (int i = 0; i < pg.n && pg.cont < 0; ++i)
		if (cfg->autoSave ? pg.st[i].slot == ST_QUIT : pg.st[i].slot >= 0) pg.cont = i;
	if (pg.cont < 0 && pg.n) pg.cont = 0;
	pg.nStrip = 0;
	for (int i = 0; i < pg.n && pg.nStrip < MAX_STRIP; ++i)
		if (pg.st[i].slot != ST_QUIT) pg.strip[pg.nStrip++] = i;
	struct stat sb;
	pg.hasSave = stat(gp.sav, &sb) == 0;
	pg.saveWhen = pg.hasSave ? sb.st_mtime : 0;
	/* <state_dir>/<game>.played: how long it was played and when, and the achievements as they
	 * stood when it was last closed */
	char file[1300], v[200];
	snprintf(file, sizeof(file), "%s/%s.played", cfg->stateDir, gp.base);
	pg.played = kv_get(file, "seconds", v, sizeof(v)) ? atol(v) : 0;
	pg.lastPlayed = kv_get(file, "last", v, sizeof(v)) ? (time_t) atoll(v) : 0;
	pg.achGot = kv_get(file, "achievements", v, sizeof(v)) ? atoi(v) : 0;
	pg.achOf = kv_get(file, "achievements_of", v, sizeof(v)) ? atoi(v) : 0;
	/* recentN = badge file | title; closeN = badge file | percent | progress | title */
	for (int i = 0; i < ACH_RECENT + ACH_CLOSE; ++i) {
		bool cl = i >= ACH_RECENT;
		char key[24], line[400];
		snprintf(key, sizeof(key), "%s%d", cl ? "close" : "recent", (cl ? i - ACH_RECENT : i) + 1);
		if (!kv_get(file, key, line, sizeof(line)) || !line[0]) continue;
		Ach* a = cl ? &pg.close[pg.nClose] : &pg.recent[pg.nRecent];
		memset(a, 0, sizeof(*a));
		char* part[4] = { line, NULL, NULL, NULL };
		int np = 1, want = cl ? 4 : 2;
		for (char* c = line; *c && np < want; ++c)
			if (c[0] == ' ' && c[1] == '|' && c[2] == ' ') *c = 0, part[np++] = c + 3, c += 2;
		if (np < want) continue;
		if (part[0][0] == '/') snprintf(a->badge, sizeof(a->badge), "%s", part[0]); /* (a test's offline set: its badges' own folder) */
		else art_badge(part[0], a->badge, sizeof(a->badge));
		snprintf(a->title, sizeof(a->title), "%s", part[want - 1]);
		if (cl) a->percent = atoi(part[1]), snprintf(a->progress, sizeof(a->progress), "%s", part[2]);
		if (cl) ++pg.nClose;
		else ++pg.nRecent;
	}
	if (!pg.lastPlayed && pg.n) pg.lastPlayed = pg.st[0].when;
	/* <state_dir>/<game>.achievements: the whole set as it stood (ra.c's ra_page_record): the
	 * page's Achievements button opens the in-game achievements page on it */
	snprintf(pg.achFile, sizeof(pg.achFile), "%s/%s.achievements", cfg->stateDir, gp.base);
	if (!pg.achOf || !file_exists(pg.achFile)) pg.achFile[0] = 0;
	/* its clips and screenshots, where the pause menu puts them (game.c's save_clip and
	 * take_screenshot): Pictures/RetroDS on Android, else (and in a session's run on the device,
	 * which never touches the owner's Pictures) the data folder's own two */
	char dir[1200];
	struct stat ds;
#ifdef __ANDROID__
	if (cfg->testRun || !android_media_dir(true, dir, sizeof(dir)))
#endif
		snprintf(dir, sizeof(dir), "%s/clips", cfg->stateDir);
	media_scan(cfg, dir, gp.base, true);
	char clipDir[1200];
	snprintf(clipDir, sizeof(clipDir), "%s", dir);
	snprintf(dir, sizeof(dir), "%s", cfg->screenshotDir);
	if (cfg->testRun || stat(dir, &ds) != 0 || !S_ISDIR(ds.st_mode)) snprintf(dir, sizeof(dir), "%s/screenshots", cfg->stateDir);
	media_scan(cfg, dir, gp.base, false);
	{
		/* (kept under a later disc's own name, before its set was one game: DC-15) */
		const DiscSet* s = discset_of(g->rom);
		char base[256];
		for (int k = 0; s && !s->names && k < DISC_SET_MAX; ++k) {
			if (!s->path[k][0] || !strcmp(s->path[k], g->rom)) continue;
			const char* slash = strrchr(s->path[k], '/');
			snprintf(base, sizeof(base), "%s", slash ? slash + 1 : s->path[k]);
			char* dot = strrchr(base, '.');
			if (dot) *dot = 0;
			if (!strcmp(base, gp.base)) continue;
			media_scan(cfg, clipDir, base, true);
			media_scan(cfg, dir, base, false);
		}
	}
	pg.sel = GP_CONTINUE, pg.bare = -1;
	gamepage_motion(NULL);
	fprintf(stderr, "game page: %s, %d state(s), %s, played %ld s, achievements %d of %d\n", pg.name, pg.n,
	        pg.cont >= 0 ? "Continue" : pg.hasSave ? "Start, from its save" : "Start", pg.played, pg.achGot, pg.achOf);
}

bool gamepage_continues(void) {
	return pg.cont >= 0;
}
/* ---- what's chosen: Continue, a save state of the strip, a button */

/* the buttons along the bottom, left to right, those that are there */
static int buttons(int out[4]) {
	int n = 0;
	if (pg.achFile[0]) out[n++] = GP_ACH;
	if (pg.nMedia) out[n++] = GP_GALLERY;
	if (pg.vmu) out[n++] = GP_VMU;
	out[n++] = GP_SETTINGS;
	return n;
}

bool gamepage_move(int dx, int dy) {
	int was = pg.sel, b[4], nb = buttons(b), row = pg.sel == GP_CONTINUE ? 0 : pg.sel < GP_ACH ? 1 : 2;
	int nt = pg.nTileAt ? pg.nTileAt : SDL_min(pg.nStrip, 4);
	if (dy && row == 0) pg.sel = dy > 0 ? (nt ? GP_STATE : b[0]) : pg.sel;
	else if (dy && row == 1) pg.sel = dy > 0 ? b[0] : GP_CONTINUE;
	else if (dy && row == 2) pg.sel = dy < 0 ? (nt ? GP_STATE : GP_CONTINUE) : pg.sel;
	if (dx && row == 1) pg.sel = GP_STATE + SDL_clamp(pg.sel - GP_STATE + dx, 0, nt - 1);
	if (dx && row == 2) {
		int k = 0;
		for (int i = 0; i < nb; ++i)
			if (b[i] == pg.sel) k = i;
		pg.sel = b[SDL_clamp(k + dx, 0, nb - 1)];
	}
	return pg.sel != was;
}

SDL_Rect gamepage_item_rect(int item) {
	if (item == GP_CONTINUE) return pg.contRect;
	if (item >= GP_STATE && item < GP_STATE + pg.nTileAt) return pg.tileAt[item - GP_STATE];
	if (item == GP_ACH) return pg.btnAt[0];
	if (item == GP_SETTINGS) return pg.btnAt[1];
	if (item == GP_GALLERY) return pg.btnAt[2];
	if (item == GP_VMU) return pg.btnAt[3];
	return (SDL_Rect) { 0 };
}

int gamepage_hit(int x, int y) {
	static const int all[] = { GP_CONTINUE, GP_ACH, GP_SETTINGS, GP_GALLERY, GP_VMU };
	SDL_Point p = { x, y };
	for (int i = 0; i < pg.nTileAt; ++i)
		if (SDL_PointInRect(&p, &pg.tileAt[i])) return GP_STATE + i;
	for (int i = 0; i < 5; ++i) {
		SDL_Rect r = gamepage_item_rect(all[i]);
		if (r.w && SDL_PointInRect(&p, &r)) return all[i];
	}
	return -1;
}

const char* gamepage_state(int item) {
	if (item == GP_CONTINUE) return pg.cont >= 0 ? pg.st[pg.cont].path : NULL;
	if (item >= GP_STATE && item < GP_STATE + pg.nStrip) return pg.st[pg.strip[item - GP_STATE]].path;
	return NULL;
}

void gamepage_where(int* row, int* col) {
	int b[4], nb = buttons(b);
	*row = pg.sel == GP_CONTINUE ? 0 : pg.sel < GP_ACH ? 1 : 2, *col = 0;
	if (*row == 1) *col = pg.sel - GP_STATE;
	for (int i = 0; *row == 2 && i < nb; ++i)
		if (b[i] == pg.sel) *col = i;
}

int gamepage_sel(void) {
	return pg.sel;
}
void gamepage_select(int item) {
	pg.sel = item;
}
void gamepage_bare(int item) {
	pg.bare = item;
}
void gamepage_motion(const PageMotion* m) {
	pg.mo = m ? *m : (PageMotion) { 1, 1, 1, { 0 }, 1 };
}

/* ---- words */

time_t gamepage_now(void) {
	const char* t = getenv("RETRODS_NOW"); /* (a test's clock: its pictures say the same dates every run) */
	return t && *t ? (time_t) atoll(t) : time(NULL);
}

/* "Today, 7:14 PM", "Yesterday, 10:41 PM", "Dec 12, 7:14 PM", or with the year when it isn't this one's */
void gamepage_when(time_t t, char* out, size_t n) {
	static const char* const mon[12] = { N_("Jan"), N_("Feb"), N_("Mar"), N_("Apr"), N_("May"), N_("Jun"), N_("Jul"), N_("Aug"), N_("Sep"), N_("Oct"), N_("Nov"), N_("Dec") };
	struct tm a, b;
	time_t now = gamepage_now();
	localtime_r(&t, &a);
	localtime_r(&now, &b);
	char clock[40];
	snprintf(clock, sizeof(clock), "%d:%02d %s", (a.tm_hour + 11) % 12 + 1, a.tm_min, a.tm_hour < 12 ? tr("AM") : tr("PM"));
	struct tm a0 = a, b0 = b;
	a0.tm_hour = a0.tm_min = a0.tm_sec = 0, b0.tm_hour = b0.tm_min = b0.tm_sec = 0;
	long days = (long) ((mktime(&b0) - mktime(&a0) + 43200) / 86400);
	if (days == 0) snprintf(out, n, tr("Today, %s"), clock);
	else if (days == 1) snprintf(out, n, tr("Yesterday, %s"), clock);
	else if (a.tm_year == b.tm_year) snprintf(out, n, "%s %d, %s", tr(mon[a.tm_mon]), a.tm_mday, clock);
	else snprintf(out, n, "%s %d, %d", tr(mon[a.tm_mon]), a.tm_mday, a.tm_year + 1900);
}

/* "41 h 12 m", or "12 min" under an hour */
static void played_text(long s, char* out, size_t n) {
	if (s >= 3600) snprintf(out, n, tr("%ld h %02ld m"), s / 3600, s % 3600 / 60);
	else snprintf(out, n, tr("%ld min"), SDL_max(1L, s / 60));
}

static void state_name(const PageState* s, char* out, size_t n) {
	if (s->slot == ST_QUIT) snprintf(out, n, "%s", tr("Where you left off"));
	else if (s->slot == ST_QUICK) snprintf(out, n, "%s", tr("Quick save"));
	else snprintf(out, n, tr("Slot %d"), s->slot);
}

static int fit(int face, int cap, int maxW, const char* text) {
	int w = ui_font_width(face, cap, text), c = cap;
	if (w > maxW && w > 0) c = (int) ((long long) cap * maxW / w);
	return SDL_max(c, cap * 45 / 100);
}

/* ---- pictures */

/* s's corners cut round (radius rad), smooth, in its alpha */
static void round_corners(SDL_Surface* s, int rad) {
	for (int y = 0; y < s->h; ++y) {
		Uint8* row = (Uint8*) s->pixels + (size_t) y * s->pitch;
		int cy = y < rad ? rad : y >= s->h - rad ? s->h - rad : -1;
		for (int x = 0; x < s->w; ++x) {
			row[x * 4 + 3] = 255;
			int cx = x < rad ? rad : x >= s->w - rad ? s->w - rad : -1;
			if (cx < 0 || cy < 0) continue;
			float dx = x + 0.5f - cx, dy = y + 0.5f - cy;
			row[x * 4 + 3] = (Uint8) (255 * SDL_clamp(rad - SDL_sqrtf(dx * dx + dy * dy) + 0.5f, 0.f, 1.f));
		}
	}
}

/* a state's picture as large as fits in box, keeping its shape, centred (left: against the box's
 * left); none kept with the state: a dark plate. Returns where it is. */
static SDL_Rect state_pic(int scr, PageState* s, SDL_Rect box, int rad, bool left, Uint8 alpha) {
	if (!s->looked) {
		s->looked = true;
		SDL_Surface* f = file_exists(s->pic) ? image_load(s->pic) : NULL;
		if (f) s->src = SDL_ConvertSurfaceFormat(f, SDL_PIXELFORMAT_RGBA32, 0), SDL_FreeSurface(f);
	}
	if (!s->src) {
		int w = SDL_min(box.w, box.h * 8 / 7);
		SDL_Rect a = { left ? box.x : box.x + (box.w - w) / 2, box.y, w, box.h };
		ui_fill_round(scr, a, (SDL_Color) { 0, 0, 0, (Uint8) (110 * alpha / 255) }, rad);
		return a;
	}
	int w = box.w, h = s->src->h * box.w / s->src->w;
	if (h > box.h) h = box.h, w = s->src->w * box.h / s->src->h;
	SDL_Rect a = { left ? box.x : box.x + (box.w - w) / 2, box.y + (box.h - h) / 2, w, h };
	if (s->madeW != w || s->madeH != h || s->madeRad != rad || (!s->tex[0] && !s->tex[1])) {
		ui_free_image(s->tex);
		s->madeW = w, s->madeH = h, s->madeRad = rad;
		SDL_Surface* c = ui_resample(s->src, w, h);
		if (c) {
			round_corners(c, rad);
			ui_load_surface(c, s->tex, &s->texW, &s->texH, true);
		}
	}
	int f = SDL_max(1, (int) (ui_px(scr) / 3));
	if (alpha) ui_fill_round(scr, (SDL_Rect) { a.x - f, a.y - f, a.w + f * 2, a.h + f * 2 }, (SDL_Color) { 140, 140, 172, (Uint8) (150 * alpha / 255) }, rad + f);
	if (s->tex[0] || s->tex[1]) ui_image_alpha(scr, s->tex, s->texW, s->texH, "stretch", &a, alpha);
	return a;
}

/* an achievement's badge in b, its corners round; not on disk (never fetched): a plain plate */
static void ach_badge(int scr, Ach* a, SDL_Rect b, Uint8 alpha) {
	if (!a->looked) {
		a->looked = true;
		SDL_Surface* f = file_exists(a->badge) ? image_load(a->badge) : NULL;
		SDL_Surface* c = f ? SDL_ConvertSurfaceFormat(f, SDL_PIXELFORMAT_RGBA32, 0) : NULL;
		if (f) SDL_FreeSurface(f);
		if (c) {
			round_corners(c, SDL_max(2, c->w / 8));
			ui_load_surface(c, a->tex, &a->w, &a->h, true);
		}
	}
	if (a->tex[0] || a->tex[1]) ui_image_alpha(scr, a->tex, a->w, a->h, "stretch", &b, alpha);
	else ui_fill_round(scr, b, (SDL_Color) { 128, 128, 150, (Uint8) (70 * alpha / 255) }, b.w / 8);
}

/* text cut short with "..." where it's wider than maxW */
static void clip_text(char* out, size_t size, int face, int cap, const char* text, int maxW) {
	snprintf(out, size, "%s", text);
	size_t n = strlen(out);
	while (n > 1 && ui_font_width(face, cap, out) > maxW) {
		do --n; while (n > 1 && ((unsigned char) out[n] & 0xC0) == 0x80); /* (a whole character) */
		while (n > 1 && out[n - 1] == ' ') --n;
		snprintf(out + n, size - n, "...");
	}
}

/* ---- the page */

typedef struct {
	int px;
	SDL_Rect cont, states, tile[MAX_STRIP], ach, btn[4]; /* btn: Achievements, Settings for this game, Gallery, VMU card */
	int nTile, picH;
	bool showStates, showAch, twoBtn, narrow;
} PageGeom;

static PageGeom geom(int scr, SDL_Rect in) {
	PageGeom g;
	memset(&g, 0, sizeof(g));
	int px = g.px = (int) ui_px(scr);
	int m = px * 6, x = in.x + m, w = in.w - m * 2, y = in.y + m, bottom = in.y + in.h - m;
	bool narrow = in.w < px * 200; /* (the Thor's bottom screen: 167 across) */
	if (narrow && pg.achOf > 0 && pg.nStrip > 0) y -= px * 2; /* (and everything a little closer there) */
	g.cont = (SDL_Rect) { x, y, w, px * 38 };
	y += g.cont.h + px * 5;
	g.showStates = pg.nStrip > 0; /* (a part with nothing to show is left out: the owner's pick) */
	if (g.showStates) {
		g.nTile = SDL_min(pg.nStrip, narrow ? 3 : 4);
		int gap = px * 3, tw = (w - gap * ((narrow ? 3 : 4) - 1)) / (narrow ? 3 : 4);
		g.picH = SDL_min(px * 40, (tw - px * 6) * 7 / 8);
		int th = g.picH + px * 21;
		g.states = (SDL_Rect) { x, y, w, px * 9 + th };
		for (int i = 0; i < g.nTile; ++i) g.tile[i] = (SDL_Rect) { x + i * (tw + gap), y + px * 9, tw, th };
		y += g.states.h + px * 4;
	}
	/* the buttons along the bottom: Achievements (with a set to list), Settings for this game */
	g.twoBtn = pg.achFile[0] != 0;
	int bh = px * 16, gap = px * 3, bw = (w - gap) / 2;
	g.btn[0] = (SDL_Rect) { x, bottom - bh, bw, bh };
	g.btn[1] = (SDL_Rect) { x + bw + gap, bottom - bh, w - bw - gap, bh };
	if (!g.twoBtn) g.btn[1] = g.btn[0], g.btn[0].w = 0;
	if (pg.nMedia) {
		/* (Gallery, with how many, between them: narrower than they are) */
		int gw = (w - gap * 2) * 24 / 100, sw = (w - gap * 2 - gw) / 2;
		g.btn[0] = (SDL_Rect) { x, bottom - bh, g.twoBtn ? sw : 0, bh };
		g.btn[2] = (SDL_Rect) { g.twoBtn ? x + sw + gap : x, bottom - bh, gw, bh };
		g.btn[1] = (SDL_Rect) { g.btn[2].x + gw + gap, bottom - bh, x + w - (g.btn[2].x + gw + gap), bh };
		if (!g.twoBtn) g.btn[1].w = sw;
	}
	if (pg.vmu) {
		/* (a Dreamcast game: VMU card before Settings, as narrow as Gallery: #175) */
		int order[4], n = 0;
		if (g.twoBtn) order[n++] = 0;
		if (pg.nMedia) order[n++] = 2;
		order[n++] = 3, order[n++] = 1;
		int small = (w - gap * 3) * 22 / 100, nSmall = (pg.nMedia ? 1 : 0) + 1, nWide = n - nSmall;
		int wide = (w - gap * (n - 1) - small * nSmall) / SDL_max(1, nWide), bx = x;
		for (int i = 0; i < 4; ++i) g.btn[i].w = 0;
		for (int i = 0; i < n; ++i) {
			int bw2 = order[i] == 2 || order[i] == 3 ? small : wide;
			if (i == n - 1) bw2 = x + w - bx;
			g.btn[order[i]] = (SDL_Rect) { bx, bottom - bh, bw2, bh };
			bx += bw2 + gap;
		}
	}
	/* between them, the achievements: how many, the latest unlocked, the closest ones */
	g.showAch = pg.achOf > 0;
	g.narrow = narrow;
	int room = SDL_min(bottom - bh - px * 4 - y, px * 46);
	if (g.showAch) g.ach = (SDL_Rect) { x, y, w, room };
	return g;
}

static Uint8 al(float k) {
	return (Uint8) (255 * SDL_clamp(k, 0.f, 1.f));
}
static SDL_Color faded(SDL_Color c, float k) {
	c.a = (Uint8) (c.a * SDL_clamp(k, 0.f, 1.f));
	return c;
}

void gamepage_draw(int scr, SDL_Rect in) {
	PageGeom g = geom(scr, in);
	pg.nTileAt = g.nTile;
	for (int i = 0; i < g.nTile; ++i) pg.tileAt[i] = g.tile[i];
	for (int i = 0; i < 4; ++i) pg.btnAt[i] = g.btn[i];
	int px = g.px;
	bool light = ui_theme_light();
	SDL_Color ink = light ? ui_key_ink() : P_TEXT, dim = P_DIM;
	char line[400], when[80], name[80];

	/* Continue (or Start, with nothing to continue from): a key, lit while something else is chosen */
	{
		float k = pg.mo.cont, e = pg.mo.key;
		SDL_Rect c = g.cont;
		bool on = pg.sel == GP_CONTINUE;
		pg.contRect = c;
		if (e < 1) {
			/* (on its way from the game's row in the list, as the selected key it was there) */
			SDL_Rect f = pg.mo.keyFrom;
			SDL_Rect mid = { f.x + (int) ((c.x - f.x) * e), f.y + (int) ((c.y - f.y) * e), f.w + (int) ((c.w - f.w) * e), f.h + (int) ((c.h - f.h) * e) };
			ui_key(scr, mid, px * 3 + (int) (px * e), KEY_SEL);
		} else if (pg.bare != GP_CONTINUE) {
			ui_key(scr, c, px * 4, on ? KEY_SEL : KEY_LIT);
		}
		SDL_Color on_ink = pg.bare == GP_CONTINUE ? ink : ui_ink_on(ui_key_mid(on ? KEY_SEL : KEY_LIT));
		on_ink = faded(on_ink, k);
		int tx = c.x + px * 6;
		pg.contPic = (SDL_Rect) { 0 };
		if (pg.cont >= 0) {
			SDL_Rect box = { c.x + px * 4, c.y + px * 4, c.w * 2 / 5, c.h - px * 8 };
			pg.contPic = state_pic(scr, &pg.st[pg.cont], box, px * 2, true, al(k));
			tx = pg.contPic.x + pg.contPic.w + px * 6;
		}
		const char* title = pg.cont >= 0 ? "Continue" : "Start";
		if (pg.cont >= 0) {
			state_name(&pg.st[pg.cont], name, sizeof(name));
			gamepage_when(pg.st[pg.cont].when, when, sizeof(when));
			snprintf(line, sizeof(line), "%s · %s", name, when);
		} else if (pg.hasSave) {
			gamepage_when(pg.saveWhen, when, sizeof(when));
			snprintf(line, sizeof(line), tr("From your save · %s"), when);
		} else {
			snprintf(line, sizeof(line), "%s", tr("A new game"));
		}
		int room = c.x + c.w - px * 6 - tx;
		ui_font_text(scr, TF_BOLD, tx, c.y + c.h / 2 - px * 5, fit(TF_BOLD, px * 9, room, tr(title)), title, on_ink, -1);
		ui_font_text(scr, TF_BODY, tx, c.y + c.h / 2 + px * 8, fit(TF_BODY, px * 4, room, line), line, on_ink, -1);
	}

	/* the latest save states, each a picture to load */
	if (g.showStates) {
		float k = pg.mo.states;
		int dy = (int) (px * 8 * (1 - k));
		ui_font_text(scr, TF_BOLD, g.states.x + px, g.states.y + px * 3 + dy, px * 4, "Save states", faded(dim, k), -1);
		for (int i = 0; i < g.nTile; ++i) {
			PageState* s = &pg.st[pg.strip[i]];
			SDL_Rect t = g.tile[i];
			t.y += dy;
			bool on = pg.sel == GP_STATE + i;
			bool key = on && pg.bare != GP_STATE + i;
			if (key && k > 0.5f) {
				/* the chosen one: its picture framed in the player's Color, its name and date on
				 * a key of it under the picture (a key the whole tile's size would have the
				 * picture for most of its face) */
				SDL_Rect cap = { t.x, t.y + g.picH + px * 5, t.w, t.h - g.picH - px * 5 };
				ui_fill_round(scr, (SDL_Rect) { t.x, t.y, t.w, g.picH + px * 9 }, ui_accent_color(AC_SEL_MID), px * 3);
				ui_key(scr, cap, px * 3, KEY_SEL);
			}
			SDL_Color c1 = key ? ui_ink_on(ui_key_mid(KEY_SEL)) : ink, c2 = key ? c1 : dim;
			SDL_Rect box = { t.x + px * 3, t.y + px * 3, t.w - px * 6, g.picH };
			state_pic(scr, s, box, px * 2, false, al(k));
			state_name(s, name, sizeof(name));
			gamepage_when(s->when, when, sizeof(when));
			int cx = t.x + t.w / 2, room = t.w - px * 4;
			ui_font_text(scr, TF_BOLD, cx, box.y + box.h + px * 6, fit(TF_BOLD, px * 4, room, name), name, faded(c1, k), 0);
			ui_font_text(scr, TF_BODY, cx, box.y + box.h + px * 13, fit(TF_BODY, px * 7 / 2, room, when), when, faded(c2, k), 0);
		}
	}

	/* the achievements: how many of the set, the latest unlocked as their badges, and the ones
	 * closest to unlocked with how far each is (the owner, Dec 18, 2026, in place of a line on
	 * what the game's second screen does: "cheap real estate") */
	float k = pg.mo.rest;
	int dy = (int) (px * 8 * (1 - k));
	if (g.ach.w) {
		SDL_Rect a = g.ach;
		a.y += dy;
		SDL_Color track = faded(light ? (SDL_Color) { 0, 0, 0, 40 } : (SDL_Color) { 255, 255, 255, 36 }, k);
		ui_group_line(scr, in.x + px * 6, a.y - px * 2, in.w - px * 12);
		int hw = ui_font_width(TF_BOLD, px * 4, tr("Achievements"));
		ui_font_text(scr, TF_BOLD, a.x + px, a.y + px * 5, px * 4, "Achievements", faded(dim, k), -1);
		{
			/* the set's count at the right, its bar between the heading and it */
			snprintf(line, sizeof(line), tr("%d of %d"), pg.achGot, pg.achOf);
			int cw = ui_font_width(TF_BOLD, px * 4, line);
			ui_font_text(scr, TF_BOLD, a.x + a.w - px, a.y + px * 5, px * 4, line, faded(ink, k), 1);
			SDL_Rect bar = { a.x + px + hw + px * 5, a.y + px * 4, a.w - px * 2 - hw - cw - px * 10, px * 2 };
			ui_fill_round(scr, bar, track, px);
			bar.w = SDL_max(px * 2, bar.w * pg.achGot / SDL_max(1, pg.achOf));
			ui_fill_round(scr, bar, faded(ui_accent_color(AC_SEL_MID), k), px);
			/* two columns under it: Recently unlocked, Almost there */
			int gap = px * 6, lw = g.narrow ? a.w * 46 / 100 : (a.w - gap) * 45 / 100, top = a.y + px * 12;
			SDL_Rect l = { a.x, top, lw, a.y + a.h - top }, r = { a.x + lw + gap, top, a.w - lw - gap, a.y + a.h - top };
			if (!pg.nClose) l.w = a.w;
			if (!pg.nRecent) r = (SDL_Rect) { a.x, top, a.w, l.h };
			if (pg.nRecent) {
				ui_font_text(scr, TF_BODY, l.x + px, l.y + px * 2, px * 7 / 2, "Recently unlocked", faded(dim, k), -1);
				int n = pg.nRecent, bg = px * 2, bs = SDL_min(px * 18, (l.w - px * 2 - bg * (ACH_RECENT - 1)) / ACH_RECENT);
				bs = SDL_min(bs, l.h - px * 15);
				for (int i = 0; i < n; ++i) ach_badge(scr, &pg.recent[i], (SDL_Rect) { l.x + px + i * (bs + bg), l.y + px * 7, bs, bs }, al(k));
				/* (the latest one's name under them) */
				ui_font_text(scr, TF_BODY, l.x + px, l.y + px * 7 + bs + px * 5, fit(TF_BODY, px * 7 / 2, l.w - px * 2, pg.recent[0].title), pg.recent[0].title, faded(ink, k), -1);
			}
			if (pg.nClose) {
				if (pg.nRecent) ui_group_vline(scr, r.x - gap / 2, r.y, r.h - px);
				ui_font_text(scr, TF_BODY, r.x + px, r.y + px * 2, px * 7 / 2, "Almost there", faded(dim, k), -1);
				int rowH = px * 10, n = SDL_min(pg.nClose, SDL_max(1, (r.h - px * 6) / rowH));
				for (int i = 0; i < n; ++i) {
					Ach* c = &pg.close[i];
					int y = r.y + px * 6 + i * rowH, bs = px * 8;
					ach_badge(scr, c, (SDL_Rect) { r.x + px, y + px, bs, bs }, al(k));
					int tx = r.x + px + bs + px * 3, pw = ui_font_width(TF_BOLD, px * 7 / 2, c->progress), tw = r.x + r.w - px - pw - px * 3 - tx;
					char name2[160];
					clip_text(name2, sizeof(name2), TF_BOLD, px * 7 / 2, c->title, tw);
					ui_font_text(scr, TF_BOLD, tx, y + px * 3, px * 7 / 2, name2, faded(ink, k), -1);
					ui_font_text(scr, TF_BOLD, r.x + r.w - px, y + px * 3, px * 7 / 2, c->progress, faded(ui_value_color(false), k), 1);
					SDL_Rect pb = { tx, y + px * 7, r.x + r.w - px - tx, SDL_max(2, px * 3 / 2) };
					ui_fill_round(scr, pb, track, px);
					pb.w = SDL_max(px * 2, pb.w * SDL_clamp(c->percent, 0, 100) / 100);
					ui_fill_round(scr, pb, faded(ui_accent_color(AC_SEL_MID), k), px);
				}
			}
		}
	}

	/* Achievements, Gallery, VMU card, Settings for this game */
	for (int i = 0; i < 4; ++i) {
		SDL_Rect b = g.btn[i];
		if (!b.w) continue;
		b.y += dy;
		int item = i == 3 ? GP_VMU : i == 2 ? GP_GALLERY : i ? GP_SETTINGS : GP_ACH;
		bool on = pg.sel == item;
		if (k > 0.5f && pg.bare != item) ui_key(scr, b, px * 3, on ? KEY_SEL : KEY_PLAIN);
		if (pg.bare == item) on = false;
		const char* label = i == 3 ? N_("VMU card") : i == 2 ? N_("Gallery") : i ? N_("Settings for this game") : N_("Achievements");
		SDL_Color c = on ? ui_ink_on(ui_key_mid(KEY_SEL)) : pg.bare == item ? ink : P_TEXT;
		if (i == 2) {
			/* (how many, after the word, in the value's colour) */
			char num[16];
			snprintf(num, sizeof(num), "%d", pg.nMedia);
			int cap = fit(TF_BOLD, px * 5, b.w - px * 16, tr(label)), lw = ui_font_width(TF_BOLD, cap, tr(label)), nw = ui_font_width(TF_BOLD, cap, num);
			int x0 = b.x + (b.w - lw - px * 3 - nw) / 2;
			ui_font_text(scr, TF_BOLD, x0, b.y + b.h / 2, cap, label, faded(c, k), -1);
			ui_font_text(scr, TF_BOLD, x0 + lw + px * 3, b.y + b.h / 2, cap, num, faded(on ? c : ui_value_color(false), k), -1);
			continue;
		}
		if (i == 3) {
			/* (VMU Manager's sign before the word, as on the game list's button: #207) */
			int d = b.h * 58 / 100, sw = d * 62 / 100 + px * 3, cap = fit(TF_BOLD, px * 5, b.w - px * 8 - sw, tr(label)), lw = ui_font_width(TF_BOLD, cap, tr(label));
			int x0 = b.x + (b.w - sw - lw) / 2;
			if (k > 0.5f) vmushow_sign(scr, (SDL_Rect) { x0 - d * 19 / 100, b.y + (b.h - d) / 2, d, d }, faded(c, k), ui_key_mid(on ? KEY_SEL : KEY_PLAIN));
			ui_font_text(scr, TF_BOLD, x0 + sw, b.y + b.h / 2, cap, label, faded(c, k), -1);
			continue;
		}
		ui_font_text(scr, TF_BOLD, b.x + b.w / 2, b.y + b.h / 2, fit(TF_BOLD, px * 5, b.w - px * 8, tr(label)), label, faded(c, k), 0);
	}
}

const char* gamepage_ach_file(void) {
	return pg.open && pg.achFile[0] ? pg.achFile : NULL;
}

/* ---- the gallery: the game's clips and screenshots, newest first, to share */

bool gamepage_gallery_open(void) {
	return pg.open && pg.gallery;
}
void gamepage_gallery(bool open, int sel) {
	pg.gallery = open && pg.nMedia > 0;
	pg.gsel = SDL_clamp(sel, 0, SDL_max(0, pg.nMedia - 1));
}

bool gamepage_gallery_move(int dx, int dy) {
	int was = pg.gsel, cols = pg.gCols ? pg.gCols : 4;
	int to = pg.gsel + dx + dy * cols;
	if (dx && (pg.gsel % cols) + dx >= 0 && (pg.gsel % cols) + dx < cols && to < pg.nMedia) pg.gsel = to;
	if (dy && to >= 0) pg.gsel = SDL_min(to, pg.nMedia - 1);
	if (dy > 0 && was / cols == (pg.nMedia - 1) / cols) pg.gsel = was; /* (the last row: nothing under it) */
	return pg.gsel != was;
}

int gamepage_gallery_sel(void) {
	return pg.gsel;
}

int gamepage_gallery_hit(int x, int y) {
	SDL_Point p = { x, y };
	if (SDL_PointInRect(&p, &pg.gBack)) return -2;
	for (int i = 0; i < pg.gShown; ++i)
		if (SDL_PointInRect(&p, &pg.gTile[i])) return pg.gFirst + i;
	return -1;
}

const char* gamepage_gallery_file(bool* video) {
	if (!pg.gallery || pg.gsel >= pg.nMedia) return NULL;
	if (video) *video = pg.media[pg.gsel].video;
	return pg.media[pg.gsel].path;
}

/* A widescreen Dreamcast clip saved before 2.1.1 has only the picture's middle 4:3 noted as its
 * place (its own picture is wide): made as wide as the game was drawn, within its screen (the
 * clip's frame is the screens stacked, as clip.c does). Any other clip's place is left. */
static bool media_look(Media* m);
static void old_wide_place(const Media* m, float c[4]) {
	if (!pg.vmu || !m->src || m->src->w * 2 < m->src->h * 3) return;
	int W = 0, H = CLIP_BAND * (nScreens - 1), on = 0;
	for (int i = 0; i < nScreens; ++i) W = SDL_max(W, screens[i].rect.w), H += screens[i].rect.h;
	if (W <= 0 || H <= 0 || c[3] <= 0 || SDL_fabsf(c[2] * W / (c[3] * H) - 4 / 3.f) > 0.02f) return;
	for (int i = 1, top = screens[0].rect.h + CLIP_BAND; i < nScreens; top += screens[i++].rect.h + CLIP_BAND)
		if (c[1] * H >= top - 2) on = i;
	float most = (float) screens[on].rect.w / W, wider = (float) m->src->w / m->src->h * 3 / 4;
	float w = c[2] * wider, h = c[3];
	if (w > most + 0.005f) w = c[2], h = c[3] / wider; /* (no room at the sides: black above and below) */
	w = SDL_min(w, most);
	c[0] += (c[2] - w) / 2, c[1] += (c[3] - h) / 2, c[2] = w, c[3] = h;
}

bool gamepage_gallery_crop(float crop[4]) {
	if (!pg.gallery || pg.gsel >= pg.nMedia || !pg.media[pg.gsel].video) return false;
	Media* m = &pg.media[pg.gsel];
	media_look(m);
	for (int k = 0; k < 4; ++k) crop[k] = m->crop[2] > 0 ? m->crop[k] : (k < 2 ? 0.f : 1.f); /* (not known: the whole frame) */
	if (m->crop[2] > 0) old_wide_place(m, crop);
	return true;
}

bool gamepage_gallery_delete(void) {
	if (!pg.gallery || pg.gsel >= pg.nMedia) return false;
	Media* m = &pg.media[pg.gsel];
	if (remove(m->path) != 0) return false;
	if (m->video) remove(m->pic); /* (its picture, kept apart) */
	fprintf(stderr, "game page: deleted %s\n", m->path);
	ui_free_image(m->tex);
	ui_free_image(m->big);
	if (m->src) SDL_FreeSurface(m->src);
	for (int i = pg.gsel; i + 1 < pg.nMedia; ++i) pg.media[i] = pg.media[i + 1];
	memset(&pg.media[--pg.nMedia], 0, sizeof(Media));
	pg.gsel = SDL_min(pg.gsel, SDL_max(0, pg.nMedia - 1));
	if (!pg.nMedia) pg.gallery = false, pg.sel = GP_SETTINGS; /* (none left: back on the page, its Gallery button gone) */
	return true;
}

static bool media_look(Media* m) {
	if (!m->looked) {
		m->looked = true;
		SDL_Surface* f = file_exists(m->pic) ? image_load(m->pic) : NULL;
		if (f) m->src = SDL_ConvertSurfaceFormat(f, SDL_PIXELFORMAT_RGBA32, 0), SDL_FreeSurface(f);
	}
	return m->src != NULL;
}

/* a clip's mark on its picture: a dark pill with a play triangle and its length */
static void clip_mark(int scr, SDL_Rect pic, const Media* m, int px) {
	char len[24] = "";
	if (m->seconds > 0) snprintf(len, sizeof(len), "%d:%02d", m->seconds / 60, m->seconds % 60);
	int cap = px * 3, h = px * 7, w = px * 8 + (len[0] ? ui_font_width(TF_BOLD, cap, len) + px * 2 : 0);
	SDL_Rect b = { pic.x + px * 2, pic.y + pic.h - h - px * 2, w, h };
	ui_fill_round(scr, b, (SDL_Color) { 0, 0, 0, 190 }, h / 2);
	ui_dark_layer(scr, b);
	float cx = b.x + px * 4.2f, cy = b.y + h / 2.f, t = px * 1.7f;
	SDL_FPoint tri[4] = { { cx - t * 0.8f, cy - t }, { cx + t, cy }, { cx + t, cy }, { cx - t * 0.8f, cy + t } };
	ui_fill_quad(scr, tri, (SDL_Color) { 255, 255, 255, 255 });
	if (len[0]) ui_font_text(scr, TF_BOLD, b.x + px * 7, b.y + h / 2, cap, len, (SDL_Color) { 255, 255, 255, 255 }, -1);
}

void gamepage_draw_gallery(int scr, SDL_Rect in) {
	int px = (int) ui_px(scr);
	bool light = ui_theme_light();
	SDL_Color ink = light ? ui_key_ink() : P_TEXT, dim = P_DIM;
	int m = px * 6, x = in.x + m, w = in.w - m * 2, bottom = in.y + in.h - m;
	bool narrow = in.w < px * 200;
	char line[200], when[80];
	/* the heading: the game's name, and how many of each */
	int clips = 0;
	for (int i = 0; i < pg.nMedia; ++i) clips += pg.media[i].video;
	ui_font_text(scr, TF_BOLD, x + px, in.y + m + px * 5, fit(TF_BOLD, px * 8, w * 6 / 10, tr("Gallery")), "Gallery", ink, -1);
	char part[2][80];
	snprintf(part[0], sizeof(part[0]), trn("%d clip", "%d clips", clips), clips);
	snprintf(part[1], sizeof(part[1]), trn("%d screenshot", "%d screenshots", pg.nMedia - clips), pg.nMedia - clips);
	if (clips && pg.nMedia - clips) snprintf(line, sizeof(line), "%s, %s", part[0], part[1]);
	else snprintf(line, sizeof(line), "%s", part[clips ? 0 : 1]);
	ui_font_text(scr, TF_BODY, x + w - px, in.y + m + px * 5, px * 4, line, dim, 1);
	/* Back at the bottom left, as on every page; what A and X do beside it */
	int bh = px * 14;
	SDL_Rect back = { x, bottom - bh, px * 40, bh };
	ui_key(scr, back, px * 3, KEY_PLAIN);
	ui_font_text(scr, TF_BOLD, back.x + back.w / 2, back.y + bh / 2, px * 5, "Back", P_TEXT, 0);
	ui_font_wrap(scr, TF_BODY, back.x + back.w + px * 4, back.y + px * 2, x + w - (back.x + back.w + px * 4), px * 7 / 2,
	             tr("Your clips and screenshots of this game, newest first."), dim);
	/* the pictures, in rows */
	int cols = narrow ? 3 : 4, gap = px * 3, top = in.y + m + px * 14, room = back.y - px * 5 - top;
	int tw = (w - gap * (cols - 1)) / cols, rows = 2, th = (room - gap * (rows - 1)) / rows;
	int first = pg.gsel / cols >= rows ? (pg.gsel / cols - rows + 1) * cols : 0;
	pg.gFirst = first, pg.gCols = cols, pg.gShown = 0, pg.gBack = back;
	for (int i = first; i < pg.nMedia && i < first + cols * rows; ++i) {
		Media* md = &pg.media[i];
		int k = i - first;
		SDL_Rect t = { x + (k % cols) * (tw + gap), top + (k / cols) * (th + gap), tw, th };
		pg.gTile[pg.gShown++] = t;
		bool on = i == pg.gsel;
		if (on) ui_key(scr, t, px * 3, KEY_SEL);
		SDL_Rect box = { t.x + px * 3, t.y + px * 3, t.w - px * 6, t.h - px * 12 }, a = box;
		if (media_look(md)) {
			int pw = box.w, ph = md->src->h * box.w / md->src->w;
			if (ph > box.h) ph = box.h, pw = md->src->w * box.h / md->src->h;
			a = (SDL_Rect) { box.x + (box.w - pw) / 2, box.y + (box.h - ph) / 2, pw, ph };
			if (md->madeW != pw || md->madeH != ph || (!md->tex[0] && !md->tex[1])) {
				ui_free_image(md->tex);
				md->madeW = pw, md->madeH = ph;
				SDL_Surface* c = ui_resample(md->src, pw, ph);
				if (c) round_corners(c, px * 2), ui_load_surface(c, md->tex, &md->texW, &md->texH, true);
			}
			if (md->tex[0] || md->tex[1]) ui_image(scr, md->tex, md->texW, md->texH, "stretch", &a);
		} else {
			/* (a clip from before its picture was kept: a plain plate) */
			ui_fill_round(scr, a, (SDL_Color) { 128, 128, 150, 60 }, px * 2);
		}
		if (md->video) clip_mark(scr, a, md, px);
		gamepage_when(md->when, when, sizeof(when));
		SDL_Color c = on ? ui_ink_on(ui_key_mid(KEY_SEL)) : dim;
		ui_font_text(scr, TF_BODY, t.x + t.w / 2, t.y + t.h - px * 5, fit(TF_BODY, px * 7 / 2, t.w - px * 4, when), when, c, 0);
	}
}

bool gamepage_gallery_words(char* title, size_t tn, char* sub, size_t sn) {
	if (!pg.gallery || pg.gsel >= pg.nMedia) return false;
	const Media* m = &pg.media[pg.gsel];
	char when[80];
	gamepage_when(m->when, when, sizeof(when));
	snprintf(title, tn, "%s", m->video ? tr("Clip") : tr("Screenshot"));
	if (m->video && m->seconds > 0) snprintf(sub, sn, "%s · %d:%02d · %s", title, m->seconds / 60, m->seconds % 60, when);
	else snprintf(sub, sn, "%s · %s", title, when);
	return true;
}

void gamepage_draw_gallery_pic(int scr, SDL_Rect area) {
	if (!pg.gallery || pg.gsel >= pg.nMedia) return;
	Media* m = &pg.media[pg.gsel];
	if (!media_look(m)) return;
	/* as large as the screen takes, keeping its shape: a clip's picture is the game's screen
	 * alone (in the build the clip plays there, the game's part of it: the owner, Dec 19, 2026),
	 * a screenshot's both screens as it was taken */
	int w = area.w, h = m->src->h * area.w / m->src->w;
	if (h > area.h) h = area.h, w = m->src->w * area.h / m->src->h;
	SDL_Rect a = { area.x + (area.w - w) / 2, area.y + (area.h - h) / 2, w, h };
	if (m->bigW != w || m->bigH != h || (!m->big[0] && !m->big[1])) {
		ui_free_image(m->big);
		SDL_Surface* c = ui_resample(m->src, w, h);
		if (c) ui_load_surface(c, m->big, &m->bigW, &m->bigH, false);
		m->bigW = w, m->bigH = h;
	}
	if (m->big[0] || m->big[1]) ui_image(scr, m->big, w, h, "stretch", &a);
}

/* ---- the other screen */

/* a figure and what it counts under it, from x (align as ui_font_text's); returns the block's height */
static int fact(int scr, int x, int y, int align, int cap, const char* figure, const char* what, SDL_Color c, SDL_Color d) {
	ui_font_text(scr, TF_BOLD, x, y + cap / 2, cap, figure, c, align);
	ui_font_text(scr, TF_BODY, x, y + cap + cap * 5 / 9, cap * 4 / 9, what, d, align);
	return cap + cap * 4 / 9 * 2;
}

void gamepage_draw_plate(int scr, SDL_Rect plate, Uint8 alpha) {
	int px = (int) ui_px(scr);
	SDL_Color c = { 236, 236, 244, alpha }, d = { 196, 196, 214, alpha }; /* (on the dark plate, over art) */
	char fig[80], when[80];
	int cap = px * 9, pad = px * 8, x = plate.x + pad;
	int n = (pg.played > 0) + (pg.achOf > 0);
	if (!n && !pg.lastPlayed) {
		ui_font_text(scr, TF_BOLD, plate.x + plate.w / 2, plate.y + plate.h / 2, px * 5, "Not played yet", c, 0);
		return;
	}
	int blockH = cap + cap * 4 / 9 * 2, lastH = pg.lastPlayed ? px * 14 : 0;
	int total = n * blockH + (n > 1 ? px * 7 : 0) + (lastH && n ? px * 8 : 0) + lastH;
	int y = plate.y + (plate.h - total) / 2;
	if (pg.played > 0) {
		played_text(pg.played, fig, sizeof(fig));
		y += fact(scr, x, y, -1, cap, fig, "played", c, d) + px * 7;
	}
	if (pg.achOf > 0) {
		snprintf(fig, sizeof(fig), "%d / %d", pg.achGot, pg.achOf);
		y += fact(scr, x, y, -1, cap, fig, "achievements", c, d) + px * 7;
	}
	if (pg.lastPlayed) {
		if (n) {
			SDL_Color ln = { 255, 255, 255, (Uint8) (40 * alpha / 255) };
			ui_fill(scr, (SDL_Rect) { x, y, plate.w - pad * 2, SDL_max(1, px / 3) }, ln);
			y += px * 6;
		}
		gamepage_when(pg.lastPlayed, when, sizeof(when));
		ui_font_text(scr, TF_BODY, x, y, px * 7 / 2, "Last played", d, -1);
		ui_font_text(scr, TF_BOLD, x, y + px * 8, fit(TF_BOLD, px * 9 / 2, plate.w - pad * 2, when), when, c, -1);
	}
}

bool gamepage_caption(char* out, size_t n) {
	char part[80];
	out[0] = 0;
	if (pg.lastPlayed) {
		gamepage_when(pg.lastPlayed, part, sizeof(part));
		snprintf(out, n, tr("Last played %s"), part);
	}
	if (pg.played > 0) {
		played_text(pg.played, part, sizeof(part));
		snprintf(out + strlen(out), n - strlen(out), "%s%s %s", out[0] ? "  ·  " : "", part, tr("played"));
	}
	if (pg.achOf > 0) snprintf(out + strlen(out), n - strlen(out), "%s%d / %d %s", out[0] ? "  ·  " : "", pg.achGot, pg.achOf, tr("achievements"));
	return out[0] != 0;
}
