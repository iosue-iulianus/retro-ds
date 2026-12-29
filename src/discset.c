#include "discset.h"

#include "disc.h"
#include "emu.h"
#include "gamepage.h"
#include "i18n.h"
#include "page.h"
#include "vmucard.h"
#include "vmusync.h"

#include <SDL.h>
#include <ctype.h>
#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>

/* Discs under one number that are games of their own. Their headers are an
 * ordinary set's: known by the product number (the US release's). */
static const char* const re2[] = { "Leon", "Claire" };
static const struct {
	const char* product;
	const char* title;
	const char* const* names;
	int n;
} ownGames[] = { { "T1205N", "Resident Evil 2", re2, 2 } };

/* ---------------------------------------------------------------- the sets */

static DiscSet* sets;
static int nSets, capSets;

void discsets_clear(void) {
	nSets = 0;
}

bool discset_add(const DiscSet* s) {
	if (nSets == capSets) {
		int cap = capSets ? capSets * 2 : 8;
		DiscSet* m = realloc(sets, sizeof(*sets) * (size_t) cap);
		if (!m) return false;
		sets = m, capSets = cap;
	}
	DiscSet* d = &sets[nSets];
	*d = *s;
	d->names = NULL, d->title = NULL;
	for (size_t i = 0; i < sizeof(ownGames) / sizeof(ownGames[0]); ++i)
		if (!strcmp(ownGames[i].product, d->product) && ownGames[i].n == d->of) d->names = ownGames[i].names, d->title = ownGames[i].title;
	if (!disc_dc_card(discset_lead(d), d->card, sizeof(d->card))) snprintf(d->card, sizeof(d->card), "%.15s.A1.bin", d->product);
	++nSets;
	return true;
}

const DiscSet* discset_of(const char* path) {
	for (int i = 0; i < nSets; ++i)
		if (discset_disc(&sets[i], path)) return &sets[i];
	return NULL;
}

static bool disc_name(const char* name) {
	const char* dot = strrchr(name, '.');
	return dot && (!strcasecmp(dot, ".gdi") || !strcasecmp(dot, ".chd"));
}

static bool alike(const char* a, const char* b) {
	return !strncasecmp(a, b, 3);
}

/* the set's other discs in this folder, by the files that start as this
 * one does (a folder with hundreds of games: 6 ms a .chd on the Duo) */
static void look_in(DiscSet* s, const char* dir, const char* like) {
	DIR* d = opendir(dir);
	struct dirent* e;
	while (d && (e = readdir(d))) {
		char full[1024], product[16];
		int disc, of;
		if (e->d_name[0] == '.' || !disc_name(e->d_name) || !alike(e->d_name, like)) continue;
		if (snprintf(full, sizeof(full), "%s/%s", dir, e->d_name) >= (int) sizeof(full)) continue;
		if (!disc_dc_set(full, product, &disc, &of) || strcmp(product, s->product) || of != s->of || disc > DISC_SET_MAX) continue;
		if (!s->path[disc - 1][0]) snprintf(s->path[disc - 1], sizeof(s->path[0]), "%s", full);
	}
	if (d) closedir(d);
}

/* and in the folders in it: the ones named as the file is, then, with a
 * disc still missing, the others */
static void look_under(DiscSet* s, const char* dir, const char* like) {
	for (int others = 0; others < 2 && discset_there(s) < s->of; ++others) {
		DIR* d = opendir(dir);
		struct dirent* e;
		while (d && (e = readdir(d)) && discset_there(s) < s->of) {
			char full[1024];
			struct stat st;
			if (e->d_name[0] == '.' || disc_name(e->d_name) || alike(e->d_name, like) == others) continue;
			if (snprintf(full, sizeof(full), "%s/%s", dir, e->d_name) >= (int) sizeof(full)) continue;
			if (!stat(full, &st) && S_ISDIR(st.st_mode)) look_in(s, full, like);
		}
		if (d) closedir(d);
	}
}

const DiscSet* discset_find(const char* path) {
	const DiscSet* known = discset_of(path);
	if (known) return known;
	DiscSet s;
	memset(&s, 0, sizeof(s));
	int disc;
	if (!disc_dc_set(path, s.product, &disc, &s.of) || s.of < 2 || disc > DISC_SET_MAX) return NULL;
	snprintf(s.path[disc - 1], sizeof(s.path[0]), "%s", path);
	char dir[1024];
	snprintf(dir, sizeof(dir), "%s", path);
	char* slash = strrchr(dir, '/');
	const char* name = slash ? path + (slash - dir) + 1 : path;
	if (slash) {
		*slash = 0;
		look_in(&s, dir, name);
		look_under(&s, dir, name);
		slash = strrchr(dir, '/');
		if (slash && slash != dir && discset_there(&s) < s.of) {
			*slash = 0;
			look_in(&s, dir, name);
			look_under(&s, dir, name);
		}
	}
	if (!discset_add(&s)) return NULL;
	return &sets[nSets - 1];
}

int discset_disc(const DiscSet* s, const char* path) {
	for (int k = 0; k < DISC_SET_MAX; ++k)
		if (s->path[k][0] && !strcmp(s->path[k], path)) return k + 1;
	return 0;
}

const char* discset_lead(const DiscSet* s) {
	for (int k = 0; k < DISC_SET_MAX; ++k)
		if (s->path[k][0]) return s->path[k];
	return "";
}

int discset_there(const DiscSet* s) {
	int n = 0;
	for (int k = 0; k < DISC_SET_MAX; ++k) n += s->path[k][0] != 0;
	return n;
}

const char* discset_name(const DiscSet* s, int disc, char* out, size_t n) {
	if (s->names && disc >= 1 && disc <= s->of) snprintf(out, n, "%s", s->names[disc - 1]);
	else snprintf(out, n, tr("Disc %d"), disc);
	return out;
}

const char* discset_title(const DiscSet* s) {
	return s->title ? s->title : "";
}

const char* discset_code(const DiscSet* s, int disc, char out[16]) {
	if (disc > 1) snprintf(out, 16, "%.10s-%d", s->product, disc);
	else snprintf(out, 16, "%s", s->product);
	return out;
}

uint32_t discset_crc(const DiscSet* s, int disc) {
	char code[GAME_CODE_N];
	discset_code(s, disc, code);
	return emu_crc32(0, code, strlen(code));
}

void discset_strip_name(char* name) {
	for (char* p = name; *p; ++p) {
		bool paren = *p == '(' || *p == '[';
		char* w = p + paren;
		if ((p != name && !paren && isalnum((unsigned char) p[-1])) || (strncasecmp(w, "disc", 4) && strncasecmp(w, "disk", 4))) continue;
		char* q = w + 4;
		while (*q == ' ') ++q;
		if (*q < '1' || *q > '9' || isdigit((unsigned char) q[1])) continue;
		++q;
		if (paren) {
			while (*q && *q != ')' && *q != ']') ++q;
			if (*q) ++q;
		} else if (*q && *q != ' ') {
			continue;
		}
		/* (with the dash or the comma before it) */
		while (p > name && (p[-1] == ' ' || p[-1] == '-' || p[-1] == ',')) --p;
		if (p == name) return; /* (nothing else in the name) */
		if (*q && *q != ' ') *p++ = ' ';
		memmove(p, q, strlen(q) + 1);
		return;
	}
}

/* ---------------------------------------------------------------- <game>.discs */

static void base_of(const char* path, char* out, size_t n) {
	const char* slash = strrchr(path, '/');
	snprintf(out, n, "%s", slash ? slash + 1 : path);
	char* dot = strrchr(out, '.');
	if (dot) *dot = 0;
}

static void kept_path(const Config* cfg, const DiscSet* s, char* out, size_t n) {
	char base[256];
	base_of(discset_lead(s), base, sizeof(base));
	snprintf(out, n, "%s/%s.discs", cfg->stateDir, base);
}

static const char keptHeader[] = "# written by RetroDS for a game on more than one disc: the disc in the drive, its VMU card";

static bool kept_get(const Config* cfg, const DiscSet* s, const char* key, char* out, size_t n) {
	char f[1100];
	kept_path(cfg, s, f, sizeof(f));
	return kv_get(f, key, out, n);
}

static void kept_set(const Config* cfg, const DiscSet* s, const char* key, const char* val) {
	char f[1100];
	kept_path(cfg, s, f, sizeof(f));
	if (!kv_set(f, key, val, keptHeader)) fprintf(stderr, "discs: couldn't write %s\n", f);
}

int discset_in(const Config* cfg, const DiscSet* s) {
	char v[24];
	int d = kept_get(cfg, s, "in", v, sizeof(v)) ? atoi(v) : 0;
	return d >= 1 && d <= DISC_SET_MAX && s->path[d - 1][0] ? d : discset_disc(s, discset_lead(s));
}

void discset_set_in(const Config* cfg, const DiscSet* s, int disc) {
	char v[24], was[24];
	snprintf(v, sizeof(v), "%d", disc);
	if (kept_get(cfg, s, "in", was, sizeof(was)) && !strcmp(was, v)) return;
	kept_set(cfg, s, "in", v);
}

/* ---------------------------------------------------------------- its VMU card */

static uint8_t* read_card(const char* path, size_t* len) {
	FILE* f = fopen(path, "rb");
	if (!f) return NULL;
	uint8_t* b = malloc(VMU_CARD_BYTES + 1);
	*len = b ? fread(b, 1, VMU_CARD_BYTES + 1, f) : 0;
	fclose(f);
	return b;
}

void discset_cards(const Config* cfg, const DiscSet* s, DiscCards* out) {
	memset(out, 0, sizeof(*out));
	uint8_t* data[DISC_SET_MAX] = { NULL };
	VmuCard* c = malloc(sizeof(*c));
	for (int k = 0; k < DISC_SET_MAX; ++k) {
		if (!s->path[k][0]) continue;
		DiscCard* d = &out->card[out->n];
		snprintf(d->dir, sizeof(d->dir), "%s", cfg->saveDir[0] ? cfg->saveDir : s->path[k]);
		char* slash = strrchr(d->dir, '/');
		if (!cfg->saveDir[0]) {
			if (slash) *slash = 0;
			else snprintf(d->dir, sizeof(d->dir), ".");
		}
		bool dup = false;
		for (int i = 0; i < out->n && !dup; ++i) dup = !strcmp(out->card[i].dir, d->dir);
		if (dup) continue;
		d->disc = k + 1, d->saves = -1;
		char path[1100];
		snprintf(path, sizeof(path), "%s/%s", d->dir, s->card);
		size_t len = 0;
		data[out->n] = read_card(path, &len);
		if (data[out->n] && c) {
			vmucard_read(data[out->n], len, c);
			if (c->ok) d->saves = c->count, d->newest = vmucard_newest(c);
		}
		++out->n;
	}
	/* the one chosen; else the only one with saves; else the first there is; else the first disc's */
	char chosen[1024];
	bool has = kept_get(cfg, s, "card", chosen, sizeof(chosen));
	int with = 0, first = -1, any = -1;
	bool same = true;
	out->use = -1;
	for (int i = 0; i < out->n; ++i) {
		if (has && data[i] && !strcmp(chosen, out->card[i].dir)) out->use = i;
		if (data[i] && any < 0) any = i;
		if (out->card[i].saves <= 0) continue;
		if (first >= 0 && memcmp(data[first], data[i], VMU_CARD_BYTES)) same = false;
		if (first < 0) first = i;
		++with;
	}
	if (out->use < 0) {
		out->use = first >= 0 ? first : any >= 0 ? any : 0;
		out->ask = with > 1 && !same;
	}
	for (int i = 0; i < DISC_SET_MAX; ++i) free(data[i]);
	free(c);
}

/* "Dec 19", with the year when it isn't this one's */
static void day(long long date, char* out, size_t n) {
	static const char* const mon[12] = { N_("Jan"), N_("Feb"), N_("Mar"), N_("Apr"), N_("May"), N_("Jun"), N_("Jul"), N_("Aug"), N_("Sep"), N_("Oct"), N_("Nov"), N_("Dec") };
	int y = (int) (date / 10000000000LL), m = (int) (date / 100000000 % 100), d = (int) (date / 1000000 % 100);
	time_t now = gamepage_now();
	struct tm t;
	localtime_r(&now, &t);
	if (m < 1 || m > 12) snprintf(out, n, "%s", tr("No date"));
	else if (y == t.tm_year + 1900) snprintf(out, n, "%s %d", tr(mon[m - 1]), d);
	else snprintf(out, n, "%s %d, %d", tr(mon[m - 1]), d, y);
}

bool discset_ask_card(const Config* cfg, const DiscSet* s, DiscCards* cards, const char* name, void (*behind)(int scr), void (*other)(int scr)) {
	/* (the ones with saves: the two newest, should three discs each have one) */
	int at[DISC_SET_MAX], n = 0;
	for (int i = 0; i < cards->n; ++i) {
		if (cards->card[i].saves <= 0) continue;
		int k = n++;
		while (k > 0 && cards->card[at[k - 1]].newest < cards->card[i].newest) at[k] = at[k - 1], --k;
		at[k] = i;
	}
	if (n < 2) return true;
	if (at[0] > at[1]) {
		int t = at[0];
		at[0] = at[1], at[1] = t;
	}
	PageAsk a = { .title = tr("Choose VMU card"), .about = name, .n = 3,
	              .why = tr("Two of its discs have a VMU card with saves. A game uses one card for all its discs, as on the console. Which one should it use?"),
	              .note = tr("The other card stays where it is, unchanged. VMU Manager shows both, to copy saves across or to use the other one.") };
	for (int k = 0; k < 2; ++k) {
		const DiscCard* c = &cards->card[at[k]];
		char disc[40], date[40];
		snprintf(a.key[k], sizeof(a.key[k]), tr("%s's card"), discset_name(s, c->disc, disc, sizeof(disc)));
		day(c->newest, date, sizeof(date));
		if (c->saves == 1) snprintf(a.under[k], sizeof(a.under[k]), tr("1 save, %s"), date);
		else snprintf(a.under[k], sizeof(a.under[k]), tr("%d saves, the newest %s"), c->saves, date);
	}
	snprintf(a.key[2], sizeof(a.key[2]), "%s", tr("Not now"));
	int k = page_ask(&a, behind, other);
	if (k != 0 && k != 1) return false;
	cards->use = at[k], cards->ask = false;
	discset_use_card(cfg, s, cards->card[at[k]].dir);
	return true;
}

void discset_use_card(const Config* cfg, const DiscSet* s, const char* dir) {
	kept_set(cfg, s, "card", dir);
	fprintf(stderr, "discs: %s uses the card in %s\n", s->product, dir);
}

bool discset_keep_card(const Config* cfg, const char* cardPath, const char* product, const char* date) {
	size_t len = 0;
	uint8_t* now = read_card(cardPath, &len);
	VmuCard* c = malloc(sizeof(*c));
	char id[16], dir[1100], key[24], kept[1200];
	if (now && c) vmucard_read(now, len, c);
	if (!now || !c || !c->ok || !c->count || !vmucard_pro_id(product, date, id, sizeof(id))) {
		free(now), free(c);
		return false; /* (nothing saved on it) */
	}
	free(c);
	snprintf(key, sizeof(key), "%s-1", id);
	snprintf(dir, sizeof(dir), "%s/vmu-sync/backups", cfg->stateDir);
	snprintf(kept, sizeof(kept), "%s/%s", dir, key);
	bool there = false;
	DIR* d = opendir(kept);
	struct dirent* e;
	while (d && !there && (e = readdir(d))) {
		const char* dot = strrchr(e->d_name, '.');
		if (!dot || strcmp(dot, ".vmu")) continue;
		char f[1500];
		snprintf(f, sizeof(f), "%s/%s", kept, e->d_name);
		size_t n = 0;
		uint8_t* b = read_card(f, &n);
		there = b && n == len && !memcmp(b, now, len);
		free(b);
	}
	if (d) closedir(d);
	bool ok = false;
	if (!there) {
		mkdirs(dir);
		ok = vmusync_backup(dir, key, VMUSYNC_STATE, now, len, time(NULL), VMUSYNC_KEEP);
		fprintf(stderr, "vmu: the card before a state's %s: %s\n", ok ? "is kept" : "COULDN'T BE KEPT", kept);
	}
	free(now);
	return ok;
}

/* ---------------------------------------------------------------- a later disc's own states and settings */

bool discset_continue(const Config* cfg, const char* path, char* state, size_t n, time_t* when) {
	GamePaths* p = malloc(sizeof(*p));
	if (!p) return false;
	game_paths(cfg, path, p);
	struct stat st;
	bool found = false;
	*when = 0;
	if (cfg->autoSave) {
		found = !stat(p->autoState, &st);
		if (found) *when = st.st_mtime, snprintf(state, n, "%s", p->autoState);
	}
	for (int i = 0; i < 10 && !cfg->autoSave; ++i)
		if (!stat(p->slot[i], &st) && (!found || st.st_mtime > *when)) found = true, *when = st.st_mtime, snprintf(state, n, "%s", p->slot[i]);
	free(p);
	return found;
}

bool discset_played(const Config* cfg, const char* path, time_t* when) {
	char base[256], file[1300], v[40], state[1024];
	base_of(path, base, sizeof(base));
	snprintf(file, sizeof(file), "%s/%s.played", cfg->stateDir, base);
	long long last = kv_get(file, "last", v, sizeof(v)) ? atoll(v) : 0;
	*when = (time_t) last;
	return last > 0 || discset_continue(cfg, path, state, sizeof(state), when);
}

int discset_start(const Config* cfg, const DiscSet* s) {
	char state[1024] = "";
	time_t when;
	uint32_t crc;
	if (cfg->loadState[0]) snprintf(state, sizeof(state), "%.1023s", cfg->loadState);
	else if (cfg->autoLoad) discset_continue(cfg, discset_lead(s), state, sizeof(state), &when);
	if (state[0] && emu_state_file_rom_crc(state, &crc))
		for (int k = 0; k < s->of && k < DISC_SET_MAX; ++k)
			if (s->path[k][0] && discset_crc(s, k + 1) == crc) return k + 1;
	return discset_in(cfg, s);
}

/* a state and what's beside it (its RetroAchievements progress, its picture) under another name: never over one that's there */
static bool state_move(const char* from, const char* to) {
	if (file_exists(to) || rename(from, to)) return false;
	static const char* const beside[] = { ".ra", ".png" };
	for (int i = 0; i < 2; ++i) {
		char a[1100], b[1100];
		snprintf(a, sizeof(a), "%s%s", from, beside[i]);
		snprintf(b, sizeof(b), "%s%s", to, beside[i]);
		if (file_exists(a) && !file_exists(b)) rename(a, b);
	}
	fprintf(stderr, "discs: state %s -> %s\n", from, to);
	return true;
}

static int free_slot(const GamePaths* g) {
	for (int i = 0; i < 10; ++i)
		if (!file_exists(g->slot[i])) return i;
	return -1;
}

int stbi_write_png(char const* filename, int w, int h, int comp, const void* data, int stride_in_bytes); /* image_write.c, third party */
/* a quit save into slot k, with the picture kept for the list as the slot's */
static bool quit_to_slot(const char* autoState, const char* thumb, const GamePaths* g, int k) {
	if (k < 0 || !state_move(autoState, g->slot[k])) return false;
	char png[1100];
	snprintf(png, sizeof(png), "%s.png", g->slot[k]);
	SDL_Surface* s = file_exists(png) ? NULL : SDL_LoadBMP(thumb);
	SDL_Surface* rgba = s ? SDL_ConvertSurfaceFormat(s, SDL_PIXELFORMAT_RGBA32, 0) : NULL;
	if (rgba) stbi_write_png(png, rgba->w, rgba->h, 4, rgba->pixels, rgba->pitch);
	SDL_FreeSurface(rgba);
	SDL_FreeSurface(s);
	return true;
}

/* one later disc's (o) brought to the game's (g): how many of its states stay where they are */
static int adopt(const GamePaths* g, const GamePaths* o) {
	int left = 0;
	/* (first the ones whose own number is free, then the rest where there's room) */
	for (int i = 0; i < 10; ++i)
		if (file_exists(o->slot[i]) && !file_exists(g->slot[i])) state_move(o->slot[i], g->slot[i]);
	for (int i = 0; i < 10; ++i) {
		if (!file_exists(o->slot[i])) continue;
		int k = free_slot(g);
		left += k < 0 || !state_move(o->slot[i], g->slot[k]);
	}
	if (file_exists(o->quick) && !state_move(o->quick, g->quick)) {
		int k = free_slot(g);
		left += k < 0 || !state_move(o->quick, g->slot[k]);
	}
	struct stat so, sg;
	if (!stat(o->autoState, &so)) {
		bool have = !stat(g->autoState, &sg);
		if (have && sg.st_mtime >= so.st_mtime) {
			left += !quit_to_slot(o->autoState, o->thumb, g, free_slot(g));
		} else if (!have || quit_to_slot(g->autoState, g->thumb, g, free_slot(g))) {
			if (state_move(o->autoState, g->autoState)) {
				/* (the list's pictures are the quit save's: the ones there go with the state they were of) */
				if (rename(o->thumb, g->thumb)) remove(g->thumb);
				if (rename(o->mapThumb, g->mapThumb)) remove(g->mapThumb);
			}
		} else {
			++left; /* (no slot for the older one: Continue stays as it is) */
		}
	}
	return left;
}

/* the settings o's file has and g's doesn't, added to g's; o's is left as it is */
static void adopt_settings(const char* g, const char* o) {
	FILE* f = fopen(o, "r");
	if (!f) return;
	char line[1200], key[80], val[1024], have[1024];
	int n = 0;
	while (fgets(line, sizeof(line), f)) {
		if (line[0] == '#' || sscanf(line, " %79[A-Za-z0-9_] = %1023[^\r\n]", key, val) != 2) continue;
		if (kv_get(g, key, have, sizeof(have))) continue;
		n += kv_set(g, key, val, "# this game's own settings: they win over the ones for all games");
	}
	fclose(f);
	if (n) fprintf(stderr, "discs: %d setting(s) from %s\n", n, o);
}

/* how long it was played, added to the game's */
static void adopt_played(const Config* cfg, const GamePaths* g, const GamePaths* o) {
	char a[1100], b[1100], v[40];
	snprintf(a, sizeof(a), "%s/%s.played", cfg->stateDir, g->base);
	snprintf(b, sizeof(b), "%s/%s.played", cfg->stateDir, o->base);
	long os = kv_get(b, "seconds", v, sizeof(v)) ? atol(v) : 0, gs = kv_get(a, "seconds", v, sizeof(v)) ? atol(v) : 0;
	long long ol = kv_get(b, "last", v, sizeof(v)) ? atoll(v) : 0, gl = kv_get(a, "last", v, sizeof(v)) ? atoll(v) : 0;
	if (!os && !ol) return;
	static const char header[] = "# written by RetroDS as the game closes: its play time, and its achievements for its page in the game list";
	snprintf(v, sizeof(v), "%ld", os + gs);
	kv_set(a, "seconds", v, header);
	snprintf(v, sizeof(v), "%lld", ol > gl ? ol : gl);
	kv_set(a, "last", v, header);
}

int discset_adopt(const Config* cfg, const DiscSet* s) {
	const char* lead = discset_lead(s);
	int first = discset_disc(s, lead), left = 0;
	GamePaths* g = malloc(2 * sizeof(*g));
	if (!g) return 0;
	GamePaths* o = g + 1;
	game_paths(cfg, lead, g);
	for (int k = first; k < DISC_SET_MAX; ++k) {
		if (!s->path[k][0]) continue;
		game_paths(cfg, s->path[k], o);
		if (!strcmp(g->base, o->base)) continue; /* (the same file name in another folder: the same states already) */
		if (!s->names) left += adopt(g, o);
		/* (once: a setting the player takes away again later stays away) */
		char key[24], v[256];
		snprintf(key, sizeof(key), "joined%d", k + 1);
		if (kept_get(cfg, s, key, v, sizeof(v)) && !strcmp(v, o->base)) continue;
		char theirs[1100];
		snprintf(theirs, sizeof(theirs), "%s/%s.cfg", cfg->stateDir, o->base);
		adopt_settings(g->settings, theirs);
		if (!s->names) adopt_played(cfg, g, o);
		kept_set(cfg, s, key, o->base);
	}
	free(g);
	char v[24];
	if (left && kept_get(cfg, s, "said", v, sizeof(v)) && atoi(v) == left) return 0;
	if (left) {
		snprintf(v, sizeof(v), "%d", left);
		kept_set(cfg, s, "said", v);
		fprintf(stderr, "discs: %d state(s) of %s's later discs stay as they are: no slot free\n", left, s->product);
	}
	return left;
}
