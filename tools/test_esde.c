/* Tests for esde.c's edits of ES-DE's custom_systems files (issue #53).
 *
 *   make test-esde [ESDE_DIR=...]
 *
 * ESDE_DIR holds ES-DE's own lists for Android (es_systems.xml and
 * es_systems_saf.xml, from its APK's assets/systems/android/); by default
 * ../test-data/es-de/3.5.0 beside the repository. Without them, the checks
 * that compare with ES-DE's own entries are skipped (said so). */
#include "../src/esde.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* (esde.c's messages: not tested here) */
const char* tr(const char* en) { return en; }

static int fails, passes;
static void check(const char* what, bool ok) {
	if (ok) ++passes;
	else ++fails, printf("FAIL %s\n", what);
}

static char* read_all(const char* path) {
	FILE* f = fopen(path, "rb");
	if (!f) return NULL;
	fseek(f, 0, SEEK_END);
	long n = ftell(f);
	fseek(f, 0, SEEK_SET);
	char* s = malloc((size_t) n + 1);
	if (fread(s, 1, (size_t) n, f) != (size_t) n) n = 0;
	s[n] = 0;
	fclose(f);
	return s;
}

/* the <system> whose <name> is name, from the start of its line to the line
 * after </system> (a copy), or NULL */
static char* system_block(const char* xml, const char* name) {
	char tag[64];
	snprintf(tag, sizeof(tag), "<name>%s</name>", name);
	const char* n = strstr(xml, tag);
	if (!n) return NULL;
	const char* open = n;
	while (open > xml && strncmp(open, "<system>", 8)) --open;
	while (open > xml && open[-1] != '\n') --open;
	const char* close = strstr(n, "</system>");
	if (!close) return NULL;
	const char* end = strchr(close, '\n');
	end = end ? end + 1 : close + strlen(close);
	return strndup(open, (size_t) (end - open));
}

/* block without the lines RetroDS adds: its two comment lines and its command */
static char* without_retrods(const char* block) {
	char* out = malloc(strlen(block) + 1);
	size_t n = 0;
	bool inComment = false;
	for (const char* p = block; *p;) {
		const char* e = strchr(p, '\n');
		size_t len = e ? (size_t) (e - p + 1) : strlen(p);
		char* line = strndup(p, len);
		const char* t = line + strspn(line, " \t");
		bool comment = inComment || !strncmp(t, "<!-- retrods:", 13);
		if (comment) inComment = !strstr(line, "-->"); /* (the mark's comment runs over two lines) */
		bool drop = comment || strstr(line, "<command label=\"RetroDS (Standalone)\">");
		if (!drop) {
			memcpy(out + n, p, len);
			n += len;
		}
		free(line);
		p += len;
	}
	out[n] = 0;
	return out;
}

/* RetroDS's command is the first <command> in the system */
static bool retrods_first(const char* xml, const char* name) {
	char* b = system_block(xml, name);
	if (!b) return false;
	const char* c = strstr(b, "<command");
	bool ok = c && !strncmp(c, "<command label=\"RetroDS (Standalone)\">", 38);
	free(b);
	return ok;
}

/* the copies esde_systems_add makes are ES-DE's own entries, RetroDS's lines aside */
static void same_as_esde(const char* what, const char* made, const char* esde) {
	static const char* const names[] = { "snes", "psx" };
	for (int i = 0; i < 2; ++i) {
		char label[200];
		char* ours = system_block(made, names[i]);
		char* theirs = system_block(esde, names[i]);
		char* bare = ours ? without_retrods(ours) : NULL;
		snprintf(label, sizeof(label), "%s: %s is ES-DE's own with RetroDS first", what, names[i]);
		check(label, bare && theirs && !strcmp(bare, theirs) && retrods_first(made, names[i]));
		if (bare && theirs && strcmp(bare, theirs)) printf("--- ours\n%s--- ES-DE's\n%s", bare, theirs);
		free(ours), free(theirs), free(bare);
	}
}

static const char* const OLD_GBA =
	"<?xml version=\"1.0\"?>\n"
	"<systemList>\n"
	"    <system>\n"
	"        <!-- retrods: ES-DE's own gba entry, copied by RetroDS (Settings > RetroDS in ES-DE) with RetroDS put first.\n"
	"             RetroDS brings it up to date when it starts, and takes it out when that's switched off. -->\n"
	"        <name>gba</name>\n"
	"        <fullname>Nintendo Game Boy Advance</fullname>\n"
	"        <path>%ROMPATH%/gba</path>\n"
	"        <extension>.gba .GBA</extension>\n"
	"        <command label=\"RetroDS (Standalone)\">%EMULATOR_RETRODS% %ACTIVITY_CLEAR_TASK% %ACTIVITY_CLEAR_TOP% %EXTRA_rom%=%ROM%</command>\n"
	"        <platform>gba</platform>\n"
	"        <theme>gba</theme>\n"
	"    </system>\n"
	"</systemList>\n";

static const char* const PLAYERS_SNES =
	"<?xml version=\"1.0\"?>\n"
	"<systemList>\n"
	"    <!-- <system><name>psx</name></system> (commented out: not a system) -->\n"
	"    <system>\n"
	"        <name>snes</name>\n"
	"        <fullname>My SNES</fullname>\n"
	"        <path>%ROMPATH%/snes</path>\n"
	"        <extension>.sfc .SFC</extension>\n"
	"        <command label=\"Snes9x EX+ (Standalone)\">%EMULATOR_SNES9X-EXPLUS% %DATA%=%ROMSAF%</command>\n"
	"        <platform>snes</platform>\n"
	"        <theme>snes</theme>\n"
	"    </system>\n"
	"</systemList>\n";

int main(int argc, char** argv) {
	const char* dir = argc > 1 ? argv[1] : "../test-data/es-de/3.5.0";
	char p[1000];
	snprintf(p, sizeof(p), "%s/es_systems.xml", dir);
	char* esde = read_all(p);
	snprintf(p, sizeof(p), "%s/es_systems_saf.xml", dir);
	char* esdeSaf = read_all(p);

	/* a new file */
	char* made = esde_systems_add(NULL, false);
	check("new file: made", made != NULL);
	check("new file: on", esde_systems_on(made));
	check("new file: RetroDS first in snes", retrods_first(made, "snes"));
	check("new file: RetroDS first in psx", retrods_first(made, "psx"));
	check("new file: no gba", !strstr(made, "<name>gba</name>"));
	check("added twice: nothing changes", esde_systems_add(made, false) == NULL);
	char* madeSaf = esde_systems_add(NULL, true);
	char* toSaf = esde_systems_add(made, true);
	check("SAF mode switched on: brought up to date", toSaf && !strcmp(toSaf, madeSaf));
	check("SAF: RetroArch lines end in %ROMSAF%", strstr(madeSaf, "swanstation_libretro_android.so %EXTRA_ROM%=%ROMSAF%</command>") != NULL);
	check("SAF: RetroDS's line keeps its path", strstr(madeSaf, "%EXTRA_rom%=%ROM%</command>") != NULL);
	char* gone = esde_systems_remove(made);
	check("removed: the file can go", gone && gone[0] == 0);
	check("off: not on", !esde_systems_on(gone));

	if (esde && esdeSaf) {
		same_as_esde("ES-DE 3.5.0", made, esde);
		same_as_esde("ES-DE 3.5.0 (SAF)", madeSaf, esdeSaf);
		/* a player's file holding the whole of ES-DE's list: RetroDS's line
		 * put into their snes and psx, and taken out again to the byte */
		char* theirs = esde_systems_add(esde, false);
		check("player's whole list: on", esde_systems_on(theirs));
		check("player's whole list: RetroDS first in snes", retrods_first(theirs, "snes"));
		check("player's whole list: RetroDS first in psx", retrods_first(theirs, "psx"));
		check("player's whole list: no copy made", theirs && !strstr(theirs, "<!-- retrods:"));
		check("player's whole list: one line more in each", theirs && strlen(theirs) > strlen(esde));
		char* back = theirs ? esde_systems_remove(theirs) : NULL;
		check("player's whole list: back as it was", back && !strcmp(back, esde));
		free(theirs), free(back);
	} else {
		printf("skipped: ES-DE's own lists not found in %s (the checks against them)\n", dir);
	}

	/* an earlier version's gba copy */
	check("old gba: not on", !esde_systems_on(OLD_GBA));
	char* fromOld = esde_systems_add(OLD_GBA, false);
	check("old gba: taken out when it's switched on", fromOld && !strstr(fromOld, "<name>gba</name>") && esde_systems_on(fromOld));
	char* oldGone = esde_systems_remove(OLD_GBA);
	check("old gba: taken out when it's off", oldGone && oldGone[0] == 0);

	/* the player's own snes entry, and a psx commented out */
	char* own = esde_systems_add(PLAYERS_SNES, false);
	check("player's snes: RetroDS first in it", retrods_first(own, "snes"));
	check("player's snes: their name kept", own && strstr(own, "<fullname>My SNES</fullname>"));
	check("player's snes: psx copied in (the commented one isn't a system)", own && strstr(own, "retrods: ES-DE's own psx entry"));
	char* ownBack = own ? esde_systems_remove(own) : NULL;
	check("player's snes: back as it was", ownBack && !strcmp(ownBack, PLAYERS_SNES));

	/* not a list ES-DE could read: left alone */
	check("no </systemList>: left as it is", esde_systems_add("<systemList>\n", false) == NULL);

	/* the find rule */
	char* rules = esde_rules_add(NULL);
	check("rule: made", rules && strstr(rules, "io.github.iosue_iulianus.retrods/.LauncherActivity"));
	check("rule: added twice, nothing changes", esde_rules_add(rules) == NULL);
	char* rulesGone = esde_rules_remove(rules);
	check("rule: removed, the file can go", rulesGone && rulesGone[0] == 0);

	printf("%d of %d passed\n", passes, passes + fails);
	return fails ? 1 : 0;
}
