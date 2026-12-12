#include "esde.h"
#include "i18n.h"

#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

/* ------------------------------------------------------------ what RetroDS puts in */

#define CMD_OPEN "<command label=\"RetroDS (Standalone)\">"
/* LauncherActivity reads the extra "rom" as a file path: patches beside the
 * game then work (they don't with a content link, %ROMPROVIDER%) */
#define CMD_LINE "        " CMD_OPEN "%EMULATOR_RETRODS% %ACTIVITY_CLEAR_TASK% %ACTIVITY_CLEAR_TOP% %EXTRA_rom%=%ROM%</command>\n"

/* the mark in a copy RetroDS made of one of ES-DE's own systems ("... snes entry") */
#define COPY_MARK "retrods: ES-DE's own "

/* ES-DE's own snes and psx systems for Android (resources/systems/android/
 * es_systems.xml, ES-DE 3.5.0, from the APK on the Duo, Dec 10, 2026), with
 * RetroDS's line put first. With RetroArch in SAF mode its RetroArch lines
 * end in %ROMSAF% instead (es_systems_saf.xml: the only difference). */
static const char* const SNES_BODY =
	"        <fullname>Nintendo SNES (Super Nintendo)</fullname>\n"
	"        <path>%ROMPATH%/snes</path>\n"
	"        <extension>.bin .BIN .bml .BML .bs .BS .bsx .BSX .dx2 .DX2 .fig .FIG .gd3 .GD3 .gd7 .GD7 .mgd .MGD .sfc .SFC .smc .SMC .st .ST .swc .SWC .7z .7Z .zip .ZIP</extension>\n"
	CMD_LINE
	"        <command label=\"Snes9x - Current\">%EMULATOR_RETROARCH% %EXTRA_CONFIGFILE%=%EXTERNALDATA%/Android/data/%ANDROIDPACKAGE%/files/retroarch.cfg %EXTRA_LIBRETRO%=%INTERNALDATA%/%ANDROIDPACKAGE%/cores/snes9x_libretro_android.so %EXTRA_ROM%=%ROM%</command>\n"
	"        <command label=\"Snes9x 2010\">%EMULATOR_RETROARCH% %EXTRA_CONFIGFILE%=%EXTERNALDATA%/Android/data/%ANDROIDPACKAGE%/files/retroarch.cfg %EXTRA_LIBRETRO%=%INTERNALDATA%/%ANDROIDPACKAGE%/cores/snes9x2010_libretro_android.so %EXTRA_ROM%=%ROM%</command>\n"
	"        <command label=\"Snes9x 2005 Plus\">%EMULATOR_RETROARCH% %EXTRA_CONFIGFILE%=%EXTERNALDATA%/Android/data/%ANDROIDPACKAGE%/files/retroarch.cfg %EXTRA_LIBRETRO%=%INTERNALDATA%/%ANDROIDPACKAGE%/cores/snes9x2005_plus_libretro_android.so %EXTRA_ROM%=%ROM%</command>\n"
	"        <command label=\"Snes9x EX+ (Standalone)\">%EMULATOR_SNES9X-EXPLUS% %DATA%=%ROMSAF%</command>\n"
	"        <command label=\"bsnes\">%EMULATOR_RETROARCH% %EXTRA_CONFIGFILE%=%EXTERNALDATA%/Android/data/%ANDROIDPACKAGE%/files/retroarch.cfg %EXTRA_LIBRETRO%=%INTERNALDATA%/%ANDROIDPACKAGE%/cores/bsnes_libretro_android.so %EXTRA_ROM%=%ROM%</command>\n"
	"        <command label=\"bsnes-hd\">%EMULATOR_RETROARCH% %EXTRA_CONFIGFILE%=%EXTERNALDATA%/Android/data/%ANDROIDPACKAGE%/files/retroarch.cfg %EXTRA_LIBRETRO%=%INTERNALDATA%/%ANDROIDPACKAGE%/cores/bsnes_hd_beta_libretro_android.so %EXTRA_ROM%=%ROM%</command>\n"
	"        <command label=\"bsnes-jg\">%EMULATOR_RETROARCH% %EXTRA_CONFIGFILE%=%EXTERNALDATA%/Android/data/%ANDROIDPACKAGE%/files/retroarch.cfg %EXTRA_LIBRETRO%=%INTERNALDATA%/%ANDROIDPACKAGE%/cores/bsnes-jg_libretro_android.so %EXTRA_ROM%=%ROM%</command>\n"
	"        <command label=\"bsnes-mercury Accuracy\">%EMULATOR_RETROARCH% %EXTRA_CONFIGFILE%=%EXTERNALDATA%/Android/data/%ANDROIDPACKAGE%/files/retroarch.cfg %EXTRA_LIBRETRO%=%INTERNALDATA%/%ANDROIDPACKAGE%/cores/bsnes_mercury_accuracy_libretro_android.so %EXTRA_ROM%=%ROM%</command>\n"
	"        <command label=\"Beetle Supafaust\">%EMULATOR_RETROARCH% %EXTRA_CONFIGFILE%=%EXTERNALDATA%/Android/data/%ANDROIDPACKAGE%/files/retroarch.cfg %EXTRA_LIBRETRO%=%INTERNALDATA%/%ANDROIDPACKAGE%/cores/mednafen_supafaust_libretro_android.so %EXTRA_ROM%=%ROM%</command>\n"
	"        <command label=\"Mesen-S\">%EMULATOR_RETROARCH% %EXTRA_CONFIGFILE%=%EXTERNALDATA%/Android/data/%ANDROIDPACKAGE%/files/retroarch.cfg %EXTRA_LIBRETRO%=%INTERNALDATA%/%ANDROIDPACKAGE%/cores/mesen-s_libretro_android.so %EXTRA_ROM%=%ROM%</command>\n"
	"        <command label=\"MesenCE\">%EMULATOR_RETROARCH% %EXTRA_CONFIGFILE%=%EXTERNALDATA%/Android/data/%ANDROIDPACKAGE%/files/retroarch.cfg %EXTRA_LIBRETRO%=%INTERNALDATA%/%ANDROIDPACKAGE%/cores/mesen2_libretro_android.so %EXTRA_ROM%=%ROM%</command>\n"
	"        <platform>snes</platform>\n"
	"        <theme>snes</theme>\n"
	;

static const char* const PSX_BODY =
	"        <fullname>Sony PlayStation</fullname>\n"
	"        <path>%ROMPATH%/psx</path>\n"
	"        <extension>.bin .BIN .cbn .CBN .ccd .CCD .chd .CHD .cue .CUE .ecm .ECM .exe .EXE .img .IMG .iso .ISO .m3u .M3U .mdf .MDF .mds .MDS .minipsf .MINIPSF .pbp .PBP .psexe .PSEXE .psf .PSF .toc .TOC .z .Z .znx .ZNX .7z .7Z .zip .ZIP</extension>\n"
	CMD_LINE
	"        <command label=\"Beetle PSX\">%EMULATOR_RETROARCH% %EXTRA_CONFIGFILE%=%EXTERNALDATA%/Android/data/%ANDROIDPACKAGE%/files/retroarch.cfg %EXTRA_LIBRETRO%=%INTERNALDATA%/%ANDROIDPACKAGE%/cores/mednafen_psx_libretro_android.so %EXTRA_ROM%=%ROM%</command>\n"
	"        <command label=\"Beetle PSX HW\">%EMULATOR_RETROARCH% %EXTRA_CONFIGFILE%=%EXTERNALDATA%/Android/data/%ANDROIDPACKAGE%/files/retroarch.cfg %EXTRA_LIBRETRO%=%INTERNALDATA%/%ANDROIDPACKAGE%/cores/mednafen_psx_hw_libretro_android.so %EXTRA_ROM%=%ROM%</command>\n"
	"        <command label=\"PCSX ReARMed\">%EMULATOR_RETROARCH% %EXTRA_CONFIGFILE%=%EXTERNALDATA%/Android/data/%ANDROIDPACKAGE%/files/retroarch.cfg %EXTRA_LIBRETRO%=%INTERNALDATA%/%ANDROIDPACKAGE%/cores/pcsx_rearmed_libretro_android.so %EXTRA_ROM%=%ROM%</command>\n"
	"        <command label=\"SwanStation\">%EMULATOR_RETROARCH% %EXTRA_CONFIGFILE%=%EXTERNALDATA%/Android/data/%ANDROIDPACKAGE%/files/retroarch.cfg %EXTRA_LIBRETRO%=%INTERNALDATA%/%ANDROIDPACKAGE%/cores/swanstation_libretro_android.so %EXTRA_ROM%=%ROM%</command>\n"
	"        <command label=\"DuckStation (Standalone)\">%EMULATOR_DUCKSTATION% %ACTIVITY_CLEAR_TASK% %ACTIVITY_CLEAR_TOP% %EXTRABOOL_resumeState%=false %EXTRA_bootPath%=%ROMSAF%</command>\n"
	"        <command label=\"ARMSX1 (Standalone)\">%EMULATOR_ARMSX1% %DATA%=%ROMSAF%</command>\n"
	"        <command label=\"ePSXe (Standalone)\">%EMULATOR_EPSXE% %ACTION%=android.intent.action.MAIN %EXTRA_com.epsxe.ePSXe.isoName%=%ROM%</command>\n"
	"        <command label=\"FPseNG (Standalone)\">%EMULATOR_FPSE-NG% %ACTION%=android.intent.action.VIEW %DATA%=%ROMPROVIDER%</command>\n"
	"        <command label=\"FPse (Standalone)\">%EMULATOR_FPSE% %ACTION%=android.intent.action.VIEW %DATA%=%ROMPROVIDER%</command>\n"
	"        <platform>psx</platform>\n"
	"        <theme>psx</theme>\n"
	;

static const struct {
	const char* name;
	const char* body;
} systems[] = {
	{ "snes", SNES_BODY },
	{ "psx", PSX_BODY },
};
#define N_SYSTEMS ((int) (sizeof(systems) / sizeof(systems[0])))

/* earlier versions (GBA DS's integration) put RetroDS in ES-DE's gba system:
 * taken out wherever it's found */
static const char* const OLD_SYSTEMS[] = { "gba" };

#define RULE_OPEN "<emulator name=\"RETRODS\">"
static const char* const RULE =
	"    " RULE_OPEN "\n"
	"        <!-- retrods: RetroDS, added by RetroDS (Settings > Integrations > ES-DE); switching that off takes it out -->\n"
	"        <rule type=\"androidpackage\">\n"
	"            <entry>io.github.iosue_iulianus.retrods/.LauncherActivity</entry>\n"
	"        </rule>\n"
	"    </emulator>\n";

/* ------------------------------------------------------------ text helpers */

typedef struct {
	char* s;
	size_t n, cap;
} Buf;

static void put(Buf* b, const char* s, size_t n) {
	if (b->n + n + 1 > b->cap) {
		b->cap = (b->n + n + 1) * 2;
		b->s = realloc(b->s, b->cap);
	}
	memcpy(b->s + b->n, s, n);
	b->n += n;
	b->s[b->n] = 0;
}

static void puts_(Buf* b, const char* s) {
	put(b, s, strlen(s));
}

/* One of the systems, its RetroArch lines in SAF mode if asked (one string) */
static char* system_text(int i, bool saf) {
	Buf b = { 0 };
	puts_(&b, "    <system>\n");
	puts_(&b, "        <!-- " COPY_MARK);
	puts_(&b, systems[i].name);
	puts_(&b, " entry, copied by RetroDS (Settings > Integrations > ES-DE) with RetroDS put first.\n"
	          "             RetroDS brings it up to date when it starts, and takes it out when that's switched off. -->\n");
	puts_(&b, "        <name>");
	puts_(&b, systems[i].name);
	puts_(&b, "</name>\n");
	const char* p = systems[i].body;
	const char* ra = "%EXTRA_ROM%=%ROM%</command>";
	for (const char* q; saf && (q = strstr(p, ra)); p = q + strlen(ra)) {
		put(&b, p, (size_t) (q - p));
		puts_(&b, "%EXTRA_ROM%=%ROMSAF%</command>");
	}
	puts_(&b, p);
	puts_(&b, "    </system>\n");
	return b.s;
}

/* A copy of xml with every comment blanked out (same length, same offsets),
 * to search in: a commented-out <system> or <command> doesn't count. */
static char* masked(const char* xml) {
	char* m = strdup(xml);
	for (char* p = strstr(m, "<!--"); p; p = strstr(p, "<!--")) {
		char* e = strstr(p + 4, "-->");
		char* end = e ? e + 3 : p + strlen(p);
		memset(p, ' ', (size_t) (end - p));
		p = end;
	}
	return m;
}

/* The start of the line p is on, and the start of the line after it */
static size_t line_start(const char* s, size_t at) {
	while (at > 0 && s[at - 1] != '\n') --at;
	return at;
}

static size_t line_after(const char* s, size_t at) {
	const char* nl = strchr(s + at, '\n');
	return nl ? (size_t) (nl - s) + 1 : strlen(s);
}

/* The element open...close whose child <tag> is name (or the first one
 * that starts with head, if name is NULL), as offsets in m: [*from, *to)
 * from the start of its first line to the line after its end. */
static bool find_elem(const char* m, const char* open, const char* close, const char* head, const char* name, size_t* from, size_t* to) {
	size_t ol = strlen(open);
	for (const char* p = strstr(m, open); p; p = strstr(p + 1, open)) {
		if (p[ol] != '>' && p[ol] != ' ' && p[ol] != '\t' && p[ol] != '\n' && p[ol] != '\r') continue;
		const char* e = strstr(p, close);
		if (!e) return false;
		bool hit;
		if (name) {
			const char* n = strstr(p, "<name>");
			hit = false;
			if (n && n < e) {
				n += 6;
				while (*n == ' ' || *n == '\t' || *n == '\n' || *n == '\r') ++n;
				size_t len = strlen(name);
				const char* after = n + len;
				while (*after == ' ' || *after == '\t' || *after == '\n' || *after == '\r') ++after;
				hit = !strncmp(n, name, len) && !strncmp(after, "</name>", 7);
			}
		} else {
			hit = !strncmp(p, head, strlen(head));
		}
		if (hit) {
			*from = line_start(m, (size_t) (p - m));
			*to = line_after(m, (size_t) (e - m) + strlen(close));
			return true;
		}
		p = e;
	}
	return false;
}

/* xml with [from, to) replaced by text */
static char* splice(const char* xml, size_t from, size_t to, const char* text) {
	Buf b = { 0 };
	put(&b, xml, from);
	puts_(&b, text);
	puts_(&b, xml + to);
	return b.s;
}

/* the result, or NULL if it's the same as before */
static char* changed(const char* before, char* after) {
	if (after && before && !strcmp(before, after)) {
		free(after);
		return NULL;
	}
	return after;
}

/* the start of the line holding the last close in m, or (size_t) -1 */
static size_t before_close(const char* m, const char* close) {
	const char* p = NULL;
	for (const char* q = strstr(m, close); q; q = strstr(q + 1, close)) p = q;
	return p ? line_start(m, (size_t) (p - m)) : (size_t) -1;
}

/* ------------------------------------------------------------ es_systems.xml */

/* whether [from, to) of xml is a copy RetroDS made (its mark is in a comment:
 * looked for in the text itself) */
static bool is_copy(const char* xml, size_t from, size_t to, const char* name) {
	char mark[64];
	snprintf(mark, sizeof(mark), COPY_MARK "%s entry", name);
	const char* m = strstr(xml + from, mark);
	return m && (size_t) (m - xml) < to;
}

/* xml with RetroDS in system i (ES-DE's own copied in, if the file hasn't
 * that system), or NULL if it can't be (no </systemList>) */
static char* add_one(const char* xml, int i, bool saf) {
	char* sys = system_text(i, saf);
	char* m = masked(xml);
	char* out = NULL;
	size_t from, to;
	if (find_elem(m, "<system", "</system>", NULL, systems[i].name, &from, &to)) {
		if (is_copy(xml, from, to, systems[i].name)) {
			out = splice(xml, from, to, sys); /* RetroDS's copy: brought up to date */
		} else {
			/* the player's own entry: RetroDS's line first among its emulators */
			const char* own = strstr(m + from, CMD_OPEN);
			if (own && (size_t) (own - m) < to) {
				size_t a = line_start(m, (size_t) (own - m));
				out = splice(xml, a, line_after(m, a), CMD_LINE);
			} else {
				const char* cmd = strstr(m + from, "<command");
				const char* close = strstr(m + from, "</system>"); /* (this system's: find_elem found it) */
				size_t at = line_start(m, (size_t) ((cmd && (size_t) (cmd - m) < to ? cmd : close) - m));
				out = splice(xml, at, at, CMD_LINE);
			}
		}
	} else {
		size_t at = before_close(m, "</systemList>");
		if (at != (size_t) -1) out = splice(xml, at, at, sys);
	}
	free(m);
	free(sys);
	return out;
}

/* xml with RetroDS out of the system called name (RetroDS's copy taken out
 * whole, or its line out of the player's own), or a copy of xml */
static char* remove_one(const char* xml, const char* name) {
	char* m = masked(xml);
	char* out = NULL;
	size_t from, to;
	if (find_elem(m, "<system", "</system>", NULL, name, &from, &to)) {
		if (is_copy(xml, from, to, name)) {
			out = splice(xml, from, to, "");
		} else {
			const char* own = strstr(m + from, CMD_OPEN);
			if (own && (size_t) (own - m) < to) {
				size_t a = line_start(m, (size_t) (own - m));
				out = splice(xml, a, line_after(m, a), "");
			}
		}
	}
	free(m);
	return out ? out : strdup(xml);
}

/* "" when nothing's left but the frame (the file can go) */
static char* empty_if_bare(char* out, const char* elem) {
	if (!out) return NULL;
	char* m = masked(out);
	bool any = false; /* (<system, not <systemList>) */
	size_t n = strlen(elem);
	for (const char* p = strstr(m, elem); p && !any; p = strstr(p + 1, elem)) any = p[n] == '>' || p[n] == ' ' || p[n] == '\t' || p[n] == '\n' || p[n] == '\r';
	free(m);
	if (!any) out[0] = 0;
	return out;
}

char* esde_systems_add(const char* xml, bool saf) {
	char* cur;
	if (!xml || !xml[strspn(xml, " \t\r\n")]) {
		cur = strdup("<?xml version=\"1.0\"?>\n"
		             "<!-- ES-DE's custom systems: these replace ES-DE's own systems of the same name -->\n"
		             "<systemList>\n"
		             "</systemList>\n");
	} else {
		cur = strdup(xml);
	}
	for (size_t k = 0; k < sizeof(OLD_SYSTEMS) / sizeof(OLD_SYSTEMS[0]); ++k) {
		char* next = remove_one(cur, OLD_SYSTEMS[k]);
		free(cur);
		cur = next;
	}
	for (int i = 0; i < N_SYSTEMS; ++i) {
		char* next = add_one(cur, i, saf);
		if (!next) { /* (not a system list ES-DE could read either: left as it is) */
			free(cur);
			return NULL;
		}
		free(cur);
		cur = next;
	}
	return changed(xml, cur);
}

char* esde_systems_remove(const char* xml) {
	if (!xml) return NULL;
	char* cur = strdup(xml);
	for (int i = 0; i < N_SYSTEMS; ++i) {
		char* next = remove_one(cur, systems[i].name);
		free(cur);
		cur = next;
	}
	for (size_t k = 0; k < sizeof(OLD_SYSTEMS) / sizeof(OLD_SYSTEMS[0]); ++k) {
		char* next = remove_one(cur, OLD_SYSTEMS[k]);
		free(cur);
		cur = next;
	}
	return empty_if_bare(changed(xml, cur), "<system");
}

/* RetroDS's line in the system called name */
static bool has_retrods(const char* xml, const char* name) {
	char* m = masked(xml);
	size_t from, to;
	bool on = false;
	if (find_elem(m, "<system", "</system>", NULL, name, &from, &to)) {
		const char* c = strstr(m + from, CMD_OPEN);
		on = c && (size_t) (c - m) < to;
	}
	free(m);
	return on;
}

bool esde_systems_on(const char* xml) {
	if (!xml) return false;
	for (int i = 0; i < N_SYSTEMS; ++i)
		if (has_retrods(xml, systems[i].name)) return true;
	return false;
}

static bool old_systems_on(const char* xml) {
	if (!xml) return false;
	for (size_t k = 0; k < sizeof(OLD_SYSTEMS) / sizeof(OLD_SYSTEMS[0]); ++k)
		if (has_retrods(xml, OLD_SYSTEMS[k])) return true;
	return false;
}

/* ------------------------------------------------------------ es_find_rules.xml */

char* esde_rules_add(const char* xml) {
	if (!xml || !xml[strspn(xml, " \t\r\n")]) {
		Buf b = { 0 };
		puts_(&b, "<?xml version=\"1.0\"?>\n"
		          "<!-- ES-DE's custom find rules: where to find emulators ES-DE doesn't know -->\n"
		          "<ruleList>\n");
		puts_(&b, RULE);
		puts_(&b, "</ruleList>\n");
		return b.s;
	}
	char* m = masked(xml);
	char* out = NULL;
	size_t from, to;
	if (find_elem(m, "<emulator", "</emulator>", RULE_OPEN, NULL, &from, &to)) {
		out = splice(xml, from, to, RULE);
	} else {
		size_t at = before_close(m, "</ruleList>");
		if (at != (size_t) -1) out = splice(xml, at, at, RULE);
	}
	free(m);
	return changed(xml, out);
}

char* esde_rules_remove(const char* xml) {
	if (!xml) return NULL;
	char* m = masked(xml);
	char* out = NULL;
	size_t from, to;
	if (find_elem(m, "<emulator", "</emulator>", RULE_OPEN, NULL, &from, &to)) out = splice(xml, from, to, "");
	free(m);
	return empty_if_bare(changed(xml, out), "<emulator");
}

/* ------------------------------------------------------------ files */

static char esdeDir[512];

static bool is_esde(const char* dir) {
	char p[700];
	struct stat st;
	snprintf(p, sizeof(p), "%s/settings/es_settings.xml", dir);
	return stat(p, &st) == 0;
}

/* ES-DE's folder: ES-DE on the internal storage by default; the player may
 * have put it on an SD card. RETRODS_ESDE_DIR overrides (tests). */
static const char* esde_dir(void) {
	const char* env = getenv("RETRODS_ESDE_DIR");
	if (env && env[0]) return is_esde(env) ? env : NULL;
	if (esdeDir[0] && is_esde(esdeDir)) return esdeDir;
	esdeDir[0] = 0;
#ifdef __ANDROID__
	snprintf(esdeDir, sizeof(esdeDir), "/storage/emulated/0/ES-DE");
	if (is_esde(esdeDir)) return esdeDir;
	DIR* d = opendir("/storage");
	if (d) {
		struct dirent* e;
		while ((e = readdir(d))) {
			if (e->d_name[0] == '.' || !strcmp(e->d_name, "emulated") || !strcmp(e->d_name, "self")) continue;
			snprintf(esdeDir, sizeof(esdeDir), "/storage/%s/ES-DE", e->d_name);
			if (is_esde(esdeDir)) break;
			esdeDir[0] = 0;
		}
		closedir(d);
	}
#endif
	if (esdeDir[0] && is_esde(esdeDir)) return esdeDir;
	esdeDir[0] = 0;
	return NULL;
}

static char* read_file(const char* path) {
	FILE* f = fopen(path, "rb");
	if (!f) return NULL;
	fseek(f, 0, SEEK_END);
	long n = ftell(f);
	fseek(f, 0, SEEK_SET);
	char* buf = n >= 0 && n < (8 << 20) ? malloc((size_t) n + 1) : NULL;
	if (buf && fread(buf, 1, (size_t) n, f) == (size_t) n) {
		buf[n] = 0;
	} else {
		free(buf);
		buf = NULL;
	}
	fclose(f);
	return buf;
}

/* via a temporary file, so ES-DE never reads half a file */
static bool write_file(const char* path, const char* text) {
	char tmp[800];
	snprintf(tmp, sizeof(tmp), "%s.retrods.tmp", path);
	FILE* f = fopen(tmp, "w");
	if (!f) return false;
	bool ok = fputs(text, f) >= 0;
	ok = fclose(f) == 0 && ok;
	if (ok && rename(tmp, path) != 0) ok = false;
	if (!ok) unlink(tmp);
	return ok;
}

/* ES-DE's "Use RetroArch in SAF mode" (es_settings.xml RetroArchSAFMode) */
static bool saf_mode(const char* dir) {
	char p[700];
	snprintf(p, sizeof(p), "%s/settings/es_settings.xml", dir);
	char* s = read_file(p);
	bool on = false;
	const char* k = s ? strstr(s, "\"RetroArchSAFMode\"") : NULL;
	if (k) {
		const char* end = strstr(k, "/>");
		const char* v = strstr(k, "value=\"true\"");
		on = v && (!end || v < end);
	}
	free(s);
	return on;
}

/* Applies an edit to one file in custom_systems; false if it couldn't be written */
static bool edit(const char* dir, const char* name, char* (*fn)(const char*, bool), bool arg) {
	char p[700];
	snprintf(p, sizeof(p), "%s/custom_systems", dir);
	mkdir(p, 0775);
	snprintf(p, sizeof(p), "%s/custom_systems/%s", dir, name);
	char* old = read_file(p);
	char* now = fn(old, arg);
	bool ok = true;
	if (now) {
		ok = now[0] ? write_file(p, now) : unlink(p) == 0;
		fprintf(stderr, "esde: %s %s%s\n", now[0] ? "wrote" : "removed", p, ok ? "" : " (failed)");
	}
	free(old);
	free(now);
	return ok;
}

static char* sys_add(const char* x, bool saf) { return esde_systems_add(x, saf); }
static char* sys_remove(const char* x, bool unused) { (void) unused; return esde_systems_remove(x); }
static char* rules_add(const char* x, bool unused) { (void) unused; return esde_rules_add(x); }
static char* rules_remove(const char* x, bool unused) { (void) unused; return esde_rules_remove(x); }

bool esde_present(void) {
	return esde_dir() != NULL;
}

static char* systems_file(const char* dir) {
	char p[700];
	snprintf(p, sizeof(p), "%s/custom_systems/es_systems.xml", dir);
	return read_file(p);
}

bool esde_integration_on(void) {
	const char* dir = esde_dir();
	if (!dir) return false;
	char* s = systems_file(dir);
	bool on = esde_systems_on(s);
	free(s);
	return on;
}

bool esde_integration_set(bool on, char* msg, size_t msgSize) {
	const char* dir = esde_dir();
	if (!dir) {
		snprintf(msg, msgSize, "%s", tr("ES-DE's folder wasn't found."));
		return false;
	}
	bool ok;
	if (on) {
		bool saf = saf_mode(dir);
		ok = edit(dir, "es_find_rules.xml", rules_add, false) && edit(dir, "es_systems.xml", sys_add, saf);
		if (!ok) edit(dir, "es_find_rules.xml", rules_remove, false);
	} else {
		ok = edit(dir, "es_systems.xml", sys_remove, false);
		if (ok) edit(dir, "es_find_rules.xml", rules_remove, false);
	}
	if (!ok)
		snprintf(msg, msgSize, tr("Couldn't change the files in %s/custom_systems: allow RetroDS All files access in Android's settings."), dir);
	else if (on)
		snprintf(msg, msgSize, "%s", tr("RetroDS is now ES-DE's first emulator for Super Nintendo and PlayStation games. Quit ES-DE and open it again to see it."));
	else
		snprintf(msg, msgSize, "%s", tr("RetroDS is out of ES-DE's emulator lists. Quit ES-DE and open it again to see it."));
	return ok;
}

void esde_integration_refresh(void) {
	const char* dir = esde_dir();
	if (!dir) return;
	char* s = systems_file(dir);
	bool on = esde_systems_on(s), old = old_systems_on(s);
	free(s);
	char msg[256];
	if (on) {
		/* brought up to date (ES-DE's RetroArch SAF mode may have changed; an
		 * older version's gba line goes) */
		esde_integration_set(true, msg, sizeof(msg));
	} else if (old) {
		esde_integration_set(false, msg, sizeof(msg));
		fprintf(stderr, "esde: RetroDS taken out of ES-DE's gba system (an earlier version's)\n");
	}
}
