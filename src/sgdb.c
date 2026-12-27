/* SteamGridDB (issue #37): see sgdb.h. The API (v2, steamgriddb.com/api/v2,
 * its OpenAPI description at steamgriddb.com/static/openapi.yml): a search
 * by name (/search/autocomplete/NAME) gives games; /heroes/game/ID and
 * /logos/game/ID give each picture's url and thumb on SteamGridDB's CDN,
 * filtered to still pictures RetroDS can read (heroes PNG or JPEG, logos
 * PNG or WebP) without nsfw, humor or epilepsy tags. Only the API calls
 * carry the key: the CDN's downloads don't. */
#include "sgdb.h"
#include "secret.h"

#include "http.h"
#include "i18n.h"
#include "paths.h"
#include "ui.h"

#include <ctype.h>
#include <errno.h>
#include <fcntl.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

#ifndef RETRODS_VERSION
#define RETRODS_VERSION "dev"
#endif

#define API "https://www.steamgriddb.com/api/v2"
#define UA "RetroDS/" RETRODS_VERSION
/* a game SteamGridDB didn't find is looked up again after this long */
#define RETRY_SECONDS (7 * 24 * 3600)
/* pictures are kept at most this size (heroes are 1920 x 620 or twice that) */
#define HERO_MAX_W 1920
#define LOGO_MAX_W 1024
#define LOGO_MAX_H 512

SDL_Surface* image_load(const char* path); /* image.c */
int stbi_write_png(char const* filename, int w, int h, int comp, const void* data, int stride_in_bytes); /* (logo.c) */
int stbi_write_jpg(char const* filename, int w, int h, int comp, const void* data, int quality);

static pthread_mutex_t L = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t wake = PTHREAD_COND_INITIALIZER;
static char dir[1100];      /* <state_dir>/steamgriddb */
static char key[80];        /* (never logged) */
static bool keyFromCfg;
static bool keyBad;         /* refused: nothing more is asked until it changes */
static char problem[200];
static unsigned gen;

static void bump(void) {
	__atomic_add_fetch(&gen, 1, __ATOMIC_RELAXED);
}

unsigned sgdb_generation(void) {
	return __atomic_load_n(&gen, __ATOMIC_RELAXED);
}

static bool key_ok(const char* k) {
	size_t n = strlen(k);
	if (n < 8 || n >= sizeof(key)) return false;
	for (size_t i = 0; i < n; ++i)
		if (!isalnum((unsigned char) k[i])) return false;
	return true;
}

static void key_path(char* out, size_t n) {
	snprintf(out, n, "%s/key.cfg", dir);
}

static void forget_asked(void);

void sgdb_init(const Config* cfg) {
	pthread_mutex_lock(&L);
	snprintf(dir, sizeof(dir), "%s/steamgriddb", cfg->stateDir);
	char was[sizeof(key)];
	snprintf(was, sizeof(was), "%s", key);
	key[0] = 0;
	keyFromCfg = false;
	if (cfg->sgdbKey[0]) {
		if (key_ok(cfg->sgdbKey)) snprintf(key, sizeof(key), "%s", cfg->sgdbKey), keyFromCfg = true;
		else fprintf(stderr, "sgdb: steamgriddb_key isn't a key (letters and digits): not used\n");
	}
	if (!key[0]) {
		char path[1200], text[400];
		key_path(path, sizeof(path));
		if (secret_read("steamgriddb-key", path, text, sizeof(text))) {
			for (char *sp = NULL, *line = strtok_r(text, "\r\n", &sp); line; line = strtok_r(NULL, "\r\n", &sp))
				if (!strncmp(line, "key = ", 6) && key_ok(line + 6)) snprintf(key, sizeof(key), "%.79s", line + 6);
		}
		memset(text, 0, sizeof(text));
	}
	if (strcmp(was, key)) keyBad = false, problem[0] = 0, forget_asked();
	memset(was, 0, sizeof(was));
	pthread_mutex_unlock(&L);
}

void sgdb_take_config_key(Config* cfg) {
	if (!cfg->sgdbKey[0] || !cfg->sgdbKeyFrom[0] || !key_ok(cfg->sgdbKey)) return;
	char path[1200], text[300];
	pthread_mutex_lock(&L);
	snprintf(dir, sizeof(dir), "%s/steamgriddb", cfg->stateDir);
	mkdirs(dir);
	key_path(path, sizeof(path));
	pthread_mutex_unlock(&L);
	snprintf(text, sizeof(text), "# SteamGridDB API key (steamgriddb.com: your profile > Preferences > API), entered in Settings\nkey = %s\n", cfg->sgdbKey);
	bool ok = secret_write("steamgriddb-key", path, text);
	memset(text, 0, sizeof(text));
	if (!ok) return; /* (left in retrods.cfg, and used from there) */
	static const char* const keys[] = { "steamgriddb_key" };
	config_kv_remove(cfg->sgdbKeyFrom, 1, keys);
	fprintf(stderr, "sgdb: steamgriddb_key moved out of %s into RetroDS's own storage\n", cfg->sgdbKeyFrom);
	memset(cfg->sgdbKey, 0, sizeof(cfg->sgdbKey));
	cfg->sgdbKeyFrom[0] = 0;
}

bool sgdb_has_key(void) {
	pthread_mutex_lock(&L);
	bool k = key[0] != 0;
	pthread_mutex_unlock(&L);
	return k;
}

bool sgdb_key_from_config(void) {
	return keyFromCfg;
}

bool sgdb_active(const Config* cfg) {
	return cfg->sgdbOn && sgdb_has_key();
}

bool sgdb_set_key(const char* k) {
	if (k[0] && !key_ok(k)) return false;
	char path[1200];
	pthread_mutex_lock(&L);
	mkdirs(dir);
	key_path(path, sizeof(path));
	bool ok = true;
	if (!k[0]) {
		ok = secret_write("steamgriddb-key", path, "");
	} else {
		char text[300];
		snprintf(text, sizeof(text), "# SteamGridDB API key (steamgriddb.com: your profile > Preferences > API), entered in Settings\nkey = %s\n", k);
		ok = secret_write("steamgriddb-key", path, text);
		memset(text, 0, sizeof(text));
	}
	if (ok && !keyFromCfg) {
		snprintf(key, sizeof(key), "%s", k);
		keyBad = false, problem[0] = 0;
		forget_asked();
	}
	pthread_mutex_unlock(&L);
	fprintf(stderr, "sgdb: API key %s\n", !ok ? "not saved" : k[0] ? "saved" : "forgotten");
	bump();
	return ok;
}

void sgdb_problem(char* out, size_t n) {
	pthread_mutex_lock(&L);
	snprintf(out, n, "%s", problem);
	pthread_mutex_unlock(&L);
}

static void set_problem(const char* s) {
	pthread_mutex_lock(&L);
	snprintf(problem, sizeof(problem), "%s", s);
	pthread_mutex_unlock(&L);
	bump();
}

/* ---------------------------------------------------------------- names */

static void norm(const char* s, char* out, size_t n) {
	size_t o = 0;
	for (; *s && o + 1 < n; ++s)
		if (isalnum((unsigned char) *s)) out[o++] = (char) tolower((unsigned char) *s);
	out[o] = 0;
}

void sgdb_query_name(const char* listName, const char* title, bool snes, char* out, size_t n) {
	if (title && title[0]) {
		snprintf(out, n, "%s", title);
		return;
	}
	char s[256];
	size_t o = 0;
	int depth = 0;
	for (const char* p = listName; *p && o + 1 < sizeof(s); ++p) {
		/* (USA), [!], (Rev 1): left out */
		if (*p == '(' || *p == '[') ++depth;
		else if ((*p == ')' || *p == ']') && depth) --depth;
		else if (!depth) s[o++] = *p;
	}
	s[o] = 0;
	while (o && isspace((unsigned char) s[o - 1])) s[--o] = 0;
	/* "Legend of Zelda, The - A Link to the Past": "The Legend of Zelda - A Link to the Past" */
	char* the = strstr(s, ", The");
	if (the && (the[5] == 0 || the[5] == ' ' || the[5] == ':')) {
		char rest[256];
		snprintf(rest, sizeof(rest), "%s", the + 5);
		*the = 0;
		snprintf(out, n, "The %s%s", s, rest);
	} else {
		snprintf(out, n, "%s", s);
	}
	if (snes) {
		/* (the Super Nintendo's Final Fantasy II and III, as SteamGridDB knows them) */
		if (!strcmp(out, "Final Fantasy III")) snprintf(out, n, "Final Fantasy VI");
		else if (!strcmp(out, "Final Fantasy II")) snprintf(out, n, "Final Fantasy IV");
	}
}

/* ---------------------------------------------------------------- JSON
 * Just enough for the API's answers: {"success": .., "data": [ {..}, .. ]},
 * each item's own fields read, the rest skipped. */

typedef struct {
	int id, w, h, year;
	bool verified;
	char name[128], url[400], thumb[400], style[16], mime[24], author[48];
} Item;

typedef struct { const char* p; } Js;

static void js_ws(Js* j) {
	while (*j->p && isspace((unsigned char) *j->p)) ++j->p;
}

static bool js_str(Js* j, char* out, size_t n) {
	js_ws(j);
	if (*j->p != '"') return false;
	++j->p;
	size_t o = 0;
	while (*j->p && *j->p != '"') {
		unsigned c = (unsigned char) *j->p++;
		if (c == '\\') {
			char e = *j->p++;
			if (!e) return false;
			if (e == 'u') {
				unsigned u = 0;
				for (int i = 0; i < 4; ++i) {
					char h = *j->p++;
					if (!isxdigit((unsigned char) h)) return false;
					u = u * 16 + (unsigned) (isdigit((unsigned char) h) ? h - '0' : tolower((unsigned char) h) - 'a' + 10);
				}
				if (u >= 0xD800 && u < 0xDC00 && j->p[0] == '\\' && j->p[1] == 'u') {
					unsigned lo = 0;
					const char* q = j->p + 2;
					for (int i = 0; i < 4 && isxdigit((unsigned char) q[i]); ++i)
						lo = lo * 16 + (unsigned) (isdigit((unsigned char) q[i]) ? q[i] - '0' : tolower((unsigned char) q[i]) - 'a' + 10);
					if (lo >= 0xDC00 && lo < 0xE000) u = 0x10000 + ((u - 0xD800) << 10) + (lo - 0xDC00), j->p += 6;
				}
				char b[4];
				int k = u < 0x80 ? (b[0] = (char) u, 1)
				      : u < 0x800 ? (b[0] = (char) (0xC0 | u >> 6), b[1] = (char) (0x80 | (u & 63)), 2)
				      : u < 0x10000 ? (b[0] = (char) (0xE0 | u >> 12), b[1] = (char) (0x80 | (u >> 6 & 63)), b[2] = (char) (0x80 | (u & 63)), 3)
				      : (b[0] = (char) (0xF0 | u >> 18), b[1] = (char) (0x80 | (u >> 12 & 63)), b[2] = (char) (0x80 | (u >> 6 & 63)), b[3] = (char) (0x80 | (u & 63)), 4);
				for (int i = 0; i < k; ++i)
					if (out && o + 1 < n) out[o++] = b[i];
				continue;
			}
			c = e == 'n' ? '\n' : e == 't' ? '\t' : e == 'r' ? '\r' : e == 'b' ? '\b' : e == 'f' ? '\f' : (unsigned char) e;
		}
		if (out && o + 1 < n) out[o++] = (char) c;
	}
	if (*j->p != '"') return false;
	++j->p;
	if (out && n) out[o] = 0;
	return true;
}

static bool js_skip(Js* j);

static bool js_skip_container(Js* j, char close) {
	++j->p;
	for (;;) {
		js_ws(j);
		if (*j->p == close) {
			++j->p;
			return true;
		}
		if (close == '}') {
			if (!js_str(j, NULL, 0)) return false;
			js_ws(j);
			if (*j->p++ != ':') return false;
		}
		if (!js_skip(j)) return false;
		js_ws(j);
		if (*j->p == ',') ++j->p;
		else if (*j->p != close) return false;
	}
}

static bool js_skip(Js* j) {
	js_ws(j);
	char c = *j->p;
	if (c == '"') return js_str(j, NULL, 0);
	if (c == '{') return js_skip_container(j, '}');
	if (c == '[') return js_skip_container(j, ']');
	if (!c) return false;
	while (*j->p && !strchr(",}] \t\r\n", *j->p)) ++j->p; /* a number, true, false, null */
	return true;
}

static bool js_scalar(Js* j, char* out, size_t n) {
	js_ws(j);
	if (*j->p == '"') return js_str(j, out, n);
	const char* s = j->p;
	if (!js_skip(j)) return false;
	snprintf(out, n, "%.*s", (int) (j->p - s), s);
	return true;
}

/* one item of "data" */
static bool js_item(Js* j, Item* it) {
	memset(it, 0, sizeof(*it));
	js_ws(j);
	if (*j->p != '{') return js_skip(j);
	++j->p;
	for (;;) {
		js_ws(j);
		if (*j->p == '}') {
			++j->p;
			return true;
		}
		char k[32], v[400];
		if (!js_str(j, k, sizeof(k))) return false;
		js_ws(j);
		if (*j->p++ != ':') return false;
		js_ws(j);
		if (!strcmp(k, "author") && *j->p == '{') {
			/* {"name": ..., "steam64": ..., "avatar": ...} */
			++j->p;
			for (;;) {
				js_ws(j);
				if (*j->p == '}') {
					++j->p;
					break;
				}
				char ak[32];
				if (!js_str(j, ak, sizeof(ak))) return false;
				js_ws(j);
				if (*j->p++ != ':') return false;
				if (!strcmp(ak, "name")) {
					if (!js_scalar(j, it->author, sizeof(it->author))) return false;
				} else if (!js_skip(j)) {
					return false;
				}
				js_ws(j);
				if (*j->p == ',') ++j->p;
			}
		} else if (*j->p == '{' || *j->p == '[') {
			if (!js_skip(j)) return false;
		} else {
			if (!js_scalar(j, v, sizeof(v))) return false;
			if (!strcmp(k, "id")) it->id = atoi(v);
			else if (!strcmp(k, "name")) snprintf(it->name, sizeof(it->name), "%.127s", v);
			else if (!strcmp(k, "url")) snprintf(it->url, sizeof(it->url), "%s", v);
			else if (!strcmp(k, "thumb")) snprintf(it->thumb, sizeof(it->thumb), "%s", v);
			else if (!strcmp(k, "width")) it->w = atoi(v);
			else if (!strcmp(k, "height")) it->h = atoi(v);
			else if (!strcmp(k, "style")) snprintf(it->style, sizeof(it->style), "%.15s", v);
			else if (!strcmp(k, "mime")) snprintf(it->mime, sizeof(it->mime), "%.23s", v);
			else if (!strcmp(k, "verified")) it->verified = !strcmp(v, "true");
			else if (!strcmp(k, "release_date")) {
				time_t t = (time_t) atoll(v);
				struct tm tm;
				if (t > 0 && gmtime_r(&t, &tm)) it->year = tm.tm_year + 1900;
			}
		}
		js_ws(j);
		if (*j->p == ',') ++j->p;
		else if (*j->p != '}') return false;
	}
}

/* The items of an answer's "data" (up to max); -1 if it isn't one. */
static int js_items(const char* body, Item* out, int max) {
	Js j = { body };
	js_ws(&j);
	if (*j.p != '{') return -1;
	++j.p;
	int n = -1;
	for (;;) {
		js_ws(&j);
		if (*j.p == '}' || !*j.p) break;
		char k[32];
		if (!js_str(&j, k, sizeof(k))) return -1;
		js_ws(&j);
		if (*j.p++ != ':') return -1;
		js_ws(&j);
		if (!strcmp(k, "data") && *j.p == '[') {
			++j.p;
			n = 0;
			for (;;) {
				js_ws(&j);
				if (*j.p == ']') {
					++j.p;
					break;
				}
				Item it;
				if (!js_item(&j, &it)) return -1;
				if (n < max) out[n++] = it;
				js_ws(&j);
				if (*j.p == ',') ++j.p;
				else if (*j.p != ']') return -1;
			}
		} else if (!js_skip(&j)) {
			return -1;
		}
		js_ws(&j);
		if (*j.p == ',') ++j.p;
	}
	return n;
}

/* ---------------------------------------------------------------- the per-game record */

typedef struct {
	int game;     /* SteamGridDB's game id; 0 none found */
	char name[128];
	int pick[SGDB_KINDS]; /* the picture's id; 0 none found, -1 the player chose none */
	long long tried; /* when the automatic match last ran */
} Rec;

static void game_dir(const char* code, char* out, size_t n) {
	snprintf(out, n, "%s/%s", dir, code);
}

static bool rec_read(const char* code, Rec* r) {
	memset(r, 0, sizeof(*r));
	char path[1300], line[300];
	game_dir(code, path, sizeof(path) - 12);
	strcat(path, "/art.cfg");
	FILE* f = fopen(path, "r");
	if (!f) return false;
	while (fgets(line, sizeof(line), f)) {
		line[strcspn(line, "\r\n")] = 0;
		if (!strncmp(line, "game = ", 7)) r->game = atoi(line + 7);
		else if (!strncmp(line, "name = ", 7)) snprintf(r->name, sizeof(r->name), "%.127s", line + 7);
		else if (!strncmp(line, "hero = ", 7)) r->pick[SGDB_HEROES] = atoi(line + 7);
		else if (!strncmp(line, "logo = ", 7)) r->pick[SGDB_LOGOS] = atoi(line + 7);
		else if (!strncmp(line, "tried = ", 8)) r->tried = atoll(line + 8);
	}
	fclose(f);
	return true;
}

static void rec_write(const char* code, const Rec* r) {
	char d[1200], path[1300], tmp[1310];
	game_dir(code, d, sizeof(d));
	mkdirs(d);
	snprintf(path, sizeof(path), "%s/art.cfg", d);
	snprintf(tmp, sizeof(tmp), "%s.part", path);
	FILE* f = fopen(tmp, "w");
	if (!f) return;
	fprintf(f, "# SteamGridDB art for this game (RetroDS): the game and pictures chosen\n"
	           "game = %d\nname = %s\nhero = %d\nlogo = %d\ntried = %lld\n",
	        r->game, r->name, r->pick[SGDB_HEROES], r->pick[SGDB_LOGOS], r->tried);
	if (fclose(f) == 0) rename(tmp, path);
}

/* a game's hero or logo: hero.png, .jpg or .webp (kept as SteamGridDB gave
 * it when it's no bigger than RetroDS shows it), the same for logo */
static const char* const baseName[SGDB_KINDS] = { "hero", "logo" };
static const char* const exts[] = { "png", "jpg", "webp" };
#define N_EXTS 3

static bool art_file(const char* code, int kind, char* out, size_t n) {
	char d[1200];
	pthread_mutex_lock(&L);
	game_dir(code, d, sizeof(d));
	pthread_mutex_unlock(&L);
	for (int e = 0; e < N_EXTS; ++e) {
		snprintf(out, n, "%s/%s.%s", d, baseName[kind], exts[e]);
		struct stat st;
		if (stat(out, &st) == 0 && st.st_size > 0) return true;
	}
	return false;
}

/* ---- what the worker is doing, for the player (sgdb_progress) */
enum { PR_NONE, PR_SEARCH, PR_LIST, PR_DOWNLOAD, PR_SAVE };
static int progStage, progKind;
static char progCode[16], progPart[1310];
static Uint32 progSince;

static void progress(const char* code, int stage, int kind, const char* part) {
	pthread_mutex_lock(&L);
	snprintf(progCode, sizeof(progCode), "%s", code ? code : "");
	progStage = stage, progKind = kind;
	snprintf(progPart, sizeof(progPart), "%s", part ? part : "");
	progSince = SDL_GetTicks();
	pthread_mutex_unlock(&L);
	bump();
}

bool sgdb_progress(const char* code, char* out, size_t n) {
	pthread_mutex_lock(&L);
	int stage = progStage, kind = progKind;
	bool mine = stage != PR_NONE && !strcmp(progCode, code);
	char part[1310];
	snprintf(part, sizeof(part), "%s", progPart);
	Uint32 secs = (SDL_GetTicks() - progSince) / 1000;
	pthread_mutex_unlock(&L);
	if (!mine) return false;
	const char* what = kind == SGDB_HEROES ? tr("the hero") : tr("the logo");
	if (stage == PR_SEARCH) snprintf(out, n, "%s", tr("Looking for the game on SteamGridDB..."));
	else if (stage == PR_LIST) snprintf(out, n, "%s", tr("Looking for its art..."));
	else if (stage == PR_SAVE) snprintf(out, n, tr("Saving %s..."), what);
	else {
		struct stat st;
		long long got = part[0] && stat(part, &st) == 0 ? (long long) st.st_size : 0;
		char size[32];
		if (got >= 1 << 20) snprintf(size, sizeof(size), "%.1f MB", got / 1048576.0);
		else snprintf(size, sizeof(size), "%lld KB", got / 1024);
		snprintf(out, n, tr("Downloading %s: %s"), what, size);
	}
	if (secs >= 2) {
		size_t k = strlen(out);
		snprintf(out + k, n - k, " (%u s)", secs);
	}
	return true;
}

bool sgdb_hero_file(const char* code, char* out, size_t n) {
	return art_file(code, SGDB_HEROES, out, n);
}

bool sgdb_logo_file(const char* code, char* out, size_t n) {
	return art_file(code, SGDB_LOGOS, out, n);
}

bool sgdb_game_of(const char* code, int* id, char* name, size_t n) {
	Rec r;
	if (!rec_read(code, &r) || r.game <= 0) return false;
	if (id) *id = r.game;
	if (name) snprintf(name, n, "%s", r.name);
	return true;
}

int sgdb_chosen(const char* code, int kind) {
	Rec r;
	rec_read(code, &r);
	return r.pick[kind];
}

/* ---------------------------------------------------------------- a game's own look */

const char* const sgdbLookKeys[SGDB_LOOK_KEYS] = { "steamgriddb_layout", "steamgriddb_logo", "steamgriddb_logo_size", "steamgriddb_brand", "steamgriddb_brand_size",
	                                                  "steamgriddb_save" };

static void look_path(const char* code, char* out, size_t n) {
	char d[1200];
	pthread_mutex_lock(&L);
	game_dir(code, d, sizeof(d));
	pthread_mutex_unlock(&L);
	snprintf(out, n, "%s/look.cfg", d);
}

/* its lines: up to SGDB_LOOK_KEYS of key, value */
static int look_read(const char* code, char kv[][2][40]) {
	char path[1300], line[200];
	look_path(code, path, sizeof(path));
	FILE* f = fopen(path, "r");
	int n = 0;
	while (f && n < SGDB_LOOK_KEYS && fgets(line, sizeof(line), f)) {
		line[strcspn(line, "\r\n")] = 0;
		char* eq = strstr(line, " = ");
		if (line[0] == '#' || !eq) continue;
		*eq = 0;
		snprintf(kv[n][0], sizeof(kv[n][0]), "%.39s", line);
		snprintf(kv[n][1], sizeof(kv[n][1]), "%.39s", eq + 3);
		++n;
	}
	if (f) fclose(f);
	return n;
}

bool sgdb_look_get(const char* code, const char* key, char* out, size_t n) {
	char kv[SGDB_LOOK_KEYS][2][40];
	int k = look_read(code, kv);
	for (int i = 0; i < k; ++i) {
		if (strcmp(kv[i][0], key)) continue;
		snprintf(out, n, "%s", kv[i][1]);
		return true;
	}
	return false;
}

void sgdb_look_set(const char* code, const char* key, const char* value) {
	char kv[SGDB_LOOK_KEYS + 1][2][40];
	int n = look_read(code, kv), o = 0;
	for (int i = 0; i < n; ++i)
		if (strcmp(kv[i][0], key)) memcpy(kv[o++], kv[i], sizeof(kv[0]));
	if (value[0] && o <= SGDB_LOOK_KEYS) {
		snprintf(kv[o][0], sizeof(kv[o][0]), "%.39s", key);
		snprintf(kv[o][1], sizeof(kv[o][1]), "%.39s", value);
		++o;
	}
	char path[1300], d[1200];
	look_path(code, path, sizeof(path));
	if (!o) {
		unlink(path);
	} else {
		snprintf(d, sizeof(d), "%.1199s", path);
		*strrchr(d, '/') = 0;
		mkdirs(d);
		FILE* f = fopen(path, "w");
		if (f) {
			fprintf(f, "# This game's own look over its SteamGridDB art (RetroDS's art picker, Layout); the rest as in Settings\n");
			for (int i = 0; i < o; ++i) fprintf(f, "%s = %s\n", kv[i][0], kv[i][1]);
			fclose(f);
		}
	}
	bump();
}

/* ---------------------------------------------------------------- the network (the worker) */

enum { J_AUTO, J_LIST, J_SEARCH, J_SETGAME, J_CHOOSE, J_THUMBS };
typedef struct {
	int kind;       /* J_ */
	int what;       /* SGDB_HEROES / SGDB_LOGOS */
	int id;         /* a game's or a picture's */
	int w, h;       /* a picture's size, as SteamGridDB says */
	char code[16];
	char text[256]; /* a query, a search, a name, or a picture's url */
} Job;
#define MAX_JOBS 64
static Job jobs[MAX_JOBS];
static int nJobs;
static bool workerUp;

/* the games already asked for this session (sgdb_want asks once): as many
 * as there are (once 512 at most: past them a game with no answer was
 * asked for again without end, #192) */
static char (*asked)[16];
static int nAsked, capAsked;

static void forget_asked(void) { /* (L held) */
	nAsked = 0;
}

/* the picker's lists */
typedef struct {
	SgdbArt pub;
	char url[400], thumbUrl[400];
} ListItem;
#define MAX_LIST 50
static ListItem lists[SGDB_KINDS][MAX_LIST];
static int nList[SGDB_KINDS], listState[SGDB_KINDS];
static char listCode[16];
static unsigned listSeq; /* bumped when the picker closes or asks again: thumbnails stop */
static SgdbGame found[MAX_LIST];
static int nFound, foundState;
static char busyCode[16]; /* the game a choice is being downloaded for */

static int api_get(const char* path, char** body) {
	char k[sizeof(key)], hdr[200], url[1200], err[200];
	pthread_mutex_lock(&L);
	snprintf(k, sizeof(k), "%s", key);
	pthread_mutex_unlock(&L);
	*body = NULL;
	if (!k[0]) return -1;
	snprintf(hdr, sizeof(hdr), "Authorization: Bearer %s\n", k);
	snprintf(url, sizeof(url), "%s%s", API, path);
	size_t len;
	int code = http_request(url, UA, hdr, 20, NULL, body, &len, err, sizeof(err), NULL);
	memset(k, 0, sizeof(k));
	memset(hdr, 0, sizeof(hdr));
	if (code == 401 || code == 403) {
		pthread_mutex_lock(&L);
		keyBad = true;
		pthread_mutex_unlock(&L);
		set_problem(N_("SteamGridDB didn't accept the API key: check it in Settings > Integrations."));
		/* (SGDB_KEY_REFUSED, written out for the translations) */
	} else if (code < 0) {
		set_problem(N_("No answer from SteamGridDB: is the device online?"));
	} else if (code == 429) {
		set_problem(N_("SteamGridDB asks RetroDS to slow down: try again in a while."));
	} else if (code / 100 == 2) {
		pthread_mutex_lock(&L);
		if (problem[0]) problem[0] = 0, bump();
		pthread_mutex_unlock(&L);
	}
	fprintf(stderr, "sgdb: GET %s: %d%s%s\n", path, code, err[0] ? ", " : "", err);
	if (code / 100 != 2) {
		free(*body);
		*body = NULL;
	}
	return code;
}

static void url_escape(const char* s, char* out, size_t n) {
	size_t o = 0;
	for (; *s && o + 4 < n; ++s) {
		unsigned char c = (unsigned char) *s;
		if (isalnum(c) || c == '-' || c == '_' || c == '.' || c == '~') out[o++] = (char) c;
		else o += (size_t) snprintf(out + o, n - o, "%%%02X", c);
	}
	out[o] = 0;
}

/* An API answer's items (up to max), or -1. Asked a second time, after a
 * moment, when there was no answer, the server was busy or the answer
 * couldn't be read (one that can't is logged: its size and start, which
 * never hold the key); not when the key was refused. */
static int api_items(const char* path, Item* out, int max) {
	for (int attempt = 0; attempt < 2; ++attempt) {
		if (attempt) SDL_Delay(1500);
		char* body;
		int code = api_get(path, &body);
		if (code == 401 || code == 403) return -1;
		if (code / 100 != 2) continue;
		int n = js_items(body, out, max);
		if (n >= 0) {
			free(body);
			return n;
		}
		/* not the answer expected: SteamGridDB's own error, if it says one */
		char shown[201];
		size_t len = strlen(body);
		snprintf(shown, sizeof(shown), "%.200s", body);
		for (char* c = shown; *c; ++c)
			if (*c == '\n' || *c == '\r') *c = ' ';
		fprintf(stderr, "sgdb: the answer to %s can't be read (%zu bytes): %s\n", path, len, shown);
		const char* e = strstr(body, "\"errors\"");
		char said[160] = "";
		if (e && (e = strchr(e, '[')) && (e = strchr(e, '"'))) {
			Js j = { e };
			if (!js_str(&j, said, sizeof(said))) said[0] = 0;
		}
		free(body);
		if (said[0]) {
			char msg[200];
			snprintf(msg, sizeof(msg), "SteamGridDB: %s", said);
			set_problem(msg);
		} else {
			set_problem(N_("SteamGridDB's answer couldn't be read."));
		}
	}
	return -1;
}

static int search(const char* term, Item* out, int max) {
	char e[800], path[900];
	url_escape(term, e, sizeof(e));
	snprintf(path, sizeof(path), "/search/autocomplete/%s", e);
	return api_items(path, out, max);
}

static int art_list(int kind, int game, Item* out, int max) {
	char path[300];
	snprintf(path, sizeof(path), "/%s/game/%d?types=static&nsfw=false&humor=false&epilepsy=false&mimes=%s", kind == SGDB_HEROES ? "heroes" : "logos", game,
	         kind == SGDB_HEROES ? "image/png,image/jpeg" : "image/png,image/webp");
	int n = api_items(path, out, max);
	fprintf(stderr, "sgdb: %s for game %d: %d\n", kind == SGDB_HEROES ? "heroes" : "logos", game, n);
	return n;
}

/* the file's kind by its first bytes: an index into exts, or -1 */
static int file_kind(const char* path) {
	unsigned char h[12] = { 0 };
	FILE* f = fopen(path, "rb");
	size_t n = f ? fread(h, 1, sizeof(h), f) : 0;
	if (f) fclose(f);
	if (n >= 8 && !memcmp(h, "\x89PNG", 4)) return 0;
	if (n >= 3 && h[0] == 0xFF && h[1] == 0xD8) return 1;
	if (n >= 12 && !memcmp(h, "RIFF", 4) && !memcmp(h + 8, "WEBP", 4)) return 2;
	return -1;
}

/* the art there was before (another kind of file) goes */
static void art_clear(const char* d, int kind, int keep) {
	char f[1300];
	for (int e = 0; e < N_EXTS; ++e) {
		if (e == keep) continue;
		snprintf(f, sizeof(f), "%s/%s.%s", d, baseName[kind], exts[e]);
		unlink(f);
	}
}

static bool too_big(int kind, int w, int h) {
	return kind == SGDB_HEROES ? w > HERO_MAX_W : (w > LOGO_MAX_W || h > LOGO_MAX_H);
}

/* the picture at url (w x h, as SteamGridDB says) as the game's hero or
 * logo: kept as it came when it's no bigger than RetroDS shows it, else
 * made that size (a hero as a JPEG, a logo as a PNG: it has a clear
 * background). Each step's time in the log. */
static bool fetch_art(const char* code, int kind, const char* url, int w0, int h0) {
	char d[1200], dl[1300], out[1300], part[1310], err[200];
	pthread_mutex_lock(&L);
	game_dir(code, d, sizeof(d));
	pthread_mutex_unlock(&L);
	mkdirs(d);
	snprintf(dl, sizeof(dl), "%s/%s.download", d, baseName[kind]);
	snprintf(part, sizeof(part), "%s.part", dl);
	progress(code, PR_DOWNLOAD, kind, part);
	Uint32 t0 = SDL_GetTicks();
	int code_ = http_request(url, UA, NULL, 60, dl, NULL, NULL, err, sizeof(err), NULL);
	Uint32 t1 = SDL_GetTicks();
	struct stat st;
	long long bytes = stat(dl, &st) == 0 ? (long long) st.st_size : 0;
	fprintf(stderr, "sgdb: %s %s: downloaded %lld KB in %u ms (%s)\n", code, baseName[kind], bytes / 1024, t1 - t0, url);
	if (code_ / 100 != 2) {
		fprintf(stderr, "sgdb: download %s: %d %s\n", url, code_, err);
		set_problem(N_("Couldn't download the picture from SteamGridDB."));
		return false;
	}
	int fk = file_kind(dl);
	if (fk >= 0 && w0 > 0 && h0 > 0 && !too_big(kind, w0, h0)) {
		/* (as it came: nothing to decode or write) */
		snprintf(out, sizeof(out), "%s/%s.%s", d, baseName[kind], exts[fk]);
		bool ok = rename(dl, out) == 0;
		if (ok) art_clear(d, kind, fk);
		else unlink(dl);
		fprintf(stderr, "sgdb: %s %s: %dx%d kept as it came -> %s%s\n", code, baseName[kind], w0, h0, out, ok ? "" : " (not written)");
		return ok;
	}
	progress(code, PR_SAVE, kind, NULL);
	SDL_Surface* s = image_load(dl);
	unlink(dl);
	if (s && s->format->format != SDL_PIXELFORMAT_RGBA32) {
		SDL_Surface* c = SDL_ConvertSurfaceFormat(s, SDL_PIXELFORMAT_RGBA32, 0);
		SDL_FreeSurface(s);
		s = c;
	}
	if (!s) {
		fprintf(stderr, "sgdb: %s can't be read\n", url);
		set_problem(N_("The picture from SteamGridDB can't be read."));
		return false;
	}
	Uint32 t2 = SDL_GetTicks();
	int w = s->w, h = s->h;
	if (kind == SGDB_HEROES && w > HERO_MAX_W) h = h * HERO_MAX_W / w, w = HERO_MAX_W;
	if (kind == SGDB_LOGOS) {
		if (w > LOGO_MAX_W) h = h * LOGO_MAX_W / w, w = LOGO_MAX_W;
		if (h > LOGO_MAX_H) w = w * LOGO_MAX_H / h, h = LOGO_MAX_H;
	}
	if (w != s->w || h != s->h) {
		SDL_Surface* r = ui_resample(s, SDL_max(1, w), SDL_max(1, h));
		if (r) SDL_FreeSurface(s), s = r;
	}
	Uint32 t3 = SDL_GetTicks();
	int ek = kind == SGDB_HEROES ? 1 : 0;
	snprintf(out, sizeof(out), "%s/%s.%s", d, baseName[kind], exts[ek]);
	snprintf(part, sizeof(part), "%s.part", out);
	bool ok = (kind == SGDB_HEROES ? stbi_write_jpg(part, s->w, s->h, 4, s->pixels, 90) : stbi_write_png(part, s->w, s->h, 4, s->pixels, s->pitch)) &&
	          rename(part, out) == 0;
	if (ok) art_clear(d, kind, ek);
	fprintf(stderr, "sgdb: %s %s: %dx%d -> %s%s (decoded in %u ms, scaled in %u ms, written in %u ms)\n", code, baseName[kind], s->w, s->h, out,
	        ok ? "" : " (not written)", t2 - t1, t3 - t2, SDL_GetTicks() - t3);
	SDL_FreeSurface(s);
	if (!ok) unlink(part);
	return ok;
}

/* the first hero, and the first official logo (else the first), of the game in r */
static void fetch_first(const char* code, Rec* r) {
	static Item items[MAX_LIST];
	for (int kind = 0; kind < SGDB_KINDS; ++kind) {
		if (r->pick[kind] < 0) continue; /* (the player chose none) */
		progress(code, PR_LIST, kind, NULL);
		int n = art_list(kind, r->game, items, MAX_LIST);
		if (n < 0) continue; /* (no answer: asked again next time) */
		int pick = -1;
		for (int i = 0; i < n && pick < 0 && kind == SGDB_LOGOS; ++i)
			if (!strcmp(items[i].style, "official")) pick = i;
		if (pick < 0 && n > 0) pick = 0;
		r->pick[kind] = 0;
		if (pick >= 0 && fetch_art(code, kind, items[pick].url, items[pick].w, items[pick].h)) r->pick[kind] = items[pick].id;
		rec_write(code, r);
		bump();
	}
}

static void job_auto(const Job* j) {
	Rec r;
	bool had = rec_read(j->code, &r);
	char f[1300];
	if (had && r.game > 0) {
		/* matched before: only what's missing (a download that failed) */
		bool missing = false;
		for (int k = 0; k < SGDB_KINDS; ++k)
			if (r.pick[k] > 0 && !art_file(j->code, k, f, sizeof(f))) missing = true, r.pick[k] = 0;
		if (missing) fetch_first(j->code, &r);
		return;
	}
	if (had && time(NULL) - r.tried < RETRY_SECONDS) return; /* (not found lately) */
	static Item items[MAX_LIST];
	progress(j->code, PR_SEARCH, 0, NULL);
	int n = search(j->text, items, MAX_LIST);
	if (n < 0) return;
	char want[256], got[256];
	norm(j->text, want, sizeof(want));
	int pick = -1;
	for (int i = 0; i < n && pick < 0; ++i) {
		norm(items[i].name, got, sizeof(got));
		if (!strcmp(want, got)) pick = i;
	}
	if (pick < 0 && n > 0) pick = 0;
	memset(&r, 0, sizeof(r));
	r.tried = (long long) time(NULL);
	if (pick >= 0) {
		r.game = items[pick].id;
		snprintf(r.name, sizeof(r.name), "%s", items[pick].name);
	}
	fprintf(stderr, "sgdb: %s \"%s\": %s (%d)\n", j->code, j->text, pick >= 0 ? r.name : "not found", r.game);
	rec_write(j->code, &r);
	if (r.game > 0) fetch_first(j->code, &r);
	bump();
}

static void push(const Job* j, bool front);

static void job_list(const Job* j, unsigned seq) {
	Rec r;
	static Item items[MAX_LIST];
	int n = rec_read(j->code, &r) && r.game > 0 ? art_list(j->what, r.game, items, MAX_LIST) : 0;
	pthread_mutex_lock(&L);
	if (seq != listSeq) {
		pthread_mutex_unlock(&L);
		return;
	}
	listState[j->what] = n < 0 ? SGDB_FAILED : SGDB_READY;
	nList[j->what] = SDL_max(0, n);
	for (int i = 0; i < nList[j->what]; ++i) {
		ListItem* li = &lists[j->what][i];
		memset(li, 0, sizeof(*li));
		li->pub.id = items[i].id, li->pub.w = items[i].w, li->pub.h = items[i].h;
		snprintf(li->pub.style, sizeof(li->pub.style), "%s", items[i].style);
		snprintf(li->pub.author, sizeof(li->pub.author), "%s", items[i].author);
		snprintf(li->url, sizeof(li->url), "%s", items[i].url);
		snprintf(li->thumbUrl, sizeof(li->thumbUrl), "%s", items[i].thumb);
	}
	/* the thumbnails: a job of their own, after both lists */
	Job t = *j;
	t.kind = J_THUMBS;
	if (n > 0) push(&t, true);
	pthread_mutex_unlock(&L);
	bump();
}

static bool take_urgent(Job* out);
static void run_job(const Job* j, unsigned seq);

/* the list's thumbnails, one by one, while the picker's open; a choice,
 * a match or a search the player makes meanwhile goes first */
static void job_thumbs(const Job* j, unsigned seq) {
	char d[1300];
	pthread_mutex_lock(&L);
	game_dir(j->code, d, sizeof(d) - 10);
	pthread_mutex_unlock(&L);
	strcat(d, "/thumbs");
	mkdirs(d);
	for (int i = 0;; ++i) {
		Job u;
		while (take_urgent(&u)) run_job(&u, seq);
		char url[400], path[1400];
		int id = 0;
		pthread_mutex_lock(&L);
		bool stop = seq != listSeq || i >= nList[j->what];
		if (!stop) snprintf(url, sizeof(url), "%s", lists[j->what][i].thumbUrl), id = lists[j->what][i].pub.id;
		pthread_mutex_unlock(&L);
		if (stop) return;
		const char* ext = strrchr(url, '.');
		snprintf(path, sizeof(path), "%s/%c%d%s", d, j->what == SGDB_HEROES ? 'h' : 'l', id, ext && strlen(ext) <= 5 ? ext : ".img");
		struct stat st;
		char err[200];
		bool ok = stat(path, &st) == 0 || http_request(url, UA, NULL, 30, path, NULL, NULL, err, sizeof(err), NULL) / 100 == 2;
		pthread_mutex_lock(&L);
		if (ok && seq == listSeq && i < nList[j->what]) snprintf(lists[j->what][i].pub.thumb, sizeof(lists[j->what][i].pub.thumb), "%.1099s", path);
		pthread_mutex_unlock(&L);
		bump();
	}
}

static void job_search(const Job* j) {
	static Item items[MAX_LIST];
	int n = search(j->text, items, MAX_LIST);
	pthread_mutex_lock(&L);
	foundState = n < 0 ? SGDB_FAILED : SGDB_READY;
	nFound = SDL_max(0, n);
	for (int i = 0; i < nFound; ++i) {
		found[i].id = items[i].id, found[i].year = items[i].year, found[i].verified = items[i].verified;
		snprintf(found[i].name, sizeof(found[i].name), "%s", items[i].name);
	}
	pthread_mutex_unlock(&L);
	bump();
}

static void job_setgame(const Job* j) {
	Rec r;
	memset(&r, 0, sizeof(r));
	r.game = j->id;
	r.tried = (long long) time(NULL);
	snprintf(r.name, sizeof(r.name), "%.127s", j->text);
	char d[1200];
	pthread_mutex_lock(&L);
	game_dir(j->code, d, sizeof(d));
	pthread_mutex_unlock(&L);
	for (int k = 0; k < SGDB_KINDS; ++k) art_clear(d, k, -1);
	rec_write(j->code, &r);
	bump();
	fprintf(stderr, "sgdb: %s matched to \"%s\" (%d) by the player\n", j->code, r.name, r.game);
	fetch_first(j->code, &r);
}

static void job_choose(const Job* j) {
	Rec r;
	rec_read(j->code, &r);
	if (j->id < 0) {
		char d[1200];
		pthread_mutex_lock(&L);
		game_dir(j->code, d, sizeof(d));
		pthread_mutex_unlock(&L);
		art_clear(d, j->what, -1);
		r.pick[j->what] = -1;
		rec_write(j->code, &r);
	} else if (fetch_art(j->code, j->what, j->text, j->w, j->h)) {
		r.pick[j->what] = j->id;
		rec_write(j->code, &r);
	}
	bump();
}

/* the order jobs run in: the player's choices, searches, lists, their
 * thumbnails, then the automatic asks */
static int rank(int kind) {
	return kind == J_CHOOSE || kind == J_SETGAME ? 0 : kind == J_SEARCH ? 1 : kind == J_LIST ? 2 : kind == J_THUMBS ? 3 : 4;
}

static void run_job(const Job* j, unsigned seq) {
	pthread_mutex_lock(&L);
	bool refused = keyBad;
	if (j->kind == J_SETGAME || j->kind == J_CHOOSE) snprintf(busyCode, sizeof(busyCode), "%s", j->code);
	pthread_mutex_unlock(&L);
	if (!refused) {
		switch (j->kind) {
		case J_AUTO: job_auto(j); break;
		case J_LIST: job_list(j, seq); break;
		case J_THUMBS: job_thumbs(j, seq); break;
		case J_SEARCH: job_search(j); break;
		case J_SETGAME: job_setgame(j); break;
		case J_CHOOSE: job_choose(j); break;
		}
	} else if (j->kind == J_LIST || j->kind == J_SEARCH) {
		pthread_mutex_lock(&L);
		if (j->kind == J_LIST) listState[j->what] = SGDB_FAILED;
		else foundState = SGDB_FAILED;
		pthread_mutex_unlock(&L);
	}
	progress(NULL, PR_NONE, 0, NULL);
	pthread_mutex_lock(&L);
	busyCode[0] = 0;
	pthread_mutex_unlock(&L);
	bump();
}

/* a choice, a match or a search waiting at the front of the queue */
static bool take_urgent(Job* out) {
	pthread_mutex_lock(&L);
	bool got = nJobs && rank(jobs[0].kind) <= 1;
	if (got) {
		*out = jobs[0];
		memmove(jobs, jobs + 1, sizeof(Job) * (size_t) --nJobs);
	}
	pthread_mutex_unlock(&L);
	return got;
}

static void* worker(void* arg) {
	(void) arg;
	for (;;) {
		pthread_mutex_lock(&L);
		while (!nJobs) pthread_cond_wait(&wake, &L);
		Job j = jobs[0];
		memmove(jobs, jobs + 1, sizeof(Job) * (size_t) --nJobs);
		unsigned seq = listSeq;
		pthread_mutex_unlock(&L);
		run_job(&j, seq);
	}
	return NULL;
}

/* (L held) in its rank's place: after the jobs of its rank or before (in
 * order), an automatic ask before the others (the newest first) */
static void push(const Job* j, bool front) {
	if (!workerUp) {
		pthread_t t;
		if (pthread_create(&t, NULL, worker, NULL) != 0) return;
		pthread_detach(t);
		workerUp = true;
	}
	if (nJobs == MAX_JOBS) --nJobs; /* (the last, the oldest automatic ask, goes) */
	(void) front;
	int at = 0, rk = rank(j->kind);
	if (j->kind == J_AUTO) {
		while (at < nJobs && jobs[at].kind != J_AUTO) ++at;
	} else {
		while (at < nJobs && rank(jobs[at].kind) <= rk) ++at;
	}
	memmove(jobs + at + 1, jobs + at, sizeof(Job) * (size_t) (nJobs - at));
	jobs[at] = *j;
	++nJobs;
	pthread_cond_signal(&wake);
}

void sgdb_want(const char* code, const char* query) {
	if (!code || !code[0]) return;
	pthread_mutex_lock(&L);
	if (!key[0] || keyBad || !dir[0]) {
		pthread_mutex_unlock(&L);
		return;
	}
	for (int i = 0; i < nAsked; ++i) {
		if (strcmp(asked[i], code)) continue;
		pthread_mutex_unlock(&L);
		return;
	}
	if (nAsked == capAsked) {
		int cap = capAsked ? capAsked * 2 : 256;
		void* more = realloc(asked, sizeof(*asked) * (size_t) cap);
		if (!more) { /* (not asked: it couldn't be remembered) */
			pthread_mutex_unlock(&L);
			return;
		}
		asked = more, capAsked = cap;
	}
	snprintf(asked[nAsked++], sizeof(asked[0]), "%s", code);
	Job j = { .kind = J_AUTO };
	snprintf(j.code, sizeof(j.code), "%s", code);
	snprintf(j.text, sizeof(j.text), "%s", query);
	push(&j, false);
	pthread_mutex_unlock(&L);
}

void sgdb_list(const char* code, int kind) {
	pthread_mutex_lock(&L);
	if (strcmp(listCode, code)) {
		++listSeq;
		snprintf(listCode, sizeof(listCode), "%s", code);
		for (int k = 0; k < SGDB_KINDS; ++k) nList[k] = 0, listState[k] = SGDB_IDLE;
	}
	listState[kind] = SGDB_BUSY;
	nList[kind] = 0;
	Job j = { .kind = J_LIST, .what = kind };
	snprintf(j.code, sizeof(j.code), "%s", code);
	push(&j, true);
	pthread_mutex_unlock(&L);
	bump();
}

int sgdb_list_get(int kind, SgdbArt* out, int max, int* state) {
	pthread_mutex_lock(&L);
	int n = SDL_min(max, nList[kind]);
	for (int i = 0; i < n; ++i) out[i] = lists[kind][i].pub;
	if (state) *state = listState[kind];
	pthread_mutex_unlock(&L);
	return n;
}

void sgdb_list_close(void) {
	pthread_mutex_lock(&L);
	++listSeq;
	listCode[0] = 0;
	for (int k = 0; k < SGDB_KINDS; ++k) nList[k] = 0, listState[k] = SGDB_IDLE;
	nFound = 0, foundState = SGDB_IDLE;
	/* (the picker's jobs not started yet are dropped too) */
	int o = 0;
	for (int i = 0; i < nJobs; ++i)
		if (jobs[i].kind != J_LIST && jobs[i].kind != J_SEARCH && jobs[i].kind != J_THUMBS) jobs[o++] = jobs[i];
	nJobs = o;
	pthread_mutex_unlock(&L);
}

void sgdb_search(const char* term) {
	pthread_mutex_lock(&L);
	foundState = SGDB_BUSY;
	nFound = 0;
	Job j = { .kind = J_SEARCH };
	snprintf(j.text, sizeof(j.text), "%s", term);
	push(&j, true);
	pthread_mutex_unlock(&L);
	bump();
}

int sgdb_search_get(SgdbGame* out, int max, int* state) {
	pthread_mutex_lock(&L);
	int n = SDL_min(max, nFound);
	memcpy(out, found, sizeof(*out) * (size_t) n);
	if (state) *state = foundState;
	pthread_mutex_unlock(&L);
	return n;
}

void sgdb_set_game(const char* code, int gameId, const char* name) {
	pthread_mutex_lock(&L);
	Job j = { .kind = J_SETGAME, .id = gameId };
	snprintf(j.code, sizeof(j.code), "%s", code);
	snprintf(j.text, sizeof(j.text), "%s", name);
	push(&j, true);
	/* (its lists are another game's now) */
	++listSeq;
	listCode[0] = 0;
	for (int k = 0; k < SGDB_KINDS; ++k) nList[k] = 0, listState[k] = SGDB_IDLE;
	pthread_mutex_unlock(&L);
	bump();
}

void sgdb_choose(const char* code, int kind, int id) {
	pthread_mutex_lock(&L);
	Job j = { .kind = J_CHOOSE, .what = kind, .id = id };
	snprintf(j.code, sizeof(j.code), "%s", code);
	bool known = id < 0;
	for (int i = 0; i < nList[kind] && !known; ++i) {
		if (lists[kind][i].pub.id != id) continue;
		snprintf(j.text, sizeof(j.text), "%s", lists[kind][i].url);
		j.w = lists[kind][i].pub.w, j.h = lists[kind][i].pub.h;
		known = true;
	}
	if (known) push(&j, true);
	pthread_mutex_unlock(&L);
	bump();
}

bool sgdb_busy(const char* code) {
	pthread_mutex_lock(&L);
	bool b = !strcmp(busyCode, code);
	for (int i = 0; i < nJobs && !b; ++i)
		b = (jobs[i].kind == J_SETGAME || jobs[i].kind == J_CHOOSE) && !strcmp(jobs[i].code, code);
	pthread_mutex_unlock(&L);
	return b;
}

/* ---------------------------------------------------------------- the loader thread */

enum { SL_FREE, SL_QUEUED, SL_DONE, SL_FAILED };
typedef struct {
	char path[1100];
	int state;
	unsigned age;
	int maxW, maxH;
	SDL_Surface* s;
} Slot;
#define MAX_SLOTS 48
static Slot slots[MAX_SLOTS];
static unsigned slotClock;
static pthread_mutex_t LL = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t loadWake = PTHREAD_COND_INITIALIZER;
static bool loaderUp;

static void* loader(void* arg) {
	(void) arg;
	for (;;) {
		pthread_mutex_lock(&LL);
		Slot* pick = NULL;
		for (;;) {
			for (int i = 0; i < MAX_SLOTS; ++i)
				if (slots[i].state == SL_QUEUED && (!pick || slots[i].age > pick->age)) pick = &slots[i];
			if (pick) break;
			pthread_cond_wait(&loadWake, &LL);
		}
		char path[1100];
		snprintf(path, sizeof(path), "%s", pick->path);
		unsigned age = pick->age;
		int maxW = pick->maxW, maxH = pick->maxH;
		pthread_mutex_unlock(&LL);
		SDL_Surface* s = image_load(path);
		if (s && s->format->format != SDL_PIXELFORMAT_RGBA32) {
			SDL_Surface* c = SDL_ConvertSurfaceFormat(s, SDL_PIXELFORMAT_RGBA32, 0);
			SDL_FreeSurface(s);
			s = c;
		}
		if (s) {
			int w = s->w, h = s->h;
			if (maxW > 0 && w > maxW) h = h * maxW / w, w = maxW;
			if (maxH > 0 && h > maxH) w = w * maxH / h, h = maxH;
			if (w != s->w || h != s->h) {
				SDL_Surface* r = ui_resample(s, SDL_max(1, w), SDL_max(1, h));
				if (r) SDL_FreeSurface(s), s = r;
			}
		}
		pthread_mutex_lock(&LL);
		/* (the slot may have been given to another picture meanwhile) */
		if (pick->age == age && !strcmp(pick->path, path) && pick->state == SL_QUEUED) {
			pick->s = s, pick->state = s ? SL_DONE : SL_FAILED;
			s = NULL;
		}
		pthread_mutex_unlock(&LL);
		if (s) SDL_FreeSurface(s);
		bump();
	}
	return NULL;
}

void sgdb_load(const char* path, int maxW, int maxH) {
	pthread_mutex_lock(&LL);
	if (!loaderUp) {
		pthread_t t;
		if (pthread_create(&t, NULL, loader, NULL) == 0) pthread_detach(t), loaderUp = true;
	}
	Slot* use = NULL;
	for (int i = 0; i < MAX_SLOTS; ++i) {
		if (slots[i].state != SL_FREE && !strcmp(slots[i].path, path) && slots[i].maxW == maxW && slots[i].maxH == maxH) {
			if (slots[i].state == SL_QUEUED) slots[i].age = ++slotClock; /* (wanted again: sooner) */
			pthread_mutex_unlock(&LL);
			return;
		}
		if (slots[i].state == SL_FREE && !use) use = &slots[i];
	}
	if (!use) {
		/* full: the oldest goes */
		for (int i = 0; i < MAX_SLOTS; ++i)
			if (!use || slots[i].age < use->age) use = &slots[i];
		if (use->s) SDL_FreeSurface(use->s);
	}
	snprintf(use->path, sizeof(use->path), "%s", path);
	use->state = SL_QUEUED, use->s = NULL, use->age = ++slotClock;
	use->maxW = maxW, use->maxH = maxH;
	pthread_cond_signal(&loadWake);
	pthread_mutex_unlock(&LL);
}

static bool slot_is(const Slot* s, const char* path, int maxW, int maxH) {
	return s->state != SL_FREE && s->maxW == maxW && s->maxH == maxH && !strcmp(s->path, path);
}

SDL_Surface* sgdb_take(const char* path, int maxW, int maxH) {
	SDL_Surface* s = NULL;
	bool known = false;
	pthread_mutex_lock(&LL);
	for (int i = 0; i < MAX_SLOTS; ++i) {
		if (!slot_is(&slots[i], path, maxW, maxH)) continue;
		known = true;
		if (slots[i].state != SL_DONE) break;
		s = slots[i].s;
		slots[i].s = NULL, slots[i].state = SL_FREE;
		break;
	}
	pthread_mutex_unlock(&LL);
	if (!known) sgdb_load(path, maxW, maxH); /* (gone: asked for again) */
	return s;
}

bool sgdb_failed(const char* path, int maxW, int maxH) {
	bool f = false;
	pthread_mutex_lock(&LL);
	for (int i = 0; i < MAX_SLOTS && !f; ++i) f = slots[i].state == SL_FAILED && slot_is(&slots[i], path, maxW, maxH);
	pthread_mutex_unlock(&LL);
	return f;
}
