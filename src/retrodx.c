#include "retrodx.h"

#include "json.h"

#include <SDL.h>
#include <ctype.h>
#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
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
 * not checked on a device. Both 3x. The Xbox style banner: the Duo only (the Thor's setting isn't
 * known yet: findings, #128). */
static const RetrodxDevice DEVICES[] = {
	{ "Retroid Pocket Duo", "Retroid Pocket Duo", NULL, "CQ7790S", &TURNIP_DUO, 3, true },
	{ "AYN Thor", "Thor", "AYN", NULL, NULL, 3, false },
};

/* lowercase letters and digits only */
static void device_key(const char* s, char* out, size_t n) {
	size_t k = 0;
	for (; s && *s && k + 1 < n; ++s) {
		if (isalnum((unsigned char) *s)) out[k++] = (char) tolower((unsigned char) *s);
	}
	out[k] = 0;
}

const RetrodxDevice* retrodx_device_for(const char* manufacturer, const char* model, const char* soc) {
	char m[96], maker[96], k[96];
	device_key(model, m, sizeof(m));
	device_key(manufacturer, maker, sizeof(maker));
	for (size_t i = 0; i < sizeof(DEVICES) / sizeof(*DEVICES); ++i) {
		device_key(DEVICES[i].model, k, sizeof(k));
		if (strcmp(k, m) != 0) continue;
		if (DEVICES[i].manufacturer) {
			device_key(DEVICES[i].manufacturer, k, sizeof(k));
			if (strcmp(k, maker) != 0) continue;
		}
		return &DEVICES[i];
	}
	char chip[64];
	snprintf(chip, sizeof(chip), "%s", soc ? soc : "");
	char* c = chip;
	while (isspace((unsigned char) *c)) ++c;
	for (char* e = c + strlen(c); e > c && isspace((unsigned char) e[-1]); *--e = 0) {}
	if (!*c) return NULL;
	for (size_t i = 0; i < sizeof(DEVICES) / sizeof(*DEVICES); ++i) {
		if (DEVICES[i].soc && !strcasecmp(DEVICES[i].soc, c)) return &DEVICES[i];
	}
	return NULL;
}

const RetrodxDevice* retrodx_this_device(void) {
	char maker[96] = "", model[96] = "", soc[64] = "";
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
	return retrodx_device_for(maker, model, soc);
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
