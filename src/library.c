#include "library.h"
#include "android.h"
#include "paths.h"
#include "modules.h"
#include "profiles.h"
#include "retrodx.h"
#include "patch.h"
#include "i18n.h"
#include "ui.h"
#include "logo.h"
#include "brand.h"
#include "conlogo.h"
#include "conmenu.h"
#include "consoles.h"
#include "console_launch.h"
#include "gamepic.h"
#include "wipe.h"
#include "menus.h"
#include "emu.h"
#include "system.h"
#include "disc.h"
#include "cocoon.h"
#include "esde.h"
#include "folders.h"
#include "hotkeys.h"
#include "folderpick.h"
#include "mapper.h"
#include "page.h"
#include "gamepage.h"
#include "gamesettings.h"
#include "ra.h"
#include "haptics.h"
#include "sound.h"
#include "discpick.h"
#include "startvoice.h"
#include "blow.h"
#include "update.h"
#include "clocks.h"
#include "game.h"
#include "scroll.h"
#include "sgdb.h"
#include "clip.h"
#include "vmushow.h"
#include "vmusync_page.h"
#include "../third_party/rcheevos/src/rhash/md5.h" /* (the PlayStation BIOS checked by its MD5: the setup, #81) */


#include <ctype.h>
#include <dirent.h>
#include <math.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <strings.h>

/* a frame of the game list shown: first a test script's SHOT:file.png, both
 * screens as drawn (in a game the play loop takes it; scripts/duo-run.sh's
 * pictures of the list and Settings on the Duo) */
static void list_frames(bool shown);
static void list_mark(int part);
/* the game list's pace: a frame every 60th of a second, however long the
 * frame took (it slept a fixed 15 ms, so a frame's work made it longer, #98) */
static void list_wait(void) {
	static Uint64 next;
	Uint64 now = SDL_GetPerformanceCounter(), hz = SDL_GetPerformanceFrequency(), period = hz / 60;
	if (!next || now > next + period) next = now; /* (a long frame, or the first: from now) */
	next += period;
	if (next > now) SDL_Delay((Uint32) ((next - now) * 1000 / hz));
}
static void list_present(void) {
	const char* sp = ui_script_shot_png();
	if (sp) fprintf(stderr, "script: shot %s %s (the game list)\n", sp, ui_screenshot_stacked(sp) ? "saved" : "FAILED");
	list_frames(false);
	ui_present();
	list_frames(true);
	list_mark(3);
}
#include "discset.h"
#include <sys/stat.h>
#ifndef __ANDROID__
#include <spawn.h> /* (the setup opens steamgriddb.com with xdg-open) */
#endif
#include <time.h>
#include <sys/resource.h>
#include <sys/syscall.h>

typedef struct {
	char path[1024];
	char name[160];
	char code[GAME_CODE_N];
	bool supported;
	int console; /* CONSOLE_ (consoles.h) */
	int tab;     /* the tab it's under */
	int flag; /* BRAND_FLAG_* shown on the tile, or -1 (only one region of this game) */
	long long size, mtime; /* the file's, from the scan (its ROM checksum's cache key; with a patch
	                        * file beside it, their sizes added and the later time) */
	char patch[512]; /* the names of the patches it's played with (GEN-9: beside it, then switched on; " + " between), or "" */
	PatchChoice patchOn; /* the ones switched on in its patches folder */
} GameEntry;

static GameEntry* games;
static int nGames, capGames;

/* (the accent's colours: Settings > Display > Color) */
#define C_BG ui_accent_color(AC_BG)
#define C_HEADER ui_accent_color(AC_HEADER)
#define C_ROW ui_accent_color(AC_ROW)
#define C_SEL ui_accent_color(AC_BTN_SEL)
static const SDL_Color C_TEXT = { 236, 236, 244, 255 };
static const SDL_Color C_DIM = { 140, 140, 172, 255 };
#define C_GOLD ui_accent_color(AC_HI)

static int cmp_games(const void* a, const void* b) {
	const GameEntry *x = a, *y = b;
	return x->tab != y->tab ? x->tab - y->tab : strcasecmp(x->name, y->name);
}

/* Game codes of the ROMs, remembered by path, size and date: reading one
 * means opening the file (unpacking the whole ROM for a .7z), which adds up
 * in a big library, above all on Android's shared storage (issue #49).
 * Saved as cache/codes.cache: "codes 2 VERSION", then lines "size mtime
 * code system path". The system is a .chd's, "dc" or "psx" ("-" for any other
 * file): without it each is opened at every start to ask (#192). A code "-" is
 * a file with no game in it, believed by the version that said so only.
 * Before #192 there was no first line and no system; before v1.5.3 it was
 * archives.cache, archives only, read when codes.cache isn't there. */
enum { CC_NOT_ASKED, CC_DREAMCAST, CC_PLAYSTATION };
typedef struct {
	long long size, mtime;
	char code[GAME_CODE_N]; /* "" for a file with no game in it */
	int chd;                /* a .chd's system, CC_ */
	char path[1024];
	bool used;
} CodeCache;
static CodeCache* codeCache;
static int nCodeCache, capCodeCache;
static bool codeCacheDirty;
static int* codeIndex; /* open addressing over codeCache by path: -1 empty */
static int nCodeIndex;  /* (a power of two, at least twice nCodeCache) */

static unsigned path_hash(const char* s) {
	unsigned h = 2166136261u;
	while (*s) h = (h ^ (unsigned char) *s++) * 16777619u;
	return h;
}

static void code_index_put(int i) {
	unsigned m = (unsigned) nCodeIndex - 1, k = path_hash(codeCache[i].path) & m;
	while (codeIndex[k] >= 0) k = (k + 1) & m;
	codeIndex[k] = i;
}

static void code_cache_add(const CodeCache* c) {
	if (nCodeCache == capCodeCache) {
		capCodeCache = capCodeCache ? capCodeCache * 2 : 256;
		codeCache = realloc(codeCache, sizeof(*codeCache) * capCodeCache);
	}
	codeCache[nCodeCache++] = *c;
	if (nCodeCache * 2 > nCodeIndex) {
		nCodeIndex = nCodeIndex ? nCodeIndex * 2 : 512;
		while (nCodeCache * 2 > nCodeIndex) nCodeIndex *= 2;
		free(codeIndex);
		codeIndex = malloc(sizeof(*codeIndex) * nCodeIndex);
		for (int i = 0; i < nCodeIndex; ++i) codeIndex[i] = -1;
		for (int i = 0; i < nCodeCache; ++i) code_index_put(i);
	} else {
		code_index_put(nCodeCache - 1);
	}
}

static CodeCache* code_cache_find(const char* path) {
	if (!nCodeIndex) return NULL;
	unsigned m = (unsigned) nCodeIndex - 1;
	for (unsigned k = path_hash(path) & m; codeIndex[k] >= 0; k = (k + 1) & m) {
		if (!strcmp(codeCache[codeIndex[k]].path, path)) return &codeCache[codeIndex[k]];
	}
	return NULL;
}

/* minCode: the shortest code believed (a Dreamcast disc's can be 6 letters,
 * "T1204N": at 8 those were read again at every start, #192) */
static bool code_cache_read(const char* path, size_t minCode) {
	FILE* f = fopen(path, "r");
	if (!f) return false;
	char line[1200], version[40] = "";
	bool v2 = false;
	while (fgets(line, sizeof(line), f)) {
		if (sscanf(line, "codes 2 %39s", version) == 1) {
			v2 = true;
			continue;
		}
		CodeCache c = { 0 };
		int off = 0;
		char sys[8] = "-";
		if (v2 ? sscanf(line, "%lld %lld %15s %7s %n", &c.size, &c.mtime, c.code, sys, &off) < 4
		       : sscanf(line, "%lld %lld %15s %n", &c.size, &c.mtime, c.code, &off) < 3) continue;
		if (!off) continue;
		if (v2 && !strcmp(c.code, "-")) {
			if (strcmp(version, RETRODS_VERSION)) continue; /* (this version may read it) */
			c.code[0] = 0;
		} else if (strlen(c.code) < minCode) {
			continue;
		}
		c.chd = !strcmp(sys, "dc") ? CC_DREAMCAST : !strcmp(sys, "psx") ? CC_PLAYSTATION : CC_NOT_ASKED;
		line[strcspn(line, "\n")] = 0;
		snprintf(c.path, sizeof(c.path), "%s", line + off);
		if (!code_cache_find(c.path)) code_cache_add(&c);
	}
	fclose(f);
	return true;
}

static void code_cache_load(const Config* cfg) {
	free(codeCache);
	free(codeIndex);
	codeCache = NULL;
	codeIndex = NULL;
	nCodeCache = capCodeCache = nCodeIndex = 0;
	codeCacheDirty = false;
	char path[1100];
	cache_path("codes.cache", path, sizeof(path));
	if (!code_cache_read(path, 1)) {
		cache_path("archives.cache", path, sizeof(path));
		codeCacheDirty = code_cache_read(path, 8); /* (written again as codes.cache) */
	}
}

static void code_cache_save(const Config* cfg) {
	bool unused = false;
	for (int i = 0; i < nCodeCache; ++i) unused |= !codeCache[i].used;
	if (!codeCacheDirty && !unused) return;
	char path[1100];
	cache_path("codes.cache", path, sizeof(path));
	FILE* f = fopen(path, "w");
	if (!f) return;
	static const char* const sys[] = { "-", "dc", "psx" };
	fprintf(f, "codes 2 %s\n", RETRODS_VERSION);
	for (int i = 0; i < nCodeCache; ++i) {
		const CodeCache* c = &codeCache[i];
		if (c->used) fprintf(f, "%lld %lld %s %s %s\n", c->size, c->mtime, c->code[0] ? c->code : "-", sys[c->chd], c->path);
	}
	fclose(f);
}

static int scanCodes, scanPatches; /* (this scan's: codes read from their files, games a patch beside was looked for) */

static bool is_chd(const char* path) {
	const char* dot = strrchr(path, '.');
	return dot && !strcasecmp(dot, ".chd");
}

/* Is "no game in it" a file's own answer, to be remembered? Only for a file
 * that's the whole game and can be read: a .gdi or a .cue goes by its
 * tracks' files, which may still be on their way (and costs little to ask). */
static bool no_code_sure(const char* path) {
	const char* dot = strrchr(path, '.');
	if (!emu_is_archive_name(path) && !is_chd(path) && !(dot && !strcasecmp(dot, ".pbp"))) return false;
	FILE* f = fopen(path, "rb");
	bool ok = f && fgetc(f) != EOF;
	if (f) fclose(f);
	return ok;
}

/* The game code (emu.h gameCode: the ROM's CRC32), read once per file. */
static bool game_code(const char* path, const struct stat* st, char code[GAME_CODE_N]) {
	CodeCache* c = code_cache_find(path);
	bool chd = is_chd(path);
	if (c && c->size == (long long) st->st_size && c->mtime == (long long) st->st_mtime && (!chd || c->chd != CC_NOT_ASKED)) {
		c->used = true;
		if (chd) system_chd_known(path, c->chd == CC_DREAMCAST);
		memcpy(code, c->code, GAME_CODE_N);
		return code[0] != 0;
	}
	++scanCodes;
	bool ok = emu_rom_code(path, code);
	if (!ok) {
		if (emu_is_archive_name(path)) fprintf(stderr, "library: no SNES ROM in %s\n", path);
		if (!no_code_sure(path)) return false;
		memset(code, 0, GAME_CODE_N);
	}
	int sys = !chd ? CC_NOT_ASKED : system_for_path(path)->id == SYS_DC ? CC_DREAMCAST : CC_PLAYSTATION;
	if (c) { /* (the file changed, or its system wasn't kept) */
		c->size = st->st_size, c->mtime = st->st_mtime, c->used = true, c->chd = sys;
		memcpy(c->code, code, GAME_CODE_N);
	} else {
		CodeCache n = { .size = st->st_size, .mtime = st->st_mtime, .chd = sys, .used = true };
		memcpy(n.code, code, GAME_CODE_N);
		snprintf(n.path, sizeof(n.path), "%s", path);
		code_cache_add(&n);
	}
	codeCacheDirty = true;
	return ok;
}

/* Folders read in this scan, by identity: the same folder can be listed
 * twice under different names (Android's shared storage ignores case, so
 * ROMs/gba is ROMs/GBA; a symlink; a repeated rom_dir entry). With their
 * times, and the rom_dir folders that couldn't be read: back from a game,
 * the list is kept as it is when none of them changed (issue #49). As many
 * as there are (once 256 at most: a folder for each .gdi, and every return
 * from a game read the whole library again, #192) */
static struct {
	dev_t dev;
	ino_t ino;
	long long mtime, mtimeNs; /* (-1: wasn't there) */
	char path[1024];
}* seenDirs;
static int nSeenDirs, capSeenDirs;
static bool seenLost; /* (no memory for one: always scanned again) */

static void dir_time(const struct stat* st, long long* s, long long* ns) {
	*s = (long long) st->st_mtime;
#if defined(__linux__) || defined(__ANDROID__)
	*ns = (long long) st->st_mtim.tv_nsec;
#else
	*ns = 0;
#endif
}

static void dir_note(const char* d, const struct stat* st) {
	if (nSeenDirs == capSeenDirs) {
		int cap = capSeenDirs ? capSeenDirs * 2 : 64;
		void* more = realloc(seenDirs, sizeof(*seenDirs) * (size_t) cap);
		if (!more) {
			seenLost = true;
			return;
		}
		seenDirs = more, capSeenDirs = cap;
	}
	seenDirs[nSeenDirs].dev = st ? st->st_dev : 0;
	seenDirs[nSeenDirs].ino = st ? st->st_ino : 0;
	if (st) dir_time(st, &seenDirs[nSeenDirs].mtime, &seenDirs[nSeenDirs].mtimeNs);
	else seenDirs[nSeenDirs].mtime = seenDirs[nSeenDirs].mtimeNs = -1;
	snprintf(seenDirs[nSeenDirs].path, sizeof(seenDirs[0].path), "%s", d);
	++nSeenDirs;
}

static bool dir_seen(const char* d, const struct stat* st) {
	for (int i = 0; i < nSeenDirs; ++i) {
		if (seenDirs[i].mtime >= 0 && seenDirs[i].dev == st->st_dev && seenDirs[i].ino == st->st_ino) return true;
	}
	return false;
}

/* What the last full scan listed with (anything else: scan again) */
static bool scanned;
static char scannedRomDir[sizeof(((Config*) 0)->romDir)], scannedPsxDir[sizeof(((Config*) 0)->psxDir)], scannedDcDir[sizeof(((Config*) 0)->dcDir)],
            scannedXboxDir[sizeof(((Config*) 0)->xboxDir)];
static bool scannedShowAll, scannedNameTags;

/* Has anything the list was made from changed since the last scan? */
static bool library_changed(const Config* cfg) {
	if (!scanned || seenLost || strcmp(scannedRomDir, cfg->romDir) || strcmp(scannedPsxDir, cfg->psxDir) || strcmp(scannedDcDir, cfg->dcDir) ||
	    strcmp(scannedXboxDir, cfg->xboxDir) || scannedShowAll != cfg->showAll || scannedNameTags != cfg->nameTags)
		return true;
	for (int i = 0; i < nSeenDirs; ++i) {
		struct stat st;
		bool there = stat(seenDirs[i].path, &st) == 0 && S_ISDIR(st.st_mode);
		if (!there || seenDirs[i].mtime < 0) {
			if (there != (seenDirs[i].mtime >= 0)) return true;
			continue;
		}
		long long t, ns;
		dir_time(&st, &t, &ns);
		if (st.st_dev != seenDirs[i].dev || st.st_ino != seenDirs[i].ino || t != seenDirs[i].mtime || ns != seenDirs[i].mtimeNs)
			return true;
	}
	return false;
}

/* A slow scan (a big library, a slow card) shows that it's under way
 * instead of a black screen (issue #49): from 0.3 s in, ten times a second. */
static Uint32 scanStart, scanDrawn;
static int scanFiles;
static void scan_progress(void);

/* A disc dump's version off its name ("Sonic Adventure 2 v1.008": the
 * owner, Dec 19, 2026: the title, no version numbers): a word that is v,
 * digits, a dot, digits. */
static void strip_version(char* name) {
	for (char* p = name; *p; ++p) {
		if (*p != 'v' || (p > name && p[-1] != ' ')) continue;
		char* q = p + 1;
		if (*q < '0' || *q > '9') continue;
		while (*q >= '0' && *q <= '9') ++q;
		if (*q != '.' || q[1] < '0' || q[1] > '9') continue;
		++q;
		while (*q >= '0' && *q <= '9') ++q;
		if (*q && *q != ' ') continue;
		while (*q == ' ') ++q;
		memmove(p, q, strlen(q) + 1);
		size_t n = strlen(name);
		while (n && name[n - 1] == ' ') name[--n] = 0;
		return;
	}
}

/* Drops the tags from a file name, "(USA)", "(En,Fr,De)", "[!]" and the
 * like (name_tags = 1 keeps them): the flag tells regional copies apart.
 * A name that is nothing but tags is left as it is. */
static void strip_tags(char* name) {
	char out[sizeof(((GameEntry*) 0)->name)];
	size_t n = 0;
	int depth = 0;
	for (const char* p = name; *p && n + 1 < sizeof(out); ++p) {
		if (*p == '(' || *p == '[') ++depth;
		else if ((*p == ')' || *p == ']') && depth) --depth;
		else if (!depth) out[n++] = *p;
	}
	out[n] = 0;
	/* collapse the spaces the tags leave behind */
	char* o = out;
	for (char* q = out; *q; ++q) {
		if (*q == ' ' && (o == out || o[-1] == ' ')) continue;
		*o++ = *q;
	}
	while (o > out && (o[-1] == ' ' || o[-1] == '-')) --o;
	*o = 0;
	if (out[0]) strcpy(name, out);
}

/* Its patches (GEN-9): beside it, and the ones switched on in its folder;
 * their sizes and times (and the choice's) in its ROM checksum's key.
 * `file` is the ROM's file name; beside: look for a patch beside it (the
 * scan knows from the folder's listing that most games have none, #192). */
static void entry_patches(const Config* cfg, GameEntry* g, const char* file, long long size, long long mtime, bool beside) {
	g->size = size;
	g->mtime = mtime;
	g->patch[0] = 0;
	char pp[1100];
	struct stat ps;
	scanPatches += beside;
	if (beside && patch_find(g->path, pp, sizeof(pp)) && stat(pp, &ps) == 0) {
		snprintf(g->patch, sizeof(g->patch), "%s", patch_name(pp));
		g->size += (long long) ps.st_size;
		if ((long long) ps.st_mtime > g->mtime) g->mtime = (long long) ps.st_mtime;
	}
	GamePaths gpx;
	char base[256];
	snprintf(base, sizeof(base), "%s", file);
	char* dot = strrchr(base, '.');
	if (dot) *dot = 0;
	snprintf(gpx.patches, sizeof(gpx.patches), "%s/%s.patches", cfg->stateDir, base);
	patch_choice_load(gpx.patches, &g->patchOn);
	if (g->patchOn.nOn) {
		char dir[1024], pf[1400];
		patch_folder(cfg, g->path, g->code, dir, sizeof(dir), false);
		bool any = false;
		for (int i = 0; i < g->patchOn.nOn; ++i) {
			snprintf(pf, sizeof(pf), "%s/%s", dir, g->patchOn.on[i]);
			if (stat(pf, &ps) != 0) continue;
			size_t l = strlen(g->patch);
			snprintf(g->patch + l, sizeof(g->patch) - l, "%s%s", l ? " + " : "", g->patchOn.on[i]);
			g->size += (long long) ps.st_size;
			if ((long long) ps.st_mtime > g->mtime) g->mtime = (long long) ps.st_mtime;
			any = true;
		}
		/* (the choice's time too: the same patches in another order) */
		if (any && stat(gpx.patches, &ps) == 0 && (long long) ps.st_mtime > g->mtime) g->mtime = (long long) ps.st_mtime;
	}
}

/* a folder's file or folder, as listed */
typedef struct {
	char name[256];
	bool file, patch; /* (surely a file; a patch's name) */
} Listed;

static void scan_dir(Config* cfg, const char* d, int depth) {
	struct stat ds;
	if (stat(d, &ds) != 0 || !S_ISDIR(ds.st_mode)) {
		if (depth == 0) {
			fprintf(stderr, "library: cannot open %s\n", d);
			dir_note(d, NULL); /* (listed if it turns up) */
		}
		return;
	}
	if (dir_seen(d, &ds)) {
		fprintf(stderr, "library: %s already listed\n", d);
		return;
	}
	DIR* dir = opendir(d);
	if (!dir) {
		if (depth == 0) fprintf(stderr, "library: cannot open %s\n", d);
		dir_note(d, NULL);
		return;
	}
	dir_note(d, &ds);
	/* (the whole listing first: a game's patch may come after it) */
	struct dirent* de;
	Listed* l = NULL;
	int nl = 0, cap = 0, np = 0;
	while ((de = readdir(dir))) {
		if (de->d_name[0] == '.') continue;
		if (nl == cap) {
			cap = cap ? cap * 2 : 64;
			l = realloc(l, sizeof(*l) * (size_t) cap);
		}
		Listed* e = &l[nl++];
		snprintf(e->name, sizeof(e->name), "%s", de->d_name);
		e->patch = patch_is_name(e->name);
		np += e->patch;
#ifdef DT_REG
		e->file = de->d_type == DT_REG;
#else
		e->file = false;
#endif
	}
	closedir(dir);
	for (int i = 0; i < nl; ++i) {
		const char* name = l[i].name;
		++scanFiles;
		scan_progress();
		char full[1024];
		snprintf(full, sizeof(full), "%s/%s", d, name);
		/* (a file that isn't a ROM, a save or a picture: no need to look at it) */
		if (l[i].file && !emu_is_rom_name(name)) continue;
		struct stat st;
		if (stat(full, &st) != 0) continue;
		if (S_ISDIR(st.st_mode)) {
			if (depth < 3 && strcasecmp(name, "images") && strcasecmp(name, "videos") &&
			    strcasecmp(name, "manuals")) {
				scan_dir(cfg, full, depth + 1);
			}
			continue;
		}
		if (!emu_is_rom_name(name)) continue;
		const char* ext = strrchr(name, '.');
		GameEntry g;
		memset(&g, 0, sizeof(g));
		snprintf(g.path, sizeof(g.path), "%s", full);
		if (!game_code(g.path, &st, g.code)) continue;
		{
			/* (its module's word, modules.h: a game with a second screen of its
			 * own; every Dreamcast game: the console's own second screen, its
			 * VMU, is the second screen) */
			const GameModule* mod = module_for_path(g.path, g.code);
			g.supported = mod && mod->secondScreen;
		}
#ifdef RETRODS_SIDE_CODES
		/* a side build lists only its game's releases (the Makefile's SIDE_CODES) */
		if (!strstr(RETRODS_SIDE_CODES, g.code)) continue;
#endif
		/* Only the games with a second screen, until the player asks for
		 * every one (Supported Games > Show all games: show_all); those then
		 * tagged "Single screen only". (Before its patches are looked for:
		 * issue #49) */
		if (!g.supported && !cfg->showAll) continue;
		bool beside = false;
		for (int k = 0; np && k < nl && !beside; ++k) beside = l[k].patch && patch_is_beside(l[k].name, name);
		entry_patches(cfg, &g, name, (long long) st.st_size, (long long) st.st_mtime, beside);
		int n = (int) (ext - name);
		if (n >= (int) sizeof(g.name)) n = sizeof(g.name) - 1;
		memcpy(g.name, name, n);
		for (char* c = g.name; *c; ++c) {
			if (*c == '_') *c = ' ';
		}
		if (!cfg->nameTags) strip_tags(g.name);
		if (!cfg->nameTags && system_for_path(g.path) && system_for_path(g.path)->id == SYS_DC) strip_version(g.name);
		if (nGames == capGames) {
			capGames = capGames ? capGames * 2 : 64;
			games = realloc(games, sizeof(*games) * capGames);
		}
		games[nGames++] = g;
	}
	free(l);
}


/* ------------------------------------------- ROM checksums (GEN-8) */
/* Is the selected game's ROM the game as released, a romhack RetroDS knows,
 * or modified? Its CRC32 against the known dumps and mods (profile_dump).
 * Reading a whole ROM takes a moment, so it's done once per file, for the
 * selected game only, on a worker thread (inline with RETRODS_SYNC=1), and
 * remembered in
 * cache/roms.cache, lines "size mtime crc32 patch path" (crc32 0:
 * unreadable; the ROM as played: patched when a patch file beside it fits,
 * patch its PatchResult, GEN-9). */
typedef struct {
	long long size, mtime;
	uint32_t crc;
	int patch;
	char path[1024];
} RomCrc;
static RomCrc* romCrcs;
static int nRomCrcs;
static bool romCrcsDirty;
static pthread_mutex_t crcLock = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t crcWake = PTHREAD_COND_INITIALIZER;
static RomCrc crcWant; /* the next file to read (path "": none) */
static char crcWantFiles[PATCH_ON_MAX + 1][1024]; /* and the patches to apply to it, in order (GEN-9) */
static const Config* crcCfg;       /* (the settings, for the patches' folder: set by scan) */
static int crcWantN;
static bool crcThread;
static unsigned crcGen; /* bumped as a checksum is worked out (crcLock) */

/* (crcLock held) */
static RomCrc* rom_crc_find(const char* path, long long size, long long mtime) {
	for (int i = 0; i < nRomCrcs; ++i) {
		if (romCrcs[i].size == size && romCrcs[i].mtime == mtime && !strcmp(romCrcs[i].path, path)) return &romCrcs[i];
	}
	return NULL;
}

/* (crcLock held) */
static void rom_crc_put(const RomCrc* c) {
	RomCrc* old = rom_crc_find(c->path, c->size, c->mtime);
	if (old) {
		*old = *c;
	} else {
		romCrcs = realloc(romCrcs, sizeof(*romCrcs) * (nRomCrcs + 1));
		romCrcs[nRomCrcs++] = *c;
	}
	romCrcsDirty = true;
	++crcGen;
}

/* (libmgba's; its header, mgba-util/crc32.h, wants zlib.h, which isn't on
 * every build's include path) */

static uint32_t rom_crc_read(const char* path, char files[][1024], int nFiles, int* patch) {
	size_t n = 0;
	uint8_t* buf = emu_rom_read_patched(path, files, nFiles, &n, patch, NULL);
	uint32_t crc = buf ? emu_crc32(0, buf, n) : 0;
	free(buf);
	return crc;
}

static void* rom_crc_worker(void* arg) {
	(void) arg;
	setpriority(PRIO_PROCESS, (id_t) syscall(SYS_gettid), 19); /* (background work: the game first) */
	pthread_mutex_lock(&crcLock);
	for (;;) {
		while (!crcWant.path[0]) pthread_cond_wait(&crcWake, &crcLock);
		RomCrc c = crcWant;
		char files[PATCH_ON_MAX + 1][1024];
		int nf = crcWantN;
		memcpy(files, crcWantFiles, sizeof(files));
		crcWant.path[0] = 0;
		pthread_mutex_unlock(&crcLock);
		c.crc = rom_crc_read(c.path, files, nf, &c.patch);
		pthread_mutex_lock(&crcLock);
		rom_crc_put(&c);
	}
	return NULL;
}

static void rom_crc_load(const Config* cfg) {
	pthread_mutex_lock(&crcLock);
	if (!romCrcs) {
		char path[1100];
		cache_path("roms.cache", path, sizeof(path));
		FILE* f = fopen(path, "r");
		RomCrc c;
		while (f && fscanf(f, "%lld %lld %x %d %1023[^\n]", &c.size, &c.mtime, &c.crc, &c.patch, c.path) == 5) {
			romCrcs = realloc(romCrcs, sizeof(*romCrcs) * (nRomCrcs + 1));
			romCrcs[nRomCrcs++] = c;
		}
		if (f) fclose(f);
	}
	pthread_mutex_unlock(&crcLock);
}

static void rom_crc_save(const Config* cfg) {
	pthread_mutex_lock(&crcLock);
	if (romCrcsDirty) {
		char path[1100];
		cache_path("roms.cache", path, sizeof(path));
		FILE* f = fopen(path, "w");
		if (f) {
			for (int i = 0; i < nRomCrcs; ++i)
				fprintf(f, "%lld %lld %08x %d %s\n", romCrcs[i].size, romCrcs[i].mtime, romCrcs[i].crc, romCrcs[i].patch,
				        romCrcs[i].path);
			fclose(f);
			romCrcsDirty = false;
		}
	}
	pthread_mutex_unlock(&crcLock);
}

/* The game's ROM checksum if it's known; if not, asks for it (only supported
 * games: the others have no list of dumps to check it against). */
static bool game_crc(const GameEntry* g, uint32_t* crc, int* patch) {
	const System* sys = system_for_path(g->path);
	if (!g->supported || !sys || sys->fullPath) return false; /* (a disc: its code is its serial) */
	pthread_mutex_lock(&crcLock);
	RomCrc* c = rom_crc_find(g->path, g->size, g->mtime);
	bool have = c != NULL;
	if (have) {
		*crc = c->crc;
		*patch = c->patch;
	}
	else if (strcmp(crcWant.path, g->path)) {
		crcWant.size = g->size;
		crcWant.mtime = g->mtime;
		snprintf(crcWant.path, sizeof(crcWant.path), "%s", g->path);
		crcWantN = crcCfg ? patch_plan(crcCfg, g->path, g->code, &g->patchOn, crcWantFiles, PATCH_ON_MAX + 1) : 0;
		if (!crcThread && !(getenv("RETRODS_SYNC") && atoi(getenv("RETRODS_SYNC")))) {
			pthread_t t;
			crcThread = pthread_create(&t, NULL, rom_crc_worker, NULL) == 0;
			if (crcThread) pthread_detach(t);
		}
		if (crcThread) {
			pthread_cond_signal(&crcWake);
		} else { /* (no threads, or RETRODS_SYNC: now) */
			RomCrc w = crcWant;
			crcWant.path[0] = 0;
			pthread_mutex_unlock(&crcLock);
			w.crc = rom_crc_read(w.path, crcWantFiles, crcWantN, &w.patch);
			pthread_mutex_lock(&crcLock);
			rom_crc_put(&w);
			*crc = w.crc;
			*patch = w.patch;
			have = true;
		}
	}
	pthread_mutex_unlock(&crcLock);
	return have && *crc;
}

static unsigned rom_crc_generation(void) {
	pthread_mutex_lock(&crcLock);
	unsigned g = crcGen;
	pthread_mutex_unlock(&crcLock);
	return g;
}

static void scan_progress(void) {
	if (getenv("RETRODS_SYNC") && atoi(getenv("RETRODS_SYNC"))) return; /* (tests: exact frames) */
	Uint32 now = ui_clock_ms();
	if (now - scanStart < 300 || now - scanDrawn < 100) return;
	scanDrawn = now;
	ui_events(); /* (keeps the system from thinking the app has hung) */
	ui_clear();
	for (int scr = 0; scr < nScreens; ++scr) {
		SDL_Rect r = screens[scr].rect;
		float px = ui_px(scr);
		ui_fill(scr, (SDL_Rect) { 0, 0, r.w, r.h }, C_BG);
		ui_label(scr, r.w / 2, r.h / 2 - px * 6, px * 6, "Loading games...", C_TEXT);
		char line[96];
	{
		char files[80], games[80]; /* (two counts, each with its own plural; the language's own joiner puts them together) */
		snprintf(files, sizeof(files), trn("%d file checked", "%d files checked", scanFiles), scanFiles);
		snprintf(games, sizeof(games), trn("%d game found", "%d games found", nGames), nGames);
		snprintf(line, sizeof(line), tr("%s, %s"), files, games);
	}
		ui_font_text(scr, TF_BODY, r.w / 2, r.h / 2 + px * 8, px * 4, line, C_DIM, 0);
	}
	list_present();
}

/* The folder chosen for a system's games (Settings > Folders), "" when none
 * is: the PlayStation's and the Dreamcast's (the Super Nintendo's is the
 * ROM folder itself) */
static const char* system_dir(const Config* cfg, int sys) {
	return sys == SYS_PSX ? cfg->psxDir : sys == SYS_DC ? cfg->dcDir : "";
}

/* A system's games with no folder chosen for them: the folder with the
 * system's name beside a Super Nintendo folder d, when it's there
 * (ROMs/psx and ROMs/dreamcast beside ROMs/snes). Each system goes by its
 * own setting, whatever the others' are (#196). The Dreamcast's is looked
 * for beside any folder; the others' only beside one itself named after a
 * system, as before #196. */
static void scan_siblings(Config* cfg, const char* d) {
	char dir[1024];
	snprintf(dir, sizeof(dir), "%s", d);
	size_t len = strlen(dir);
	while (len > 1 && dir[len - 1] == '/') dir[--len] = 0;
	char* slash = strrchr(dir, '/');
	if (!slash) return;
	bool named = false;
	for (int i = 0; i < SYS_COUNT && !named; ++i) named = !strcasecmp(slash + 1, system_get(i)->key);
	for (int i = 0; i < SYS_COUNT; ++i) {
		const char* key = system_get(i)->key;
		if (!strcasecmp(slash + 1, key) || system_dir(cfg, i)[0]) continue;
		if (!named && i != SYS_DC) continue;
		char other[1100];
		snprintf(other, sizeof(other), "%.*s/%s", (int) (slash - dir), dir, key);
		struct stat st;
		if (!stat(other, &st) && S_ISDIR(st.st_mode)) scan_dir(cfg, other, 0);
	}
}

/* (behind the band before RetroDX, and until it's closed: black, #128) */
static void draw_black(void) {}

/* RetroDS is back in front (Android) */
static void on_front(void) {
	update_auto_check();
	retrodx_returned();
}

/* NFL 2K5 in the Xbox games folder (#128): its own entry, played in RetroDX */
static void add_xbox(void* ud, const char* path, const char* name, const char* code) {
	const Config* cfg = ud;
	GameEntry g;
	memset(&g, 0, sizeof(g));
	snprintf(g.path, sizeof(g.path), "%s", path);
	snprintf(g.name, sizeof(g.name), "%s", name);
	if (!cfg->nameTags) strip_tags(g.name);
	snprintf(g.code, sizeof(g.code), "%s", code);
	g.supported = true;
	struct stat st;
	if (!stat(path, &st)) g.size = (long long) st.st_size, g.mtime = (long long) st.st_mtime;
	if (nGames == capGames) {
		capGames = capGames ? capGames * 2 : 64;
		games = realloc(games, sizeof(*games) * capGames);
	}
	games[nGames++] = g;
}

/* ---- the tabs (#194; docs/MENUS.md, The game list): the games are sorted
 * by tab, then by name, so the lit tab's are a stretch of them: a game's
 * place in games[] is the same whichever tab is lit */
static ConsoleTab tabs[CONSOLE_COUNT];
static int nTabs, tab;  /* (tab: the lit one) */
static int tabAt, nTab; /* its games: games[tabAt] and on, so many */
/* each tab's game and how far it was scrolled, kept by its first console: a
 * tab that splits, or shares again, keeps its place */
static struct {
	char game[1024];
	int scroll;
} tabKept[CONSOLE_COUNT];

static int tab_lead(int t) {
	int c = 0;
	while (c < CONSOLE_COUNT - 1 && !(tabs[t].has >> c & 1)) ++c;
	return c;
}

/* The letters the lit tab's names start with, first to last, and each one's
 * first game: the letters down the side of a long tab */
#define LETTERS_MAX 32
static struct {
	char s[4]; /* "A"; "#" a digit or a sign; "\xE2\x80\xA6" (...) a letter of another alphabet */
	int game;
} letters[LETTERS_MAX];
static int nLetters;
static const char* letter_of(const char* name) {
	static char l[2];
	unsigned char c = (unsigned char) name[0];
	if (c >= 0x80) return "\xE2\x80\xA6";
	l[0] = isalpha(c) ? (char) toupper(c) : '#';
	return l;
}
static void tab_light(int t) {
	tab = SDL_clamp(t, 0, SDL_max(0, nTabs - 1));
	tabAt = nTab = nLetters = 0;
	for (int i = 0; i < tab && i < nTabs; ++i) tabAt += tabs[i].games;
	if (tab < nTabs) nTab = tabs[tab].games;
	for (int i = tabAt; i < tabAt + nTab; ++i) {
		const char* l = letter_of(games[i].name);
		if ((nLetters && !strcmp(letters[nLetters - 1].s, l)) || nLetters == LETTERS_MAX) continue;
		snprintf(letters[nLetters].s, sizeof(letters[0].s), "%s", l), letters[nLetters++].game = i;
	}
}
/* the game's letter in letters[] */
static int letter_at(int game) {
	int k = 0;
	while (k + 1 < nLetters && letters[k + 1].game <= game) ++k;
	return k;
}
/* the games put under their tabs and sorted; the tab lit before is lit still, by its console */
static void tabs_make(void) {
	int n[CONSOLE_COUNT] = { 0 }, lead = nTabs ? tab_lead(tab) : 0;
	for (int i = 0; i < nGames; ++i) ++n[games[i].console = console_of(games[i].path, games[i].code)];
	nTabs = console_tabs(n, tabs);
	conmenu_games(n);
	for (int i = 0; i < nGames; ++i) games[i].tab = console_tab(tabs, nTabs, games[i].console);
	if (nGames > 1) qsort(games, nGames, sizeof(*games), cmp_games); /* (none found: no list to sort, and no pointer to give qsort) */
	tab_light(console_tab(tabs, nTabs, lead));
}

/* the lit tab's game: the one kept for it, else its first (-1: no games) */
static int tab_game(void) {
	if (!nTab) return -1;
	const char* kept = tabKept[tab_lead(tab)].game;
	for (int i = tabAt; i < tabAt + nTab && kept[0]; ++i)
		if (!strcmp(games[i].path, kept)) return i;
	return tabAt;
}
static void tab_keep(int sel, int scroll) {
	if (sel < 0 || sel >= nGames) return;
	int lead = tab_lead(games[sel].tab);
	snprintf(tabKept[lead].game, sizeof(tabKept[0].game), "%s", games[sel].path);
	tabKept[lead].scroll = scroll;
}

/* <state_dir>/list_tabs.txt: the tab lit last, and each one's game, for the next start */
static void tabs_write(const Config* cfg) {
	char path[1100];
	snprintf(path, sizeof(path), "%s/list_tabs.txt", cfg->stateDir);
	FILE* f = nTabs ? fopen(path, "w") : NULL;
	if (!f) return;
	fprintf(f, "tab %s\n", console_key(tab_lead(tab)));
	for (int c = 0; c < CONSOLE_COUNT; ++c)
		if (tabKept[c].game[0]) fprintf(f, "%s %s\n", console_key(c), tabKept[c].game);
	fclose(f);
}
/* the console of the tab lit last (-1: none known) */
static int tabs_read(const Config* cfg) {
	char path[1100], line[1100];
	int lit = -1;
	snprintf(path, sizeof(path), "%s/list_tabs.txt", cfg->stateDir);
	FILE* f = fopen(path, "r");
	while (f && fgets(line, sizeof(line), f)) {
		line[strcspn(line, "\r\n")] = 0;
		char* v = strchr(line, ' ');
		if (!v) continue;
		*v++ = 0;
		for (int c = 0; c < CONSOLE_COUNT; ++c) {
			if (!strcmp(line, "tab") && !strcmp(v, console_key(c))) lit = c;
			if (!strcmp(line, console_key(c))) snprintf(tabKept[c].game, sizeof(tabKept[0].game), "%s", v);
		}
	}
	if (f) fclose(f);
	return lit;
}

/* ---- games on more than one disc (#259, docs/games/dreamcast.md, DC-15) */

static bool dc_entry(const GameEntry* g) {
	const System* s = system_for_path(g->path);
	return s && s->id == SYS_DC;
}

/* how alike two discs' paths are: the letters they start with, then the same kind of file */
static int path_like(const char* a, const char* b) {
	int n = 0;
	while (a[n] && a[n] == b[n]) ++n;
	const char *da = strrchr(a, '.'), *db = strrchr(b, '.');
	return n * 2 + (da && db && !strcasecmp(da, db));
}

/* The file a game on discs is listed by: its first disc's; one whose discs
 * are games of their own, the one played last, so its page and picture are
 * that one's. */
static void set_entry_path(const Config* cfg, GameEntry* g, const DiscSet* s) {
	snprintf(g->path, sizeof(g->path), "%s", s->names ? s->path[discset_in(cfg, s) - 1] : discset_lead(s));
}

/* The discs of a set made one entry: the same product number, each another
 * disc of as many, by their headers. Only where a code says there may be
 * more ("T1204N-2" is there) are headers read again. The lowest disc is the
 * game; where there are two of it (a .gdi and a .chd, a patched copy), each
 * is one, with the later discs most like it by path. */
static void group_discs(const Config* cfg) {
	typedef struct {
		int game, disc, of;
		char product[16];
	} Part;
	Part* part = NULL;
	int n = 0;
	discsets_clear();
	for (int i = 0; i < nGames; ++i) {
		size_t l = strlen(games[i].code);
		if (l < 3 || games[i].code[l - 2] != '-' || games[i].code[l - 1] < '2' || games[i].code[l - 1] > '9' || !dc_entry(&games[i])) continue;
		/* a later disc, by its code: itself, and every disc with its number */
		char product[GAME_CODE_N];
		snprintf(product, sizeof(product), "%.*s", (int) l - 2, games[i].code);
		for (int k = 0; k < nGames; ++k) {
			size_t p = strlen(product);
			if (strncmp(games[k].code, product, p) || (games[k].code[p] && (games[k].code[p] != '-' || strlen(games[k].code) != p + 2)) || !dc_entry(&games[k])) continue;
			bool have = false;
			for (int j = 0; j < n && !have; ++j) have = part[j].game == k;
			Part* more = have ? NULL : realloc(part, sizeof(*part) * (size_t) (n + 1));
			if (!more) continue;
			part = more;
			part[n].game = k;
			if (disc_dc_set(games[k].path, part[n].product, &part[n].disc, &part[n].of) && part[n].of > 1 && part[n].disc <= DISC_SET_MAX) ++n;
		}
	}
	bool* gone = calloc((size_t) SDL_max(1, nGames), sizeof(bool));
	DiscSet* s = malloc(sizeof(*s));
	for (int i = 0; i < n && gone && s; ++i) {
		int first = part[i].disc;
		for (int k = 0; k < n; ++k)
			if (part[k].of == part[i].of && !strcmp(part[k].product, part[i].product) && part[k].disc < first) first = part[k].disc;
		if (part[i].disc != first) {
			gone[part[i].game] = true;
			continue;
		}
		GameEntry* g = &games[part[i].game];
		memset(s, 0, sizeof(*s));
		s->of = part[i].of;
		snprintf(s->product, sizeof(s->product), "%s", part[i].product);
		int like[DISC_SET_MAX] = { 0 };
		for (int k = 0; k < n; ++k) {
			int d = part[k].disc - 1;
			if (part[k].of != part[i].of || strcmp(part[k].product, part[i].product) || (d == first - 1 && k != i)) continue;
			int a = 1 + path_like(games[part[k].game].path, g->path);
			if (a > like[d]) like[d] = a, snprintf(s->path[d], sizeof(s->path[d]), "%s", games[part[k].game].path);
		}
		if (!discset_add(s)) continue;
		const DiscSet* set = discset_of(g->path);
		snprintf(g->code, sizeof(g->code), "%s", s->product);
		discset_strip_name(g->name);
		int left = discset_adopt(cfg, set);
		if (left) ui_osd_long(trn("All ten slots are taken: %d state of a later disc stays under its own name", "All ten slots are taken: %d states of a later disc stay under their own name", left), left);
		fprintf(stderr, "library: %s: a game on %d discs, %d there\n", g->name, set->of, discset_there(set));
		/* (its path last: it may be another disc's than the one it was found by) */
		set_entry_path(cfg, g, set);
	}
	int to = 0;
	for (int i = 0; i < nGames && gone; ++i)
		if (!gone[i]) games[to++] = games[i];
	if (gone) nGames = to;
	free(part), free(gone), free(s);
}

/* a game's disc or cartridge label asked for (gamepic.h): each of a set's
 * discs has its own (the first disc's asked last here, so it's the first
 * fetched when they go in front) */
static void want_pictures(const GameEntry* g, bool first) {
	const DiscSet* s = discset_of(g->path);
	if (!s) gamepic_want(g->code, g->path, first);
	for (int k = DISC_SET_MAX; s && k > 0; --k) {
		char code[16];
		if (s->path[k - 1][0]) gamepic_want(discset_code(s, k, code), s->path[k - 1], first);
	}
}

static void scan(Config* cfg) {
	free(games);
	games = NULL;
	nGames = capGames = 0;
	char dirs[1024];
	snprintf(dirs, sizeof(dirs), "%s", cfg->romDir);
	char* save;
	nSeenDirs = 0;
	seenLost = false;
	scanCodes = scanPatches = 0;
	int chdOpens = disc_chd_opens(), foldersMade = mkdirs_count();
	scanStart = ui_clock_ms();
	scanDrawn = 0;
	scanFiles = 0;
	code_cache_load(cfg);
	rom_crc_load(cfg);
	crcCfg = cfg;
	for (char* d = strtok_r(dirs, ":", &save); d; d = strtok_r(NULL, ":", &save)) {
		scan_dir(cfg, d, 0);
		scan_siblings(cfg, d); /* (a system with no folder chosen: the one beside) */
	}
	for (int i = 0; i < SYS_COUNT; ++i)
		if (system_dir(cfg, i)[0]) scan_dir(cfg, system_dir(cfg, i), 0);
	retrodx_scan(cfg, add_xbox, cfg); /* (the Xbox games folder: NFL 2K5, played in RetroDX) */
	code_cache_save(cfg);
	group_discs(cfg);
	tabs_make();
	/* (no region flags yet: SNES game codes are checksums, with no region
	 * letter to tell one release of a game from another's) */
	for (int i = 0; i < nGames; ++i) games[i].flag = -1;
	for (int i = 0; i < nGames; ++i) ui_logo_queue(games[i].path, games[i].code);
	scanned = true;
	snprintf(scannedRomDir, sizeof(scannedRomDir), "%s", cfg->romDir);
	snprintf(scannedPsxDir, sizeof(scannedPsxDir), "%s", cfg->psxDir);
	snprintf(scannedDcDir, sizeof(scannedDcDir), "%s", cfg->dcDir);
	snprintf(scannedXboxDir, sizeof(scannedXboxDir), "%s", cfg->xboxDir);
	scannedShowAll = cfg->showAll;
	scannedNameTags = cfg->nameTags;
	fprintf(stderr, "library: %d game(s), %d file(s) in %d folder(s), %llu ms\n", nGames, scanFiles, nSeenDirs,
	        (unsigned long long) (ui_clock_ms() - scanStart));
	fprintf(stderr, "library: read for it: %d code(s), %d .chd opened, %d patch(es) looked for, %d folder(s) made sure of\n", scanCodes, disc_chd_opens() - chdOpens, scanPatches,
	        mkdirs_count() - foldersMade);
}

/* -------------------------------------------------------------- preview */

static SDL_Texture* thumbTex[2]; /* resume screenshot, per view */
static int thumbFor = -2;
static SDL_Texture* logoTex[2];
static int logoW, logoH;
static bool logoPixel;
static uint32_t logoGen;

/* built-in images: our logo, button glyphs, "No save state yet" */
static SDL_Texture* brandTex[BRAND_COUNT][2];
static int brandW[BRAND_COUNT], brandH[BRAND_COUNT];

static void load_brand(void) {
	/* A and B: their letters in the menus' colour, on a white disc (on a
	 * light grey one in the light theme): made again when either changes */
	static SDL_Color inkFor;
	static int lightFor = -1;
	SDL_Color ink = ui_accent_color(AC_SEL_MID);
	if (lightFor != (int) ui_theme_light() || memcmp(&ink, &inkFor, sizeof(ink))) {
		ui_free_image(brandTex[BRAND_BTN_A]);
		ui_free_image(brandTex[BRAND_BTN_B]);
		ui_free_image(brandTex[BRAND_BTN_L1]);
		ui_free_image(brandTex[BRAND_BTN_R1]);
		ui_free_image(brandTex[BRAND_BTN_L2]);
		ui_free_image(brandTex[BRAND_BTN_R2]);
		lightFor = ui_theme_light(), inkFor = ink;
	}
	SDL_Color disc = ui_theme_light() ? ui_key_mid(KEY_PLAIN) : (SDL_Color) { 255, 255, 255, 255 };
	for (int i = 0; i < BRAND_LOGO_PSX; ++i) { /* (the consoles' logos are consoles.c's) */
		if (brandTex[i][0] || brandTex[i][1]) continue;
		if (i == BRAND_BTN_A || i == BRAND_BTN_B) ui_load_brand_inked(i, disc, ink, brandTex[i], &brandW[i], &brandH[i]);
		/* (L1 and R1, by the tabs and in the hint pill, #107: as A and B, their letters in the
		 * menus' colour, the owner, Dec 13, 2026, #123; in the light theme the key the same
		 * light grey, where a white one is lost on the white panel) */
		else if (i == BRAND_BTN_L1 || i == BRAND_BTN_R1 || i == BRAND_BTN_L2 || i == BRAND_BTN_R2) ui_load_brand_inked(i, disc, ink, brandTex[i], &brandW[i], &brandH[i]);
		else ui_load_brand(i, brandTex[i], &brandW[i], &brandH[i]);
	}
}

static void free_brand(void) {
	console_logos_free();
	for (int i = 0; i < BRAND_COUNT; ++i) ui_free_image(brandTex[i]);
}

/* The logo at `at`, RetroDS's place: the console's own (#194). (#95: where the underline leaves
 * from and comes back to; while it's out as the band, the logo without it. #130, #171: a launch
 * animation draws it itself, gliding from here.) */
static void draw_list_logo(int scr, int console, bool light, SDL_Rect at) {
	wipe_brand_at(scr, at, console);
	console_logo_draw(scr, console, light, at, wipe_brand_bare(), 255);
}

/* Draws built-in image `id` at height h with its top-left at x, y; returns the width drawn. */
static int draw_brand(int scr, int id, int x, int y, int h) {
	if (!brandTex[id][0] && !brandTex[id][1]) return 0;
	int w = brandW[id] * h / brandH[id];
	SDL_Rect a = { x, y, w, h };
	if (id == BRAND_LOGO || id == BRAND_LOGO_LIGHT) {
		draw_list_logo(scr, CONSOLE_SNES, id == BRAND_LOGO_LIGHT, a);
		return w;
	}
	ui_image(scr, brandTex[id], brandW[id], brandH[id], "stretch", &a);
	return w;
}

/* s, cut short with "..." if it's wider than maxW in that font and size. */
static void fit_text(char* out, size_t outSize, int font, int capPx, const char* s, int maxW) {
	snprintf(out, outSize, "%s", s);
	if (ui_font_width(font, capPx, out) <= maxW) return;
	size_t n = strlen(out);
	while (n > 0) {
		do --n; while (n > 0 && ((unsigned char) out[n] & 0xC0) == 0x80); /* whole UTF-8 characters */
		snprintf(out, outSize, "%.*s...", (int) n, s);
		if (ui_font_width(font, capPx, out) <= maxW) return;
	}
}

static SDL_Surface* thumbSurf;
SDL_Surface* image_load_mem(const unsigned char* data, size_t size); /* image.c */
static void free_round(void);
static void free_thumbs(void) {
	ui_free_image(logoTex);
	ui_free_image(thumbTex);
	if (thumbSurf) SDL_FreeSurface(thumbSurf), thumbSurf = NULL;
	free_round();
}

/* the shown game's date under its picture ("Continue: ..."), worked out with
 * its picture: game_paths makes folders and looks for older files, slow on
 * Android's shared storage, too slow for every frame (#98: 5 ms a frame) */
static char thumbWhen[120];
static bool continue_label(const char* autoState, const char* thumb, char* out, size_t size);

/* each game's two paths the list needs, worked out once while the list is
 * open (game_paths is slow on Android, #98): forgotten with the list's
 * games (thumbs_forget) */
typedef struct {
	char thumb[1024], autoState[1024];
	bool have;
} ThumbPaths;
static ThumbPaths* thumbPaths;
static int nThumbPaths;
static bool thumbsArt; /* load_thumbs left the ROM's logo out: SteamGridDB's shows */

static void thumbs_forget(void) {
	thumbFor = -2;
	free(thumbPaths), thumbPaths = NULL, nThumbPaths = 0;
}

static const ThumbPaths* thumb_paths(Config* cfg, int idx) {
	if (nThumbPaths != nGames) {
		free(thumbPaths);
		thumbPaths = calloc((size_t) nGames, sizeof(ThumbPaths));
		nThumbPaths = thumbPaths ? nGames : 0;
	}
	static ThumbPaths one;
	ThumbPaths* t = idx < nThumbPaths ? &thumbPaths[idx] : &one;
	if (!t->have || t == &one) {
		GamePaths gp;
		game_paths(cfg, games[idx].path, &gp);
		snprintf(t->thumb, sizeof(t->thumb), "%s", gp.thumb);
		snprintf(t->autoState, sizeof(t->autoState), "%s", gp.autoState);
		t->have = true;
	}
	return t;
}

static void load_thumbs(Config* cfg, int idx) {
	if (idx == thumbFor) return;
	thumbFor = idx;
	free_thumbs();
	thumbWhen[0] = 0;
	if (idx < 0 || idx >= nGames) return;
	const ThumbPaths* gp = thumb_paths(cfg, idx);
	/* (SteamGridDB's logo shown instead: the ROM's isn't decoded) */
	char sgLogo[1100];
	thumbsArt = sgdb_active(cfg) && sgdb_logo_file(games[idx].code, sgLogo, sizeof(sgLogo));
	if (!thumbsArt && ui_load_logo(cfg, games[idx].path, games[idx].code, logoTex, &logoW, &logoH, &logoPixel)) {
		/* drawn at a fixed height rather than a whole-number scale, so filter it */
		for (int v = 0; v < 2; ++v) {
			if (logoTex[v]) SDL_SetTextureScaleMode(logoTex[v], SDL_ScaleModeLinear);
		}
	}
	SDL_Surface* s = SDL_LoadBMP(gp->thumb);
	if (s) {
		thumbSurf = SDL_ConvertSurfaceFormat(s, SDL_PIXELFORMAT_RGBA32, 0);
		SDL_FreeSurface(s);
		if (!continue_label(gp->autoState, gp->thumb, thumbWhen, sizeof(thumbWhen))) thumbWhen[0] = 0;
	}
}

/* "Continue: Nov 24, 7:14 PM" (or the year, when it isn't this year's):
 * when the picture of where the game carries on from was taken */
static bool continue_label(const char* autoState, const char* thumb, char* out, size_t size) {
	struct stat st;
	if (stat(autoState, &st) != 0 && stat(thumb, &st) != 0) return false;
	struct tm t, now;
	time_t n = gamepage_now(); /* (a test's clock, where it has one: #170) */
	localtime_r(&st.st_mtime, &t);
	localtime_r(&n, &now);
	static const char* const mon[12] = { N_("Jan"), N_("Feb"), N_("Mar"), N_("Apr"), N_("May"), N_("Jun"), N_("Jul"), N_("Aug"), N_("Sep"), N_("Oct"), N_("Nov"), N_("Dec")};
	if (t.tm_year != now.tm_year) snprintf(out, size, tr("Continue: %s %d, %d"), tr(mon[t.tm_mon]), t.tm_mday, t.tm_year + 1900);
	else snprintf(out, size, tr("Continue: %s %d, %d:%02d %s"), tr(mon[t.tm_mon]), t.tm_mday, (t.tm_hour + 11) % 12 + 1, t.tm_min, t.tm_hour < 12 ? tr("AM"): tr("PM"));
	return true;
}

/* the picture of where the game carries on from (thumbSurf, the BMP as
 * RGBA32), drawn with its corners rounded as the buttons' are: a texture
 * made at the size it's drawn, its corners cut smooth in its alpha */
static SDL_Texture* thumbRound[2];
static int roundW, roundH, roundR;

static void free_round(void) {
	ui_free_image(thumbRound);
	roundW = roundH = roundR = 0;
}

/* s's corners cut round (radius rad), smooth, in its alpha */
static void round_alpha(SDL_Surface* s, int rad) {
	for (int y = 0; y < s->h; ++y) {
		Uint8* row = (Uint8*) s->pixels + (size_t) y * s->pitch;
		int cy = y < rad ? rad : y >= s->h - rad ? s->h - rad : -1;
		if (cy < 0) continue;
		for (int x = 0; x < s->w; ++x) {
			/* (the distance from the corner's circle, in its corner square) */
			int cx = x < rad ? rad : x >= s->w - rad ? s->w - rad : -1;
			if (cx < 0) continue;
			float dx = x + 0.5f - cx, dy = y + 0.5f - cy;
			float cover = SDL_clamp(rad - SDL_sqrtf(dx * dx + dy * dy) + 0.5f, 0.f, 1.f);
			row[x * 4 + 3] = (Uint8) (row[x * 4 + 3] * cover);
		}
	}
}

/* s (RGBA32) scaled to cover w x h and cut to it, centred: a new surface */
static SDL_Surface* cover_surface(const SDL_Surface* s, int w, int h) {
	float k = SDL_max((float) w / s->w, (float) h / s->h);
	int sw = SDL_max(w, (int) ceilf(s->w * k)), sh = SDL_max(h, (int) ceilf(s->h * k));
	SDL_Surface* big = ui_resample(s, sw, sh);
	SDL_Surface* o = big ? SDL_CreateRGBSurfaceWithFormat(0, w, h, 32, SDL_PIXELFORMAT_RGBA32) : NULL;
	if (o) {
		int ox = (sw - w) / 2, oy = (sh - h) / 2;
		for (int y = 0; y < h; ++y) memcpy((Uint8*) o->pixels + (size_t) y * o->pitch, (Uint8*) big->pixels + (size_t) (y + oy) * big->pitch + (size_t) ox * 4, (size_t) w * 4);
	}
	if (big) SDL_FreeSurface(big);
	return o;
}

/* draws it in a, its corners of radius rad (with a frame f wide in frame,
 * when f > 0) */
static void draw_round_thumb_alpha(int scr, SDL_Rect a, int rad, int f, SDL_Color frame, Uint8 alpha) {
	if (!thumbSurf) return;
	if (a.w != roundW || a.h != roundH || rad != roundR) {
		free_round();
		SDL_Surface* s = ui_resample(thumbSurf, a.w, a.h);
		if (!s) return;
		for (int y = 0; y < a.h; ++y) /* (opaque, then the corners cut) */
			for (int x = 0; x < a.w; ++x) ((Uint8*) s->pixels)[(size_t) y * s->pitch + x * 4 + 3] = 255;
		round_alpha(s, rad);
		if (!ui_load_surface(s, thumbRound, &roundW, &roundH, false)) return;
		roundR = rad;
	}
	frame.a = (Uint8) (frame.a * alpha / 255);
	if (f > 0) ui_fill_round(scr, (SDL_Rect) { a.x - f, a.y - f, a.w + f * 2, a.h + f * 2 }, frame, rad + f);
	ui_fill_round(scr, a, (SDL_Color) { 0, 0, 0, alpha }, rad);
	ui_image_alpha(scr, thumbRound, roundW, roundH, "stretch", &a, alpha);
}


/* ---- A game's page (#170; gamepage.c): open in the list's place, or on its way in or out.
 * pageK: how far, 0 the list to 1 the page. */
static bool pageShown;
static bool achShown; /* its achievements are open over it: the in-game achievements page, on the set the game left (ra.c) */
static float pageK;
#define PAGE_ANIM_MS 380
static struct {
	int dir; /* 1 opening, -1 closing, 0 at rest */
	Uint32 at;
	SDL_Texture* list[2]; /* the list's screen as it was */
	int lw, lh;
	SDL_Rect row; /* the game's row or tile there */
} pageAnim;

/* ---- SteamGridDB's art on the top screen (issue #37): the game's hero,
 * its logo over it, the picture of where it carries on from in a corner */

typedef struct {
	SDL_Texture* tex[2];
	SDL_Texture* shadow[2];
	int w, h, sw, sh, pad; /* (the shadow covers pad more of the picture's pixels on each side) */
	char path[1100];
	long long mtime;
	bool loading;
	int maxW, maxH; /* (the size asked of the loader) */
} ArtPic;
static ArtPic heroPic, sgLogoPic;
static ArtPic brandShade[CONSOLE_COUNT][2]; /* the top left logo, each console's; [1] without its underline (#95) */
static int artFor = -2;
static unsigned artGen;
static SDL_Texture* fadeTex[2][2]; /* a black ramp: [0] to full, [1] to 60% */
static SDL_Texture* bgFadeTex[2];  /* to the list's background */
static SDL_Color bgFadeFor;

static void art_free(ArtPic* p) {
	ui_free_image(p->tex);
	ui_free_image(p->shadow);
	memset(p, 0, sizeof(*p));
}

/* ---- the change from one game's art to the next's (#98): the hero
 * cross-fades (the old going while the new comes in, at once), the logo
 * with a reverse zoom (the new from a little larger down to its size, the
 * old shrinking a little as it goes), the picture of where the game
 * carries on from and its date with the hero; eased as the game start
 * animation is (wipe_ease), so RetroDS's motion is all alike. What fades
 * out goes back to the cache below, and the games either side of the
 * selection (more ahead, the way it's moving) are decoded into it ahead,
 * so a change needn't wait. Moving through the list faster than a change
 * (the D-pad held), the art stays and changes once the selection rests:
 * the games passed aren't faded in. */
#define ART_HERO_MS 340
#define ART_LOGO_MS 280
#define ART_WAIT_MS 250 /* (the old stays this long at most for a new one still being decoded) */
#define ART_SKIP_MS 160 /* moves closer together than this, or the D-pad's repeats: passing through ... */
#define ART_REST_MS 120 /* ... and the art changes once the selection has rested this long */
#define ART_HELD_MS 450 /* (or this long, the D-pad still held: at the list's end) */
static bool listRepeat; /* the selection's last move was the held D-pad's repeat */
static bool listHeld;   /* the D-pad is held */
#define ART_OUTS 2      /* the old ones still going (a new change during one) */
static bool art_ready(const ArtPic* p);

typedef struct {
	ArtPic pic;        /* (its textures; a ROM logo's or the picture's have no path) */
	float from;        /* its opacity when it began going */
	Uint32 at;         /* when (0: waiting for the new one) */
	SDL_Rect rect;     /* where it was drawn */
	bool banner;       /* (a hero: as Banner) */
	char caption[120]; /* (the picture: its date, at cap) */
	SDL_Point cap;
	int capH, textH;
	bool noState; /* (no picture: "No save state yet", textH high, in rect's middle) */
	SDL_Color capC, textC;
} ArtOut;
typedef struct {
	Uint32 ms;
	bool started; /* the shown one's coming in, since at */
	Uint32 at;
	ArtOut out[ART_OUTS]; /* the old ones, the oldest first */
	int nOut;
} ArtFade;
static ArtFade heroF = { ART_HERO_MS }, logoF = { ART_LOGO_MS }, thumbF = { ART_HERO_MS };
static Uint32 artSwitchAt;

static float fade_k(Uint32 at, Uint32 ms, Uint32 now) {
	return at ? SDL_clamp((float) (now - at) / ms, 0.f, 1.f) : 0.f;
}
/* the shown one's opacity (and how far its coming in is) */
static float fade_in_a(const ArtFade* f, Uint32 now) {
	return f->started ? wipe_ease(fade_k(f->at, f->ms, now)) : 0.f;
}
/* an old one's opacity: plainly across the new (dissolve false: logos and
 * words, elsewhere or crossing), or staying longer under a new picture in
 * the same place (dissolve: the hero, the save picture), so the two don't
 * dip to the background between them */
static float fade_out_a(const ArtFade* f, const ArtOut* o, Uint32 now, bool dissolve) {
	if (!o->at) return o->from;
	float e = wipe_ease(fade_k(o->at, f->ms, now));
	return o->from * (dissolve ? 1 - e * e * e : 1 - e);
}

/* the words with a picture (its date, "No save state yet"): the old ones
 * go in the first half of the change, the new come in the second, so the
 * two never cross over each other */
static float words_out_a(const ArtFade* f, const ArtOut* o, Uint32 now) {
	return o->at ? o->from * (1 - wipe_ease(fade_k(o->at, f->ms, now) * 2)) : o->from;
}
static float words_in_a(const ArtFade* f, Uint32 now) {
	return f->started ? wipe_ease(fade_k(f->at, f->ms, now) * 2 - 1) : 0.f;
}

/* the decoded pictures kept: the old ones gone, the neighbours' ahead */
#define ART_CACHE 10
static struct {
	ArtPic pic;
	bool shadow;
	Uint32 used;
} artCache[ART_CACHE];

static void cache_free(void) {
	for (int i = 0; i < ART_CACHE; ++i) art_free(&artCache[i].pic);
}
/* a slot for another: a free one, else the least lately used */
static int cache_slot(void) {
	int v = 0;
	for (int i = 0; i < ART_CACHE; ++i) {
		if (!artCache[i].pic.path[0]) return i;
		if (artCache[i].used < artCache[v].used) v = i;
	}
	art_free(&artCache[v].pic);
	return v;
}
/* p (taken over) kept, if it's SteamGridDB's (decoded or still being):
 * else freed */
static void cache_give(ArtPic* p, bool shadow) {
	if (p->path[0] && (art_ready(p) || p->loading)) {
		for (int i = 0; i < ART_CACHE; ++i) /* (an older copy of it goes) */
			if (!strcmp(artCache[i].pic.path, p->path)) art_free(&artCache[i].pic);
		int i = cache_slot();
		artCache[i].pic = *p, artCache[i].shadow = shadow, artCache[i].used = ui_clock_ms();
	} else {
		art_free(p);
	}
	memset(p, 0, sizeof(*p));
}
/* the picture at path out of the cache into p, if it's there (decoded or being) */
static bool cache_take(ArtPic* p, const char* path, long long mtime) {
	for (int i = 0; i < ART_CACHE; ++i) {
		if (strcmp(artCache[i].pic.path, path) || artCache[i].pic.mtime != mtime) continue;
		*p = artCache[i].pic;
		memset(&artCache[i], 0, sizeof(artCache[i]));
		return true;
	}
	return false;
}
static bool art_held(const ArtPic* p, const char* path) {
	return p->path[0] && !strcmp(p->path, path);
}
/* the picture at path decoded ahead into the cache, unless it's there or shown */
static void cache_want(const char* path, bool shadow) {
	struct stat st;
	if (stat(path, &st) != 0) return;
	if (art_held(&heroPic, path) || art_held(&sgLogoPic, path)) return;
	for (int i = 0; i < ART_CACHE; ++i)
		if (!strcmp(artCache[i].pic.path, path) && artCache[i].pic.mtime == (long long) st.st_mtime) {
			artCache[i].used = ui_clock_ms();
			return;
		}
	int i = cache_slot();
	ArtPic* p = &artCache[i].pic;
	snprintf(p->path, sizeof(p->path), "%s", path);
	p->mtime = (long long) st.st_mtime;
	p->loading = true;
	artCache[i].shadow = shadow, artCache[i].used = ui_clock_ms();
	sgdb_load(path, 0, 0);
}
static void art_poll(ArtPic* p, bool shadow);
/* the cache's pictures decoded meanwhile made textures: one a frame (a
 * hero's upload, a logo's shadow), so no frame takes them all */
static void cache_poll(void) {
	for (int i = 0; i < ART_CACHE; ++i) {
		if (!artCache[i].pic.loading) continue;
		art_poll(&artCache[i].pic, artCache[i].shadow);
		if (art_ready(&artCache[i].pic)) return;
	}
}

/* The game list's frames while it moves (#98), in the log every 5 seconds
 * the selection moved in: how many, the time between them (the mean and
 * the worst), how many came late (over 1.5 times the mean), the most work
 * one took before it was shown (input and drawing), and the memory the art
 * takes (the pictures decoded, as textures on each screen's renderer) and
 * the app's. */
static unsigned listMoves; /* the selection's moves (draw_preview_screen) */
/* where a frame's time goes (the game list by itself): input and the rest
 * of the loop, the list drawn, the top screen drawn, presenting both, the
 * wait before the next */
enum { LP_INPUT, LP_LIST, LP_TOP, LP_PRESENT, LP_WAIT, LP_N };
static double partSum[LP_N], partMax[LP_N];
static unsigned partN;
static Uint64 partAt;
static void list_mark(int part) {
	Uint64 now = SDL_GetPerformanceCounter();
	if (partAt) {
		double ms = (double) (now - partAt) * 1000.0 / SDL_GetPerformanceFrequency();
		partSum[part] += ms, partMax[part] = SDL_max(partMax[part], ms);
		if (part == LP_INPUT) ++partN;
	}
	partAt = now;
}
static long long art_bytes(const ArtPic* p) {
	return art_ready(p) ? (long long) p->w * p->h * 4 * nViews : 0;
}
static void list_frames(bool shown) {
	static Uint64 lastShown, lastReturn, windowAt;
	static unsigned movesAt, n, late;
	static double sum, worst, worstWork, gaps[1024];
	Uint64 now = SDL_GetPerformanceCounter(), hz = SDL_GetPerformanceFrequency();
	if (shown) {
		lastReturn = now;
		return;
	}
	if (!windowAt) windowAt = now;
	if (lastReturn) worstWork = SDL_max(worstWork, (double) (now - lastReturn) * 1000.0 / hz);
	if (lastShown) {
		double gap = (double) (now - lastShown) * 1000.0 / hz;
		if (n < 1024) gaps[n] = gap;
		++n, sum += gap, worst = SDL_max(worst, gap);
	}
	lastShown = now;
	if ((double) (now - windowAt) / hz < 5.0) return;
	if (listMoves != movesAt && n) {
		double mean = sum / n;
		late = 0;
		for (unsigned i = 0; i < SDL_min(n, 1024u); ++i) late += gaps[i] > mean * 1.5;
		long long art = 0;
		int pics = 0;
		for (int i = 0; i < ART_CACHE; ++i) art += art_bytes(&artCache[i].pic), pics += art_ready(&artCache[i].pic);
		art += art_bytes(&heroPic) + art_bytes(&sgLogoPic);
		long rss = 0;
		FILE* f = fopen("/proc/self/statm", "r");
		if (f) {
			long size;
			if (fscanf(f, "%ld %ld", &size, &rss) != 2) rss = 0;
			fclose(f);
		}
		fprintf(stderr, "list: %u frames in 5 s, %u moves: between them %.1f ms, worst %.1f ms, %u late (over %.1f ms); most work %.1f ms; art %d pictures kept, %.1f MB; rss %.0f MB\n", n,
		        listMoves - movesAt, mean, worst, late, mean * 1.5, worstWork, pics, art / 1048576.0, rss * (double) sysconf(_SC_PAGESIZE) / 1048576.0);
		static const char* const names[LP_N] = { "input", "list", "top", "present", "wait" };
		char parts[300] = "";
		size_t k = 0;
		for (int i = 0; i < LP_N && partN; ++i)
			k += (size_t) snprintf(parts + k, sizeof(parts) - k, "%s%s %.1f/%.1f", i ? ", " : "", names[i], partSum[i] / partN, partMax[i]);
		if (partN) fprintf(stderr, "list: a frame's parts, mean/worst ms: %s\n", parts);
	}
	memset(partSum, 0, sizeof(partSum)), memset(partMax, 0, sizeof(partMax)), partN = 0;
	movesAt = listMoves, windowAt = now, n = 0, sum = worst = worstWork = 0;
}

static void fade_out_free(ArtFade* f, int i, bool shadow) {
	cache_give(&f->out[i].pic, shadow);
	memmove(&f->out[i], &f->out[i + 1], sizeof(ArtOut) * (size_t) (f->nOut - i - 1));
	--f->nOut;
}
/* a new old one (the faintest goes when there are too many), opacity a now */
static ArtOut* fade_push(ArtFade* f, float a, bool shadow) {
	if (f->nOut == ART_OUTS) fade_out_free(f, 0, shadow);
	ArtOut* o = &f->out[f->nOut++];
	memset(o, 0, sizeof(*o));
	o->from = a;
	return o;
}
/* the old ones gone by now let go of */
static void fade_prune(ArtFade* f, Uint32 now, bool shadow) {
	for (int i = 0; i < f->nOut;) {
		if (f->out[i].at && now - f->out[i].at >= f->ms) fade_out_free(f, i, shadow);
		else ++i;
	}
}
/* The new one comes in when it's ready, the old ones going with it; with
 * none coming (or after ART_WAIT_MS of waiting) they go by themselves.
 * Returns whether the change has begun. */
static bool fade_begin(ArtFade* f, bool ready, bool coming, Uint32 now) {
	if (ready && !f->started) f->started = true, f->at = now;
	bool go = f->started || !coming || now - artSwitchAt >= ART_WAIT_MS;
	for (int i = 0; go && i < f->nOut; ++i)
		if (!f->out[i].at) f->out[i].at = now;
	return go;
}
static void fades_free(void) {
	ArtFade* fs[3] = { &heroF, &logoF, &thumbF };
	for (int k = 0; k < 3; ++k) {
		while (fs[k]->nOut) fade_out_free(fs[k], 0, false);
		fs[k]->started = false;
	}
}
/* r scaled by k about its middle */
static SDL_Rect scale_rect(SDL_Rect r, float k) {
	int w = (int) lroundf(r.w * k), h = (int) lroundf(r.h * k);
	return (SDL_Rect) { r.x + (r.w - w) / 2, r.y + (r.h - h) / 2, w, h };
}

static void free_glass(void);
static void free_art(void) {
	free_glass();
	fades_free();
	cache_free();
	art_free(&heroPic);
	art_free(&sgLogoPic);
	for (int c = 0; c < CONSOLE_COUNT; ++c) art_free(&brandShade[c][0]), art_free(&brandShade[c][1]);
	ui_free_image(fadeTex[0]);
	ui_free_image(fadeTex[1]);
	ui_free_image(bgFadeTex);
	artFor = -2;
}

/* the shadow of s: its shape in black, blurred, pad pixels round it; made
 * at a quarter size (drawn stretched, which blurs it more) */
static SDL_Surface* shadow_of(const SDL_Surface* s, int pad) {
	const int q = 4;
	int sw = (s->w + pad * 2 + q - 1) / q, sh = (s->h + pad * 2 + q - 1) / q;
	float* a = calloc((size_t) sw * sh, sizeof(float));
	float* b = calloc((size_t) sw * sh, sizeof(float));
	SDL_Surface* o = a && b ? SDL_CreateRGBSurfaceWithFormat(0, sw, sh, 32, SDL_PIXELFORMAT_RGBA32) : NULL;
	if (!o) {
		free(a), free(b);
		return NULL;
	}
	for (int y = 0; y < s->h; ++y) {
		const Uint8* row = (const Uint8*) s->pixels + (size_t) y * s->pitch;
		float* dst = a + (size_t) ((y + pad) / q) * sw;
		for (int x = 0; x < s->w; ++x) dst[(x + pad) / q] += row[x * 4 + 3] / (255.f * q * q);
	}
	/* a box blur across, then down, twice */
	const int k = 2;
	for (int pass = 0; pass < 2; ++pass) {
		for (int y = 0; y < sh; ++y)
			for (int x = 0; x < sw; ++x) {
				float t = 0;
				for (int d = -k; d <= k; ++d) t += a[(size_t) y * sw + SDL_clamp(x + d, 0, sw - 1)];
				b[(size_t) y * sw + x] = t / (2 * k + 1);
			}
		for (int y = 0; y < sh; ++y)
			for (int x = 0; x < sw; ++x) {
				float t = 0;
				for (int d = -k; d <= k; ++d) t += b[(size_t) SDL_clamp(y + d, 0, sh - 1) * sw + x];
				a[(size_t) y * sw + x] = t / (2 * k + 1);
			}
	}
	for (int y = 0; y < sh; ++y) {
		Uint8* row = (Uint8*) o->pixels + (size_t) y * o->pitch;
		for (int x = 0; x < sw; ++x) {
			row[x * 4] = row[x * 4 + 1] = row[x * 4 + 2] = 0;
			row[x * 4 + 3] = (Uint8) SDL_min(255.f, a[(size_t) y * sw + x] * 1.6f * 255.f);
		}
	}
	free(a), free(b);
	return o;
}

/* textures of a decoded picture (taken over), with its shadow if asked */
static void art_set(ArtPic* p, SDL_Surface* s, bool shadow) {
	if (shadow) {
		p->pad = SDL_max(2, s->w / 14);
		SDL_Surface* sh = shadow_of(s, p->pad);
		if (sh) ui_load_surface(sh, p->shadow, &p->sw, &p->sh, true);
	}
	ui_load_surface(s, p->tex, &p->w, &p->h, true);
}

static SDL_Rect logoShownRect; /* where the shown logo was drawn (an old one stays there) */
static bool heroShownBanner;    /* the shown hero drawn as Banner */

/* the shown picture p let go of: going (an old one, where it was) if it's
 * shown, else back to the cache */
static void art_drop(ArtPic* p, ArtFade* f, bool shadow) {
	float a = fade_in_a(f, ui_clock_ms());
	if (art_ready(p) && a > 0.01f) {
		ArtOut* o = fade_push(f, a, shadow);
		o->pic = *p, o->rect = logoShownRect, o->banner = heroShownBanner;
		memset(p, 0, sizeof(*p));
	} else {
		cache_give(p, shadow);
	}
	f->started = false;
}

/* the picture at path (exists: the file is there), out of the cache or
 * asked of the loader when it's new or changed, its textures made when
 * it's decoded; what was there goes (art_drop) */
static void art_pic(ArtPic* p, ArtFade* f, bool shadow, const char* path, bool exists) {
	struct stat st;
	long long mt = exists && stat(path, &st) == 0 ? (long long) st.st_mtime : 0;
	if (!exists) {
		if (p->path[0]) art_drop(p, f, shadow);
		return;
	}
	if (!strcmp(p->path, path) && mt == p->mtime) return;
	if (p->path[0]) art_drop(p, f, shadow);
	if (cache_take(p, path, mt)) return;
	snprintf(p->path, sizeof(p->path), "%s", path);
	p->mtime = mt;
	p->loading = true;
	sgdb_load(path, 0, 0);
}

static void art_poll(ArtPic* p, bool shadow) {
	if (!p->loading) return;
	SDL_Surface* s = sgdb_take(p->path, p->maxW, p->maxH);
	if (s) {
		p->loading = false;
		art_set(p, s, shadow);
	} else if (sgdb_failed(p->path, p->maxW, p->maxH)) {
		p->loading = false;
	}
}

static bool art_ready(const ArtPic* p) {
	return p->tex[0] || p->tex[1];
}

/* the name SteamGridDB is searched for */
static void art_query(int i, char* q, size_t n) {
	const System* sys = system_for_path(games[i].path);
	const GameModule* mod = module_own(sys, games[i].code);
	sgdb_query_name(games[i].name, mod ? mod->title : NULL, sys && sys->id == SYS_SNES, q, n);
}

/* the selected game's art: asked for if it's never been looked up, loaded
 * when it's on disk (looked at again whenever sgdb.c has news) */
static void art_update(int sel) {
	if (sel != artFor || sgdb_generation() != artGen) {
		artFor = sel, artGen = sgdb_generation();
		char q[256], path[1100];
		art_query(sel, q, sizeof(q));
		sgdb_want(games[sel].code, q);
		bool h = sgdb_hero_file(games[sel].code, path, sizeof(path));
		art_pic(&heroPic, &heroF, false, path, h);
		bool l = sgdb_logo_file(games[sel].code, path, sizeof(path));
		art_pic(&sgLogoPic, &logoF, true, path, l);
	}
	art_poll(&heroPic, false);
	art_poll(&sgLogoPic, true);
	cache_poll();
}

/* the art of the games near sel decoded ahead: the way the list moved
 * (step: the last move) first, then either side */
static void art_ahead(int sel, int step) {
	int d = step ? step : 1;
	int want[7] = { sel + d, sel + d * 2, sel - d, sel + 1, sel - 1, sel + 2, sel - 2 };
	int done[4], n = 0;
	for (int i = 0; i < 7 && n < 4; ++i) {
		int k = want[i];
		bool dup = k == sel || k < 0 || k >= nGames;
		for (int j = 0; j < n && !dup; ++j) dup = done[j] == k;
		if (dup) continue;
		done[n++] = k;
		char path[1100];
		if (sgdb_hero_file(games[k].code, path, sizeof(path))) cache_want(path, false);
		if (sgdb_logo_file(games[k].code, path, sizeof(path))) cache_want(path, true);
	}
}

/* a ramp from clear at the top to colour c (alpha to top) at the bottom */
static void fade_make(SDL_Texture* tex[2], SDL_Color c, int top) {
	ui_free_image(tex);
	SDL_Surface* s = SDL_CreateRGBSurfaceWithFormat(0, 1, 64, 32, SDL_PIXELFORMAT_RGBA32);
	if (!s) return;
	for (int y = 0; y < 64; ++y) {
		Uint8* p = (Uint8*) s->pixels + (size_t) y * s->pitch;
		float t = y / 63.f;
		p[0] = c.r, p[1] = c.g, p[2] = c.b, p[3] = (Uint8) (top * t * t * (3 - 2 * t)); /* (smoothstep) */
	}
	int w, h;
	ui_load_surface(s, tex, &w, &h, true);
}

static void draw_fade(int scr, SDL_Texture* tex[2], SDL_Rect a, Uint8 alpha) {
	if (tex[0] || tex[1]) ui_image_alpha(scr, tex, 1, 64, "stretch", &a, alpha);
}

/* a picture with its shadow under it, in a */
static void draw_shaded(int scr, const ArtPic* p, SDL_Rect a, int drop, Uint8 alpha) {
	if (p->shadow[0] || p->shadow[1]) {
		float k = (float) a.w / p->w;
		int pad = (int) (p->pad * k + 0.5f);
		SDL_Rect s = { a.x - pad + drop / 2, a.y - pad + drop, a.w + pad * 2, a.h + pad * 2 };
		ui_image_alpha(scr, p->shadow, p->sw, p->sh, "stretch", &s, alpha);
	}
	ui_image_alpha(scr, p->tex, p->w, p->h, "stretch", &a, alpha);
}

/* what the shown picture of where the game carries on from was drawn as
 * (an old one stays there: art_stash) */
static SDL_Rect thumbShownRect;
static char captionShown[120];
static SDL_Point capShownAt;
static int capShownH, noStateShownH;
static bool noStateShown;
static SDL_Color capShownC, noStateShownC;
static int artShownSel = -1; /* the game whose art the top screen shows */
static int shownSel = -1;     /* the game it's to show (the selection, once it rests) */
static const char* previewNote; /* the note pill's line, over the game's own (Look and Feel, #105) */

static Uint8 alpha_of(float a) {
	return (Uint8) SDL_clamp((int) (a * 255.f + 0.5f), 0, 255);
}

/* (the logo the art screen shows: SteamGridDB's, else the ROM's) */
static bool rom_logo_shown(void) {
	return !art_ready(&sgLogoPic) && !sgLogoPic.loading && !sgLogoPic.path[0] && (logoTex[0] || logoTex[1]);
}

/* another game shown: what's shown begins to go (before load_thumbs frees
 * the logo and the picture) */
static void art_stash(void) {
	Uint32 now = ui_clock_ms();
	art_drop(&heroPic, &heroF, false);
	float la = fade_in_a(&logoF, now);
	if (rom_logo_shown() && la > 0.01f) {
		ArtOut* o = fade_push(&logoF, la, true);
		o->pic.tex[0] = logoTex[0], o->pic.tex[1] = logoTex[1];
		o->pic.w = logoW, o->pic.h = logoH;
		o->rect = logoShownRect;
		logoTex[0] = logoTex[1] = NULL;
	}
	art_drop(&sgLogoPic, &logoF, true);
	logoF.started = false;
	float ta = fade_in_a(&thumbF, now);
	if (ta > 0.01f && thumbShownRect.w) {
		ArtOut* o = fade_push(&thumbF, ta, false);
		if (thumbRound[0] || thumbRound[1]) {
			o->pic.tex[0] = thumbRound[0], o->pic.tex[1] = thumbRound[1];
			o->pic.w = roundW, o->pic.h = roundH;
			thumbRound[0] = thumbRound[1] = NULL;
			roundW = roundH = roundR = 0;
		}
		o->rect = thumbShownRect;
		snprintf(o->caption, sizeof(o->caption), "%s", captionShown);
		o->cap = capShownAt, o->capH = capShownH, o->capC = capShownC;
		o->noState = noStateShown, o->textH = noStateShownH, o->textC = noStateShownC;
	}
	thumbF.started = false;
	thumbShownRect.w = 0, captionShown[0] = 0, noStateShown = false;
	artFor = -2;
	artSwitchAt = now;
}

/* the old pictures of where the games carry on from, going: each picture
 * (its rounded texture where it was), its date, or "No save state yet"
 * (unless the new one says it too: noStateNow, the words just stay).
 * Returns whether an old one said it. */
static bool draw_thumb_outs(int scr, Uint32 now, bool noStateNow) {
	bool said = false;
	for (int i = 0; i < thumbF.nOut; ++i) {
		const ArtOut* o = &thumbF.out[i];
		/* (staying under a new picture; plainly going with none coming) */
		if (art_ready(&o->pic)) ui_image_alpha(scr, o->pic.tex, o->pic.w, o->pic.h, "stretch", &o->rect, alpha_of(fade_out_a(&thumbF, o, now, !noStateNow)));
		float wa = words_out_a(&thumbF, o, now);
		SDL_Color c = o->capC;
		c.a = alpha_of(wa);
		if (o->caption[0]) ui_font_text(scr, TF_BODY, o->cap.x, o->cap.y, o->capH, o->caption, c, 0);
		SDL_Color t = o->textC;
		t.a = alpha_of(wa);
		said |= o->noState;
		if (o->noState && !noStateNow) ui_font_text(scr, TF_BOLD, o->rect.x + o->rect.w / 2, o->rect.y + o->rect.h / 2, o->textH, "No save state yet", t, 0);
	}
	return said;
}

/* the old logos going, each shrinking a little where it was (its shadow
 * under it when it has one) */
static void draw_shaded(int scr, const ArtPic* p, SDL_Rect a, int drop, Uint8 alpha);
static void draw_logo_outs(int scr, Uint32 now, int drop) {
	for (int i = 0; i < logoF.nOut; ++i) {
		const ArtOut* o = &logoF.out[i];
		float e = wipe_ease(fade_k(o->at, logoF.ms, now));
		draw_shaded(scr, &o->pic, scale_rect(o->rect, 1 - 0.05f * e), drop, alpha_of(fade_out_a(&logoF, o, now, false)));
	}
}
/* the shown logo coming in: from 110 % down to its size as it appears.
 * p NULL: the ROM's own (logoTex, which has no shadow), drawn from logoTex
 * itself and never from a copy of the pair in a local: on Android the frame
 * is played back after the caller has returned, and the pair is read again
 * then (#120: a copy on the stack was gone by then, and the desktop Android
 * build crashed as the list opened) */
static void draw_logo_in(int scr, const ArtPic* p, SDL_Rect a, Uint32 now, int drop) {
	float e = fade_in_a(&logoF, now);
	logoShownRect = a;
	SDL_Rect at = scale_rect(a, 1.10f - 0.10f * e);
	if (p) draw_shaded(scr, p, at, drop, alpha_of(e));
	else ui_image_alpha(scr, logoTex, logoW, logoH, "stretch", &at, alpha_of(e));
}

/* the note under the game's logo, if any: a romhack or a modified ROM
 * (GEN-8), patched by a patch file beside it or not (GEN-9) */
static void game_note(GameEntry* g, char* line, size_t size) {
	line[0] = 0;
	if (retrodx_code(g->code)) {
		/* NFL 2K5 (#128): where it plays, and what its one-time setup will still ask */
		/* (its status, or the newer RetroDX offered: as Integrations' row says it) */
		snprintf(line, size, tr("RetroDX: %s"), crcCfg ? retrodx_row_value(crcCfg, "@rdx_app") : "");
		return;
	}
	uint32_t crc;
	int patch = PATCH_NONE;
	if (!game_crc(g, &crc, &patch)) return;
	const char* name;
	const char* from = patch == PATCH_APPLIED ? tr(" (patch)"): "";
	if (patch == PATCH_PARTIAL) {
		snprintf(line, size, tr("Patched, but one of its patches was left out"));
	} else if (patch == PATCH_WRONG_ROM) {
		snprintf(line, size, tr("Patch not applied: %s is for another ROM"), g->patch);
	} else if (patch == PATCH_UNREADABLE) {
		snprintf(line, size, tr("Patch not applied: %s can't be read"), g->patch);
	} else {
		switch (profile_dump(g->code, crc, &name)) {
		case DUMP_MOD_TESTED: snprintf(line, size, tr("Romhack: %s%s"), name, from); break;
		case DUMP_MOD: snprintf(line, size, tr("Romhack: %s%s, untested"), name, from); break;
		case DUMP_MODIFIED:
			if (patch == PATCH_APPLIED) snprintf(line, size, tr("Patched: the second screen may not work"));
			else snprintf(line, size, tr("Modified ROM: the second screen may not work"));
			break;
		default: break;
		}
	}
}

/* ---- the glass pills along the bottom of the art screen: dark tinted
 * glass with a soft light along its top, a thin bright rim and a soft
 * shadow; made as a picture once per size */
#define GLASS_CACHE 12 /* (the hint pill's widths, one a Settings page, #107; the dock's; a note's) */
static struct {
	SDL_Texture* tex[2];
	SDL_Texture* shadow[2];
	int w, h, sw, sh, pad;
	Uint32 used;
} glass[GLASS_CACHE];

static void free_glass(void) {
	for (int i = 0; i < GLASS_CACHE; ++i) {
		ui_free_image(glass[i].tex);
		ui_free_image(glass[i].shadow);
		memset(&glass[i], 0, sizeof(glass[i]));
	}
}

/* (straight-alpha "over": colour c at alpha a onto the pixel) */
static void over(Uint8* p, float r, float g, float b, float a) {
	float da = p[3] / 255.f, oa = a + da * (1 - a);
	if (oa <= 0) return;
	p[0] = (Uint8) SDL_clamp((r * a + p[0] * da * (1 - a)) / oa, 0.f, 255.f);
	p[1] = (Uint8) SDL_clamp((g * a + p[1] * da * (1 - a)) / oa, 0.f, 255.f);
	p[2] = (Uint8) SDL_clamp((b * a + p[2] * da * (1 - a)) / oa, 0.f, 255.f);
	p[3] = (Uint8) SDL_clamp(oa * 255.f, 0.f, 255.f);
}

static int glass_pill(int w, int h) {
	int victim = 0;
	for (int i = 0; i < GLASS_CACHE; ++i) {
		if ((glass[i].tex[0] || glass[i].tex[1]) && glass[i].w == w && glass[i].h == h) {
			glass[i].used = ui_clock_ms();
			return i;
		}
		if (glass[i].used < glass[victim].used) victim = i;
	}
	ui_free_image(glass[victim].tex);
	ui_free_image(glass[victim].shadow);
	memset(&glass[victim], 0, sizeof(glass[victim]));
	SDL_Surface* s = SDL_CreateRGBSurfaceWithFormat(0, w, h, 32, SDL_PIXELFORMAT_RGBA32);
	if (!s) return -1;
	float rad = h / 2.f, rim = SDL_max(1.5f, h / 40.f);
	for (int y = 0; y < h; ++y) {
		Uint8* row = (Uint8*) s->pixels + (size_t) y * s->pitch;
		float fy = (y + 0.5f) / h;
		for (int x = 0; x < w; ++x) {
			/* the distance inside the pill's edge (a stadium: a box with round ends) */
			float cx = SDL_clamp(x + 0.5f, rad, w - rad), dx = x + 0.5f - cx, dy = y + 0.5f - rad;
			float in = rad - SDL_sqrtf(dx * dx + dy * dy);
			float cover = SDL_clamp(in + 0.5f, 0.f, 1.f);
			Uint8* p = row + x * 4;
			p[0] = p[1] = p[2] = p[3] = 0;
			if (cover <= 0) continue;
			over(p, 22, 22, 30, 0.46f);                                 /* the tinted glass */
			if (fy < 0.55f) over(p, 255, 255, 255, 0.16f * (1 - fy / 0.55f)); /* light along its top */
			if (in < rim + 0.5f) over(p, 255, 255, 255, (0.50f - 0.34f * fy) * SDL_clamp(rim + 0.5f - in, 0.f, 1.f)); /* its rim */
			p[3] = (Uint8) (p[3] * cover);
		}
	}
	glass[victim].pad = SDL_max(2, h / 4);
	SDL_Surface* sh = shadow_of(s, glass[victim].pad);
	if (sh) ui_load_surface(sh, glass[victim].shadow, &glass[victim].sw, &glass[victim].sh, true);
	if (!ui_load_surface(s, glass[victim].tex, &glass[victim].w, &glass[victim].h, true)) return -1;
	glass[victim].w = w, glass[victim].h = h, glass[victim].used = ui_clock_ms();
	return victim;
}

static void draw_glass(int scr, SDL_Rect a) {
	int g = glass_pill(a.w, a.h);
	if (g < 0) return;
	float px = ui_px(scr);
	int pad = glass[g].pad, drop = (int) (px * 1.5f);
	SDL_Rect sr = { a.x - pad, a.y - pad + drop, a.w + pad * 2, a.h + pad * 2 };
	ui_image_alpha(scr, glass[g].shadow, glass[g].sw, glass[g].sh, "stretch", &sr, 150);
	ui_image(scr, glass[g].tex, a.w, a.h, "stretch", &a);
	ui_dark_layer(scr, a); /* (dark in both themes: its text stays light) */
}

static void draw_glass_much(int scr, SDL_Rect a, float much) {
	int g = glass_pill(a.w, a.h);
	if (g < 0) return;
	float px = ui_px(scr);
	int pad = glass[g].pad, drop = (int) (px * 1.5f);
	SDL_Rect sr = { a.x - pad, a.y - pad + drop, a.w + pad * 2, a.h + pad * 2 };
	ui_image_alpha(scr, glass[g].shadow, glass[g].sw, glass[g].sh, "stretch", &sr, (Uint8) (150 * much));
	ui_image_alpha(scr, glass[g].tex, a.w, a.h, "stretch", &a, (Uint8) (255 * much));
	ui_dark_layer(scr, a);
}

/* the pills' top: the art screen keeps what it shows above it */
static int glass_bar_top(int scr) {
	float px = ui_px(scr);
	return screens[scr].rect.h - (int) (px * 4) - (int) (px * 15);
}

/* The pill while its width changes (#107): cut from the picture of a wider
 * one (fullW), its left end and then the rest, so no picture is made for
 * each width on the way (a pill's middle is the same all along). */
static void draw_glass_cut(int scr, SDL_Rect a, int fullW) {
	if (fullW <= a.w || a.w < a.h * 2) {
		draw_glass(scr, a);
		return;
	}
	int g = glass_pill(fullW, a.h);
	if (g < 0) return;
	float px = ui_px(scr);
	int pad = glass[g].pad, drop = (int) (px * 1.5f), cut = a.x + a.h; /* (past the round end, and its shadow's) */
	SDL_Rect o = screens[scr].rect;
	for (int part = 0; part < 2; ++part) {
		SDL_Rect full = { part ? a.x + a.w - fullW : a.x, a.y, fullW, a.h };
		SDL_Rect clip = part ? (SDL_Rect) { o.x + cut, o.y, a.x + a.w + pad * 2 - cut, o.h } : (SDL_Rect) { o.x + a.x - pad * 2, o.y, cut - (a.x - pad * 2), o.h };
		ui_clip(scr, &clip); /* (ui_clip's are the window's) */
		SDL_Rect sr = { full.x - pad, full.y - pad + drop, full.w + pad * 2, full.h + pad * 2 };
		ui_image_alpha(scr, glass[g].shadow, glass[g].sw, glass[g].sh, "stretch", &sr, 150);
		ui_image(scr, glass[g].tex, full.w, full.h, "stretch", &full);
	}
	ui_clip(scr, NULL);
	ui_dark_layer(scr, a);
}

/* ---- The hint pill (#107, the owner, Dec 12, 2026): the controls of what's
 * open on the list's screen, at the art screen's bottom right: the game
 * list's (A Play, B Quit, and Y Art while SteamGridDB is on), or a Settings
 * page's own (A Change, B Back, X Preview on an Unlock sound row; L1 R1
 * Tabs where there's a bar of tabs: Help, the art picker). Whoever draws the list's screen says which with hint(), before the
 * art screen is drawn; nothing said: the game list's. A change is animated,
 * eased as the art's (#98): the old ones go in its first half and the new
 * come in its second, each sliding a little, and the pill's width eases to
 * the new one's. */
enum { HK_A, HK_B, HK_X, HK_Y, HK_LR /* (the L1 and R1 keys, side by side) */, HK_DPAD /* (a disc with the D-pad's cross: #157) */ };
#define HINT_MAX 5
#define HINT_MS 220
typedef struct {
	int key;
	const char* word;
} Hint;
typedef struct {
	Hint h[HINT_MAX];
	int n;
} HintSet;
static HintSet hintsAsked;
static struct {
	HintSet now, old;
	Uint32 at;   /* when now took old's place (0: at rest) */
	int fromW;   /* the pill's width then */
	float fromA; /* and how far in the old ones were */
	int scr;
	SDL_Rect rect[HINT_MAX]; /* where now's are, each with its word (a tap's) */
} hintPill = { .scr = -1 };

static void hints_begin(void) {
	hintsAsked.n = 0;
}
static void hint(int key, const char* word) {
	if (hintsAsked.n < HINT_MAX) hintsAsked.h[hintsAsked.n++] = (Hint) { key, word };
}
static bool hints_same(const HintSet* a, const HintSet* b) {
	if (a->n != b->n) return false;
	for (int i = 0; i < a->n; ++i)
		if (a->h[i].key != b->h[i].key || strcmp(a->h[i].word, b->h[i].word)) return false;
	return true;
}

/* A button's glyph from x, d tall, centred on cy, at alpha al (draw false: only measures):
 * A and B the brand's discs, L1 R1 the pause menu's keys side by side, X, Y and the
 * D-pad a disc with its letter or cross in the accent. Returns where the next thing goes. */
static int draw_glyph(int scr, int key, int x, int cy, int d, Uint8 al, bool draw) {
	float px = ui_px(scr);
	int gy = cy - d / 2;
	if (key == HK_A || key == HK_B) {
		int id = key == HK_B ? BRAND_BTN_B : BRAND_BTN_A, bw = brandH[id] ? brandW[id] * d / brandH[id] : d;
		SDL_Rect g = { x, gy, bw, d };
		if (draw && brandH[id]) ui_image_alpha(scr, brandTex[id], brandW[id], brandH[id], "stretch", &g, al);
		return x + bw + px * 2;
	}
	if (key == HK_LR) {
		/* the pause menu's L1 and R1 keys (25:16), a little under the discs' height */
		int gh = d * 4 / 5, gw = gh * 25 / 16;
		for (int k = 0; k < 2; ++k) {
			int id = k ? BRAND_BTN_R1 : BRAND_BTN_L1;
			SDL_Rect g = { x, cy - gh / 2, gw, gh };
			if (draw && brandH[id]) ui_image_alpha(scr, brandTex[id], brandW[id], brandH[id], "stretch", &g, al);
			x += gw + (k ? px * 2 : px);
		}
		return x;
	}
	SDL_Color disc = ui_theme_light() ? ui_key_mid(KEY_PLAIN) : (SDL_Color) { 255, 255, 255, 255 }, ink = ui_accent_color(AC_SEL_MID);
	disc.a = ink.a = al;
	if (draw) {
		ui_fill_round(scr, (SDL_Rect) { x, gy, d, d }, disc, d / 2);
		if (key == HK_DPAD) {
			int arm = d * 13 / 20, thick = d * 5 / 20;
			ui_fill_round(scr, (SDL_Rect) { x + (d - arm) / 2, gy + (d - thick) / 2, arm, thick }, ink, thick / 4);
			ui_fill_round(scr, (SDL_Rect) { x + (d - thick) / 2, gy + (d - arm) / 2, thick, arm }, ink, thick / 4);
		} else {
			ui_font_text(scr, TF_BOLD, x + d / 2, cy, d * 11 / 20, key == HK_X ? "X" : "Y", ink, 0);
		}
	}
	return x + d + px * 2;
}

/* A set's hints from x along a line at cy (the prompts d tall, their words
 * cap high), moved dy and at opacity a. Returns where they end (draw false:
 * only measures); rects: where each is, its word too. */
static int hints_draw(int scr, const HintSet* set, int x, int cy, int dy, float a, bool draw, SDL_Rect* rects) {
	float px = ui_px(scr);
	Uint8 al = alpha_of(a);
	draw = draw && al > 0;
	SDL_Color text = C_TEXT; /* (on the dark glass pill) */
	text.a = al;
	int d = px * 10, cap = px * 5, wordW = px * 18;
	for (int i = 0; i < set->n; ++i) {
		int key = set->h[i].key, x0 = x;
		x = draw_glyph(scr, key, x, cy + dy, d, al, draw);
		/* (a word wider than its slot, as in German, makes the slot wider) */
		int ww = SDL_max(wordW, ui_label_width(scr, cap, set->h[i].word));
		if (draw) ui_label(scr, x + ww / 2, cy + dy, cap, set->h[i].word, text);
		x += ww;
		if (rects) rects[i] = (SDL_Rect) { x0, cy - d / 2, x - x0, d };
		if (i < set->n - 1) x += (int) (px * 8);
	}
	return x;
}

/* The pill, with what was asked for (or the game list's): its place, as
 * wide as it is now. */
static bool hintPillOff; /* a page drawn elsewhere asked for none (page_other_screen) */
static SDL_Rect draw_hint_pill(const Config* cfg, int scr) {
	HintSet want = hintsAsked;
	hintsAsked.n = 0;
	if (hintPillOff) {
		hintPill.now.n = 0; /* (the next pill comes in as it is: nothing to change from) */
		return (SDL_Rect) { screens[scr].rect.w - (int) (ui_px(scr) * 6), glass_bar_top(scr), 0, (int) (ui_px(scr) * 15) };
	}
	if (!want.n) {
		/* (#170, the owner, Dec 18, 2026: A opens the game's page, X starts it straight away) */
		want.h[want.n++] = (Hint) { HK_A, N_("Open") };
		want.h[want.n++] = (Hint) { HK_X, N_("Play") };
		want.h[want.n++] = (Hint) { HK_B, conmenu_there() ? N_("Consoles") : N_("Quit") }; /* (#269: up to the consoles, where there's a menu of them) */
		if (sgdb_active(cfg)) want.h[want.n++] = (Hint) { HK_Y, N_("Art") }; /* (the art picker) */
	}
	SDL_Rect r = screens[scr].rect;
	float px = ui_px(scr);
	int m = px * 6, ph = px * 15, py = glass_bar_top(scr), cy = py + ph / 2, in = px * 5;
	Uint32 now = ui_clock_ms();
	if (!hintPill.now.n || hintPill.scr != scr) {
		hintPill.now = want, hintPill.at = 0, hintPill.scr = scr; /* (the first: just there) */
	} else if (!hints_same(&want, &hintPill.now)) {
		/* a change: from the pill as it is, a change under way too */
		float k = hintPill.at ? fade_k(hintPill.at, HINT_MS, now) : 1;
		int wasW = hints_draw(scr, &hintPill.now, 0, cy, 0, 1, false, NULL) + in * 2;
		hintPill.fromW = hintPill.at ? (int) (hintPill.fromW + (wasW - hintPill.fromW) * wipe_ease(k)) : wasW;
		hintPill.fromA = hintPill.at ? wipe_ease(k * 2 - 1) : 1;
		hintPill.old = hintPill.now, hintPill.now = want;
		hintPill.at = now ? now : 1;
		/* (for the tests: what the pill says now) */
		static const char* const keyName[] = { "A", "B", "X", "Y", "L1 R1", "D-pad" };
		char line[200] = "";
		for (int i = 0; i < want.n; ++i) snprintf(line + strlen(line), sizeof(line) - strlen(line), "%s%s %s", i ? ", " : "", keyName[want.h[i].key], want.h[i].word);
		fprintf(stderr, "hints: %s\n", line);
	}
	float k = hintPill.at ? fade_k(hintPill.at, HINT_MS, now) : 1;
	if (k >= 1) hintPill.at = 0;
	int nowW = hints_draw(scr, &hintPill.now, 0, cy, 0, 1, false, NULL) + in * 2;
	int w = hintPill.at ? (int) (hintPill.fromW + (nowW - hintPill.fromW) * wipe_ease(k)) : nowW;
	SDL_Rect pill = { r.w - m - w, py, w, ph };
	if (!hintPill.at) {
		draw_glass(scr, pill);
		hints_draw(scr, &hintPill.now, pill.x + in, cy, 0, 1, true, hintPill.rect);
		return pill;
	}
	draw_glass_cut(scr, pill, SDL_max(nowW, hintPill.fromW));
	/* (each set where its own pill has it, from the right; nothing past the pill's ends) */
	SDL_Rect clip = { r.x + pill.x + (int) (px * 2), r.y + pill.y, pill.w - (int) (px * 4), pill.h };
	ui_clip(scr, &clip);
	int slide = px * 3, oldW = hints_draw(scr, &hintPill.old, 0, cy, 0, 1, false, NULL) + in * 2;
	float out = wipe_ease(k * 2), into = wipe_ease(k * 2 - 1);
	hints_draw(scr, &hintPill.old, r.w - m - oldW + in, cy, (int) (-slide * out), hintPill.fromA * (1 - out), true, NULL);
	hints_draw(scr, &hintPill.now, r.w - m - nowW + in, cy, (int) (slide * (1 - into)), into, true, hintPill.rect);
	ui_clip(scr, NULL);
	return pill;
}

void library_glass_words(int scr, const char* words, const char* hintA, float much) {
	load_brand();
	SDL_Rect r = screens[scr].rect;
	float px = ui_px(scr);
	int cap = px * 6, m = px * 6, in = px * 10;
	while (cap > 4 && ui_font_width(TF_BOLD, cap, words) + in * 2 > r.w - m * 2) --cap; /* (a longer language) */
	int w = ui_font_width(TF_BOLD, cap, words) + in * 2, h = px * 18;
	SDL_Rect p = { (r.w - w) / 2, (int) (px * 17), w, h };
	SDL_Color text = C_TEXT;
	text.a = alpha_of(much);
	draw_glass_much(scr, p, much);
	ui_font_text(scr, TF_BOLD, r.w / 2, p.y + p.h / 2, cap, words, text, 0);
	const HintSet skip = { { { HK_A, hintA } }, 1 };
	int ph = px * 15, side = px * 5, hw = hints_draw(scr, &skip, 0, 0, 0, 1, false, NULL) + side * 2;
	SDL_Rect hp = { r.w - m - hw, glass_bar_top(scr), hw, ph };
	draw_glass_much(scr, hp, much);
	hints_draw(scr, &skip, hp.x + side, hp.y + ph / 2, 0, much, true, NULL);
}
void library_glass_words_end(void) {
	free_glass();
	for (int i = 0; i < BRAND_COUNT; ++i) ui_free_image(brandTex[i]);
}

/* a tap on one of the pill's hints: its key (HK_*), or -1 */
static int hint_tapped(const Pointer* pt) {
	if (pt->kind != 1 || nScreens < 2 || pt->screen != hintPill.scr) return -1;
	SDL_Point q = { pt->x, pt->y };
	for (int i = 0; i < hintPill.now.n; ++i) {
		SDL_Rect a = hintPill.rect[i];
		int grow = a.h / 4; /* (a finger's: the pill's height) */
		a.y -= grow, a.h += grow * 2;
		if (SDL_PointInRect(&q, &a)) return hintPill.now.h[i].key;
	}
	return -1;
}

/* The hint pill (at the right) and a note (a romhack's, "Single screen
 * only", at the left) as glass pills along the art screen's bottom, over the
 * art. */
static bool lookSample; /* a Look and Feel row's sample is drawn over the top screen: no note pill under it */
static bool barLater; /* the bar is drawn after what's drawn over the screen (the way in and out of the console menu) */
static void draw_glass_bar(const Config* cfg, int scr, const char* note) {
	if (barLater) return;
	float px = ui_px(scr);
	int m = px * 6, ph = px * 15, py = glass_bar_top(scr), cy = py + ph / 2, in = px * 5;
	SDL_Rect hints = draw_hint_pill(cfg, scr);
	if (lookSample) return; /* (a sample notice where the note would be, Look and Feel, #105) */
	if (note && note[0]) {
		int room = hints.x - (int) (px * 6) - m - in * 2;
		char fitted[400];
		fit_text(fitted, sizeof(fitted), TF_BODY, px * 4, note, room);
		int nw = ui_font_width(TF_BODY, px * 4, fitted);
		if (room > px * 20) {
			SDL_Rect na = { m, py + ph / 6, nw + in * 2, ph - ph / 3 };
			draw_glass(scr, na);
			ui_font_text(scr, TF_BODY, na.x + na.w / 2, cy, px * 4, fitted, (SDL_Color) { 214, 214, 226, 255 }, 0);
		}
	}
}

/* The top screen with SteamGridDB's art (steamgriddb_layout): Fill, the
 * hero covering the screen above the strip (its sides cut); or Banner, all
 * of it across the top fading into the background (no hero: the
 * background). Our logo small at the top left, or none (steamgriddb_brand);
 * the game's logo where steamgriddb_logo puts it (SteamGridDB's, else the
 * ROM's); the picture of where the game carries on from in the bottom
 * right corner on a dark plate, with when it was taken (steamgriddb_save).
 * From one game to the next, each fades (art_stash). */
static void hero_rect(const ArtPic* p, bool banner, SDL_Rect area, SDL_Rect* d) {
	if (!banner) {
		float k = SDL_max((float) area.w / p->w, (float) area.h / p->h);
		int w = (int) (p->w * k + 0.5f), h = (int) (p->h * k + 0.5f);
		*d = (SDL_Rect) { (area.w - w) / 2, (area.h - h) / 2, w, h };
	} else {
		*d = (SDL_Rect) { 0, 0, area.w, area.w * p->h / p->w };
	}
}

static void draw_hero(int scr, const ArtPic* p, bool banner, SDL_Rect area, float px, Uint8 alpha) {
	SDL_Rect d;
	hero_rect(p, banner, area, &d);
	ui_image_alpha(scr, p->tex, p->w, p->h, "stretch", &d, alpha);
	if (banner) {
		int bottom = SDL_min(d.h, area.h), f = SDL_min(d.h * 2 / 5, (int) (px * 46));
		draw_fade(scr, bgFadeTex, (SDL_Rect) { 0, bottom - f, area.w, f }, alpha);
	}
}

/* Where the game's logo goes over the art (steamgriddb_logo), as big as
 * steamgriddb_logo_size makes it: in the screen above the strip, with
 * either layout (the owner, Dec 7, 2026; at first Banner's were in the
 * banner); under our logo
 * when they share a top corner; above the picture's plate when they'd
 * meet. */
typedef struct {
	SDL_Rect screen, plate; /* (plate.w 0: none) */
	float px;
	int mx, heroBottom, stripTop, brandBottom;
	bool brandRight, brandShown;
} LogoRoom;

static SDL_Rect logo_rect(const Config* cfg, int lw, int lh, const LogoRoom* g) {
	const char* pos = cfg->sgdbLogo;
	bool centre = !strcmp(pos, "centre"); /* (the middle) */
	bool top = !strcmp(pos, "right") || !strcmp(pos, "topleft") || !strcmp(pos, "topcentre");
	bool right = !strcmp(pos, "right") || !strcmp(pos, "bottomright");
	bool hmid = centre || !strcmp(pos, "topcentre") || !strcmp(pos, "bottomcentre"); /* (centred across) */
	bool corner = !hmid;
	int W = g->screen.w, gapY = (int) (g->px * 13);
	/* the box: from the top (or under our logo in its corner) down to the
	 * banner's or the strip's edge (or the plate's top where they'd meet;
	 * at the bottom centre it keeps clear of the plate by being narrower) */
	int y0 = 0, y1 = g->heroBottom;
	if (top && corner && g->brandShown && right == g->brandRight) y0 = g->brandBottom + (int) (g->px * 4) - gapY;
	int x1 = right ? W : hmid ? W * 3 / 4 : W / 2; /* (the box's right edge, for the plate) */
	bool bottomMid = hmid && !centre && !top;
	if (g->plate.w && x1 > g->plate.x && !bottomMid) y1 = SDL_min(y1, g->plate.y - (int) (g->px * 4) + gapY);
	/* its size: a share of the screen, scaled by the setting, no bigger than the box */
	int scale = SDL_clamp(cfg->sgdbLogoSize, 50, 200);
	int maxW = W * (centre ? 48 : 40) / 100 * scale / 100;
	int maxH = (g->stripTop * (centre ? 42 : 34) / 100) * scale / 100;
	maxW = SDL_min(maxW, W - g->mx * 2);
	if (bottomMid && g->plate.w && g->heroBottom > g->plate.y) maxW = SDL_min(maxW, 2 * (g->plate.x - (int) (g->px * 6) - W / 2));
	maxH = SDL_min(maxH, y1 - y0 - gapY * 2);
	maxH = SDL_max(maxH, 1);
	int w = maxW, h = lh * maxW / lw;
	if (h > maxH) h = maxH, w = lw * maxH / lh;
	int x = hmid ? (W - w) / 2 : right ? W - g->mx - w : g->mx;
	int y = centre ? y0 + (y1 - y0 - h) / 2 : top ? y0 + gapY : y1 - gapY - h;
	return (SDL_Rect) { x, y, w, h };
}

static int fit_cap(int face, int cap, int maxW, const char* text);
static void draw_preview_art(Config* cfg, int scr, int sel) {
	SDL_Rect r = screens[scr].rect;
	float px = ui_px(scr);
	GameEntry* g = &games[sel];
	bool banner = !strcmp(cfg->sgdbLayout, "banner");
	Uint32 now = ui_clock_ms();
	fade_prune(&heroF, now, false);
	fade_prune(&logoF, now, true);
	fade_prune(&thumbF, now, false);

	ui_fill(scr, (SDL_Rect) { 0, 0, r.w, r.h }, banner ? C_BG : (SDL_Color) { 0, 0, 0, 255 });
	/* (the art to the screen's bottom, the glass pills over it, drawn last;
	 * the logo and the picture keep above them) */
	int stripTop = glass_bar_top(scr) - (int) (px * 2);
	SDL_Rect area = { 0, 0, r.w, r.h };
	if (!fadeTex[0][0] && !fadeTex[0][1]) fade_make(fadeTex[0], (SDL_Color) { 0, 0, 0, 255 }, 255);
	if (!fadeTex[1][0] && !fadeTex[1][1]) fade_make(fadeTex[1], (SDL_Color) { 0, 0, 0, 255 }, 150);
	SDL_Color bg = C_BG;
	if (banner && (memcmp(&bgFadeFor, &bg, sizeof(bg)) || (!bgFadeTex[0] && !bgFadeTex[1]))) {
		bgFadeFor = bg;
		fade_make(bgFadeTex, bg, 255);
	}

	/* the hero, coming in over the old one going; the picture of where the
	 * game carries on from and its date with it */
	bool heroNew = art_ready(&heroPic);
	bool changing = fade_begin(&heroF, heroNew, heroPic.loading, now);
	fade_begin(&thumbF, changing, !changing, now);
	int heroBottom = stripTop;
	if (heroNew && banner) {
		SDL_Rect d;
		hero_rect(&heroPic, true, area, &d);
		heroBottom = SDL_min(d.h, stripTop);
	}
	SDL_Rect clip = { area.x + r.x, area.y + r.y, area.w, area.h }; /* (ui_clip's are the window's) */
	ui_clip(scr, &clip);
	for (int i = 0; i < heroF.nOut; ++i)
		draw_hero(scr, &heroF.out[i].pic, heroF.out[i].banner, area, px, alpha_of(fade_out_a(&heroF, &heroF.out[i], now, heroNew)));
	heroShownBanner = banner;
	if (heroNew) draw_hero(scr, &heroPic, banner, area, px, alpha_of(fade_in_a(&heroF, now)));
	/* (the lower part darker, for the logo and the picture's caption) */
	if (!banner) draw_fade(scr, fadeTex[1], (SDL_Rect) { 0, area.h * 11 / 20, area.w, area.h - area.h * 11 / 20 }, 255);
	ui_clip(scr, NULL);

	int m = px * 6, mx = px * 12;
	/* our logo at the top left or right (its dark-theme one: it's over art):
	 * Large, as without SteamGridDB (the same size and place), Small or Off
	 * (steamgriddb_brand_size) */
	bool brandRight = false; /* (always top left since Dec 11, 2026: the owner) */
	int brandBottom = m;
	int logoTall = config_brand_on(cfg) ? (int) (px * 18 * 3 / 2 * 4 / 5 * SDL_clamp(cfg->sgdbBrandSize, 0, 100) / 100) : 0;
	if (logoTall > 0) {
		int h = logoTall, w = brandW[BRAND_LOGO] * h / SDL_max(1, brandH[BRAND_LOGO]);
		int full = (int) (px * 18 * 3 / 2), y = m + SDL_max(0, (full - h) / 2); /* (Large: where it is without SteamGridDB) */
		if (cfg->sgdbBrandSize < 100) y = m;
		SDL_Rect at = { brandRight ? r.w - m - w : m, y, w, h };
		wipe_brand_at(scr, at, g->console);
		/* (from one console's to another's, one goes as the other comes, #194) */
		static int shown = -1, was = -1;
		static Uint32 since;
		if (g->console != shown) was = shown, shown = g->console, since = now;
		float k = was < 0 ? 1 : fade_k(since, 200, now);
		for (int pass = k < 1 ? 0 : 1; pass < 2; ++pass) {
			int c = pass ? shown : was;
			bool bare = wipe_brand_bare();
			ArtPic* p = &brandShade[c][bare];
			if (!art_ready(p)) {
				SDL_Surface* s = console_logo_surface(c, false, bare);
				if (s) art_set(p, s, true);
			}
			if (art_ready(p))
				draw_shaded(scr, p, console_logo_rect(c, at), (int) px, alpha_of(pass ? k : 1 - k));
		}
		brandBottom = y + h;
	}

	/* the picture's plate, bottom right: always its full size (drawn after the logo) */
	SDL_Color light = { 228, 228, 238, 255 };
	int capH = px * 5, pp = px * 3, rad = px * 3;
	int th = r.h * 36 / 100, tw = th * SNES_W / SNES_H;
	char when[120];
	snprintf(when, sizeof(when), "%s", thumbSurf ? thumbWhen : "");
	bool save = cfg->sgdbSave && !retrodx_code(g->code); /* (NFL 2K5's states are RetroDX's: #128) */
	/* a game's page (#170): its facts where the picture was (the owner's pick, Dec 19, 2026: the
	 * art and the game's own logo stay as the list has them) */
	float pk = pageK;
	bool listPlate = save;
	if (pk > 0) save = true;
	int plateW = tw + pp * 2, plateH = th + pp * 2 + capH + (int) (px * 5);
	SDL_Rect plate = { r.w - mx / 2 - plateW, stripTop - (int) (px * 4) - plateH, plateW, plateH };

	/* the game's logo, coming in across the old one going (a reverse zoom) */
	const ArtPic* lp = art_ready(&sgLogoPic) ? &sgLogoPic : NULL; /* (SteamGridDB's, else the ROM's own: draw_logo_in's NULL) */
	bool anyLogo = lp || rom_logo_shown();
	fade_begin(&logoF, anyLogo, sgLogoPic.loading, now);
	LogoRoom lg = { .screen = r, .px = px, .mx = (int) (px * 16) /* (the logo's margin at the sides) */, .heroBottom = stripTop, .stripTop = stripTop,
	                .brandBottom = brandBottom, .brandRight = brandRight, .brandShown = logoTall > 0, .plate = save ? plate : (SDL_Rect) { 0 } };
	/* (a slow, gentle bob, steamgriddb_bounce: a few pixels up and down
	 * every 3.2 seconds, its shadow with it; the old ones still) */
	int bob = cfg->sgdbBounce ? (int) lroundf(px * 2.2f * sinf((float) (now % 3200) / 3200.f * 6.2831853f)) : 0;
	draw_logo_outs(scr, now, (int) (px * 1.5f));
	if (anyLogo) {
		SDL_Rect a = logo_rect(cfg, lp ? lp->w : logoW, lp ? lp->h : logoH, &lg);
		if (!wipe_logo_out()) draw_logo_in(scr, lp, (SDL_Rect) { a.x, a.y + bob, a.w, a.h }, now, (int) (px * 1.5f)); /* (#267: it glides from here) */
		logoShownRect = a;
		char lf[1100];
		console_launch_logo(scr, (SDL_Rect) { a.x, a.y + bob, a.w, a.h }, lp && sgdb_logo_file(g->code, lf, sizeof(lf)) ? lf : NULL);
	}

	/* the picture of where it carries on from, with its date, over the old one */
	if (save) {
		/* (the page's facts come in the change's second half, the picture and its date go in its first) */
		float in = wipe_ease(pk * 2 - 1), out = 1 - wipe_ease(pk * 2);
		ui_fill_round(scr, plate, (SDL_Color) { 0, 0, 0, (Uint8) (170 * (listPlate ? 1 : wipe_ease(pk))) }, rad + pp);
		if (in > 0.01f) gamepage_draw_plate(scr, plate, alpha_of(in));
		SDL_Rect a = { plate.x + pp, plate.y + pp, tw, th };
		int capY = a.y + a.h + (int) (px * 5);
		bool said = draw_thumb_outs(scr, now, !thumbSurf);
		float ta = fade_in_a(&thumbF, now) * out;
		SDL_Color c = light;
		c.a = alpha_of(words_in_a(&thumbF, now) * out);
		if (!listPlate || out <= 0.01f) {
			/* (the page: none of the list's picture) */
		} else if (thumbSurf) {
			draw_round_thumb_alpha(scr, a, rad, 0, C_DIM, alpha_of(ta));
			if (when[0]) ui_font_text(scr, TF_BODY, plate.x + plate.w / 2, capY, capH, when, c, 0);
		} else {
			c.a = said ? (Uint8) (255 * out) : c.a;
			ui_font_text(scr, TF_BOLD, a.x + a.w / 2, a.y + a.h / 2, capH, "No save state yet", c, 0);
		}
		thumbShownRect = a;
		snprintf(captionShown, sizeof(captionShown), "%s", thumbSurf ? when : "");
		capShownAt = (SDL_Point) { plate.x + plate.w / 2, capY }, capShownH = capH, capShownC = light;
		noStateShown = !thumbSurf, noStateShownH = capH, noStateShownC = light;
	} else {
		thumbShownRect.w = 0;
	}

	/* the hints, and a romhack's note or "Single screen only", as glass
	 * pills (what SteamGridDB's worker is doing shows on the picker) */
	char line[400];
	game_note(g, line, sizeof(line));
	if (!line[0] && !g->supported) snprintf(line, sizeof(line), "%s", tr("Single screen only: plays normally"));
	draw_glass_bar(cfg, scr, previewNote ? previewNote : line);
}

/* the settings with the game's own look over them (the picker's Layout
 * tab: sgdb_look_*), read again when the selection or sgdb.c's news changes */
static Config artCfg;
static char lookKV[SGDB_LOOK_KEYS][2][40];
static int nLookKV, lookFor = -2;
static unsigned lookGen;

static Config* art_cfg(const Config* cfg, int sel) {
	if (sel != lookFor || sgdb_generation() != lookGen) {
		lookFor = sel, lookGen = sgdb_generation();
		nLookKV = 0;
		for (int i = 0; i < SGDB_LOOK_KEYS; ++i) {
			if (!sgdb_look_get(games[sel].code, sgdbLookKeys[i], lookKV[nLookKV][1], sizeof(lookKV[0][1]))) continue;
			snprintf(lookKV[nLookKV][0], sizeof(lookKV[0][0]), "%s", sgdbLookKeys[i]);
			++nLookKV;
		}
	}
	artCfg = *cfg;
	for (int i = 0; i < nLookKV; ++i) config_set_option(&artCfg, lookKV[i][0], lookKV[i][1]);
	return &artCfg;
}

/* ---- Look and Feel's previews (#105): while its page is open, the top
 * screen shows each row's change as it's stepped. Settings' values are
 * shown over the selected game's own look (the art picker's Layout,
 * art_cfg), with a line saying what the game keeps; a row with nothing of
 * its own on the game list's top screen draws a sample of what it changes
 * there, over the rest: a line in lookPreviews. */
typedef void (*LookPreview)(const Config* cfg, int scr);
typedef struct {
	const char* key;  /* the row's setting (config.c's key) */
	LookPreview draw; /* drawn over the top screen while that row is chosen */
} LookPreviewRow;
/* an Unlock sound row's sound (key: its setting; another: nothing), heard
 * as it's stepped and with X, the sample notice coming in with it */
static bool unlock_sound_row(const char* key) {
	return !strcmp(key, "ra_unlock_sound_rare") || !strcmp(key, "ra_unlock_sound_common");
}
static void unlock_sound_play(const Config* cfg, const char* key) {
	bool rare = !strcmp(key, "ra_unlock_sound_rare");
	if (!unlock_sound_row(key)) return;
	sound_preview(sound_for(rare ? cfg->raSoundRare : cfg->raSoundCommon, rare), -1);
	ra_sample_replay();
}

/* (RetroAchievements' notices: a sample one, where and as they'd show, #84;
 * one along the bottom above the hint pill, which a game's screen hasn't) */
static void ra_notice_preview(const Config* cfg, int scr) {
	ra_draw_sample(scr, cfg, screens[scr].rect.h - glass_bar_top(scr) + (int) (ui_px(scr) * 3));
}
static const LookPreviewRow lookPreviews[] = {
	{ "ra_banner_style", ra_notice_preview },
	{ "ra_banner_position", ra_notice_preview },
	{ "ra_unlock_sound_common", ra_notice_preview },
	{ "ra_unlock_sound_rare", ra_notice_preview },
	{ NULL, NULL },
};
static bool lookOpen;       /* Look and Feel was drawn this frame (draw_pane_page) */
static const char* lookRow; /* its chosen row's key (NULL: the groups chosen) */
static Config* previewCfg;
static int previewSel = -1;

/* the line for the note pill while Look and Feel is open: no hero for the
 * Top screen art row to show, or that the selected game keeps its own (its
 * look.cfg: the chosen row, or others) */
static const char* look_note(int sel) {
	static char line[300];
	if (!lookRow || strncmp(lookRow, "steamgriddb_", 12)) return NULL; /* (only the art's rows have a game's own) */
	if (lookRow && !strcmp(lookRow, "steamgriddb_layout") && !art_ready(&heroPic) && !heroPic.loading)
		return tr("No SteamGridDB hero for this game: Top screen art shows on games with one.");
	art_cfg(previewCfg, sel); /* (lookKV: the game's own) */
	if (!nLookKV) return NULL;
	for (int i = 0; i < nLookKV; ++i) {
		const Setting* st = config_setting(lookKV[i][0]);
		if (!st || strcmp(lookKV[i][0], lookRow)) continue;
		snprintf(line, sizeof(line), tr("This game keeps its own %s (Art, Layout). Settings' shown here."), tr(st->label));
		return line;
	}
	return tr("This game keeps some of its own look (Art, Layout). Settings' shown here.");
}

/* the chosen row's sample, if it has one */
static bool look_has_preview(void) {
	for (int i = 0; lookRow && lookPreviews[i].key; ++i)
		if (!strcmp(lookPreviews[i].key, lookRow)) return true;
	return false;
}
static void look_preview(const Config* cfg, int scr) {
	for (int i = 0; lookRow && lookPreviews[i].key; ++i)
		if (!strcmp(lookPreviews[i].key, lookRow)) lookPreviews[i].draw(cfg, scr);
}

/* The game list's other screen: our logo top left, the game's own logo top
 * right, the picture of where the game carries on from large in the middle
 * with when it was taken under it, the buttons along the bottom. With
 * SteamGridDB on and the game's hero downloaded: draw_preview_art. */
static bool conShown; /* the console menu is up in the list's place (#269) */
static void draw_console_top(const Config* cfg, int scr);
static void draw_preview_screen(Config* cfg, int scr, int sel, bool look);
static void draw_preview(Config* cfg, int scr, int sel) {
	bool look = lookOpen;
	lookOpen = false; /* (set again by the next frame's Look and Feel) */
	sound_preview_idle(); /* (an Unlock sound played: its device closed once done) */
	if (!look) lookRow = NULL;
	if (conShown && !look) {
		draw_console_top(cfg, scr);
		previewNote = NULL;
		return;
	}
	lookSample = look && look_has_preview();
	draw_preview_screen(cfg, scr, sel, look);
	previewNote = NULL;
	if (look) look_preview(cfg, scr);
}
static void draw_preview_screen(Config* cfg, int scr, int sel, bool look) {
	previewCfg = cfg, previewSel = sel;
	wipe_brand_at(-1, (SDL_Rect) { 0, 0, 0, 0 }, CONSOLE_SNES); /* (not drawn, unless it is below) */
	SDL_Rect r = screens[scr].rect;
	float px = ui_px(scr);
	load_brand();
	bool art = nGames > 0 && sel >= 0 && sgdb_active(cfg);
	/* the game shown: the selection, at once when it moved by itself;
	 * moving through the list (moves closer than ART_SKIP_MS) the art stays
	 * until the selection rests (#98). Its neighbours' art decoded ahead. */
	static int lastSel = -2;
	static Uint32 movedAt;
	Uint32 now = ui_clock_ms();
	if (sel != lastSel) {
		bool passing = lastSel >= 0 && sel >= 0 && (listRepeat || now - movedAt < ART_SKIP_MS);
		if (art && sel >= 0) art_ahead(sel, lastSel >= 0 ? sel - lastSel : 1);
		lastSel = sel, movedAt = now;
		++listMoves;
		if (!passing) shownSel = sel;
	}
	if (shownSel != sel && now - movedAt >= (listHeld ? ART_HELD_MS : ART_REST_MS)) shownSel = sel;
	if (shownSel >= nGames) shownSel = sel;
	if (shownSel != artShownSel && artShownSel >= 0) art_stash(); /* (before load_thumbs frees what's shown) */
	artShownSel = shownSel;
	sel = shownSel;
	if (thumbFor >= 0 && thumbsArt && !art) thumbFor = -2; /* (the ROM's logo needed again) */
	if (nGames > 0 && sel >= 0) load_thumbs(cfg, sel);
	if (art) {
		/* (the art screen for every game while SteamGridDB is on, a hero
		 * or not: no jumps between the two layouts) */
		art_update(sel);
		/* (Look and Feel open: Settings' values, not the game's own) */
		previewNote = look ? look_note(sel) : NULL;
		draw_preview_art(look ? cfg : art_cfg(cfg, sel), scr, sel);
		return;
	}
	artFor = -2; /* (looked at again when it's switched on) */
	/* black, or white in the light theme, as the list's screen */
	ui_fill(scr, (SDL_Rect) { 0, 0, r.w, r.h }, C_BG);
	SDL_Color text = ui_theme_light() ? ui_key_ink() : C_TEXT;

	int m = px * 6;
	int headH = px * 18;
	int gameH = headH * 3 / 2;
	/* the logos along the top, on the background (no strip behind them
	 * since Dec 7, 2026: the owner's ask) */
	int topStrip = m * 2 + gameH;
	int ourH = gameH * 4 / 5; /* (a little under the game's logo, centred on the strip) */
	SDL_Rect our = { m, m + (gameH - ourH) / 2, brandW[BRAND_LOGO] * ourH / SDL_max(1, brandH[BRAND_LOGO]), ourH };
	int console = nGames && sel >= 0 ? games[sel].console : CONSOLE_SNES, ourW = console_logo_rect(console, our).w;
	draw_list_logo(scr, console, ui_theme_light(), our);

	/* the hints as glass pills, as over the art */
	int stripTop = glass_bar_top(scr) - (int) (px * 2);
	draw_glass_bar(cfg, scr, NULL);
	if (nGames == 0 || sel < 0) {
		ui_label(scr, r.w / 2, r.h / 2, px * 6, "No games found", text);
		return;
	}
	GameEntry* g = &games[sel];
	/* (as over the art, #98: the logo with a reverse zoom, the picture and
	 * its date cross-faded) */
	fade_prune(&logoF, now, true);
	fade_prune(&thumbF, now, false);
	draw_logo_outs(scr, now, 0);
	if (logoTex[0] || logoTex[1]) {
		fade_begin(&logoF, true, false, now);
		int maxW = r.w - ourW - m * 3;
		int w = logoW * gameH / logoH, h = gameH;
		if (w > maxW) w = maxW, h = logoH * maxW / logoW;
		draw_logo_in(scr, NULL, (SDL_Rect) { r.w - m - w, m + (gameH - h) / 2, w, h }, now, 0);
	} else {
		/* (none coming: the old one goes by itself. Without this a game with no
		 * logo and no module kept the game before's on, waiting, #179) */
		fade_begin(&logoF, false, false, now);
		/* no logo for it yet (or none extracted for this game): its name in its place */
		const GameModule* mod = g->supported ? module_own(system_for_path(g->path), g->code) : NULL;
		int maxW = r.w - ourW - m * 3;
		if (mod && mod->title) ui_title_block(scr, (SDL_Rect) { r.w - m - maxW, m, maxW, gameH }, mod->title, px * 8, text);
	}
	/* (a game with no module has no logo either: the note goes where a
	 * game's logo would, at the top right, beside ours) */
	if (!g->supported) ui_font_text(scr, TF_BODY, r.w - m, m + headH / 2, px * 5, "Single screen only: plays normally", C_DIM, 1);
	char line[400];
	game_note(g, line, sizeof(line));
	if (line[0]) ui_font_text(scr, TF_BODY, r.w - m, topStrip + px * 4, px * 4, line, C_DIM, 1);

	/* the picture of where the game carries on from (the game screen only),
	 * as large as fits between the logos and the hints, its date under it;
	 * its corners rounded as the buttons' are */
	int capH = px * 5;
	int top = topStrip + px * 9, bottom = stripTop - px * 4 - capH - px * 4;
	fade_begin(&thumbF, true, false, now);
	bool said = draw_thumb_outs(scr, now, !thumbSurf);
	float ta = fade_in_a(&thumbF, now);
	SDL_Color dim = C_DIM, ink = text;
	dim.a = alpha_of(words_in_a(&thumbF, now)), ink.a = said ? 255 : dim.a;
	int aw = r.w - m * 2, ah = bottom - top;
	int w = aw, h = aw * SNES_H / SNES_W;
	if (h > ah) h = ah, w = ah * SNES_W / SNES_H;
	SDL_Rect a = { (r.w - w) / 2, top + (ah - h) / 2, w, h };
	char when[120] = "", facts[300] = "";
	bool page = pageK > 0.5f && gamepage_caption(facts, sizeof(facts)); /* (#170: a game's page, its facts under the picture) */
	if (thumbSurf) {
		int f = SDL_max(1, (int) (px / 2)); /* a thin frame, so a dark picture has an edge on the black */
		/* (in the theme's own grey: the theme check reached it with a game's page, #170, whose
		 * list has a picture; it was one grey in both themes) */
		draw_round_thumb_alpha(scr, a, (int) (px * 3), f, ui_theme_light() ? (SDL_Color) { 96, 98, 122, 255 } : C_DIM, alpha_of(ta));
		snprintf(when, sizeof(when), "%s", thumbWhen);
		if (page) ui_font_text(scr, TF_BODY, r.w / 2, a.y + a.h + px * 6, fit_cap(TF_BODY, capH, r.w - m * 4, facts), facts, text, 0);
		else if (when[0]) ui_font_text(scr, TF_BODY, r.w / 2, a.y + a.h + px * 6, capH, when, dim, 0);
	} else {
		a = (SDL_Rect) { a.x, top, a.w, bottom - top }; /* (its words in the middle) */
		ui_label(scr, r.w / 2, (top + bottom) / 2, px * 7, retrodx_code(g->code) ? tr("Plays in RetroDX (Beta)") : page ? facts : pageK > 0.5f ? "Not played yet" : "No save state yet", ink); /* (#128) */
	}
	thumbShownRect = a;
	snprintf(captionShown, sizeof(captionShown), "%s", when);
	capShownAt = (SDL_Point) { r.w / 2, a.y + a.h + (int) (px * 6) }, capShownH = capH, capShownC = C_DIM;
	noStateShown = !thumbSurf, noStateShownH = px * 7, noStateShownC = text;
}

/* -------------------------------------------------------------- list: a grid of logos */

#define C_EDGE ui_accent_color(AC_EDGE)

typedef struct {
	int headerH, listH, m, gap, tileW, tileH, rowH, cols, visibleRows;
	int railW, letterH; /* the letters down the right side: their strip's width (0: none), and a letter's height */
	int dockTop; /* the dock's top: the list runs on under it, but scrolls far enough that the last row sits above it,
	              * and the selected game is kept above it (listH is the room above it) */
} ListGeom;

/* The game list as names (default) or a grid of logos: library_view in
 * <state_dir>/library.cfg, switched by the header button or X. */
static bool listMode = true;

/* The dock's buttons' height, in ui_px units (on the Duo's bottom screen
 * 105 px, 7.5 mm), and the room it takes at the bottom (the owner, Dec 7,
 * 2026: the buttons were a header bar at the top). The list runs the whole
 * screen, under the dock's buttons and pill, which float over it: no band
 * of their own (the owner, Dec 14, 2026, #140) */
#define HEADER_BTN 21
#define DOCK_ROOM (15 + 8) /* (the dock's pill, DOCK_PILL, and room round it) */
/* The tabs' bar along the top (#194), floating over the games as the dock
 * does: from TAB_TOP down, TAB_H high; the games start under it. None with
 * one tab. */
#define TAB_TOP 4
#define TAB_H 14
#define TAB_ROOM 19
static bool tab_bar(void) {
	return nTabs > 1;
}
#define RAIL_W 10
#define RAIL_SCREENS 3 /* a list longer than this many screenfuls has the letters down its side */
static ListGeom list_geom(int scr) {
	ListGeom g;
	SDL_Rect r = screens[scr].rect;
	float px = ui_px(scr);
	g.headerH = px * 2 + (tab_bar() ? (int) (px * TAB_ROOM) : 0);
	g.dockTop = r.h - px * DOCK_ROOM;
	g.listH = g.dockTop - g.headerH;
	g.m = px * 4;
	if (listMode) { /* one row per game */
		g.gap = px * 2;
		g.cols = 1;
		g.tileH = px * 17;
	} else { /* two columns of logos */
		g.gap = px * 4;
		g.cols = 2;
		g.tileH = px * 40;
	}
	g.rowH = g.tileH + g.gap;
	g.visibleRows = SDL_max(1, (g.listH - g.m) / g.rowH);
	bool rail = nLetters > 1 && (nTab + g.cols - 1) / g.cols > RAIL_SCREENS * g.visibleRows;
	g.railW = rail ? (int) (px * RAIL_W) : 0;
	g.letterH = rail ? SDL_min((int) (px * 10), (int) (g.listH - px * 4) / nLetters) : 0;
	g.tileW = (r.w - g.m * 2 - g.gap * (g.cols - 1) - g.railW) / g.cols;
	return g;
}

static SDL_Rect tile_rect(ListGeom* g, int i, int scroll) {
	int row = (i - tabAt) / g->cols, col = (i - tabAt) % g->cols; /* (i: a game of the lit tab) */
	return (SDL_Rect) { g->m + col * (g->tileW + g->gap), g->headerH + g->m + row * g->rowH - scroll, g->tileW, g->tileH };
}

/* each game's logo, loaded on first sight; reloaded when a new one is
 * extracted. As many as there are games (once 256 at most: a library of
 * more couldn't be scrolled past its 256th game) */
typedef struct {
	SDL_Texture* logo[2];
	int w, h;
	bool tried;
	/* SteamGridDB's logo (issue #37), when it's on: used where it scales
	 * well in the tile, else the usual one */
	SDL_Texture* sg[2];
	int sgW, sgH;
	int sgState; /* 0 not looked for, 1 decoding, 2 ready, 3 none or unreadable */
	unsigned sgGen; /* sgdb_generation() when last looked for */
	char sgPath[1100];
	SDL_Texture* sgShadow[2]; /* (its shadow, for over the hero) */
	int sgSW, sgSH, sgPad;
	/* the hero, as the tile (steamgriddb_tiles): cut to the tile's size,
	 * its corners round; let go of when it's far off screen */
	SDL_Texture* hero[2];
	int heroW, heroH;
	int heroState; /* as sgState */
	unsigned heroGen;
	Uint32 heroAt; /* (when it came: it fades in) */
	int heroReqW;  /* (the width asked of the loader) */
	char heroPath[1100];
	char pos[16];  /* the logo's place and size over it: the game's own look, else Settings' */
	int size;
} Tile;
static Tile* tiles;
static int capTiles;

static void tile_hero_free(Tile* tl) {
	ui_free_image(tl->hero);
	tl->heroState = 0, tl->heroGen = 0, tl->heroPath[0] = 0;
}

static void tile_logo_free(Tile* tl) {
	ui_free_image(tl->logo);
	ui_free_image(tl->sg);
	ui_free_image(tl->sgShadow);
	tl->tried = false;
	tl->sgState = 0, tl->sgGen = 0, tl->sgPath[0] = 0;
}

static void free_tiles(void) {
	for (int i = 0; i < capTiles; ++i) tile_logo_free(&tiles[i]), tile_hero_free(&tiles[i]);
}

static SDL_Surface* shadow_of(const SDL_Surface* s, int pad);
static SDL_Surface* cover_surface(const SDL_Surface* s, int w, int h);
static void round_alpha(SDL_Surface* s, int rad);

static void art_query(int i, char* q, size_t n);

/* Making a picture a tile can be drawn with takes the Duo 3 to 8 ms, and a new row of the grid
 * wants six at once: a frame lost every row (#194). While the list moves, one a frame. */
static int tileWork;
static bool tile_may_work(void) {
	return tileWork > 0;
}

/* a tile's SteamGridDB logo: its art asked for, the logo decoded when it's
 * on disk (looked for again when sgdb.c has news) */
static void tile_sgdb(Tile* tl, int i) {
	if (tl->sgState == 0 || (tl->sgState == 3 && tl->sgGen != sgdb_generation())) {
		tl->sgGen = sgdb_generation();
		char q[256];
		art_query(i, q, sizeof(q));
		sgdb_want(games[i].code, q);
		if (sgdb_logo_file(games[i].code, tl->sgPath, sizeof(tl->sgPath))) {
			sgdb_load(tl->sgPath, 640, 320);
			tl->sgState = 1;
		} else {
			tl->sgState = 3;
		}
	}
	if (tl->sgState == 1 && tile_may_work()) {
		SDL_Surface* s = sgdb_take(tl->sgPath, 640, 320);
		if (s) {
			--tileWork;
			tl->sgPad = SDL_max(2, s->w / 14);
			SDL_Surface* sh = shadow_of(s, tl->sgPad);
			if (sh) ui_load_surface(sh, tl->sgShadow, &tl->sgSW, &tl->sgSH, true);
			tl->sgState = ui_load_surface(s, tl->sg, &tl->sgW, &tl->sgH, true) ? 2 : 3;
		} else if (sgdb_failed(tl->sgPath, 640, 320)) {
			tl->sgState = 3;
		}
	}
}

/* a tile's hero (steamgriddb_tiles): decoded when it's on disk, then cut to
 * w x h with corners of radius rad; the logo's place and size read then */
static void tile_hero(const Config* cfg, Tile* tl, int i, int w, int h, int rad) {
	if (tl->heroState == 0 || (tl->heroState == 3 && tl->heroGen != sgdb_generation())) {
		tl->heroGen = sgdb_generation();
		if (sgdb_hero_file(games[i].code, tl->heroPath, sizeof(tl->heroPath))) {
			tl->heroReqW = w * 5 / 4;
			sgdb_load(tl->heroPath, tl->heroReqW, 0);
			tl->heroState = 1;
		} else {
			tl->heroState = 3;
		}
		snprintf(tl->pos, sizeof(tl->pos), "%s", cfg->sgdbLogo);
		tl->size = cfg->sgdbLogoSize;
		char v[40];
		if (sgdb_look_get(games[i].code, "steamgriddb_logo", v, sizeof(v))) snprintf(tl->pos, sizeof(tl->pos), "%s", v);
		if (sgdb_look_get(games[i].code, "steamgriddb_logo_size", v, sizeof(v))) tl->size = atoi(v);
	}
	if (tl->heroState == 1 && tile_may_work()) {
		SDL_Surface* s = sgdb_take(tl->heroPath, tl->heroReqW, 0);
		if (s) {
			--tileWork;
			SDL_Surface* c = cover_surface(s, w, h);
			SDL_FreeSurface(s);
			if (c) round_alpha(c, rad);
			tl->heroState = c && ui_load_surface(c, tl->hero, &tl->heroW, &tl->heroH, true) ? 2 : 3;
			tl->heroAt = ui_clock_ms();
		} else if (sgdb_failed(tl->heroPath, tl->heroReqW, 0)) {
			tl->heroState = 3;
		}
	}
}

/* where the logo goes in an art tile: as on the top screen (pos, size), in
 * the tile's room */
static SDL_Rect tile_logo_rect(const char* pos, int size, int lw, int lh, SDL_Rect t, float px) {
	bool centre = !strcmp(pos, "centre");
	bool top = !strcmp(pos, "right") || !strcmp(pos, "topleft") || !strcmp(pos, "topcentre");
	bool right = !strcmp(pos, "right") || !strcmp(pos, "bottomright");
	bool hmid = centre || !strcmp(pos, "topcentre") || !strcmp(pos, "bottomcentre");
	int pad = px * 6, scale = SDL_clamp(size, 50, 200);
	int maxW = SDL_min(t.w * (centre ? 55 : 45) / 100 * scale / 100, t.w - pad * 2);
	int maxH = SDL_min((t.h - pad * 2) * (centre ? 80 : 62) / 100 * scale / 100, t.h - pad * 2);
	int w = maxW, h = lh * maxW / lw;
	if (h > maxH) h = maxH, w = lw * maxH / lh;
	int x = hmid ? t.x + (t.w - w) / 2 : right ? t.x + t.w - pad - w : t.x + pad;
	int y = centre ? t.y + (t.h - h) / 2 : top ? t.y + pad : t.y + t.h - pad - h;
	return (SDL_Rect) { x, y, w, h };
}

/* room for n games' tiles (new ones empty) */
static void tiles_for(int n) {
	if (n <= capTiles) return;
	int cap = capTiles ? capTiles : 256;
	while (cap < n) cap *= 2;
	Tile* t = realloc(tiles, sizeof(*t) * (size_t) cap);
	if (!t) return;
	memset(t + capTiles, 0, sizeof(*t) * (size_t) (cap - capTiles));
	tiles = t, capTiles = cap;
}

/* The header: the theme and the list / grid buttons at the left, Supported
 * Games and Settings at the right. */
/* The dock along the bottom: the theme and the list / grid buttons at the
 * left, round; at the right one glass pill as the top screen's hints,
 * "SELECT Help  START Settings" (the owner, Dec 7, 2026). R2 (or Down from
 * the last row) moves to it, dockSel the one chosen (-1: the list has it) */
static int dockSel = -1;
enum { DOCK_THEME, DOCK_VIEW, DOCK_CONSOLES, DOCK_VMU, DOCK_HELP, DOCK_SETTINGS, DOCK_N };
/* VMU Manager's button: with the Dreamcast's games shown and no others (#207, DC-23) */
static bool dock_vmu(void) {
	if (conShown || !nTab) return false;
	for (int i = tabAt; i < tabAt + nTab; ++i)
		if (games[i].console != CONSOLE_DC) return false;
	return true;
}
/* the console menu has no list / grid button, and none up to itself (#269) */
static bool dock_has(int i) {
	return i == DOCK_VIEW ? !conShown : i == DOCK_CONSOLES ? !conShown && conmenu_there() : i == DOCK_VMU ? dock_vmu() : true;
}
static int dock_step(int i, int by) {
	int to = i + by;
	while (to > 0 && to < DOCK_N - 1 && !dock_has(to)) to += by;
	return to < 0 || to >= DOCK_N ? i : to;
}
#define DOCK_PILL 15 /* the pill's height in ui_px units: the top screen's hint pill's */

static int dock_h(int scr) {
	return (int) (ui_px(scr) * DOCK_PILL);
}

static int dock_y(int scr) {
	return screens[scr].rect.h - (int) (ui_px(scr) * 4) - dock_h(scr);
}

/* a white capsule with SELECT or START on it, d high, from x along cy, as
 * the A and B prompts; returns its width (draw false: only measures) */
static int draw_prompt(int scr, int x, int cy, int d, const char* word, bool draw) {
	int cap = d * 9 / 25, w = ui_font_width(TF_BOLD, cap, word) + d * 7 / 10;
	if (draw) {
		SDL_Color disc = ui_theme_light() ? ui_key_mid(KEY_PLAIN) : (SDL_Color) { 255, 255, 255, 255 };
		ui_fill_round(scr, (SDL_Rect) { x, cy - d / 2, w, d }, disc, d / 2);
		ui_font_text(scr, TF_BOLD, x + w / 2, cy, cap, word, ui_accent_color(AC_SEL_MID), 0);
	}
	return w;
}

/* the pill and its two parts: [0] Help (SELECT), [1] Settings (START) */
typedef struct {
	SDL_Rect pill, part[2];
} DockPill;
static const char* const dockWord[2] = { N_("Help"), N_("Settings") };
static const char* const dockKey[2] = { "SELECT", "START" };

static DockPill dock_pill(int scr) {
	DockPill dp;
	SDL_Rect r = screens[scr].rect;
	float px = ui_px(scr);
	int d = px * 10, cap = px * 5, in = px * 5, gap = px * 8, m = px * 6, w[2];
	for (int k = 0; k < 2; ++k) w[k] = draw_prompt(scr, 0, 0, d, dockKey[k], false) + (int) (px * 2) + SDL_max((int) (px * 14), ui_label_width(scr, cap, dockWord[k]));
	int ph = dock_h(scr), pw = in * 2 + w[0] + gap + w[1];
	dp.pill = (SDL_Rect) { r.w - m - pw, dock_y(scr), pw, ph };
	int x = dp.pill.x + in;
	for (int k = 0; k < 2; ++k) {
		dp.part[k] = (SDL_Rect) { x - (int) (px * 3), dp.pill.y + (int) (px * 2), w[k] + (int) (px * 6), ph - (int) (px * 4) };
		x += w[k] + gap;
	}
	return dp;
}

static SDL_Rect settings_button(int scr) {
	return dock_pill(scr).part[1];
}

/* A centred label that fits maxW x maxH: shrunk first; when that would be much smaller than cap and the text has a space, on two lines (as large as fits). Longer translations (French's "Touch or use the D-Pad", "Supported") need it. */
static void label_fit(int scr, int cx, int cy, int cap, int maxW, int maxH, const char* text) {
	int w = ui_label_width(scr, cap, text), one = cap;
	if (w > maxW && w > 0) one = (int) ((long long) cap * maxW / w);
	const char* sp = NULL;
	if (one < cap * 75 / 100) {
		size_t n = strlen(text), best = n;
		for (size_t i = 1; i + 1 < n; ++i)
			if (text[i] == ' ' && (best == n || labs((long) i - (long) n / 2) < labs((long) best - (long) n / 2))) best = i;
		if (best < n) sp = text + best;
	}
	if (!sp) {
		ui_label(scr, cx, cy, SDL_max(one, cap * 45 / 100), text, C_TEXT);
		return;
	}
	char a[160], b[160];
	size_t la = (size_t) (sp - text);
	snprintf(a, sizeof a, "%.*s", (int) SDL_min(la, sizeof a - 1), text);
	snprintf(b, sizeof b, "%s", sp + 1);
	int wa = ui_label_width(scr, cap, a), wb = ui_label_width(scr, cap, b), wm = SDL_max(wa, wb), two = cap;
	if (wm > maxW && wm > 0) two = (int) ((long long) cap * maxW / wm);
	two = SDL_min(two, maxH * 24 / 100); /* two lines, each a cap high, with a gap, in the button */
	two = SDL_max(two, cap * 45 / 100);
	if (two < one) two = one;
	ui_label(scr, cx, cy - two * 9 / 10, two, a, C_TEXT);
	ui_label(scr, cx, cy + two * 9 / 10, two, b, C_TEXT);
}

/* the pill's other part: Help (its General and Supported Games tabs) */
static SDL_Rect games_button(int scr) {
	return dock_pill(scr).part[0];
}

/* square button at the left: the dark or light theme */
static SDL_Rect theme_button(int scr) {
	float px = ui_px(scr);
	int h = dock_h(scr);
	return (SDL_Rect) { px * 6, dock_y(scr), h, h };
}

/* square button right of that: switches between list and grid */
static SDL_Rect view_button(int scr) {
	SDL_Rect tb = theme_button(scr);
	float px = ui_px(scr);
	return (SDL_Rect) { tb.x + tb.w + px * 3, tb.y, tb.w, tb.h };
}

/* and, right of that, up to the consoles (#269, the owner's pick 3A) */
static SDL_Rect consoles_button(int scr) {
	SDL_Rect vb = view_button(scr);
	float px = ui_px(scr);
	return (SDL_Rect) { vb.x + vb.w + px * 3, vb.y, vb.w, vb.h };
}
/* and VMU Manager's after the ones there are */
static SDL_Rect vmu_button(int scr) {
	SDL_Rect b = dock_has(DOCK_CONSOLES) ? consoles_button(scr) : view_button(scr);
	b.x += b.w + (int) (ui_px(scr) * 3);
	return b;
}
/* the last of the round ones there now */
static SDL_Rect last_round_button(int scr) {
	return dock_has(DOCK_VMU) ? vmu_button(scr) : dock_has(DOCK_CONSOLES) ? consoles_button(scr) : dock_has(DOCK_VIEW) ? view_button(scr) : theme_button(scr);
}

/* a moon (the dark theme is on) or a sun (the light one) */
/* a round dock button: the hint pill's glass, or the accent when chosen;
 * the colours for its icon (the glass's face, for a cut-out) */
static void dock_round(int scr, SDL_Rect b, bool chosen, SDL_Color* ink, SDL_Color* mid) {
	if (chosen) {
		ui_key(scr, b, b.h / 2, KEY_SEL);
		*mid = ui_key_mid(KEY_SEL), *ink = ui_ink_on(*mid);
	} else {
		draw_glass(scr, b);
		*ink = (SDL_Color) { 238, 240, 255, 255 };
		*mid = ui_theme_light() ? (SDL_Color) { 150, 150, 158, 255 } : (SDL_Color) { 16, 16, 21, 255 };
	}
}

static void draw_theme_button(int scr) {
	SDL_Rect b = theme_button(scr);
	SDL_Color ink, mid;
	dock_round(scr, b, dockSel == DOCK_THEME, &ink, &mid);
	int cx = b.x + b.w / 2, cy = b.y + b.h / 2, r = b.h * 13 / 56;
	if (!ui_theme_light()) {
		ui_fill_round(scr, (SDL_Rect) { cx - r, cy - r, r * 2, r * 2 }, ink, r);
		ui_fill_round(scr, (SDL_Rect) { cx - r + r * 7 / 10, cy - r - r * 3 / 10, r * 2 * 85 / 100, r * 2 * 85 / 100 }, mid, r * 85 / 100);
	} else {
		int c = r * 62 / 100;
		ui_fill_round(scr, (SDL_Rect) { cx - c, cy - c, c * 2, c * 2 }, ink, c);
		int d = SDL_max(2, r * 4 / 10), far = r * 105 / 100, near = r * 75 / 100;
		for (int i = 0; i < 8; ++i) {
			static const int dx[8] = { 1, 1, 0, -1, -1, -1, 0, 1 }, dy[8] = { 0, 1, 1, 1, 0, -1, -1, -1 };
			int k = (dx[i] && dy[i]) ? near * 7 / 10 + d / 2 : far;
			ui_fill_round(scr, (SDL_Rect) { cx + dx[i] * k - d / 2, cy + dy[i] * k - d / 2, d, d }, ink, d / 2);
		}
	}
}

/* the pill: SELECT Help, START Settings; the one chosen in the dock lit */
static void draw_dock_pill(int scr) {
	DockPill dp = dock_pill(scr);
	float px = ui_px(scr);
	int d = px * 10, cap = px * 5, cy = dp.pill.y + dp.pill.h / 2;
	draw_glass(scr, dp.pill);
	for (int k = 0; k < 2; ++k) {
		if (dockSel == DOCK_HELP + k) ui_key(scr, dp.part[k], dp.part[k].h / 2, KEY_SEL);
		int x = dp.part[k].x + (int) (px * 3);
		x += draw_prompt(scr, x, cy, d, dockKey[k], true) + (int) (px * 2);
		int ww = SDL_max((int) (px * 14), ui_label_width(scr, cap, dockWord[k]));
		ui_label(scr, x + ww / 2, cy, cap, dockWord[k], C_TEXT);
	}
}

/* Four squares (in the list: switch to the grid) or a list, a dot and a
 * line on each of three rows (in the grid: switch to the list; three lines
 * alone would be a menu's). */
static void draw_view_button(int scr) {
	SDL_Rect b = view_button(scr);
	SDL_Color ink, mid;
	dock_round(scr, b, dockSel == DOCK_VIEW, &ink, &mid);
	int cx = b.x + b.w / 2, cy = b.y + b.h / 2;
	if (listMode) {
		int sq = b.h * 12 / 56, gap = b.h * 6 / 56;
		for (int i = 0; i < 2; ++i) {
			for (int j = 0; j < 2; ++j) {
				SDL_Rect q = { cx - sq - gap / 2 + i * (sq + gap), cy - sq - gap / 2 + j * (sq + gap), sq, sq };
				ui_fill_round(scr, q, ink, SDL_max(1, sq / 4));
			}
		}
	} else {
		int dot = SDL_max(3, b.h * 7 / 56), lw = b.h * 19 / 56, lh = SDL_max(2, b.h * 5 / 56), gap = b.h * 6 / 56;
		int x0 = cx - (dot + gap + lw) / 2;
		for (int j = -1; j <= 1; ++j) {
			int y = cy + j * (dot + gap);
			ui_fill_round(scr, (SDL_Rect) { x0, y - dot / 2, dot, dot }, ink, dot / 2);
			ui_fill_round(scr, (SDL_Rect) { x0 + dot + gap, y - lh / 2, lw, lh }, ink, lh / 2);
		}
	}
}

/* A console from the front: its body, its lid's round, two sockets for pads */
static void draw_consoles_button(int scr) {
	if (!dock_has(DOCK_CONSOLES)) return;
	SDL_Rect b = consoles_button(scr);
	SDL_Color ink, mid;
	dock_round(scr, b, dockSel == DOCK_CONSOLES, &ink, &mid);
	int cx = b.x + b.w / 2, cy = b.y + b.h / 2, w = b.w * 54 / 100, h = b.h * 38 / 100, d = b.h * 24 / 100, s = SDL_max(2, b.h * 7 / 100);
	ui_fill_round(scr, (SDL_Rect) { cx - w / 2, cy - h / 2, w, h }, ink, SDL_max(2, h / 5));
	ui_fill_round(scr, (SDL_Rect) { cx - d / 2, cy - h / 2 + s / 2, d, d }, mid, d / 2);
	for (int k = -1; k <= 1; k += 2) ui_fill_round(scr, (SDL_Rect) { cx + k * w * 36 / 100 - s / 2, cy + h / 2 - s * 2, s, s }, mid, s / 2);
}

static void draw_vmu_button(int scr) {
	if (!dock_has(DOCK_VMU)) return;
	SDL_Rect b = vmu_button(scr);
	SDL_Color ink, mid;
	dock_round(scr, b, dockSel == DOCK_VMU, &ink, &mid);
	int d = b.h * 60 / 100;
	vmushow_sign(scr, (SDL_Rect) { b.x + (b.w - d) / 2, b.y + (b.h - d) / 2, d, d }, ink, mid);
}

/* library.cfg: the game list's own settings (and, on Android, the ROM and
 * save folders and the saves' type, from Settings > Folders). */
static void save_library_cfg(const Config* cfg) {
	char file[1100];
	snprintf(file, sizeof(file), "%s/library.cfg", cfg->stateDir);
	FILE* f = fopen(file, "w");
	if (!f) return;
	fprintf(f, "# written by the game list\nlibrary_view = %s\n", listMode ? "list" : "grid");
	/* (Settings > Save States: shared with RetroArch or not, issue #39) */
	fprintf(f, "state_folder = %s\n", strcmp(cfg->stateFolder, "retroarch") ? "retrods" : "retroarch");
	/* (Settings > RetroArch's Folder: one chosen by hand, or empty: found from RetroArch's settings) */
	fprintf(f, "retroarch_state_dir = %s\n", cfg->raStateDir);
#ifdef __ANDROID__
	fprintf(f, "rom_dir = %s\nrom_dir_psx = %s\nrom_dir_dc = %s\nrom_dir_xbox = %s\n", cfg->romDir, cfg->psxDir, cfg->dcDir, cfg->xboxDir);
	/* (Settings > Folders; empty: next to the games) */
	fprintf(f, "save_dir = %s\nsave_ext = %s\n", cfg->saveDir, cfg->saveExt[0] ? cfg->saveExt : "sav");
#endif
	fclose(f);
}

static void setting_changed(Config* cfg, const Setting* st);
/* the theme button: dark or light, kept for all games (prefs.cfg) */
static void toggle_theme(Config* cfg) {
	cfg->lightTheme = !cfg->lightTheme;
	setting_changed(cfg, config_setting("theme"));
}

static void toggle_view(Config* cfg) {
	listMode = !listMode;
	snprintf(cfg->libraryView, sizeof(cfg->libraryView), "%s", listMode ? "list" : "grid");
	save_library_cfg(cfg);
	haptics_tick();
}

/* Can RetroDS write where it keeps its files (states, logos, screenshots)?
 * Checked once a run; when it can't, the game list's header says so
 * instead of everything failing quietly. */
static char storageMsg[256];
static void storage_check(const Config* cfg) {
	static bool checked;
	if (checked) return;
	checked = true;
	char path[1100];
	mkdirs(cfg->stateDir);
	snprintf(path, sizeof(path), "%s/.write-test", cfg->stateDir);
	FILE* f = fopen(path, "w");
	bool ok = f && fputs("ok\n", f) >= 0;
	if (f && fclose(f) != 0) ok = false;
	remove(path);
	/* the data folder couldn't be reached or moved to (paths.c) */
	if (ok && data_dir_note()[0]) snprintf(storageMsg, sizeof(storageMsg), "%s", data_dir_note());
	if (ok) return;
	fprintf(stderr, "storage: can't write in %s\n", cfg->stateDir);
	/* (on Android without All files access the app's own folder is used,
	 * which is always writable: this is something else, so no advice) */
	snprintf(storageMsg, sizeof(storageMsg), tr("Can't save files here: no states, logos or screenshots"));
}

/* A message a game left on its way back to the list (no BIOS, a ROM that
 * didn't open): game.c's on-screen message, which only the game drew, so
 * the player saw nothing. A glass panel over the list's lower part until it
 * times out. */
static void draw_notice(int scr) {
	const char* msg = ui_osd_text();
	if (!msg) return;
	SDL_Rect r = screens[scr].rect;
	float px = ui_px(scr);
	int cap = px * 4, in = px * 7, w = r.w - (int) (px * 12);
	int th = ui_font_wrap_height(TF_BODY, w - in * 2, cap, msg);
	int h = SDL_max((int) (px * 15), th + (int) (px * 8));
	SDL_Rect a = { (r.w - w) / 2, r.h - (int) (px * (DOCK_ROOM + 4)) - h, w, h };
	draw_glass(scr, a);
	ui_font_wrap(scr, TF_BODY, a.x + in, a.y + (h - th) / 2, w - in * 2, cap, msg, C_TEXT);
}

/* The storage note's glass pill, between the list / grid button and the
 * dock's pill (w 0: no note) */
static SDL_Rect storage_note(int scr) {
	if (!storageMsg[0]) return (SDL_Rect) { 0, 0, 0, 0 };
	float px = ui_px(scr);
	SDL_Rect vb = last_round_button(scr);
	int l = vb.x + vb.w + px * 4, rr = dock_pill(scr).pill.x - px * 4, in = px * 5;
	int w = SDL_min(rr - l, ui_font_width(TF_BOLD, px * 4, storageMsg) + in * 2);
	if (w < vb.h) return (SDL_Rect) { 0, 0, 0, 0 };
	return (SDL_Rect) { (l + rr - w) / 2, vb.y, w, vb.h };
}

/* A point on one of the dock's pieces (its round buttons, the pill, the
 * storage note): the dock's, never the game under it (#140) */
static bool on_dock(int scr, int x, int y) {
	SDL_Point pt = { x, y };
	SDL_Rect tb = theme_button(scr), vb = view_button(scr), cb = consoles_button(scr), mb = vmu_button(scr), pl = dock_pill(scr).pill, sm = storage_note(scr);
	return SDL_PointInRect(&pt, &tb) || (dock_has(DOCK_VIEW) && SDL_PointInRect(&pt, &vb)) || (dock_has(DOCK_CONSOLES) && SDL_PointInRect(&pt, &cb)) || (dock_has(DOCK_VMU) && SDL_PointInRect(&pt, &mb)) || SDL_PointInRect(&pt, &pl) || (sm.w > 0 && SDL_PointInRect(&pt, &sm));
}

/* "Single screen only" on a game's row or tile (on: the selected one): a
 * chip in the theme's own grey, darker on the selected key (the owner's
 * pick of three, Dec 14, 2026, #140: it was a fixed green, its text dark
 * on it in the light theme) */
static void draw_tag(int scr, SDL_Rect tg, bool on, Uint8 alpha) {
	float px = ui_px(scr);
	SDL_Color f = on ? (SDL_Color) { 0, 0, 0, 80 } : ui_theme_light() ? (SDL_Color) { 226, 226, 233, 255 } : (SDL_Color) { 46, 46, 56, 255 };
	SDL_Color ink = on ? (SDL_Color) { 255, 255, 255, 255 } : C_TEXT;
	f.a = (Uint8) (f.a * alpha / 255), ink.a = alpha;
	ui_fill_round(scr, tg, f, px * 2);
	ui_label(scr, tg.x + tg.w / 2, tg.y + tg.h / 2, px * 4, "Single screen only", ink);
}

/* ---- the tabs' bar (#194; the owner's picks, Dec 27, 2026, from ui-mockups/game-list-tabs-2) */
static int shoulder_w(int scr, int tabH);
static void draw_shoulders(int scr, bool second, SDL_Rect first, SDL_Rect last);
static SDL_Rect tab_rect(int scr, int i) {
	float px = ui_px(scr);
	int h = px * TAB_H, m = (int) (px * 4) + shoulder_w(scr, h), gap = px * 3;
	int w = (screens[scr].rect.w - m * 2 - gap * (nTabs - 1)) / SDL_max(1, nTabs);
	return (SDL_Rect) { m + i * (w + gap), (int) (px * TAB_TOP), w, h };
}
/* what a tap on the bar is on: a tab, else -1 (L1's key), -2 (R1's), -3 (between them) */
static int tab_hit(int scr, int x, int y) {
	SDL_Point p = { x, y };
	for (int i = 0; i < nTabs; ++i) {
		SDL_Rect r = tab_rect(scr, i);
		if (SDL_PointInRect(&p, &r)) return i;
	}
	SDL_Rect a = tab_rect(scr, 0), b = tab_rect(scr, nTabs - 1);
	return x < a.x ? -1 : x >= b.x + b.w ? -2 : -3;
}
/* a point on the bar: the bar's, never the game's under it (as on_dock) */
static bool on_tab_bar(int scr, int x, int y) {
	(void) x;
	return tab_bar() && y < (int) (ui_px(scr) * (TAB_TOP + TAB_H + 1));
}
static void draw_tab_bar(int scr) {
	if (!tab_bar()) return;
	float px = ui_px(scr);
	int cap = px * 5;
	for (int i = 0; i < nTabs; ++i) cap = SDL_min(cap, fit_cap(TF_BOLD, px * 5, tab_rect(scr, i).w - (int) (px * 4), tabs[i].name)); /* (one size for all) */
	for (int i = 0; i < nTabs; ++i) {
		SDL_Rect t = tab_rect(scr, i);
		if (i == tab) ui_key(scr, t, t.h / 2, KEY_SEL);
		else draw_glass(scr, t);
		ui_font_text(scr, TF_BOLD, t.x + t.w / 2, t.y + t.h / 2, cap, tabs[i].name, i == tab ? ui_ink_on(ui_key_mid(KEY_SEL)) : C_TEXT, 0);
	}
	SDL_Rect a = tab_rect(scr, 0), b = tab_rect(scr, nTabs - 1);
	if (ui_theme_light()) {
		/* (their light keys on white: on the tabs' glass) */
		int w = shoulder_w(scr, a.h) + (int) (px * 0.5f), h = a.h * 9 / 10 * 16 / 25 + (int) (px * 3);
		draw_glass(scr, (SDL_Rect) { a.x - w, a.y + (a.h - h) / 2, w - (int) (px * 1.5f), h });
		draw_glass(scr, (SDL_Rect) { b.x + b.w + (int) (px * 2), b.y + (b.h - h) / 2, w - (int) (px * 1.5f), h });
	}
	draw_shoulders(scr, false, a, b);
}

/* ---- the letters down the side of a long tab (#194): a tap, or a finger down them, goes to a
 * letter's first game; Up or Down held long enough runs through them */
static bool railHeld; /* (a finger on them) */
static SDL_Rect letter_rect(int scr, const ListGeom* g, int k) {
	return (SDL_Rect) { screens[scr].rect.w - g->railW - (int) ui_px(scr), g->headerH + (int) (ui_px(scr) * 2) + k * g->letterH, g->railW, g->letterH };
}
/* the letter at a point (-1: not on them); held: at that height, wherever across */
static int letter_hit(int scr, const ListGeom* g, int x, int y, bool held) {
	if (!g->railW) return -1;
	SDL_Rect a = letter_rect(scr, g, 0);
	int k = (y - a.y) / SDL_max(1, a.h);
	if (held) return SDL_clamp(k, 0, nLetters - 1);
	return x >= a.x - (int) (ui_px(scr) * 2) && y >= a.y && k < nLetters ? k : -1;
}
static void draw_letters(int scr, const ListGeom* g, int sel, int scroll) {
	if (!g->railW) return;
	float px = ui_px(scr);
	/* (the game chosen's letter; with it scrolled off the screen, the first game's there) */
	ListGeom q = *g;
	SDL_Rect s = tile_rect(&q, sel, scroll);
	int at = sel;
	if (s.y + s.h <= g->headerH || s.y >= g->dockTop) at = tabAt + SDL_clamp((scroll + g->rowH / 2) / g->rowH * g->cols, 0, SDL_max(0, nTab - 1));
	int lit = letter_at(at), cap = SDL_min((int) (px * 4.5f), g->letterH * 64 / 100);
	for (int k = 0; k < nLetters; ++k) {
		SDL_Rect r = letter_rect(scr, g, k);
		int cy = r.y + r.h / 2;
		if (k == lit) {
			/* (as tall as leaves the letters beside it whole) */
			int h = r.h * 118 / 100;
			ui_key(scr, (SDL_Rect) { r.x + (int) px, cy - h / 2, r.w - (int) (px * 2), h }, h * 2 / 5, KEY_SEL);
		}
		ui_font_text(scr, TF_BOLD, r.x + r.w / 2, cy, cap, letters[k].s, k == lit ? ui_ink_on(ui_key_mid(KEY_SEL)) : ui_accent_color(ui_theme_light() ? AC_SEL_MID : AC_SEL_RING), 0);
	}
}

static bool listKeyBare; /* the selected game's key isn't drawn: the start's band is leaving from it (#170) */
static Config* behindCfg; /* the list as last drawn: under a page drawn elsewhere (page_behind, #157) */
static int behindSel, behindScroll;
static Scroll listScroll = { .name = "the game list" }; /* (its place is the loop's `scroll`, taken from here each frame) */
static int behindSystemSel; /* System's row that opened one (settings_activate) */
enum { BW_SETTINGS, BW_FOLDERS, BW_SETUP, BW_GAMEPAGE /* (a game's page: its Settings for this game, #170) */ };
static int behindPage = BW_SETTINGS; /* what a page drawn elsewhere was opened from (page_behind) */
static void draw_dock(int scr);
static void draw_consoles(int scr);
static void draw_list(Config* cfg, int scr, int sel, int scroll) {
	behindCfg = cfg, behindSel = sel, behindScroll = scroll;
	if (conShown) {
		draw_consoles(scr);
		return;
	}
	SDL_Rect r = screens[scr].rect;
	float px = ui_px(scr);
	ListGeom g = list_geom(scr);
	ui_fill(scr, (SDL_Rect) { 0, 0, r.w, r.h }, C_BG);
	if (nGames == 0) {
		ui_label(scr, r.w / 2, r.h / 2 - px * 14, px * 6, cfg->showAll ? "No games found" : "No supported games found", C_TEXT);
		/* the folders looked in: the Super Nintendo's, then each one chosen for another system */
		const char* const dirs[] = { cfg->romDir, cfg->psxDir, cfg->dcDir };
		int y = r.h / 2;
		for (size_t i = 0; i < sizeof(dirs) / sizeof(dirs[0]); ++i) {
			if (i && !dirs[i][0]) continue;
			char dir[300];
			fit_text(dir, sizeof(dir), TF_BODY, px * 5, dirs[i], r.w - px * 16);
			ui_font_text(scr, TF_BODY, r.w / 2, y, px * 5, dir, C_GOLD, 0);
			y += px * 12;
		}
		if (!cfg->showAll) ui_font_text(scr, TF_BODY, r.w / 2, y + px * 2, px * 4, tr("To list every game: Help (SELECT) > Supported Games."), C_DIM, 0);
	}
	int done, total;
	logo_progress(&done, &total);
	bool extracting = done < total;
	tiles_for(nGames);
	tileWork = scroll_moving(&listScroll) ? 1 : 64;
	/* (the list the whole screen down, under the dock, which is drawn
	 * over it after, #140; kept to the screen: the glow round the selected
	 * one reaches past its edges) */
	SDL_Rect lclip = { r.x, r.y, r.w, r.h };
	ui_clip(scr, &lclip);
	for (int i = tabAt; i < tabAt + nTab && i < capTiles; ++i) { /* (another tab's keep the pictures they were left with: a screenful or so) */
		SDL_Rect t = tile_rect(&g, i, scroll);
		if (t.y + t.h <= 0 || t.y >= r.h) {
			/* (an art tile far off screen lets its picture go) */
			if (tiles[i].heroState && (t.y + t.h < -r.h || t.y > r.h * 2)) tile_hero_free(&tiles[i]);
			/* (its logo too, further off: over 1,000 games they came to 190 MB, #194) */
			if ((tiles[i].tried || tiles[i].sgState) && (t.y + t.h < -r.h * 3 || t.y > r.h * 4)) tile_logo_free(&tiles[i]);
			continue;
		}
		bool on = i == sel;
		/* (words behind the tabs' bar fade out: they'd show between the tabs and through them, #194) */
		SDL_Color ink = C_TEXT;
		if (tab_bar()) ink.a = alpha_of(SDL_clamp((t.y + t.h / 2 - px * (TAB_TOP + TAB_H - 2)) / (px * 7), 0.f, 1.f));
		/* (the dock has the buttons: the selected game a lighter mark) */
		/* (the list: rows as text with a faint line between them, the
		 * selected one a key; the grid: every tile a key) */
		if (listMode && i + 1 < tabAt + nTab && i != sel && i + 1 != sel) {
			SDL_Rect a = tile_rect(&g, i + 1, scroll);
			if (!tab_bar() || t.y + t.h > g.headerH) ui_group_line(scr, t.x + px * 6, (t.y + t.h + a.y) / 2, t.w - px * 12);
		}
		/* (#170: the selected one's key is out, as the start's band: wipe_from_key) */
		if ((!listMode || on) && !(on && listKeyBare)) ui_key(scr, t, px * 3, on ? (dockSel >= 0 ? KEY_LIT : KEY_SEL) : KEY_PLAIN);
		if (listMode) {
			/* name on the left; region flag and "Single screen only" on the right */
			int right = t.x + t.w - px * 5;
			if (!ink.a) continue;
			if (games[i].flag >= 0) {
				int fh = px * 7;
				int fw = brandH[games[i].flag] ? brandW[games[i].flag] * fh / brandH[games[i].flag] : 0;
				draw_brand(scr, games[i].flag, right - fw, t.y + (t.h - fh) / 2, fh);
				right -= fw + px * 4;
			}
			if (retrodx_code(games[i].code)) {
				/* NFL 2K5 (#128): Beta, in words at the right, in the name's own ink (its tile is RetroDX's green) */
				int tagW = ui_font_width(TF_BOLD, px * 4, "Beta");
				ui_font_text(scr, TF_BOLD, right, t.y + t.h / 2, px * 4, "Beta", ink, 1);
				right -= tagW + px * 6;
			}
			if (!games[i].supported) {
				int tagW = ui_label_width(scr, px * 4, "Single screen only") + px * 6;
				SDL_Rect tg = { right - tagW, t.y + (t.h - px * 11) / 2, tagW, px * 11 };
				draw_tag(scr, tg, on, ink.a);
				right -= tagW + px * 4;
			}
			char line[300];
			fit_text(line, sizeof(line), TF_BOLD, px * 5, games[i].name, right - (t.x + px * 6));
			ui_font_text(scr, TF_BOLD, t.x + px * 6, t.y + t.h / 2, px * 5, line, ink, -1);
			continue;
		}
		Tile* tl = &tiles[i];
		/* (flicked past too fast to see: its pictures aren't asked for, those it lands on are, #266) */
		bool passing = scroll_fast(&listScroll);
		if (!tl->tried && !passing && tile_may_work()) {
			tl->tried = true, --tileWork;
			bool pixelArt;
			if (ui_load_logo(cfg, games[i].path, games[i].code, tl->logo, &tl->w, &tl->h, &pixelArt)) {
				for (int v = 0; v < 2; ++v) {
					if (tl->logo[v]) SDL_SetTextureScaleMode(tl->logo[v], SDL_ScaleModeLinear);
				}
			}
		}
		bool sgShown = false;
		if (sgdb_active(cfg) && cfg->sgdbTiles && !(passing && !tl->heroState)) {
			/* the hero as the tile, the logo over it (SteamGridDB's, else the
			 * ROM's) where the top screen has it; the same size selected or
			 * not (the selected one has the key's glow round it), the others
			 * a little dimmer */
			tile_sgdb(tl, i);
			SDL_Rect hr = t;
			int rad = ui_key_radius(t, (int) (px * 3)); /* (the key's own round corners) */
			tile_hero(cfg, tl, i, hr.w, hr.h, SDL_max(1, rad));
			if (tl->heroState == 2) {
				float fade = wipe_ease((float) (ui_clock_ms() - tl->heroAt) / ART_HERO_MS); /* (as the top screen's, #98) */
				ui_image_alpha(scr, tl->hero, tl->heroW, tl->heroH, "stretch", &hr, alpha_of(fade * (on ? 1.f : 0.82f)));
				SDL_Texture* const* lt = tl->sgState == 2 ? tl->sg : tl->logo;
				int lw = tl->sgState == 2 ? tl->sgW : tl->w, lh = tl->sgState == 2 ? tl->sgH : tl->h;
				if ((lt[0] || lt[1]) && lw > 0 && lh > 0) {
					SDL_Rect a = tile_logo_rect(tl->pos, tl->size, lw, lh, hr, px);
					if (tl->sgState == 2 && (tl->sgShadow[0] || tl->sgShadow[1])) {
						int pad = (int) (tl->sgPad * (float) a.w / lw + 0.5f), drop = (int) px;
						SDL_Rect sr = { a.x - pad + drop / 2, a.y - pad + drop, a.w + pad * 2, a.h + pad * 2 };
						ui_image_alpha(scr, tl->sgShadow, tl->sgSW, tl->sgSH, "stretch", &sr, alpha_of(fade));
					}
					ui_image_alpha(scr, lt, lw, lh, "stretch", &a, alpha_of(fade));
				}
				sgShown = true;
			}
		}
		if (!sgShown && sgdb_active(cfg) && !(passing && !tl->sgState)) {
			tile_sgdb(tl, i);
			if (tl->sgState == 2) {
				/* SteamGridDB's logo, unless it scales poorly here: smaller in
				 * the tile than the usual one would be (a tall logo in a wide
				 * tile), or blown up from a small picture. Then the usual one. */
				int pad = px * 5;
				int aw = t.w - pad * 2, ah = t.h - pad * 2;
				int w = aw, h = tl->sgH * aw / tl->sgW;
				if (h > ah) h = ah, w = tl->sgW * ah / tl->sgH;
				long long usual = (long long) aw * ah * 3 / 10; /* (with no usual logo: under 30% of the room is small) */
				if (tl->w > 0 && tl->h > 0) {
					int uw = aw, uh = tl->h * aw / tl->w;
					if (uh > ah) uh = ah, uw = tl->w * ah / tl->h;
					usual = (long long) uw * uh;
				}
				bool small = (long long) w * h * 4 < usual * 3;
				bool blown = w * 2 > tl->sgW * 3;
				if (!small && !blown) {
					SDL_Rect a = { t.x + (t.w - w) / 2, t.y + (t.h - h) / 2, w, h };
					ui_image(scr, tl->sg, tl->sgW, tl->sgH, "stretch", &a);
					sgShown = true;
				}
			}
		}
		if (sgShown) {
		} else if (tl->logo[0] || tl->logo[1]) {
			/* the logo, as large as fits with some padding, keeping its shape */
			int pad = px * 5;
			int aw = t.w - pad * 2, ah = t.h - pad * 2;
			int w = aw, h = tl->h * aw / tl->w;
			if (h > ah) h = ah, w = tl->w * ah / tl->h;
			SDL_Rect a = { t.x + (t.w - w) / 2, t.y + (t.h - h) / 2, w, h };
			ui_image(scr, tl->logo, tl->w, tl->h, "stretch", &a);
		} else if (games[i].supported && extracting) {
			ui_label(scr, t.x + t.w / 2, t.y + t.h / 2, px * 4, "Loading logo...", C_DIM);
		} else {
			/* no logo to be had (no module with one, or extraction failed): the name */
			char line[300];
			fit_text(line, sizeof(line), TF_BOLD, px * 5, games[i].name, t.w - px * 10);
			ui_label(scr, t.x + t.w / 2, t.y + t.h / 2, px * 5, line, ink);
		}
		if (games[i].flag >= 0) {
			/* region flag in the bottom-right corner */
			int fh = px * 7;
			int fw = brandH[games[i].flag] ? brandW[games[i].flag] * fh / brandH[games[i].flag] : 0;
			draw_brand(scr, games[i].flag, t.x + t.w - fw - px * 3, t.y + t.h - fh - px * 3, fh);
		}
		if (!games[i].supported) {
			int tagW = ui_label_width(scr, px * 4, "Single screen only") + px * 6;
			SDL_Rect tg = { t.x + t.w - tagW - px * 3, t.y + px * 3, tagW, px * 11 };
			draw_tag(scr, tg, on, 255);
		}
	}
	ui_clip(scr, NULL);
	draw_letters(scr, &g, sel, scroll);
	draw_tab_bar(scr);
	draw_dock(scr);
}

/* the dock, floating over the list (no bar behind it, #140), or the console menu */
static void draw_dock(int scr) {
	float px = ui_px(scr);
	SDL_Rect sm = storage_note(scr);
	if (sm.w > 0) {
		/* (in a glass pill of its own, as the dock's: over a game's row) */
		char line[300];
		int in = px * 5;
		fit_text(line, sizeof(line), TF_BOLD, px * 4, storageMsg, sm.w - in * 2);
		draw_glass(scr, sm);
		ui_font_text(scr, TF_BOLD, sm.x + sm.w / 2, sm.y + sm.h / 2, px * 4, line, C_GOLD, 0);
	}
	draw_theme_button(scr);
	if (dock_has(DOCK_VIEW)) draw_view_button(scr);
	draw_consoles_button(scr);
	draw_vmu_button(scr);
	draw_dock_pill(scr);
}

/* ---- the console menu (#269; conmenu.h; docs/MENUS.md): the floor above the list, drawn in its
 * place while conShown. What opens over the list (Settings, Help, an update) opens over it too. */
#define CON_ANIM_MS 400
static struct {
	int dir; /* 1 into the games, -1 up to the consoles, 0 at rest */
	Uint32 at;
	SDL_Texture* list[2]; /* the list's screen, as it will be or as it was */
	int w, h;
} conAnim;

static int con_bottom(int scr) {
	return screens[scr].rect.h - (int) (ui_px(scr) * DOCK_ROOM);
}
static void draw_consoles(int scr) {
	ui_fill(scr, (SDL_Rect) { 0, 0, screens[scr].rect.w, screens[scr].rect.h }, C_BG);
	conmenu_draw_tiles(scr, con_bottom(scr), dockSel >= 0);
	draw_dock(scr);
}
/* the other screen's console, its words and RetroDS's logo for it, so much of them (over what's there) */
static void draw_console_much(int scr, float much, float nearer) {
	float px = ui_px(scr);
	conmenu_draw_console(scr, much, nearer);
	int gameH = (int) (px * 18) * 3 / 2, ourH = gameH * 4 / 5, m = px * 6;
	SDL_Rect our = { m, m + (gameH - ourH) / 2, brandW[BRAND_LOGO] * ourH / SDL_max(1, brandH[BRAND_LOGO]), ourH };
	if (much >= 1) draw_list_logo(scr, conmenu_console(), false, our);
	else console_logo_draw(scr, conmenu_console(), false, our, false, alpha_of(much));
	conmenu_draw_words(scr, much);
}
static void draw_console_top(const Config* cfg, int scr) {
	SDL_Rect all = { 0, 0, screens[scr].rect.w, screens[scr].rect.h };
	wipe_brand_at(-1, (SDL_Rect) { 0, 0, 0, 0 }, CONSOLE_SNES);
	load_brand();
	ui_fill(scr, all, (SDL_Color) { 0, 0, 0, 255 }); /* (black in both themes: the console is light on it) */
	ui_dark_layer(scr, all);
	draw_console_much(scr, 1, 1);
	if (!hintsAsked.n) hint(HK_A, N_("Games")), hint(HK_B, N_("Quit"));
	draw_glass_bar(cfg, scr, NULL);
}

/* The way in and out (the owner's pick 2B): the chosen console's tile grows into the game list,
 * as a game's row grows into its page; on the other screen the console comes at the player and
 * goes as the game's art comes in. Up is the same, the other way. */
static float con_anim_k(void) {
	float t = SDL_clamp((float) (ui_clock_ms() - conAnim.at) / CON_ANIM_MS, 0.f, 1.f);
	return conAnim.dir > 0 ? t : 1 - t;
}
static void con_anim_end(void) {
	if (conAnim.dir > 0) conmenu_close(false);
	conAnim.dir = 0;
	ui_free_image(conAnim.list);
}
static void draw_con_anim(int ls) {
	SDL_Rect b = screens[ls].rect, t = conmenu_tile(ls, con_bottom(ls)), all = { 0, 0, b.w, b.h };
	float k = con_anim_k(), e = wipe_ease(k), px = ui_px(ls), full = wipe_ease(k / 0.4f), out = 1 - wipe_ease(k / 0.55f);
	bool was = conShown;
	conShown = true;
	draw_consoles(ls);
	conShown = was;
	ui_dim(ls, alpha_of(e * 200 / 255.f));
	SDL_Rect g = { (int) (t.x * (1 - e)), (int) (t.y * (1 - e)), (int) (t.w + (b.w - t.w) * e), (int) (t.h + (b.h - t.h) * e) };
	int rad = (int) (ui_key_radius(t, (int) (px * 3)) * (1 - e * e)), rim = SDL_max(2, (int) (px * 0.8f));
	SDL_Color key = ui_key_mid(KEY_SEL), bg = C_BG;
	SDL_Color in = { (Uint8) (key.r + (bg.r - key.r) * full), (Uint8) (key.g + (bg.g - key.g) * full), (Uint8) (key.b + (bg.b - key.b) * full), 255 };
	ui_fill_round(ls, (SDL_Rect) { g.x - rim, g.y - rim, g.w + rim * 2, g.h + rim * 2 }, key, rad + rim);
	ui_fill_round(ls, g, in, rad);
	conmenu_draw_logo(ls, t, conmenu_console(), KEY_SEL, out);
	int edge = rad / 3;
	SDL_Rect clip = { b.x + g.x + edge, b.y + g.y + edge, g.w - edge * 2, g.h - edge * 2 };
	ui_clip(ls, &clip);
	ui_image_alpha(ls, conAnim.list, conAnim.w, conAnim.h, "stretch", &all, alpha_of(wipe_ease((k - 0.35f) / 0.6f)));
	ui_clip(ls, NULL);
}
static void draw_con_anim_top(Config* cfg, int os, int sel) {
	SDL_Rect all = { 0, 0, screens[os].rect.w, screens[os].rect.h };
	float k = con_anim_k(), e = wipe_ease(k);
	bool was = conShown;
	conShown = false, barLater = true;
	draw_preview(cfg, os, sel);
	conShown = was, barLater = false;
	ui_fill(os, all, (SDL_Color) { 0, 0, 0, alpha_of(1 - wipe_ease((k - 0.3f) / 0.7f)) });
	draw_console_much(os, 1 - wipe_ease(k / 0.75f), 1 + 1.1f * e * e);
	if (conShown) hint(HK_A, N_("Games")), hint(HK_B, N_("Quit")); /* (where it's going) */
	draw_glass_bar(cfg, os, NULL);
}
/* starts it, conShown already where it goes; the list's screen is kept as a picture for it */
static void con_anim_start(Config* cfg, int ls, int sel, int scroll) {
	Uint32 t0 = SDL_GetTicks();
	bool up = conShown;
	ui_free_image(conAnim.list);
	conShown = false;
	ui_clear();
	draw_list(cfg, ls, sel, scroll);
	bool ok = ui_snapshot_screen(ls, conAnim.list, &conAnim.w, &conAnim.h);
	ui_clear();
	conShown = up;
	conAnim.dir = !ok ? 0 : up ? -1 : 1, conAnim.at = ui_clock_ms();
	fprintf(stderr, "consoles: %s (the list kept in %u ms)\n", up ? "up from the games" : "into the games", SDL_GetTicks() - t0);
	if (!ok && !up) con_anim_end();
}

/* ------------------------------------------------------------ settings */

static char settingsMsg[320];
static bool updatesOpen;   /* the Updates panel (Linux), over Settings or the game list */
static Scroll updScroll = { .name = "What's new" }; /* its text (longer than the panel) */
static bool updatesNotice; /* opened by an automatic check */
static int updatesSel;
/* the Updates page opened (notice: by an automatic check), What's new at its top, its first row chosen
 * (a new version's buttons have keys of their own: none is chosen) */
static void updates_open(bool notice) {
	updatesOpen = true, updatesNotice = notice, updatesSel = 0;
	scroll_set(&updScroll, 0);
}

/* Settings: a row of buttons, each with its text below, then Back.
 * Linux: RetroDS in EmulationStation (ROCKNIX) or in BananaOS's list, where
 * there's one; Map Buttons and Hotkeys; Performance, where RetroDS can set
 * the clock governors (clocks.c); Updates. Android: Folders, Updates
 * (RetroAchievements' sign-in is on Integrations since #90). */
#define SETTINGS_MAX 12 /* (System has 8 rows at most, settings_rows: room to spare, #290) */
static int nRows = 1; /* rows shown (Back is row nRows) */
/* (Hotkeys shares Map Buttons' line: the right half of it, under one text) */
enum { ROW_MAP, ROW_HOTKEYS, ROW_UPDATES, ROW_FOLDERS, ROW_PERF, ROW_STATES, ROW_STATES_DIR, ROW_RESET, ROW_DELCFG, ROW_ROTATION, ROW_LANGUAGE, ROW_BUG, ROW_SETUP };
static bool setupAsked; /* System's Setup chosen: the setup opens over the game list (#81) */
static int rowKind[SETTINGS_MAX];

/* System's top row: the interface's language, stepped on each press (the setting is the one in config.c's table) */
static const Setting* lang_setting(void) { return config_setting("language"); }
static const char* lang_label(const Config* cfg) {
	static char label[200];
	char value[120];
	config_setting_text(cfg, lang_setting(), value, sizeof(value));
	snprintf(label, sizeof(label), "%s: %s", tr("Language"), value);
	return label;
}

#ifdef __ANDROID__
/* the row showing kind (0 if none) */
static int row_of(int kind) {
	for (int i = 0; i < nRows; ++i) {
		if (rowKind[i] == kind) return i;
	}
	return 0;
}
#endif

static void settings_rows(const Config* cfg) {
#ifdef __ANDROID__
	(void) cfg;
	static const int android[] = { ROW_FOLDERS }; /* (RetroAchievements: Settings > Integrations, #90) */
	nRows = 0;
	rowKind[nRows++] = ROW_LANGUAGE;
	rowKind[nRows++] = ROW_UPDATES;
	/* (RetroDS in ES-DE: Settings > Integrations) */
	for (size_t i = 0; i < sizeof(android) / sizeof(android[0]); ++i) {
		rowKind[nRows++] = android[i];
		/* one display (a phone, a Surface Duo): hold the window portrait or landscape (issue #60) */
		if (android[i] == ROW_FOLDERS && android_one_display()) rowKind[nRows++] = ROW_ROTATION;
	}
	rowKind[nRows++] = ROW_SETUP; /* (the first start's setup again, #81) */
	rowKind[nRows++] = ROW_BUG; /* (Submit a bug report: near the bottom, above Reset | Delete) */
	rowKind[nRows++] = ROW_RESET;
	rowKind[nRows++] = ROW_DELCFG;
#else
	nRows = 0;
	rowKind[nRows++] = ROW_LANGUAGE;
#ifdef RETRODS_UPDATES
	rowKind[nRows++] = ROW_UPDATES;
#endif
	rowKind[nRows++] = ROW_STATES; /* (save states shared with RetroArch: issue #39) */
	rowKind[nRows++] = ROW_STATES_DIR;
	rowKind[nRows++] = ROW_SETUP; /* (the first start's setup again, #81) */
	rowKind[nRows++] = ROW_BUG;
	rowKind[nRows++] = ROW_RESET;
	rowKind[nRows++] = ROW_DELCFG;
#endif
}

typedef struct {
	SDL_Rect panel, row[SETTINGS_MAX], back;
	int textY[SETTINGS_MAX];
	float px;
} SettingsGeom;

static SDL_Rect set_panel(int scr);
static SDL_Rect set_row(int scr, int n, int i);
static SDL_Rect set_row_gap(int scr, int n, int i, int gapAt);
static SDL_Rect set_row_gaps(int scr, int n, int i, int gaps);

/* Back is at the bottom left of every Settings page (#107, the owner's pick
 * of three places, Dec 12, 2026): under a two-pane page's groups, and on the
 * other pages a key this size, the page's note to its right. */
#define BACK_W 40
#define BACK_H 14

/* The L1 and R1 keys at either end of a row of tabs (#107), as the pause
 * menu's tab bar has them: the art is 25:16, 9/10 of the tabs' height wide.
 * shoulder_w: the room one takes beside the tabs, its gap too. */
static int shoulder_w(int scr, int tabH) {
	return tabH * 9 / 10 + (int) ui_px(scr) * 3;
}
static void draw_shoulder(int scr, int which, int cx, int cy, int tabH) {
	load_brand();
	static const int ids[] = { BRAND_BTN_L1, BRAND_BTN_R1, BRAND_BTN_L2, BRAND_BTN_R2 };
	int id = ids[which], gw = tabH * 9 / 10, gh = gw * 16 / 25;
	if (!brandH[id]) return;
	SDL_Rect a = { cx - gw / 2, cy - gh / 2, gw, gh };
	ui_image(scr, brandTex[id], brandW[id], brandH[id], "stretch", &a);
}
/* (left of the first tab, right of the last) */
static void draw_shoulders(int scr, bool second, SDL_Rect first, SDL_Rect last) {
	int gw = first.h * 9 / 10, gap = (int) ui_px(scr) * 3;
	draw_shoulder(scr, second ? 2 : 0, first.x - gap - gw + gw / 2, first.y + first.h / 2, first.h);
	draw_shoulder(scr, second ? 3 : 1, last.x + last.w + gap + gw / 2, last.y + last.h / 2, last.h);
}
/* the Updates row's text: this version, and what the row does */
static const char* update_blurb(void) {
	static char blurb[160];
	snprintf(blurb, sizeof(blurb), tr("This is v%s. Look for a new version, and download and install it."), RETRODS_VERSION);
	return blurb;
}

/* ---- Submit a bug report, on Settings > System (the owner, Dec 8, 2026):
 * a report of the app, since no game is running here: the log, the
 * settings, the screens' picture and a note (game.c's game_app_report). The
 * picture is taken with the frame after the row is chosen, then the note is
 * typed: in Android's text box, or (other systems, and a test's script)
 * typed here and ended with Enter; Esc, or the box's Cancel: no report. */
#define TEXT_BUG 3 /* (android_text_dialog's id) */
static int appBug;           /* 0 no; 1 chosen, the picture due; 2 the note being typed here; 3 in Android's box */
static char appBugShot[1500];
static int settingsMsgRow; /* (the row settingsMsg is about: defined with each system's panel below) */
static const char* app_bug_blurb(void) {
	return N_("The log, your settings and a picture of these screens, with a note from you, saved in bug-reports. "
	          "A problem in a game is best reported from that game's menu (System).");
}
/* what the row's text says while the note is typed here */
static const char* app_bug_typing(void) {
	static char line[420];
	snprintf(line, sizeof(line), "%s %s_", tr("Type what went wrong, then Enter (Esc: no report):"), ui_text_typed());
	return line;
}
/* once the screens are drawn, before they're shown */
static void app_bug_frame(const Config* cfg) {
	if (appBug != 1) return;
	game_app_report_shot(cfg, appBugShot, sizeof(appBugShot));
	if (!ui_screenshot_stacked(appBugShot)) appBugShot[0] = 0;
#ifdef __ANDROID__
	if (!ui_script_text_here() && android_note_dialog(TEXT_BUG, tr("Submit a bug report"), tr("What went wrong? A few words help; you can leave it empty."), tr("Note"))) {
		appBug = 3;
		return;
	}
#endif
	ui_text_entry(true, "");
	appBug = 2;
}
/* each turn: true while the note is being typed (the panel takes nothing else meanwhile) */
static bool app_bug_poll(const Config* cfg) {
	if (appBug < 2) return appBug == 1;
	char note[256] = "";
	int st = 0;
	if (appBug == 3) {
#ifdef __ANDROID__
		st = android_take_text(TEXT_BUG, note, sizeof(note));
#endif
	} else if ((st = ui_text_done()) != 0) {
		snprintf(note, sizeof(note), "%s", ui_text_typed());
		ui_text_entry(false, NULL);
	}
	if (!st) return true;
	appBug = 0;
	if (st > 0) {
		char out[200];
		bool ok = game_app_report(cfg, note, appBugShot, out, sizeof(out));
		snprintf(settingsMsg, sizeof(settingsMsg), "%s", ok ? tr("Bug report saved in bug-reports") : out);
	} else {
		if (appBugShot[0]) remove(appBugShot);
		snprintf(settingsMsg, sizeof(settingsMsg), "%s", tr("No report was made."));
	}
	return false;
}

static void draw_set_heading(int scr, SDL_Rect p, const char* title, int icon);
static void set_notes(int scr, SDL_Rect panel, SDL_Rect back, const char* t1, SDL_Color c1, int f1, const char* t2, SDL_Color c2, int f2);
/* System's layout: Updates, a little room, the rows (Save States | RetroArch's State Folder side by
 * side, then the OS's integration), a little room, Reset | Delete side by side. A row that shares the
 * one before's slot is its second half. */
static bool row_second(int i) {
	return i > 0 && i < nRows && ((rowKind[i] == ROW_STATES_DIR && rowKind[i - 1] == ROW_STATES) || (rowKind[i] == ROW_DELCFG && rowKind[i - 1] == ROW_RESET));
}
static int row_slot(int i) { /* i == nRows: Back's */
	int slot = -1;
	for (int k = 0; k <= i && k < nRows; ++k) slot += row_second(k) ? 0 : 1;
	return i >= nRows ? slot + 1 : slot;
}
static SettingsGeom settings_geom(int scr) {
	SettingsGeom g;
	g.px = ui_px(scr);
	g.panel = set_panel(scr);
	int slots = row_slot(nRows) , gaps = 0;
	/* room before the first row after the top ones (Language, Updates), and before Reset */
	int top = 0;
	while (top < nRows && (rowKind[top] == ROW_LANGUAGE || rowKind[top] == ROW_UPDATES)) ++top;
	for (int i = 0; i < nRows; ++i) {
		if (row_second(i)) continue;
		int sl = row_slot(i);
		if ((i == top && top > 0 && top < nRows) || rowKind[i] == ROW_RESET) gaps |= 1 << sl;
	}
	for (int i = 0; i < nRows; ++i) {
		g.row[i] = set_row_gaps(scr, slots, row_slot(i), gaps), g.textY[i] = 0;
		if ((i + 1 < nRows && row_second(i + 1)) || row_second(i)) {
			int half = (g.row[i].w - g.px * 3) / 2;
			g.row[i].w = half;
			if (row_second(i)) g.row[i].x += half + g.px * 3;
		}
	}
	g.back = set_row_gaps(scr, slots, slots, gaps);
	return g;
}

/* The size for text to fit maxW (never below 45% of cap: past that, a longer text is better cut off than unreadable). */
static int fit_cap(int face, int cap, int maxW, const char* text) {
	int w = ui_font_width(face, cap, text), c = cap;
	if (w > maxW && w > 0) c = (int) ((long long) cap * maxW / w);
	return SDL_max(c, cap * 45 / 100);
}

/* Body text in Barlow, word-wrapped; returns the y below it. */
static int draw_wrapped(int scr, int x, int y, int width, float px, const char* text, SDL_Color c) {
	return ui_font_wrap(scr, TF_BODY, x, y, width, px * 4, text, c);
}

/* ------------------------------------------------- Supported Games
 * The games RetroDS gives a second screen, and what's on it: the lines of
 * the table of game modules (modules.h: a row's helpTitle and help), in the
 * table's order, then the game another app plays. Every other game plays
 * on one screen, its title logo on the other. */
static const struct { const char* title; const char* what; } playedElsewhere[] = {
	/* (the owner, Dec 14, 2026: through RetroDX, from the Xbox games folder; #128) */
	{ "NFL 2K5 (Beta)", N_("Played in RetroDX, a separate app RetroDS installs and sets up the first time you start the game, from your Xbox games folder: the game on the top screen, its play-call page on the bottom screen to tap.") },
};
/* the list's i-th line; false past its end */
static bool supported_game(int i, const char** title, const char** what) {
	const GameModule* mod;
	*title = *what = "";
	for (int k = 0; (mod = module_at(k)); ++k) {
		if (!mod->helpTitle) continue;
		if (i-- == 0) {
			*title = mod->helpTitle, *what = mod->help;
			return true;
		}
	}
	if (i < 0 || i >= (int) (sizeof(playedElsewhere) / sizeof(*playedElsewhere))) return false;
	*title = playedElsewhere[i].title, *what = playedElsewhere[i].what;
	return true;
}
static int supported_games(void) {
	const char *t, *w;
	int n = 0;
	while (supported_game(n, &t, &w)) ++n;
	return n;
}
/* ---- Help (SELECT, or the dock's pill): two tabs, Supported Games (the games
 * with a second screen, and whether the list shows the others too) and
 * General (how RetroDS is used); Back. The owner, Dec 7, 2026. */
static const struct { const char* title; const char* what; } helpTopics[] = {
	{ N_("Playing"), N_("X starts the game you've selected. A opens its page: where you left off, your save states, achievements and clips. Closing a game saves where you are, and starting it again picks up there (Settings > In-Game).") },
#ifdef __ANDROID__
	/* (Android keeps its HOME button: Back stands in, ui.c) */
	{ N_("The menu"), N_("In a game, tap the game screen or press Back: save and load states (with undo), settings for this game or every game, cheats, screenshots and clips.") },
#else
	{ N_("The menu"), N_("In a game, tap the game screen or press Home: save and load states (with undo), settings for this game or every game, cheats, screenshots and clips.") },
#endif
	{ N_("The second screen"), N_("The games on the Supported Games tab show a second screen of their own, drawn from the game; any other game plays on one screen, its logo, or its name, on the other.") },
	{ N_("The game list"), N_("A: a game's page. X: play it straight away. Y: its art (with SteamGridDB on). R2: the buttons at the bottom, list or grid among them, L2 back. START: Settings. SELECT: this help.") },
	{ N_("Your games and saves"), N_("Super Nintendo games go in ROMs/snes, PlayStation discs (.cue and .bin, .chd or .pbp) in ROMs/psx, with the BIOS (scph5501.bin) in RetroDS/bios, Dreamcast discs (.gdi or .chd) in ROMs/dreamcast. Saves are the standard kind: copy them to a cartridge or memory card and back.") },
};
/* (the owner, Dec 27, 2026: Supported Games first, and the one Help opens on) */
enum { HELP_GAMES, HELP_GENERAL };
static int helpTab = HELP_GAMES;
/* Supported Games scrolls (the owner, Dec 24, 2026, #133): one size of text however many games there are */
static Scroll helpScroll = { .name = "Supported Games" };
static int helpHeld[2];                         /* the D-pad's Up and Down held, in turns */
/* a tab shown, from its top */
static void help_show(int tab) {
	helpTab = tab;
	scroll_set(&helpScroll, 0);
}
static SDL_Rect help_tab(int scr, int i) {
	float px = ui_px(scr);
	SDL_Rect p = set_panel(scr);
	/* (between the L1 and R1 keys, #107) */
	int h = px * 16, x0 = p.x + (int) (px * 6) + shoulder_w(scr, h), x1 = p.x + p.w - (int) (px * 6) - shoulder_w(scr, h);
	int gap = px * 3, w = (x1 - x0 - gap) / 2;
	return (SDL_Rect) { x0 + i * (w + gap), p.y + (int) (px * 6), w, h };
}

/* the buttons along the bottom: [1] Back, at the left as on every page (#107), then [0] the list's
 * switch (Supported Games' tab) */
static SDL_Rect help_button(int scr, int i) {
	float px = ui_px(scr);
	SDL_Rect p = set_panel(scr);
	int gap = px * 3, h = px * 16, y = p.y + p.h - (int) (px * 6) - h, x = p.x + (int) (px * 6), w = p.w - (int) (px * 12);
	int w0 = (w - gap) * 62 / 100;
	return i == 0 ? (SDL_Rect) { x + w - w0, y, w0, h } : (SDL_Rect) { x, y, w - w0 - gap, h };
}

/* where the shown tab's text goes, between the tabs and the buttons */
static SDL_Rect help_area(int scr) {
	float px = ui_px(scr);
	SDL_Rect p = set_panel(scr), t = help_tab(scr, 0);
	int y = t.y + t.h + (int) (px * 5);
	return (SDL_Rect) { p.x + (int) (px * 10), y, p.w - (int) (px * 20), help_button(scr, 0).y - (int) (px * 4) - y };
}

/* the supported games in area, scrolled, a bar at the panel's right edge as Settings' pages have */
static void draw_help_games(int scr, SDL_Rect panel, SDL_Rect area) {
	int px = (int) ui_px(scr), all = -px * 7;
	const char *title, *what;
	for (int i = 0; supported_game(i, &title, &what); ++i) all += px * 17 + ui_font_wrap_height(TF_BODY, area.w, px * 4, tr(what));
	scroll_bounds(&helpScroll, scr, (float) all, (float) area.h, 0);
	int y = area.y - scroll_at(&helpScroll);
	SDL_Rect clip = { screens[scr].rect.x + area.x, screens[scr].rect.y + area.y, area.w, area.h };
	ui_clip(scr, &clip);
	for (int i = 0; supported_game(i, &title, &what); ++i) {
		if (i) y += px * 7;
		int h = px * 10 + ui_font_wrap_height(TF_BODY, area.w, px * 4, tr(what));
		if (y + h > area.y && y < area.y + area.h) {
			ui_font_text(scr, TF_BOLD, area.x, y + px * 4, fit_cap(TF_BOLD, px * 6, area.w, title), title, C_TEXT, -1);
			draw_wrapped(scr, area.x, y + px * 10, area.w, px, tr(what), C_DIM);
		}
		y += h;
	}
	ui_clip(scr, NULL);
	if (all <= area.h) return;
	SDL_Rect track = { panel.x + panel.w - px * 4, area.y, px * 2, area.h };
	ui_fill_round(scr, track, (SDL_Color) { 60, 56, 84, 255 }, px);
	ui_fill_round(scr, scroll_thumb(&helpScroll, track, px * 6), ui_value_color(false), px);
}

/* "Also list single-screen games" / "List only second-screen games": the
 * games list's games without a second screen too, or not (show_all) */
static const char* help_switch_label(const Config* cfg) {
	return cfg->showAll ? N_("List only second-screen games") : N_("Also list single-screen games");
}

/* General: its five entries set smaller, a little at a time, until they fit above the buttons
 * (translated they're longer); at the smallest that's read, closer together instead, and only
 * then smaller still */
static void draw_help_general(int scr, SDL_Rect p) {
	float px = ui_px(scr);
	int x = p.x + px * 10, w = p.w - px * 20, y = help_tab(scr, 0).y + help_tab(scr, 0).h + px * 8;
	size_t n = sizeof(helpTopics) / sizeof(*helpTopics);
	int room = help_button(scr, 0).y - (int) (px * 4) - y;
	float s = px, gap = 7;
	for (;;) {
		int h = 0;
		for (size_t i = 0; i < n; ++i) h += (int) (s * 9) + ui_font_wrap_height(TF_BODY, w, s * 4, tr(helpTopics[i].what)) + (int) (s * gap);
		if (h <= room || s < px * 0.4f) break;
		if (s < px * 0.6f && gap > 3) gap -= 0.5f;
		else s *= 0.97f;
	}
	for (size_t i = 0; i < n; ++i) {
		const char* title = tr(helpTopics[i].title);
		ui_font_text(scr, TF_BOLD, x, y + s * 3, fit_cap(TF_BOLD, s * 6, w, title), title, C_TEXT, -1);
		y = draw_wrapped(scr, x, y + s * 9, w, s, tr(helpTopics[i].what), C_DIM) + s * gap;
	}
}

static void draw_help(const Config* cfg, int scr, int sel) {
	float px = ui_px(scr);
	SDL_Rect p = set_panel(scr);
	ui_dim(scr, 150);
	ui_panel(scr, p, px * 4);
	static const char* const tabName[2] = { [HELP_GAMES] = N_("Supported Games"), [HELP_GENERAL] = N_("General") };
	/* (both names at one size, the longer one's when it must be set smaller: the Thor's narrower screen) */
	int tabCap = px * 5;
	for (int t = 0; t < 2; ++t) tabCap = SDL_min(tabCap, fit_cap(TF_BOLD, px * 5, help_tab(scr, t).w - (int) (px * 6), tr(tabName[t])));
	for (int t = 0; t < 2; ++t) {
		SDL_Rect r = help_tab(scr, t);
		ui_key(scr, r, px * 3, t == helpTab ? KEY_SEL : KEY_PLAIN);
		ui_label(scr, r.x + r.w / 2, r.y + r.h / 2, tabCap, tabName[t], t == helpTab ? ui_ink_on(ui_key_mid(KEY_SEL)) : C_TEXT);
	}
	draw_shoulders(scr, false, help_tab(scr, 0), help_tab(scr, 1));
	if (helpTab == HELP_GAMES) draw_help_games(scr, p, help_area(scr));
	else draw_help_general(scr, p);
	for (int i = helpTab == HELP_GAMES ? 0 : 1; i < 2; ++i) {
		SDL_Rect b = help_button(scr, i);
		ui_key(scr, b, px * 3, sel == i ? KEY_SEL : KEY_PLAIN);
		label_fit(scr, b.x + b.w / 2, b.y + b.h / 2, px * 5, b.w - px * 4, b.h, i ? tr("Back") : tr(help_switch_label(cfg)));
	}
	/* (General: where to report a problem, beside Back as the settings pages' notes; the owner, Dec 7, 2026) */
	if (helpTab == HELP_GENERAL) set_notes(scr, p, help_button(scr, 1), tr(N_("Found a problem? Submit a bug report (Settings > System, or a game's menu) saves one to send: github.com/iosue-iulianus/retro-ds/issues")), C_DIM, TF_BODY, NULL, C_DIM, TF_BODY);
}

/* The panel, its buttons (labels[i] on row i; sel == nRows is Back). */
static void draw_settings_frame(int scr, const SettingsGeom* g, int sel, const char* const* labels) {
	float px = g->px;
	ui_dim(scr, 150); /* (enough of the list behind showing for the glass) */
	ui_panel(scr, g->panel, px * 4);
	draw_set_heading(scr, g->panel, "System", GAME_ICON_SYSTEM);
	/* the rows as text, a faint line between one band of them and the next
	 * (two rows can share a band), the selected one a key; Back a key */
	for (int i = 0; i + 1 < nRows; ++i) {
		if (row_slot(i + 1) == row_slot(i)) continue;
		bool near = false;
		for (int k = 0; k < nRows; ++k)
			if (k == sel && (row_slot(k) == row_slot(i) || row_slot(k) == row_slot(i + 1))) near = true;
		if (near) continue;
		SDL_Rect a = g->row[i], z = g->row[i + 1];
		ui_group_line(scr, g->row[0].x + (int) (px * 6), (a.y + a.h + z.y) / 2, g->row[0].w - (int) (px * 12));
	}
	for (int i = 0; i <= nRows; ++i) {
		SDL_Rect b = i < nRows ? g->row[i] : g->back;
		if (i == nRows || i == sel) ui_key(scr, b, px * 3, i == sel ? KEY_SEL : KEY_PLAIN);
		if (i == nRows) {
			ui_label(scr, b.x + b.w / 2, b.y + b.h / 2, px * 5, "Back", C_TEXT);
			continue;
		}
		/* (a half-width row's longer label is set a little smaller to fit) */
		int cap = (int) (px * 5), room = b.w - (int) (px * 16), lw = ui_font_width(TF_BOLD, cap, labels[i]);
		if (lw > room && cap * room / lw < cap * 75 / 100) {
			/* much too long even smaller (a German label): two lines, at a size that fits the button */
			int c2 = cap * 85 / 100, h2 = ui_font_wrap_height(TF_BOLD, room, c2, labels[i]);
			while (h2 > b.h - (int) px * 3 && c2 > cap / 2) c2 = c2 * 9 / 10, h2 = ui_font_wrap_height(TF_BOLD, room, c2, labels[i]);
			ui_font_wrap(scr, TF_BOLD, b.x + px * 6, b.y + b.h / 2 - h2 / 2 + (int) px * 2, room, c2, labels[i], C_TEXT);
		} else {
			if (lw > room) cap = cap * room / lw;
			ui_font_text(scr, TF_BOLD, b.x + px * 6, b.y + b.h / 2, cap, labels[i], C_TEXT, -1);
		}
		ui_font_text(scr, TF_BOLD, b.x + b.w - px * 6, b.y + b.h / 2, px * 6, "\u203A", i == sel ? C_TEXT : C_DIM, 1);
	}
}

/* a page's helper text: beside Back (to its right, wrapped), the block centred on Back's height;
 * a second part (bold) goes under the first */
static void set_notes(int scr, SDL_Rect panel, SDL_Rect back, const char* t1, SDL_Color c1, int f1, const char* t2, SDL_Color c2, int f2) {
	int px = (int) ui_px(scr), cap = px * 4;
	int x = back.x + back.w + px * 4, w = panel.x + panel.w - px * 8 - x;
	int gap = t1 && t2 ? px * 3 : 0;
	/* (the block is centred on Back's height and may use the room down to the panel's edge: a longer text,
	 * as in German, is set smaller until it fits, then wrapped) */
	int room = 2 * (panel.y + panel.h - px * 4 - (back.y + back.h / 2));
	int h1 = 0, h2 = 0;
	for (int c = cap; ; c = c * 9 / 10) {
		cap = c;
		h1 = t1 ? ui_font_wrap_height(f1, w, cap, t1) : 0;
		h2 = t2 ? ui_font_wrap_height(f2, w, cap, t2) : 0;
		if (h1 + gap + h2 <= room || c * 100 < px * 4 * 55) break;
	}
	int y = back.y + back.h / 2 - (h1 + gap + h2) / 2;
	if (t1) y = ui_font_wrap(scr, f1, x, y, w, cap, t1, c1) + gap;
	if (t2) ui_font_wrap(scr, f2, x, y, w, cap, t2, c2);
}

static void draw_system_note(int scr, const SettingsGeom* g, const char* text, SDL_Color c) {
	if (nRows < 1 || !text) return;
	set_notes(scr, g->panel, g->back, text, c, TF_BODY, NULL, c, TF_BODY);
}

/* ---- Settings: a page of categories, each a page of rows (docs/MENUS.md).
 * The rows come from config.c's settings table; a change is kept in
 * states/prefs.cfg, for all games (a game's own file is for the pause menu).
 * System is the older panel: RetroDS in EmulationStation / BananaOS's list,
 * Map Buttons, Hotkeys, Updates, and on Android Folders.
 * Integrations: other apps and services (the owner, Dec 10, 2026, issue #53):
 * RetroAchievements, SteamGridDB, Cocoon FE, ES-DE (#90). */
enum { SP_HOME = -1, SP_LOOK = 1, SP_INTEGRATIONS = 5, SP_SYSTEM = 6, SP_COUNT = 7 };
/* the home's tiles: the categories, System, then Back (across the last row
 * when it's alone in it) */
#define SET_TILES (SP_SYSTEM + 2)
#define SET_BACK (SET_TILES - 1)

/* A two-pane page's group (#53's layout, shared since #93): its name in the
 * left pane, its rows (settings, or actions "@...") in the right, then how to
 * use it (steps: lines; "@folder" is Cocoon's folder; a line starting with a
 * digit is a step) or, without steps, the selected row's note. */
#define PANE_KEYS 12
enum { PICS_NONE, PICS_PAUSE, PICS_RA };
typedef struct {
	const char* name;
	const char* keys[PANE_KEYS];
	const char* const* steps;
	int nSteps;
	int pics; /* a picture under the rows of what they change, its two layouts: PICS_PAUSE the pause
	           * menu's (Menus, #93), PICS_RA the achievements page's (Achievements, #105) */
} PaneGroup;
#define NSTEPS(a) ((int) (sizeof(a) / sizeof((a)[0])))

/* Integrations (the owner, Dec 10, 2026, issue #53): one group per app or
 * service, in the owner's order (Dec 11, 2026, #90): RetroAchievements'
 * sign-in, SteamGridDB's switch and key (its art's look stays in Look and
 * Feel), then the frontends */
static const char* const cocoonSteps[] = {
	N_("Saves two files to import in Cocoon FE, in this folder:"),
	"@folder",
	N_("Then, in Cocoon FE:"),
	N_("1. Settings > Library & Data > Platforms > Custom players: import a platform file, snes.yaml, then psx.yaml."),
	N_("2. For a whole platform: Settings > Library & Data > Platforms, choose the platform, then Default Player: RetroDS."),
	N_("3. For one game: edit the game, then Player: RetroDS."),
};
static const char* const esdeSteps[] = {
	N_("Puts RetroDS first among ES-DE's emulators for Super Nintendo and PlayStation games. ES-DE's other emulators stay."),
	N_("In ES-DE:"),
	N_("1. Quit ES-DE and open it again."),
	N_("2. For one game: edit the game's metadata, then Alternative emulator."),
};
/* RetroDX (the owner, Dec 14, 2026, #128): what RetroDS sets up for it, at hand, and a way to its own
 * settings; its rows are retrodx.c's (retrodx_row_*) */
static const char* const rdxSteps[] = {
	N_("RetroDX is a separate app that plays NFL 2K5 (Beta). RetroDS sets these for it, and RetroDX uses them from its next game start. The rest is in RetroDX's own settings."),
	N_("Resolution, Graphics driver and Show FPS: Left and Right to choose; it's sent to RetroDX a moment later."),
};
#define RDX_GROUP 5 /* (integrations[]'s RetroDX) */
static void vmusync_open(const Config* cfg, const char* first); /* (VMU Manager, #175: below) */
/* the VMU Pro (#175): the Dreamcast games' VMU cards, synced with 8BitMods'
 * VMU Pro over Wi-Fi through RetroDS Sync, an app on it (vmusync_page.c) */
static const char* const vmuSteps[] = {
	N_("Your Dreamcast games' VMU cards on this device and on an 8BitMods VMU Pro, side by side: copy saves between them, sync each game's card, and put a backup back."),
	N_("On the VMU Pro: open RetroDS Sync, on the same Wi-Fi as this device. RetroDS finds it, or uses the address typed here."),
};
static const PaneGroup integrations[] = {
	{ "RetroAchievements", { "@ra", "@ra_look" } }, /* (its look is Look and Feel's: a row that goes there, #84) */
	{ "SteamGridDB", { "steamgriddb", "@sgdb_key" } },
	{ "LaunchBox", { "launchbox" } },
	{ "Cocoon FE", { "@cocoon" }, cocoonSteps, NSTEPS(cocoonSteps) },
	{ "ES-DE", { "@esde" }, esdeSteps, NSTEPS(esdeSteps) },
	{ "RetroDX (Beta)", { "@rdx_app", "@rdx_scale", "@rdx_driver", "@rdx_fps", "@rdx_folder", "@rdx_settings", "@rdx_again" }, rdxSteps, NSTEPS(rdxSteps) },
	{ "VMU Pro", { "@vmu_cards", "@vmupro_addr" }, vmuSteps, NSTEPS(vmuSteps) },
};
/* Look and Feel (App Appearance until #90; #93, the owner's grouping, Dec
 * 11, 2026): its rows in groups. SteamGridDB's art's look is here, its switch
 * and key on Integrations (#90); the game start animation (#95) is in Menus,
 * and RetroAchievements' look in a group of its own (#84). */
static const PaneGroup appearanceGroups[] = {
	{ N_("Theme"), { "theme", "accent" } },
	{ N_("Menus"), { "open_on", "quick_bar_hint", "pause_menu", "name_tags", "game_start_animation", "easter_eggs", "haptics" }, NULL, 0, PICS_PAUSE },
	{ N_("Library Art"), { "steamgriddb_layout", "steamgriddb_tiles", "steamgriddb_save" } },
	{ N_("Library Logos"), { "steamgriddb_logo", "steamgriddb_logo_size", "steamgriddb_bounce", "steamgriddb_brand", "steamgriddb_brand_size" } },
	{ N_("Achievements"), { "ra_banner_style", "ra_banner_position", "ra_unlock_sound_common", "ra_unlock_sound_rare", "ra_page" }, NULL, 0, PICS_RA },
};
#define NGROUPS(a) ((int) (sizeof(a) / sizeof((a)[0])))

typedef struct {
	const char* name;
	const char* sub;
	int icon; /* the pause menu's picture for it (game_page_icon) */
	const char* keys[20];
	const PaneGroup* groups; /* a two-pane page: its groups (keys unused) */
	int nGroups;
} SetPage;
static const SetPage setPages[SP_SYSTEM] = {
	/* (the owner's grouping and order, Dec 7, 2026: playing; RetroDS itself,
	 * its look, the menu hint and the game list's names and art; the two
	 * screens) */
	{ N_("In-Game"), N_("Saving, shader, overlays"), 0, { "save_on_quit", "auto_load", "shader", "lcd_strength", "overlays", "overlay_style", "bezel_logo" } },
	{ N_("Look and Feel"), N_("Theme, menus, art, animation"), 2, { NULL }, appearanceGroups, NGROUPS(appearanceGroups) },
	{ N_("Dual Screens"), N_("Which screen, scale, gap"), 1, { "swap", "scale", "map_scale", "screen_gap_mm", "match_display" } },
	{ N_("Controls"), N_("Stick, buttons, hotkeys"), 3, { "left_stick_dpad", "@map", "button_right", "button_bottom", "button_top", "button_left", "button_l", "button_r", "button_l2", "button_r2", "button_dpad_up", "button_dpad_down", "button_dpad_left", "button_dpad_right", "turbo_rate", "@hotkeys" } },
	{ N_("Speed and Sound"), N_("Clips, rewind, fast forward, sound"), 4, {
#ifdef __ANDROID__
	                                                          "clip_seconds", "clip_fps", /* (first: the owner, Dec 7, 2026) */
#endif
	                                                          "show_fps", "frame_buffer", "run_ahead", "rewind", "rewind_seconds", "fast_forward", "audio_latency", "performance", NULL } },
	{ N_("Integrations"), N_("Achievements, art, frontends"), GAME_ICON_INTEGRATIONS, { NULL }, integrations, NGROUPS(integrations) },
};
/* a two-pane page's groups (n: how many), or NULL for a page of rows */
static const PaneGroup* page_groups(int page, int* n) {
	if (page < 0 || page >= SP_SYSTEM || !setPages[page].groups) return *n = 0, NULL;
	*n = setPages[page].nGroups;
	return setPages[page].groups;
}
static int setPage = SP_HOME; /* SP_HOME, a category, or SP_SYSTEM (the older panel) */
static int setSel;
#define SET_VIS 8 /* most rows shown at once: more scroll */
static Scroll setScroll = { .name = "Settings' rows" };
static int setSeen = -1;   /* the row chosen when last looked at (-1: the page just opened) */
static int setPress = -1;  /* the row a finger came down on, where they scroll: used when it's let go there */
static int setNVis(int n) { return SDL_min(n, SET_VIS); }
/* a page's rows, n of them: their places on the screen are scroll_row's */
static ScrollRows set_rows(int scr, int n) {
	SDL_Rect r = set_row(scr, setNVis(n), 0);
	return (ScrollRows) { scr, r, r.h + (int) ui_px(scr) * 2, n, setNVis(n) };
}
static void set_page_top(void) {
	scroll_set(&setScroll, 0);
	setSeen = setPress = -1;
}
static bool setRescan; /* the games shown changed: list them again */

/* the rows of a page: out[i] its setting, or NULL for a row that opens a screen
 * (ids[i] is "@map" or "@hotkeys") */
static int keys_rows(const char* const* keys, int max, const Setting** out, const char** ids) {
	int n = 0;
	for (int i = 0; i < max && keys[i]; ++i) {
		const char* k = keys[i];
		const Setting* st = k[0] == '@' ? NULL : config_setting(k);
		if (k[0] != '@' && (!st || (!strcmp(st->key, "performance") && !clocks_available()))) continue;
		if (st && !strcmp(st->key, "haptics") && !haptics_available()) continue; /* (a device that can't vibrate: no row, #109) */
		ids[n] = k;
		out[n++] = st;
	}
	return n;
}
static int page_settings(int page, const Setting** out, const char** ids) {
	return keys_rows(setPages[page].keys, 20, out, ids);
}

/* a row that can't be changed now, greyed out and passed over: why (NULL:
 * it can). The overlays' style and logo with the overlays off, the
 * pattern's strength with no shader, SteamGridDB's look with its art off
 * (the owner, Dec 7, 2026; switched on in Integrations since #90). */
static const char* set_row_off(const Config* cfg, const char* key) {
	if ((!strcmp(key, "overlay_style") || !strcmp(key, "bezel_logo")) && cfg->overlays == OVL_OFF) return N_("Overlays are off");
	if (!strcmp(key, "lcd_strength") && cfg->shader == SH_OFF) return N_("The shader is off");
	if (!strcmp(key, "lcd_strength") && !SHADER_IS_PATTERN(cfg->shader)) return N_("Only for Basic scanlines");
	if (!strncmp(key, "steamgriddb_", 12) && !cfg->sgdbOn) return N_("SteamGridDB art is off: switch it on in Settings > Integrations.");
	if (!strcmp(key, "clip_fps") && cfg->clipSeconds == 0) return N_("Video clips are off");
	if (!strcmp(key, "frame_buffer") && cfg->runAhead > 0) return N_("Off while Run-ahead is on: it would add back a frame of delay"); /* (as the pause menu's row, #135) */
#ifndef __ANDROID__
	if (!strcmp(key, "rom_dir_xbox")) return N_("Can't be changed here"); /* (as the other folders here) */
#endif
	return NULL;
}
static const SDL_Color C_OFF = { 100, 100, 120, 255 };

/* "Beta" on a small lit key of the player's Color beside a name, its left edge at x, centred on cy:
 * the Xbox folder (the owner, Dec 13, 2026, #128). Its width. */
static int draw_beta_tag(int scr, int x, int cy, int capPx) {
	int px = (int) ui_px(scr), cap = capPx * 8 / 10;
	const char* t = tr("Beta");
	int h = cap * 2, w = ui_font_width(TF_BOLD, cap, t) + px * 5;
	SDL_Rect r = { x, cy - h / 2, w, h };
	ui_key(scr, r, h / 2, KEY_LIT);
	ui_font_text(scr, TF_BOLD, x + w / 2, cy, cap, t, ui_ink_on(ui_key_mid(KEY_LIT)), 0);
	return w;
}
/* a setting that wears the Beta tag */
static bool setting_beta(const char* key) {
	return key && !strcmp(key, "rom_dir_xbox");
}

/* SteamGridDB's key: entered in a dialog on Android (its answer read by
 * sgdb_key_poll), set in retrods.cfg on the desktop */
#define TEXT_SGDB_KEY 1
/* Typed here (the desktop, and a test's script: ui_text_entry), what for:
 * the key, or RetroAchievements' user name, then its password. Shown as
 * dots, never logged; the typed text cleared once used. */
enum { TYPING_NONE, TYPING_KEY, TYPING_RA_USER, TYPING_RA_PASS, TYPING_VMUPRO };
static int typing;
static char typedUser[128];
#ifdef __ANDROID__
static bool keyDialogPending;
#endif
static char keyMsg[200];

/* what's typed so far, as dots (a secret) or as it is, with the cursor */
static const char* typed_shown(bool secret) {
	static char line[300];
	const char* t = ui_text_typed();
	size_t n = 0;
	if (secret) {
		for (const char* c = t; *c && n + 4 < sizeof(line); ++c)
			if (((unsigned char) *c & 0xC0) != 0x80) n += (size_t) snprintf(line + n, sizeof(line) - n, "\xE2\x80\xA2"); /* (one dot a character) */
	} else {
		n = (size_t) snprintf(line, sizeof(line) - 2, "%s", t);
		if (n > sizeof(line) - 3) n = sizeof(line) - 3;
	}
	snprintf(line + n, sizeof(line) - n, "_");
	return line;
}
static void typing_start(int what) {
	typing = what;
	ui_text_entry(true, "");
}
static void typing_stop(void) {
	typing = TYPING_NONE;
	ui_text_entry(false, NULL); /* (clears what was typed) */
}

static void sgdb_key_action(void) {
	keyMsg[0] = 0;
	if (sgdb_key_from_config()) return;
#ifdef __ANDROID__
	if (!ui_script_text_here()) {
		if (android_text_dialog(TEXT_SGDB_KEY, tr("SteamGridDB API key"),
		                        tr("Your own key, from steamgriddb.com: your profile > Preferences > API. RetroDS keeps it encrypted on this device. Leave it empty to forget it."),
		                        tr("API key"), "", true))
			keyDialogPending = true;
		else
			snprintf(keyMsg, sizeof(keyMsg), "%s", tr("Couldn't open the box for the key."));
		return;
	}
#endif
	typing_start(TYPING_KEY);
}

/* a key entered (empty: forget it) */
static void sgdb_key_entered(const char* k) {
	if (!sgdb_set_key(k)) snprintf(keyMsg, sizeof(keyMsg), "%s", tr("That isn't an API key: it's letters and digits, from steamgriddb.com."));
	else snprintf(keyMsg, sizeof(keyMsg), "%s", k[0] ? tr("Key saved.") : tr("Key forgotten."));
}

static void sgdb_key_poll(void) {
	char k[128];
#ifdef __ANDROID__
	if (keyDialogPending) {
		int st = android_take_text(TEXT_SGDB_KEY, k, sizeof(k));
		if (!st) return;
		keyDialogPending = false;
		if (st > 0) sgdb_key_entered(k);
		memset(k, 0, sizeof(k));
		return;
	}
#endif
	if (typing != TYPING_KEY) return;
	int d = ui_text_done();
	if (!d) return;
	snprintf(k, sizeof(k), "%s", ui_text_typed());
	typing_stop();
	if (d > 0) sgdb_key_entered(k);
	memset(k, 0, sizeof(k));
}

/* The VMU Pro's address (Integrations > VMU Pro, #175): typed in a box on
 * Android (its answer read by vmupro_addr_poll), here elsewhere; empty:
 * found on the Wi-Fi each time. Kept by vmusync_page.c. */
#define TEXT_VMUPRO 5
#ifdef __ANDROID__
static bool vmuDialogPending;
#endif
static char vmuMsg[160];
static void vmupro_addr_entered(const Config* cfg, const char* a) {
	char t[64];
	size_t k = 0;
	for (const char* p = a; *p && k + 1 < sizeof(t); ++p)
		if (*p != ' ') t[k++] = *p;
	t[k] = 0;
	bool ok = true;
	for (const char* p = t; *p; ++p) ok = ok && ((*p >= '0' && *p <= '9') || *p == '.');
	if (!ok) snprintf(vmuMsg, sizeof(vmuMsg), "%s", tr("That isn't an address: four numbers with dots between, as 192.168.0.53."));
	else if (!vmusync_set_address(cfg, t)) snprintf(vmuMsg, sizeof(vmuMsg), "%s", tr("The address couldn't be saved."));
	else snprintf(vmuMsg, sizeof(vmuMsg), "%s", t[0] ? tr("Address saved.") : tr("The VMU Pro will be found on the Wi-Fi."));
}
static void vmupro_addr_action(const Config* cfg) {
	vmuMsg[0] = 0;
	char now[64];
	vmusync_address(cfg, now, sizeof(now));
#ifdef __ANDROID__
	if (!ui_script_text_here()) {
		if (android_text_dialog(TEXT_VMUPRO, tr("VMU Pro address"), tr("Its address on your Wi-Fi, as the VMU Pro's Wi-Fi settings show it. Leave it empty to find it each time."),
		                        tr("Address"), now, false))
			vmuDialogPending = true;
		else
			snprintf(vmuMsg, sizeof(vmuMsg), "%s", tr("Couldn't open the box for the address."));
		return;
	}
#endif
	(void) now;
	typing_start(TYPING_VMUPRO);
}
static void vmupro_addr_poll(const Config* cfg) {
	char a[96];
#ifdef __ANDROID__
	if (vmuDialogPending) {
		int st = android_take_text(TEXT_VMUPRO, a, sizeof(a));
		if (!st) return;
		vmuDialogPending = false;
		if (st > 0) vmupro_addr_entered(cfg, a);
		return;
	}
#endif
	if (typing != TYPING_VMUPRO) return;
	int d = ui_text_done();
	if (!d) return;
	snprintf(a, sizeof(a), "%s", ui_text_typed());
	typing_stop();
	if (d > 0) vmupro_addr_entered(cfg, a);
}
static void vmupro_addr_notes(const char** how, const char** second) {
	static char line[300];
	if (typing == TYPING_VMUPRO) {
		snprintf(line, sizeof(line), "%s %s", tr("Type its address, then Enter (Esc: cancel):"), typed_shown(false));
		*how = line, *second = NULL;
		return;
	}
	*how = N_("Its address on your Wi-Fi, as the VMU Pro's Wi-Fi settings show it. Empty: found on the Wi-Fi each time.");
	*second = vmuMsg[0] ? vmuMsg : NULL;
}

/* RetroAchievements' account (Integrations, #90; System's until then): one
 * row, Sign in or Sign out with the user name; the account asked for in a
 * dialog on Android (android.c, RetroDsActivity, its answer read by
 * ra_dialog_poll), typed here elsewhere (the user name, then the password);
 * ra.c keeps a token, not the password. */
static char raMsg[200];
static bool raMsgOk;
#ifdef __ANDROID__
static bool raDialogPending;
#endif

static int ra_row_state(char* user, size_t n) {
	char err[256];
	return ra_account(user, n, err, sizeof(err));
}

static void ra_action(void) {
	char user[128], err[256];
	int ra = ra_account(user, sizeof(user), err, sizeof(err));
	raMsg[0] = 0, raMsgOk = true;
	if (ra == RA_ACCOUNT_OK) {
		ra_sign_out();
		snprintf(raMsg, sizeof(raMsg), "%s", tr("Signed out of RetroAchievements."));
	} else if (ra == RA_ACCOUNT_NONE || ra == RA_ACCOUNT_FAILED) {
#ifdef __ANDROID__
		if (!ui_script_text_here()) {
			if (android_ra_dialog(user)) raDialogPending = true;
			else snprintf(raMsg, sizeof(raMsg), "%s", tr("Couldn't open the sign-in box.")), raMsgOk = false;
			return;
		}
#endif
		typing_start(TYPING_RA_USER);
	}
}

static void ra_dialog_poll(void) {
	char user[128], pass[256];
#ifdef __ANDROID__
	if (raDialogPending) {
		int st = android_take_ra_credentials(user, sizeof(user), pass, sizeof(pass));
		if (st) raDialogPending = false;
		if (st > 0 && user[0] && pass[0]) ra_sign_in(user, pass);
		else if (st > 0) snprintf(raMsg, sizeof(raMsg), "%s", tr("Enter both your username and your password.")), raMsgOk = false;
		memset(pass, 0, sizeof(pass));
		return;
	}
#endif
	if (typing != TYPING_RA_USER && typing != TYPING_RA_PASS) return;
	int d = ui_text_done();
	if (!d) return;
	if (d < 0) {
		typing_stop();
		memset(typedUser, 0, sizeof(typedUser));
		return;
	}
	if (typing == TYPING_RA_USER) {
		snprintf(typedUser, sizeof(typedUser), "%s", ui_text_typed());
		if (!typedUser[0]) {
			typing_stop();
			return;
		}
		typing_start(TYPING_RA_PASS);
		return;
	}
	snprintf(user, sizeof(user), "%s", typedUser);
	snprintf(pass, sizeof(pass), "%s", ui_text_typed());
	typing_stop();
	memset(typedUser, 0, sizeof(typedUser));
	if (pass[0]) ra_sign_in(user, pass);
	else snprintf(raMsg, sizeof(raMsg), "%s", tr("Enter both your username and your password.")), raMsgOk = false;
	memset(pass, 0, sizeof(pass));
}

/* its notes: the account's state (line), and what went wrong or what the
 * last press did (second), if anything */
static void ra_notes(const char** first, const char** second, char* line, size_t n) {
	char user[128], err[256];
	int ra = ra_account(user, sizeof(user), err, sizeof(err));
	*second = raMsg[0] ? raMsg : NULL;
	if (typing == TYPING_RA_USER || typing == TYPING_RA_PASS) {
		bool pw = typing == TYPING_RA_PASS;
		snprintf(line, n, "%s %s", pw ? tr("Your password, then Enter (Esc: cancel):") : tr("Your retroachievements.org username, then Enter (Esc: cancel):"),
		         typed_shown(pw));
		*first = line, *second = NULL;
		return;
	}
#ifdef __ANDROID__
	if (raDialogPending) {
		snprintf(line, n, "%s", tr("Enter your account in the sign-in box..."));
		*first = line;
		return;
	}
#endif
	if (ra == RA_ACCOUNT_OK) {
		snprintf(line, n, tr("Signed in as %s. Achievements are earned in casual mode."), user);
	} else if (ra == RA_ACCOUNT_BUSY) {
		snprintf(line, n, tr("Signing in as %s..."), user);
	} else if (ra == RA_ACCOUNT_FAILED) {
		size_t k = strlen(err);
		while (k && (err[k - 1] == '.' || err[k - 1] == ' ')) err[--k] = 0; /* the server's own full stop */
		snprintf(line, n, tr("Couldn't sign in as %s%s%s. Sign in to try again."), user, err[0] ? ": " : "", err);
		*first = NULL, *second = line; /* (in gold: something to put right) */
		return;
	} else if (ra == RA_ACCOUNT_OFF) {
		snprintf(line, n, "%s", tr("Switched off in the settings file."));
	} else {
#ifdef __ANDROID__
		snprintf(line, n, "%s", tr("Earn achievements in casual mode with your retroachievements.org account. RetroDS keeps an encrypted sign-in token on this device."));
#else
		snprintf(line, n, "%s", tr("Earn achievements in casual mode with your retroachievements.org account. RetroDS keeps a sign-in token on this computer, readable only by you."));
#endif
	}
	*first = line;
}

/* the game list's other screen as it was, under a screen of its own */
static void preview_again(int scr) {
	if (previewCfg) draw_preview(previewCfg, scr, previewSel);
}

/* ---- Two-pane pages (#53's layout; Look and Feel too since #93): the
 * groups on the left, the chosen one's rows on the right, then its steps or
 * the selected row's note. Integrations: other apps and services RetroDS
 * works with, a group each. */
static char integMsg[300]; /* what the last action did */
static bool integOk;
static char cocoonFolder[600] = "RetroDS/cocoon";
static char esdeMsgBuf[300];

/* (into the data folder as used: cfg->dataDir is only the data_dir setting, empty unless
 * the player set one, so on Android the files went for /cocoon and weren't written) */
static void cocoon_action(const Config* cfg) {
	integOk = cocoon_export(cfg->assetDir, cocoonFolder, sizeof(cocoonFolder), integMsg, sizeof(integMsg));
	if (integOk) snprintf(integMsg, sizeof(integMsg), "%s", tr("Exported snes.yaml and psx.yaml."));
}

static void esde_action(void) {
	integOk = esde_integration_set(!esde_integration_on(), esdeMsgBuf, sizeof(esdeMsgBuf));
	snprintf(integMsg, sizeof(integMsg), "%s", esdeMsgBuf);
}

/* a row that opens another two-pane page at one of its rows: done at the
 * next frame's input (pane_input), not in the middle of this one's */
static const char* paneJump;
static void page_action(Config* cfg, const char* id) {
	if (!strcmp(id, "@ra_look")) paneJump = "ra_banner_style";
	else if (!strcmp(id, "@map")) mapper_run(cfg);
	else if (!strcmp(id, "@hotkeys")) hotkeys_run(cfg);
	else if (!strcmp(id, "@sgdb_key")) sgdb_key_action();
	else if (!strcmp(id, "@ra")) ra_action();
	else if (!strcmp(id, "@cocoon")) cocoon_action(cfg);
	else if (!strcmp(id, "@esde") && esde_present()) esde_action();
	else if (!strcmp(id, "@vmu_cards")) vmusync_open(cfg, NULL);
	else if (!strcmp(id, "@vmupro_addr")) vmupro_addr_action(cfg);
	else if (retrodx_row(id)) retrodx_row_use(cfg, id, 1);
}

static const Config* suCfg; /* (the setup's settings, for its rows' values: #81) */
static const char* setup_action_label(const char* id);
static const char* setup_action_value(const char* id);
static const char* setup_action_off(const char* id);
#ifdef __ANDROID__
static const char* folders_label(const char* id);
static const char* folders_value(const Config* cfg, const char* id);
#endif
/* a row that opens a screen or does something: its name */
static const char* action_label(const char* id) {
	if (setup_action_label(id)) return setup_action_label(id);
#ifdef __ANDROID__
	if (folders_label(id)) return folders_label(id); /* (Settings > System > Folders' rows) */
#endif
	if (retrodx_row(id)) return retrodx_row_label(id);
	if (!strcmp(id, "@map")) return N_("Map buttons");
	if (!strcmp(id, "@hotkeys")) return N_("Hotkeys");
	if (!strcmp(id, "@cocoon")) return N_("Export player files");
	if (!strcmp(id, "@esde")) return N_("RetroDS in ES-DE");
	if (!strcmp(id, "@vmu_cards")) return N_("VMU Manager");
	if (!strcmp(id, "@vmupro_addr")) return N_("VMU Pro address");
	if (!strcmp(id, "@ra_look")) return N_("Banner style");
	if (!strcmp(id, "@ra")) {
		char user[128];
		int ra = ra_row_state(user, sizeof(user));
		return ra == RA_ACCOUNT_OK ? N_("Sign out") : ra == RA_ACCOUNT_BUSY ? N_("Signing in...") : ra == RA_ACCOUNT_OFF ? N_("Account") : N_("Sign in");
	}
	return id;
}
/* its value, if it shows one */
static const char* action_value(const char* id) {
	if (setup_action_value(id)) return setup_action_value(id);
#ifdef __ANDROID__
	if (suCfg && folders_value(suCfg, id)) return folders_value(suCfg, id);
#endif
	if (!strcmp(id, "@esde")) return !esde_present() ? N_("Not installed") : esde_integration_on() ? N_("On") : N_("Off");
	if (retrodx_row(id)) return crcCfg ? retrodx_row_value(crcCfg, id) : NULL; /* (already in the player's language) */
	if (!strcmp(id, "@ra_look")) return N_("Look and Feel");
	if (!strcmp(id, "@vmupro_addr") && crcCfg) {
		/* (an address is no word to translate) */
		static char addr[64];
		vmusync_address(crcCfg, addr, sizeof(addr));
		return addr[0] ? addr : N_("Found on Wi-Fi");
	}
	if (!strcmp(id, "@ra")) {
		/* (signed in: the user name, as the account's own words, not translated) */
		static char user[128];
		int ra = ra_row_state(user, sizeof(user));
		return ra == RA_ACCOUNT_OK ? user : ra == RA_ACCOUNT_OFF ? N_("Off") : NULL;
	}
	return NULL;
}
/* why it can't be used now (greyed out), or NULL */
static const char* action_off(const char* id) {
	if (setup_action_off(id)) return setup_action_off(id);
	if (!strcmp(id, "@esde") && !esde_present()) return N_("ES-DE isn't installed");
	if (retrodx_row(id)) return crcCfg ? retrodx_row_off(crcCfg, id) : NULL;
	if (!strcmp(id, "@ra")) {
		char user[128];
		if (ra_row_state(user, sizeof(user)) == RA_ACCOUNT_OFF) return N_("Switched off");
	}
	return NULL;
}

static int paneSel;   /* the group chosen (its count: Back) */
static int paneFocus; /* 0 the groups, 1 the chosen one's rows */
static int paneRow;   /* the row chosen */
static Scroll paneScroll = { .name = "a group's rows" };
static int paneSeen = -1, panePress = -1; /* (as setSeen and setPress) */
static void pane_top(void) {
	scroll_set(&paneScroll, 0);
	paneSeen = panePress = -1;
}

static int pane_rows(const PaneGroup* g, const Setting** out, const char** ids) {
	return keys_rows(g->keys, PANE_KEYS, out, ids);
}
static bool pane_row_off(const Config* cfg, const Setting* st, const char* id) {
	return st && set_row_off(cfg, id);
}
/* the first row that can be changed (greyed-out ones passed over), or -1:
 * none can */
static int pane_usable(const Config* cfg, const PaneGroup* g) {
	const Setting* rows[PANE_KEYS];
	const char* ids[PANE_KEYS];
	int n = pane_rows(g, rows, ids);
	for (int k = 0; k < n; ++k)
		if (!pane_row_off(cfg, rows[k], ids[k])) return k;
	return -1;
}
static int pane_first(const Config* cfg, const PaneGroup* g) {
	return SDL_max(0, pane_usable(cfg, g));
}
/* a page opened: its first group, the groups' list chosen (as the pause menu
 * opens on its first page) */
static void pane_open(void) {
	paneSel = 0, paneFocus = 0, paneRow = 0, integMsg[0] = 0, raMsg[0] = 0, keyMsg[0] = 0;
	pane_top();
}
/* a page opened at one of its rows (id), the rows chosen */
static void pane_open_at(int page, const char* id) {
	pane_open();
	int ng;
	const PaneGroup* gs = page_groups(page, &ng);
	for (int i = 0; i < ng; ++i)
		for (int k = 0; k < PANE_KEYS && gs[i].keys[k]; ++k)
			if (!strcmp(gs[i].keys[k], id)) {
				const Setting* rows[PANE_KEYS];
				const char* ids[PANE_KEYS];
				int n = pane_rows(&gs[i], rows, ids);
				for (int r = 0; r < n; ++r)
					if (!strcmp(ids[r], id)) paneSel = i, paneFocus = 1, paneRow = r;
			}
}
/* the panel, as the older Settings has it */
static SDL_Rect set_panel(int scr) {
	SDL_Rect r = screens[scr].rect;
	int m = (int) ui_px(scr) * 2; /* (near the edges: the list's tiles and dock don't show round it) */
	return (SDL_Rect) { m, m, r.w - m * 2, r.h - m * 2 };
}

/* home: 2 x 4 tiles, the categories, then Back at the left of the last row (as on every page, #107)
 * and System beside it. tile_slot: a tile's place in the grid, by rows; slot_tile: the tile there. */
static int tile_slot(int i) {
	return i == SET_BACK ? SP_SYSTEM : i == SP_SYSTEM ? SET_BACK : i;
}
static int slot_tile(int slot) {
	return tile_slot(slot); /* (the two change places) */
}
static SDL_Rect set_tile(int scr, int i) {
	int px = (int) ui_px(scr);
	SDL_Rect p = set_panel(scr);
	int top = p.y + page_head_h(scr), gap = px * 4, rows = 4;
	int w = (p.w - px * 12 - gap) / 2, h = (p.y + p.h - px * 6 - top - gap * (rows - 1)) / rows;
	if (i == SET_BACK && SET_TILES % 2) return (SDL_Rect) { p.x + px * 6, top + (i / 2) * (h + gap), w * 2 + gap, h }; /* (alone in its row: across it) */
	i = tile_slot(i);
	return (SDL_Rect) { p.x + px * 6 + (i % 2) * (w + gap), top + (i / 2) * (h + gap), w, h };
}

/* a page: n rows, then Back, at the left of the strip under the rows (the note
 * to its right). gapAt: a row with a little more room above it (System: before
 * Reset settings), or -1 */
static SDL_Rect set_row_gaps(int scr, int n, int i, int gaps) {
	int px = (int) ui_px(scr);
	SDL_Rect p = set_panel(scr);
	int top = p.y + page_head_h(scr), gap = px * 2, extra = px * 6;
	int nGaps = __builtin_popcount(gaps & ((1 << n) - 1)); /* (a bit per slot with room before it) */
	int backW = px * BACK_W, backH = px * BACK_H, strip = px * 28;
	int avail = p.y + p.h - px * 5 - strip - top - extra * nGaps;
	int h = SDL_min(px * 18, avail / SDL_max(1, n) - gap);
	if (i == n) return (SDL_Rect) { p.x + px * 6, p.y + p.h - px * 5 - backH, backW, backH };
	int before = __builtin_popcount(gaps & ((2 << i) - 1) & ((1 << n) - 1));
	return (SDL_Rect) { p.x + px * 6, top + i * (h + gap) + before * extra, p.w - px * 12, h };
}
static SDL_Rect set_row_gap(int scr, int n, int i, int gapAt) {
	return set_row_gaps(scr, n, i, gapAt > 0 && gapAt < n ? 1 << gapAt : 0);
}
static SDL_Rect set_row(int scr, int n, int i) {
	return set_row_gap(scr, n, i, -1);
}

/* the heading of every Settings page: large, filling the strip above the rows */
static void draw_set_heading(int scr, SDL_Rect p, const char* title, int icon) {
	page_heading(scr, p, title, icon); /* (page.c's: left out when the other screen's header names the page) */
}

static void draw_set_home(int scr, int sel) {
	int px = (int) ui_px(scr);
	SDL_Rect p = set_panel(scr);
	ui_dim(scr, 150); /* (enough of the list behind showing for the glass) */
	ui_panel(scr, p, px * 4);
	draw_set_heading(scr, p, "RetroDS Settings", -1);
	for (int i = 0; i < SET_TILES; ++i) {
		SDL_Rect t = set_tile(scr, i);
		ui_key(scr, t, px * 3, i == sel ? KEY_SEL : KEY_PLAIN);
		const char* name = i < SP_SYSTEM ? setPages[i].name : i == SP_SYSTEM ? "System" : "Back";
		const char* sub = i < SP_SYSTEM ? setPages[i].sub : i == SP_SYSTEM ? N_("Language, updates, save states"): NULL;
#ifdef __ANDROID__
		if (i == SP_SYSTEM) sub = N_("Language, folders, updates");
#endif
		/* the pause menu's picture (not on Back), then the text, all left-aligned in the button */
		int iw = t.h * 6 / 10, gap = px * 3, x0 = t.x + px * 5, tx = x0 + iw + gap;
		if (i <= SP_SYSTEM) {
			SDL_Rect ib = { x0, t.y, iw, t.h };
			game_page_icon(scr, i == SP_SYSTEM ? GAME_ICON_SYSTEM : setPages[i].icon, ib, i == sel || !ui_theme_light() ? C_TEXT : ui_key_ink(), ui_key_mid(i == sel ? KEY_SEL : KEY_PLAIN));
		}
		if (i == SET_BACK) { /* (Back: in the middle) */
			ui_font_text(scr, TF_BOLD, t.x + t.w / 2, t.y + t.h / 2, px * 6, name, C_TEXT, 0);
			continue;
		}
		int tw = t.x + t.w - px * 5 - tx; /* (the room for the text; a longer one is set smaller) */
		ui_font_text(scr, TF_BOLD, tx, t.y + t.h / 2 - (sub ? px * 4 : 0), fit_cap(TF_BOLD, px * 6, tw, name), name, C_TEXT, -1);
		if (sub) ui_font_text(scr, TF_BODY, tx, t.y + t.h / 2 + px * 7, fit_cap(TF_BODY, px * 4, tw, sub), sub, C_DIM, -1);
	}
}

/* the two panes: the groups with Back under them, as wide as their longest
 * name (a quarter to two fifths of the panel: the Thor's narrower screen leaves
 * the rows room), the chosen one's rows to their right */
static SDL_Rect pane_list(int scr) {
	int px = (int) ui_px(scr);
	SDL_Rect p = set_panel(scr);
	int top = p.y + page_head_h(scr), ng, w = 0, room = p.w - px * 12;
	const PaneGroup* gs = page_groups(setPage, &ng);
	for (int i = 0; i < ng; ++i) w = SDL_max(w, ui_font_width(TF_BOLD, px * 5, tr(gs[i].name)) + px * 15);
	w = SDL_clamp(w, room * 24 / 100, room * 40 / 100); /* (to 40%: RetroAchievements whole on the Thor, #90) */
	return (SDL_Rect) { p.x + px * 6, top, w, p.y + p.h - px * 6 - top };
}
/* the left pane's keys end this far (layout units) short of the line between
 * the panes (the owner, Dec 11, 2026: they were too close to it) */
#define PANE_GAP 3
static SDL_Rect pane_item(int scr, int i) {
	int px = (int) ui_px(scr);
	SDL_Rect l = pane_list(scr);
	return (SDL_Rect) { l.x, l.y + i * (px * 16 + px * 2), l.w - PANE_GAP * px, px * 16 };
}
static SDL_Rect pane_back(int scr) {
	int px = (int) ui_px(scr);
	SDL_Rect l = pane_list(scr);
	return (SDL_Rect) { l.x, l.y + l.h - px * BACK_H, l.w - PANE_GAP * px, px * BACK_H };
}
static SDL_Rect pane_card(int scr) {
	int px = (int) ui_px(scr);
	SDL_Rect p = set_panel(scr), l = pane_list(scr);
	int x = l.x + l.w + px * 3;
	return (SDL_Rect) { x, l.y, p.x + p.w - px * 6 - x, l.h };
}
/* the right pane's row slot s (level with the groups) */
static SDL_Rect pane_row(int scr, int s) {
	int px = (int) ui_px(scr);
	SDL_Rect c = pane_card(scr);
	return (SDL_Rect) { c.x, c.y + s * (px * 16 + px * 2), c.w, px * 16 };
}
/* the rows shown at once: more scroll, leaving room for a note under them */
static int pane_nvis(int scr, int n) {
	int px = (int) ui_px(scr);
	return SDL_max(1, SDL_min(n, (pane_card(scr).h - px * 36) / (px * 18)));
}
static ScrollRows pane_rows_at(int scr, int n) {
	return (ScrollRows) { scr, pane_row(scr, 0), (int) ui_px(scr) * 18, n, pane_nvis(scr, n) };
}

static void draw_set_row(const Config* cfg, int scr, SDL_Rect r, const Setting* st, const char* id, bool sel);

/* how to use it, filling area (set smaller until it fits) */
static void draw_pane_steps(int scr, SDL_Rect area, const PaneGroup* in) {
	int px = (int) ui_px(scr), gap = px * 3;
	int cap = px * 5;
	for (;; cap = cap * 9 / 10) {
		int h = 0;
		for (int i = 0; i < in->nSteps; ++i) {
			const char* t = in->steps[i];
			h += (!strcmp(t, "@folder") ? cap * 2 : ui_font_wrap_height(TF_BODY, area.w, cap, t)) + (i && strcmp(t, "@folder") ? gap : 0);
		}
		if (h <= area.h || cap * 100 < px * 5 * 55) break;
	}
	int y = area.y;
	for (int i = 0; i < in->nSteps; ++i) {
		const char* t = in->steps[i];
		bool step = t[0] >= '1' && t[0] <= '9';
		if (i && strcmp(t, "@folder")) y += gap;
		if (!strcmp(t, "@folder")) {
			/* (on a line of its own, set smaller if it's long: a path has no spaces to wrap at) */
			ui_font_text(scr, TF_BOLD, area.x, y + cap, fit_cap(TF_BOLD, cap, area.w, cocoonFolder), cocoonFolder, C_TEXT, -1);
			y += cap * 2;
			continue;
		}
		y = ui_font_wrap(scr, TF_BODY, area.x, y, area.w, cap, t, step ? C_TEXT : C_DIM);
	}
}

/* The Menus group's picture of the pause menu (the owner, Dec 11, 2026):
 * the layout set (Compact or Gallery), in the theme's light or dark, as large
 * as the pane's foot allows; it changes as the Pause menu row is stepped, and
 * a tap on it sets the other one. The Achievements group's the same, of the
 * achievements page (List or Grid, the Achievements page row; #105). */
static SDL_Texture* menuPicTex[MENU_PIC_COUNT][2];
static int menuPicW, menuPicH;
static bool pause_gallery(const Config* cfg) {
	return !strcmp(cfg->pauseMenu, "gallery");
}
/* its place under nv rows: 4:3, centred in the pane across and in the room
 * between the note (two lines kept) and the pane's foot */
static SDL_Rect pane_pic(int scr, int nv) {
	int px = (int) ui_px(scr);
	SDL_Rect c = pane_card(scr), last = pane_row(scr, nv - 1);
	int top = last.y + last.h + px * 26, bottom = c.y + c.h - px * 4;
	int w = c.w - px * 8, h = w * 3 / 4;
	if (h > bottom - top) h = SDL_max(px * 20, bottom - top), w = h * 4 / 3;
	return (SDL_Rect) { c.x + (c.w - w) / 2, top + (bottom - top - h) / 2, w, h };
}
static bool ra_grid(const Config* cfg) {
	return !strcmp(cfg->raPage, "grid");
}
/* the setting a group's picture shows, and its other value (a tap's) */
static const char* pics_key(int pics) {
	return pics == PICS_RA ? "ra_page" : "pause_menu";
}
static const char* pics_other(const Config* cfg, int pics) {
	return pics == PICS_RA ? (ra_grid(cfg) ? "list" : "grid") : (pause_gallery(cfg) ? "compact" : "gallery");
}
/* the pause menu's picture on the other screen, not under Menus' rows (the owner, Dec 18, 2026, #157):
 * with two screens */
static bool pause_pic_up(const PaneGroup* g) {
	return nScreens > 1 && g->pics == PICS_PAUSE;
}

static void draw_pane_pic(const Config* cfg, int scr, int nv, int pics) {
	bool light = ui_theme_light();
	int id = pics == PICS_RA ? (ra_grid(cfg) ? (light ? MENU_PIC_RA_GRID_LIGHT : MENU_PIC_RA_GRID_DARK) : (light ? MENU_PIC_RA_LIST_LIGHT : MENU_PIC_RA_LIST_DARK))
	         : pause_gallery(cfg) ? (light ? MENU_PIC_GALLERY_LIGHT : MENU_PIC_GALLERY_DARK) : (light ? MENU_PIC_COMPACT_LIGHT : MENU_PIC_COMPACT_DARK);
	if (!menuPicTex[id][0] && !menuPicTex[id][1]) ui_load_png(menuImages[id].png, menuImages[id].size, menuPicTex[id], &menuPicW, &menuPicH);
	SDL_Rect r = pane_pic(scr, nv);
	ui_image(scr, menuPicTex[id], menuPicW, menuPicH, "stretch", &r);
}

/* a row's note: what it does (NULL: none) */
static const char* row_note(const Config* cfg, const Setting* st, const char* id) {
	/* Run-ahead at 2 on the Duo: Yoshi's Island's performance mode (the
	 * owner, Dec 17, 2026: no game is open here to say it in, as its pause
	 * menu's row does; in place of the line about Frame buffer, whose own
	 * row is greyed above and says why). From the Duo's runs: 2 frames take
	 * high, with Video clips on or off (#239). */
	const char* device;
	int mm;
	/* (with Video clips on, Symphony of the Night takes high too, at 1 frame as at 2: the owner's play, Dec 17, 2026) */
	const bool clips = cfg->clipSeconds > 0;
	if (st && !strcmp(st->key, "run_ahead") && cfg->runAhead >= (clips ? 1 : 2) && ui_known_gap(&device, &mm) && !strcmp(device, "Duo")) {
		static int said; /* (once each: for a test's log) */
		if (!(said & (clips ? 2 : 1))) {
			said |= clips ? 2 : 1;
			fprintf(stderr, "settings: Run-ahead's note names %s on the Duo\n", clips ? "Yoshi's Island and Symphony of the Night with clips on (high performance mode)" : "Yoshi's Island (high performance mode)");
		}
		return clips ? N_("Less input delay, more work for the device. With Video clips on, Yoshi's Island and Symphony of the Night need high performance mode on the Duo.")
		             : N_("Less input delay, more work for the device. On the Duo, Yoshi's Island needs high performance mode for 2 frames.");
	}
	if (st && unlock_sound_row(st->key) && nScreens < 2) {
		/* (one screen: no hint pill to say it) */
		static char line[300];
		snprintf(line, sizeof(line), "%s %s", tr(st->note), tr("X plays it."));
		return line;
	}
	if (st) return config_setting_note(cfg, st); /* (Run-ahead's, on a device it's off by default on: #188) */
	if (!strcmp(id, "@map")) return N_("Sets which of this device's buttons does what.");
	if (!strcmp(id, "@hotkeys")) return N_("Sets the shortcuts: the hotkey button held with another.");
	if (!strcmp(id, "@ra_look")) return N_("The notices' style and position, and the achievements page, are in Look and Feel's Achievements.");
	return NULL;
}
/* SteamGridDB's key row's notes: how to get one, and what went wrong, if anything */
static void sgdb_key_notes(const char** how, const char** second, char* problem, size_t n) {
	static char line[400];
	sgdb_problem(problem, n);
	*second = keyMsg[0] ? keyMsg : problem[0] ? tr(problem) : NULL;
	if (typing == TYPING_KEY) {
		snprintf(line, sizeof(line), "%s %s", tr("Type your key, then Enter (Esc: cancel):"), typed_shown(true));
		*how = line, *second = NULL;
		return;
	}
	*how = sgdb_key_from_config() ? N_("Set in the settings file.")
#ifdef __ANDROID__
	     : keyDialogPending ? N_("Enter the key in the box...")
#endif
#ifdef __ANDROID__
	     : N_("Your own key, from steamgriddb.com: your profile > Preferences > API. RetroDS keeps it encrypted on this device.");
#else
	     : N_("Your own key, from steamgriddb.com: your profile > Preferences > API. RetroDS keeps it on this computer, readable only by you.");
#endif
}

static void draw_pane_page(const Config* cfg, int scr, int page) {
	int px = (int) ui_px(scr);
	SDL_Rect p = set_panel(scr);
	int ng;
	const PaneGroup* gs = page_groups(page, &ng);
	ui_dim(scr, 150); /* (enough of the list behind showing for the glass) */
	ui_panel(scr, p, px * 4);
	draw_set_heading(scr, p, setPages[page].name, setPages[page].icon);
	/* the groups: their names; the chosen one a key (lit while its rows have the focus) */
	for (int i = 0; i < ng; ++i) {
		SDL_Rect r = pane_item(scr, i);
		bool chosen = i == paneSel;
		if (chosen) ui_key(scr, r, px * 3, paneFocus == 0 ? KEY_SEL : KEY_LIT);
		else if (i + 1 < ng && i + 1 != paneSel) ui_group_line(scr, r.x + px * 4, r.y + r.h + px, r.w - px * 8);
		SDL_Color ink = chosen && paneFocus == 1 ? ui_ink_on(ui_key_mid(KEY_LIT)) : C_TEXT; /* (on the lit key: as the pause menu's tabs) */
		ui_font_text(scr, TF_BOLD, r.x + px * 5, r.y + r.h / 2, fit_cap(TF_BOLD, px * 5, r.w - px * 10, tr(gs[i].name)), gs[i].name, ink, -1);
	}
	SDL_Rect b = pane_back(scr);
	ui_key(scr, b, px * 3, paneSel == ng && paneFocus == 0 ? KEY_SEL : KEY_PLAIN);
	ui_label(scr, b.x + b.w / 2, b.y + b.h / 2, px * 5, "Back", C_TEXT);
	/* the chosen one (Back chosen: the last one shown) */
	const PaneGroup* g = &gs[SDL_min(paneSel, ng - 1)];
	SDL_Rect c = pane_card(scr);
	ui_group_vline(scr, c.x - px * 2, c.y, c.h); /* (no card: a line between the panes) */
	int tx = c.x + px * 4, tw = c.w - px * 6;
	const Setting* rows[PANE_KEYS];
	const char* ids[PANE_KEYS];
	int n = pane_rows(g, rows, ids), nv = pane_nvis(scr, n);
	ScrollRows sr = pane_rows_at(scr, n);
	scroll_rows(&paneScroll, &sr);
	/* (Look and Feel: its chosen row previewed on the top screen, #105) */
	lookOpen = page == SP_LOOK;
	lookRow = lookOpen && paneFocus == 1 && paneSel < ng && paneRow < n ? ids[paneRow] : NULL;
	scroll_rows_clip(&paneScroll, &sr, true);
	for (int k = 0; k + 1 < n; ++k) {
		SDL_Rect r0 = scroll_row(&paneScroll, &sr, k);
		bool selNext = paneFocus == 1 && (k == paneRow || k + 1 == paneRow);
		if (!selNext && scroll_row_seen(&paneScroll, &sr, k) && scroll_row_seen(&paneScroll, &sr, k + 1)) ui_group_line(scr, r0.x + px * 6, r0.y + r0.h + px, r0.w - px * 12);
	}
	for (int k = 0; k < n; ++k) {
		if (!scroll_row_seen(&paneScroll, &sr, k)) continue;
		SDL_Rect r = scroll_row(&paneScroll, &sr, k);
		bool sel = paneFocus == 1 && k == paneRow;
		if (sel) ui_key(scr, r, px * 3, KEY_SEL);
		draw_set_row(cfg, scr, r, rows[k], ids[k], sel);
	}
	scroll_rows_clip(&paneScroll, &sr, false);
	scroll_rows_bar(&paneScroll, &sr, p.x + p.w - px * 4, px * 2); /* (more rows than fit: down the pane's right edge) */
	/* under the rows: how to use it, or the chosen row's note; then what the last action did */
	SDL_Rect last = n ? pane_row(scr, nv - 1) : (SDL_Rect) { c.x, c.y, 0, 0 };
	int msgH = integMsg[0] ? ui_font_wrap_height(TF_BODY, tw, px * 4, integMsg) + px * 4 : 0;
	SDL_Rect area = { tx, last.y + last.h + px * 7, tw, 0 };
	area.h = c.y + c.h - px * 5 - msgH - area.y;
	if (g->pics && !pause_pic_up(g)) {
		draw_pane_pic(cfg, scr, nv, g->pics);
		area.h = pane_pic(scr, nv).y - px * 6 - area.y;
	}
	if (g->nSteps) {
		draw_pane_steps(scr, area, g);
	} else if (n && pane_usable(cfg, g) < 0) {
		/* (every row greyed out, as Library Logos with SteamGridDB's art off: why) */
		ui_font_wrap(scr, TF_BODY, tx, area.y, tw, px * 4, tr(set_row_off(cfg, ids[0])), C_DIM);
	} else if (paneFocus == 1 && paneRow < n) {
		const char* t1 = row_note(cfg, rows[paneRow], ids[paneRow]);
		const char* t2 = NULL;
		char problem[400];
		if (!rows[paneRow] && !strcmp(ids[paneRow], "@sgdb_key")) sgdb_key_notes(&t1, &t2, problem, sizeof(problem));
		if (!rows[paneRow] && !strcmp(ids[paneRow], "@ra")) ra_notes(&t1, &t2, problem, sizeof(problem));
		if (!rows[paneRow] && !strcmp(ids[paneRow], "@vmupro_addr")) vmupro_addr_notes(&t1, &t2);
		/* (set smaller until it fits over the picture under it, as on the Thor's narrower screen; 55% at least) */
		int cap = px * 4;
		for (;;) {
			int h = (t1 ? ui_font_wrap_height(TF_BODY, tw, cap, t1) + px * 3 : 0) + (t2 ? ui_font_wrap_height(TF_BODY, tw, cap, t2) : 0);
			if (h <= area.h || cap * 100 < px * 4 * 55) break;
			cap = cap * 9 / 10;
		}
		int y = area.y;
		if (t1) y = ui_font_wrap(scr, TF_BODY, tx, y, tw, cap, t1, C_DIM) + px * 3;
		if (t2) ui_font_wrap(scr, TF_BODY, tx, y, tw, cap, t2, C_GOLD);
	}
	if (integMsg[0]) ui_font_wrap(scr, TF_BODY, tx, c.y + c.h - px * 4 - msgH + px * 3, tw, px * 4, integMsg, integOk ? C_GOLD : C_DIM);
}

static void setting_changed(Config* cfg, const Setting* st);

/* a row of the chosen group used: an action done, or a setting stepped (dir) */
static void pane_use(Config* cfg, const Setting* st, const char* id, int dir) {
	if (!st) {
		if (dir > 0) page_action(cfg, id);
	} else if (!set_row_off(cfg, id) && config_setting_step(cfg, st, dir)) {
		setting_changed(cfg, st);
	}
}

/* The hint pill's for the Settings page that's open (#107) */
static void settings_hints(void) {
	hints_begin();
	int ng;
	const PaneGroup* gs = page_groups(setPage, &ng);
	const Setting* rows[20];
	const char* ids[20];
	const Setting* st = NULL; /* (the chosen row's setting, if it's one) */
	if (gs && paneFocus == 1 && paneSel < ng) {
		int n = pane_rows(&gs[paneSel], rows, ids);
		if (paneRow < n) st = rows[paneRow];
	} else if (!gs && setPage >= 0 && setPage < SP_SYSTEM) {
		int n = page_settings(setPage, rows, ids);
		if (setSel < n) st = rows[setSel];
	}
	hint(HK_A, st ? N_("Change") : N_("Choose"));
	hint(HK_B, N_("Back"));
	if (st && unlock_sound_row(st->key)) hint(HK_X, N_("Preview")); /* (its sound, and the sample notice coming in) */
	/* (no L1 R1 on a two-pane page: its groups aren't a bar of tabs; the owner, Dec 12, 2026) */
}

/* one frame of input for a two-pane page; false when Settings should close */
static bool pane_input(Config* cfg, int ls) {
	if (paneJump) {
		/* (a row that goes to another page's row: Integrations' Banner style to Look and Feel, #84) */
		for (int p = 0; p < SP_SYSTEM; ++p) {
			int ng = 0;
			const PaneGroup* gs = page_groups(p, &ng);
			for (int i = 0; i < ng; ++i)
				for (int k = 0; k < PANE_KEYS && gs[i].keys[k]; ++k)
					if (!strcmp(gs[i].keys[k], paneJump)) setPage = p;
		}
		pane_open_at(setPage, paneJump);
		fprintf(stderr, "settings: to %s's row %s\n", setPages[setPage].name, paneJump);
		paneJump = NULL;
		return true;
	}
	if (typing) return true; /* (a key or an account being typed: the keyboard's, until Enter or Esc) */
	int ng;
	const PaneGroup* gs = page_groups(setPage, &ng);
	const Setting* rows[PANE_KEYS];
	const char* ids[PANE_KEYS];
	const PaneGroup* g = &gs[SDL_min(paneSel, ng - 1)];
	int n = pane_rows(g, rows, ids);
	bool back = btn_pressed(B_B) || btn_pressed(B_SELECT) || btn_released(B_HOME);
	int was = paneSel;
	/* (L1 / R1 do nothing here: the groups aren't a bar of tabs; the owner, Dec 12, 2026, #107) */
	if (paneFocus == 0) {
		if (btn_pressed(B_DOWN)) paneSel = (paneSel + 1) % (ng + 1);
		if (btn_pressed(B_UP)) paneSel = (paneSel + ng) % (ng + 1);
		if (paneSel != was) paneRow = 0, pane_top();
		if (btn_pressed(B_A) || btn_pressed(B_START) || btn_pressed(B_RIGHT)) {
			if (paneSel == ng) {
				if (!btn_pressed(B_RIGHT)) setSel = setPage, setPage = SP_HOME;
			} else if (n > 0 && pane_usable(cfg, g) >= 0) {
				paneFocus = 1, paneRow = pane_first(cfg, g), pane_top();
			}
		}
		if (back) setSel = setPage, setPage = SP_HOME;
	} else {
		/* (greyed-out settings passed over) */
		if (btn_pressed(B_DOWN))
			for (int t = 0; t < n && ((paneRow = (paneRow + 1) % n), pane_row_off(cfg, rows[paneRow], ids[paneRow])); ++t) {}
		if (btn_pressed(B_UP))
			for (int t = 0; t < n && ((paneRow = (paneRow + n - 1) % n), pane_row_off(cfg, rows[paneRow], ids[paneRow])); ++t) {}
		const Setting* st = rows[paneRow];
		const char* id = ids[paneRow];
		if (btn_pressed(B_X) && st) unlock_sound_play(cfg, st->key); /* (heard again) */
		bool steps = !st && retrodx_row(id) && (!strcmp(id, "@rdx_scale") || !strcmp(id, "@rdx_driver") || !strcmp(id, "@rdx_fps")); /* (stepped as a setting is: #128) */
		if (btn_pressed(B_A) || btn_pressed(B_START) || (btn_pressed(B_RIGHT) && (st || steps))) pane_use(cfg, st, id, 1);
		else if (btn_pressed(B_LEFT) && steps) retrodx_row_use(cfg, id, -1);
		else if (btn_pressed(B_LEFT) && st) pane_use(cfg, st, id, -1);
		else if (btn_pressed(B_LEFT) || back) paneFocus = 0;
	}
	ScrollRows sr = pane_rows_at(ls, n);
	scroll_rows(&paneScroll, &sr);
	if (paneSel < ng && n) scroll_row_follow(&paneScroll, &sr, paneRow, &paneSeen);
	Pointer pt;
	while (ui_next_pointer(&pt)) {
		/* (the hint pill's X Preview, on the other screen: as X) */
		if (hint_tapped(&pt) == HK_X && paneFocus == 1 && paneRow < n && rows[paneRow]) {
			fprintf(stderr, "hints: X Preview tapped\n");
			unlock_sound_play(cfg, rows[paneRow]->key);
		}
		if (pt.screen != ls) continue;
		int nv = pane_nvis(ls, n);
		int used = -1; /* the row this touch uses */
		if (pt.kind == 3) scroll_move(&paneScroll, pt.y);
		if (pt.kind == 2) {
			if (!scroll_up(&paneScroll, pt.y) && panePress >= 0 && scroll_row_hit(&paneScroll, &sr, pt.x, pt.y) == panePress) used = panePress;
			panePress = -1;
		}
		if (pt.kind != 1 && used < 0) continue;
		SDL_Point q = { pt.x, pt.y };
		SDL_Rect panel = set_panel(ls), b = pane_back(ls);
		if (SDL_PointInRect(&q, &b) || !SDL_PointInRect(&q, &panel)) {
			setSel = setPage, setPage = SP_HOME;
			continue;
		}
		int wasTouch = paneSel;
		for (int i = 0; i < ng; ++i) {
			SDL_Rect r = pane_item(ls, i);
			if (SDL_PointInRect(&q, &r) && i != paneSel) paneSel = i, paneFocus = 0, paneRow = 0, pane_top();
			else if (SDL_PointInRect(&q, &r)) paneFocus = 0;
		}
		SDL_Rect pic = pane_pic(ls, nv);
		if (paneSel < ng && g->pics && !pause_pic_up(g) && SDL_PointInRect(&q, &pic)) {
			/* the picture: the other layout set, its row chosen */
			const Setting* st = config_setting(pics_key(g->pics));
			for (int k = 0; k < n; ++k)
				if (rows[k] == st) paneFocus = 1, paneRow = k;
			if (st && config_set_option(cfg, pics_key(g->pics), pics_other(cfg, g->pics))) setting_changed(cfg, st);
		}
		if (paneSel != wasTouch) continue; /* (another group chosen: its rows are the next frame's) */
		int hit = paneSel < ng ? scroll_row_hit(&paneScroll, &sr, pt.x, pt.y) : -1;
		if (n > nv && pt.kind == 1) {
			/* (rows that scroll: used when the finger is let go) */
			if (q.x >= sr.first.x) scroll_down(&paneScroll, pt.y), panePress = hit;
			continue;
		}
		if (pt.kind == 1) used = hit;
		for (int k = SDL_max(used, 0); k == used; ++k) {
			SDL_Rect r = scroll_row(&paneScroll, &sr, k);
			if (pane_row_off(cfg, rows[k], ids[k])) continue;
			paneFocus = 1, paneRow = k;
			/* the left part of the value steps back, the rest forward (as the other pages) */
			int d = rows[k] && q.x > r.x + r.w * 62 / 100 && q.x < r.x + r.w * 75 / 100 ? -1 : 1;
			pane_use(cfg, rows[k], ids[k], d);
		}
	}
	if (paneSel != was) integMsg[0] = 0, raMsg[0] = 0;
	return true;
}

/* one row of a page (its key, if selected, already drawn): a setting with
 * its value, SteamGridDB's key, or an action (with its value, if it has one) */
static void draw_set_row(const Config* cfg, int scr, SDL_Rect r, const Setting* st, const char* id, bool sel) {
	int px = (int) ui_px(scr), ax = r.x + r.w - px * 6;
	if (!st) {
		const char* val = !strcmp(id, "@sgdb_key") ? (sgdb_key_from_config() ? N_("In settings file") : sgdb_has_key() ? N_("Set") : N_("Not set"))
		                                            : action_value(id);
		const char* label = !strcmp(id, "@sgdb_key") ? N_("SteamGridDB key") : action_label(id);
		bool off = action_off(id) != NULL;
		int vw = val ? ui_font_width(TF_BOLD, px * 5, tr(val)) + px * 8 : 0;
		ui_inactive(off);
		ui_font_text(scr, TF_BOLD, r.x + px * 6, r.y + r.h / 2, fit_cap(TF_BOLD, px * 5, ax - vw - px * 4 - (r.x + px * 6), tr(label)), label, off ? C_OFF : C_TEXT, -1);
		ui_font_text(scr, TF_BOLD, ax, r.y + r.h / 2, px * 6, "›", sel ? C_TEXT : C_DIM, 1);
		if (val) ui_font_text(scr, TF_BOLD, ax - px * 8, r.y + r.h / 2, px * 5, val, off ? C_OFF : ui_value_color(sel), 1);
		ui_inactive(false);
		return;
	}
	if (st->field == SF_DIR) {
		/* a folder (the Xbox games'): its name, Beta, the folder's own name, "›": A opens the picker */
		char val[120];
		config_setting_text(cfg, st, val, sizeof(val));
		bool off = set_row_off(cfg, id) != NULL;
		int vw = ui_font_width(TF_BOLD, px * 5, val) + px * 8, lx = r.x + px * 6;
		int cap = fit_cap(TF_BOLD, px * 5, ax - vw - px * 30 - lx, st->label);
		ui_inactive(off);
		ui_font_text(scr, TF_BOLD, lx, r.y + r.h / 2, cap, st->label, off ? C_OFF : C_TEXT, -1);
		if (setting_beta(st->key)) draw_beta_tag(scr, lx + ui_font_width(TF_BOLD, cap, tr(st->label)) + px * 3, r.y + r.h / 2, px * 5);
		ui_font_text(scr, TF_BOLD, ax, r.y + r.h / 2, px * 6, "›", sel ? C_TEXT : C_DIM, 1);
		ui_font_text(scr, TF_BOLD, ax - px * 8, r.y + r.h / 2, px * 5, val, off ? C_OFF : ui_value_color(sel), 1);
		ui_inactive(false);
		return;
	}
	char val[48];
	config_setting_text(cfg, st, val, sizeof(val));
	bool off = set_row_off(cfg, id) != NULL;
	if (off && !strcmp(id, "frame_buffer")) snprintf(val, sizeof(val), "%s", tr("Off")); /* (as it is, with Run-ahead on: the pause menu's row says the same, #135) */
	/* (the value keeps at most 55% of the row, the label the rest; a row too narrow for both, as
	 * in a two-pane page on the Thor, sets both smaller alike rather than the label alone) */
	int vcap = fit_cap(TF_BOLD, px * 5, r.w * 55 / 100, val), vw = ui_font_width(TF_BOLD, vcap, val);
	int both = ax - px * 16 - (r.x + px * 6) - px * 8, lw = ui_font_width(TF_BOLD, px * 5, tr(st->label));
	if (vcap == px * 5 && lw + vw > both) {
		vcap = px * 5 * both / (lw + vw);
		vw = ui_font_width(TF_BOLD, vcap, val);
	}
	int lroom = (ax - px * 16 - vw) - (r.x + px * 6) - px * 8;
	ui_inactive(off);
	ui_font_text(scr, TF_BOLD, r.x + px * 6, r.y + r.h / 2, fit_cap(TF_BOLD, px * 5, lroom, st->label), st->label, off ? C_OFF : C_TEXT, -1);
	ui_font_text(scr, TF_BOLD, ax, r.y + r.h / 2, px * 6, "›", sel ? C_TEXT : C_DIM, 1);
	ui_font_text(scr, TF_BOLD, ax - px * 8, r.y + r.h / 2, vcap, val, off ? C_OFF : ui_value_color(sel), 1);
	ui_font_text(scr, TF_BOLD, ax - px * 16 - vw, r.y + r.h / 2, px * 6, "‹", sel ? C_TEXT : C_DIM, 1);
	ui_inactive(false);
}

static void draw_set_page(const Config* cfg, int scr, int page, int sel) {
	int px = (int) ui_px(scr);
	SDL_Rect p = set_panel(scr);
	const Setting* rows[20];
	const char* ids[20];
	int n = page_settings(page, rows, ids), nv = setNVis(n);
	ScrollRows sr = set_rows(scr, n);
	scroll_rows(&setScroll, &sr);
	ui_dim(scr, 150); /* (enough of the list behind showing for the glass) */
	ui_panel(scr, p, px * 4);
	draw_set_heading(scr, p, setPages[page].name, setPages[page].icon);
	/* the rows as text with a faint line between them, the selected one a
	 * key; Back a key of its own */
	scroll_rows_clip(&setScroll, &sr, true);
	for (int i = 0; i + 1 < n; ++i) {
		SDL_Rect r0 = scroll_row(&setScroll, &sr, i);
		if (scroll_row_seen(&setScroll, &sr, i) && scroll_row_seen(&setScroll, &sr, i + 1) && i != sel && i + 1 != sel)
			ui_group_line(scr, r0.x + px * 6, (r0.y * 2 + r0.h + sr.pitch) / 2, r0.w - px * 12);
	}
	for (int i = 0; i < n; ++i) {
		if (!scroll_row_seen(&setScroll, &sr, i)) continue;
		SDL_Rect r = scroll_row(&setScroll, &sr, i);
		if (i == sel) ui_key(scr, r, px * 3, KEY_SEL);
		draw_set_row(cfg, scr, r, rows[i], ids[i], i == sel);
	}
	scroll_rows_clip(&setScroll, &sr, false);
	SDL_Rect b = set_row(scr, nv, nv);
	ui_key(scr, b, px * 3, sel == n ? KEY_SEL : KEY_PLAIN);
	ui_label(scr, b.x + b.w / 2, b.y + b.h / 2, px * 5, "Back", C_TEXT);
	scroll_rows_bar(&setScroll, &sr, p.x + p.w - px * 4, px * 2); /* (more rows than fit: down the panel's right edge) */
	const char* note = sel < n ? row_note(cfg, rows[sel], ids[sel]) : NULL;
	if (sel < n && !rows[sel] && !strcmp(ids[sel], "@sgdb_key")) {
		const char* how, * second;
		char problem[200];
		sgdb_key_notes(&how, &second, problem, sizeof(problem));
		set_notes(scr, p, set_row(scr, nv, nv), how, C_DIM, TF_BODY, second, C_GOLD, TF_BODY);
	} else if (note) {
		set_notes(scr, p, set_row(scr, nv, nv), note, C_DIM, TF_BODY, NULL, C_DIM, TF_BODY);
	}
}

/* a setting changed in the menu: kept in prefs.cfg (for all games) and put to use */
static void setting_changed(Config* cfg, const Setting* st) {
	char lines[2][2][24];
	const char* kv[2][2];
	int n = config_setting_lines(cfg, st, lines);
	for (int i = 0; i < n; ++i) kv[i][0] = lines[i][0], kv[i][1] = lines[i][1];
	char path[1100];
	mkdirs(cfg->stateDir);
	snprintf(path, sizeof(path), "%s/prefs.cfg", cfg->stateDir);
	config_kv_update(path, "# written by retrods's menus; overrides retrods.cfg", n, kv);
	if (!strcmp(st->key, "performance")) clocks_set(cfg->perfMax);
	if (!strcmp(st->key, "language")) i18n_set(cfg->language), ui_language_changed();
	if (!strcmp(st->key, "theme")) ui_theme(cfg->lightTheme);
	unlock_sound_play(cfg, st->key); /* (an Unlock sound row: its sound, the sample notice coming in with it) */
	if (!strncmp(st->key, "ra_banner_", 10)) ra_sample_replay(); /* (the sample notice comes in again, as stepped) */
	if (!strcmp(st->key, "show_all") || !strcmp(st->key, "name_tags")) setRescan = true;
	haptics_tick(); /* (a value stepped: a tick, as a move, #109) */
	fprintf(stderr, "setting: %s = %s (all games)\n", lines[0][0], lines[0][1]);
}


/* System > Reset settings to defaults / Delete per-game settings: each asks to be
 * touched again before it does anything (confirmRow: the row asked) */
static int confirmRow = -1;

static int reset_settings(Config* cfg) {
	Config def;
	config_defaults(&def);
	const char* keys[200];
	char names[200][40];
	int n = 0;
	for (int i = 0; i < config_setting_count() && n < 200; ++i) {
		const Setting* st = config_setting_at(i);
		if (st->field == SF_DIR) continue; /* (folders are library.cfg's: untouched, as the other folders) */
		config_setting_copy(cfg, &def, st);
		snprintf(names[n], sizeof(names[n]), "%s", st->key);
		keys[n] = names[n];
		++n;
	}
	char path[1100];
	snprintf(path, sizeof(path), "%s/prefs.cfg", cfg->stateDir);
	config_kv_remove(path, n, keys);
	ui_theme(cfg->lightTheme); /* (the Color: library_run's loop) */
	clocks_set(cfg->perfMax);
	ui_layout_pictures();
	setRescan = true;
	return n;
}

static int delete_game_settings(const Config* cfg) {
	/* (the .cfg there that are no game's: a new one goes here too) */
	static const char* const keep[] = { "prefs.cfg", "library.cfg", "hotkeys.cfg", "update.cfg", "retrodx.cfg", "retrodx-installed.cfg", "retrodx-skip.cfg", "surprise.cfg", "load-times.cfg" };
	DIR* d = opendir(cfg->stateDir);
	if (!d) return 0;
	int n = 0;
	struct dirent* e;
	while ((e = readdir(d))) {
		size_t len = strlen(e->d_name);
		if (len < 5 || strcmp(e->d_name + len - 4, ".cfg")) continue;
		bool kept = false;
		for (size_t i = 0; i < sizeof(keep) / sizeof(*keep); ++i) kept |= !strcmp(e->d_name, keep[i]);
		if (kept) continue;
		char path[1400];
		snprintf(path, sizeof(path), "%s/%s", cfg->stateDir, e->d_name);
		if (remove(path) == 0) ++n;
	}
	closedir(d);
	return n;
}

static void system_action(Config* cfg, int row) {
	if (confirmRow != row) {
		confirmRow = row;
		snprintf(settingsMsg, sizeof(settingsMsg), "%s",
		         rowKind[row] == ROW_RESET ? tr("Choose it again to put every setting back to its default. Anything else cancels.")
		                                   : tr("Choose it again to delete every game's own settings. Anything else cancels."));
		return;
	}
	confirmRow = -1;
	if (rowKind[row] == ROW_RESET) {
		int n = reset_settings(cfg);
		snprintf(settingsMsg, sizeof(settingsMsg), tr("Settings are back to their defaults."));
		fprintf(stderr, "settings: reset to defaults (%d settings)\n", n);
	} else {
		int n = delete_game_settings(cfg);
		snprintf(settingsMsg, sizeof(settingsMsg), n == 0 ? tr("No game has settings of its own."): n == 1 ? tr("Deleted the settings of 1 game."): tr("Deleted the settings of %d games."), n);
		fprintf(stderr, "settings: deleted %d per-game settings files\n", n);
	}
}

/* one frame of input for the pages; false when Settings should close */
static bool settings_pages_input(Config* cfg, int ls) {
	sgdb_key_poll();
	vmupro_addr_poll(cfg);
	ra_dialog_poll();
	if (setPage >= 0 && setPage < SP_SYSTEM && setPages[setPage].groups) return pane_input(cfg, ls);
	const Setting* rows[20];
	const char* ids[20];
	int n = setPage >= 0 && setPage < SP_SYSTEM ? page_settings(setPage, rows, ids) : 0;
	bool back = btn_pressed(B_B) || btn_pressed(B_SELECT) || btn_released(B_HOME);
	if (setPage == SP_HOME) {
		/* (two columns; Back alone across the last row) */
		if (SET_TILES % 2 == 0) {
			/* (a full grid: Back beside System; moved by the tiles' places) */
			int slot = tile_slot(setSel);
			if (btn_pressed(B_DOWN)) slot = slot + 2 < SET_TILES ? slot + 2 : slot % 2;
			if (btn_pressed(B_UP)) slot = slot >= 2 ? slot - 2 : SET_TILES - 2 + slot % 2;
			if (btn_pressed(B_RIGHT) || btn_pressed(B_LEFT)) slot ^= 1;
			setSel = slot_tile(slot);
		} else {
			if (btn_pressed(B_DOWN)) setSel = setSel == SET_BACK ? 0 : SDL_min(setSel + 2, SET_BACK);
			if (btn_pressed(B_UP)) setSel = setSel == SET_BACK ? SET_BACK - 2 : setSel < 2 ? SET_BACK : setSel - 2;
			if ((btn_pressed(B_RIGHT) || btn_pressed(B_LEFT)) && setSel != SET_BACK) setSel ^= 1;
		}
		if (btn_pressed(B_A) || btn_pressed(B_START)) {
			if (setSel == SET_BACK) return false;
			setPage = setSel;
			setSel = 0;
			set_page_top();
			if (setPage == SP_SYSTEM) settings_rows(cfg), confirmRow = -1;
			if (setPage < SP_SYSTEM && setPages[setPage].groups) pane_open();
		}
		if (back) return false;
	} else {
		int dir = 0;
		/* (greyed-out rows passed over: Back never is) */
		if (btn_pressed(B_DOWN)) do setSel = (setSel + 1) % (n + 1); while (setSel < n && rows[setSel] && set_row_off(cfg, ids[setSel]));
		if (btn_pressed(B_UP)) do setSel = (setSel + n) % (n + 1); while (setSel < n && rows[setSel] && set_row_off(cfg, ids[setSel]));
		if (btn_pressed(B_LEFT)) dir = -1;
		if (btn_pressed(B_RIGHT) || btn_pressed(B_A) || btn_pressed(B_START)) dir = 1;
		if (setSel == n) {
			if (dir && !btn_pressed(B_LEFT) && !btn_pressed(B_RIGHT)) setPage = SP_HOME, setSel = 0;
		} else if (!rows[setSel]) {
			if (dir > 0) page_action(cfg, ids[setSel]);
		} else if (dir && config_setting_step(cfg, rows[setSel], dir)) {
			setting_changed(cfg, rows[setSel]);
		}
		if (back) setSel = setPage, setPage = SP_HOME;
	}
	ScrollRows sr = { 0 };
	if (setPage >= 0 && setPage < SP_SYSTEM && n) {
		sr = set_rows(ls, n);
		scroll_rows(&setScroll, &sr);
		scroll_row_follow(&setScroll, &sr, setSel, &setSeen);
	}
	Pointer pt;
	while (ui_next_pointer(&pt)) {
		if (pt.screen != ls) continue;
		int used = -1; /* the row this touch uses */
		if (pt.kind == 3) scroll_move(&setScroll, pt.y);
		if (pt.kind == 2) {
			if (!scroll_up(&setScroll, pt.y) && setPress >= 0 && sr.n && scroll_row_hit(&setScroll, &sr, pt.x, pt.y) == setPress) used = setPress;
			setPress = -1;
		}
		if (pt.kind != 1 && used < 0) continue;
		SDL_Point q = { pt.x, pt.y };
		SDL_Rect panel = set_panel(ls);
		if (setPage == SP_HOME) {
			int hit = -1;
			for (int i = 0; i < SET_TILES; ++i) {
				SDL_Rect t = set_tile(ls, i);
				if (SDL_PointInRect(&q, &t)) hit = i;
			}
			if (hit == SET_BACK || (hit < 0 && !SDL_PointInRect(&q, &panel))) return false;
			if (hit >= 0) {
				setPage = hit;
				setSel = 0;
				set_page_top();
				if (setPage == SP_SYSTEM) settings_rows(cfg), confirmRow = -1;
			if (setPage < SP_SYSTEM && setPages[setPage].groups) pane_open();
			}
			continue;
		}
		int nv = setNVis(n);
		SDL_Rect b = set_row(ls, nv, nv);
		if (SDL_PointInRect(&q, &b)) {
			setSel = setPage, setPage = SP_HOME;
			continue;
		}
		if (!SDL_PointInRect(&q, &panel)) {
			setSel = setPage, setPage = SP_HOME;
			continue;
		}
		if (n > nv && pt.kind == 1) {
			/* (rows that scroll: used when the finger is let go, so a drag from one changes nothing) */
			scroll_down(&setScroll, pt.y);
			setPress = scroll_row_hit(&setScroll, &sr, pt.x, pt.y);
			continue;
		}
		if (pt.kind == 1) used = sr.n ? scroll_row_hit(&setScroll, &sr, pt.x, pt.y) : -1;
		for (int i = SDL_max(used, 0); i == used; ++i) {
			SDL_Rect r = scroll_row(&setScroll, &sr, i);
			if (rows[i] && set_row_off(cfg, ids[i])) continue; /* (greyed out) */
			setSel = i;
			if (!rows[i]) {
				page_action(cfg, ids[i]);
				continue;
			}
			/* the left part of the value steps back, the rest forward */
			int d = q.x > r.x + r.w * 62 / 100 && q.x < r.x + r.w * 75 / 100 ? -1 : 1;
			if (config_setting_step(cfg, rows[i], d)) setting_changed(cfg, rows[i]);
		}
	}
	return true;
}

#ifdef __ANDROID__
/* Android: the ROM and save folders (Folders, a panel of its own), chosen
 * with Android's folder picker (android.c), kept in <state_dir>/library.cfg. */
static bool pickPending;
static int pickFor; /* PICK_ROMS, PICK_PSX, PICK_DC, PICK_SAVES or PICK_DATA: what the picker's folder is for */
enum { PICK_ROMS, PICK_PSX, PICK_SAVES, PICK_DATA, PICK_XBOX, PICK_DC };
static int settingsMsgRow; /* the row settingsMsg is about: shown in place of its text */
static bool foldersOpen;
static int foldersSel;

static bool srm_saves(const Config* cfg) {
	return !strcmp(cfg->saveExt, "srm");
}

/* "Games are read from ... Saves are kept in ..." (the Folders panel's) */
static void draw_settings(const Config* cfg, int scr, int sel) {
	if (sel != confirmRow) confirmRow = -1; /* moved off the row: no longer asked */
	SettingsGeom g = settings_geom(scr);
	const char* labels[SETTINGS_MAX];
	for (int i = 0; i < nRows; ++i) {
		int k = rowKind[i];
		labels[i] = k == ROW_LANGUAGE ? lang_label(cfg)
		          : k == ROW_FOLDERS ? "Folders"
		          : k == ROW_ROTATION ? (android_rotation_get() == 1 ? N_("Rotation: Portrait"): android_rotation_get() == 2 ? N_("Rotation: Landscape"): N_("Rotation: Automatic"))
		          : k == ROW_RESET   ? (confirmRow == i ? N_("Reset all settings?"): N_("Reset settings to defaults"))
		          : k == ROW_DELCFG  ? (confirmRow == i ? N_("Delete per-game settings?"): N_("Delete per-game settings"))
		          : k == ROW_BUG     ? N_("Submit a bug report")
		          : k == ROW_SETUP   ? N_("Setup")
		                             : N_("Updates");
	}
	draw_settings_frame(scr, &g, sel, labels);
	if (sel >= nRows) return;
	char line[1400];
	const char* text = NULL;
	SDL_Color col = C_DIM;
	switch (rowKind[sel]) {
	case ROW_LANGUAGE:
		text = N_("Automatic follows the system. Text that isn't translated yet stays in English.");
		break;
	case ROW_RESET:
	case ROW_DELCFG:
		text = NULL; /* (the label says it; asks again before doing it) */
		break;
	case ROW_BUG:
		text = appBug == 2 ? app_bug_typing() : app_bug_blurb();
		break;
	case ROW_SETUP:
		text = N_("The steps from RetroDS's first start again: your games, the screens, art, achievements, clips and updates.");
		break;
	case ROW_ROTATION:
		text = android_rotation_get() == 1 ? N_("Held upright: the two screens one above the other. Either way up."): android_rotation_get() == 2 ? N_("Held on its side: the two screens side by side. Either way round."): N_("Follows how you hold the phone, and Android's own rotation lock.");
		break;
	case ROW_FOLDERS:
		text = cfg->saveDir[0] ? N_("Where games are read from, and the folder their saves are kept in."): N_("Where games are read from. Their saves are kept next to them.");
		break;
	default:
		text = update_blurb();
		break;
	}
	if (settingsMsg[0] && settingsMsgRow == sel) text = settingsMsg, col = C_GOLD;
	draw_system_note(scr, &g, text, col);
}

static void settings_activate(Config* cfg, int row) {
	behindSystemSel = row;
	settingsMsg[0] = 0;
	settingsMsgRow = row;
	if (rowKind[row] == ROW_RESET || rowKind[row] == ROW_DELCFG) {
		system_action(cfg, row);
		return;
	}
	confirmRow = -1;
	switch (rowKind[row]) {
	case ROW_BUG:
		appBug = 1; /* (the picture with the next frame, then the note) */
		return;
	case ROW_SETUP:
		setupAsked = true;
		return;
	case ROW_LANGUAGE:
		if (config_setting_step(cfg, lang_setting(), 1)) setting_changed(cfg, lang_setting());
		return;
	case ROW_ROTATION:
		android_rotation_set((android_rotation_get() + 1) % 3);
		return;
	case ROW_FOLDERS:
		foldersOpen = true, foldersSel = 0;
		return;
	case ROW_UPDATES:
		updates_open(false);
		return;
	default:
		break;
	}
}

/* RetroDS can write in dir (made if it isn't there): All files access */
static bool can_write_in(const char* dir) {
	mkdirs(dir);
	char test[1100];
	snprintf(test, sizeof(test), "%s/.retrods-write-test", dir);
	FILE* f = fopen(test, "w");
	if (!f) return false;
	fclose(f);
	remove(test);
	return true;
}

/* RetroDS's own folder (issue #34): where it's moved to at the next start
 * (android_data_setup), data_dir in data-folder.cfg in the app's storage */
static bool data_folder_wanted(char* out, size_t n) {
	char record[1100];
	return android_data_record(record, sizeof(record)) && kv_get(record, "data_dir", out, n) && out[0] == '/';
}

/* a folder with anything in it but hidden files */
static bool dir_in_use(const char* dir) {
	DIR* d = opendir(dir);
	if (!d) return false;
	bool used = false;
	struct dirent* e;
	while (!used && (e = readdir(d))) used = e->d_name[0] != '.';
	closedir(d);
	return used;
}

static void data_folder_picked(const char* path) {
	const char* home = android_home();
	char to[1100], states[1200], record[1100];
	struct stat st;
	snprintf(to, sizeof(to), "%s", path);
	snprintf(states, sizeof(states), "%s/states", path);
	/* a folder with other things in it (Emulators, the storage's own top):
	 * RetroDS's in a "RetroDS" folder there, not spread among them */
	if (home && strcmp(path, home) && dir_in_use(path) && stat(states, &st) != 0) snprintf(to, sizeof(to), "%s/RetroDS", path);
	size_t hn = home ? strlen(home) : 0;
	if (!android_data_record(record, sizeof(record))) {
		snprintf(settingsMsg, sizeof(settingsMsg), tr("Couldn't keep that choice."));
	} else if (home && !strcmp(to, home)) {
		/* (chosen back before the move happened: nothing to move) */
		kv_set(record, "data_dir", to, "# RetroDS's data folder");
		snprintf(settingsMsg, sizeof(settingsMsg), tr("RetroDS's files are kept there already."));
	} else if (home && !strncmp(to, home, hn) && to[hn] == '/') {
		snprintf(settingsMsg, sizeof(settingsMsg), tr("That's inside RetroDS's own folder: choose one outside it."));
	} else if (!can_write_in(path)) {
		snprintf(settingsMsg, sizeof(settingsMsg),
		         tr("RetroDS can't save files there: allow it All files access in Android's settings, or choose another folder."));
	} else if (!kv_set(record, "data_dir", to, "# RetroDS's data folder")) {
		snprintf(settingsMsg, sizeof(settingsMsg), tr("Couldn't keep that choice."));
	} else {
		snprintf(settingsMsg, sizeof(settingsMsg),
		         tr("RetroDS's files go to %s the next time it starts: close RetroDS and open it again."), to);
		fprintf(stderr, "library: data folder to %s at the next start\n", to);
	}
}

/* Answers from the folder picker, once they come.
 * True if the ROM folder changed. */
/* a folder chosen in either picker, put to use; true if a ROM folder changed (the list read again) */
static bool folder_picked(Config* cfg, const char* path) {
	settingsMsgRow = row_of(ROW_FOLDERS);
	if (pickFor == PICK_DATA) {
		data_folder_picked(path);
		return false;
	}
	if (pickFor == PICK_SAVES) {
		if (!can_write_in(path)) {
			snprintf(settingsMsg, sizeof(settingsMsg),
			         tr("RetroDS can't save files there: allow it All files access in Android's settings, or choose another folder."));
			return false;
		}
		snprintf(cfg->saveDir, sizeof(cfg->saveDir), "%s", path);
		save_library_cfg(cfg);
		snprintf(settingsMsg, sizeof(settingsMsg), tr("Saves will be kept there."));
		fprintf(stderr, "library: saves in %s\n", path);
		return false;
	}
	if (pickFor == PICK_XBOX) {
		/* (kept for RetroDX, #128: no games of RetroDS's own there to list) */
		snprintf(cfg->xboxDir, sizeof(cfg->xboxDir), "%s", path);
		save_library_cfg(cfg);
		snprintf(settingsMsg, sizeof(settingsMsg), "%s", tr("Xbox games: RetroDS keeps that folder."));
		fprintf(stderr, "library: the Xbox games' folder is %s\n", path);
		return false;
	}
	if (pickFor == PICK_PSX) snprintf(cfg->psxDir, sizeof(cfg->psxDir), "%s", path);
	else if (pickFor == PICK_DC) snprintf(cfg->dcDir, sizeof(cfg->dcDir), "%s", path);
	else snprintf(cfg->romDir, sizeof(cfg->romDir), "%s", path);
	save_library_cfg(cfg);
	return true;
}

static bool folderRescan; /* a ROM folder chosen in RetroDS's own picker: the list is read again (settings_poll) */

/* Answers from the folder picker, once they come.
 * True if the ROM folder changed. */
static bool settings_poll(Config* cfg) {
	if (folderRescan) return folderRescan = false, true;
	if (!pickPending) return false;
	char path[1024];
	int st = android_take_picked_folder(path, sizeof(path));
	if (!st) return false;
	pickPending = false;
	if (st < 0) {
		settingsMsgRow = row_of(ROW_FOLDERS);
		snprintf(settingsMsg, sizeof(settingsMsg), tr("No folder chosen."));
		return false;
	}
	return folder_picked(cfg, path);
}

/* A folder for what (PICK_*): RetroDS's own picker (#157, the owner, Dec 18, 2026: the D-pad and
 * both screens, in RetroDS's design), which reads the storage itself with All files access, from
 * behind (BW_*: what's drawn under it); without that access, Android's (its answer comes later,
 * settings_poll). */
static void pick_folder(Config* cfg, int what, int behind) {
	if (pickPending) return;
	pickFor = what;
	if (!android_files_allowed()) {
		if (android_pick_folder()) pickPending = true;
		else snprintf(settingsMsg, sizeof(settingsMsg), "%s", tr("Couldn't open the file picker."));
		return;
	}
	static const char* const titles[] = { [PICK_ROMS] = N_("Super Nintendo games"), [PICK_PSX] = N_("PlayStation games"), [PICK_DC] = N_("Dreamcast games"),
	                                      [PICK_SAVES] = N_("Saves"), [PICK_DATA] = N_("RetroDS folder"), [PICK_XBOX] = N_("Xbox games") };
	static const FolderCount counts[] = { [PICK_ROMS] = FC_SNES, [PICK_PSX] = FC_PSX, [PICK_DC] = FC_DC, [PICK_SAVES] = FC_NONE, [PICK_DATA] = FC_NONE, [PICK_XBOX] = FC_XBOX };
	const char* start = what == PICK_PSX && cfg->psxDir[0] ? cfg->psxDir : what == PICK_DC && cfg->dcDir[0] ? cfg->dcDir
	                  : what == PICK_XBOX && cfg->xboxDir[0] ? cfg->xboxDir
	                  : what == PICK_SAVES && cfg->saveDir[0] ? cfg->saveDir : what == PICK_DATA ? android_home() : cfg->romDir;
	const FolderAsk ask = { titles[what], start, counts[what], NULL, what == PICK_SAVES || what == PICK_DATA, true };
	char out[1024];
	behindPage = behind;
	FolderPick r = folder_pick(&ask, out, sizeof(out));
	behindPage = BW_SETTINGS;
	if (r == FOLDER_CHOSEN && folder_picked(cfg, out)) folderRescan = true;
}

/* ------------------------------------------------------------ Settings > System > Folders (Android)
 * A page in the setup's design (the owner, Dec 13, 2026: "pull from the setup wizard's design
 * instead": the big buttons no longer fitted once the Xbox folder came): its heading, a line on
 * what it's for, a row a folder or choice with its value (as Settings' rows, the setup's Your
 * games too), the chosen row's note and what the last pick did, Back at the bottom left (#107). */

enum { FB_ROMS, FB_PSX, FB_DC, FB_XBOX, FB_SAVES, FB_BESIDE, FB_TYPE, FB_DATA, FB_N };
static const char* const folderIds[FB_N] = { "@fd_snes", "@fd_psx", "@fd_dc", "rom_dir_xbox", "@fd_saves", "@fd_beside", "@fd_type", "@fd_data" };

/* the rows shown: Keep saves next to the games only with a save folder chosen */
static int folders_rows(const Config* cfg, int* ids) {
	int n = 0;
	for (int k = 0; k < FB_N; ++k)
		if (k != FB_BESIDE || cfg->saveDir[0]) ids[n++] = k;
	return n;
}

/* the rows' labels, values and notes (draw_set_row asks action_label / action_value) */
static const char* folders_label(const char* id) {
	if (!strcmp(id, "@fd_snes")) return N_("Super Nintendo games");
	if (!strcmp(id, "@fd_psx")) return N_("PlayStation games");
	if (!strcmp(id, "@fd_dc")) return N_("Dreamcast games");
	if (!strcmp(id, "@fd_saves")) return N_("Saves");
	if (!strcmp(id, "@fd_beside")) return N_("Keep saves next to the games");
	if (!strcmp(id, "@fd_type")) return N_("Save files");
	if (!strcmp(id, "@fd_data")) return N_("RetroDS folder");
	return NULL;
}
static const char* folders_value(const Config* cfg, const char* id) {
	static char v[4][160];
	const char* d = NULL;
	int slot = 0;
	if (!strcmp(id, "@fd_snes")) d = cfg->romDir, slot = 0;
	else if (!strcmp(id, "@fd_psx")) {
		if (!cfg->psxDir[0]) return N_("Beside the Super Nintendo's");
		d = cfg->psxDir, slot = 1;
	} else if (!strcmp(id, "@fd_dc")) {
		if (!cfg->dcDir[0]) return N_("Beside the Super Nintendo's");
		d = cfg->dcDir, slot = 3;
	} else if (!strcmp(id, "@fd_saves")) {
		if (!cfg->saveDir[0]) return N_("Next to the games");
		d = cfg->saveDir, slot = 2;
	} else if (!strcmp(id, "@fd_type")) return srm_saves(cfg) ? N_(".srm (RetroArch's)") : N_(".sav");
	else if (!strcmp(id, "@fd_data")) d = android_home() ? android_home() : "RetroDS", slot = 2; /* (Saves' slot: the two aren't drawn as one row) */
	else return NULL;
	if (!d[0]) return N_("Not chosen");
	/* (a folder by its own name; the Super Nintendo's can be several, ':' between them: the first) */
	char one[1024];
	snprintf(one, sizeof(one), "%s", d);
	one[strcspn(one, ":")] = 0;
	const char* t = strrchr(one, '/');
	snprintf(v[slot], sizeof(v[slot]), "%.*s", (int) sizeof(v[slot]) - 1, t && t[1] ? t + 1 : one);
	return v[slot];
}
static const char* folders_note(const Config* cfg, int k, char* buf, size_t n) {
	switch (k) {
	case FB_ROMS: snprintf(buf, n, tr("Super Nintendo games are read from %s (subfolders too)."), cfg->romDir); return buf;
	case FB_PSX: return cfg->psxDir[0] ? (snprintf(buf, n, tr("PlayStation games are read from %s (subfolders too)."), cfg->psxDir), buf) : tr("PlayStation games are read from a psx folder beside the Super Nintendo's.");
	case FB_DC: return cfg->dcDir[0] ? (snprintf(buf, n, tr("Dreamcast games are read from %s (subfolders too)."), cfg->dcDir), buf) : tr("Dreamcast games are read from a dreamcast folder beside the Super Nintendo's.");
	case FB_XBOX: return tr(config_setting("rom_dir_xbox")->note);
	case FB_SAVES: return cfg->saveDir[0] ? (snprintf(buf, n, tr("Battery saves are kept in %s."), cfg->saveDir), buf) : tr("Battery saves are kept next to the games, as a cartridge's would be on a flash cart.");
	case FB_BESIDE: return tr("Back to saves next to the games.");
	case FB_TYPE: return tr("A game's save already next to it, or in the other type, is copied over the first time you play it. .srm is the type RetroArch uses: choose its saves folder too to share each game's save with it.");
	case FB_DATA: {
		char want[1024];
		const char* home = android_home();
		if (home && data_folder_wanted(want, sizeof(want)) && strcmp(want, home))
			snprintf(buf, n, tr("RetroDS's own files (states, settings, cheats, overlays) are in %s, moving to %s at the next start."), home, want);
		else
			snprintf(buf, n, tr("RetroDS's own files (states, settings, cheats, overlays) are in %s."), home ? home : "RetroDS");
		return buf;
	}
	}
	return NULL;
}

/* the page's parts: the rows from under the line at the top, Back at the bottom left */
typedef struct {
	SDL_Rect panel, back;
	int textY, rowsY, x, w, px;
} FoldersGeom;
static const char* folders_intro(void) {
	return tr(N_("Where RetroDS reads your games from and keeps their saves and its own files. A folder's row opens the folder picker."));
}
static FoldersGeom folders_geom(int scr) {
	FoldersGeom g;
	int px = (int) ui_px(scr);
	g.px = px;
	g.panel = set_panel(scr);
	g.back = (SDL_Rect) { g.panel.x + px * 6, g.panel.y + g.panel.h - px * 5 - px * BACK_H, px * BACK_W, px * BACK_H };
	g.textY = g.panel.y + page_head_h(scr);
	g.x = g.panel.x + px * 10, g.w = g.panel.w - px * 20;
	g.rowsY = g.textY + ui_font_wrap_height(TF_BODY, g.w, px * 4, folders_intro()) + px * 4;
	return g;
}
/* row i of n: as the setup's (16 tall, 2 apart), closer where they don't all fit above the notes */
static SDL_Rect folders_row(const FoldersGeom* g, int i, int n) {
	int px = g->px, room = g->back.y - px * 26 - g->rowsY;
	int step = SDL_min(px * 18, room / SDL_max(1, n)), h = step - px * 2;
	return (SDL_Rect) { g->panel.x + px * 6, g->rowsY + i * step, g->panel.w - px * 12, h };
}

static void draw_folders(const Config* cfg, int scr, int sel) {
	suCfg = cfg; /* (for the rows' values) */
	int ids[FB_N];
	int n = folders_rows(cfg, ids);
	FoldersGeom g = folders_geom(scr);
	int px = g.px;
	ui_dim(scr, 150); /* (enough of the list behind showing for the glass) */
	ui_panel(scr, g.panel, px * 4);
	draw_set_heading(scr, g.panel, "Folders", -1);
	ui_font_wrap(scr, TF_BODY, g.x, g.textY, g.w, px * 4, folders_intro(), C_TEXT);
	for (int i = 0; i < n; ++i) {
		SDL_Rect r = folders_row(&g, i, n);
		const char* id = folderIds[ids[i]];
		bool s = sel == i;
		if (i + 1 < n && !s && sel != i + 1) ui_group_line(scr, r.x + px * 6, r.y + r.h + px, r.w - px * 12);
		if (s) ui_key(scr, r, px * 3, KEY_SEL);
		draw_set_row(cfg, scr, r, id[0] == '@' ? NULL : config_setting(id), id, s);
	}
	/* under the rows: the chosen row's note, or the picker under way, then what the last pick did */
	SDL_Rect last = folders_row(&g, n - 1, n);
	int y = last.y + last.h + px * 5;
	char buf[1600];
	const char* note = pickPending ? tr("Choose a folder in Android's file picker...") : sel < n ? folders_note(cfg, ids[sel], buf, sizeof(buf)) : NULL;
	if (note) y = ui_font_wrap(scr, TF_BODY, g.x, y, g.w, px * 4, note, C_DIM) + px * 2;
	if (settingsMsg[0]) ui_font_wrap(scr, TF_BODY, g.x, y, g.w, px * 4, settingsMsg, C_GOLD);
	ui_key(scr, g.back, px * 3, sel == n ? KEY_SEL : KEY_PLAIN);
	ui_label(scr, g.back.x + g.back.w / 2, g.back.y + g.back.h / 2, px * 5, "Back", C_TEXT);
}

/* a row used: Android's folder picker for a folder, the other two choices */
static bool folders_use(Config* cfg, int k) {
	settingsMsg[0] = 0;
	switch (k) {
	case FB_ROMS:
	case FB_PSX:
	case FB_DC:
	case FB_XBOX:
	case FB_SAVES:
	case FB_DATA:
		pick_folder(cfg, k == FB_ROMS ? PICK_ROMS : k == FB_PSX ? PICK_PSX : k == FB_DC ? PICK_DC : k == FB_XBOX ? PICK_XBOX : k == FB_SAVES ? PICK_SAVES : PICK_DATA, BW_FOLDERS);
		break;
	case FB_BESIDE:
		cfg->saveDir[0] = 0;
		save_library_cfg(cfg);
		snprintf(settingsMsg, sizeof(settingsMsg), tr("Saves will be kept next to the games."));
		fprintf(stderr, "library: saves next to the games\n");
		break;
	case FB_TYPE:
		snprintf(cfg->saveExt, sizeof(cfg->saveExt), "%s", srm_saves(cfg) ? "sav" : "srm");
		save_library_cfg(cfg);
		haptics_tick(); /* (a value stepped) */
		fprintf(stderr, "library: saves as .%s\n", cfg->saveExt);
		break;
	}
	return true;
}

/* One step of the Folders page; false once it's closed. */
static bool folders_input(Config* cfg, int ls) {
	int ids[FB_N];
	int n = folders_rows(cfg, ids);
	if (foldersSel > n) foldersSel = n;
	if (btn_pressed(B_DOWN)) foldersSel = (foldersSel + 1) % (n + 1);
	if (btn_pressed(B_UP)) foldersSel = (foldersSel + n) % (n + 1);
	if (foldersSel < n && ids[foldersSel] == FB_TYPE && (btn_pressed(B_LEFT) || btn_pressed(B_RIGHT))) folders_use(cfg, FB_TYPE);
	if (btn_pressed(B_A) || btn_pressed(B_START)) {
		if (foldersSel == n) return settingsMsg[0] = 0, false;
		folders_use(cfg, ids[foldersSel]);
		if (ids[foldersSel] == FB_BESIDE) foldersSel = 3; /* (the row's gone: Saves) */
	}
	if (btn_pressed(B_B) || btn_released(B_HOME)) return settingsMsg[0] = 0, false;
	Pointer p;
	while (ui_next_pointer(&p)) {
		if (p.screen != ls || p.kind != 1) continue;
		FoldersGeom g = folders_geom(ls);
		SDL_Point pt = { p.x, p.y };
		if (SDL_PointInRect(&pt, &g.back) || !SDL_PointInRect(&pt, &g.panel)) return settingsMsg[0] = 0, false;
		for (int i = 0; i < n; ++i) {
			SDL_Rect r = folders_row(&g, i, n);
			if (!SDL_PointInRect(&pt, &r)) continue;
			foldersSel = i;
			folders_use(cfg, ids[i]);
			if (ids[i] == FB_BESIDE) foldersSel = 3;
			break;
		}
	}
	return true;
}
#else
static int settingsMsgRow; /* the row settingsMsg is about: shown in place of its text */

/* Settings > Save States (issue #39): slots 0-9 and the automatic state in
 * RetroDS's own folder, or shared with RetroArch (its own files, in its
 * folder: a game goes on in either). The folder shown is the selected
 * game's (RetroArch's can depend on the game's). */
/* a long path's last parts (…/savestates/gba; whole up to 40 characters), for a line of text */
static const char* path_tail(const char* path) {
	const char* p = path;
	int parts = 0;
	for (const char* c = path + strlen(path); strlen(path) > 40 && c > path; --c) {
		if (*c == '/' && ++parts == 3) {
			p = c;
			break;
		}
	}
	static char out[1100];
	snprintf(out, sizeof(out), "%s%s", p != path ? "\xe2\x80\xa6" : "", p);
	return out;
}
static const char* states_rom(void) {
	return thumbFor >= 0 && thumbFor < nGames ? games[thumbFor].path : NULL; /* (the game shown in the list) */
}
static void states_text(const Config* cfg, char* out, size_t n) {
	char dir[1024];
	bool compress;
	bool found = retroarch_state_dir(cfg, states_rom(), dir, sizeof(dir), &compress);
	if (!found)
		snprintf(out, n, tr("Slots 0-9 and the state saved on quit are RetroDS's own. To share them, choose RetroArch's state folder."));
	else if (strcmp(cfg->stateFolder, "retroarch"))
		snprintf(out, n, tr("Slots 0-9 and the state saved on quit are RetroDS's own. Shared, they're RetroArch's: %s."), path_tail(dir));
	else
		snprintf(out, n, tr("Slots 0-9 and the state saved on quit are RetroArch's (its SNES core set to bsnes): %s."), path_tail(dir));
}
/* Settings > RetroArch's Folder: its state folder chosen by hand (kept as
 * retroarch_state_dir in library.cfg), or found from its settings again
 * (Automatic). Choosing one shares the states with RetroArch. */
static void states_dir_pick(Config* cfg) {
	char dir[1024] = "", chosen[1024];
	bool compress;
	bool found = retroarch_state_dir(cfg, states_rom(), dir, sizeof(dir), &compress);
	bool byHand = cfg->raStateDir[0] != 0;
	/* (opens at the folder now, else where ROCKNIX or BananaOS keep RetroArch's states; else home) */
	const char* start = found ? dir : file_exists("/storage/roms") ? "/storage/roms/savestates" : "/data/states";
	const FolderAsk ask = { N_("RetroArch's state folder"), start, FC_STATES, byHand ? "Automatic" : NULL, false, false };
	FolderPick r = folder_pick(&ask, chosen, sizeof(chosen));
	if (r == FOLDER_CANCEL) return;
	if (r == FOLDER_CHOSEN) {
		snprintf(cfg->raStateDir, sizeof(cfg->raStateDir), "%s", chosen);
		snprintf(cfg->stateFolder, sizeof(cfg->stateFolder), "retroarch");
		snprintf(settingsMsg, sizeof(settingsMsg), tr("Slots 0-9 and the state saved on quit are now shared with RetroArch, in %s."), path_tail(chosen));
	} else {
		cfg->raStateDir[0] = 0;
		if (retroarch_state_dir(cfg, states_rom(), dir, sizeof(dir), &compress)) {
			snprintf(settingsMsg, sizeof(settingsMsg), tr("RetroArch's state folder is found from its settings again: %s."), path_tail(dir));
		} else {
			snprintf(cfg->stateFolder, sizeof(cfg->stateFolder), "retrods");
			snprintf(settingsMsg, sizeof(settingsMsg), tr("RetroArch's settings weren't found, so slots 0-9 and the state saved on quit are RetroDS's own again."));
		}
	}
	save_library_cfg(cfg);
	fprintf(stderr, "library: RetroArch's state folder %s%s, states %s\n", cfg->raStateDir[0] ? "chosen: " : "from its settings",
	        cfg->raStateDir, strcmp(cfg->stateFolder, "retroarch") ? "RetroDS's own" : "shared");
}
/* RetroArch's State Folder's note: the folder, and where it came from */
static void states_dir_text(const Config* cfg, char* out, size_t n) {
	char dir[1024];
	bool compress;
	if (!retroarch_state_dir(cfg, states_rom(), dir, sizeof(dir), &compress))
		snprintf(out, n, tr("RetroArch's settings weren't found here: choose the folder where it keeps its save states."));
	else
		snprintf(out, n, tr("%s %s. Choose another if RetroArch keeps its states somewhere else."),
		         cfg->raStateDir[0] ? tr("Chosen here:"): tr("From RetroArch's settings:"), path_tail(dir));
}
static void states_switch(Config* cfg) {
	char dir[1024];
	bool compress;
	bool shared = !strcmp(cfg->stateFolder, "retroarch");
	if (!shared && !retroarch_state_dir(cfg, states_rom(), dir, sizeof(dir), &compress)) {
		/* (RetroArch's settings not found: where are its states?) */
		states_dir_pick(cfg);
		return;
	}
	snprintf(cfg->stateFolder, sizeof(cfg->stateFolder), "%s", shared ? "retrods" : "retroarch");
	save_library_cfg(cfg);
	fprintf(stderr, "library: save states %s\n", shared ? "in RetroDS's own folder" : "shared with RetroArch");
	snprintf(settingsMsg, sizeof(settingsMsg), "%s",
	         shared ? tr("Slots 0-9 and the state saved on quit are RetroDS's own again. The states saved in RetroArch's folder stay there."): tr("Slots 0-9 and the state saved on quit are now RetroArch's. RetroDS's own states stay in its folder, for when this is switched back."));
}

static void draw_settings(const Config* cfg, int scr, int sel) {
	if (sel != confirmRow) confirmRow = -1; /* moved off the row: no longer asked */
	SettingsGeom g = settings_geom(scr);
	const char* labels[SETTINGS_MAX];
	bool shared = !strcmp(cfg->stateFolder, "retroarch");
	char statesText[1400], statesDirText[1400];
	states_text(cfg, statesText, sizeof(statesText));
	states_dir_text(cfg, statesDirText, sizeof(statesDirText));
	for (int i = 0; i < nRows; ++i) {
		labels[i] = rowKind[i] == ROW_LANGUAGE ? lang_label(cfg)
		          : rowKind[i] == ROW_RESET  ? (confirmRow == i ? N_("Reset all settings?"): N_("Reset settings to defaults"))
		          : rowKind[i] == ROW_DELCFG ? (confirmRow == i ? N_("Delete per-game settings?"): N_("Delete per-game settings"))
		          : rowKind[i] == ROW_STATES ? (shared ? N_("Save states: Shared with RetroArch"): N_("Save states: RetroDS's own"))
		          : rowKind[i] == ROW_STATES_DIR ? N_("RetroArch's state folder")
		          : rowKind[i] == ROW_PERF   ? (cfg->perfMax ? N_("Performance: Set to max"): N_("Performance: Let the system decide"))
		          : rowKind[i] == ROW_BUG    ? N_("Submit a bug report")
		          : rowKind[i] == ROW_SETUP  ? N_("Setup")
		                                     : N_("Updates");
	}
	draw_settings_frame(scr, &g, sel, labels);
	if (sel >= nRows) return;
	int i = sel;
	const char* text = rowKind[i] == ROW_LANGUAGE ? N_("Automatic follows the system. Text that isn't translated yet stays in English.")
	                   : rowKind[i] == ROW_RESET || rowKind[i] == ROW_DELCFG ? NULL
	                   : rowKind[i] == ROW_BUG ? (appBug == 2 ? app_bug_typing() : app_bug_blurb())
	                   : rowKind[i] == ROW_SETUP ? N_("The steps from RetroDS's first start again: your games, the screens, art, achievements and updates.")
	                   : rowKind[i] == ROW_STATES ? statesText
	                   : rowKind[i] == ROW_STATES_DIR ? statesDirText
	                   : rowKind[i] == ROW_PERF
	                       ? (cfg->perfMax ? N_("The processor, memory and graphics run at full speed while RetroDS is open: "
	                                         "the smoothest play, but the battery runs down faster and the device gets warmer."): N_("The system sets the speed, as for its other emulators. If games stutter or "
	                                         "the sound breaks up, try Set to max."))
	                       : update_blurb();
	/* a message from switching a row (settings_activate): in place of its text */
	bool msg = settingsMsg[0] && settingsMsgRow == i;
	if (msg) text = settingsMsg;
	draw_system_note(scr, &g, text, msg ? C_GOLD : C_DIM);
}

static void settings_activate(Config* cfg, int row) {
	behindSystemSel = row;
	settingsMsg[0] = 0;
	settingsMsgRow = row;
	if (rowKind[row] == ROW_RESET || rowKind[row] == ROW_DELCFG) {
		system_action(cfg, row);
		return;
	}
	confirmRow = -1;
	if (rowKind[row] == ROW_LANGUAGE) {
		if (config_setting_step(cfg, lang_setting(), 1)) setting_changed(cfg, lang_setting());
	} else if (rowKind[row] == ROW_UPDATES) updates_open(false);
	else if (rowKind[row] == ROW_BUG) appBug = 1; /* (the picture with the next frame, then the note) */
	else if (rowKind[row] == ROW_SETUP) setupAsked = true;
	else if (rowKind[row] == ROW_STATES) states_switch(cfg);
	else if (rowKind[row] == ROW_STATES_DIR) states_dir_pick(cfg);
	else if (rowKind[row] == ROW_PERF) {
		cfg->perfMax = !cfg->perfMax;
		clocks_set(cfg->perfMax);
		prefs_save(cfg);
	}
}

static bool settings_poll(Config* cfg) {
	(void) cfg;
	return false;
}
#endif

#ifdef RETRODS_UPDATES
/* ------------------------------------------------------------ updates */

enum { UB_CHECK, UB_AUTO, UB_BACK, UB_UPDATE, UB_LATER, UB_SKIP, UB_CANCEL };

/* A page in the setup's and Settings' design (#157; the owner, Dec 15, 2026: the small panel
 * was too small, and its What's new couldn't be scrolled with the D-pad or by touch). With two
 * screens What's new is on the other one, large ("top screen has more real estate"), and this
 * one says what Update now does, with the buttons; with one screen, all of it here. The
 * buttons are the setup's along the bottom, each with its own key and its glyph (the owner's
 * picks, Dec 18, 2026): Later (B) where Back is on every page, Skip this version (X) in the
 * middle, Update now (A) lit at the right as the setup's Next; the D-pad scrolls What's new.
 * Settings > System > Updates has rows (Automatic checks, Check now) and Back. */
static int draw_brand_header(int scr, const char* topRight, const char* title);
static void draw_brand_header_icon(int scr, int icon);
enum { US_ROW0, US_ROW1, US_BACK = 10, US_MIDDLE, US_NEXT };
typedef struct {
	int id, slot, key; /* key: its own button (HK_A...), or -1: chosen, then A */
} UpdItem;
/* What's new on the other screen ('c'), or all of it on the list's ('b': one screen) */
static char upd_layout(void) {
	return nScreens > 1 ? 'c' : 'b';
}
/* the states with What's new: it scrolls, the buttons under it */
static bool upd_reading(const UpdateInfo* u) {
	return u->state == UPD_AVAILABLE || u->state == UPD_DOWNLOADING || u->state == UPD_INSTALLING || u->state == UPD_DONE;
}

static int update_items(const UpdateInfo* u, UpdItem* it) {
	int n = 0;
	switch (u->state) {
	case UPD_AVAILABLE:
		it[n++] = (UpdItem) { UB_UPDATE, US_NEXT, HK_A }, it[n++] = (UpdItem) { UB_SKIP, US_MIDDLE, HK_X }, it[n++] = (UpdItem) { UB_LATER, US_BACK, HK_B };
		break;
	case UPD_DOWNLOADING:
		it[n++] = (UpdItem) { UB_CANCEL, US_BACK, HK_B };
		break;
	case UPD_INSTALLING:
		break;
	case UPD_DONE:
#ifdef __ANDROID__
		it[n++] = (UpdItem) { UB_BACK, US_BACK, HK_B }; /* (Android's installer is up; it closes RetroDS once it installs) */
#endif
		break;
	case UPD_CHECKING:
		it[n++] = (UpdItem) { UB_BACK, US_BACK, -1 };
		break;
	default:
		it[n++] = (UpdItem) { UB_AUTO, US_ROW0, -1 }, it[n++] = (UpdItem) { UB_CHECK, US_ROW1, -1 }, it[n++] = (UpdItem) { UB_BACK, US_BACK, -1 };
	}
	return n;
}
static const char* upd_label(int id, const UpdateInfo* u) {
	return id == UB_CHECK ? N_("Check now") : id == UB_AUTO ? N_("Automatic checks") : id == UB_BACK ? "Back" : id == UB_UPDATE ? N_("Update now")
	     : id == UB_LATER ? N_("Later") : id == UB_SKIP ? N_("Skip this version") : "Cancel";
}

typedef struct {
	SDL_Rect panel, text, row[2];
	PageButtons pb;
	int px;
} UpdGeom;
static UpdGeom upd_geom(int scr) {
	UpdGeom g;
	g.px = (int) ui_px(scr);
	int px = g.px;
	g.panel = set_panel(scr);
	g.pb = page_buttons(scr);
	int top = g.panel.y + px * 24;
	g.text = (SDL_Rect) { g.panel.x + px * 10, top, g.panel.w - px * 20, g.pb.back.y - px * 5 - top };
	for (int i = 0; i < 2; ++i) g.row[i] = (SDL_Rect) { g.panel.x + px * 6, 0, g.panel.w - px * 12, px * 16 };
	return g;
}
static SDL_Rect upd_item_rect(const UpdGeom* g, const UpdItem* it) {
	return it->slot == US_BACK ? g->pb.back : it->slot == US_MIDDLE ? g->pb.middle : it->slot == US_NEXT ? g->pb.next : g->row[it->slot];
}

/* the update's size and this version, for the header or the page */
static void upd_facts(const UpdateInfo* u, char* out, size_t n) {
#ifdef __ANDROID__
	snprintf(out, n, tr("RetroDS v%s is out (this is v%s). Update now to download it (%.1f MB) and install "
	         "it: Android asks you to confirm. Your games, saves, states and settings are kept."), u->version,
	         RETRODS_VERSION, u->size / 1048576.0);
#else
	snprintf(out, n, tr("RetroDS v%s is out (this is v%s). Update now to download it (%.1f MB) and restart "
	         "into it; your games, saves, states and settings are kept."), u->version, RETRODS_VERSION, u->size / 1048576.0);
#endif
}

/* What's new from y (a heading or a bullet point a line), cap high; draw false: measured only.
 * Returns the y under it. */
static int upd_notes(int scr, int x, int y, int w, int cap, const char* notes, bool draw) {
	char line[1600];
	for (const char* p = notes; *p;) {
		size_t len = strcspn(p, "\n");
		snprintf(line, sizeof(line), "%.*s", (int) len, p);
		p += len + (p[len] == '\n');
		bool bullet = !strncmp(line, "\xe2\x80\xa2", 3);
		bool heading = len && line[len - 1] == ':' && !bullet;
		int in = bullet ? cap * 3 / 4 : 0, face = heading ? TF_BOLD : TF_BODY;
		y += heading ? cap : cap / 4;
		if (draw) y = ui_font_wrap(scr, face, x + in, y, w - in, cap, line, heading ? C_TEXT : C_DIM);
		else y += ui_font_wrap_height(face, w - in, cap, line);
	}
	return y;
}

/* the progress while it downloads and installs, at y; returns the y under it */
static int upd_progress(int scr, const UpdateInfo* u, int x, int y, int w) {
	int px = (int) ui_px(scr);
	char line[300];
#ifdef __ANDROID__
	if (u->state == UPD_DONE) {
		/* Android's installer is asking; it closes RetroDS while it installs. What
		 * brings RetroDS back (#89): itself (Android 9 and older), a notification
		 * to tap, or the player (notifications not allowed) */
		const char* fmt = u->reopen == 0 ? N_("Confirm the update to v%s in Android's installer. Android closes RetroDS while it installs, "
		                                      "then RetroDS opens again by itself. If Android asks first, allow RetroDS to install apps.")
		                : u->reopen == 1 ? N_("Confirm the update to v%s in Android's installer. Android closes RetroDS while it installs. "
		                                      "When it's done, tap the notification to open RetroDS again. If Android asks first, allow "
		                                      "RetroDS to install apps.")
		                : N_("Confirm the update to v%s in Android's installer. Android closes RetroDS while it installs; open it "
		                     "again afterwards. If Android asks first, allow RetroDS to install apps.");
		snprintf(line, sizeof(line), tr(fmt), u->version);
		return ui_font_wrap(scr, TF_BODY, x, y, w, px * 9 / 2, line, C_TEXT) + px * 4;
	}
	const char* what = u->state == UPD_DOWNLOADING ? N_("Downloading") : N_("Installing");
#else
	const char* what = u->state == UPD_DOWNLOADING ? N_("Downloading") : u->state == UPD_INSTALLING ? N_("Installing") : N_("Installed");
#endif
	snprintf(line, sizeof(line), u->state == UPD_DONE ? tr("%s v%s. Restarting...") : "%s v%s...", tr(what), u->version);
	ui_font_text(scr, TF_BOLD, x, y + px * 3, px * 5, line, C_TEXT, -1);
	int pc = u->state == UPD_DOWNLOADING ? u->percent : 100;
	if (u->state == UPD_DOWNLOADING) {
		snprintf(line, sizeof(line), "%d%%", pc);
		ui_font_text(scr, TF_BOLD, x + w, y + px * 3, px * 5, line, C_DIM, 1);
	}
	SDL_Rect bar = { x, y + px * 9, w, px * 2 };
	ui_fill_round(scr, bar, (SDL_Color) { 60, 56, 84, 255 }, px);
	ui_fill_round(scr, (SDL_Rect) { bar.x, bar.y, bar.w * pc / 100, bar.h }, ui_accent_color(AC_SEL_MID), px);
	return bar.y + bar.h + px * 6;
}

/* What's new in area, scrolled: a bar down its right edge when there's more */
static void upd_scrolled_notes(int scr, SDL_Rect area, const char* lead, SDL_Color leadC, const char* notes, int cap) {
	int px = (int) ui_px(scr), w = area.w - px * 5;
	SDL_Rect clip = { screens[scr].rect.x + area.x, screens[scr].rect.y + area.y, area.w, area.h };
	ui_clip(scr, &clip);
	int from = area.y - scroll_at(&updScroll), y = from;
	if (lead) y = ui_font_wrap(scr, TF_BODY, area.x, y, w, cap, lead, leadC) + cap / 2;
	y = upd_notes(scr, area.x, y, w, cap, notes, true);
	ui_clip(scr, NULL);
	scroll_bounds(&updScroll, scr, (float) (y - from), (float) area.h, 0);
	if (updScroll.max > 0) {
		SDL_Rect track = { area.x + area.w - px * 2, area.y, px * 2, area.h };
		ui_fill_round(scr, track, (SDL_Color) { 60, 56, 84, 255 }, px);
		ui_fill_round(scr, scroll_thumb(&updScroll, track, px * 6), ui_value_color(false), px);
	}
}
static SDL_Rect updNotesArea = { 0, 0, 0, 0 }; /* where What's new was drawn, on updNotesScr (a drag there scrolls it) */
static int updNotesScr = -1;
static SDL_Rect updRowRect[2]; /* where the rows were drawn (a tap's) */

/* the page on the list's screen */
static void draw_updates(int scr, int sel) {
	UpdateInfo u;
	update_info(&u);
	UpdItem it[4];
	int n = update_items(&u, it);
	UpdGeom g = upd_geom(scr);
	int px = g.px;
	char lay = upd_layout();
	ui_dim(scr, 150); /* (enough of the list behind showing for the glass) */
	ui_panel(scr, g.panel, px * 4);
	char line[1600], title[64];
	snprintf(title, sizeof(title), "RetroDS v%s", u.version);
	if (upd_reading(&u)) {
		page_heading(scr, g.panel, title, GAME_ICON_SYSTEM);
		SDL_Rect area = g.text;
		if (u.state != UPD_AVAILABLE) area.y = upd_progress(scr, &u, area.x, area.y, area.w - px * 5), area.h = g.text.y + g.text.h - area.y;
		const char* lead = NULL;
		if (u.state == UPD_AVAILABLE) upd_facts(&u, line, sizeof(line)), lead = line;
#ifdef __ANDROID__
		/* (Android 13 and later, before its question about notifications: why it's asked, #89) */
		if (u.state == UPD_AVAILABLE && u.reopen == 2) {
			size_t l = lead ? strlen(line) : 0;
			snprintf(line + l, sizeof(line) - l, "%s%s", l ? " " : "", tr("Android closes RetroDS to install it. To be told when it's ready to open again, allow notifications when Android asks."));
			lead = line;
		}
#endif
		if (lay == 'c') {
			/* (What's new on the other screen: here only what to do) */
			if (lead) {
				int cap = px * 6, h = ui_font_wrap_height(TF_BODY, area.w, cap, lead);
				ui_font_wrap(scr, TF_BODY, area.x, area.y + (area.h - h) / 2, area.w, cap, lead, C_TEXT);
			}
		} else {
			upd_scrolled_notes(scr, area, lead, C_TEXT, u.notes, px * 9 / 2);
			updNotesArea = area, updNotesScr = scr;
		}
	} else {
		/* Settings > System > Updates: this version and the last check (on the header in a and c), the
		 * rows, what automatic checks do */
		page_heading(scr, g.panel, "Updates", GAME_ICON_SYSTEM);
		int y = g.text.y;
		if (lay == 'b') {
			snprintf(line, sizeof(line), tr("This is RetroDS v%s."), RETRODS_VERSION);
			if (u.state == UPD_CHECKING) snprintf(line + strlen(line), sizeof(line) - strlen(line), tr(" Checking for a new version..."));
			else if (u.state == UPD_LATEST) snprintf(line + strlen(line), sizeof(line) - strlen(line), tr(" It's the newest version."));
			y = ui_font_wrap(scr, TF_BODY, g.text.x, y, g.text.w, px * 9 / 2, line, C_TEXT) + px * 2;
			if (u.state == UPD_ERROR) y = ui_font_wrap(scr, TF_BODY, g.text.x, y, g.text.w, px * 4, u.error, C_GOLD) + px * 2;
		}
		y += px * 3;
		for (int i = 0; i < n; ++i) {
			if (it[i].slot >= US_BACK) continue;
			g.row[it[i].slot].y = y + it[i].slot * px * 18;
		}
		for (int i = 0; i < n; ++i) {
			if (it[i].slot >= US_BACK) continue;
			SDL_Rect r = g.row[it[i].slot];
			updRowRect[it[i].slot] = r;
			bool on = sel == i;
			if (it[i].slot == US_ROW0 && !on && sel != i + 1) page_row_line(scr, r);
			if (it[i].id == UB_AUTO) page_row(scr, r, upd_label(UB_AUTO, &u), u.autoOn ? N_("On") : N_("Off"), (SDL_Color) { 0 }, on, PAGE_STEP);
			else page_row(scr, r, upd_label(it[i].id, &u), NULL, (SDL_Color) { 0 }, on, PAGE_OPEN);
			y = r.y + r.h;
		}
		y += px * 6;
		if (u.lastCheck > 0 && lay == 'b') {
			time_t t = (time_t) u.lastCheck;
			char when[64];
			strftime(when, sizeof(when), "%e %B %Y, %H:%M", localtime(&t));
			snprintf(line, sizeof(line), tr("Last checked %s."), when[0] == ' ' ? when + 1 : when);
			y = ui_font_wrap(scr, TF_BODY, g.text.x, y, g.text.w, px * 4, line, C_DIM) + px * 3;
		}
		ui_font_wrap(scr, TF_BODY, g.text.x, y, g.text.w, px * 4,
		             "With automatic checks on, RetroDS looks for a new version each time the game list opens, and asks "
		             "before downloading anything. Updates come from the releases on github.com/iosue-iulianus/retro-ds.",
		             C_DIM);
	}
	/* the buttons: Back's place at the left, the middle, Next's at the right (lit); one with a key
	 * of its own has its glyph before its name, the two centred together */
	for (int i = 0; i < n; ++i) {
		if (it[i].slot < US_BACK) continue;
		SDL_Rect r = upd_item_rect(&g, &it[i]);
		bool lit = it[i].slot == US_NEXT;
		if (it[i].key < 0) {
			page_button(scr, r, tr(upd_label(it[i].id, &u)), sel == i, lit, false);
			continue;
		}
		ui_key(scr, r, px * 3, sel == i ? KEY_SEL : lit ? KEY_LIT : KEY_PLAIN);
		const char* label = tr(upd_label(it[i].id, &u));
		int d = px * 9, cap = px * 5, gw = draw_glyph(scr, it[i].key, 0, 0, d, 255, false), room = r.w - px * 6 - gw;
		int lw = ui_label_width(scr, cap, label);
		if (lw > room && lw > 0) cap = SDL_max(cap * room / lw, cap * 55 / 100), lw = ui_label_width(scr, cap, label);
		int x = r.x + (r.w - gw - lw) / 2, cy = r.y + r.h / 2;
		draw_glyph(scr, it[i].key, x, cy, d, 255, true);
		ui_label(scr, x + gw + lw / 2, cy, cap, label, lit && sel != i ? ui_ink_on(ui_key_mid(KEY_LIT)) : C_TEXT);
	}
}

/* the other screen: the brand header with the version (a, and c without What's new), What's new
 * large (c), or the list's art (b: draw_preview, by the caller) */
static void draw_updates_other(const Config* cfg, int scr) {
	UpdateInfo u;
	update_info(&u);
	int px = (int) ui_px(scr);
	char lay = upd_layout(), title[64], line[600], size[32] = "";
	if (lay == 'c' && upd_reading(&u)) {
		/* What's new across the screen, under the logo and its title */
		SDL_Rect r = screens[scr].rect;
		load_brand();
		ui_fill(scr, (SDL_Rect) { 0, 0, r.w, r.h }, ui_accent_color(AC_BG));
		draw_brand(scr, ui_theme_light() ? BRAND_LOGO_LIGHT : BRAND_LOGO, px * 12, px * 10, px * 18);
		snprintf(title, sizeof(title), tr("What's new in v%s"), u.version);
		ui_font_text(scr, TF_BOLD, r.w - px * 14, px * 19, px * 8, title, C_TEXT, 1);
		SDL_Rect area = { px * 16, px * 36, r.w - px * 32, glass_bar_top(scr) - px * 6 - px * 36 };
		upd_scrolled_notes(scr, area, NULL, C_TEXT, u.notes, px * 5);
		updNotesArea = area, updNotesScr = scr;
		draw_hint_pill(cfg, scr);
		return;
	}
	/* Settings > System > Updates: this version, the last check, on the brand header */
	{
		snprintf(title, sizeof(title), "RetroDS v%s", RETRODS_VERSION);
		line[0] = 0;
		if (u.state == UPD_CHECKING) snprintf(line, sizeof(line), "%s", tr("Checking for a new version..."));
		else if (u.state == UPD_LATEST) snprintf(line, sizeof(line), "%s", tr("It's the newest version."));
		else if (u.state == UPD_ERROR) snprintf(line, sizeof(line), "%s", u.error);
		if (u.lastCheck > 0) {
			time_t t = (time_t) u.lastCheck;
			char when[64];
			strftime(when, sizeof(when), "%e %B %Y, %H:%M", localtime(&t));
			size_t l = strlen(line);
			snprintf(line + l, sizeof(line) - l, l ? " " : "");
			l = strlen(line);
			snprintf(line + l, sizeof(line) - l, tr("Last checked %s."), when[0] == ' ' ? when + 1 : when);
		}
	}
	int y = draw_brand_header(scr, tr("Updates"), title);
	int x = px * 16, w = screens[scr].rect.w * 46 / 100 - x;
	if (size[0]) ui_font_text(scr, TF_BOLD, x, y + px * 3, px * 7, size, C_TEXT, -1), y += px * 12;
	if (line[0]) ui_font_wrap(scr, TF_BODY, x, y, w, px * 5, line, u.state == UPD_ERROR ? C_GOLD : C_DIM);
	draw_brand_header_icon(scr, -1);
	draw_hint_pill(cfg, scr);
}

/* the pill's hints for the page */
static void updates_hints(int sel) {
	UpdateInfo u;
	update_info(&u);
	UpdItem it[4];
	int n = update_items(&u, it);
	hints_begin();
	if (u.state == UPD_AVAILABLE) {
		if (updScroll.max > 0) hint(HK_DPAD, N_("Scroll"));
		hint(HK_A, N_("Update now")), hint(HK_B, N_("Later")), hint(HK_X, N_("Skip"));
	} else if (u.state == UPD_DOWNLOADING) {
		hint(HK_B, "Cancel");
	} else if (n) {
		hint(HK_A, sel >= 0 && sel < n && it[sel].id == UB_AUTO ? N_("Change") : N_("Choose"));
		hint(HK_B, "Back");
	}
}

static int updHeld[2]; /* the D-pad's Up and Down held, in turns (scrolling repeats) */

/* One step of the Updates page; false once it's closed. */
static bool updates_input(int ls) {
	UpdateInfo u;
	update_info(&u);
	UpdItem it[4];
	int n = update_items(&u, it);
	bool reading = upd_reading(&u); /* (What's new: the D-pad scrolls it, each button has its key) */
	if (reading) updatesSel = -1;
	else if (updatesSel < 0 || updatesSel >= n) updatesSel = 0;
	int act = -1, px = (int) ui_px(ls);
	for (int k = 0; k < 2; ++k) {
		updHeld[k] = btnNow[k ? B_DOWN : B_UP] ? updHeld[k] + 1 : 0;
		bool step = updHeld[k] == 1 || (updHeld[k] > 15 && updHeld[k] % 3 == 0);
		if (!step) continue;
		if (reading) {
			float was = scroll_target(&updScroll);
			scroll_to(&updScroll, was + (float) ((k ? 1 : -1) * px * 14));
			if (scroll_target(&updScroll) != was) fprintf(stderr, "updates: What's new scrolled to %d of %d (D-pad)\n", (int) scroll_target(&updScroll), (int) updScroll.max);
		}
		else if (n && updHeld[k] == 1) updatesSel = (updatesSel + (k ? 1 : n - 1)) % n;
	}
	if (!reading && (btn_pressed(B_LEFT) || btn_pressed(B_RIGHT)) && n && it[updatesSel].id == UB_AUTO) act = UB_AUTO;
	if (!reading && (btn_pressed(B_A) || btn_pressed(B_START)) && n) act = it[updatesSel].id;
	/* the buttons with keys of their own: A Update now, X Skip this version (B below) */
	for (int i = 0; reading && i < n; ++i) {
		if ((it[i].key == HK_A && (btn_pressed(B_A) || btn_pressed(B_START))) || (it[i].key == HK_X && btn_pressed(B_X))) act = it[i].id;
	}
	if (btn_pressed(B_B) || btn_released(B_HOME)) {
		act = u.state == UPD_DOWNLOADING ? UB_CANCEL : u.state == UPD_AVAILABLE ? UB_LATER
		    : u.state == UPD_INSTALLING ? -1
#ifndef __ANDROID__
		    : u.state == UPD_DONE ? -1
#endif
		    : UB_BACK;
	}
	Pointer p;
	while (ui_next_pointer(&p)) {
		SDL_Point pt = { p.x, p.y };
		/* a drag on What's new scrolls it, as the game list does */
		if (p.kind == 2) scroll_up(&updScroll, p.y);
		if (p.kind == 3) scroll_move(&updScroll, p.y);
		if (p.kind != 1) continue;
		if (p.screen == updNotesScr && SDL_PointInRect(&pt, &updNotesArea)) scroll_down(&updScroll, p.y);
		if (p.screen != ls) continue;
		UpdGeom g = upd_geom(ls);
		for (int i = 0; i < n; ++i) {
			SDL_Rect r = upd_item_rect(&g, &it[i]);
			if (it[i].slot < US_BACK) r = updRowRect[it[i].slot]; /* (the rows: where draw_updates put them) */
			if (SDL_PointInRect(&pt, &r)) updatesSel = i, act = it[i].id;
		}
	}
	if (act >= 0) {
		static const char* const names[] = { "Check now", "Automatic checks", "Back", "Update now", "Later", "Skip this version", "Cancel" };
		fprintf(stderr, "updates: %s\n", names[act]);
	}
	switch (act) {
	case UB_CHECK: update_check_now(); break;
	case UB_AUTO: update_set_auto(!u.autoOn); haptics_tick(); break;
	case UB_UPDATE: update_install(); updatesSel = 0; break;
	case UB_SKIP: update_skip(); return false;
	case UB_CANCEL: update_cancel(); updatesSel = 0; break;
	case UB_LATER:
	case UB_BACK: return false;
	default: break;
	}
	return true;
}
#endif

/* "Preparing games" over a dimmed screen, with a progress bar. */
/* Starting a game whose logo (or map border) isn't ready yet: only its
 * own are made first (and the one already under way finished), the rest
 * wait until the game list is back. */
static void draw_wait(int scr, const char* name) {
	SDL_Rect r = screens[scr].rect;
	float px = ui_px(scr);
	ui_dim(scr, 235);
	int cy = r.h / 2;
	ui_label(scr, r.w / 2, cy - px * 14, px * 6, "Preparing the game...", C_TEXT);
	char line[200];
	fit_text(line, sizeof(line), TF_BODY, px * 4, name, r.w - px * 16);
	ui_font_text(scr, TF_BODY, r.w / 2, cy + px * 2, px * 4, line, C_DIM, 0);
	ui_font_text(scr, TF_BODY, r.w / 2, cy + px * 14, px * 4, "First run only. B: back", C_DIM, 0);
}

/* The logos (and map borders) still to make, in the order they'll be seen:
 * the selected game's first, then the others on screen, top to bottom */
static void prioritise(int scr, int sel, int scroll) {
	ListGeom g = list_geom(scr);
	SDL_Rect r = screens[scr].rect;
	for (int i = tabAt + nTab - 1; i >= tabAt; --i) {
		SDL_Rect t = tile_rect(&g, i, scroll);
		if (i != sel && t.y + t.h > g.headerH && t.y < r.h) logo_front(games[i].code, false); /* (under the dock too, #140) */
		(void) r;
	}
	if (sel >= 0 && sel < nGames) logo_front(games[sel].code, false);
}

static int clamp_scroll(int scr, int scroll) {
	ListGeom g = list_geom(scr);
	int rows = (nTab + g.cols - 1) / g.cols;
	int max = g.m * 2 + rows * g.rowH - g.gap - g.listH;
	if (max < 0) max = 0;
	return scroll < 0 ? 0 : scroll > max ? max : scroll;
}

static int keep_visible(int scr, int sel, int scroll) {
	ListGeom g = list_geom(scr);
	int top = ((sel - tabAt) / g.cols) * g.rowH;
	if (top < scroll) scroll = top;
	if (top + g.tileH + g.m * 2 > scroll + g.listH) scroll = top + g.tileH + g.m * 2 - g.listH;
	return clamp_scroll(scr, scroll);
}

/* The list made again (a folder, or Games shown, changed): the game chosen stays chosen, and its
 * tab lit, where they're still there */
static void list_again(Config* cfg, int ls, int* sel, int* scroll) {
	tab_keep(*sel, *scroll);
	int console = *sel >= 0 && *sel < nGames ? games[*sel].console : -1;
	free_thumbs();
	free_tiles();
	scan(cfg);
	thumbs_forget();
	if (console >= 0) {
		/* (by its console: a shared tab may have split) */
		char path[sizeof(tabKept[0].game)];
		snprintf(path, sizeof(path), "%s", tabKept[tab_lead(tab)].game);
		int t = console_tab(tabs, nTabs, console);
		if (t >= 0 && t != tab) tab_light(t), snprintf(tabKept[tab_lead(tab)].game, sizeof(path), "%s", path);
	}
	*sel = tab_game();
	*scroll = *sel > tabAt ? keep_visible(ls, *sel, 0) : 0;
}

/* another tab (#194): each remembers its game, and where it was scrolled */
static void tab_go(const Config* cfg, int ls, int t, int* sel, int* scroll) {
	if (t == tab || nTabs < 2) return;
	tab_keep(*sel, *scroll);
	tab_light(t);
	*sel = tab_game();
	*scroll = *sel >= 0 ? keep_visible(ls, *sel, clamp_scroll(ls, tabKept[tab_lead(tab)].scroll)) : 0;
	scroll_set(&listScroll, (float) *scroll);
	tabs_write(cfg);
	fprintf(stderr, "library: the tab %s, %d of %d: %d game(s), %s chosen\n", tabs[tab].name, tab + 1, nTabs, nTab, *sel >= 0 ? games[*sel].name : "none");
}

/* a letter's first game chosen, at the top of the list */
static void letter_go(int ls, int k, int* sel) {
	if (*sel == letters[k].game) return;
	ListGeom g = list_geom(ls);
	*sel = letters[k].game;
	scroll_to(&listScroll, (float) ((*sel - tabAt) / g.cols * g.rowH));
}

/* the D-pad's: game sel glides into view (the list's place now: where it's got to) */
static int glide_visible(int scr, int sel) {
	ListGeom g = list_geom(scr);
	int top = ((sel - tabAt) / g.cols) * g.rowH;
	scroll_show(&listScroll, (float) top, (float) (top + g.tileH + g.m * 2));
	return scroll_at(&listScroll);
}

/* For a test script's picture of the list: where the selected game and
 * the last row are against the dock (#140: the list runs under it, the
 * selected game is kept above it, the last row can be scrolled above it) */
static void list_shot_note(int scr, int sel, int scroll) {
	ListGeom g = list_geom(scr);
	SDL_Rect last = tile_rect(&g, tabAt + nTab - 1, scroll);
	SDL_Rect s = tile_rect(&g, sel >= 0 && sel < nGames ? sel : tabAt, scroll);
	int max = clamp_scroll(scr, 1 << 30);
	SDL_Rect pl = dock_pill(scr).pill, rb = last_round_button(scr);
	fprintf(stderr, "list: the dock's round buttons end at %d, its pill starts at %d (%s)\n", rb.x + rb.w, pl.x, rb.x + rb.w < pl.x ? "apart" : "TOUCHING");
	fprintf(stderr, "list: %s, game %d of %d selected (y %d to %d, %s the dock), the last row's end %d (%s the dock), the dock's top %d (its pill %d,%d %dx%d), scrolled %d of %d%s%s%s\n",
	        listMode ? "names" : "grid", sel - tabAt + 1, nTab, s.y, s.y + s.h, s.y + s.h <= g.dockTop ? "above" : "under", last.y + last.h,
	        last.y + last.h <= g.dockTop ? "above" : "under", g.dockTop, pl.x, pl.y, pl.w, pl.h, scroll, max, dockSel >= 0 ? ", the dock chosen" : "",
	        tab_bar() ? ", tab " : "", tab_bar() ? tabs[tab].name : "");
	if (g.railW) fprintf(stderr, "list: %d letters down the side, %s lit\n", nLetters, letters[letter_at(sel)].s);
}

/* Y on the game list (or a tap on the top screen): SteamGridDB's picker for
 * the selected game; with SteamGridDB on but no key yet, Settings > Integrations,
 * where the key's row is (#90) */
static bool open_art_picker(const Config* cfg, int sel) {
	if (!cfg->sgdbOn || sel < 0 || sel >= nGames) return false;
	if (!sgdb_has_key()) return false;
	char q[256];
	art_query(sel, q, sizeof(q));
	sgdb_picker_open(cfg, games[sel].code, games[sel].name, q);
	return true;
}

/* ---- The setup (#81; docs/MENUS.md, The setup): a short guide on RetroDS's
 * first start, one step a page: the page on the list's screen (its words,
 * its rows, Back, Skip setup and Next), its picture on the other (the
 * owner's picks, Dec 13, 2026: the brand header, the step's icon on a key of
 * the player's Color). Each row is the real setting (settingsTable's rows,
 * written as Settings writes them) or the same action as Settings', so
 * nothing is set twice. Every step can be skipped, the whole setup too; it's
 * run again from Settings > System > Setup. Between steps the page slides and
 * the picture fades; Done ends with the band across both screens. */
enum { SU_FILES, SU_WELCOME, SU_THEME, SU_GAMES, SU_SCREEN, SU_SUPPORTED, SU_PAUSE, SU_CLIPS, SU_SGDB, SU_RA, SU_UPDATES, SU_DONE, SU_COUNT };
enum { SUP_ICON, SUP_SCREENS, SUP_PAUSE };
enum { SU_ROWS = 5 }; /* the most rows a step has (Your games) */
typedef struct {
	const char* title;
	const char* text;    /* what it's for */
	const char* keys[SU_ROWS]; /* its rows: settings, or actions "@..." */
	const char* after;   /* under the rows: where it is later */
	int pic;             /* the other screen's picture: the icon on a key, or the step's own */
	int icon;            /* game_page_icon's (-1: the RetroDS logo) */
} SetupStep;
static const SetupStep setupSteps[SU_COUNT] = {
	{ N_("Your files"), /* (Android, until All files access is allowed: the launcher's dialog, in the setup's look; the owner, Dec 13, 2026) */
	  N_("RetroDS reads your games from your ROM folders and keeps its save states, BIOS, cheats and game logos in a RetroDS folder on your storage (screenshots and clips go in Pictures/RetroDS). Android calls this All files access."),
	  { NULL }, N_("Without it, RetroDS keeps them in its own folder, and Android deletes that folder, save states included, when RetroDS is uninstalled."), SUP_ICON, GAME_ICON_SYSTEM },
	{ N_("Welcome to RetroDS"),
	  N_("A few steps set RetroDS up for you: each can be skipped, and so can the whole setup."),
	  { NULL }, N_("Run it again any time: Settings > System > Setup."), SUP_ICON, -1 },
	{ N_("Your look"),
	  N_("Dark or light, and the color for what's selected. The rest of the setup is in your look."),
	  { "theme", "accent" }, N_("Later: Settings > Look and Feel > Theme."), SUP_ICON, 2 },
	{ N_("Your games"),
#ifdef __ANDROID__
	  N_("Choose the folders your games are in. Super Nintendo games: .sfc or .smc. PlayStation games: .cue and .bin, .chd or .pbp. Dreamcast games: .gdi or .chd. Xbox games: .xiso or .iso."),
	  { "@su_snes", "@su_psx", "@su_dc", "rom_dir_xbox", "@su_bios" }, N_("Later: Settings > System > Folders."), SUP_ICON, 0 },
#else
	  N_("The folders your games are in. Super Nintendo games: .sfc or .smc. PlayStation games: .cue and .bin, .chd or .pbp. Dreamcast games: .gdi or .chd. Xbox games: .xiso or .iso."),
	  { "@su_snes", "@su_psx", "@su_dc", "rom_dir_xbox", "@su_bios" }, NULL, SUP_ICON, 0 }, /* (no words on where they're set here: the owner, Dec 14, 2026) */
#endif
	{ N_("The game's screen"),
	  N_("RetroDS picked the bottom screen for the game: its picture is biggest there. The second screen goes on the other one."), /* (setup_text: the top, or the player's) */
	  { "swap" }, N_("One game on the other screen: its pause menu, Screens. Later: Settings > Dual Screens."), SUP_SCREENS, 1 },
	{ N_("Supported Games"), /* (the owner's words, Dec 13, 2026; its page lists them: setup_supported_list) */
	  N_("Supported games have a second screen drawn from the games own art, there to touch. The list is in Help -> Supported games."),
	  { "show_all" }, NULL, SUP_ICON, 0 },
	{ N_("The pause menu"),
#ifdef __ANDROID__
	  N_("In a game, tap the game screen or press Back: save and load states, settings for one game or all of them, cheats, screenshots and clips."),
#else
	  N_("In a game, tap the game screen or press Home: save and load states, settings for one game or all of them, cheats and screenshots."),
#endif
	  { "pause_menu" }, N_("Later: Settings > Look and Feel > Menus."), SUP_PAUSE, 3 },
	{ N_("Video clips"),
	  N_("RetroDS can keep the last moments of play, both screens and the sound. In a game, the pause menu's Save clip saves them to Pictures/RetroDS."),
	  { "clip_seconds", "clip_fps" }, N_("Later: Settings > Speed and Sound."), SUP_ICON, 4 },
	{ N_("Game art"),
	  N_("SteamGridDB gives each game a picture, a logo and art for the game list. It needs your own key, free: sign in at steamgriddb.com, then your profile > Preferences > API. LaunchBox has the printed disc or cartridge label of each game, for its start animation: no key needed."),
	  { "steamgriddb", "@su_sgdb_site", "@sgdb_key", "launchbox" }, N_("Later: Settings > Integrations."), SUP_ICON, GAME_ICON_INTEGRATIONS },
	{ N_("Achievements"),
	  N_("Sign in to RetroAchievements to earn achievements as you play. RetroDS plays in casual mode: save states and rewind still work."),
	  { "@ra" }, N_("Later: Settings > Integrations > RetroAchievements."), SUP_ICON, GAME_ICON_INTEGRATIONS },
	{ N_("Updates"),
	  N_("RetroDS looks for a new version when the game list opens, and installs it from Settings > System > Updates. Your saves and states stay through an update."),
#ifdef __ANDROID__
	  { "@su_updates" }, N_("Never uninstall RetroDS to fix something: Android deletes the states kept in the app's own folder with it."), SUP_ICON, GAME_ICON_SYSTEM },
#else
	  { "@su_updates" }, N_("Your saves and states are kept in RetroDS's folders, which an update doesn't touch."), SUP_ICON, GAME_ICON_SYSTEM },
#endif
	{ N_("All set"),
	  N_("Help is SELECT on the game list: how RetroDS works, and the supported games. Settings is START."),
	  { NULL }, N_("Run the setup again any time: Settings > System > Setup."), SUP_ICON, -1 },
};
static bool setupOpen;
static bool suDone;           /* closed with Done (the band wipes to the list), not Skip setup */
static int setupStep, setupSel; /* setupSel: a row, or (the rows' count +) 0 Next, 1 Skip setup, 2 Back */
static bool suPickedBottom;   /* the game's screen RetroDS picked (layout_screens), as the setup opened */
static bool suSwapChosen;     /* the player had chosen it before (Settings or a setup before) */
static char suMsg[300];       /* what a row just did (a folder chosen, the BIOS looked at again) */
static bool suMsgOk;
static int suBios = -1;       /* the PlayStation BIOS: -1 not looked at, 0 not there, 1 the right one, 2 another dump */
static bool suGamesChanged;   /* a ROM folder chosen: the list made again */

/* a step this device has: clips on Android (with an encoder), the game's screen with two screens */
/* setup_files_test: Your files shown as if access weren't allowed (the tests, a Duo run) */
static bool setup_files_test(void) {
	return suCfg && suCfg->setupFilesTest;
}
static bool setup_step_shown(int step) {
#ifdef __ANDROID__
	if (step == SU_FILES) return !android_files_allowed() || setup_files_test();
#else
	if (step == SU_FILES) return setup_files_test(); /* (the tests: Android's page on the PC) */
#endif
	if (step == SU_CLIPS) return clip_available();
	if (step == SU_SCREEN) return nScreens > 1;
	return true;
}
/* the next shown step from step, dir +1 or -1 (step itself if none) */
static int setup_step_from(int step, int dir) {
	for (int s = step + dir; s >= 0 && s < SU_COUNT; s += dir)
		if (setup_step_shown(s)) return s;
	return step;
}
/* how many steps are shown, and where step is among them */
static int setup_shown(int step, int* at) {
	int n = 0;
	for (int s = 0; s < SU_COUNT; ++s) {
		if (!setup_step_shown(s)) continue;
		if (s == step) *at = n;
		++n;
	}
	return n;
}
/* Your files (the owner's pick, Dec 13, 2026): Allow the page's main button (Next's place, lit),
 * Not now in Skip setup's place */
static bool setup_files_b(void) {
	return setupStep == SU_FILES;
}
/* a step's words (the game's screen: the one RetroDS picked on this device, or the player's) */
static const char* setup_text(int step) {
	if (step == SU_SCREEN && suSwapChosen)
		return suPickedBottom ? tr(N_("You chose the bottom screen for the game. The second screen goes on the other one."))
		                      : tr(N_("You chose the top screen for the game. The second screen goes on the other one."));
	if (step == SU_SCREEN && !suPickedBottom)
		return tr(N_("RetroDS picked the top screen for the game: its picture is biggest there. The second screen goes on the other one."));
	return tr(setupSteps[step].text);
}
static int setup_rows(int step, const Setting** out, const char** ids) {
	return keys_rows(setupSteps[step].keys, SU_ROWS, out, ids);
}

/* The PlayStation BIOS RetroDS looks for (scph5501.bin in its bios folder): there, and the
 * right dump by its MD5 (system.c's), as the core would use it */
static int setup_bios_check(void) {
	const System* sys = system_get(SYS_PSX);
	char path[1200];
	if (!emu_bios_present(sys, path, sizeof(path))) return 0;
	FILE* f = fopen(path, "rb");
	if (!f) return 0;
	md5_state_t st;
	md5_init(&st);
	unsigned char buf[65536];
	size_t n;
	while ((n = fread(buf, 1, sizeof(buf), f)) > 0) md5_append(&st, buf, (int) n);
	fclose(f);
	unsigned char d[16];
	md5_finish(&st, d);
	char hex[33];
	for (int i = 0; i < 16; ++i) snprintf(hex + i * 2, 3, "%02x", d[i]);
	bool right = sys->biosMd5 && !strcmp(hex, sys->biosMd5);
	fprintf(stderr, "setup: the BIOS %s is %s\n", path, right ? "the right one" : "another dump");
	return right ? 1 : 2;
}

/* the setup's own rows: their labels, values and why one can't be used */
static const char* setup_action_label(const char* id) {
	if (!strcmp(id, "@su_snes")) return N_("Super Nintendo games");
	if (!strcmp(id, "@su_psx")) return N_("PlayStation games");
	if (!strcmp(id, "@su_dc")) return N_("Dreamcast games");
	if (!strcmp(id, "@su_bios")) return N_("PlayStation BIOS");
	if (!strcmp(id, "@su_sgdb_site")) return N_("Open steamgriddb.com");
	if (!strcmp(id, "@su_updates")) return N_("Updates");
	return NULL;
}
static const char* setup_action_value(const char* id) {
	static char v[3][120];
	const Config* cfg = suCfg;
	if (!cfg) return NULL;
	if (!strcmp(id, "@su_snes") || !strcmp(id, "@su_psx") || !strcmp(id, "@su_dc")) {
		int which = !strcmp(id, "@su_snes") ? 0 : !strcmp(id, "@su_psx") ? 1 : 2;
		const char* d = which == 0 ? cfg->romDir : which == 1 ? cfg->psxDir : cfg->dcDir;
		if (!d[0]) return which ? N_("Beside the Super Nintendo's") : N_("Not chosen");
		const char* t = strrchr(d, '/');
		char* out = v[which];
		snprintf(out, sizeof(v[0]), "%.*s", (int) sizeof(v[0]) - 1, t && t[1] ? t + 1 : d);
		return out;
	}
	if (!strcmp(id, "@su_bios")) return suBios == 1 ? N_("Found") : suBios == 2 ? N_("Another dump") : N_("Not found");
	if (!strcmp(id, "@su_updates")) return N_("Check now");
	return NULL;
}
static const char* setup_action_off(const char* id) {
#ifndef __ANDROID__
	if (!strcmp(id, "@su_snes") || !strcmp(id, "@su_psx") || !strcmp(id, "@su_dc")) return N_("Can't be changed here");
#endif
#ifndef RETRODS_UPDATES
	if (!strcmp(id, "@su_updates")) return N_("Updates come with RetroDS's releases");
#endif
	(void) id;
	return NULL;
}

/* a web page in the browser: Android's (an intent), or xdg-open's on Linux */
static bool open_url(const char* url) {
	fprintf(stderr, "setup: opening %s\n", url);
#ifdef __ANDROID__
	return android_open_url(url);
#else
	if (ui_scripted()) return true; /* (a test: nothing opened) */
	pid_t pid;
	char* argv[] = { "xdg-open", (char*) url, NULL };
	extern char** environ;
	return posix_spawnp(&pid, "xdg-open", NULL, NULL, argv, environ) == 0;
#endif
}

/* a row that can't be used now: greyed out, passed over */
static bool setup_row_off(const Config* cfg, const Setting* st, const char* id) {
	return st ? set_row_off(cfg, id) != NULL : setup_action_off(id) != NULL;
}

/* A row used: a setting stepped (dir), or the row's action. The game's screen is kept
 * only once it's other than RetroDS's pick: back to the pick, it's the pick again (a game
 * that wants the other screen, Final Fantasy VI, keeps it; FF6-6). */
static void setup_use(Config* cfg, const Setting* st, const char* id, int dir) {
	if (st && st->field == SF_DIR) {
		/* the Xbox games' folder: Android's folder picker, as the other two (kept for RetroDX, #128) */
		if (dir < 0 || set_row_off(cfg, st->key)) return;
#ifdef __ANDROID__
		pick_folder(cfg, PICK_XBOX, BW_SETUP);
#endif
		return;
	}
	if (st && !strcmp(st->key, "swap") && !suSwapChosen) {
		if (!config_setting_step(cfg, st, dir)) return;
		if (cfg->swap == suPickedBottom) {
			char path[1100];
			const char* keys[1] = { "swap" };
			snprintf(path, sizeof(path), "%s/prefs.cfg", cfg->stateDir);
			config_kv_remove(path, 1, keys);
			cfg->swapChosen = false;
			haptics_tick();
			fprintf(stderr, "setup: the game's screen is RetroDS's pick again\n");
		} else {
			cfg->swapChosen = true;
			setting_changed(cfg, st);
		}
		return;
	}
	if (st) {
		pane_use(cfg, st, id, dir);
		return;
	}
	if (dir < 0 || setup_action_off(id)) return;
	suMsg[0] = 0;
	if (!strcmp(id, "@su_snes") || !strcmp(id, "@su_psx") || !strcmp(id, "@su_dc")) {
#ifdef __ANDROID__
		pick_folder(cfg, !strcmp(id, "@su_snes") ? PICK_ROMS : !strcmp(id, "@su_psx") ? PICK_PSX : PICK_DC, BW_SETUP);
#endif
	} else if (!strcmp(id, "@su_files")) {
#ifdef __ANDROID__
		if (!android_files_ask()) snprintf(suMsg, sizeof(suMsg), "%s", tr("Couldn't open Android's settings: allow All files access for RetroDS there.")), suMsgOk = false;
#endif
	} else if (!strcmp(id, "@su_bios")) {
		suBios = setup_bios_check();
		snprintf(suMsg, sizeof(suMsg), "%s", suBios ? tr("Looked again.") : tr("Still not found."));
		suMsgOk = suBios == 1;
	} else if (!strcmp(id, "@su_sgdb_site")) {
		const char* url = "https://www.steamgriddb.com/profile/preferences/api";
		bool ok = open_url(url);
		snprintf(suMsg, sizeof(suMsg), "%s", ok ? tr("Opened in the browser: sign in, then copy your key.") : tr("Couldn't open the browser: steamgriddb.com, your profile > Preferences > API."));
		suMsgOk = ok;
	} else if (!strcmp(id, "@su_updates")) {
#ifdef RETRODS_UPDATES
		updates_open(false);
#endif
	} else {
		page_action(cfg, id); /* (SteamGridDB's key, RetroAchievements' sign-in: Integrations' own) */
	}
}

/* the page's parts' places */
typedef struct {
	SDL_Rect panel, next, skip, back;
	int textY, x, w; /* the words, from textY */
	int px;
} SetupGeom;
static SetupGeom setup_geom(int scr) {
	SetupGeom g;
	int px = (int) ui_px(scr);
	g.px = px;
	g.panel = set_panel(scr);
	SDL_Rect p = g.panel;
	int h = px * BACK_H, y = p.y + p.h - px * 5 - h, gap = px * 3;
	g.back = (SDL_Rect) { p.x + px * 6, y, px * BACK_W, h };
	g.next = (SDL_Rect) { p.x + p.w - px * 6 - px * 52, y, px * 52, h };
	int sx = g.back.x + g.back.w + gap;
	g.skip = (SDL_Rect) { sx, y, g.next.x - gap - sx, h };
	g.textY = p.y + px * 27;
	g.x = p.x + px * 10;
	g.w = p.w - px * 20;
	return g;
}
/* Your games' lines under its rows: what the BIOS check found, and what the Xbox folder is for */
static const char* setup_bios_line(void) {
	return suBios == 1 ? tr("PlayStation BIOS found: scph5501.bin, the right one.")
	     : suBios == 2 ? tr("A scph5501.bin is there, but not the dump RetroDS is tested with: games may not start.")
	                   : tr("PlayStation games need their BIOS: put scph5501.bin in RetroDS/bios.");
}
static const char* setup_xbox_line(void) {
	return tr(N_("Xbox: RetroDS passes the folder to RetroDX, which sets up and starts NFL 2K5."));
}
/* The room kept under a step's rows for what's said there, as tall as this language sets it:
 * where it's set later, and on Your games the BIOS's line and the Xbox folder's (kept whichever
 * row is chosen: the rows shown don't change with the selection). What a row just did has no
 * room of its own: "Later" gives way to it where both don't fit (draw_setup). */
static int setup_notes_h(const SetupGeom* g, int step) {
	int px = g->px, cap = px * 4;
	int h = 0;
	if (step == SU_GAMES) {
		h += ui_font_wrap_height(TF_BODY, g->w, cap, setup_bios_line()) + px * 3;
		/* (the Xbox folder's line only where its row can be chosen: not on the PC) */
		if (suCfg && !set_row_off(suCfg, "rom_dir_xbox")) h += ui_font_wrap_height(TF_BODY, g->w, cap, setup_xbox_line()) + px * 3;
	}
	if (setupSteps[step].after) h += ui_font_wrap_height(TF_BODY, g->w, cap, tr(setupSteps[step].after));
	return h;
}
/* the s-th row shown, from y0: 16 tall and 2 apart */
static SDL_Rect setup_row(const SetupGeom* g, int y0, int s) {
	return (SDL_Rect) { g->panel.x + g->px * 6, y0 + s * (g->px * 18), g->panel.w - g->px * 12, g->px * 16 };
}
/* Where a step's rows don't all fit over their notes, they scroll, as Settings' (the owner,
 * Dec 27, 2026, #196: Your games' five on the Duo's bottom screen) */
static Scroll suScroll = { .name = "the setup's rows" };
static int suFromAt;         /* the step left's place, while the page slides */
static int suPressRow = -1;  /* the row a finger came down on, used when it's let go there (a drag scrolls instead) */
/* the rows shown at once */
static int setup_nvis(const SetupGeom* g, int y0, int n) {
	int px = g->px, room = g->back.y - px * 3 - setup_notes_h(g, setupStep) - px * 4 - y0 + px * 2;
	return SDL_min(n, SDL_max(1, room / (px * 18)));
}
/* the chosen row kept on screen (a button, after the rows, needs none) */
static ScrollRows setup_rows_at(const SetupGeom* g, int scr, int y0, int n, int nv) {
	return (ScrollRows) { scr, setup_row(g, y0, 0), g->px * 18, n, nv };
}
static void setup_scroll(const ScrollRows* r) {
	int was = (int) scroll_target(&suScroll);
	scroll_row_show(&suScroll, r, setupSel);
	int top = (int) scroll_target(&suScroll) / r->pitch;
	if ((int) scroll_target(&suScroll) != was) fprintf(stderr, "setup: rows %d to %d of %d shown\n", top + 1, top + r->shown, r->n);
}
/* where the rows start: under the words */
static int setup_rows_y(const SetupGeom* g, int step) {
	return g->textY + ui_font_wrap_height(TF_BODY, g->w, g->px * 9 / 2, setup_text(step)) + g->px * 6;
}

/* the steps as dots: those done and this one in the player's Color */
static void draw_setup_dots(int scr, int x, int y, int step, int px, bool centred) {
	int at = 0, n = setup_shown(step, &at), d = px * 2, gap = px * 3, w = n * d + (n - 1) * gap;
	if (centred) x -= w / 2;
	for (int i = 0; i < n; ++i)
		ui_fill_round(scr, (SDL_Rect) { x + i * (d + gap), y, d, d }, i <= at ? ui_accent_color(AC_SEL_MID) : (SDL_Color) { 90, 88, 110, 255 }, d / 2);
}

/* the pause menu's picture, in the layout set and the theme's light or dark (Look and Feel's) */
static void draw_setup_pause_pic(const Config* cfg, int scr, SDL_Rect area) {
	bool light = ui_theme_light();
	int id = pause_gallery(cfg) ? (light ? MENU_PIC_GALLERY_LIGHT : MENU_PIC_GALLERY_DARK) : (light ? MENU_PIC_COMPACT_LIGHT : MENU_PIC_COMPACT_DARK);
	if (!menuPicTex[id][0] && !menuPicTex[id][1]) ui_load_png(menuImages[id].png, menuImages[id].size, menuPicTex[id], &menuPicW, &menuPicH);
	int h = SDL_min(area.h, area.w * menuPicH / SDL_max(1, menuPicW)), w = h * menuPicW / SDL_max(1, menuPicH);
	SDL_Rect pic = { area.x + (area.w - w) / 2, area.y + (area.h - h) / 2, w, h };
	ui_image(scr, menuPicTex[id], menuPicW, menuPicH, "stretch", &pic);
}

static void draw_setup(const Config* cfg, int scr) {
	suCfg = cfg;
	SetupGeom g = setup_geom(scr);
	int px = g.px;
	SDL_Rect p = g.panel;
	const SetupStep* s = &setupSteps[setupStep];
	ui_dim(scr, 150);
	ui_panel(scr, p, px * 4);
	draw_set_heading(scr, p, tr(s->title), -1);
	draw_setup_dots(scr, p.x + p.w / 2, p.y + px * 20, setupStep, px, true);
	ui_font_wrap(scr, TF_BODY, g.x, g.textY, g.w, px * 9 / 2, setup_text(setupStep), C_TEXT);
	const Setting* rows[SU_ROWS];
	const char* ids[SU_ROWS];
	int n = setup_rows(setupStep, rows, ids), y0 = setup_rows_y(&g, setupStep), nv = setup_nvis(&g, y0, n);
	ScrollRows sr = setup_rows_at(&g, scr, y0, n, nv);
	scroll_rows(&suScroll, &sr);
	scroll_rows_clip(&suScroll, &sr, true);
	for (int i = 0; i < n; ++i) {
		if (!scroll_row_seen(&suScroll, &sr, i)) continue;
		SDL_Rect r = scroll_row(&suScroll, &sr, i);
		bool sel = setupSel == i;
		if (scroll_row_seen(&suScroll, &sr, i + 1) && !sel && setupSel != i + 1) ui_group_line(scr, r.x + px * 6, r.y + r.h + px, r.w - px * 12);
		if (sel) ui_key(scr, r, px * 3, KEY_SEL);
		draw_set_row(cfg, scr, r, rows[i], ids[i], sel);
	}
	scroll_rows_clip(&suScroll, &sr, false);
	scroll_rows_bar(&suScroll, &sr, p.x + p.w - px * 4, px * 2); /* (more rows than fit: down the panel's right edge, as Settings') */
	int y = n ? setup_row(&g, y0, nv - 1).y + px * 22 : y0;
	/* under the rows: the BIOS (Your games), what a row just did, the chosen row's own note
	 * (the key's, the sign-in's), then where it is later */
	if (setupStep == SU_GAMES) {
		y = ui_font_wrap(scr, TF_BODY, g.x, y, g.w, px * 4, setup_bios_line(), suBios == 1 ? C_GOLD : C_TEXT) + px * 3;
		/* the Xbox folder (Beta): what it's for, in one line, no date (the owner, Dec 13, 2026, #128),
		 * while its row is the one chosen (the owner, Dec 14, 2026) */
		if (setupSel < n && rows[setupSel] && !strcmp(rows[setupSel]->key, "rom_dir_xbox"))
			y = ui_font_wrap(scr, TF_BODY, g.x, y, g.w, px * 4, setup_xbox_line(), C_DIM) + px * 3;
	}
	if (setupSel < n && !rows[setupSel]) {
		const char* t1 = NULL, * t2 = NULL;
		char problem[400];
		if (!strcmp(ids[setupSel], "@sgdb_key")) sgdb_key_notes(&t1, &t2, problem, sizeof(problem));
		if (!strcmp(ids[setupSel], "@ra")) ra_notes(&t1, &t2, problem, sizeof(problem));
		if (setup_action_off(ids[setupSel])) t1 = setup_action_off(ids[setupSel]);
		if (t1) y = ui_font_wrap(scr, TF_BODY, g.x, y, g.w, px * 4, tr(t1), C_DIM) + px * 2;
		if (t2) y = ui_font_wrap(scr, TF_BODY, g.x, y, g.w, px * 4, t2, C_GOLD) + px * 2;
	}
	if (setupStep == SU_FILES) y = ui_font_wrap(scr, TF_BODY, g.x, y, g.w, px * 4, tr(N_("Allow opens Android's page for it: switch it on for RetroDS, then come back.")), C_DIM) + px * 3;
	if (suMsg[0]) y = ui_font_wrap(scr, TF_BODY, g.x, y, g.w, px * 4, suMsg, suMsgOk ? C_GOLD : C_TEXT) + px * 3;
	if (nScreens < 2 && s->pic == SUP_PAUSE) {
		/* (one screen: the pause menu's picture here) */
		SDL_Rect pic = { g.x, y, g.w, g.back.y - px * 14 - y };
		draw_setup_pause_pic(cfg, scr, pic);
		y += pic.h + px * 2;
	}
	if (setupStep == SU_SUPPORTED) {
		/* the supported games, as Help's list has them, a dot of the accent before each */
		int lh = px * 9, room = g.back.y - px * 6 - y, n = supported_games();
		if (n * lh > room) lh = room / SDL_max(1, n);
		for (int i = 0; i < n; ++i) {
			int cy = y + i * lh + lh / 2, d = px * 2;
			ui_fill_round(scr, (SDL_Rect) { g.x + px, cy - d / 2, d, d }, ui_accent_color(AC_SEL_MID), d / 2);
			const char *t, *what;
			supported_game(i, &t, &what);
			ui_font_text(scr, TF_BOLD, g.x + px * 6, cy, fit_cap(TF_BOLD, SDL_min(px * 9 / 2, lh * 6 / 10), g.w - px * 6, t), t, C_TEXT, -1);
		}
		y += n * lh;
	}
	if (s->pic == SUP_SCREENS && nScreens > 1) {
		/* the device's two screens, at their real sizes, the game's lit */
		y = ui_font_wrap(scr, TF_BODY, g.x, y, g.w, px * 4, tr(s->after), C_DIM) + px * 8;
		float in[2][2];
		for (int i = 0; i < 2; ++i) {
			float pp = ui_screen_ppi(i) > 0 ? ui_screen_ppi(i) : 300;
			in[i][0] = screens[i].rect.w / pp, in[i][1] = screens[i].rect.h / pp;
		}
		int room = g.back.y - px * 6 - y;
		float k = room / (in[0][1] + in[1][1] + 0.3f);
		int gy = y;
		for (int i = 0; i < 2; ++i) {
			int w = (int) (in[i][0] * k), h = (int) (in[i][1] * k);
			SDL_Rect d = { p.x + (p.w - w) / 2, gy, w, h };
			bool game = (cfg->swap ? 1 : 0) == i;
			/* (cards, not keys: a key this small is drawn as a capsule) */
			if (game) ui_fill_round(scr, d, ui_key_mid(KEY_LIT), px * 3), ui_dark_layer(scr, d); /* (its text in its own ink, not the light theme's) */
			else ui_group(scr, d, px * 3);
			const char* label = game ? tr("Game") : tr("Second screen");
			ui_font_text(scr, TF_BOLD, d.x + d.w / 2, d.y + d.h / 2, fit_cap(TF_BOLD, px * 5, d.w - px * 4, label), label,
			             game ? ui_ink_on(ui_key_mid(KEY_LIT)) : C_TEXT, 0); /* (on the lit card: its ink, as Settings' groups) */
			gy += h + (int) (0.3f * k);
		}
	} else if (s->after) {
#ifdef __ANDROID__
		bool warn = setupStep == SU_UPDATES || setupStep == SU_FILES; /* (Android deletes the app's own folder, states with it, on uninstall) */
#else
		bool warn = false;
#endif
		/* (left out where a row's message has taken its room above the buttons) */
		if (warn || y + ui_font_wrap_height(TF_BODY, g.w, px * 4, tr(s->after)) <= g.back.y - px * 2)
			ui_font_wrap(scr, TF_BODY, g.x, y, g.w, px * 4, tr(s->after), warn ? C_GOLD : C_DIM);
	}
	/* the buttons: Back (bottom left, as on every page: #107), Skip setup, Next */
	int at = 0, shown = setup_shown(setupStep, &at);
	bool first = at == 0, last = at == shown - 1;
	int b = setupSel - n; /* 0 Next, 1 Skip, 2 Back */
	ui_inactive(first);
	ui_key(scr, g.back, px * 3, b == 2 ? KEY_SEL : KEY_PLAIN);
	ui_label(scr, g.back.x + g.back.w / 2, g.back.y + g.back.h / 2, px * 5, "Back", first ? C_OFF : C_TEXT);
	ui_inactive(false);
	if (!last) {
		ui_key(scr, g.skip, px * 3, b == 1 ? KEY_SEL : KEY_PLAIN);
		label_fit(scr, g.skip.x + g.skip.w / 2, g.skip.y + g.skip.h / 2, px * 5, g.skip.w - px * 4, g.skip.h, tr(setup_files_b() ? N_("Not now") : N_("Skip setup")));
	}
	const char* nw = setup_files_b() ? N_("Allow") : setupStep == SU_FILES ? N_("Not now") : first ? N_("Start") : last ? N_("Done") : N_("Next");
	ui_key(scr, g.next, px * 3, b == 0 ? KEY_SEL : KEY_LIT);
	ui_label(scr, g.next.x + g.next.w / 2, g.next.y + g.next.h / 2, px * 5, nw, b == 0 ? C_TEXT : ui_ink_on(ui_key_mid(KEY_LIT)));
}

/* an icon (Settings' page pictures) on a key of the player's Color, centred in b (square); icon -1: the logo */
static void draw_icon_key(int scr, int icon, SDL_Rect b) {
	if (icon < 0) {
		load_brand();
		int id = ui_theme_light() ? BRAND_LOGO_LIGHT : BRAND_LOGO;
		int lh = b.h * 55 / 100, lw = brandH[id] ? brandW[id] * lh / brandH[id] : 0;
		draw_brand(scr, id, b.x + (b.w - lw) / 2, b.y + (b.h - lh) / 2, lh);
		return;
	}
	SDL_Rect k = { b.x + b.w / 10, b.y + b.h / 10, b.w * 8 / 10, b.h * 8 / 10 };
	ui_key(scr, k, k.w / 5, KEY_SEL);
	SDL_Rect ib = { k.x + k.w / 5, k.y + k.h / 5, k.w * 3 / 5, k.h * 3 / 5 };
	game_page_icon(scr, icon, ib, C_TEXT, ui_key_mid(KEY_SEL));
}

/* The brand header (the setup's other screen, the owner's pick, Dec 13, 2026; the pages in
 * its design since #157): the logo at the top left as on the game list, topRight at the top
 * right, the title large in the left half with the accent under it. Returns the y under the
 * accent, for what goes under it (the setup's dots, a line of words). */
static bool brandHeaderNoLogo; /* (Settings' header: no logo at the top left) */
static int draw_brand_header(int scr, const char* topRight, const char* title) {
	SDL_Rect r = screens[scr].rect;
	int px = (int) ui_px(scr);
	load_brand(); /* (the hint pill's A and B too) */
	ui_fill(scr, (SDL_Rect) { 0, 0, r.w, r.h }, ui_accent_color(AC_BG)); /* (the list's art and words not through it) */
	if (!brandHeaderNoLogo) draw_brand(scr, ui_theme_light() ? BRAND_LOGO_LIGHT : BRAND_LOGO, px * 12, px * 10, px * 18);
	if (topRight) ui_font_text(scr, TF_BOLD, r.w - px * 14, px * 19, px * 6, topRight, C_DIM, 1);
	int x = px * 16, w = r.w * 46 / 100 - x;
	int cap = fit_cap(TF_BOLD, px * 16, w, title);
	int lines = ui_font_wrap_height(TF_BOLD, w, cap, title);
	int y = ui_font_wrap(scr, TF_BOLD, x, r.h / 2 - px * 6 - lines / 2, w, cap, title, C_TEXT);
	ui_fill_round(scr, (SDL_Rect) { x, y + px * 4, px * 30, px * 2 }, ui_accent_color(AC_SEL_MID), px);
	return y + px * 10;
}
/* the header's picture area, at the right */
static SDL_Rect brand_header_area(int scr) {
	SDL_Rect r = screens[scr].rect;
	int px = (int) ui_px(scr);
	return (SDL_Rect) { r.w * 52 / 100, px * 34, r.w * 44 / 100, r.h - px * 64 };
}
static void draw_brand_header_icon(int scr, int icon) {
	int px = (int) ui_px(scr);
	SDL_Rect area = brand_header_area(scr);
	int d = SDL_min(area.h, px * 84);
	draw_icon_key(scr, icon, (SDL_Rect) { area.x + (area.w - d) / 2, area.y + (area.h - d) / 2, d, d });
}

/* The other screen, the brand header (the owner's pick, Dec 13, 2026): the logo at the top
 * left as on the game list, the step's number at the top right, its title large with the
 * accent under it and the dots, and its picture to the right: the game's screen and the
 * second screen, the pause menu, or its icon on a key. */
static void draw_setup_other(const Config* cfg, int scr) {
	int px = (int) ui_px(scr);
	const SetupStep* s = &setupSteps[setupStep];
	int at = 0, n = setup_shown(setupStep, &at);
	char count[64];
	snprintf(count, sizeof(count), tr("Step %d of %d"), at + 1, n);
	int y = draw_brand_header(scr, count, tr(s->title));
	draw_setup_dots(scr, px * 16, y, setupStep, px, false);
	SDL_Rect area = brand_header_area(scr);
	if (s->pic == SUP_SCREENS) {
		/* which this screen is: the game's, or the second screen */
		bool gameHere = (cfg->swap ? 1 : 0) == scr;
		int h = SDL_min(area.h, area.w * 3 / 4), bw = h * 4 / 3;
		SDL_Rect b = { area.x + (area.w - bw) / 2, area.y + (area.h - h) / 2, bw, h };
		ui_key(scr, b, px * 4, gameHere ? KEY_LIT : KEY_PLAIN);
		int c = SDL_min(px * 12, h / 6);
		SDL_Color ink = gameHere ? ui_ink_on(ui_key_mid(KEY_LIT)) : C_TEXT;
		ui_font_text(scr, TF_BOLD, b.x + b.w / 2, b.y + b.h / 2 - c / 2, c, gameHere ? tr("The game") : tr("The second screen"), ink, 0);
		ui_font_text(scr, TF_BODY, b.x + b.w / 2, b.y + b.h / 2 + c, c / 2, gameHere ? tr("Here, on this screen") : tr("Maps, items and menus here"), ink, 0);
	} else if (s->pic == SUP_PAUSE) {
		draw_setup_pause_pic(cfg, scr, area);
	} else {
		draw_brand_header_icon(scr, s->icon);
	}
	draw_hint_pill(cfg, scr);
}

/* ---- The pages drawn outside this file (page.h, #157: Hotkeys, Map Buttons, the folder
 * picker) in Settings' design: the list and the Settings page they were opened from under
 * their panel, the list's art and the hint pill on the other screen, or the brand header. */
static void draw_game_page(int ls);
static void page_behind(int scr) {
	if (!behindCfg) return;
	if (behindPage == BW_GAMEPAGE) {
		draw_game_page(scr);
		return;
	}
	draw_list(behindCfg, scr, behindSel, behindScroll);
	if (behindPage == BW_SETUP) {
		draw_setup(behindCfg, scr); /* (the setup's Your games: the folder picker, #157) */
		return;
	}
#ifdef __ANDROID__
	if (behindPage == BW_FOLDERS) {
		draw_settings(behindCfg, scr, behindSystemSel);
		draw_folders(behindCfg, scr, foldersSel);
		return;
	}
#endif
	/* (each is opened from Settings: Hotkeys and Map Buttons from Controls, the folder picker from System) */
	if (setPage == SP_HOME) draw_set_home(scr, setSel);
	else if (setPage < SP_SYSTEM && setPages[setPage].groups) draw_pane_page(behindCfg, scr, setPage);
	else if (setPage < SP_SYSTEM) draw_set_page(behindCfg, scr, setPage, setSel);
	else draw_settings(behindCfg, scr, behindSystemSel);
}
static void page_hint(int key, const char* word) {
	static const int keys[] = { [PH_A] = HK_A, [PH_B] = HK_B, [PH_X] = HK_X, [PH_Y] = HK_Y, [PH_LR] = HK_LR, [PH_DPAD] = HK_DPAD };
	if (key >= 0 && key < (int) (sizeof(keys) / sizeof(*keys))) hint(keys[key], word);
}
static void draw_settings_other(const Config* cfg, int scr, const char* title, int icon);
static void page_other_screen(int scr) {
	hintPillOff = !hintsAsked.n; /* (no hints asked: no pill, not the game list's) */
	int icon;
	const char* title = page_title(&icon);
	if (behindPage == BW_SETUP && behindCfg) draw_setup_other(behindCfg, scr); /* (the setup's brand header stays) */
	else if (behindCfg && title) draw_settings_other(behindCfg, scr, title, icon); /* (Settings' header: Hotkeys, Map Buttons, the picker) */
	else preview_again(scr);
	hintPillOff = false;
}
static SDL_Rect page_pill_alone(int scr) {
	load_brand();
	return draw_hint_pill(crcCfg, scr);
}
static int page_pill_hit(const Pointer* p) {
	static const int keys[] = { [HK_A] = PH_A, [HK_B] = PH_B, [HK_X] = PH_X, [HK_Y] = PH_Y, [HK_LR] = PH_LR, [HK_DPAD] = PH_DPAD };
	int k = hint_tapped(p);
	return k < 0 ? -1 : keys[k];
}
/* Settings' pages without their heading (the owner's pick, Dec 18, 2026: the top screen's header
 * names the page), the room at the panel's sides kept above their content: with two screens, but
 * not Look and Feel (its top screen is the art), the setup (its own header) or the update screen. */
static int settings_head_pad(void) {
	if (nScreens < 2 || setupOpen || updatesOpen || behindPage == BW_SETUP) return -1;
	return 6;
}
static void page_header_screen(int scr, const char* topRight, const char* title, const char* sub) {
	int px = (int) ui_px(scr);
	brandHeaderNoLogo = true; /* (Settings' header: Map Buttons asking for a button) */
	int y = draw_brand_header(scr, topRight, title);
	brandHeaderNoLogo = false;
	if (sub) {
		int x = px * 16, w = screens[scr].rect.w * 46 / 100 - x;
		ui_font_wrap(scr, TF_BODY, x, y, w, px * 6, sub, C_DIM);
	}
	draw_brand_header_icon(scr, 3); /* (Controls' picture: the pages drawn elsewhere are Controls' and System's) */
	if (hintsAsked.n && behindCfg) draw_hint_pill(behindCfg, scr);
}

/* Between steps (the owner's pick, Dec 13, 2026): the page on the list's screen slides
 * (Next to the left, Back to the right), the other screen's picture fades; both pages
 * drawn once and kept as pictures, SETUP_ANIM_MS, eased as RetroDS's other motion */
#define SETUP_ANIM_MS 260
static int suFrom = -1, suFromSel, suDir; /* the step left (-1: none moving), and which way */
static SDL_Texture* suSnap[2][2][2];      /* [the old page, the new][screen][view] */
static int suSnapW[2][2], suSnapH[2][2];
static Uint32 suAnimAt;
static bool suSnapped;
static void setup_anim_free(void) {
	for (int k = 0; k < 2; ++k)
		for (int sc = 0; sc < 2; ++sc) ui_free_image(suSnap[k][sc]);
	suSnapped = false;
}

/* opens the setup at a step (first: it's opening) */
static void setup_go(const Config* cfg, int step) {
	suCfg = cfg;
	if (!setupOpen) {
		suPickedBottom = cfg->swap, suSwapChosen = cfg->swapChosen;
		suFrom = -1, suMsg[0] = 0, suBios = -1;
		fprintf(stderr, "setup: opened\n");
	} else if (step != setupStep) {
		setup_anim_free();
		suFrom = setupStep, suFromSel = setupSel, suFromAt = scroll_at(&suScroll), suDir = step > setupStep ? 1 : -1;
		suMsg[0] = 0, raMsg[0] = 0, keyMsg[0] = 0;
	}
	if (!setupOpen || step != setupStep) scroll_set(&suScroll, 0), suPressRow = -1;
	setupOpen = true;
	setupStep = SDL_clamp(step, 0, SU_COUNT - 1);
	if (!setup_step_shown(setupStep)) setupStep = setup_step_from(setupStep, 1); /* (asked for one this device hasn't) */
	if (setupStep == SU_GAMES && suBios < 0) suBios = setup_bios_check();
	const Setting* rows[SU_ROWS];
	const char* ids[SU_ROWS];
	setupSel = setup_rows(setupStep, rows, ids); /* (Next) */
	fprintf(stderr, "setup: %s\n", setupSteps[setupStep].title);
}

/* the setup was finished or skipped: not again on the next start */
static void setup_mark_done(Config* cfg, const char* why) {
	char path[1100];
	const char* kv[1][2] = { { "setup_done", "1" } };
	mkdirs(cfg->stateDir);
	snprintf(path, sizeof(path), "%s/prefs.cfg", cfg->stateDir);
	config_kv_update(path, "# written by retrods's menus; overrides retrods.cfg", 1, kv);
	cfg->setupDone = true;
	fprintf(stderr, "setup: %s\n", why);
}

/* Not now on Your files: remembered (the launcher reminds at each start that RetroDS's files are
 * in its own folder), then the next step */
static void setup_files_not_now(Config* cfg, int next) {
#ifdef __ANDROID__
	if (!setup_files_test()) android_files_not_now(); /* (a test's Not now isn't kept: it's the app's, not the test folder's) */
#endif
	fprintf(stderr, "setup: All files access: not now\n");
	setup_go(cfg, next);
}

/* a frame's input; false when the setup closes (suDone: with Done) */
static bool setup_input(Config* cfg, int ls) {
#ifdef __ANDROID__
	if (setupStep == SU_FILES && android_files_allowed() && !setup_files_test()) {
		/* back from Android's page with access allowed: RetroDS starts again in its RetroDS
		 * folder (until now its files were in its own: LauncherActivity.dataDir), and the setup
		 * opens there afresh, at Welcome (Your files isn't a step any more) */
		static bool asked;
		if (!asked) asked = true, fprintf(stderr, "setup: All files access allowed: RetroDS starts again in its folder\n"), android_restart();
		return true;
	}
#endif
	sgdb_key_poll();
	ra_dialog_poll();
	if (typing) return true; /* (SteamGridDB's key or the sign-in typed here: the keyboard's, until Enter or Esc) */
	const Setting* rows[SU_ROWS];
	const char* ids[SU_ROWS];
	int n = setup_rows(setupStep, rows, ids), b = setupSel - n;
	SetupGeom g = setup_geom(ls);
	int y0 = setup_rows_y(&g, setupStep), nv = setup_nvis(&g, y0, n);
	ScrollRows sr = setup_rows_at(&g, ls, y0, n, nv);
	scroll_rows(&suScroll, &sr);
	int at = 0, shown = setup_shown(setupStep, &at);
	bool first = at == 0, last = at == shown - 1;
	int next = setup_step_from(setupStep, 1), prev = setup_step_from(setupStep, -1);
	/* Up and Down through the rows, greyed-out ones passed over, then the buttons along the bottom */
	if (btn_pressed(B_DOWN) && setupSel < n) {
		int k = setupSel + 1;
		while (k < n && setup_row_off(cfg, rows[k], ids[k])) ++k;
		setupSel = k < n ? k : n; /* (past the last row: Next) */
	}
	if (btn_pressed(B_UP)) {
		int k = SDL_min(setupSel, n) - 1;
		while (k >= 0 && setup_row_off(cfg, rows[k], ids[k])) --k;
		if (k >= 0) setupSel = k;
	}
	if (btn_pressed(B_UP) || btn_pressed(B_DOWN)) setup_scroll(&sr);
	if (setupSel >= n && (btn_pressed(B_LEFT) || btn_pressed(B_RIGHT))) {
		/* along the bottom, left to right: Back, Skip setup, Next (Back not on the first step, Skip not on the last) */
		int order[3], k = 0;
		if (!first) order[k++] = 2;
		if (!last) order[k++] = 1;
		order[k++] = 0;
		int i = 0;
		while (i < k && order[i] != b) ++i;
		i = SDL_clamp(i + (btn_pressed(B_RIGHT) ? 1 : -1), 0, k - 1);
		setupSel = n + order[i];
	} else if (setupSel < n && rows[setupSel] && (btn_pressed(B_LEFT) || btn_pressed(B_RIGHT))) {
		setup_use(cfg, rows[setupSel], ids[setupSel], btn_pressed(B_RIGHT) ? 1 : -1);
	}
	b = setupSel - n;
	if (btn_pressed(B_A) || btn_pressed(B_START)) {
		if (setupSel < n) setup_use(cfg, rows[setupSel], ids[setupSel], 1);
		else if (b == 0 && setup_files_b()) setup_use(cfg, NULL, "@su_files", 1); /* (b: Allow) */
		else if (b == 1 && setup_files_b()) setup_files_not_now(cfg, next);
		else if (b == 0 && last) return suDone = true, false;
		else if (b == 0) setup_go(cfg, next);
		else if (b == 1) return suDone = false, false;
		else if (!first) setup_go(cfg, prev);
	}
	if ((btn_pressed(B_B) || btn_released(B_HOME)) && !first) setup_go(cfg, prev);
	Pointer pt;
	while (ui_next_pointer(&pt)) {
		SDL_Point q = { pt.x, pt.y };
		if (pt.screen == ls && pt.kind == 3) scroll_move(&suScroll, pt.y);
		if (pt.screen == ls && pt.kind == 2) {
			/* let go on the row it came down on, with no drag between: the row is used */
			int i = suPressRow;
			suPressRow = -1;
			if (!scroll_up(&suScroll, pt.y) && i >= 0 && scroll_row_hit(&suScroll, &sr, pt.x, pt.y) == i) {
				SDL_Rect r = scroll_row(&suScroll, &sr, i);
				setupSel = i;
				/* the left part of the value steps back, the rest forward (as Settings' rows) */
				int d = rows[i] && q.x > r.x + r.w * 62 / 100 && q.x < r.x + r.w * 75 / 100 ? -1 : 1;
				setup_use(cfg, rows[i], ids[i], d);
			}
			continue;
		}
		if (pt.screen != ls || pt.kind != 1) continue;
		suPressRow = -1;
		if (setup_files_b() && SDL_PointInRect(&q, &g.next)) {
			setup_use(cfg, NULL, "@su_files", 1);
			return true;
		}
		if (setup_files_b() && SDL_PointInRect(&q, &g.skip)) {
			setup_files_not_now(cfg, next);
			return true;
		}
		if (SDL_PointInRect(&q, &g.next)) {
			if (last) return suDone = true, false;
			setup_go(cfg, next);
			return true;
		}
		if (!last && SDL_PointInRect(&q, &g.skip)) return suDone = false, false;
		if (!first && SDL_PointInRect(&q, &g.back)) {
			setup_go(cfg, prev);
			return true;
		}
		if (n > nv && SDL_PointInRect(&q, &g.panel)) scroll_down(&suScroll, pt.y);
		int hit = n ? scroll_row_hit(&suScroll, &sr, pt.x, pt.y) : -1;
		for (int i = SDL_max(hit, 0); i == hit; ++i) {
			SDL_Rect r = scroll_row(&suScroll, &sr, i);
			if (setup_row_off(cfg, rows[i], ids[i])) continue;
			if (n > nv) {
				suPressRow = i; /* (rows that scroll: used when the finger is let go, so a drag from a row scrolls and opens nothing) */
				continue;
			}
			setupSel = i;
			/* the left part of the value steps back, the rest forward (as Settings' rows) */
			int d = rows[i] && q.x > r.x + r.w * 62 / 100 && q.x < r.x + r.w * 75 / 100 ? -1 : 1;
			setup_use(cfg, rows[i], ids[i], d);
		}
	}
	return true;
}

/* one frame of the setup as it rests: its page on the list's screen, its picture on the other */
static void setup_frame(Config* cfg, int ls, int sel, int scroll) {
	draw_list(cfg, ls, sel, scroll);
	if (setupOpen) draw_setup(cfg, ls);
	if (setupOpen) hints_begin(), hint(HK_A, N_("Choose")), hint(HK_B, N_("Back"));
	if (setupOpen && nScreens > 1) draw_setup_other(cfg, ui_other_screen()); /* (in place of the game's art) */
	else if (nScreens > 1) draw_preview(cfg, ui_other_screen(), sel);
}
/* between two steps, e from 0 (the old page) to 1 (the new): the list's screen slides, the other fades */
static void setup_anim_draw(int ls, float e) {
	for (int sc = 0; sc < nScreens && sc < 2; ++sc) {
		SDL_Rect r = screens[sc].rect;
		if (sc == ls) {
			int dx = (int) (suDir * e * r.w);
			SDL_Rect a = { -dx, 0, r.w, r.h }, b = { suDir * r.w - dx, 0, r.w, r.h };
			ui_image(sc, suSnap[0][sc], suSnapW[0][sc], suSnapH[0][sc], "stretch", &a);
			ui_image(sc, suSnap[1][sc], suSnapW[1][sc], suSnapH[1][sc], "stretch", &b);
		} else {
			SDL_Rect a = { 0, 0, r.w, r.h };
			ui_image(sc, suSnap[1][sc], suSnapW[1][sc], suSnapH[1][sc], "stretch", &a);
			ui_image_alpha(sc, suSnap[0][sc], suSnapW[0][sc], suSnapH[0][sc], "stretch", &a, (Uint8) (255 * (1 - e)));
		}
	}
}
/* a frame of the setup: at rest, or moving between two steps */
static void setup_draw(Config* cfg, int ls, int sel, int scroll) {
	if (suFrom < 0) {
		setup_frame(cfg, ls, sel, scroll);
		return;
	}
	if (!suSnapped) {
		/* the step left and the step come, each drawn once and kept */
		int keep = setupStep, keepSel = setupSel, keepAt = scroll_at(&suScroll);
		setupStep = suFrom, setupSel = suFromSel;
		scroll_set(&suScroll, (float) suFromAt);
		setup_frame(cfg, ls, sel, scroll);
		for (int sc = 0; sc < nScreens && sc < 2; ++sc) ui_snapshot_screen(sc, suSnap[0][sc], &suSnapW[0][sc], &suSnapH[0][sc]);
		setupStep = keep, setupSel = keepSel;
		scroll_set(&suScroll, (float) keepAt);
		ui_clear();
		setup_frame(cfg, ls, sel, scroll);
		for (int sc = 0; sc < nScreens && sc < 2; ++sc) ui_snapshot_screen(sc, suSnap[1][sc], &suSnapW[1][sc], &suSnapH[1][sc]);
		ui_clear();
		suSnapped = true, suAnimAt = ui_clock_ms();
	}
	float t = (float) (ui_clock_ms() - suAnimAt) / SETUP_ANIM_MS;
	if (t >= 1) {
		suFrom = -1, setup_anim_free();
		setup_frame(cfg, ls, sel, scroll);
	} else {
		setup_anim_draw(ls, wipe_ease(t));
	}
}

/* Done: the setup's last page, kept, the band across both screens with the game list behind it */
static Config* suEndCfg;
static int suEndLs, suEndSel, suEndScroll;
static void setup_end_list(void) {
	draw_list(suEndCfg, suEndLs, suEndSel, suEndScroll);
	if (nScreens > 1) draw_preview(suEndCfg, ui_other_screen(), suEndSel);
}
static void setup_end(Config* cfg, int ls, int sel, int scroll) {
	ui_clear();
	setup_frame(cfg, ls, sel, scroll);
	suEndCfg = cfg, suEndLs = ls, suEndSel = sel, suEndScroll = scroll;
	wipe_setup_end(cfg, setup_end_list);
}

/* Whether the setup opens as the game list does: on a fresh install's first start (no
 * settings, no game list's file, no last game in the state folder yet; an update over an
 * older version has them, and is marked as done without showing it), or when asked for
 * (setup_show: the tests). A scripted run doesn't open it by itself unless
 * setup_first_start_test asks for the rule (the cases, a Duo run). */
static bool setup_due(Config* cfg) {
	static bool looked;
	if (looked) return false;
	looked = true;
	if (cfg->setupShow) return true;
	if (cfg->setupDone) return false;
	const char* files[] = { "prefs.cfg", "library.cfg", "last_game.txt" };
	bool fresh = true;
	for (size_t i = 0; i < sizeof(files) / sizeof(*files); ++i) {
		char path[1100];
		struct stat st;
		snprintf(path, sizeof(path), "%s/%s", cfg->stateDir, files[i]);
		if (!stat(path, &st)) fresh = false;
	}
	if (ui_scripted() && !cfg->setupFirstStartTest) return false; /* (a test asks for the rule with setup_first_start_test) */
	if (!fresh) {
		setup_mark_done(cfg, "not shown (RetroDS was here before: an update)");
		return false;
	}
	fprintf(stderr, "setup: RetroDS's first start\n");
	return true;
}

static bool openIntegrations;
void library_open_integrations(void) {
	openIntegrations = true;
}
static bool conFirst = true; /* RetroDS opens on the consoles (open_on), and hasn't yet */
void library_open_in_games(void) {
	conFirst = false;
}

/* Menu haptics (#109): what's selected on the game list or in what's open
 * over it, told once a turn of the loop (haptics_menu): the game, a dock
 * button, Help's button, a Settings tile, group or row, a panel's button. */
static void list_haptics(int ls, int sel, bool starting, bool helpOpen, int helpSel, bool setOpen, int systemSel) {
	if (starting) {
		haptics_none(); /* (a game chosen: its logo waited for, the band wiping) */
		return;
	}
	if (updatesOpen) {
		haptics_menu(HP_UPDATES, updatesSel, 0);
		return;
	}
	if (pageShown && !setOpen) {
		/* (a game's page, #170: its rows of keys; its gallery's pictures) */
		int row, col;
		gamepage_where(&row, &col);
		if (achShown) {
			/* (its achievements: the pause menu's page, and its ticks) */
			int part, arow, acol;
			ra_page_where(&part, &arow, &acol);
			haptics_menu(HP(HP_ACHIEVEMENTS, part), arow, acol);
		} else if (gamepage_gallery_open()) haptics_menu(HP_GALLERY, gamepage_gallery_sel(), 0);
		else haptics_menu(HP_GAMEPAGE, row, col);
		return;
	}
	if (setupOpen) {
		haptics_menu(HP(HP_SETUP, setupStep), setupSel, 0); /* (the setup, #81: its step, its row or button) */
		return;
	}
#ifdef __ANDROID__
	if (foldersOpen) {
		haptics_menu(HP_FOLDERS, foldersSel, 0);
		return;
	}
#endif
	if (helpOpen) {
		haptics_menu(HP(HP_HELP, helpTab), 0, helpSel);
		return;
	}
	int tab, item;
	if (sgdb_picker_where(&tab, &item)) {
		haptics_menu(HP(HP_ART, tab), item, 0);
		return;
	}
	if (setOpen && setPage == SP_HOME) {
		haptics_menu(HP_SETTINGS, tile_slot(setSel) / 2, tile_slot(setSel) % 2);
	} else if (setOpen && setPage == SP_SYSTEM) {
		haptics_menu(HP_SYSTEM, row_slot(systemSel), row_second(systemSel));
	} else if (setOpen && setPages[setPage].groups) {
		/* (a two-pane page: its groups, or the chosen group's rows) */
		if (paneFocus == 0) haptics_menu(HP(HP_PANE, setPage * 32), paneSel, 0);
		else haptics_menu(HP(HP_PANE, setPage * 32 + 1 + paneSel), paneRow, 0);
	} else if (setOpen) {
		haptics_menu(HP(HP_PAGE, setPage), setSel, 0);
	} else if (dockSel >= 0) {
		haptics_menu(HP_DOCK, 0, dockSel);
	} else if (conShown) {
		haptics_menu(HP_CONSOLES, conmenu_place() / 2, conmenu_place() % 2);
	} else {
		int cols = list_geom(ls).cols;
		haptics_menu(tab_bar() ? HP(HP_LIST, tab) : HP_LIST, sel < 0 ? 0 : (sel - tabAt) / cols, sel < 0 ? 0 : (sel - tabAt) % cols);
	}
}

/* Settings' other screen (the owner's picks, Dec 18, 2026, from mockups: "similar to how we have
 * the updates page now instead of showing the game art"): the brand header without the logo at its
 * top left ("it gives more room for expansion"), Settings at the top right, the page's name large
 * with the accent under it, its picture on a key of the player's Color; the hint pill. The page's
 * own heading is left out (settings_head_pad). Look and Feel keeps the art: its rows show there as
 * they're stepped (#105). */
static void draw_settings_other(const Config* cfg, int scr, const char* title, int icon) {
	brandHeaderNoLogo = true;
	draw_brand_header(scr, tr("Settings"), tr(title));
	brandHeaderNoLogo = false;
	draw_brand_header_icon(scr, icon);
	draw_hint_pill(cfg, scr);
}
/* Look and Feel's other screen, by its group (the owner, Dec 18, 2026, #157): Theme and Menus
 * Settings' header (its colours as they're stepped), the pause menu's picture in its place while
 * Menus' Pause menu row is chosen, Achievements the header with the sample notice where and as the
 * notices show, and the art where its rows show their change: Library Art, Library Logos */
static void draw_look_other(Config* cfg, int scr, int sel) {
	int ng;
	const PaneGroup* gs = page_groups(SP_LOOK, &ng);
	const PaneGroup* g = paneSel < ng ? &gs[paneSel] : NULL;
	if (g && !strcmp(g->name, "Achievements")) {
		/* Settings' header, and the sample notice where and as the notices show (#84), all the
		 * while the group is chosen (the owner, Dec 18, 2026: "a black screen with the location
		 * of the banners in the style of the other black screens") */
		lookOpen = false;
		brandHeaderNoLogo = true;
		/* (no Settings at the top right under a notice there) */
		draw_brand_header(scr, strcmp(cfg->raBannerPos, "top_right") ? tr("Settings") : NULL, tr(setPages[SP_LOOK].name));
		brandHeaderNoLogo = false;
		draw_brand_header_icon(scr, setPages[SP_LOOK].icon);
		lookSample = true; /* (no note pill under it) */
		ra_notice_preview(cfg, scr);
		draw_hint_pill(cfg, scr);
		return;
	}
	if (!g || !strcmp(g->name, "Library Art") || !strcmp(g->name, "Library Logos")) {
		draw_preview(cfg, scr, sel);
		return;
	}
	lookOpen = false; /* (the art's previews aren't drawn here) */
	const Setting* rows[20];
	const char* ids[20];
	int n = pane_rows(g, rows, ids);
	if (pause_pic_up(g) && paneFocus == 1 && paneRow < n && rows[paneRow] && !strcmp(rows[paneRow]->key, "pause_menu")) {
		/* the pause menu as set, Compact or Gallery, in the theme's light or dark, large */
		SDL_Rect r = screens[scr].rect;
		int px = (int) ui_px(scr);
		ui_fill(scr, (SDL_Rect) { 0, 0, r.w, r.h }, ui_accent_color(AC_BG));
		draw_setup_pause_pic(cfg, scr, (SDL_Rect) { px * 12, px * 10, r.w - px * 24, glass_bar_top(scr) - px * 16 });
		draw_hint_pill(cfg, scr);
		return;
	}
	draw_settings_other(cfg, scr, setPages[SP_LOOK].name, setPages[SP_LOOK].icon);
}

/* the Settings page open's name and picture */
static const char* settings_page_name(int* icon) {
	if (setPage == SP_HOME) return *icon = -1, "RetroDS Settings";
	if (setPage >= SP_SYSTEM) return *icon = GAME_ICON_SYSTEM, "System";
	return *icon = setPages[setPage].icon, setPages[setPage].name;
}

/* ---- a game's page (#170) */

static bool gameSetAsked;    /* the page's Settings for this game was chosen */
static int pageStartItem = -1; /* the page's key the game was started with: the start's band leaves from it */

static int pageGame = -1; /* the game whose page is open (its VMU card key: #175) */
static void page_open_for(Config* cfg, int sel) {
	pageGame = sel;
	/* (its name as its module has it, where it has one: the list's is the file's) */
	const GameModule* mod = games[sel].supported ? module_own(system_for_path(games[sel].path), games[sel].code) : NULL;
	PageGame pgm = { games[sel].path, mod && mod->title ? mod->title : games[sel].name };
	gamepage_open(cfg, &pgm);
}

/* the page (or its gallery) on the list's screen: the whole screen (the owner's pick) */
static void draw_game_page(int ls) {
	SDL_Rect r = screens[ls].rect;
	if (!pageAnim.dir) ui_fill(ls, (SDL_Rect) { 0, 0, r.w, r.h }, C_BG); /* (on its way in: over the list as it goes) */
	if (gamepage_gallery_open()) gamepage_draw_gallery(ls, (SDL_Rect) { 0, 0, r.w, r.h });
	else if (achShown) {
		/* the pause menu's achievements page itself, header and all (the owner, Dec 19, 2026:
		 * "copy the in-game list verbatim", in the layout Settings has: List or Grid) */
		RaHead head = ra_page_head(ls);
		load_brand();
		ra_page_head_draw(ls, &head, brandTex[BRAND_BTN_L1], brandTex[BRAND_BTN_R1], brandW[BRAND_BTN_L1], brandH[BRAND_BTN_L1]);
		ra_page_draw(ls, ra_page_head_area(ls, &head));
	}
	else gamepage_draw(ls, (SDL_Rect) { 0, 0, r.w, r.h });
}

/* The list's screen between the list and the page (the owner's pick of four, Dec 19, 2026, from
 * recordings: "part"): the list parts round the game's row, the rows above it going up and off
 * and the ones under it down, the row's key grows into Continue's, and the page's parts come up
 * one after the other. B back is the same, the other way. */
static void draw_page_anim(int ls) {
	SDL_Rect r = screens[ls].rect, row = pageAnim.row;
	float t = pageK, e = wipe_ease(t), gone = wipe_ease(t * 2); /* (the list is out by half way) */
	ui_fill(ls, (SDL_Rect) { 0, 0, r.w, r.h }, C_BG);
	int up = (int) (gone * (row.y + row.h)), down = (int) (gone * (r.h - row.y));
	int kx = pageAnim.lw, ky = pageAnim.lh;
	SDL_Rect a = { 0, 0, r.w, SDL_max(0, row.y) }, b = { 0, row.y + row.h, r.w, r.h - row.y - row.h };
	/* (the row itself, what's beside the game in the grid, fades where it is) */
	ui_image_part(ls, pageAnim.list, (SDL_Rect) { 0, row.y * ky / r.h, kx, row.h * ky / r.h }, (SDL_Rect) { 0, row.y, r.w, row.h });
	ui_fill(ls, (SDL_Rect) { 0, row.y, r.w, row.h }, (SDL_Color) { C_BG.r, C_BG.g, C_BG.b, alpha_of(gone) });
	if (a.h > 0) ui_image_part(ls, pageAnim.list, (SDL_Rect) { 0, 0, kx, a.h * ky / r.h }, (SDL_Rect) { 0, -up, r.w, a.h });
	if (b.h > 0) ui_image_part(ls, pageAnim.list, (SDL_Rect) { 0, b.y * ky / r.h, kx, b.h * ky / r.h }, (SDL_Rect) { 0, b.y + down, r.w, b.h });
	PageMotion m = { .cont = wipe_ease((t - 0.45f) / 0.5f), .states = wipe_ease((t - 0.3f) / 0.55f), .rest = wipe_ease((t - 0.45f) / 0.55f),
	                 .keyFrom = row, .key = e };
	gamepage_motion(&m);
	draw_game_page(ls);
	gamepage_motion(NULL);
}

static int codeAt; /* how far the code is (page_code) */

/* the page opens for the selected game, or closes */
static void page_toggle(Config* cfg, int ls, int sel, int scroll) {
	bool open = !pageShown;
	codeAt = 0;
	if (open) {
		page_open_for(cfg, sel);
		/* the list as it is, kept (the selected game's key not in it: it grows into Continue's) */
		ListGeom g = list_geom(ls);
		ui_clear();
		listKeyBare = true;
		draw_list(cfg, ls, sel, scroll);
		listKeyBare = false;
		ui_snapshot_screen(ls, pageAnim.list, &pageAnim.lw, &pageAnim.lh);
		ui_clear();
		pageAnim.row = tile_rect(&g, sel, scroll);
	}
	pageAnim.dir = open ? 1 : -1, pageAnim.at = ui_clock_ms();
	pageShown = true;
	fprintf(stderr, "game page: %s\n", open ? "opening" : "closing, back to the list");
}

/* a turn of the loop: how far the page is in */
static void page_tick(void) {
	if (!pageAnim.dir) return;
	float t = (float) (ui_clock_ms() - pageAnim.at) / PAGE_ANIM_MS;
	if (t >= 1) {
		if (pageAnim.dir < 0) pageShown = false, gamepage_close(), ui_free_image(pageAnim.list);
		pageK = pageShown ? 1 : 0;
		pageAnim.dir = 0;
		return;
	}
	pageK = pageAnim.dir > 0 ? t : 1 - t;
}

/* ---- Settings and Help grow out of their keys in the dock's pill (#170; the owner, Dec 19, 2026:
 * "the same grown animation for the settings and help pills on the game list"): the key grows
 * into the panel as the game's row grows into Continue's, the panel's parts coming up once it's
 * most of the way; closing is the same, the other way. The panel is kept as a picture for it (as
 * it will be, or as it was): its glass is made for one size, too slow to make each frame. */
#define DOCK_ANIM_MS 320
static struct {
	int dir; /* 1 opening, -1 closing, 0 at rest */
	Uint32 at;
	SDL_Texture* shot[2]; /* the list's screen with the panel open */
	int sw, sh;
	SDL_Texture* other[2]; /* the other screen then, where the panel changes it (Settings' header) */
	int ow, oh;
	SDL_Rect from, to; /* the key in the pill, the panel */
} dockAnim;

/* starts it, the list's screen just drawn with the panel open (which: 0 Help, 1 Settings), and
 * the other screen where the panel has its own picture there (os; -1: it keeps the list's art) */
static void dock_anim_start(const Config* cfg, int ls, int which, bool open, int os) {
	Uint32 t0 = SDL_GetTicks();
	ui_free_image(dockAnim.shot), ui_free_image(dockAnim.other);
	/* (a scripted run: only when asked for, as the game start animation, so a test's presses
	 * and pictures right after START or SELECT are the panel's) */
	bool ok = !(ui_scripted() && !cfg->startAnimTest);
	ok = ok && ui_snapshot_screen(ls, dockAnim.shot, &dockAnim.sw, &dockAnim.sh);
	if (ok && os >= 0) ui_snapshot_screen(os, dockAnim.other, &dockAnim.ow, &dockAnim.oh);
	ui_clear();
	dockAnim.dir = 0;
	if (!ok) return;
	dockAnim.from = dock_pill(ls).part[which], dockAnim.to = set_panel(ls);
	dockAnim.dir = open ? 1 : -1, dockAnim.at = ui_clock_ms();
	fprintf(stderr, "library: %s %s its key in the dock (its picture kept in %u ms)\n", which ? "Settings" : "Help", open ? "grows out of" : "goes back into", SDL_GetTicks() - t0);
}
static void dock_anim_tick(void) {
	if (dockAnim.dir && ui_clock_ms() - dockAnim.at >= DOCK_ANIM_MS) {
		dockAnim.dir = 0;
		ui_free_image(dockAnim.shot), ui_free_image(dockAnim.other);
	}
}
/* a button pressed while it grows: the panel is there at once and takes the press (nothing a
 * player presses is lost to an animation) */
static void dock_anim_hurry(void) {
	static const int all[] = { B_A, B_B, B_X, B_Y, B_L, B_R, B_L2, B_R2, B_UP, B_DOWN, B_LEFT, B_RIGHT, B_START, B_SELECT };
	if (dockAnim.dir <= 0) return;
	bool any = btn_released(B_HOME);
	for (size_t i = 0; i < sizeof(all) / sizeof(*all); ++i) any = any || btn_pressed(all[i]);
	if (any) dockAnim.dir = 0, ui_free_image(dockAnim.shot), ui_free_image(dockAnim.other);
}
/* how far open it is, eased: 0 the key to 1 the panel */
static float dock_anim_k(void) {
	float t = SDL_clamp((float) (ui_clock_ms() - dockAnim.at) / DOCK_ANIM_MS, 0.f, 1.f);
	return dockAnim.dir > 0 ? wipe_ease(t) : 1 - wipe_ease(t);
}
/* the other screen: the panel's picture there comes in over the list's art, just drawn */
static void draw_dock_anim_other(int os) {
	if (!dockAnim.dir || !(dockAnim.other[0] || dockAnim.other[1])) return;
	SDL_Rect all = { 0, 0, screens[os].rect.w, screens[os].rect.h };
	ui_image_alpha(os, dockAnim.other, dockAnim.ow, dockAnim.oh, "stretch", &all, alpha_of(dock_anim_k()));
}
/* Settings' first page on the other screen, drawn for the picture kept of it */
static void dock_anim_other_settings(const Config* cfg) {
	if (nScreens < 2) return;
	int icon;
	const char* name = settings_page_name(&icon);
	settings_hints();
	draw_settings_other(cfg, ui_other_screen(), name, icon);
}
/* over the list, in the panel's place */
static void draw_dock_anim(int ls) {
	SDL_Rect r = screens[ls].rect, f = dockAnim.from, to = dockAnim.to;
	float px = ui_px(ls), t = SDL_clamp((float) (ui_clock_ms() - dockAnim.at) / DOCK_ANIM_MS, 0.f, 1.f);
	bool open = dockAnim.dir > 0;
	float e = dock_anim_k();
	/* (its parts: in over the second half on the way in, out at once on the way back) */
	float parts = open ? wipe_ease((t - 0.4f) / 0.6f) : 1 - wipe_ease(t / 0.3f);
	ui_dim(ls, alpha_of(e * 150 / 255.f));
	SDL_Rect m = { f.x + (int) ((to.x - f.x) * e), f.y + (int) ((to.y - f.y) * e), f.w + (int) ((to.w - f.w) * e), f.h + (int) ((to.h - f.h) * e) };
	int rad = SDL_min((int) (f.h / 2 + (px * 10 - f.h / 2) * e), SDL_min(m.w, m.h) / 2);
	SDL_Color body = ui_theme_light() ? (SDL_Color) { 250, 250, 253, 255 } : (SDL_Color) { 22, 22, 30, 255 }; /* (the panel's glass, ui.c's KEY_PANEL) */
	/* (its rim, as the panel's glass has: the shape reads against the dimmed list) */
	int rim = SDL_max(2, (int) (px * 0.4f));
	ui_fill_round(ls, (SDL_Rect) { m.x - rim, m.y - rim, m.w + rim * 2, m.h + rim * 2 }, ui_theme_light() ? (SDL_Color) { 40, 44, 60, 60 } : (SDL_Color) { 255, 255, 255, 64 }, rad + rim);
	ui_fill_round(ls, m, body, rad);
	if (parts <= 0 || !(dockAnim.shot[0] || dockAnim.shot[1])) return;
	/* (the panel's picture where it will be, as much of it as the key has grown over: inside its
	 * round corners) */
	int in = rad * 3 / 10 + 1;
	SDL_Rect clip = { r.x + m.x + in, r.y + m.y + in, m.w - in * 2, m.h - in * 2 }, all = { 0, 0, r.w, r.h };
	if (clip.w <= 0 || clip.h <= 0) return;
	ui_clip(ls, &clip);
	ui_image_alpha(ls, dockAnim.shot, dockAnim.sw, dockAnim.sh, "stretch", &all, alpha_of(parts));
	ui_clip(ls, NULL);
}

/* The gallery's chosen clip, playing on the other screen over its picture (Android's own player:
 * android_clip_play; the owner, Dec 19, 2026: "just play the game play rather than the two
 * screens stacked"): started once the selection has rested on it a moment, the game's part of
 * it, looping, without sound; stopped when another is chosen, it's shared or deleted, or the
 * gallery closes. Where there's no player (the desktop) its picture stays. */
static char clipPlaying[1300], clipSeen[1300];
static Uint32 clipSeenAt;
static void gallery_clip_stop(void) {
	if (clipPlaying[0]) {
		fprintf(stderr, "gallery: the clip stopped\n");
#ifdef __ANDROID__
		android_clip_stop();
#endif
	}
	clipPlaying[0] = clipSeen[0] = 0;
}
static void gallery_clip(int os, SDL_Rect area) {
	bool video = false;
	const char* file = gamepage_gallery_file(&video);
	if (!file || !video) {
		gallery_clip_stop();
		return;
	}
	if (strcmp(file, clipSeen)) {
		gallery_clip_stop();
		snprintf(clipSeen, sizeof(clipSeen), "%s", file);
		clipSeenAt = ui_clock_ms();
		return;
	}
	if (clipPlaying[0] || ui_clock_ms() - clipSeenAt < 400) return;
	float crop[4];
	gamepage_gallery_crop(crop);
	snprintf(clipPlaying, sizeof(clipPlaying), "%s", file);
	fprintf(stderr, "gallery: the clip plays, its part %.3f,%.3f %.3fx%.3f\n", crop[0], crop[1], crop[2], crop[3]);
#ifdef __ANDROID__
	SDL_Rect r = screens[os].rect;
	android_clip_play(file, views[screens[os].view].offwin, r.x + area.x, r.y + area.y, area.w, area.h, crop);
#else
	(void) os, (void) area;
#endif
}

/* What the page's chosen key does. Starting the game (true): from Continue's state or a save
 * state of the strip (the game loads it as it starts, whatever Auto-load says: it was asked
 * for). The buttons open the game's achievements, its gallery or its settings. */
/* the page's Settings for this game: the pause menu's settings pages for it, over the page */
static void game_settings_open(Config* cfg, int sel) {
	const GameModule* mod = games[sel].supported ? module_own(system_for_path(games[sel].path), games[sel].code) : NULL;
	int was = behindPage;
	behindPage = BW_GAMEPAGE;
	gamesettings_run(cfg, games[sel].path, games[sel].code, mod && mod->title ? mod->title : games[sel].name);
	behindPage = was;
}

static bool page_use(Config* cfg, int item) {
	const char* state = gamepage_state(item);
	if (item == GP_GALLERY) {
		gamepage_gallery(true, 0);
		haptics_tick();
		return false;
	}
	if (item == GP_SETTINGS) {
		gameSetAsked = true; /* (Settings for this game: opened by the loop) */
		return false;
	}
	if (item == GP_VMU) {
		/* (a Dreamcast game's VMU cards, on that game: #175) */
		vmusync_open(cfg, pageGame >= 0 && pageGame < nGames ? games[pageGame].code : NULL);
		haptics_tick();
		return false;
	}
	if (item == GP_ACH) {
		achShown = gamepage_ach_file() && ra_page_open_stored(gamepage_ach_file());
		haptics_tick();
		fprintf(stderr, "game page: its achievements%s\n", achShown ? "" : " (none kept)");
		return false;
	}
	cfg->loadState[0] = 0;
	if (state && strlen(state) < sizeof(cfg->loadState)) snprintf(cfg->loadState, sizeof(cfg->loadState), "%s", state);
	fprintf(stderr, "game page: %s\n", !state ? "Start" : item == GP_CONTINUE ? "Continue" : "a save state chosen");
	pageStartItem = item;
	return true;
}

/* ---- what's asked before a game on discs starts (#259) */

static struct {
	Config* cfg;
	int game, scroll;
} askOver;
static void ask_behind(int scr) {
	/* (nothing chosen under a question: the question's key is the chosen one, as in VMU Manager) */
	int was = gamepage_sel();
	if (pageShown) gamepage_select(-1), draw_game_page(scr), gamepage_select(was);
	else draw_list(askOver.cfg, scr, -1, askOver.scroll);
}
/* the game's art, its logo and what the page says of it, as they were */
static void ask_other(int scr) {
	hints_begin(), hint(HK_A, N_("Choose")), hint(HK_B, N_("Back"));
	draw_preview(askOver.cfg, scr, askOver.game);
}

/* Which of the games under one number (Resident Evil 2: Leon or Claire,
 * DC-19), and which VMU card where two discs have one (DC-17). The game's
 * path is the disc to start after it, and cfg's state the one it goes on
 * from. False when it was put off. */
static bool ask_discs(Config* cfg, int game, int scroll) {
	GameEntry* g = &games[game];
	const DiscSet* s = discset_of(g->path);
	if (!s) return true;
	askOver.cfg = cfg, askOver.game = game, askOver.scroll = scroll;
	scroll_drop(&listScroll); /* (a finger still on the list: its lift goes to the question) */
	bool oneState = pageShown && pageStartItem >= GP_STATE && pageStartItem < GP_ACH; /* (a state chosen: it's its own game's) */
	if (s->names && s->of == 2 && discset_there(s) == 2 && !oneState) {
		startvoice_ready(discset_lead(s)); /* (its voice, the same on both, read while the player chooses) */
		int d = disc_pick(cfg, s, g->name, g->code, ask_behind, ask_other);
		if (!d) {
			startvoice_stop();
			return false;
		}
		char state[1024] = "";
		time_t when;
		discset_continue(cfg, s->path[d - 1], state, sizeof(state), &when);
		snprintf(g->path, sizeof(g->path), "%s", s->path[d - 1]);
		if (pageShown) snprintf(cfg->loadState, sizeof(cfg->loadState), "%.*s", (int) sizeof(cfg->loadState) - 1, state);
	}
	DiscCards* cards = malloc(sizeof(*cards));
	if (!cards) return true;
	discset_cards(cfg, s, cards);
	bool ok = !cards->ask || discset_ask_card(cfg, s, cards, g->name, ask_behind, ask_other);
	free(cards);
	if (!ok) startvoice_stop();
	return ok;
}

/* The page's buttons and touches, in the list's place (true: the game is to start). The D-pad
 * moves, A uses the chosen key (Continue, or a save state: it plays), B goes back to the list; a
 * tap on a key uses it. No X on the page (the owner, Dec 19, 2026: "X and its hint has no reason
 * to exist"; it starts a game from the list). In the gallery: the D-pad moves, A shares the one
 * chosen (Android's share sheet), X deletes it once asked again, B back to the page. In the
 * achievements: Up and Down a row (held, it repeats), L1 / R1 a screenful, B back. */
/* The code (#268, blow.h): Up Up Down Down Left Right Left Right B A START on a
 * Super Nintendo game's page starts it, with the cartridge to blow on. The arrows
 * go on moving; after all eight, that one B and then that one A wait for the next
 * button, however long it takes (a second was too short in the hand: the owner,
 * Dec 28, 2026). Another button than the code's, and the B closes the page. */
enum { CODE_NO, CODE_HOLD /* this press isn't the page's */, CODE_BACK /* the B's turn after all */, CODE_GO };
static int page_code(const Config* cfg) {
	static const int code[] = { B_UP, B_UP, B_DOWN, B_DOWN, B_LEFT, B_RIGHT, B_LEFT, B_RIGHT, B_B, B_A, B_START };
	const System* s = pageGame >= 0 && pageGame < nGames ? system_for_path(games[pageGame].path) : NULL;
	if (!cfg->easterEggs || !s || s->id != SYS_SNES) return codeAt = 0, CODE_NO;
	int is = CODE_NO;
	for (int b = 0; b < B_COUNT; ++b) {
		if (!btn_pressed(b)) continue;
		if (b == code[codeAt]) {
			if (++codeAt == (int) SDL_arraysize(code)) return codeAt = 0, CODE_GO;
			if (codeAt > 8) is = CODE_HOLD;
			continue;
		}
		bool held = codeAt > 8;
		codeAt = b == B_UP ? (codeAt == 2 ? 2 : 1) : 0; /* (the start of another) */
		if (held) return codeAt = 0, CODE_BACK;
	}
	return is;
}

static bool galleryAsk; /* X pressed once on the one chosen: "Delete?" */
static bool page_input(Config* cfg, int ls, int sel, int scroll) {
	Pointer p;
	if (pageAnim.dir) {
		if (pageAnim.dir > 0) page_code(cfg); /* (quick fingers: from the moment it's opened) */
		while (ui_next_pointer(&p)) {
		}
		return false;
	}
	int dx = btn_pressed(B_RIGHT) - btn_pressed(B_LEFT), dy = btn_pressed(B_DOWN) - btn_pressed(B_UP);
	bool back = btn_pressed(B_B) || btn_released(B_HOME);
	if (achShown) {
		/* the achievements page's own buttons and touches, as the pause menu hands them on */
		static int held[4];
		static bool pressedOn;
		static const int dirs[4] = { B_UP, B_DOWN, B_LEFT, B_RIGHT }, keys[4] = { RA_KEY_UP, RA_KEY_DOWN, RA_KEY_LEFT, RA_KEY_RIGHT };
		static const int btns[7] = { B_L, B_R, B_L2, B_R2, B_Y, B_A, B_B }, bkeys[7] = { RA_KEY_L1, RA_KEY_R1, RA_KEY_L2, RA_KEY_R2, RA_KEY_Y, RA_KEY_A, RA_KEY_B };
		bool two = nScreens > 1;
		int r = RA_PAGE_USED;
		for (int k = 0; k < 4; ++k) {
			held[k] = btnNow[dirs[k]] ? held[k] + 1 : 0;
			if (held[k] == 1 || (held[k] > 20 && held[k] % 4 == 0)) r = ra_page_key(keys[k], two);
		}
		for (int k = 0; k < 7 && r == RA_PAGE_USED; ++k)
			if (btn_pressed(btns[k])) r = ra_page_key(bkeys[k], two);
		if (btn_released(B_HOME) && r == RA_PAGE_USED) r = ra_page_key(RA_KEY_B, two); /* (the device's Back: as B) */
		RaHead head = ra_page_head(ls);
		while (ui_next_pointer(&p)) {
			if (p.screen != ls) continue;
			SDL_Point q = { p.x, p.y };
			if (p.kind == 1) {
				SDL_Rect bk = ra_page_head_box(&head, 0);
				char labels[3][48];
				bool tabs = ra_page_tabs(labels) >= 0, used = false;
				if (SDL_PointInRect(&q, &bk)) r = RA_PAGE_CLOSE, used = true;
				for (int t = 1; t <= 3 && tabs && !used; ++t) {
					SDL_Rect k = ra_page_head_box(&head, t);
					if (SDL_PointInRect(&q, &k)) ra_page_filter(t - 1), used = true;
				}
				pressedOn = !used;
			}
			if (!pressedOn) continue;
			if (p.kind == 2) pressedOn = false;
			int tr_ = ra_page_touch(ls, ra_page_head_area(ls, &head), p.kind, p.x, p.y, two);
			if (tr_ == RA_PAGE_CLOSE) r = RA_PAGE_CLOSE;
		}
		if (r == RA_PAGE_CLOSE) {
			ra_page_close();
			achShown = false;
			gamepage_select(GP_ACH);
			haptics_tick();
			fprintf(stderr, "game page: its achievements closed\n");
		}
		return false;
	}
	if (gamepage_gallery_open()) {
		bool share = btn_pressed(B_A), del = btn_pressed(B_X);
		if ((dx || dy) && gamepage_gallery_move(dx, dy)) galleryAsk = false;
		while (ui_next_pointer(&p)) {
			if (p.kind != 1) continue;
			int hk = hint_tapped(&p);
			if (hk == HK_A) share = true;
			if (hk == HK_X) del = true;
			if (hk == HK_B) back = true;
			if (p.screen != ls) continue;
			int hit = gamepage_gallery_hit(p.x, p.y);
			if (hit == -2) back = true;
			else if (hit >= 0 && hit != gamepage_gallery_sel()) gamepage_gallery(true, hit), galleryAsk = false, haptics_tick();
		}
		bool video = false;
		const char* file = gamepage_gallery_file(&video);
		if (share && file) {
			galleryAsk = false;
			gallery_clip_stop();
			fprintf(stderr, "game page: share %s\n", file);
#ifdef __ANDROID__
			android_share(file, video ? "video/mp4" : "image/png");
#else
			ui_osd("Sharing is on Android: the file is %s", file);
#endif
		}
		if (del && file) {
			if (!galleryAsk) galleryAsk = true;
			else galleryAsk = false, gallery_clip_stop(), gamepage_gallery_delete();
		}
		if (back) galleryAsk = false, gamepage_gallery(false, 0), gamepage_select(GP_GALLERY), haptics_tick();
		return false;
	}
	bool start = false;
	int secret = page_code(cfg);
	if (secret == CODE_GO) {
		fprintf(stderr, "game page: the code\n");
		blow_ask_for();
		return page_use(cfg, GP_CONTINUE); /* (as the page's first key: Continue, or Start) */
	}
	if (secret == CODE_BACK) {
		page_toggle(cfg, ls, sel, scroll);
		return false;
	}
	if (dx || dy) gamepage_move(dx, dy);
	if (secret == CODE_HOLD) back = btn_released(B_HOME);
	else if (btn_pressed(B_A)) start = page_use(cfg, gamepage_sel());
	while (ui_next_pointer(&p)) {
		if (p.kind != 1) continue;
		int hk = hint_tapped(&p);
		if (hk == HK_B) back = true;
		if (hk == HK_A && !start) start = page_use(cfg, gamepage_sel());
		if (p.screen != ls) continue;
		int hit = gamepage_hit(p.x, p.y);
		if (hit >= 0 && !start) gamepage_select(hit), start = page_use(cfg, hit);
	}
	if (back && !start) page_toggle(cfg, ls, sel, scroll);
	return start;
}

/* the VMU Pro sync's page (#175) with the list's Dreamcast games and
 * where each one's card is on the Duo (beside its save) */
static void vmusync_open(const Config* cfg, const char* first) {
	VmuSyncGame* list = calloc((size_t) SDL_max(1, nGames), sizeof(VmuSyncGame));
	GamePaths* gp = malloc(sizeof(GamePaths));
	int n = 0;
	const char* testDuo = vmusync_page_test_duo();
	for (int i = 0; i < nGames && list && gp; ++i) {
		const System* gs = system_for_path(games[i].path);
		if (!gs || gs->id != SYS_DC) continue;
		VmuSyncGame* g = &list[n++];
		snprintf(g->product, sizeof(g->product), "%s", games[i].code);
		snprintf(g->name, sizeof(g->name), "%s", games[i].name);
		disc_dc_date(games[i].path, g->date);
		char dir[1024], card[40];
		if (!disc_dc_card(games[i].path, card, sizeof(card))) snprintf(card, sizeof(card), "%s.A1.bin", g->product);
		const DiscSet* set = testDuo ? NULL : discset_of(games[i].path);
		DiscCards* cards = set ? malloc(sizeof(*cards)) : NULL;
		if (cards) {
			/* (a game on discs: the card it uses, and the other disc's when it has saves too, #259) */
			discset_cards(cfg, set, cards);
			int other = -1;
			for (int k = 0; k < cards->n; ++k)
				if (k != cards->use && cards->card[k].saves > 0 && (other < 0 || cards->card[k].newest > cards->card[other].newest)) other = k;
			if (cards->card[cards->use].saves <= 0) other = -1;
			snprintf(g->duo, sizeof(g->duo), "%s/%s", cards->card[cards->use].dir, card);
			g->set = set, g->disc[0] = cards->card[cards->use].disc, g->unsure = cards->ask;
			if (other >= 0) snprintf(g->other, sizeof(g->other), "%s/%s", cards->card[other].dir, card), g->disc[1] = cards->card[other].disc;
			free(cards);
			continue;
		}
		if (testDuo) {
			snprintf(dir, sizeof(dir), "%s", testDuo);
		} else {
			game_paths(cfg, games[i].path, gp);
			snprintf(dir, sizeof(dir), "%s", gp->sav);
			char* slash = strrchr(dir, '/');
			if (slash) *slash = 0;
			else snprintf(dir, sizeof(dir), ".");
		}
		snprintf(g->duo, sizeof(g->duo), "%s/%s", dir, card);
	}
	vmusync_page_open(cfg, list, n, first);
	free(list);
	free(gp);
}

/* The console menu comes up (at once: RetroDS opening), its console the chosen game's */
static void con_show(Config* cfg, int ls, int sel, int scroll, bool atOnce) {
	if (sel >= 0) conmenu_choose(games[sel].console);
	conmenu_rest();
	dockSel = -1;
	conShown = true;
	ui_set_pinch(true);
	if (atOnce) fprintf(stderr, "consoles: RetroDS opens on them, %s chosen\n", console_key(conmenu_console()));
	else con_anim_start(cfg, ls, sel, scroll);
}
/* into the chosen console's games: its tab, on the game chosen there last if it's that
 * console's, else the console's first (a shared tab) */
static void con_enter(Config* cfg, int ls, int* sel, int* scroll) {
	int c = conmenu_console(), t = console_tab(tabs, nTabs, c);
	if (t >= 0 && t != tab) tab_go(cfg, ls, t, sel, scroll);
	if (*sel < 0 || games[*sel].console != c)
		for (int i = tabAt; i < tabAt + nTab; ++i)
			if (games[i].console == c) {
				*sel = i, *scroll = keep_visible(ls, i, 0);
				break;
			}
	scroll_set(&listScroll, (float) *scroll);
	tab_keep(*sel, *scroll), tabs_write(cfg);
	dockSel = -1;
	conShown = false;
	ui_set_pinch(false);
	fprintf(stderr, "consoles: into %s's games, %s chosen\n", console_key(c), *sel >= 0 ? games[*sel].name : "none");
	con_anim_start(cfg, ls, *sel, *scroll);
}
/* The console menu's buttons and touches; the dock's button a tap was on, or -1 */
enum { CON_STAY, CON_ENTER, CON_QUIT };
static int con_input(int ls, int* go) {
	int bottom = con_bottom(ls), dock = -1;
	static bool turning; /* a finger on the other screen */
	*go = CON_STAY;
	if (dockSel < 0) {
		int dx = btn_pressed(B_RIGHT) - btn_pressed(B_LEFT), dy = btn_pressed(B_DOWN) - btn_pressed(B_UP);
		if ((dx || dy) && !conmenu_move(dx, dy) && dy > 0) dockSel = DOCK_SETTINGS;
		if (btn_pressed(B_A)) *go = CON_ENTER;
		if (btn_pressed(B_B) || btn_released(B_HOME)) *go = CON_QUIT;
	}
	Pointer p;
	while (ui_next_pointer(&p)) {
		if (p.screen != ls) {
			int hk = hint_tapped(&p);
			if (hk == HK_A) *go = CON_ENTER;
			else if (hk == HK_B) *go = CON_QUIT;
			else if (p.kind == 1 || turning) conmenu_touch(&p), turning = p.kind != 2;
			continue;
		}
		if (p.kind != 1) continue;
		SDL_Point pt = { p.x, p.y };
		SDL_Rect tb = theme_button(ls), gb = games_button(ls), sb = settings_button(ls);
		if (SDL_PointInRect(&pt, &tb)) dock = DOCK_THEME;
		else if (SDL_PointInRect(&pt, &gb)) dock = DOCK_HELP;
		else if (SDL_PointInRect(&pt, &sb)) dock = DOCK_SETTINGS;
		if (dock >= 0) {
			fprintf(stderr, "consoles: the dock, button %d (a tap)\n", dock);
			break;
		}
		int hit = conmenu_hit(ls, bottom, p.x, p.y);
		if (hit >= 0) dockSel = -1, conmenu_choose(hit), *go = CON_ENTER;
	}
	return dock;
}
/* a button pressed on the way in or out: it's there at once, and takes the press */
static void con_anim_tick(void) {
	if (!conAnim.dir) return;
	bool any = btn_released(B_HOME);
	for (int i = 0; i < B_COUNT; ++i) any = any || (i != B_HOME && btn_pressed(i));
	if (any || ui_clock_ms() - conAnim.at >= CON_ANIM_MS) con_anim_end();
}

bool library_run(Config* cfg, char* outPath, size_t outSize) {
	static const PageHost pages = { page_behind, page_other_screen, page_hint, page_header_screen, settings_head_pad, draw_shoulders, page_pill_alone, page_pill_hit };
	page_host(&pages);
	storage_check(cfg);
	haptics_none(); /* (the list as it opens, or back from a game: no tick) */
	sgdb_init(cfg);
	gamepic_init(cfg), gamepic_pause(false);
	conlogo_init(cfg);
	bool picOn = cfg->launchbox;
	int picSel = -1; /* the game whose disc or label was asked for first */
	ui_touch_follow(false); /* (the list stays on its screen, whichever is tapped) */

	/* the last game played (reselected) */
	char lastFile[1100], last[1024] = "";
	snprintf(lastFile, sizeof(lastFile), "%s/last_game.txt", cfg->stateDir);
	FILE* f = fopen(lastFile, "r");
	if (f) {
		if (fgets(last, sizeof(last), f)) last[strcspn(last, "\n")] = 0;
		fclose(f);
	}

	/* The whole library is read at start, and again when a ROM folder has
	 * changed; back from a game with the folders as they were, the list is
	 * kept and only the game just played is looked at again (its patches
	 * can be switched in the game: GEN-9). Issue #49: a big library took a
	 * while each time. */
	if (library_changed(cfg)) {
		scan(cfg);
	} else {
		for (int i = 0; i < nGames; ++i) {
			struct stat st;
			if (strcmp(games[i].path, last) || stat(games[i].path, &st) != 0) continue;
			const char* file = strrchr(games[i].path, '/');
			entry_patches(cfg, &games[i], file ? file + 1 : games[i].path, (long long) st.st_size, (long long) st.st_mtime, true);
		}
		fprintf(stderr, "library: %d game(s), folders unchanged\n", nGames);
	}
	thumbs_forget();

	/* the game played last, in its tab; when RetroDS starts, the tab lit last (#194) */
	static bool opened;
	int lead = opened ? -1 : tabs_read(cfg), sel = tab_game();
	const DiscSet* lastSet = discset_of(last);
	for (int i = 0; i < nGames; ++i) {
		const DiscSet* s = discset_of(games[i].path);
		if (s && s->names) set_entry_path(cfg, &games[i], s); /* (the one just played) */
		if (!strcmp(games[i].path, last) || (s && s == lastSet)) sel = i, tab_light(games[i].tab);
	}
	if (lead >= 0 && console_tab(tabs, nTabs, lead) >= 0 && console_tab(tabs, nTabs, lead) != tab) tab_light(console_tab(tabs, nTabs, lead)), sel = tab_game();
	opened = true;
	listMode = strcmp(cfg->libraryView, "grid") != 0;
	int ls = ui_touch_screen();
	int scroll = sel > tabAt ? keep_visible(ls, sel, 0) : 0;
	bool pressed = false, pressDock = false; /* (pressDock: the press began on the dock, #140) */
	int scrolled = -1; /* where listScroll was last seen: `scroll` changed since is a list made again, put there at once */
	scroll_set(&listScroll, 0);
	int chosen = -1;
	int waiting = -1; /* chosen, but its logo or map border isn't made yet */
	int prioSel = -2, prioScroll = -1; /* the queue last ordered for these */
	logo_pause(false); /* (back from a game: the rest of the logos) */
	bool quit = false, osQuit = false; /* (osQuit: the system's, not the player's) */
	int repeat = 0;
	bool settingsOpen = false;
	bool supportedOpen = false; /* Help (its General and Supported Games tabs) */
	int supportedSel = 1;       /* its button: 0 the list's switch (Supported Games), 1 Back */
	int dockWas = 0;            /* the panel open a turn ago: 1 Help, 2 Settings (0: neither, so the next one grows out of its key) */
	int settingsSel = 0;
	settingsMsg[0] = 0;
	updatesOpen = false;
	bool openedInSettings = openIntegrations;
	if (openIntegrations) {
		/* (a game closed to sign in to RetroAchievements: Integrations at its row, #84) */
		openIntegrations = false;
		fprintf(stderr, "library: Settings > Integrations, RetroAchievements (a game closed to sign in)\n");
		settingsOpen = true;
		setPage = SP_INTEGRATIONS, setSel = 0;
		pane_open_at(SP_INTEGRATIONS, "@ra");
		dockWas = 2;
	}
	if (setup_due(cfg)) setup_go(cfg, cfg->setupStep); /* (a fresh install's first start, or asked for: #81) */
	/* on the consoles, when RetroDS starts (#269): never back from a game, nor after one a frontend
	 * sent (library_open_in_games). After the setup where that comes first: its games are chosen there */
	conShown = false, conAnim.dir = 0;
	conFirst = conFirst && !openedInSettings && strcmp(cfg->openOn, "games");
	update_auto_check(); /* in the background, at most every ten minutes (update.c) */
	ui_on_foreground(on_front); /* and when RetroDS comes back to the front (a game sets its own) */
	ui_on_background(retrodx_left); /* (NFL 2K5 started in RetroDX: its window over RetroDS, #128) */
	retrodx_update_check(cfg); /* (a newer RetroDX, for players who have it: #128) */
#ifdef RETRODS_UPDATES
	int restartIn = -1; /* frames until the restart into an installed update */
#endif

	pageShown = achShown = false, pageK = 0, pageAnim.dir = 0, pageStartItem = -1, listKeyBare = false; /* (#170: the list opens as the list) */
	gamepage_close();
	if (vmusync_page_test() && !vmusync_page_is_open()) vmusync_open(cfg, NULL); /* (#175: a test's page, its cards staged) */

	for (int i = 0; i < nGames; ++i) want_pictures(&games[i], false);
	while (!quit && chosen < 0) {
		page_tick();
		if (conFirst && !setupOpen) {
			conFirst = false;
			if (conmenu_there()) con_show(cfg, ls, sel, scroll, true);
		}
		if (conShown && !conmenu_there()) conShown = false, conAnim.dir = 0, ui_set_pinch(false), conmenu_close(false); /* (its games gone: a folder changed) */
		conmenu_want_logos();
		if (cfg->launchbox != picOn) { /* (switched in Settings) */
			picOn = cfg->launchbox, picSel = -1;
			gamepic_init(cfg), conlogo_init(cfg);
			for (int i = 0; i < nGames; ++i) want_pictures(&games[i], false);
		}
		if (sel != picSel && sel >= 0 && sel < nGames) picSel = sel, want_pictures(&games[sel], true);
		{
			static unsigned crcSeen;
			unsigned cg = rom_crc_generation();
			if (cg != crcSeen) { /* a ROM's checksum worked out (GEN-8) */
				crcSeen = cg;
				rom_crc_save(cfg);
			}
		}
		if (logo_generation() != logoGen) { /* a logo finished extracting */
			logoGen = logo_generation();
			thumbs_forget();
			free_tiles();
		}
		if (!ui_events()) {
			quit = osQuit = true;
			break;
		}
		/* (before the buttons are read again: the turn that moved the selection is the one whose L1 / R1 count) */
		list_haptics(ls, sel, waiting >= 0, supportedOpen, supportedSel, settingsOpen, settingsSel);
		ui_tick();
		ui_read_buttons();
		con_anim_tick();
		ra_idle(); /* sign-in answers (at start-up, or from Settings) */
		ls = ui_touch_screen();
		ListGeom g = list_geom(ls);
		retrodx_poll(cfg); /* (Settings > Integrations > RetroDX's work: downloads, the installer, RetroDX's answers) */
		{
			char m[400];
			bool ok;
			if (retrodx_row_message(m, sizeof(m), &ok)) snprintf(integMsg, sizeof(integMsg), "%.290s", m), integOk = ok;
		}
		/* the color (#194): the chosen game's console's, or the player's; Integrations' RetroDX in its own */
		if (retrodx_active() || (settingsOpen && setPage == SP_INTEGRATIONS && paneSel == RDX_GROUP)) console_accent_retrodx();
		else console_accent(cfg, conShown || conAnim.dir ? conmenu_console() : sel >= 0 && sel < nGames ? games[sel].console : CONSOLE_SNES, settingsOpen || supportedOpen || setupOpen || updatesOpen);

		if (vmusync_page_is_open()) {
			/* #175: the VMU Pro sync's page in place of the list */
			vmusync_page_input(ls);
			ui_clear();
			if (vmusync_page_is_open()) vmusync_page_draw(ls);
			else draw_list(cfg, ls, sel, scroll);
			list_present();
			SDL_Delay(15);
			continue;
		}
		if (retrodx_closed()) {
			/* back from NFL 2K5: its start undone, over black (its last picture is RetroDX's: #277) */
			ui_clear();
			wipe_close(cfg);
		}
		/* The first time games are listed, their logos and map borders are
		 * pulled out of the ROMs in the background, the ones on screen
		 * first. A game started before its own are ready waits for them
		 * (and for the one under way, so the game doesn't compete with it
		 * for the CPU: that made the audio crackle); the rest wait for the
		 * game list (logo_pause). */
		{
			ListGeom lg = list_geom(ls);
			scroll_bounds(&listScroll, ls, (float) (lg.m * 2 + (nTab + lg.cols - 1) / lg.cols * lg.rowH - lg.gap), (float) lg.listH, 0);
			if (!pressed) scroll_drop(&listScroll);
			if (scroll != scrolled) scroll_set(&listScroll, (float) scroll);
			scroll = scrolled = scroll_at(&listScroll);
		}
		if ((sel != prioSel || scroll != prioScroll) && !scroll_fast(&listScroll)) {
			prioritise(ls, sel, scroll);
			prioSel = sel, prioScroll = scroll;
		}
		if (waiting >= 0) {
			if (!logo_busy(games[waiting].code) && !logo_busy(NULL)) {
				chosen = waiting;
				break;
			}
			Pointer p;
			while (ui_next_pointer(&p)) {
			}
			if (btn_pressed(B_B) || btn_released(B_HOME)) waiting = -1, logo_pause(false), gamepic_pause(false), wipe_cancel(), startvoice_stop(), cfg->loadState[0] = 0;
			if (waiting >= 0 && wipe_active()) {
				/* (#95: the start's band, waiting at the left edge for the game's logo) */
				ui_clear();
				wipe_draw_full();
				list_present();
				wipe_pace();
				continue;
			}
			ui_clear();
			if (pageShown) draw_game_page(ls);
			else draw_list(cfg, ls, sel, scroll);
			if (nScreens > 1) draw_preview(cfg, ui_other_screen(), sel);
			for (int s = 0; s < nScreens && waiting >= 0; ++s) draw_wait(s, games[waiting].name);
			list_present();
			SDL_Delay(15);
			continue;
		}

		if (retrodx_active()) {
			/* NFL 2K5 starting in RetroDX (#128): the one-time setup on the list's screen, its
			 * console as any game's (#277), then the handoff */
			retrodx_frame(cfg);
			pressed = false;
			ui_clear();
			if (retrodx_animation_due()) {
				ListGeom lg = list_geom(ls);
				wipe_from_key(ls, tile_rect(&lg, sel, scroll));
				wipe_start_code(cfg, games[sel].path, games[sel].code, true);
				bool played = wipe_active();
				if (played) {
					gamepic_pause(true);
					listKeyBare = wipe_key_out();
					draw_list(cfg, ls, sel, scroll);
					listKeyBare = false;
					if (nScreens > 1) draw_preview(cfg, ui_other_screen(), sel);
					wipe_snapshot();
					wipe_hand_over(draw_black);
					gamepic_pause(false);
				}
				retrodx_animated(cfg, played);
				ui_clear();
			}
			if (!retrodx_black()) {
				draw_list(cfg, ls, sel, scroll);
				if (nScreens > 1) draw_preview(cfg, ui_other_screen(), sel);
				retrodx_draw(cfg);
			}
			list_present();
			SDL_Delay(15);
			continue;
		}

#ifdef RETRODS_UPDATES
		/* an automatic check found a new version: ask (on the game list) */
		if (!updatesOpen && !settingsOpen && update_notice_pending()) {
			update_notice_seen();
			updates_open(true);
		}
		if (updatesOpen) {
			if (!updates_input(ls)) updatesOpen = false;
			UpdateInfo u;
			update_info(&u);
#ifndef __ANDROID__ /* (Android: its installer replaces the app) */
			if (u.state == UPD_DONE && restartIn < 0) restartIn = 90;
#endif
			if (restartIn > 0 && --restartIn == 0) {
				quit = true; /* main() starts the new version */
				break;
			}
			pressed = false;
			ui_clear();
			draw_list(cfg, ls, sel, scroll);
			if (settingsOpen && updatesOpen) draw_settings(cfg, ls, settingsSel);
			if (updatesOpen) draw_updates(ls, updatesSel);
			if (updatesOpen) updates_hints(updatesSel);
			hintPillOff = updatesOpen && !hintsAsked.n; /* (installing: nothing to press, no pill) */
			/* the other screen: the brand header or What's new (the page's layout), or the list's art */
			if (nScreens > 1 && updatesOpen && upd_layout() != 'b') draw_updates_other(cfg, ui_other_screen());
			else if (nScreens > 1) draw_preview(cfg, ui_other_screen(), sel);
			hintPillOff = false;
			list_present();
			SDL_Delay(15);
			continue;
		}
#endif
#ifdef __ANDROID__
		if (foldersOpen) {
			if (settings_poll(cfg)) {
				/* a new ROM folder: list it */
				list_again(cfg, ls, &sel, &scroll);
				snprintf(settingsMsg, sizeof(settingsMsg), trn("%d game found.", "%d games found.", nGames), nGames);
			}
			if (!pickPending && !folders_input(cfg, ls)) foldersOpen = false;
			pressed = false;
			ui_clear();
			draw_list(cfg, ls, sel, scroll);
			draw_settings(cfg, ls, settingsSel);
			if (foldersOpen) draw_folders(cfg, ls, foldersSel);
			hints_begin(), hint(HK_A, N_("Choose")), hint(HK_B, N_("Back"));
			if (nScreens > 1) draw_settings_other(cfg, ui_other_screen(), "Folders", GAME_ICON_SYSTEM);
			list_present();
			SDL_Delay(15);
			continue;
		}
#endif
		if (setupAsked) {
			/* (Settings > System > Setup: Settings closes, the setup opens at its first step) */
			setupAsked = false;
			settingsOpen = false, setPage = SP_HOME;
			setup_go(cfg, 0);
		}
		if (setupOpen) {
			/* the setup (#81): its page on the list's screen, its picture on the other */
#ifdef __ANDROID__
			if (settings_poll(cfg)) suGamesChanged = true; /* (a ROM folder chosen in Android's picker) */
			if (!pickPending && settingsMsg[0]) snprintf(suMsg, sizeof(suMsg), "%s", settingsMsg), suMsgOk = false, settingsMsg[0] = 0;
#endif
			if (suGamesChanged || setRescan) {
				/* (the folders, or Games shown: the list made again behind the setup) */
				suGamesChanged = setRescan = false;
				list_again(cfg, ls, &sel, &scroll);
				if (setupStep == SU_GAMES) snprintf(suMsg, sizeof(suMsg), trn("%d game found.", "%d games found.", nGames), nGames), suMsgOk = nGames > 0;
			}
			if (!setup_input(cfg, ls)) {
				setupOpen = false, suFrom = -1, setup_anim_free();
				setup_mark_done(cfg, suDone ? "done" : "skipped");
				if (suDone) {
					/* Done: the setup's last page, then the band across both screens to the list */
					suDone = false;
					setupOpen = true;
					if (conFirst && conmenu_there()) conFirst = false, con_show(cfg, ls, sel, scroll, true); /* (what the band leaves) */
					setup_end(cfg, ls, sel, scroll);
					setupOpen = false;
				}
				haptics_none();
				continue;
			}
			pressed = false;
			ui_clear();
			setup_draw(cfg, ls, sel, scroll);
			list_present();
			SDL_Delay(15);
			continue;
		}
		if (supportedOpen) {
			/* Help: L1 / R1 (or a tap) between its tabs; on Supported Games,
			 * Up / Down or a finger scroll the list, Left / Right between the
			 * list's switch (show_all, kept for all games, the list made
			 * again) and Back; A presses, B, SELECT or a
			 * tap outside closes it */
			bool flip = false, wasOpen = dockWas == 1;
			if (!wasOpen) {
				/* just opened: it grows out of its key in the dock */
				ui_clear();
				draw_list(cfg, ls, sel, scroll);
				draw_help(cfg, ls, supportedSel);
				dock_anim_start(cfg, ls, 0, true, -1);
			}
			dockWas = 1;
			dock_anim_tick();
			if (wasOpen) dock_anim_hurry();
			bool growing = dockAnim.dir != 0; /* (on its way in: a tap waits for it) */
			if (!growing && (btn_pressed(B_L) || btn_pressed(B_R))) help_show(!helpTab), supportedSel = 1;
			if (!growing && helpTab == HELP_GAMES && (btn_pressed(B_LEFT) || btn_pressed(B_RIGHT))) supportedSel = !supportedSel;
			if (helpTab == HELP_GENERAL) supportedSel = 1;
			for (int k = 0; k < 2; ++k) {
				helpHeld[k] = !growing && helpTab == HELP_GAMES && btnNow[k ? B_DOWN : B_UP] ? helpHeld[k] + 1 : 0;
				if (helpHeld[k] != 1 && !(helpHeld[k] > 15 && helpHeld[k] % 3 == 0)) continue;
				float was = scroll_target(&helpScroll);
				scroll_to(&helpScroll, was + (k ? 1 : -1) * (int) ui_px(ls) * 14);
				if (scroll_target(&helpScroll) != was) fprintf(stderr, "help: Supported Games scrolled to %d of %d (D-pad)\n", (int) scroll_target(&helpScroll), (int) helpScroll.max);
			}
			if (!growing && btn_pressed(B_A)) {
				if (supportedSel == 0) flip = true;
				else supportedOpen = false;
			}
			if (!growing && (btn_pressed(B_B) || btn_pressed(B_SELECT) || btn_released(B_HOME))) supportedOpen = false;
			Pointer sp;
			while (ui_next_pointer(&sp)) {
				/* (a drag on the list scrolls it, wherever it ends: only a touch's start presses anything) */
				if (sp.kind == 3) scroll_move(&helpScroll, sp.y);
				if (sp.kind == 2) scroll_up(&helpScroll, sp.y);
				if (growing || sp.screen != ls || sp.kind != 1) continue;
				SDL_Point pt = { sp.x, sp.y };
				SDL_Rect area = help_area(ls);
				if (helpTab == HELP_GAMES && SDL_PointInRect(&pt, &area)) scroll_down(&helpScroll, sp.y);
				SDL_Rect fb = help_button(ls, 0), bb = help_button(ls, 1), panel = set_panel(ls);
				bool tab = false;
				for (int t = 0; t < 2; ++t) {
					SDL_Rect tr_ = help_tab(ls, t);
					if (SDL_PointInRect(&pt, &tr_)) help_show(t), supportedSel = 1, tab = true;
				}
				if (tab) continue;
				if (helpTab == HELP_GAMES && SDL_PointInRect(&pt, &fb)) flip = true;
				else if (SDL_PointInRect(&pt, &bb) || !SDL_PointInRect(&pt, &panel)) supportedOpen = false;
			}
			if (flip) {
				cfg->showAll = !cfg->showAll;
				setting_changed(cfg, config_setting("show_all"));
				setRescan = false;
				list_again(cfg, ls, &sel, &scroll);
				supportedOpen = false;
				fprintf(stderr, "library: %s\n", cfg->showAll ? "every game listed" : "only the supported games listed");
			} else if (!supportedOpen) {
				/* closed: it goes back into its key */
				ui_clear();
				draw_list(cfg, ls, sel, scroll);
				draw_help(cfg, ls, supportedSel);
				dock_anim_start(cfg, ls, 0, false, -1);
			}
			pressed = false;
			ui_clear();
			draw_list(cfg, ls, sel, scroll);
			if (dockAnim.dir) draw_dock_anim(ls);
			else if (supportedOpen) draw_help(cfg, ls, supportedSel);
			if (supportedOpen) {
				hints_begin();
				if (helpTab == HELP_GAMES) hint(HK_A, N_("Choose")); /* (the list's switch, or Back; General has only Back) */
				hint(HK_B, N_("Back")), hint(HK_LR, N_("Tabs"));
			}
			if (nScreens > 1) draw_preview(cfg, ui_other_screen(), sel);
			list_present();
			SDL_Delay(15);
			continue;
		}
		if (sgdb_picker_is_open()) {
			if (!sgdb_picker_input(ls)) {
				free_tiles(); /* (a logo chosen: the grid's again) */
				artFor = -2;
			}
			pressed = false;
			ui_clear();
			draw_list(cfg, ls, sel, scroll);
			sgdb_picker_draw(ls);
			if (sgdb_picker_is_open()) hints_begin(), hint(HK_A, sgdb_picker_on_setting() ? N_("Change") : N_("Choose")), hint(HK_B, N_("Back")), hint(HK_LR, N_("Tabs"));
			if (nScreens > 1) draw_preview(cfg, ui_other_screen(), sel);
			list_present();
			SDL_Delay(15);
			continue;
		}
		if (settingsOpen && setPage != SP_SYSTEM) {
			if (dockWas != 2 && setPage == SP_HOME) {
				/* just opened, at its first page: it grows out of its key in the dock */
				ui_clear();
				draw_list(cfg, ls, sel, scroll);
				draw_set_home(ls, setSel);
				dock_anim_other_settings(cfg);
				dock_anim_start(cfg, ls, 1, true, nScreens > 1 ? ui_other_screen() : -1);
			}
			bool setWas = dockWas == 2;
			dockWas = 2;
			dock_anim_tick();
			if (setWas) dock_anim_hurry();
			if (dockAnim.dir) {
				/* (on its way in: a tap waits for it) */
				Pointer sp;
				while (ui_next_pointer(&sp)) {
				}
			} else if (!settings_pages_input(cfg, ls)) {
				settingsOpen = false;
				if (setRescan) {
					setRescan = false;
					list_again(cfg, ls, &sel, &scroll);
				} else if (setPage == SP_HOME) {
					/* closed from its first page: it goes back into its key */
					ui_clear();
					draw_list(cfg, ls, sel, scroll);
					draw_set_home(ls, setSel);
					dock_anim_other_settings(cfg);
					dock_anim_start(cfg, ls, 1, false, nScreens > 1 ? ui_other_screen() : -1);
				}
			}
			if (settingsOpen && setPage == SP_SYSTEM) settingsSel = 0; /* (just opened) */
			pressed = false;
			ui_clear();
			draw_list(cfg, ls, sel, scroll);
			if (dockAnim.dir) draw_dock_anim(ls);
			else if (settingsOpen && setPage == SP_HOME) draw_set_home(ls, setSel);
			else if (settingsOpen && setPage < SP_SYSTEM && setPages[setPage].groups) draw_pane_page(cfg, ls, setPage);
			else if (settingsOpen && setPage < SP_SYSTEM) draw_set_page(cfg, ls, setPage, setSel);
			else if (settingsOpen) draw_settings(cfg, ls, settingsSel); /* System, just opened: its panel from the first frame */
			if (settingsOpen) settings_hints();
			int icon;
			const char* name = settings_page_name(&icon);
			if (nScreens > 1 && dockAnim.dir) draw_preview(cfg, ui_other_screen(), sel), draw_dock_anim_other(ui_other_screen()); /* (its header comes in over the art) */
			else if (nScreens > 1 && settingsOpen && setPage == SP_LOOK) draw_look_other(cfg, ui_other_screen(), sel);
			else if (nScreens > 1 && settingsOpen) draw_settings_other(cfg, ui_other_screen(), name, icon);
			else if (nScreens > 1) draw_preview(cfg, ui_other_screen(), sel);
			list_present();
			SDL_Delay(15);
			continue;
		}
		if (settingsOpen) {
			if (settings_poll(cfg)) {
				/* a new ROM folder: list it */
				list_again(cfg, ls, &sel, &scroll);
				snprintf(settingsMsg, sizeof(settingsMsg), trn("%d game found.", "%d games found.", nGames), nGames);
			}
			/* (a bug report's note being typed: nothing else is taken meanwhile) */
			bool typing = app_bug_poll(cfg);
			/* rows sharing a slot (Save States | RetroArch's State Folder, Reset | Delete): Left / Right
			 * between them, Up / Down to the slot above or below (Back's is the last) */
			if (!typing) {
				int sl = row_slot(settingsSel), nSl = row_slot(nRows) + 1;
				if (settingsSel < nRows && (btn_pressed(B_LEFT) || btn_pressed(B_RIGHT))) {
					int other = row_second(settingsSel) ? settingsSel - 1 : (settingsSel + 1 < nRows && row_second(settingsSel + 1) ? settingsSel + 1 : settingsSel);
					settingsSel = other;
				}
				int dy = btn_pressed(B_DOWN) ? 1 : btn_pressed(B_UP) ? -1 : 0;
				if (dy) {
					int want = (sl + dy + nSl) % nSl, pick = nRows;
					for (int i = 0; i < nRows; ++i)
						if (row_slot(i) == want && !row_second(i)) { pick = i; break; }
					settingsSel = pick;
				}
			}
			if (!typing && (btn_pressed(B_A) || btn_pressed(B_START))) {
				if (settingsSel < nRows) settings_activate(cfg, settingsSel);
				else setPage = SP_HOME, setSel = SP_SYSTEM;
			}
			if (!typing && (btn_pressed(B_B) || btn_pressed(B_SELECT) || btn_released(B_HOME))) setPage = SP_HOME, setSel = SP_SYSTEM;
			Pointer p;
			while (ui_next_pointer(&p)) {
				if (typing || p.screen != ls || p.kind != 1) continue;
				SettingsGeom sg = settings_geom(ls);
				SDL_Point pt = { p.x, p.y };
				int hit = -1;
				for (int i = 0; i < nRows; ++i) {
					if (SDL_PointInRect(&pt, &sg.row[i])) hit = i;
				}
				if (hit >= 0) settingsSel = hit, settings_activate(cfg, hit);
				else if (SDL_PointInRect(&pt, &sg.back) || !SDL_PointInRect(&pt, &sg.panel)) settingsSel = nRows, setPage = SP_HOME, setSel = SP_SYSTEM;
			}
			pressed = false;
			ui_clear();
			draw_list(cfg, ls, sel, scroll);
			if (settingsOpen) draw_settings(cfg, ls, settingsSel);
			if (settingsOpen) settings_hints();
			if (nScreens > 1 && settingsOpen) draw_settings_other(cfg, ui_other_screen(), "System", GAME_ICON_SYSTEM);
			else if (nScreens > 1) draw_preview(cfg, ui_other_screen(), sel);
			app_bug_frame(cfg); /* (a bug report's picture: the screens as just drawn) */
			list_present();
			SDL_Delay(15);
			continue;
		}
		/* A game's page (#170): A (or a tap) on a game opens it, X starts the game straight away
		 * (the owner, Dec 18, 2026; X switched list and grid until then: that's the dock's button
		 * alone now). While the page is open the buttons and touches are its own. */
		int openFor = -1;
		if (gameSetAsked) {
			gameSetAsked = false;
			game_settings_open(cfg, sel);
			continue;
		}
		if (pageShown) {
			pressed = false;
			if (page_input(cfg, ls, sel, scroll)) chosen = sel;
			goto started;
		}
		/* the dock: R2 down to it (on Settings), L2 back up to the game
		 * selected (in view again); in it Left / Right, A presses, Up or B
		 * back up too */
		if (btn_pressed(B_R2)) {
			if (dockSel < 0) dockSel = DOCK_SETTINGS;
			continue;
		}
		if (btn_pressed(B_L2) && dockSel >= 0) {
			dockSel = -1;
			if (sel >= 0) scroll = scrolled = glide_visible(ls, sel);
			continue;
		}
		if (!conShown && tab_bar() && (btn_pressed(B_L) || btn_pressed(B_R))) {
			/* L1 / R1: the tabs, going round (from the dock too: back up in the list) */
			dockSel = -1;
			tab_go(cfg, ls, (tab + (btn_pressed(B_R) ? 1 : nTabs - 1)) % nTabs, &sel, &scroll);
			continue;
		}
		int dockUse = -1; /* the dock's button pressed */
		if (dockSel >= 0) {
			if (btn_pressed(B_LEFT)) dockSel = dock_step(dockSel, -1);
			if (btn_pressed(B_RIGHT)) dockSel = dock_step(dockSel, 1);
			if (btn_pressed(B_UP) || btn_pressed(B_B) || btn_released(B_HOME)) {
				dockSel = -1;
				if (sel >= 0) scroll = scrolled = glide_visible(ls, sel);
				continue;
			}
			if (btn_pressed(B_A)) dockUse = dockSel;
		}
		int conGo = CON_STAY;
		if (conShown && dockUse < 0) dockUse = con_input(ls, &conGo);
		if (dockUse >= 0) {
			if (dockUse == DOCK_THEME) toggle_theme(cfg);
			else if (dockUse == DOCK_VIEW) toggle_view(cfg), scroll = sel >= 0 ? keep_visible(ls, sel, 0) : 0;
			else if (dockUse == DOCK_CONSOLES) con_show(cfg, ls, sel, scroll, false);
			else if (dockUse == DOCK_VMU) vmusync_open(cfg, sel >= 0 ? games[sel].code : NULL);
			else if (dockUse == DOCK_HELP) supportedOpen = true, supportedSel = 1, help_show(HELP_GAMES);
			else settingsOpen = true, setPage = SP_HOME, setSel = 0, settingsSel = 0, settingsMsg[0] = 0, integMsg[0] = 0;
			continue;
		}
		if (btn_pressed(B_SELECT)) {
			supportedOpen = true, supportedSel = 1, help_show(HELP_GAMES);
			continue;
		}
		if (btn_pressed(B_START)) {
			settingsOpen = true;
			setPage = SP_HOME, setSel = 0;
			settingsSel = 0;
			settingsMsg[0] = 0;
			integMsg[0] = 0;
			continue;
		}
		if (conShown) {
			/* (the console menu: the list's own buttons and touches aren't there) */
			pressed = false;
			if (conGo == CON_ENTER) con_enter(cfg, ls, &sel, &scroll), scrolled = scroll;
			if (conGo == CON_QUIT) quit = true;
			goto started;
		}
		if (btn_pressed(B_Y) && cfg->sgdbOn) {
			if (!open_art_picker(cfg, sel)) {
				/* (no key yet: where it's entered) */
				settingsOpen = true;
				setPage = SP_INTEGRATIONS, setSel = 0;
				pane_open_at(SP_INTEGRATIONS, "@sgdb_key");
			}
			continue;
		}

		if (nGames && dockSel < 0) {
			/* up/down: a row, left/right: a column, L/R: a screenful (with one
			 * tab); Down from the last row: the dock */
			int dir = 0;
			if (btn_pressed(B_DOWN) && (sel < 0 || (sel - tabAt) / g.cols == (nTab - 1) / g.cols)) {
				dockSel = DOCK_SETTINGS;
				continue;
			}
			if (btn_pressed(B_DOWN)) dir = g.cols, repeat = 0;
			if (btn_pressed(B_UP)) dir = -g.cols, repeat = 0;
			if (btn_pressed(B_RIGHT)) dir = 1, repeat = 0;
			if (btn_pressed(B_LEFT)) dir = -1, repeat = 0;
			bool held = btnNow[B_DOWN] || btnNow[B_UP] || btnNow[B_LEFT] || btnNow[B_RIGHT];
			if (dir) listRepeat = false;
			if (held && ++repeat > 18 && repeat % 6 == 0) {
				dir = btnNow[B_DOWN] ? g.cols : btnNow[B_UP] ? -g.cols : btnNow[B_RIGHT] ? 1 : -1;
				listRepeat = true; /* (the top screen's art waits for the selection to rest, #98) */
			}
			if (held && g.railW && repeat > 90 && (btnNow[B_DOWN] || btnNow[B_UP])) {
				/* a long tab, held a second and a half: a letter at a time, down its side (past the last one, by rows) */
				int k = letter_at(sel), to = btnNow[B_DOWN] ? k + 1 : sel > letters[k].game ? k : k - 1;
				if (to >= 0 && to < nLetters) {
					dir = 0;
					if (repeat % 9 == 0) letter_go(ls, to, &sel), scroll = scrolled = scroll_at(&listScroll);
				}
			}
			listHeld = held;
			if (btn_pressed(B_R)) dir = g.cols * g.visibleRows;
			if (btn_pressed(B_L)) dir = -g.cols * g.visibleRows;
			if (dir) {
				sel += dir;
				sel = SDL_clamp(sel, tabAt, tabAt + nTab - 1);
				scroll = scrolled = glide_visible(ls, sel);
			}
			if (btn_pressed(B_A)) openFor = sel; /* (its page; START: Settings) */
			if (btn_pressed(B_X) && sel >= 0) chosen = sel, pageStartItem = -1; /* (played straight away) */
		}
		if (dockSel < 0 && (btn_pressed(B_B) || btn_released(B_HOME))) {
			/* (#269: up to the consoles, where there's a menu of them; it quits from there) */
			if (!conmenu_there()) quit = true;
			else con_show(cfg, ls, sel, scroll, false);
			if (!quit) goto started;
		}

		Pointer p;
		while (ui_next_pointer(&p)) {
			if (p.screen != ls) {
				/* a tap on the top screen's art: its picker */
				if (p.kind == 1 && nScreens > 1 && p.screen == ui_other_screen() && sgdb_active(cfg) && heroPic.path[0] && open_art_picker(cfg, sel)) break;
				continue;
			}
			if (p.kind == 1) {
				SDL_Rect sb = settings_button(ls), vb = view_button(ls), tb = theme_button(ls), gb = games_button(ls), cb = consoles_button(ls), mb = vmu_button(ls);
				SDL_Point pt = { p.x, p.y };
				if (dock_has(DOCK_VMU) && SDL_PointInRect(&pt, &mb)) {
					fprintf(stderr, "library: the dock's VMU Manager (a tap)\n");
					vmusync_open(cfg, sel >= 0 ? games[sel].code : NULL);
					pressed = false;
					break;
				}
				if (dock_has(DOCK_CONSOLES) && SDL_PointInRect(&pt, &cb)) {
					fprintf(stderr, "library: the dock's consoles button (a tap)\n");
					con_show(cfg, ls, sel, scroll, false);
					pressed = false;
					break;
				}
				if (SDL_PointInRect(&pt, &gb)) {
					/* Help: Supported Games, General */
					fprintf(stderr, "library: the dock's Help (a tap)\n");
					supportedOpen = true;
					supportedSel = 1;
					help_show(HELP_GAMES);
					pressed = false;
					break;
				}
				if (SDL_PointInRect(&pt, &tb)) {
					fprintf(stderr, "library: the dock's theme button (a tap)\n");
					toggle_theme(cfg);
					pressed = false;
					break;
				}
				if (SDL_PointInRect(&pt, &vb)) {
					fprintf(stderr, "library: the dock's list / grid button (a tap)\n");
					toggle_view(cfg);
					scroll = sel >= 0 ? keep_visible(ls, sel, 0) : 0;
					pressed = false;
					break;
				}
				if (SDL_PointInRect(&pt, &sb)) {
					fprintf(stderr, "library: the dock's Settings (a tap)\n");
					settingsOpen = true;
					setPage = SP_HOME, setSel = 0;
					settingsSel = 0;
					settingsMsg[0] = 0;
					pressed = false;
					break;
				}
				if (on_tab_bar(ls, p.x, p.y)) {
					int hit = tab_hit(ls, p.x, p.y);
					if (hit != -3) {
						fprintf(stderr, "library: the tabs' bar (a tap)\n");
						dockSel = -1;
						tab_go(cfg, ls, hit >= 0 ? hit : (tab + (hit == -2 ? 1 : nTabs - 1)) % nTabs, &sel, &scroll);
						pressed = false;
						break;
					}
				}
				int letter = letter_hit(ls, &g, p.x, p.y, false);
				if (letter >= 0 && !on_dock(ls, p.x, p.y)) {
					railHeld = true, pressed = false, dockSel = -1;
					letter_go(ls, letter, &sel), scroll = scrolled = scroll_at(&listScroll);
					continue;
				}
				pressed = true;
				pressDock = on_dock(ls, p.x, p.y) || on_tab_bar(ls, p.x, p.y); /* (a drag from there still scrolls; a tap chooses no game) */
				scroll_down(&listScroll, p.y);
			} else if (railHeld && p.kind >= 2) {
				letter_go(ls, letter_hit(ls, &g, p.x, p.y, true), &sel), scroll = scrolled = scroll_at(&listScroll);
				if (p.kind == 2) railHeld = false;
			} else if (p.kind == 3 && pressed) {
				scroll_move(&listScroll, p.y);
				scroll = scrolled = scroll_at(&listScroll);
			} else if (p.kind == 2 && pressed) {
				pressed = false;
				if (scroll_up(&listScroll, p.y)) continue; /* (a drag, or it was caught moving) */
				/* (a game anywhere down the screen, beside or between the
				 * dock's pieces too: the dock's own are its, #140) */
				if (pressDock || on_dock(ls, p.x, p.y) || on_tab_bar(ls, p.x, p.y)) {
					fprintf(stderr, "library: a tap on the %s, between its buttons: no game\n", on_tab_bar(ls, p.x, p.y) ? "tabs' bar" : "dock");
				} else if (p.y < screens[ls].rect.h) {
					for (int i = tabAt; i < tabAt + nTab; ++i) {
						SDL_Rect t = tile_rect(&g, i, scroll);
						if (p.x >= t.x && p.x < t.x + t.w && p.y >= t.y && p.y < t.y + t.h) {
							sel = i;
							openFor = i;
						}
					}
					if (openFor >= 0) fprintf(stderr, "library: %s chosen (a tap%s)\n", games[openFor].name, p.y >= g.dockTop ? ", beside the dock" : "");
				}
			}
		}

		if (openFor >= 0) {
			/* (NFL 2K5 plays in RetroDX and has no page: A starts it, as X) */
			if (retrodx_code(games[openFor].code)) chosen = openFor, pageStartItem = -1;
			else page_toggle(cfg, ls, openFor, scroll);
		}
	started:
		if (chosen >= 0 && retrodx_code(games[chosen].code)) {
			/* NFL 2K5: played in RetroDX, not here (#128); the list stays, remembering it */
			FILE* lf = fopen(lastFile, "w");
			if (lf) fprintf(lf, "%s\n", games[chosen].path), fclose(lf);
			retrodx_start(cfg, games[chosen].path, ls);
			sel = chosen;
			chosen = -1;
			continue;
		}
		if (chosen >= 0 && !ask_discs(cfg, chosen, scroll)) {
			/* (put off: where it was chosen) */
			chosen = -1, pageStartItem = -1;
			cfg->loadState[0] = 0;
			continue;
		}
		if (chosen >= 0) {
			/* (#170: the band leaves from the key the game was started with: the page's, or the
			 * game's row or tile on the list) */
			wipe_from_key(ls, pageShown ? gamepage_item_rect(pageStartItem) : tile_rect(&g, chosen, scroll));
			wipe_start_code(cfg, games[chosen].path, games[chosen].code, true); /* (#95: the band; #267: the game's console) */
			if (wipe_speaks()) startvoice_begin(games[chosen].path); /* (#263) */
			else startvoice_stop();
			/* (its own jobs first, and nothing else started meanwhile) */
			logo_pause(true), gamepic_pause(true);
			logo_front(games[chosen].code, true);
			if (logo_busy(games[chosen].code) || logo_busy(NULL)) waiting = chosen, chosen = -1;
		}

		list_mark(LP_INPUT);
		if (ui_script_shot_pending() && !conShown && !conAnim.dir) list_shot_note(ls, sel, scroll);
		dockWas = 0;
		dock_anim_tick();
		if (dockAnim.dir > 0) dockAnim.dir = 0; /* (a panel that closed on its way in) */
		ui_clear();
		bool keyOut = wipe_key_out() && wipe_snapshot_due(); /* (the frame kept for the start: its key bare) */
		if (conAnim.dir) {
			draw_con_anim(ls);
		} else if (pageAnim.dir) {
			draw_page_anim(ls);
		} else if (pageShown) {
			gamepage_bare(keyOut ? pageStartItem : -1);
			draw_game_page(ls);
			gamepage_bare(-1);
		} else {
			listKeyBare = keyOut;
			draw_list(cfg, ls, sel, scroll);
			listKeyBare = false;
			if (dockAnim.dir < 0) draw_dock_anim(ls); /* (Settings or Help on its way back into its key) */
		}
		draw_notice(ls);
		list_mark(LP_LIST);
		if (pageShown && gamepage_gallery_open()) {
			/* (X asked once: "Delete?", then X again deletes) */
			hints_begin(), hint(HK_A, N_("Share")), hint(HK_X, galleryAsk ? N_("Delete?") : N_("Delete")), hint(HK_B, N_("Back"));
		} else if (pageShown && pageK > 0.5f) {
			int it = gamepage_sel();
			const char* go = gamepage_continues() ? N_("Continue") : N_("Start");
			hints_begin(), hint(HK_A, it == GP_CONTINUE ? go : it < GP_ACH ? N_("Load") : N_("Choose")), hint(HK_B, N_("Back"));
		}
		char gTitle[80], gSub[160];
		if (nScreens > 1 && pageShown && achShown) {
			/* the achievements' other screen: the pause menu's own, over the list's art where the
			 * game's picture is in a game (the chosen one large and Recently unlocked, or Grid's set) */
			int os = ui_other_screen();
			hintPillOff = true; /* (the page has its own keys on it, as in a game: no pill) */
			draw_preview(cfg, os, sel);
			hintPillOff = false;
			ra_page_draw_other(os);
		} else if (nScreens > 1 && pageShown && gamepage_gallery_words(gTitle, sizeof(gTitle), gSub, sizeof(gSub))) {
			/* the gallery's other screen: what's chosen as large as fits above the hints, on black
			 * (a clip: the game's screen alone, its picture, and on Android the clip playing over
			 * it); what it is, its length and date as the note along the bottom, beside the hints */
			int os = ui_other_screen();
			SDL_Rect or_ = screens[os].rect, area = { 0, 0, or_.w, glass_bar_top(os) - (int) (ui_px(os) * 2) };
			load_brand();
			ui_fill(os, (SDL_Rect) { 0, 0, or_.w, or_.h }, (SDL_Color) { 0, 0, 0, 255 });
			gamepage_draw_gallery_pic(os, area);
			draw_glass_bar(cfg, os, gSub);
			gallery_clip(os, area);
		} else if (nScreens > 1 && conAnim.dir) {
			draw_con_anim_top(cfg, ui_other_screen(), sel);
		} else if (nScreens > 1) {
			draw_preview(cfg, ui_other_screen(), sel);
			if (dockAnim.dir < 0 && !pageShown) draw_dock_anim_other(ui_other_screen()); /* (Settings' header going) */
		}
		if (!pageShown || !gamepage_gallery_open()) gallery_clip_stop(); /* (the gallery closed: its clip stops) */
		list_mark(LP_TOP);
		if (wipe_snapshot_due()) wipe_snapshot(); /* (#95: the list as the band leaves it) */
		wipe_draw_over_list();                    /* (#95: a game just closed: the band going back) */
		list_present();
		if (wipe_active()) wipe_pace();
		else list_wait();
		list_mark(LP_WAIT);
	}
	if (quit && !osQuit && !uiQuit && chosen < 0) {
		/* closing RetroDS: the band wipes it away, right to left (#95) */
		ui_clear();
		draw_list(cfg, ls, sel, scroll);
		if (nScreens > 1) draw_preview(cfg, ui_other_screen(), sel);
		wipe_exit(cfg);
	}
	tab_keep(chosen >= 0 ? chosen : sel, scroll);
	tabs_write(cfg);
	conAnim.dir = 0, conShown = false;
	ui_free_image(conAnim.list);
	ui_set_pinch(false);
	if (chosen >= 0 && !wipe_speaks()) conmenu_close(true); /* (a console's start keeps its own, and lets the rest go) */
	conlogo_free();
	railHeld = false;
	ui_touch_follow(true);
	if (achShown) ra_page_close(), achShown = false;
	gallery_clip_stop();
	gamepage_close();
	ui_free_image(pageAnim.list);
	ui_free_image(dockAnim.shot), ui_free_image(dockAnim.other), dockAnim.dir = 0;
	pageShown = false, pageK = 0, pageAnim.dir = 0;
	free_thumbs();
	free_brand();
	free_tiles();
	free_art();
	if (chosen < 0) return false;
	snprintf(outPath, outSize, "%s", games[chosen].path);
	f = fopen(lastFile, "w");
	if (f) {
		fprintf(f, "%s\n", outPath);
		fclose(f);
	}
	return true;
}
