#include "retrodx.h"

#include "http.h"
#include "i18n.h"
#include "json.h"
#include "paths.h"
#include "retrodx_launch.h"
#include "sha256.h"
#include "textfont.h"
#include "ui.h"
#ifdef __ANDROID__
#include "android.h"
#endif

#include <SDL.h>
#include <ctype.h>
#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <unistd.h>
#ifdef __ANDROID__
#include <sys/system_properties.h>
#endif

/* ------------------------------------------------------------ the game */

bool retrodx_image_name(const char* name) {
	const char* dot = strrchr(name, '.');
	return dot && (!strcasecmp(dot, ".iso") || !strcasecmp(dot, ".xiso"));
}

bool retrodx_code(const char* code) {
	return code && !strncmp(code, "XBOX-", 5);
}

static uint32_t le32(const uint8_t* p) {
	return (uint32_t) p[0] | (uint32_t) p[1] << 8 | (uint32_t) p[2] << 16 | (uint32_t) p[3] << 24;
}
static uint16_t le16(const uint8_t* p) {
	return (uint16_t) (p[0] | p[1] << 8);
}

static bool read_at(FILE* f, long long at, void* buf, size_t n) {
	return fseeko(f, (off_t) at, SEEK_SET) == 0 && fread(buf, 1, n, f) == n;
}

#define XDVD_SECTOR 2048
static const char XDVD_MAGIC[] = "MICROSOFT*XBOX*MEDIA";

/* default.xbe's place in the XDVDFS directory at dir (a binary tree of
 * entries, its links in 4-byte units): its first sector and size */
static bool xdvd_find_xbe(const uint8_t* dir, uint32_t dirSize, uint32_t* sector, uint32_t* size) {
	uint32_t stack[64], n = 0;
	stack[n++] = 0;
	int guard = 4096;
	while (n && guard-- > 0) {
		uint32_t o = stack[--n] * 4;
		if (o + 14 > dirSize) continue;
		uint16_t left = le16(dir + o), right = le16(dir + o + 2);
		if (left == 0xFFFF) continue; /* (padding) */
		unsigned nameLen = dir[o + 13];
		if (o + 14 + nameLen > dirSize) continue;
		if (nameLen == 11 && !strncasecmp((const char*) dir + o + 14, "default.xbe", 11)) {
			*sector = le32(dir + o + 4), *size = le32(dir + o + 8);
			return true;
		}
		if (left && n < 64) stack[n++] = left;
		if (right && n < 64) stack[n++] = right;
	}
	return false;
}

bool retrodx_disc_title(const char* path, uint32_t* titleId, char* title, size_t titleSize) {
	FILE* f = fopen(path, "rb");
	if (!f) return false;
	/* the XDVDFS partition: at the start of an .xiso; on a full disc's
	 * image after its video partition (XGD1, XGD2, XGD3) */
	static const long long bases[] = { 0, 0x18300000LL, 0xFD90000LL, 0x2080000LL };
	uint8_t vd[XDVD_SECTOR];
	long long base = -1;
	for (size_t i = 0; i < sizeof(bases) / sizeof(*bases); ++i) {
		if (read_at(f, bases[i] + 32LL * XDVD_SECTOR, vd, sizeof(vd)) && !memcmp(vd, XDVD_MAGIC, 20) && !memcmp(vd + 0x7EC, XDVD_MAGIC, 20)) {
			base = bases[i];
			break;
		}
	}
	bool ok = false;
	uint32_t rootSector = base >= 0 ? le32(vd + 20) : 0, rootSize = base >= 0 ? le32(vd + 24) : 0;
	if (base >= 0 && rootSize > 0 && rootSize <= 1 << 20) {
		uint8_t* dir = malloc(rootSize);
		uint32_t xbeSector = 0, xbeSize = 0;
		if (dir && read_at(f, base + (long long) rootSector * XDVD_SECTOR, dir, rootSize) && xdvd_find_xbe(dir, rootSize, &xbeSector, &xbeSize) && xbeSize >= 0x200) {
			long long xbe = base + (long long) xbeSector * XDVD_SECTOR;
			uint8_t h[0x180], cert[0x60];
			/* the XBE header: its base address (0x104) and the certificate's (0x118) */
			if (read_at(f, xbe, h, sizeof(h)) && !memcmp(h, "XBEH", 4)) {
				uint32_t baseAddr = le32(h + 0x104), certAddr = le32(h + 0x118);
				if (certAddr > baseAddr && certAddr - baseAddr + sizeof(cert) <= xbeSize && read_at(f, xbe + (certAddr - baseAddr), cert, sizeof(cert))) {
					*titleId = le32(cert + 8);
					if (title && titleSize) {
						/* the title: 40 UTF-16LE characters from 0x0C */
						size_t k = 0;
						for (int i = 0; i < 40; ++i) {
							unsigned c = le16(cert + 12 + i * 2);
							if (!c) break;
							char u[3];
							int m = 0;
							if (c < 0x80) u[m++] = (char) c;
							else if (c < 0x800) u[m++] = (char) (0xC0 | c >> 6), u[m++] = (char) (0x80 | (c & 63));
							else continue; /* (no Xbox title needs more) */
							for (int j = 0; j < m && k + 1 < titleSize; ++j) title[k++] = u[j];
						}
						title[k] = 0;
					}
					ok = true;
				}
			}
		}
		free(dir);
	}
	fclose(f);
	return ok;
}

static void scan_dir(const char* d, int depth, void (*add)(void*, const char*, const char*, const char*), void* ud) {
	DIR* dir = opendir(d);
	if (!dir) {
		if (depth == 0) fprintf(stderr, "retrodx: cannot open the Xbox games folder %s\n", d);
		return;
	}
	struct dirent* de;
	while ((de = readdir(dir))) {
		if (de->d_name[0] == '.') continue;
		char full[1024];
		snprintf(full, sizeof(full), "%s/%s", d, de->d_name);
		struct stat st;
		if (stat(full, &st) != 0) continue;
		if (S_ISDIR(st.st_mode)) {
			if (depth < 2) scan_dir(full, depth + 1, add, ud);
			continue;
		}
		if (!retrodx_image_name(de->d_name)) continue;
		uint32_t id = 0;
		char title[96] = "";
		if (!retrodx_disc_title(full, &id, title, sizeof(title))) {
			fprintf(stderr, "retrodx: %s isn't an Xbox disc RetroDS can read\n", full);
			continue;
		}
		/* found by the disc itself, not by the file's name: NFL 2K5 is the one RetroDX plays with a second screen */
		if (id != RETRODX_NFL2K5_TITLE) {
			fprintf(stderr, "retrodx: %s: title %08X (%s), not one RetroDS starts\n", full, id, title);
			continue;
		}
		fprintf(stderr, "retrodx: %s: NFL 2K5 (title %08X, %s)\n", full, id, title);
		add(ud, full, title[0] ? title : "ESPN NFL 2K5", RETRODX_NFL2K5_CODE);
	}
	closedir(dir);
}

void retrodx_scan(const Config* cfg, void (*add)(void* ud, const char* path, const char* name, const char* code), void* ud) {
	if (cfg->xboxDir[0]) scan_dir(cfg->xboxDir, 0, add, ud);
}

/* ------------------------------------------------------------ the device table */

/* The Retroid Pocket Duo's (the owner, Dec 13, 2026: the one used with RetroDX): the Turnip build
 * for its Adreno 722, release 5.1 (Oct 24, 2026). Its repository states no licence, so it's only
 * ever downloaded from there. Size and SHA-256 as RetroDX pins them (as GitHub lists the asset). */
static const RetrodxDriver TURNIP_DUO = {
	"Turnip Duo v5.1",
	"Retroid Pocket Duo",
	"https://github.com/sherft2607/turnip-adreno722-duo/releases/tag/5.1",
	"https://github.com/sherft2607/turnip-adreno722-duo/releases/download/5.1/Turnip-Duo-v5.1.zip",
	"Turnip-Duo-v5.1.zip",
	2654653,
	"f8d7ff8abb0493d1b4ba99094509548f97d944682fabe504c08192707f9ad11e",
};

/* The same devices, detection, driver and render scale as RetroDX's own table (the owner, Dec 14,
 * 2026): the Duo by its model or its chip (CQ7790S); the AYN Thor by model "Thor" and maker "AYN"
 * (a model name too common alone), no driver of its own (its Adreno 740 runs the system driver),
 * not checked on a device. The Thor's row is for the Snapdragon 8 Gen 2 ones, by either of that
 * chip's names (which one a Thor gives isn't known: no Thor has been read): the Thor Lite has the
 * Snapdragon 865, which nobody has tried, so it has no row (#257). Both 3x. The Xbox style banner: the Duo only (the Thor's setting isn't
 * known yet: findings, #128). */
static const RetrodxDevice DEVICES[] = {
	{ "Retroid Pocket Duo", "Retroid Pocket Duo", NULL, "CQ7790S", { NULL }, &TURNIP_DUO, 3, true },
	{ "AYN Thor", "Thor", "AYN", NULL, { "SM8550", "QCS8550" }, NULL, 3, false },
};

/* lowercase letters and digits only */
static void device_key(const char* s, char* out, size_t n) {
	size_t k = 0;
	for (; s && *s && k + 1 < n; ++s) {
		if (isalnum((unsigned char) *s)) out[k++] = (char) tolower((unsigned char) *s);
	}
	out[k] = 0;
}

/* the chip's name without the spaces round it ("" for none) */
static const char* chip_name(const char* soc, char* out, size_t n) {
	snprintf(out, n, "%s", soc ? soc : "");
	char* c = out;
	while (isspace((unsigned char) *c)) ++c;
	for (char* e = c + strlen(c); e > c && isspace((unsigned char) e[-1]); *--e = 0) {}
	return c;
}

const RetrodxDevice* retrodx_device_for(const char* manufacturer, const char* model, const char* soc) {
	char m[96], maker[96], k[96], chip[64];
	const char* c = chip_name(soc, chip, sizeof(chip));
	device_key(model, m, sizeof(m));
	device_key(manufacturer, maker, sizeof(maker));
	for (size_t i = 0; i < sizeof(DEVICES) / sizeof(*DEVICES); ++i) {
		device_key(DEVICES[i].model, k, sizeof(k));
		if (strcmp(k, m) != 0) continue;
		if (DEVICES[i].manufacturer) {
			device_key(DEVICES[i].manufacturer, k, sizeof(k));
			if (strcmp(k, maker) != 0) continue;
		}
		bool its = !DEVICES[i].onlySocs[0];
		for (int j = 0; j < 3 && DEVICES[i].onlySocs[j]; ++j) its |= !strcasecmp(DEVICES[i].onlySocs[j], c);
		if (its) return &DEVICES[i];
	}
	if (!*c) return NULL;
	for (size_t i = 0; i < sizeof(DEVICES) / sizeof(*DEVICES); ++i) {
		if (DEVICES[i].soc && !strcasecmp(DEVICES[i].soc, c)) return &DEVICES[i];
	}
	return NULL;
}

const RetrodxDevice* retrodx_runs_ahead(const char* manufacturer, const char* model, const char* soc) {
	const RetrodxDevice* d = retrodx_device_for(manufacturer, model, soc);
	if (!d || !d->soc) return d; /* (the Thor: its row is by its chip already) */
	char chip[64];
	return !strcasecmp(chip_name(soc, chip, sizeof(chip)), d->soc) ? d : NULL;
}

void retrodx_this_device_names(char maker[96], char model[96], char soc[64]) {
	const char* e = getenv("RETRODS_DEVICE");
	if (e) {
		/* "maker|model|chip" (the tests) */
		sscanf(e, "%95[^|]|%95[^|]|%63[^|]", maker, model, soc);
	} else {
#ifdef __ANDROID__
		/* Build.MANUFACTURER, Build.MODEL and Build.SOC_MODEL are these properties */
		__system_property_get("ro.product.manufacturer", maker);
		__system_property_get("ro.product.model", model);
		__system_property_get("ro.soc.model", soc);
#endif
	}
}

const RetrodxDevice* retrodx_this_device(void) {
	char maker[96] = "", model[96] = "", soc[64] = "";
	retrodx_this_device_names(maker, model, soc);
	return retrodx_device_for(maker, model, soc);
}

const RetrodxDevice* retrodx_this_device_runs_ahead(void) {
	char maker[96] = "", model[96] = "", soc[64] = "";
	retrodx_this_device_names(maker, model, soc);
	return retrodx_runs_ahead(maker, model, soc);
}

/* ------------------------------------------------------------ releases */

/* dev-N: (0, N); vX.Y.Z or X.Y.Z: (1, X, Y, Z) */
static void tag_parts(const char* t, int v[4]) {
	memset(v, 0, sizeof(int) * 4);
	if (!strncmp(t, "dev-", 4)) {
		v[1] = atoi(t + 4);
		return;
	}
	if (*t == 'v' || *t == 'V') ++t;
	v[0] = 1;
	sscanf(t, "%d.%d.%d", &v[1], &v[2], &v[3]);
}

int retrodx_tag_cmp(const char* a, const char* b) {
	int x[4], y[4];
	tag_parts(a, x);
	tag_parts(b, y);
	for (int i = 0; i < 4; ++i) {
		if (x[i] != y[i]) return x[i] < y[i] ? -1 : 1;
	}
	return 0;
}

bool retrodx_pick_release(const char* json, const char* minTag, RetrodxRelease* out) {
	for (const char* r = json_array_first(json); r; r = json_array_next(r)) {
		char tag[48] = "";
		const char* draft = json_find(r, "draft");
		if (!json_string(json_find(r, "tag_name"), tag, sizeof(tag)) || (draft && *draft == 't')) continue;
		if (retrodx_tag_cmp(tag, minTag) < 0) continue;
		for (const char* a = json_array_first(json_find(r, "assets")); a; a = json_array_next(a)) {
			char name[128] = "";
			json_string(json_find(a, "name"), name, sizeof(name));
			size_t n = strlen(name);
			if (strncmp(name, "retrodx-", 8) != 0 || n < 4 || strcasecmp(name + n - 4, ".apk") != 0) continue;
			memset(out, 0, sizeof(*out));
			snprintf(out->tag, sizeof(out->tag), "%s", tag);
			snprintf(out->name, sizeof(out->name), "%s", name);
			json_string(json_find(a, "browser_download_url"), out->url, sizeof(out->url));
			json_string(json_find(a, "digest"), out->digest, sizeof(out->digest));
			const char* sz = json_find(a, "size");
			out->size = sz ? atol(sz) : 0;
			if (out->url[0]) return true;
		}
	}
	return false;
}

/* ------------------------------------------------------------ the controller style */

bool retrodx_xbox_style(void) {
	const char* e = getenv("RETRODS_TEST_XBOX_STYLE");
	if (e) return atoi(e) != 0;
	for (int i = 0; i < SDL_NumJoysticks(); ++i) {
		if (SDL_JoystickGetDeviceVendor(i) == 0x2022 && SDL_JoystickGetDeviceProduct(i) == 0x3002) return true;
	}
	return false;
}

/* ------------------------------------------------------------ the start: state */


/* RetroDX's package: the release's, or its debug build's for the tests
 * (retrodx_debug_test). The names (actions, meta-data) keep the release's
 * prefix in both. */
#define RDX_PACKAGE "io.github.iosue_iulianus.retrodx"
#define RDX_PREFIX "io.github.iosue_iulianus.retrodx"
/* The releases: RetroDX's own (iosue-iulianus/retrodx, named hakux-ds until Dec 18, 2026), the list
 * with the pre-releases (GitHub's "latest" leaves them out) */
#define RDX_RELEASES_URL "https://api.github.com/repos/iosue-iulianus/retrodx/releases?per_page=30"
/* The RetroDX this RetroDS was tested with (the issue: at least that one): dev-10, RetroDX beta 1, the
 * one RetroDS 2.0 is tested with (the owner, Dec 18, 2026; published Dec 20). Before it dev-8 (the owner,
 * Dec 14, 2026), the first with its version code from its release (hakux-ds #94), the first start past what
 * RetroDS's setup did (#80) and the game in RetroDS's task without a slide (#87); dev-7 brought the
 * SETTINGS action (#88) and its Settings in RetroDS's look (#89), dev-6 render_scale (#84) */
#define RDX_MIN_TAG "dev-10"

/* the one-time setup's pages, in order (those that apply) */
enum { PG_INSTALL, PG_DRIVER, PG_SCALE, PG_STYLE, PG_FOLDER, PG_WORK, PG_COUNT };
/* the driver choices */
enum { DRV_RECOMMENDED, DRV_FILE, DRV_SYSTEM };

typedef enum {
	PH_IDLE,
	PH_ANIM,     /* the animation, before the handoff or the setup */
	PH_PAGES,    /* the setup's pages on the list's screen */
	PH_FETCH,    /* the release list, then the APK, downloading (PG_INSTALL) */
	PH_INSTALL,  /* Android's installer asking, then installing */
	PH_DRIVER,   /* the recommended driver downloading */
	PH_SETUP,    /* the setup sent; RetroDX's answer awaited */
	PH_WIPE,     /* the band across, in green, before the launch (the list plays it: retrodx_wipe_due) */
	PH_LAUNCHED, /* the launch sent: until RetroDX's window covers RetroDS */
} Phase;

static struct {
	Phase phase;
	int ls;          /* the list's screen: the setup's page goes there */
	char rom[1024];
	const RetrodxDevice* device;
	bool needInstall, needSetup, needStyle;
	bool update;     /* RetroDX there, but older than NFL 2K5 needs */
	bool offer;      /* RetroDX there and fine, a newer release offered (Not now goes on to the game) */
	char offerTag[48];
	int pages[PG_COUNT], nPages, page; /* the pages shown, and which */
	int sel;         /* the page's row (rows first, then Back, Next) */
	int driver;      /* DRV_* */
	char driverFile[1400], driverName[200]; /* a file picked, or the one downloaded: handed over; its name */
	int scale;       /* 1 to 4 */
	int fps;         /* RetroDX's Show FPS: 0 off (the default), 1 on (hakux-ds #96) */
	char msg[400];   /* the page's line: progress, what went wrong */
	bool msgBad;
	bool retry;      /* PG_WORK: Try again sends the setup again */
	long long installedAt; /* RetroDX's firstInstallTime when asked */
	Uint32 launchedAt;
	bool black;      /* the band has wiped the screens: black until RetroDX covers RetroDS */
	/* Settings > Integrations > RetroDX (#128): the same work, from its rows, with no start under way */
	bool fromSettings;   /* the work under way is the rows' (install, a resolution or driver applied) */
	bool keepDriver;     /* a setup that leaves the driver as it is */
	bool waitPick;       /* the driver file's picker is open for the rows */
	int pendScale, pendDriver, pendFps; /* what the rows show, sent a moment after the last step */
	bool pendingScale, pendingDriver, pendingFps;
	Uint32 pendingAt;
	char rowMsg[400];    /* the rows' note: what the last action did */
	bool rowMsgOk, rowMsgNew;
	/* the downloads (a worker thread) */
	SDL_mutex* lock;
	volatile int workState; /* 0 working, 1 done, -1 failed */
	volatile int percent;
	char workPath[1400], workErr[300];
	RetrodxRelease rel;
} R;

static char workDir[1100]; /* (state_dir/retrodx: RetroDX's APK downloaded) */

static const char* package(const Config* cfg) {
	return cfg->retrodxDebugTest ? RDX_PACKAGE ".debug" : RDX_PACKAGE;
}

/* ------------------------------------------------------------ the bridge (Java; a stand-in off Android) */

/* A request to RetrodxBridge (lines joined by '\n'); out: its reply */
static bool bridge(const char* req, char* out, size_t n) {
	char shown[300];
	snprintf(shown, sizeof(shown), "%s", req);
	for (char* c = shown; *c; ++c) {
		if (*c == '\n') *c = '|';
	}
	if (strncmp(req, "info\n", 5) != 0) fprintf(stderr, "retrodx: request %s\n", shown); /* (info: asked as the list draws) */
#ifdef __ANDROID__
	return android_retrodx(req, out, n);
#else
	/* the tests' stand-in for RetroDX's package (RETRODS_TEST_RETRODX) */
	out[0] = 0;
	if (!strncmp(req, "info\n", 5)) {
		const char* e = getenv("RETRODS_TEST_RETRODX");
		snprintf(out, n, "%s", e ? e : "0 0");
	} else if (!strncmp(req, "dir", 3)) {
		snprintf(out, n, "%s", workDir); /* (the state folder's retrodx/) */
	} else if (!strncmp(req, "open\n", 5) && strstr(req, "\nsettings")) {
		snprintf(out, n, "app"); /* (the stand-in RetroDX has no SETTINGS action yet) */
	}
	return true;
#endif
}

/* A later answer (the setup's, a picked file), or false */
static bool bridge_answer(char* out, size_t n) {
#ifdef __ANDROID__
	return android_take_retrodx_answer(out, n);
#else
	if (R.phase != PH_SETUP) return false;
	/* the stand-in RetroDX answers at once: applied, unless the test says otherwise */
	const char* e = getenv("RETRODS_TEST_RETRODX_SETUP");
	char a[600];
	snprintf(a, sizeof(a), "setup|%s", e ? e : "ok|applied|||3|1|/roms/xbox|Turnip Duo v5.1||0");
	for (char* c = a; *c; ++c) {
		if (*c == '|') *c = '\n';
	}
	snprintf(out, n, "%s", a);
	return true;
#endif
}

static long long infoCode; /* (RetroDX's version code, as the last info read it) */

/* RetroDX's handoff version (0: not installed, or not RetroDX's) and its install time */
static int retrodx_info(const Config* cfg, long long* installedAt) {
	char req[200], out[100] = "";
	snprintf(req, sizeof(req), "info\n%s\n%s", package(cfg), RDX_PREFIX);
	int v = 0;
	long long at = 0, code = 0;
	if (bridge(req, out, sizeof(out))) sscanf(out, "%d %lld %lld", &v, &at, &code);
	if (installedAt) *installedAt = at;
	infoCode = code;
	return v;
}

/* a dev-N tag's N (0: another kind of tag) */
static int tag_number(const char* tag) {
	return !strncmp(tag, "dev-", 4) ? atoi(tag + 4) : 0;
}

/* What RetroDS installed itself (state_dir/retrodx-installed.cfg: the tag and the version code
 * Android gave it), for a RetroDX whose version code doesn't say (9, before hakux-ds #94) */
static void installed_path(const Config* cfg, char* out, size_t n) {
	snprintf(out, n, "%s/retrodx-installed.cfg", cfg->stateDir);
}
static void installed_note(const Config* cfg, const char* tag) {
	char p[600];
	installed_path(cfg, p, sizeof(p));
	retrodx_info(cfg, NULL);
	FILE* f = fopen(p, "w");
	if (f) fprintf(f, "%s %lld\n", tag, infoCode), fclose(f);
}

/* The installed RetroDX's release number: its version code less 100 from dev-7 on (hakux-ds #94);
 * before, the release RetroDS installed while the code is still the one it got, else dev-6 (dev-6
 * and before are all 9) */
static int installed_release(const Config* cfg) {
	if (retrodx_info(cfg, NULL) < 1) return 0;
	if (infoCode >= 100) return (int) (infoCode - 100);
	char p[600], tag[48] = "";
	long long code = -1;
	installed_path(cfg, p, sizeof(p));
	FILE* f = fopen(p, "r");
	if (f) {
		if (fscanf(f, "%47s %lld", tag, &code) != 2) code = -1;
		fclose(f);
	}
	return code == infoCode && tag_number(tag) > 6 ? tag_number(tag) : 6;
}


/* ------------------------------------------------------------ the record (state_dir/retrodx.cfg) */

/* What RetroDS set up, for which install of RetroDX (its firstInstallTime:
 * RetroDX installed again is set up again) */
static void record_path(const Config* cfg, char* out, size_t n) {
	snprintf(out, n, "%s/retrodx.cfg", cfg->stateDir);
}

static long long record_installed_at(const Config* cfg) {
	char p[600], line[300];
	record_path(cfg, p, sizeof(p));
	FILE* f = fopen(p, "r");
	long long at = 0;
	while (f && fgets(line, sizeof(line), f)) sscanf(line, "installed_at = %lld", &at);
	if (f) fclose(f);
	return at;
}

static void record_write(const Config* cfg, long long installedAt, const char* driver, int scale, int fps) {
	char p[600];
	record_path(cfg, p, sizeof(p));
	FILE* f = fopen(p, "w");
	if (!f) {
		fprintf(stderr, "retrodx: can't write %s\n", p);
		return;
	}
	fprintf(f, "# NFL 2K5 in RetroDX (#128): what RetroDS set up, for this install of RetroDX\n");
	fprintf(f, "installed_at = %lld\ndriver = %s\nrender_scale = %d\n", installedAt, driver, scale);
	if (fps >= 0) fprintf(f, "show_fps = %d\n", fps);
	fclose(f);
}

RetrodxStatus retrodx_status(const Config* cfg) {
	/* (asked as the list draws: looked at again every two seconds, and after a start) */
	static Uint32 askedAt;
	static RetrodxStatus last;
	static bool asked;
	Uint32 now = ui_clock_ms(); /* (the tests' clock: #141) */
	if (!cfg) return RETRODX_NOT_INSTALLED;
	if (asked && now - askedAt < 2000 && R.phase == PH_IDLE) return last;
	long long at = 0;
	if (retrodx_info(cfg, &at) < 1) last = RETRODX_NOT_INSTALLED;
	else last = at && record_installed_at(cfg) == at ? RETRODX_READY : RETRODX_NEEDS_SETUP;
	asked = true, askedAt = now;
	return last;
}

const char* retrodx_status_text(RetrodxStatus st) {
	return st == RETRODX_READY ? N_("Ready") : st == RETRODX_NEEDS_SETUP ? N_("Needs setting up") : N_("Not installed");
}

/* ------------------------------------------------------------ RetroDX's launch animation (#130) */

/* #130's interface (retrodx_launch.h): started in place of the band, the
 * finished logo held on the top screen while the setup runs on the bottom
 * one, the handoff by the end of the paint at the latest, its last frame
 * drawn until RetroDX's window covers RetroDS (retrodx_left). The list
 * draws it (library.c). Game start animation Off: none, straight on. */
static bool anim_start(Config* cfg) {
	return rdx_launch_start(cfg);
}
static void anim_hold(bool on) {
	if (rdx_launch_active()) rdx_launch_hold(on);
}
static bool anim_painted(void) {
	return !rdx_launch_active() || rdx_launch_painted();
}
static void anim_stop(void) {
	if (rdx_launch_active()) rdx_launch_stop();
}

/* ------------------------------------------------------------ the downloads */

static void work_fail(const char* fmt, const char* detail) {
	SDL_LockMutex(R.lock);
	snprintf(R.workErr, sizeof(R.workErr), tr(fmt), detail ? detail : "");
	R.workState = -1;
	SDL_UnlockMutex(R.lock);
}

/* url to path, checked: exactly size bytes (0: any) and the SHA-256 (hex, "" none) */
static bool download_checked(const char* url, const char* path, long size, const char* sha) {
	char err[200] = "", ua[64];
	snprintf(ua, sizeof(ua), "RetroDS/%s", RETRODS_VERSION);
	int code = http_get(url, ua, 600, path, NULL, NULL, err, sizeof(err), NULL);
	if (code / 100 != 2) {
		if (!err[0]) snprintf(err, sizeof(err), "the server answered %d", code);
		work_fail(N_("Couldn't download it: %s."), err);
		return false;
	}
	struct stat st;
	if (size > 0 && (stat(path, &st) != 0 || st.st_size != size)) {
		unlink(path);
		work_fail(N_("The download was incomplete%s. Try again."), "");
		return false;
	}
	char hex[65];
	if (sha && sha[0] && (!sha256_file_hex(path, hex) || strcasecmp(hex, sha) != 0)) {
		unlink(path);
		work_fail(N_("The download didn't match its checksum%s: it wasn't used."), "");
		return false;
	}
	return true;
}


/* GitHub's list of RetroDX's releases (RETRODS_TEST_RETRODX_RELEASES: a file of it, the tests) */
static int releases_get(char** body, char* err, size_t errSize) {
	const char* f = getenv("RETRODS_TEST_RETRODX_RELEASES");
	if (f) {
		FILE* fp = fopen(f, "rb");
		if (!fp) return -1;
		fseek(fp, 0, SEEK_END);
		long n = ftell(fp);
		rewind(fp);
		*body = calloc(1, (size_t) n + 1);
		if (*body && fread(*body, 1, (size_t) n, fp) != (size_t) n) n = 0;
		fclose(fp);
		return *body && n > 0 ? 200 : -1;
	}
	char ua[64];
	size_t len = 0;
	snprintf(ua, sizeof(ua), "RetroDS/%s", RETRODS_VERSION);
	return http_get(RDX_RELEASES_URL, ua, 20, NULL, body, &len, err, errSize, NULL);
}

/* the release list, then RetroDX's APK (PG_INSTALL) */
static int fetch_thread(void* ud) {
	(void) ud;
	char err[200] = "";
	char* body = NULL;
	int code = releases_get(&body, err, sizeof(err));
	RetrodxRelease rel;
	if (code != 200 || !body) {
		if (code > 0 && !err[0]) snprintf(err, sizeof(err), "the server answered %d", code);
		free(body);
		work_fail(N_("Couldn't reach RetroDX's releases: %s."), err);
		return 0;
	}
	bool found = retrodx_pick_release(body, RDX_MIN_TAG, &rel);
	free(body);
	if (!found) {
		work_fail(N_("No RetroDX release NFL 2K5 can use was found%s."), "");
		return 0;
	}
	SDL_LockMutex(R.lock);
	R.rel = rel;
	SDL_UnlockMutex(R.lock);
	fprintf(stderr, "retrodx: release %s, %s, %ld bytes\n", rel.tag, rel.name, rel.size);
	char path[1400];
	snprintf(path, sizeof(path), "%s/%.200s", workDir, rel.name);
	if (!download_checked(rel.url, path, rel.size, !strncmp(rel.digest, "sha256:", 7) ? rel.digest + 7 : "")) return 0;
	SDL_LockMutex(R.lock);
	snprintf(R.workPath, sizeof(R.workPath), "%s", path);
	R.workState = 1;
	SDL_UnlockMutex(R.lock);
	return 0;
}

/* ---- a newer RetroDX, offered as RetroDS offers its own (the owner, Dec 14, 2026) */

static struct {
	SDL_mutex* lock;
	bool busy, found;
	Uint32 lastAt;     /* (the last check: at most every ten minutes, as RetroDS's own) */
	bool checked;
	RetrodxRelease rel; /* the newer release */
	int installed;     /* the installed release's number */
} UPD;

static int check_thread(void* ud) {
	int installed = (int) (intptr_t) ud;
	char err[200] = "";
	char* body = NULL;
	int code = releases_get(&body, err, sizeof(err));
	RetrodxRelease rel;
	bool found = code == 200 && body && retrodx_pick_release(body, RDX_MIN_TAG, &rel) && tag_number(rel.tag) > installed;
	free(body);
	SDL_LockMutex(UPD.lock);
	UPD.found = found;
	if (found) UPD.rel = rel;
	UPD.installed = installed;
	UPD.busy = false;
	SDL_UnlockMutex(UPD.lock);
	fprintf(stderr, "retrodx: update check: installed dev-%d, %s\n", installed,
	        code != 200 ? "the releases couldn't be read" : found ? rel.tag : "nothing newer");
	return 0;
}

void retrodx_update_check(const Config* cfg) {
	if (!UPD.lock) UPD.lock = SDL_CreateMutex();
	/* (as RetroDS's own: only with update checks on; the tests' release list, always) */
	if (!cfg->updateCheck && !getenv("RETRODS_TEST_RETRODX_RELEASES")) return;
	Uint32 now = SDL_GetTicks();
	if (UPD.busy || (UPD.checked && now - UPD.lastAt < 10 * 60 * 1000)) return;
	int installed = installed_release(cfg);
	if (!installed) return; /* (nothing to update: RetroDX isn't there; players without Xbox games are never asked) */
	UPD.busy = true, UPD.checked = true, UPD.lastAt = now;
	SDL_Thread* t = SDL_CreateThread(check_thread, "retrodx-check", (void*) (intptr_t) installed);
	if (t) SDL_DetachThread(t);
	else UPD.busy = false;
}

/* the newer release's tag, when one was found and RetroDX is still the one it was compared with */
static bool update_available(const Config* cfg, char* tag, size_t n) {
	if (!UPD.lock) return false;
	SDL_LockMutex(UPD.lock);
	bool f = UPD.found;
	int was = UPD.installed;
	if (f && tag) snprintf(tag, n, "%s", UPD.rel.tag);
	SDL_UnlockMutex(UPD.lock);
	return f && installed_release(cfg) == was;
}

/* Not now: this version isn't offered at NFL 2K5's start again (state_dir/retrodx-skip.cfg) */
static void skip_path(const Config* cfg, char* out, size_t n) {
	snprintf(out, n, "%s/retrodx-skip.cfg", cfg->stateDir);
}
static bool skipped(const Config* cfg, const char* tag) {
	char p[600], line[64] = "";
	skip_path(cfg, p, sizeof(p));
	FILE* f = fopen(p, "r");
	if (f) {
		if (!fgets(line, sizeof(line), f)) line[0] = 0;
		fclose(f);
	}
	line[strcspn(line, "\n")] = 0;
	return line[0] && !strcmp(line, tag);
}
static void skip(const Config* cfg, const char* tag) {
	char p[600];
	skip_path(cfg, p, sizeof(p));
	FILE* f = fopen(p, "w");
	if (f) fprintf(f, "%s\n", tag), fclose(f);
	fprintf(stderr, "retrodx: %s not now (not offered at NFL 2K5's start again)\n", tag);
}

/* the device's recommended driver, from its own release page (pinned) */
static int driver_thread(void* ud) {
	const RetrodxDriver* d = ud;
	char dir[1100] = "", path[1400];
	bridge("dir", dir, sizeof(dir));
	snprintf(path, sizeof(path), "%s/%.200s", dir, d->fileName);
	struct stat st;
	char hex[65];
	/* (already here and right: kept) */
	bool have = stat(path, &st) == 0 && st.st_size == d->size && sha256_file_hex(path, hex) && !strcasecmp(hex, d->sha256);
#ifndef __ANDROID__
	if (getenv("RETRODS_TEST_RETRODX")) {
		/* (the tests' stand-in RetroDX: nothing downloaded) */
		fprintf(stderr, "retrodx: would download %s\n", d->url);
		have = true;
	}
#endif
	if (!have && !download_checked(d->url, path, d->size, d->sha256)) return 0;
	SDL_LockMutex(R.lock);
	snprintf(R.workPath, sizeof(R.workPath), "%s", path);
	R.workState = 1;
	SDL_UnlockMutex(R.lock);
	return 0;
}

static void work_start(SDL_ThreadFunction fn, void* ud, const char* name) {
	R.workState = 0, R.workPath[0] = 0, R.workErr[0] = 0;
	SDL_Thread* t = SDL_CreateThread(fn, name, ud);
	if (t) SDL_DetachThread(t);
	else work_fail(N_("Couldn't start the download%s."), "");
}

/* ------------------------------------------------------------ the start: flow */

static void set_msg(bool bad, const char* text) {
	snprintf(R.msg, sizeof(R.msg), "%s", text ? text : "");
	R.msgBad = bad;
	if (R.fromSettings && text && text[0]) {
		snprintf(R.rowMsg, sizeof(R.rowMsg), "%s", text);
		R.rowMsgOk = !bad, R.rowMsgNew = true;
	}
}

/* the rows' work is over (what it did on the note) */
static void settings_done(bool ok, const char* text) {
	set_msg(!ok, text);
	R.phase = PH_IDLE;
	R.fromSettings = R.keepDriver = R.waitPick = false;
}

/* a download or the installer failed: the start's page says so; the rows' note */
static void work_failed(const char* text) {
	if (R.fromSettings) {
		settings_done(false, text);
		return;
	}
	set_msg(true, text);
	R.phase = PH_PAGES;
}

static void finish(Config* cfg, const char* why) {
	fprintf(stderr, "retrodx: start over (%s)\n", why);
	anim_stop();
	R.phase = PH_IDLE;
}

static void plan_pages(void) {
	R.nPages = 0;
	bool setup = R.needSetup || (R.needInstall && !R.offer); /* (an update offered needs no setup again) */
	if (R.needInstall) R.pages[R.nPages++] = PG_INSTALL;
	if (setup) {
		R.pages[R.nPages++] = PG_DRIVER;
		R.pages[R.nPages++] = PG_SCALE;
	}
	/* the controller style, then what Android will ask for the folder, the last before RetroDX opens (the owner, Dec 14, 2026) */
	if (R.needStyle) R.pages[R.nPages++] = PG_STYLE;
	if (setup) R.pages[R.nPages++] = PG_FOLDER;
	R.page = 0;
	R.sel = -1; /* (page_sel: the page's default) */
}

static int page_now(void) {
	if (R.phase == PH_SETUP || R.page >= R.nPages || !R.nPages) return PG_WORK;
	return R.pages[R.page];
}

/* the band first (the list plays it, then calls retrodx_wiped), then the launch */
static void launch(Config* cfg) {
	anim_hold(false); /* (the setup done: the animation may end) */
	R.phase = PH_WIPE;
}

static void send_launch(Config* cfg) {
	char req[1300], out[300] = "";
	snprintf(req, sizeof(req), "launch\n%s\n%s\n%s", package(cfg), RDX_PREFIX, R.rom);
	if (!bridge(req, out, sizeof(out)) || out[0]) {
		char line[400];
		snprintf(line, sizeof(line), tr("RetroDX didn't start: %s."), out[0] ? out : "no answer");
		set_msg(true, line);
		R.phase = PH_PAGES, R.page = R.nPages, R.retry = false; /* (PG_WORK, the reason on it) */
		anim_hold(true);
		return;
	}
	R.phase = PH_LAUNCHED;
	R.launchedAt = ui_clock_ms();
}

/* the setup to RetroDX: the folder, the driver, the render scale */
static void send_setup(Config* cfg) {
	const char* drv = R.keepDriver ? "" : R.driver == DRV_SYSTEM ? "system" : R.driverFile;
	char req[2600], out[300] = "";
	/* (from the rows: the folder as RetroDX has it; the start sends it, the picker opening if need be) */
	snprintf(req, sizeof(req), "setup\n%s\n%s\n%s\n%s\n%d\n%d", package(cfg), RDX_PREFIX, R.fromSettings ? "" : cfg->xboxDir, drv, R.scale, R.fps);
	set_msg(false, tr("Setting up RetroDX..."));
	R.phase = PH_SETUP, R.retry = false;
	if (!bridge(req, out, sizeof(out)) || out[0]) {
		char line[400];
		snprintf(line, sizeof(line), tr("RetroDX couldn't be asked: %s."), out[0] ? out : "no answer");
		if (R.fromSettings) {
			settings_done(false, line);
			return;
		}
		set_msg(true, line);
		R.phase = PH_PAGES, R.page = R.nPages, R.retry = true;
	}
}

/* the pages are done: the driver first if it's to be downloaded, then the setup (or straight in) */
static void pages_done(Config* cfg) {
	R.page = R.nPages; /* (PG_WORK) */
	R.sel = -1;
	if (!R.needSetup && !R.needInstall) {
		launch(cfg);
		return;
	}
	if (R.driver == DRV_RECOMMENDED && R.device && R.device->driver) {
		set_msg(false, tr("Downloading the graphics driver..."));
		R.phase = PH_DRIVER;
		work_start(driver_thread, (void*) R.device->driver, "retrodx-driver");
		return;
	}
	send_setup(cfg);
}

/* RetroDX's answer to the setup ("setup", then RetrodxBridge's fields) */
static void setup_answered(Config* cfg, char* a) {
	char* f[12] = { 0 };
	int n = 0;
	for (char* p = a; p && n < 12; ++n) {
		f[n] = p;
		p = strchr(p, '\n');
		if (p) *p++ = 0;
	}
	const char* result = n > 1 ? f[1] : "", * status = n > 2 ? f[2] : "", * missing = n > 3 ? f[3] : "", * drvErr = n > 4 ? f[4] : "";
	int scale = n > 5 ? atoi(f[5]) : -1;
	int fps = n > 10 && f[10][0] ? atoi(f[10]) : -1; /* (-1: a RetroDX without show_fps, hakux-ds #96) */
	const char* driver = n > 8 ? f[8] : "";
	fprintf(stderr, "retrodx: setup answered: %s, %s, missing [%s], driver %s%s%s, render scale %d\n", result, status, missing,
	        driver, drvErr[0] ? ", driver error " : "", drvErr, scale);
	if (R.fromSettings) {
		char line[400];
		if (strcmp(result, "ok") != 0) {
			settings_done(false, tr("RetroDX closed without answering. Nothing was changed."));
		} else if (!strcmp(status, "unsupported_version") || scale < 0) {
			settings_done(false, tr("This RetroDX is older than NFL 2K5 needs: choose RetroDX to update it."));
		} else if (strstr(missing, "driver")) {
			snprintf(line, sizeof(line), tr("RetroDX didn't take that driver (%s): choose another."), drvErr[0] ? drvErr : "?");
			settings_done(false, line);
		} else {
			/* what RetroDX has now, remembered (the rows show it) */
			/* (its install kept as the start set it: 0 until NFL 2K5's first start has set it up, folder and all) */
			record_write(cfg, record_installed_at(cfg), driver, scale, fps);
			R.pendingScale = R.pendingDriver = R.pendingFps = false;
			snprintf(line, sizeof(line), tr("RetroDX: %dx, %s. It uses them from its next game start."), scale,
			         !strcmp(driver, "system") ? tr("the system driver") : driver);
			settings_done(true, line);
		}
		return;
	}
	R.phase = PH_PAGES, R.page = R.nPages, R.retry = true;
	if (strcmp(result, "ok") != 0) {
		set_msg(true, tr("RetroDX closed without setting up. Try again, or Back."));
		return;
	}
	if (!strcmp(status, "unsupported_version") || scale < 0) {
		/* (no render_scale in the answer: a RetroDX from before dev-6) */
		fprintf(stderr, "retrodx: this RetroDX is older than NFL 2K5 needs: update it\n");
		R.needInstall = R.update = true;
		plan_pages();
		R.phase = PH_PAGES;
		set_msg(false, NULL);
		return;
	}
	if (strstr(missing, "driver")) {
		char line[300];
		snprintf(line, sizeof(line), tr("RetroDX didn't take that driver (%s): choose another."), drvErr[0] ? drvErr : "?");
		for (int i = 0; i < R.nPages; ++i) {
			if (R.pages[i] == PG_DRIVER) R.page = i;
		}
		R.sel = -1;
		set_msg(true, line);
		return;
	}
	if (strstr(missing, "games_folder")) {
		set_msg(true, tr("RetroDX can't read your Xbox games folder yet. Try again opens Android's folder picker on it: choose \"Use this folder\", then \"Allow\"."));
		return;
	}
	/* applied: remembered for this install of RetroDX, then the game */
	long long at = 0;
	retrodx_info(cfg, &at);
	record_write(cfg, at, driver, scale, fps);
	fprintf(stderr, "retrodx: set up (driver %s, %dx)\n", driver, scale);
	set_msg(false, NULL);
	launch(cfg);
}

void retrodx_start(Config* cfg, const char* rom, int ls) {
	if (!R.lock) R.lock = SDL_CreateMutex();
	snprintf(workDir, sizeof(workDir), "%s/retrodx", cfg->stateDir);
	mkdirs(workDir);
	memset(R.pages, 0, sizeof(R.pages));
	snprintf(R.rom, sizeof(R.rom), "%s", rom);
	R.ls = ls;
	R.black = false;
	R.device = retrodx_this_device();
	long long at = 0;
	int v = retrodx_info(cfg, &at);
	R.installedAt = at;
	R.needInstall = v < 1;
	R.update = false;
	R.needSetup = R.needInstall || !at || record_installed_at(cfg) != at;
	/* a newer RetroDX offered, as RetroDS offers its own (the owner, Dec 14, 2026): Not now skips that one */
	R.offer = false;
	if (!R.needInstall && update_available(cfg, R.offerTag, sizeof(R.offerTag)) && !skipped(cfg, R.offerTag) && !cfg->retrodxDebugTest) {
		R.offer = R.needInstall = R.update = true;
		fprintf(stderr, "retrodx: RetroDX %s offered\n", R.offerTag);
	}
	/* the Duo not in Xbox controller style: the owner's banner (Dec 14, 2026) */
	R.needStyle = R.device && R.device->xboxStyle && !retrodx_xbox_style();
	R.driver = R.device && R.device->driver ? DRV_RECOMMENDED : DRV_SYSTEM;
	R.driverFile[0] = 0;
	R.scale = R.device && R.device->renderScale ? R.device->renderScale : 1;
	R.fps = 0; /* (Show FPS: off unless the player turns it on) */
	set_msg(false, NULL);
	plan_pages();
	fprintf(stderr, "retrodx: NFL 2K5 chosen: %s; RetroDX %s (handoff %d), %s%s%s; device %s\n", rom, package(cfg), v,
	        R.needInstall ? "to install" : R.needSetup ? "to set up" : "set up", R.needStyle ? ", Xbox style banner" : "",
	        R.nPages ? "" : ", straight in", R.device ? R.device->name : "not in the table");
	if (cfg->retrodxDebugTest && R.needInstall) {
		/* (the tests never install over the owner's RetroDX) */
		set_msg(true, "Test: install RetroDX's debug build by hand (retrodx_debug_test).");
	}
	bool anim = anim_start(cfg);
	if (R.nPages) anim_hold(true);
	R.phase = anim ? PH_ANIM : (R.nPages ? PH_PAGES : PH_ANIM);
}

bool retrodx_active(void) {
	return R.phase != PH_IDLE && !R.fromSettings; /* (the rows' work goes on behind Settings) */
}

bool retrodx_wipe_due(void) {
	return R.phase == PH_WIPE;
}

void retrodx_wiped(Config* cfg, bool played) {
	R.black = played;
	send_launch(cfg);
}

bool retrodx_black(void) {
	return R.black && R.phase == PH_LAUNCHED;
}

void retrodx_left(void) {
	if (R.phase == PH_LAUNCHED) {
		fprintf(stderr, "retrodx: RetroDX is in front\n");
		anim_stop();
		R.phase = PH_IDLE;
	}
}

/* ------------------------------------------------------------ the setup's page */

static const SDL_Color C_TEXT = { 236, 236, 244, 255 };
static const SDL_Color C_DIM = { 140, 140, 172, 255 };

/* its rows: labels, and the one chosen */
static int page_rows(int pg, const char* labels[6], int* chosen) {
	int n = 0;
	*chosen = -1;
	if (pg == PG_DRIVER) {
		static char rec[200];
		if (R.device && R.device->driver) {
			snprintf(rec, sizeof(rec), tr("Recommended: %s"), R.device->driver->name);
			labels[n++] = rec;
		}
		labels[n++] = tr("A driver file");
		labels[n++] = tr("The system driver");
		int k = R.driver == DRV_RECOMMENDED ? 0 : R.driver == DRV_FILE ? 1 : 2;
		*chosen = R.device && R.device->driver ? k : k - 1;
	} else if (pg == PG_SCALE) {
		static const char* const x[4] = { "1x", "2x", "3x", "4x" };
		for (int i = 0; i < 4; ++i) labels[n++] = x[i];
		labels[n++] = tr("Show FPS"); /* (on and off, its own row under the sizes: the owner, Dec 14, 2026) */
		*chosen = R.scale - 1;
	}
	return n;
}

static const char* page_title(int pg) {
	return pg == PG_INSTALL ? (R.update ? tr("Update RetroDX (Beta)") : tr("RetroDX (Beta)")) : pg == PG_DRIVER ? tr("Graphics driver")
	     : pg == PG_SCALE ? tr("Resolution") : pg == PG_FOLDER ? tr("Your Xbox games") : pg == PG_STYLE ? tr("Controller style") : tr("Setting up RetroDX");
}

static const char* page_text(int pg) {
	switch (pg) {
	case PG_INSTALL:
		if (R.offer) {
			static char t[400];
			snprintf(t, sizeof(t), tr("RetroDX %s is out. RetroDS downloads it from RetroDX's releases on GitHub, and Android asks you to update it. RetroDX keeps its data."), R.offerTag);
			return t;
		}
		return R.update ? tr("NFL 2K5 needs a newer RetroDX. RetroDS downloads it from RetroDX's releases on GitHub, and Android asks you to update it.")
		                : tr("NFL 2K5 plays in RetroDX (Beta), a separate app for Xbox games. RetroDS downloads it from RetroDX's releases on GitHub, and Android asks you to install it.");
	case PG_DRIVER:
		return tr("The graphics driver RetroDX draws the game with. You can change it later in RetroDX's settings.");
	case PG_SCALE:
		return tr("How sharp RetroDX draws the game: 1x is the Xbox's own resolution. Higher is sharper and works the device harder. Show FPS puts its frame counter in a corner. You can change both later in RetroDX's settings.");
	case PG_FOLDER:
		/* (Android lets RetroDX read a folder only once the player allows it there: RetroDS can't for it, HO-4) */
		return tr("Next, RetroDX asks Android to read your Xbox games folder. Android opens its folder picker on it: choose \"Use this folder\", then \"Allow\". Only this once.");
	case PG_STYLE:
		/* (the owner's words, verbatim: Dec 14, 2026) */
		return tr("RetroDX plays best with Xbox controller style. Switch it in the device's settings. (Double press the Home button)");
	default:
		return "";
	}
}

static const char* next_label(int pg) {
	if (pg == PG_INSTALL) return R.update ? tr("Update") : tr("Install");
	if (pg == PG_WORK) return R.retry ? tr("Try again") : NULL;
	bool last = R.page >= R.nPages - 1;
	return last ? tr("Start") : tr("Next");
}

typedef struct {
	SDL_Rect panel, back, next;
	int px, x, w, textY;
} Geom;

static Geom geom(int scr) {
	Geom g;
	int px = (int) ui_px(scr);
	SDL_Rect r = screens[scr].rect;
	int m = px * 2;
	g.px = px;
	g.panel = (SDL_Rect) { m, m, r.w - m * 2, r.h - m * 2 };
	SDL_Rect p = g.panel;
	int h = px * 14, y = p.y + p.h - px * 5 - h;
	g.back = (SDL_Rect) { p.x + px * 6, y, px * 40, h };
	g.next = (SDL_Rect) { p.x + p.w - px * 6 - px * 52, y, px * 52, h };
	g.textY = p.y + px * 27;
	g.x = p.x + px * 10;
	g.w = p.w - px * 20;
	return g;
}

static int rows_y(const Geom* g, int pg) {
	return g->textY + ui_font_wrap_height(TF_BODY, g->w, g->px * 9 / 2, page_text(pg)) + g->px * 6;
}
static SDL_Rect row_rect(const Geom* g, int y0, int i) {
	return (SDL_Rect) { g->panel.x + g->px * 6, y0 + i * (g->px * 18), g->panel.w - g->px * 12, g->px * 16 };
}

static void default_sel(void);

void retrodx_draw(const Config* cfg) {
	/* (the band wipes RetroDX's logo and the kept game list away, never a setup page: the owner, Dec 14, 2026) */
	if (R.phase == PH_IDLE || R.phase == PH_ANIM || R.phase == PH_WIPE || R.phase == PH_LAUNCHED) return;
	int scr = R.ls < nScreens ? R.ls : 0;
	Geom g = geom(scr);
	int px = g.px, pg = page_now();
	SDL_Rect p = g.panel;
	default_sel();
	ui_dim(scr, 150);
	ui_panel(scr, p, px * 4);
	const char* title = page_title(pg);
	int cap = px * 10, tw = ui_label_width(scr, cap, title);
	if (tw > p.w - px * 12) cap = cap * (p.w - px * 12) / tw;
	ui_label(scr, p.x + p.w / 2, p.y + px * 11, cap, title, C_TEXT);
	/* the steps as dots */
	if (R.nPages > 1 && pg != PG_WORK) {
		int d = px * 2, gap = px * 3, w = R.nPages * d + (R.nPages - 1) * gap, x0 = p.x + p.w / 2 - w / 2;
		for (int i = 0; i < R.nPages; ++i)
			ui_fill_round(scr, (SDL_Rect) { x0 + i * (d + gap), p.y + px * 20, d, d }, i <= R.page ? ui_accent_color(AC_SEL_MID) : (SDL_Color) { 90, 88, 110, 255 }, d / 2);
	}
	int y = ui_font_wrap(scr, TF_BODY, g.x, g.textY, g.w, px * 9 / 2, page_text(pg), C_TEXT);
	const char* labels[6];
	int chosen, n = page_rows(pg, labels, &chosen), y0 = rows_y(&g, pg);
	for (int i = 0; i < n; ++i) {
		SDL_Rect r = row_rect(&g, y0, i);
		ui_key(scr, r, px * 3, R.sel == i ? KEY_SEL : i == chosen ? KEY_LIT : KEY_PLAIN);
		SDL_Color ink = R.sel != i && i == chosen ? ui_ink_on(ui_key_mid(KEY_LIT)) : C_TEXT;
		ui_font_text(scr, TF_BOLD, r.x + px * 6, r.y + r.h / 2, px * 5, labels[i], ink, -1);
		const char* val = NULL;
		if (pg == PG_SCALE && i < 4 && R.device && R.device->renderScale == i + 1) val = tr("Recommended for this device");
		if (pg == PG_SCALE && i == 4) val = R.fps ? tr("On") : tr("Off");
		if (pg == PG_DRIVER && i == chosen && R.driver == DRV_FILE && R.driverName[0]) val = R.driverName;
		if (val) ui_font_text(scr, TF_BODY, r.x + r.w - px * 6, r.y + r.h / 2, px * 4, val, ink, 1);
		y = r.y + r.h + px * 4;
	}
	if (pg == PG_FOLDER && cfg->xboxDir[0]) {
		/* the folder, as the picker will show it (from the storage's root) */
		const char* d = cfg->xboxDir, * root = "/storage/emulated/0/";
		if (!strncmp(d, root, strlen(root))) d += strlen(root);
		y = ui_font_wrap(scr, TF_BOLD, g.x, y + px * 4, g.w, px * 5, d, C_TEXT) + px * 3;
	}
	if (pg == PG_INSTALL && R.phase == PH_PAGES && !R.msg[0])
		y = ui_font_wrap(scr, TF_BODY, g.x, y + px * 2, g.w, px * 4, R.update ? tr("Nothing is downloaded until you choose Update.") : tr("Nothing is downloaded until you choose Install."), C_DIM) + px * 3;
	if (R.msg[0]) {
		char line[500];
		if ((R.phase == PH_FETCH || R.phase == PH_DRIVER) && R.workState == 0) snprintf(line, sizeof(line), "%s %d%%", R.msg, R.percent);
		else snprintf(line, sizeof(line), "%s", R.msg);
		ui_font_wrap(scr, TF_BODY, g.x, y + px * 2, g.w, px * 4, line, R.msgBad ? ui_accent_color(AC_HI) : C_DIM);
	}
	/* the buttons: Back (bottom left), and Next / Install / Start / Try again */
	bool busy = R.phase != PH_PAGES;
	int b = R.sel - n; /* 0 Back, 1 Next */
	ui_key(scr, g.back, px * 3, b == 0 ? KEY_SEL : KEY_PLAIN);
	ui_label(scr, g.back.x + g.back.w / 2, g.back.y + g.back.h / 2, px * 5, R.offer && pg == PG_INSTALL && R.phase == PH_PAGES ? tr("Not now") : tr("Back"), C_TEXT);
	const char* nl = next_label(pg);
	if (nl && !busy) {
		ui_key(scr, g.next, px * 3, b == 1 ? KEY_SEL : KEY_LIT);
		ui_label(scr, g.next.x + g.next.w / 2, g.next.y + g.next.h / 2, px * 5, nl, b == 1 ? C_TEXT : ui_ink_on(ui_key_mid(KEY_LIT)));
	}
}

/* the page's default: Next, the recommended choice already made (one tap takes it: #128), or
 * Back where there's no Next */
static void default_sel(void) {
	if (R.sel >= 0) return;
	const char* labels[6];
	int chosen, pg = page_now(), n = page_rows(pg, labels, &chosen);
	R.sel = next_label(pg) ? n + 1 : n;
}

/* ------------------------------------------------------------ the setup's input */

static void go_back(Config* cfg) {
	if (R.phase == PH_FETCH || R.phase == PH_DRIVER) return; /* (a download runs to its end) */
	if (R.offer && page_now() == PG_INSTALL) {
		/* Not now: that version not offered again, and on to the game (or the pages still to come) */
		skip(cfg, R.offerTag);
		R.offer = R.needInstall = R.update = false;
		plan_pages();
		set_msg(false, NULL);
		if (!R.nPages) pages_done(cfg);
		return;
	}
	if (R.page == 0 || page_now() == PG_WORK) {
		if (page_now() == PG_WORK && R.nPages) {
			R.page = R.nPages - 1, R.sel = -1, R.phase = PH_PAGES;
			set_msg(false, NULL);
			return;
		}
		finish(cfg, "the player went back");
		return;
	}
	--R.page;
	R.sel = -1;
	set_msg(false, NULL);
}

static void go_next(Config* cfg) {
	int pg = page_now();
	if (pg == PG_WORK) {
		if (R.retry) send_setup(cfg);
		return;
	}
	if (pg == PG_INSTALL) {
		if (cfg->retrodxDebugTest) return; /* (never over the owner's RetroDX) */
		mkdirs(workDir);
		set_msg(false, R.update ? tr("Downloading RetroDX's update...") : tr("Downloading RetroDX..."));
		R.phase = PH_FETCH;
		work_start(fetch_thread, NULL, "retrodx-fetch");
		return;
	}
	if (pg == PG_DRIVER && R.driver == DRV_FILE && !R.driverFile[0]) {
		set_msg(true, tr("Choose the driver file first, or another driver."));
		return;
	}
	set_msg(false, NULL);
	if (R.page + 1 < R.nPages) {
		++R.page;
		R.sel = -1;
		return;
	}
	pages_done(cfg);
}

static void choose_row(Config* cfg, int i) {
	(void) cfg;
	int pg = page_now();
	const char* labels[6];
	int chosen, n = page_rows(pg, labels, &chosen);
	R.sel = n + 1; /* (chosen: on to Next) */
	if (pg == PG_SCALE && i == 4) {
		R.fps = !R.fps, R.sel = i; /* (a switch: the focus stays on it) */
		return;
	}
	if (pg == PG_SCALE) R.scale = i + 1;
	if (pg == PG_DRIVER) {
		int k = R.device && R.device->driver ? i : i + 1;
		R.driver = k;
		set_msg(false, NULL);
		if (k == DRV_FILE) {
			char out[200] = "";
			R.sel = i; /* (until the file's picked) */
			if (!bridge("pickdriver", out, sizeof(out)) || out[0]) set_msg(true, tr("Android's file picker couldn't open."));
		}
	}
}

static void input(Config* cfg) {
	default_sel();
	int pg = page_now();
	const char* labels[6];
	int chosen, n = page_rows(pg, labels, &chosen), last = n + 1; /* (rows, Back, Next) */
	if (btn_pressed(B_DOWN)) R.sel = SDL_min(R.sel + 1, last);
	if (btn_pressed(B_UP)) R.sel = R.sel >= n ? (n ? n - 1 : R.sel) : SDL_max(R.sel - 1, 0);
	if (btn_pressed(B_RIGHT) && R.sel == n) R.sel = n + 1;
	if (btn_pressed(B_LEFT) && R.sel == n + 1) R.sel = n;
	if (btn_pressed(B_B)) {
		go_back(cfg);
		return;
	}
	if (btn_pressed(B_A)) {
		if (R.sel < n) choose_row(cfg, R.sel);
		else if (R.sel == n) go_back(cfg);
		else go_next(cfg);
		return;
	}
	Pointer pt;
	while (ui_next_pointer(&pt)) {
		if (pt.kind != 2 || pt.screen != R.ls) continue;
		Geom g = geom(R.ls);
		SDL_Point at = { pt.x, pt.y };
		int y0 = rows_y(&g, pg);
		for (int i = 0; i < n; ++i) {
			SDL_Rect r = row_rect(&g, y0, i);
			if (SDL_PointInRect(&at, &r)) R.sel = i, choose_row(cfg, i);
		}
		if (SDL_PointInRect(&at, &g.back)) {
			go_back(cfg);
			return;
		}
		if (SDL_PointInRect(&at, &g.next) && next_label(pg)) {
			go_next(cfg);
			return;
		}
	}
}

/* ------------------------------------------------------------ once a frame */

void retrodx_frame(Config* cfg) {
	if (R.phase == PH_IDLE) return;
	char a[2048];
	/* the downloads' progress and ends */
	if (R.phase == PH_FETCH || R.phase == PH_DRIVER) {
		SDL_LockMutex(R.lock);
		int st = R.workState;
		char path[1400], err[300];
		snprintf(path, sizeof(path), "%s", R.workPath);
		snprintf(err, sizeof(err), "%s", R.workErr);
		SDL_UnlockMutex(R.lock);
		long size = R.phase == PH_FETCH ? R.rel.size : R.device && R.device->driver ? R.device->driver->size : 0;
		if (st == 0 && size > 0) {
			char part[1300];
			if (R.phase == PH_FETCH) snprintf(part, sizeof(part), "%s/%s.part", workDir, R.rel.name);
			else part[0] = 0;
			struct stat s;
			if (part[0] && stat(part, &s) == 0) R.percent = (int) SDL_min(100, s.st_size * 100 / size);
		}
		if (st == -1) {
			work_failed(err);
		} else if (st == 1 && R.phase == PH_FETCH) {
			set_msg(false, tr("Android is asking you to install RetroDX."));
			R.phase = PH_INSTALL;
#ifdef __ANDROID__
			char e[200] = "";
			if (!android_install_apk_for(path, package(cfg), e, sizeof(e))) {
				char line[300];
				snprintf(line, sizeof(line), tr("Couldn't start installing RetroDX: %s."), e);
				work_failed(line);
			}
#else
			fprintf(stderr, "retrodx: would install %s\n", path); /* (the PC: installed at once) */
#endif
		} else if (st == 1 && R.phase == PH_DRIVER) {
			snprintf(R.driverFile, sizeof(R.driverFile), "%s", path);
			send_setup(cfg);
		}
	}
	if (R.phase == PH_INSTALL) {
		int st = 2;
		char m[200] = "";
#ifdef __ANDROID__
		st = android_take_install_result(m, sizeof(m));
#endif
		if (st == 2 && R.rel.tag[0]) installed_note(cfg, R.rel.tag);
		if (st == 2 && R.fromSettings) {
			fprintf(stderr, "retrodx: RetroDX installed (Integrations)\n");
			if (UPD.lock) SDL_LockMutex(UPD.lock), UPD.found = false, SDL_UnlockMutex(UPD.lock);
			settings_done(true, R.update ? tr("RetroDX is updated.") : tr("RetroDX is installed. NFL 2K5's one-time setup runs at its first start."));
			R.update = false;
		} else if (st == 2 && R.offer) {
			/* updated: on to the game (or the pages still to come), its setup as it was */
			fprintf(stderr, "retrodx: RetroDX updated to %s\n", R.offerTag);
			R.offer = R.needInstall = R.update = false;
			if (UPD.lock) SDL_LockMutex(UPD.lock), UPD.found = false, SDL_UnlockMutex(UPD.lock);
			plan_pages();
			R.phase = PH_PAGES;
			set_msg(false, tr("RetroDX is updated."));
			if (!R.nPages) pages_done(cfg);
		} else if (st == 2) {
			/* installed: on to the driver */
			fprintf(stderr, "retrodx: RetroDX installed\n");
			R.needInstall = false, R.needSetup = true;
			bool upd = R.update;
			R.update = false;
			plan_pages();
			R.phase = PH_PAGES;
			set_msg(false, upd ? tr("RetroDX is updated.") : tr("RetroDX is installed."));
		} else if (st == -2) {
			if (R.fromSettings) settings_done(true, tr("Not installed."));
			else set_msg(false, tr("Not installed. Install asks again.")), R.phase = PH_PAGES;
		} else if (st < 0) {
			char line[300];
			snprintf(line, sizeof(line), tr("Android couldn't install RetroDX%s%s."), m[0] ? ": " : "", m);
			work_failed(line);
		}
	}
	/* RetroDX's answer, a picked driver file */
	if (bridge_answer(a, sizeof(a))) {
		if (!strncmp(a, "setup\n", 6) && R.phase == PH_SETUP) setup_answered(cfg, a);
		else if (!strncmp(a, "picked\n", 7) && R.waitPick) {
			/* (the rows' driver file: handed over as soon as it's picked) */
			const char* path = a + 7;
			R.waitPick = false;
			fprintf(stderr, "retrodx: driver file %s (Integrations)\n", path[0] ? path : "(none)");
			if (!path[0]) {
				R.pendingDriver = false;
				settings_done(true, tr("No driver file chosen. Nothing was changed."));
			} else {
				snprintf(R.driverFile, sizeof(R.driverFile), "%.1300s", path);
				R.driver = DRV_FILE, R.keepDriver = false;
				send_setup(cfg);
			}
		} else if (!strncmp(a, "picked\n", 7)) {
			const char* path = a + 7;
			snprintf(R.driverFile, sizeof(R.driverFile), "%.1300s", path);
			const char* base = strrchr(path, '/');
			snprintf(R.driverName, sizeof(R.driverName), "%.190s", base ? base + 1 : path);
			if (!path[0]) {
				R.driver = R.device && R.device->driver ? DRV_RECOMMENDED : DRV_SYSTEM;
				set_msg(false, tr("No driver file chosen."));
			} else {
				const char* labels[6];
				int chosen;
				R.sel = page_rows(PG_DRIVER, labels, &chosen) + 1; /* (picked: on to Next) */
			}
			fprintf(stderr, "retrodx: driver file %s\n", path[0] ? path : "(none)");
		}
	}
	switch (R.phase) {
	case PH_ANIM:
		/* the animation: the setup once the paint is done; else the handoff, by the paint's end at the latest */
		if (R.nPages && anim_painted()) R.phase = PH_PAGES;
		else if (!R.nPages && anim_painted()) launch(cfg);
		break;
	case PH_PAGES:
		input(cfg);
		break;
	case PH_LAUNCHED:
		/* (held until RetroDX's window covers RetroDS: retrodx_left; a launch that never came, after 8 s) */
		if (ui_clock_ms() - R.launchedAt > 8000) finish(cfg, "RetroDX didn't come to the front");
		break;
	default:
		break;
	}
}

/* ------------------------------------------------------------ Settings > Integrations > RetroDX */

/* what RetroDS set up last (retrodx.cfg): the driver's name ("system" or its meta.json name), the scale */
static void record_values(const Config* cfg, char* driver, size_t n, int* scale, int* fps) {
	char p[600], line[300];
	record_path(cfg, p, sizeof(p));
	FILE* f = fopen(p, "r");
	driver[0] = 0, *scale = 0, *fps = -1;
	while (f && fgets(line, sizeof(line), f)) {
		if (!strncmp(line, "driver = ", 9)) snprintf(driver, n, "%.*s", (int) strcspn(line + 9, "\n"), line + 9);
		sscanf(line, "render_scale = %d", scale);
		sscanf(line, "show_fps = %d", fps);
	}
	if (f) fclose(f);
}

/* the driver choices the rows step through, as the start's page has them */
static int driver_choices(int* out) {
	int n = 0;
	const RetrodxDevice* d = retrodx_this_device();
	if (d && d->driver) out[n++] = DRV_RECOMMENDED;
	out[n++] = DRV_FILE;
	out[n++] = DRV_SYSTEM;
	return n;
}

static const char* driver_choice_name(int k) {
	const RetrodxDevice* d = retrodx_this_device();
	static char rec[200];
	if (k == DRV_RECOMMENDED && d && d->driver) {
		snprintf(rec, sizeof(rec), tr("Recommended: %s"), d->driver->name);
		return rec;
	}
	return k == DRV_FILE ? tr("A driver file") : tr("The system driver");
}

bool retrodx_row(const char* id) {
	return id && !strncmp(id, "@rdx_", 5);
}

const char* retrodx_row_label(const char* id) {
	if (!strcmp(id, "@rdx_app")) return N_("RetroDX");
	if (!strcmp(id, "@rdx_scale")) return N_("Resolution");
	if (!strcmp(id, "@rdx_fps")) return N_("Show FPS");
	if (!strcmp(id, "@rdx_driver")) return N_("Graphics driver");
	if (!strcmp(id, "@rdx_folder")) return N_("Xbox games");
	if (!strcmp(id, "@rdx_settings")) return N_("RetroDX's settings");
	if (!strcmp(id, "@rdx_again")) return N_("Set up again");
	return id;
}

const char* retrodx_row_value(const Config* cfg, const char* id) {
	static char buf[300];
	if (!strcmp(id, "@rdx_app")) {
		if (R.fromSettings && (R.phase == PH_FETCH || R.phase == PH_INSTALL)) {
			if (R.phase == PH_FETCH) snprintf(buf, sizeof(buf), tr("Downloading %d%%"), R.percent);
			else snprintf(buf, sizeof(buf), "%s", tr("Installing"));
			return buf;
		}
		char tag[48];
		if (retrodx_status(cfg) != RETRODX_NOT_INSTALLED && update_available(cfg, tag, sizeof(tag))) {
			snprintf(buf, sizeof(buf), tr("Update to %s"), tag);
			return buf;
		}
		return tr(retrodx_status_text(retrodx_status(cfg)));
	}
	char drv[160];
	int scale, fps;
	record_values(cfg, drv, sizeof(drv), &scale, &fps);
	if (!strcmp(id, "@rdx_fps")) {
		int v = R.pendingFps ? R.pendFps : fps;
		return v < 0 ? tr("Not set up yet") : v ? tr("On") : tr("Off");
	}
	if (!strcmp(id, "@rdx_scale")) {
		int v = R.pendingScale ? R.pendScale : scale;
		if (v < 1) return tr("Not set up yet");
		snprintf(buf, sizeof(buf), "%dx", v);
		return buf;
	}
	if (!strcmp(id, "@rdx_driver")) {
		if (R.pendingDriver) return driver_choice_name(R.pendDriver);
		if (!drv[0]) return tr("Not set up yet");
		snprintf(buf, sizeof(buf), "%s", !strcmp(drv, "system") ? tr("The system driver") : drv);
		return buf;
	}
	if (!strcmp(id, "@rdx_folder")) {
		const char* d = cfg->xboxDir, * root = "/storage/emulated/0/";
		if (!d[0]) return tr("Not chosen");
		if (!strncmp(d, root, strlen(root))) d += strlen(root);
		snprintf(buf, sizeof(buf), "%.290s", d);
		return buf;
	}
	return NULL;
}

const char* retrodx_row_off(const Config* cfg, const char* id) {
	if (!strcmp(id, "@rdx_app") || !strcmp(id, "@rdx_folder")) return NULL;
	if (retrodx_info(cfg, NULL) < 1) return N_("Install RetroDX first");
	if (R.phase != PH_IDLE && !R.fromSettings) return N_("NFL 2K5 is starting");
	return NULL;
}

/* the steps' value: sent once the player stops stepping (one handoff, not one a press); timed on
 * ui_clock_ms, which the tests run a game frame a tick (#141: on SDL's clock a busy PC made it one a press) */
#define ROW_SETTLE_MS 1200

void retrodx_row_use(Config* cfg, const char* id, int dir) {
	if (!R.lock) R.lock = SDL_CreateMutex();
	snprintf(workDir, sizeof(workDir), "%s/retrodx", cfg->stateDir);
	char out[300] = "", req[300];
	if (!strcmp(id, "@rdx_app")) {
		if (dir < 0 || (R.fromSettings && R.phase != PH_IDLE)) return;
		long long at = 0;
		char tag[48];
		bool upd = retrodx_info(cfg, &at) >= 1 && update_available(cfg, tag, sizeof(tag)) && !cfg->retrodxDebugTest;
		if (retrodx_info(cfg, &at) >= 1 && !upd) {
			snprintf(req, sizeof(req), "open\n%s\n%s\napp", package(cfg), RDX_PREFIX);
			if (!bridge(req, out, sizeof(out)) || out[0]) set_msg(true, tr("RetroDX didn't open.")), R.rowMsgNew = true;
			return;
		}
		if (cfg->retrodxDebugTest) return; /* (never over the owner's RetroDX) */
		R.fromSettings = true;
		R.update = upd;
		R.device = retrodx_this_device();
		mkdirs(workDir);
		set_msg(false, upd ? tr("Downloading RetroDX's update...") : tr("Downloading RetroDX..."));
		R.phase = PH_FETCH;
		work_start(fetch_thread, NULL, "retrodx-fetch");
		return;
	}
	if (retrodx_row_off(cfg, id)) return;
	char drv[160];
	int scale, fps;
	record_values(cfg, drv, sizeof(drv), &scale, &fps);
	if (!strcmp(id, "@rdx_fps")) {
		R.pendFps = !(R.pendingFps ? R.pendFps : fps > 0);
		R.pendingFps = true, R.pendingAt = ui_clock_ms();
	} else if (!strcmp(id, "@rdx_scale")) {
		const RetrodxDevice* d = retrodx_this_device();
		int v = R.pendingScale ? R.pendScale : scale > 0 ? scale : d && d->renderScale ? d->renderScale : 1;
		R.pendScale = (v - 1 + (dir < 0 ? 3 : 1)) % 4 + 1;
		R.pendingScale = true, R.pendingAt = ui_clock_ms();
	} else if (!strcmp(id, "@rdx_driver")) {
		int ch[3], n = driver_choices(ch), at = 0;
		int cur = R.pendingDriver ? R.pendDriver : !strcmp(drv, "system") ? DRV_SYSTEM : (drv[0] && ch[0] == DRV_RECOMMENDED) ? DRV_RECOMMENDED : DRV_FILE;
		for (int i = 0; i < n; ++i) {
			if (ch[i] == cur) at = i;
		}
		R.pendDriver = ch[(at + (dir < 0 ? n - 1 : 1)) % n];
		R.pendingDriver = true, R.pendingAt = ui_clock_ms();
	} else if (!strcmp(id, "@rdx_settings") && dir > 0) {
		/* RetroDX's own Settings, where it answers the action (hakux-ds #88); else RetroDX */
		snprintf(req, sizeof(req), "open\n%s\n%s\nsettings", package(cfg), RDX_PREFIX);
		if (!bridge(req, out, sizeof(out))) set_msg(true, tr("RetroDX didn't open.")), R.rowMsgNew = true;
		else if (!strcmp(out, "app")) snprintf(R.rowMsg, sizeof(R.rowMsg), "%s", tr("This RetroDX opens at its library: its settings are behind its gear.")), R.rowMsgOk = true, R.rowMsgNew = true;
	} else if (!strcmp(id, "@rdx_again") && dir > 0) {
		char p[600];
		record_path(cfg, p, sizeof(p));
		unlink(p);
		fprintf(stderr, "retrodx: set up again at NFL 2K5's next start (Integrations)\n");
		snprintf(R.rowMsg, sizeof(R.rowMsg), "%s", tr("NFL 2K5's one-time setup runs again at its next start."));
		R.rowMsgOk = true, R.rowMsgNew = true;
	}
}

void retrodx_poll(Config* cfg) {
	/* the steps settled: sent to RetroDX (a driver to download first, a file to pick first) */
	if ((R.pendingScale || R.pendingDriver || R.pendingFps) && R.phase == PH_IDLE && ui_clock_ms() - R.pendingAt > ROW_SETTLE_MS) {
		R.fromSettings = true;
		R.device = retrodx_this_device();
		R.scale = R.pendingScale ? R.pendScale : 0;
		R.fps = R.pendingFps ? R.pendFps : -1; /* (-1: as RetroDX has it) */
		R.keepDriver = !R.pendingDriver;
		R.driver = R.pendingDriver ? R.pendDriver : DRV_SYSTEM;
		R.driverFile[0] = 0;
		fprintf(stderr, "retrodx: Integrations:%s%s%s\n", R.pendingScale ? " resolution" : "", R.pendingDriver ? " graphics driver" : "",
		        R.pendingFps ? " Show FPS" : "");
		R.pendingScale = R.pendingDriver = R.pendingFps = false;
		if (!R.keepDriver && R.driver == DRV_RECOMMENDED && R.device && R.device->driver) {
			set_msg(false, tr("Downloading the graphics driver..."));
			R.phase = PH_DRIVER;
			work_start(driver_thread, (void*) R.device->driver, "retrodx-driver");
		} else if (!R.keepDriver && R.driver == DRV_FILE) {
			char out[200] = "";
			R.waitPick = true;
			R.phase = PH_SETUP; /* (waiting: the picker, then the setup) */
			if (!bridge("pickdriver", out, sizeof(out)) || out[0]) settings_done(false, tr("Android's file picker couldn't open."));
		} else {
			send_setup(cfg);
		}
	}
	if (R.fromSettings) retrodx_frame(cfg);
}

bool retrodx_row_message(char* out, size_t n, bool* ok) {
	if (!R.rowMsgNew) return false;
	R.rowMsgNew = false;
	snprintf(out, n, "%s", R.rowMsg);
	*ok = R.rowMsgOk;
	return true;
}
