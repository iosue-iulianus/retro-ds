/* The systems RetroDS plays (see system.h). */
#include "system.h"
#include "disc.h"

#include <pthread.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

static const char* const snesExts[] = { "sfc", "smc", "swc", "fig", NULL };
/* (a disc is its .cue, .chd or .pbp: the .bin files a cue lists aren't
 * games on their own) */
static const char* const psxExts[] = { "cue", "chd", "pbp", NULL };
/* (a GD-ROM is its .gdi, which lists its tracks' files, or a .chd, which
 * is told from a PlayStation one by what's in it: system_for_path) */
static const char* const dcExts[] = { "gdi", NULL };

static const System systems[SYS_COUNT] = {
	[SYS_SNES] = {
		.id = SYS_SNES,
		.key = "snes",
		.name = "Super Nintendo",
		.core = "bsnes",
		.exts = snesExts,
		.zip = true,
		.coreCopies = 3,
		.ramBase = 0x7E0000,
		.ramMask = 0x1FFFF,
		.rewindKeys = true,
	},
	[SYS_PSX] = {
		.id = SYS_PSX,
		.key = "psx",
		.name = "PlayStation",
		.core = "SwanStation",
		.exts = psxExts,
		.fullPath = true,
		.coreCopies = 1,
		.bios = "scph5501.bin",
		.biosMd5 = "490f666e1afb15b7362b406ed1cea246",
		.ramBase = 0x80000000,
		.ramMask = 0x1FFFFF,
	},
	[SYS_DC] = {
		.id = SYS_DC,
		.key = "dreamcast",
		.name = "Dreamcast",
		.core = "Flycast",
		.exts = dcExts,
		.fullPath = true,
		.coreCopies = 1,
		/* (no BIOS asked for: Flycast has one built in) */
		.ramBase = 0x8C000000,
		.ramMask = 0xFFFFFF,
		.gpu = true,
		.stick = true,
	},
};

const System* system_get(SysId id) {
	return id >= 0 && id < SYS_COUNT ? &systems[id] : NULL;
}

static bool ext_in(const char* ext, const char* const* exts) {
	for (int i = 0; exts[i]; ++i) {
		if (!strcasecmp(ext, exts[i])) return true;
	}
	return false;
}

/* Is this .chd a Dreamcast disc? The file is opened once (disc_is_gdrom)
 * and the answer kept by its path: the list asks for every game it draws. */
static pthread_mutex_t chdLock = PTHREAD_MUTEX_INITIALIZER;
static struct { char* path; bool dc; }* chdKnown;
static int nChdKnown, capChdKnown;

/* (chdLock held) */
static int chd_find(const char* path) {
	for (int i = 0; i < nChdKnown; ++i)
		if (!strcmp(chdKnown[i].path, path)) return i;
	return -1;
}
static void chd_keep(const char* path, bool dc) {
	int i = chd_find(path);
	if (i >= 0) {
		chdKnown[i].dc = dc;
		return;
	}
	if (nChdKnown == capChdKnown) {
		int cap = capChdKnown ? capChdKnown * 2 : 64;
		void* more = realloc(chdKnown, sizeof(*chdKnown) * (size_t) cap);
		if (!more) return;
		chdKnown = more, capChdKnown = cap;
	}
	char* copy = strdup(path);
	if (copy) chdKnown[nChdKnown].path = copy, chdKnown[nChdKnown++].dc = dc;
}

static bool chd_is_dreamcast(const char* path) {
	pthread_mutex_lock(&chdLock);
	int i = chd_find(path);
	bool dc = i >= 0 ? chdKnown[i].dc : disc_is_gdrom(path);
	if (i < 0) chd_keep(path, dc);
	pthread_mutex_unlock(&chdLock);
	return dc;
}

void system_chd_known(const char* path, bool dreamcast) {
	pthread_mutex_lock(&chdLock);
	chd_keep(path, dreamcast);
	pthread_mutex_unlock(&chdLock);
}

const System* system_for_path(const char* path) {
	const char* slash = strrchr(path, '/');
	const char* dot = strrchr(slash ? slash : path, '.');
	if (!dot) return NULL;
	if (!strcasecmp(dot + 1, "chd")) return &systems[chd_is_dreamcast(path) ? SYS_DC : SYS_PSX];
	for (int i = 0; i < SYS_COUNT; ++i) {
		if (ext_in(dot + 1, systems[i].exts) || (systems[i].zip && !strcasecmp(dot + 1, "zip"))) return &systems[i];
	}
	return NULL;
}

bool system_is_game_name(const char* name) {
	/* (by its ending alone: a .chd is a game's whichever system it's for, and
	 * isn't opened to say so, #192) */
	const char* dot = strrchr(name, '.');
	if (dot && !strcasecmp(dot + 1, "chd")) return true;
	return system_for_path(name) != NULL;
}
