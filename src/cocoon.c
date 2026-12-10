#include "cocoon.h"
#include "i18n.h"

#include <errno.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

/* Cocoon's import wants a file named after its platform that starts with
 * name: (Cocoon's name for the platform) and players:. These two were
 * imported into Cocoon 3.13 on the Duo (Dec 10, 2026) and launch games. */
#define PLAYER(files)                                                  \
	"players:\n"                                                       \
	"  - name: RetroDS\n"                                              \
	"    app: io.github.iosue_iulianus.retrods/.LauncherActivity\n"    \
	"    game: uri\n"                                                  \
	"    files: [" files "]\n"                                         \
	"    flags: [clear-task, clear-top]\n"

static const struct {
	const char* platform;
	const char* text;
} files[] = {
	{ "snes", "name: Super Nintendo Entertainment System\n\n" PLAYER("sfc, smc, swc, fig, zip") },
	/* (a disc is its .cue, .chd or .pbp, as system.c lists them) */
	{ "psx", "name: Sony PlayStation\n\n" PLAYER("cue, chd, pbp") },
};

const char* cocoon_platform_file(const char* platform) {
	for (size_t i = 0; i < sizeof(files) / sizeof(files[0]); ++i)
		if (!strcmp(files[i].platform, platform)) return files[i].text;
	return NULL;
}

/* via a temporary file, so a half-written one is never left */
static bool write_file(const char* path, const char* text) {
	char tmp[1200];
	snprintf(tmp, sizeof(tmp), "%s.tmp", path);
	FILE* f = fopen(tmp, "w");
	if (!f) return false;
	bool ok = fputs(text, f) >= 0;
	ok = fclose(f) == 0 && ok;
	if (ok && rename(tmp, path) != 0) ok = false;
	if (!ok) unlink(tmp);
	return ok;
}

bool cocoon_export(const char* dataDir, char* folder, size_t folderSize, char* msg, size_t msgSize) {
	char dir[1000];
	snprintf(dir, sizeof(dir), "%s/cocoon", dataDir);
	/* the folder as the player sees it: the internal storage's root left off */
	static const char* const roots[] = { "/storage/emulated/0/", "/sdcard/" };
	const char* shown = dir;
	for (size_t i = 0; i < sizeof(roots) / sizeof(roots[0]); ++i)
		if (!strncmp(dir, roots[i], strlen(roots[i]))) shown = dir + strlen(roots[i]);
	snprintf(folder, folderSize, "%s", shown);
	msg[0] = 0;
	if (mkdir(dir, 0775) != 0 && errno != EEXIST) {
		snprintf(msg, msgSize, tr("Couldn't make the folder %s."), shown);
		fprintf(stderr, "cocoon: mkdir %s: %s\n", dir, strerror(errno));
		return false;
	}
	for (size_t i = 0; i < sizeof(files) / sizeof(files[0]); ++i) {
		char path[1100];
		snprintf(path, sizeof(path), "%s/%s.yaml", dir, files[i].platform);
		if (!write_file(path, files[i].text)) {
			snprintf(msg, msgSize, tr("Couldn't write %s.yaml in %s."), files[i].platform, shown);
			fprintf(stderr, "cocoon: couldn't write %s: %s\n", path, strerror(errno));
			return false;
		}
		fprintf(stderr, "cocoon: wrote %s\n", path);
	}
	return true;
}
