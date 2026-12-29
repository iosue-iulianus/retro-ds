/* RetroDS's art and cache folders, and the move there: see folders.h. */
#include "folders.h"
#include "paths.h"
#include "retrodx.h"

#include <SDL.h>
#include <ctype.h>
#include <dirent.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <unistd.h>

static char states[600], art[600], cache[600];
/* something is still at its old place: looked for there too (a stat each time, so only then) */
static bool leftSgdb, leftTitles, leftBadges, leftClips;
static int moved, failed;

static bool is_dir(const char* p) {
	struct stat st;
	return stat(p, &st) == 0 && S_ISDIR(st.st_mode);
}
static bool there(const char* p) {
	struct stat st;
	return lstat(p, &st) == 0;
}
/* one file or folder under two names (asset_dir set to the states folder) */
static bool same(const char* a, const char* b) {
	struct stat x, y;
	return stat(a, &x) == 0 && stat(b, &y) == 0 && x.st_dev == y.st_dev && x.st_ino == y.st_ino;
}
static bool dots(const char* name) {
	return !strcmp(name, ".") || !strcmp(name, "..");
}
/* what's in a folder, all read before anything is moved out of it (a folder read as it empties
 * can leave some out): the names one after another, the caller's; *n how many */
static char (*names_in(const char* dir, int* n))[256] {
	char (*names)[256] = NULL;
	int cap = 0;
	*n = 0;
	DIR* d = opendir(dir);
	struct dirent* e;
	while (d && (e = readdir(d))) {
		if (dots(e->d_name)) continue;
		if (*n == cap) {
			void* more = realloc(names, sizeof(*names) * (size_t) (cap = cap ? cap * 2 : 64));
			if (!more) break;
			names = more;
		}
		snprintf(names[(*n)++], sizeof(*names), "%s", e->d_name);
	}
	if (d) closedir(d);
	return names;
}
static bool ends_with(const char* s, const char* end) {
	size_t a = strlen(s), b = strlen(end);
	return a > b && !strcasecmp(s + a - b, end);
}

const char* cache_dir(void) {
	return cache;
}
void cache_path(const char* name, char* out, size_t n) {
	snprintf(out, n, "%s/%s", cache, name);
}

void art_folder(const char* name, char* out, size_t n) {
	snprintf(out, n, "%s/%s", art, name);
	mkdir(out, 0755);
}

/* By the code alone (SteamGridDB's folders have nothing else to go by): a Super Nintendo ROM's
 * CRC32 is eight hex digits, a PlayStation serial four letters or so, a hyphen and five digits
 * ("SLUS-00067"); the Dreamcast's product numbers are anything else ("T1205N", "MK-51000",
 * "HDR-0001", "T1204N-2"). */
const char* art_system(const char* code) {
	if (retrodx_code(code)) return "xbox";
	size_t n = strlen(code), hex = strspn(code, "0123456789ABCDEF"), letters = strspn(code, "ABCDEFGHIJKLMNOPQRSTUVWXYZ");
	if (n == 8 && hex == 8) return "snes";
	if (letters >= 3 && code[letters] == '-' && strspn(code + letters + 1, "0123456789") >= 5) return "psx";
	return "dreamcast";
}

void art_game_dir(const char* code, char* out, size_t n) {
	snprintf(out, n, "%s/%s/%s", art, art_system(code), code);
}

/* ---------------------------------------------------------------- where it is */

static bool has_picks(const char* dir) {
	char p[1400];
	snprintf(p, sizeof(p), "%s/art.cfg", dir);
	if (there(p)) return true;
	snprintf(p, sizeof(p), "%s/look.cfg", dir);
	return there(p);
}

void art_sgdb_dir(const char* code, char* out, size_t n) {
	art_game_dir(code, out, n);
	if (!leftSgdb || has_picks(out)) return;
	char old[1200];
	snprintf(old, sizeof(old), "%s/steamgriddb/%s", states, code);
	if (is_dir(old)) snprintf(out, n, "%s", old);
}

/* now, unless it isn't there and an old one is */
static void now_or_old(const char* now, const char* old, bool left, char* out, size_t n) {
	snprintf(out, n, "%s", left && !there(now) && there(old) ? old : now);
}

void art_title(const char* code, const char* name, char* out, size_t n) {
	char dir[1200], now[1300], old[1300];
	art_game_dir(code, dir, sizeof(dir));
	snprintf(now, sizeof(now), "%s/%s", dir, name);
	/* (title-r5.png was <CODE>-r5.png, yi-glyphs.png <CODE>-yi-glyphs.png) */
	bool title = !strncmp(name, "title", 5);
	snprintf(old, sizeof(old), "%s/logos/%s%s%s", states, code, title ? "" : "-", title ? name + 5 : name);
	now_or_old(now, old, leftTitles, out, n);
}

void art_badge(const char* file, char* out, size_t n) {
	char now[1300], old[1300];
	snprintf(now, sizeof(now), "%s/retroachievements/%s", art, file);
	snprintf(old, sizeof(old), "%s/ra/badges/%s", states, file);
	now_or_old(now, old, leftBadges, out, n);
}

void art_clip(const char* file, char* out, size_t n) {
	char now[1300], old[1300];
	snprintf(now, sizeof(now), "%s/clips/%s", art, file);
	snprintf(old, sizeof(old), "%s/clip-pictures/%s", states, file);
	now_or_old(now, old, leftClips, out, n);
}

bool art_clip_length(const char* clip, char* out, size_t n) {
	char p[700];
	snprintf(p, sizeof(p), "%s/clips/lengths.cfg", art);
	if (kv_get(p, clip, out, n)) return true;
	snprintf(p, sizeof(p), "%s/clip-pictures/lengths.cfg", states);
	return leftClips && kv_get(p, clip, out, n);
}

/* ---------------------------------------------------------------- the move
 * By renaming, and only what's named here: nothing else in states/ is touched. */

static bool rename_to(const char* from, const char* to) {
	if (rename(from, to) == 0) {
		++moved;
		return true;
	}
	if (++failed <= 5) fprintf(stderr, "folders: can't move %s to %s: %s (used where it is, tried again next time)\n", from, to, strerror(errno));
	return false;
}

/* from to to; where a folder is there already, what it doesn't have goes in */
static void move_to(const char* from, const char* to) {
	if (!there(from) || same(from, to)) return;
	if (!there(to)) {
		rename_to(from, to);
		return;
	}
	if (!is_dir(from) || !is_dir(to)) return; /* (the one there wins) */
	int n;
	char (*name)[256] = names_in(from, &n);
	for (int i = 0; i < n; ++i) {
		char a[1400], b[1400];
		snprintf(a, sizeof(a), "%s/%s", from, name[i]);
		snprintf(b, sizeof(b), "%s/%s", to, name[i]);
		move_to(a, b);
	}
	free(name);
	rmdir(from); /* (once empty) */
}

static int pick_rank(const char* file) {
	return !strcmp(file, "art.cfg") ? 2 : !strcmp(file, "look.cfg") ? 1 : 0;
}
static int picks_last(const void* a, const void* b) {
	return pick_rank(a) - pick_rank(b);
}

/* A game's SteamGridDB folder goes over whole, or not at all: its pictures are
 * what its art.cfg says the player picked. Beside a disc's picture that's there
 * already it goes file by file, the picks last, with .moving there meanwhile:
 * cut short, the next start goes on with it. */
static void move_sgdb_game(const char* from, const char* code) {
	char to[1200], mark[1300], a[1500], b[1500];
	art_game_dir(code, to, sizeof(to));
	snprintf(a, sizeof(a), "%s/%s", art, art_system(code));
	mkdir(a, 0755);
	if (!there(to)) {
		rename_to(from, to);
		return;
	}
	snprintf(mark, sizeof(mark), "%s/.moving", to);
	if (!there(mark)) {
		if (has_picks(to)) return; /* (this version's own: it wins) */
		FILE* f = fopen(mark, "w");
		if (!f) {
			++failed;
			fprintf(stderr, "folders: can't write in %s: %s\n", to, strerror(errno));
			return;
		}
		fclose(f);
	}
	int n, done = 0;
	char (*name)[256] = names_in(from, &n);
	if (n) qsort(name, (size_t) n, sizeof(*name), picks_last);
	for (; done < n; ++done) {
		snprintf(a, sizeof(a), "%s/%s", from, name[done]);
		snprintf(b, sizeof(b), "%s/%s", to, name[done]);
		if (!there(a) || there(b)) name[done][0] = 0; /* (nothing to put back) */
		else if (!rename_to(a, b)) break;
	}
	bool whole = done == n;
	if (!whole) {
		/* what went over goes back */
		while (done--) {
			if (!name[done][0]) continue;
			snprintf(a, sizeof(a), "%s/%s", from, name[done]);
			snprintf(b, sizeof(b), "%s/%s", to, name[done]);
			if (rename(b, a) == 0) --moved;
		}
	}
	free(name);
	if (!whole) return;
	unlink(mark);
	rmdir(from);
}

static void move_sgdb(void) {
	char from[700], a[1000];
	snprintf(from, sizeof(from), "%s/steamgriddb", states);
	int n;
	char (*name)[256] = names_in(from, &n);
	for (int i = 0; i < n; ++i) {
		snprintf(a, sizeof(a), "%s/%s", from, name[i]);
		if (name[i][0] == '.' || !is_dir(a)) continue; /* (key.cfg stays: Android's copy is kept by that path, secret.c) */
		move_sgdb_game(a, name[i]);
		if (is_dir(a)) leftSgdb = true;
	}
	free(name);
	rmdir(from);
}

/* "<CODE>-r5-drop.png": the code, and "title-r5-drop.png" */
static bool title_name(const char* file, char code[64], char* name, size_t n) {
	static const char glyphs[] = "-yi-glyphs";
	if (!ends_with(file, ".png") || strlen(file) >= 64) return false;
	snprintf(code, 64, "%s", file);
	size_t k = strlen(code) - 4;
	code[k] = 0;
	if (ends_with(code, glyphs)) {
		code[k - strlen(glyphs)] = 0;
		snprintf(name, n, "%s.png", glyphs + 1);
		return true;
	}
	if (ends_with(code, "-drop")) k -= 5;
	size_t r = k;
	while (r && isdigit((unsigned char) code[r - 1])) --r;
	if (r < k && r > 2 && code[r - 1] == 'r' && code[r - 2] == '-') k = r - 2;
	if (!k) return false;
	code[k] = 0;
	snprintf(name, n, "title%s", file + k);
	return true;
}

static void move_titles(const char* ownLogos) {
	char from[700], a[1000], to[1200], b[1300], code[64], title[80];
	snprintf(from, sizeof(from), "%s/logos", states);
	if (same(from, ownLogos)) return; /* (asset_dir is the states folder: the player's own logos) */
	int n;
	char (*name)[256] = names_in(from, &n);
	for (int i = 0; i < n; ++i) {
		if (name[i][0] == '.' || !title_name(name[i], code, title, sizeof(title))) continue;
		snprintf(a, sizeof(a), "%s/%s", from, name[i]);
		snprintf(to, sizeof(to), "%s/%s", art, art_system(code));
		mkdir(to, 0755);
		art_game_dir(code, to, sizeof(to));
		mkdir(to, 0755);
		snprintf(b, sizeof(b), "%s/%s", to, title);
		if (!there(b) && !rename_to(a, b)) leftTitles = true;
	}
	free(name);
	rmdir(from);
}

/* RetroDS's and RetroDX's downloads of an earlier start: installed since, or fetched again */
static void clear_downloads(const char* dir) {
	int n;
	char (*name)[256] = names_in(dir, &n);
	for (int i = 0; i < n; ++i) {
		if (!ends_with(name[i], ".apk") && !ends_with(name[i], ".zip") && !ends_with(name[i], ".part")) continue;
		char p[1000];
		snprintf(p, sizeof(p), "%s/%s", dir, name[i]);
		if (unlink(p) == 0) fprintf(stderr, "folders: an old download deleted: %s\n", p);
	}
	free(name);
	rmdir(dir);
}

/* a folder, kept out of Android's gallery */
static void make(const char* dir) {
	char p[700];
	mkdirs(dir);
	snprintf(p, sizeof(p), "%s/.nomedia", dir);
	FILE* f = there(p) ? NULL : fopen(p, "w");
	if (f) fclose(f);
}

void folders_init(const Config* cfg) {
	snprintf(states, sizeof(states), "%s", cfg->stateDir);
	snprintf(art, sizeof(art), "%s/art", cfg->assetDir);
	snprintf(cache, sizeof(cache), "%s/cache", cfg->assetDir);
	leftSgdb = leftTitles = leftBadges = leftClips = false;
	moved = failed = 0;
	Uint32 t0 = SDL_GetTicks();
	char a[700], b[700];
	make(art);
	move_sgdb();
	snprintf(a, sizeof(a), "%s/logos", cfg->assetDir);
	move_titles(a);
	snprintf(a, sizeof(a), "%s/ra/badges", states), snprintf(b, sizeof(b), "%s/retroachievements", art);
	move_to(a, b);
	leftBadges = there(a);
	snprintf(a, sizeof(a), "%s/ra", states);
	rmdir(a); /* (once empty: the desktop's sign-in is there) */
	snprintf(a, sizeof(a), "%s/clip-pictures", states), snprintf(b, sizeof(b), "%s/clips", art);
	move_to(a, b);
	leftClips = there(a);

	/* (left behind, these are only made again) */
	snprintf(a, sizeof(a), "%s/cache", states);
	move_to(a, cache);
	make(cache);
	static const char* const files[] = { "codes.cache", "roms.cache", "archives.cache", "load-times.cfg" };
	for (size_t i = 0; i < sizeof(files) / sizeof(*files); ++i) {
		snprintf(a, sizeof(a), "%s/%s", states, files[i]), cache_path(files[i], b, sizeof(b));
		move_to(a, b);
	}
	static const char* const downloads[] = { "update", "retrodx" };
	for (size_t i = 0; i < sizeof(downloads) / sizeof(*downloads); ++i) {
		snprintf(a, sizeof(a), "%s/%s", states, downloads[i]), cache_path(downloads[i], b, sizeof(b));
		clear_downloads(a);
		clear_downloads(b);
	}
	if (moved || failed)
		fprintf(stderr, "folders: %d files and folders moved out of %s, %d couldn't be, %u ms\n", moved, states, failed, SDL_GetTicks() - t0);
}
