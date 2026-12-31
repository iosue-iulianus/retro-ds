/* RetroDS's emulator: a libretro core loaded from a .so (see emu.h). */
#include "emu.h"
#include "disc.h"
#include "emu_gl.h"
#include "libretro.h"
#include "patch.h"

#include <ctype.h>
#include <dlfcn.h>
#include <errno.h>
#include <pthread.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <unistd.h>
#include <zlib.h>

/* ------------------------------------------------------------ the cores */

typedef struct EmuCore {
	void* handle;
	const System* sys;
	int slot; /* which of its system's core copies */
	char dataDir[1200]; /* the core's own system and save folder */
	unsigned pixelFormat;
	uint8_t* rom; /* the ROM as played, kept while the game is loaded */
	size_t romSize;
	char disc[1200]; /* a disc: the path the core was given ("" otherwise) */
	/* Flycast's disc control (#259): the disc waiting to go in while the
	 * drive is open, and for how many more frames it is */
	struct retro_disk_control_ext_callback disk;
	bool hasDisk;
	char discNext[1200];
	int discWait;

	void (*set_environment)(retro_environment_t);
	void (*set_video_refresh)(retro_video_refresh_t);
	void (*set_audio_sample)(retro_audio_sample_t);
	void (*set_audio_sample_batch)(retro_audio_sample_batch_t);
	void (*set_input_poll)(retro_input_poll_t);
	void (*set_input_state)(retro_input_state_t);
	void (*init)(void);
	void (*deinit)(void);
	unsigned (*api_version)(void);
	void (*get_system_info)(struct retro_system_info*);
	void (*get_system_av_info)(struct retro_system_av_info*);
	void (*set_controller_port_device)(unsigned, unsigned);
	void (*reset)(void);
	void (*run)(void);
	size_t (*serialize_size)(void);
	bool (*serialize)(void*, size_t);
	bool (*unserialize)(const void*, size_t);
	void (*cheat_reset)(void);
	void (*cheat_set)(unsigned, bool, const char*);
	bool (*load_game)(const struct retro_game_info*);
	void (*unload_game)(void);
	void* (*get_memory_data)(unsigned);
	size_t (*get_memory_size)(unsigned);
	void (*hide)(int, int, int); /* RetroDS's bsnes patch: retrods_hide (NULL in other cores) */
	void (*hide_sprites)(const int*, int); /* the same: retrods_hide_sprites */
	/* RetroDS's Flycast patch: the VMU's screen, 48 x 32 bytes (0: a lit
	 * pixel), the last row first, and how often the game has written it */
	const uint8_t* (*vmu_screen)(int, uint64_t*);
	char name[64];
	unsigned cheats; /* codes given to the core */
	char saveDir[1200]; /* where the core keeps the player's saves itself ("": its own folder) */
	bool optionsNew;    /* the core is told once that its options changed (GET_VARIABLE_UPDATE) */

	/* A core that draws with the GPU (System.gpu): every call into it runs
	 * on a thread of its own, where its context (emu_gl.h) stays current,
	 * so no caller's thread ever has two contexts to switch between. */
	bool gpu;
	struct retro_hw_render_callback hw;
	bool hwAsked;
	EmuGl* gl;
	pthread_t thread;
	bool threadOn;
	pthread_mutex_t jobLock;
	pthread_cond_t jobCond, jobDone;
	void (*job)(Emu*, void*);
	void* jobArg;
	bool jobBusy, quit;
} EmuCore;

static pthread_mutex_t coresLock = PTHREAD_MUTEX_INITIALIZER;
static char corePaths[SYS_COUNT][EMU_CORES][1024];
static int nCorePaths[SYS_COUNT];
static bool coreBusy[SYS_COUNT][EMU_CORES];
static char cacheDir[1024];
static char biosDir[1024];

/* libretro's callbacks carry no context: each call into a core says which
 * Emu it's for, per thread (an Emu runs on one thread at a time). */
static __thread Emu* cur;
#define ENTER(e) Emu* prevCur = cur; cur = (e)
#define LEAVE() cur = prevCur

static bool debugLog(void) {
	static int on = -1;
	if (on < 0) on = getenv("RETRODS_DEBUG") != NULL;
	return on;
}

/* ------------------------------------------------------------ calls into a core
 * fn(e, arg) with the core's callbacks answering for e: on the caller's
 * thread, or for a GPU core on the core's own, waited for. */

static void* core_thread(void* arg) {
	Emu* e = arg;
	EmuCore* c = e->core;
	cur = e;
	pthread_mutex_lock(&c->jobLock);
	for (;;) {
		while (!c->jobBusy && !c->quit) pthread_cond_wait(&c->jobCond, &c->jobLock);
		if (!c->jobBusy) break;
		void (*fn)(Emu*, void*) = c->job;
		void* a = c->jobArg;
		pthread_mutex_unlock(&c->jobLock);
		fn(e, a);
		pthread_mutex_lock(&c->jobLock);
		c->jobBusy = false;
		pthread_cond_broadcast(&c->jobDone);
	}
	pthread_mutex_unlock(&c->jobLock);
	return NULL;
}

static bool core_thread_start(Emu* e) {
	EmuCore* c = e->core;
	pthread_mutex_init(&c->jobLock, NULL);
	pthread_cond_init(&c->jobCond, NULL);
	pthread_cond_init(&c->jobDone, NULL);
	pthread_attr_t attr;
	pthread_attr_init(&attr);
	pthread_attr_setstacksize(&attr, 8u << 20); /* (Android's default is 1 MB: the core draws on this thread) */
	c->threadOn = pthread_create(&c->thread, &attr, core_thread, e) == 0;
	pthread_attr_destroy(&attr);
	return c->threadOn;
}

static void core_thread_stop(EmuCore* c) {
	if (!c->threadOn) return;
	pthread_mutex_lock(&c->jobLock);
	c->quit = true;
	pthread_cond_signal(&c->jobCond);
	pthread_mutex_unlock(&c->jobLock);
	pthread_join(c->thread, NULL);
	c->threadOn = false;
	pthread_mutex_destroy(&c->jobLock);
	pthread_cond_destroy(&c->jobCond);
	pthread_cond_destroy(&c->jobDone);
}

static void on_core(Emu* e, void (*fn)(Emu*, void*), void* arg) {
	EmuCore* c = e->core;
	if (!c->threadOn) {
		ENTER(e);
		fn(e, arg);
		LEAVE();
		return;
	}
	pthread_mutex_lock(&c->jobLock);
	c->job = fn, c->jobArg = arg, c->jobBusy = true;
	pthread_cond_signal(&c->jobCond);
	while (c->jobBusy) pthread_cond_wait(&c->jobDone, &c->jobLock);
	pthread_mutex_unlock(&c->jobLock);
}

void emu_set_cores(SysId sys, const char* const* paths, int n, const char* cache) {
	if (sys < 0 || sys >= SYS_COUNT) return;
	pthread_mutex_lock(&coresLock);
	nCorePaths[sys] = 0;
	for (int i = 0; i < n && i < EMU_CORES; ++i) snprintf(corePaths[sys][nCorePaths[sys]++], sizeof(corePaths[0][0]), "%s", paths[i]);
	snprintf(cacheDir, sizeof(cacheDir), "%s", cache ? cache : "");
	if (cacheDir[0]) mkdir(cacheDir, 0755);
	pthread_mutex_unlock(&coresLock);
}

static bool copy_if_changed(const char* from, const char* to) {
	struct stat a, b;
	if (stat(from, &a)) return false;
	if (!stat(to, &b) && b.st_size == a.st_size && b.st_mtime >= a.st_mtime) return true;
	FILE* in = fopen(from, "rb");
	char tmp[1100];
	snprintf(tmp, sizeof(tmp), "%s.tmp", to);
	FILE* out = in ? fopen(tmp, "wb") : NULL;
	bool ok = in && out;
	char buf[1 << 16];
	size_t k;
	while (ok && (k = fread(buf, 1, sizeof(buf), in)) > 0) ok = fwrite(buf, 1, k, out) == k;
	if (in) fclose(in);
	if (out && fclose(out)) ok = false;
	return ok && rename(tmp, to) == 0;
}

/* "core-a" (the SNES's, as before there were others), "core-psx-a" */
static void core_name(const System* sys, int slot, char* out, size_t n) {
	if (sys->id == SYS_SNES) snprintf(out, n, "core-%c", 'a' + slot);
	else snprintf(out, n, "core-%s-%c", sys->key, 'a' + slot);
}

bool emu_set_core_copies(SysId id, const char* core, const char* cache) {
	const System* sys = system_get(id);
	if (!sys) return false;
	mkdir(cache, 0755);
	char paths[EMU_CORES][1200];
	const char* list[EMU_CORES];
	int n = sys->coreCopies < EMU_CORES ? sys->coreCopies : EMU_CORES;
	for (int i = 0; i < n; ++i) {
		char name[32];
		core_name(sys, i, name, sizeof name);
		snprintf(paths[i], sizeof(paths[i]), "%s/%s.so", cache, name);
		if (!copy_if_changed(core, paths[i])) {
			fprintf(stderr, "emu: can't copy the %s core %s to %s\n", sys->name, core, paths[i]);
			return false;
		}
		list[i] = paths[i];
	}
	emu_set_cores(id, list, n, cache);
	return true;
}

void emu_set_bios_dir(const char* dir) {
	snprintf(biosDir, sizeof(biosDir), "%s", dir ? dir : "");
	if (biosDir[0]) mkdir(biosDir, 0755);
}

const char* emu_bios_dir(void) {
	return biosDir;
}

bool emu_bios_present(const System* sys, char* path, size_t n) {
	char p[1200];
	if (!sys || !sys->bios) return true;
	snprintf(p, sizeof p, "%s/%s", biosDir, sys->bios);
	if (path) snprintf(path, n, "%s", p);
	struct stat st;
	return biosDir[0] && !stat(p, &st) && S_ISREG(st.st_mode) && st.st_size > 0;
}

/* ------------------------------------------------------------ files and ROMs */

static uint8_t* read_file(const char* path, size_t* n) {
	struct stat st;
	*n = 0;
	if (stat(path, &st) || st.st_size <= 0 || st.st_size > 64 * 1024 * 1024) return NULL;
	FILE* f = fopen(path, "rb");
	uint8_t* p = f ? malloc((size_t) st.st_size) : NULL;
	if (p && fread(p, 1, (size_t) st.st_size, f) == (size_t) st.st_size) *n = (size_t) st.st_size;
	else {
		free(p);
		p = NULL;
	}
	if (f) fclose(f);
	return p;
}

/* written beside, then put in its place: a file is never half written */
static bool write_whole(const char* path, const void* data, size_t n) {
	char tmp[1100];
	snprintf(tmp, sizeof(tmp), "%s.tmp", path);
	FILE* f = fopen(tmp, "wb");
	bool ok = f && fwrite(data, 1, n, f) == n;
	if (f && fclose(f)) ok = false;
	if (ok && rename(tmp, path) == 0) return true;
	remove(tmp);
	return false;
}

static bool has_ext(const char* name, const char* const* exts) {
	const char* dot = strrchr(name, '.');
	if (!dot) return false;
	for (int i = 0; exts[i]; ++i) {
		if (!strcasecmp(dot + 1, exts[i])) return true;
	}
	return false;
}

bool emu_is_archive_name(const char* name) {
	static const char* const exts[] = { "zip", NULL };
	return has_ext(name, exts);
}

bool emu_is_rom_name(const char* name) {
	return system_is_game_name(name);
}

static uint16_t le16(const uint8_t* p) {
	return (uint16_t) (p[0] | p[1] << 8);
}
static uint32_t le32(const uint8_t* p) {
	return (uint32_t) p[0] | (uint32_t) p[1] << 8 | (uint32_t) p[2] << 16 | (uint32_t) p[3] << 24;
}
static void put_le32(uint8_t* p, uint32_t v) {
	for (int i = 0; i < 4; ++i) p[i] = (uint8_t) (v >> (8 * i));
}

/* The first SNES ROM inside a .zip (stored or deflated), malloc'd. */
static uint8_t* zip_first_rom(const uint8_t* z, size_t zn, size_t* outN) {
	*outN = 0;
	if (zn < 22) return NULL;
	size_t eocd = zn - 22;
	while (eocd > 0 && le32(z + eocd) != 0x06054b50) --eocd; /* (a comment may follow it) */
	if (le32(z + eocd) != 0x06054b50) return NULL;
	unsigned entries = le16(z + eocd + 10);
	size_t at = le32(z + eocd + 16);
	for (unsigned i = 0; i < entries && at + 46 <= zn && le32(z + at) == 0x02014b50; ++i) {
		unsigned method = le16(z + at + 10);
		size_t csize = le32(z + at + 20), usize = le32(z + at + 24);
		unsigned nameN = le16(z + at + 28), extraN = le16(z + at + 30), commentN = le16(z + at + 32);
		size_t local = le32(z + at + 42);
		char name[260];
		snprintf(name, sizeof(name), "%.*s", (int) (nameN < 259 ? nameN : 259), (const char*) z + at + 46);
		at += 46 + nameN + extraN + commentN;
		if (!has_ext(name, system_get(SYS_SNES)->exts) || usize == 0 || usize > 32u * 1024 * 1024) continue;
		if (local + 30 > zn || le32(z + local) != 0x04034b50) return NULL;
		size_t data = local + 30 + le16(z + local + 26) + le16(z + local + 28);
		if (data + csize > zn) return NULL;
		uint8_t* out = malloc(usize);
		if (!out) return NULL;
		if (method == 0 && csize == usize) {
			memcpy(out, z + data, usize);
		} else if (method == 8) {
			z_stream s = { 0 };
			s.next_in = (Bytef*) (z + data), s.avail_in = (uInt) csize;
			s.next_out = out, s.avail_out = (uInt) usize;
			bool ok = inflateInit2(&s, -MAX_WBITS) == Z_OK && inflate(&s, Z_FINISH) == Z_STREAM_END && s.total_out == usize;
			inflateEnd(&s);
			if (!ok) {
				free(out);
				return NULL;
			}
		} else {
			free(out);
			fprintf(stderr, "emu: %s in the zip is compressed in a way RetroDS can't read (method %u)\n", name, method);
			return NULL;
		}
		*outN = usize;
		return out;
	}
	return NULL;
}

uint8_t* emu_rom_read_all(const char* path, size_t* size) {
	size_t n = 0;
	uint8_t* b = read_file(path, &n);
	if (b && emu_is_archive_name(path)) {
		size_t rn = 0;
		uint8_t* rom = zip_first_rom(b, n, &rn);
		free(b);
		b = rom, n = rn;
	}
	if (b && n % 1024 == 512 && n > 512) { /* a copier header */
		memmove(b, b + 512, n - 512);
		n -= 512;
	}
	*size = b ? n : 0;
	return b;
}

bool emu_rom_code(const char* path, char code[GAME_CODE_N]) {
	static const char* const chd[] = { "chd", NULL };
	if (has_ext(path, chd)) { /* (its code and its system in one opening, #192) */
		bool dreamcast;
		bool ok = disc_code_system(path, code, GAME_CODE_N, &dreamcast);
		system_chd_known(path, dreamcast);
		return ok;
	}
	const System* sys = system_for_path(path);
	if (sys && sys->fullPath) return disc_code(path, code, GAME_CODE_N);
	size_t n = 0;
	uint8_t* b = emu_rom_read_all(path, &n);
	if (!b) return false;
	snprintf(code, GAME_CODE_N, "%08X", emu_crc32(0, b, n));
	free(b);
	return true;
}

/* The internal header: LoROM at $7FC0, HiROM at $FFC0 (ExHiROM at $40FFC0),
 * the one whose checksum and complement add up, else whose title prints. */
bool emu_rom_title(const char* path, char* out, size_t n) {
	const System* sys = system_for_path(path);
	if (!sys || sys->id != SYS_SNES) return false; /* (a disc's title: its file's name) */
	size_t rn = 0;
	uint8_t* b = emu_rom_read_all(path, &rn);
	if (!b) return false;
	static const size_t bases[] = { 0x7FC0, 0xFFC0, 0x40FFC0 };
	const uint8_t* h = NULL;
	for (int pass = 0; pass < 2 && !h; ++pass) {
		for (size_t i = 0; i < 3 && !h; ++i) {
			if (bases[i] + 32 > rn) continue;
			const uint8_t* c = b + bases[i];
			bool sum = (uint16_t) (le16(c + 28) + le16(c + 30)) == 0xFFFF;
			bool printable = true;
			for (int k = 0; k < 21; ++k) printable = printable && c[k] >= 0x20 && c[k] < 0x7F;
			if (pass == 0 ? sum && printable : printable) h = c;
		}
	}
	bool ok = false;
	if (h) {
		int len = 21;
		while (len > 0 && h[len - 1] == ' ') --len;
		snprintf(out, n, "%.*s", len, (const char*) h);
		ok = len > 0;
	}
	free(b);
	return ok;
}

/* ---- patches (GEN-9): planned per ROM, or the patch file beside it */
#define PLAN_MAX 8
static pthread_mutex_t patchedLock = PTHREAD_MUTEX_INITIALIZER;
static struct {
	char rom[1024];
	char files[PLAN_MAX][1024];
	int n;
} plan;
/* The last patched ROM, so it's patched once: keyed by the ROM's and every
 * patch's paths, sizes and times. */
static struct {
	char key[PLAN_MAX * 1100 + 1100];
	int result;
	char names[256];
	char skipped[256]; /* (PATCH_PARTIAL) the ones left out */
	uint32_t fileCrc;
	uint8_t* data; /* the patched ROM (NULL unless something was applied) */
	size_t size;
} patched;

void emu_patch_plan(const char* rom, char files[][1024], int n) {
	pthread_mutex_lock(&patchedLock);
	snprintf(plan.rom, sizeof(plan.rom), "%s", rom ? rom : "");
	plan.n = 0;
	for (int i = 0; i < n && i < PLAN_MAX; ++i) snprintf(plan.files[plan.n++], sizeof(plan.files[0]), "%s", files[i]);
	pthread_mutex_unlock(&patchedLock);
}

/* The patched ROM for romPath with these patches, or NULL: *result says
 * why (PATCH_NONE: no patch). Several patches apply in order; one that
 * can't be applied is left out (the result says so) and the rest go on.
 * Returns a copy the caller frees. */
static uint8_t* patched_with(const char* romPath, char files[][1024], int n, size_t* size, int* result, char* patchName,
                             uint32_t* fileCrc, char* skipped) {
	*result = PATCH_NONE;
	if (n > PLAN_MAX) n = PLAN_MAX;
	if (!n) return NULL;
	char key[sizeof(patched.key)];
	struct stat st;
	int k = snprintf(key, sizeof(key), "%s|%lld|%lld", romPath, stat(romPath, &st) ? -1LL : (long long) st.st_size,
	                 stat(romPath, &st) ? -1LL : (long long) st.st_mtime);
	for (int i = 0; i < n && k < (int) sizeof(key); ++i) {
		bool ok = stat(files[i], &st) == 0;
		k += snprintf(key + k, sizeof(key) - (size_t) k, "|%s|%lld|%lld", files[i], ok ? (long long) st.st_size : -1LL,
		              ok ? (long long) st.st_mtime : -1LL);
	}
	pthread_mutex_lock(&patchedLock);
	if (strcmp(patched.key, key)) {
		free(patched.data);
		memset(&patched, 0, sizeof(patched));
		snprintf(patched.key, sizeof(patched.key), "%s", key);
		patched.result = PATCH_UNREADABLE;
		size_t romN = 0;
		uint8_t* rom = emu_rom_read_all(romPath, &romN);
		int applied = 0, failed = PATCH_NONE;
		if (rom) {
			patched.fileCrc = emu_crc32(0, rom, romN);
			for (int i = 0; i < n; ++i) {
				size_t pn = 0;
				uint8_t* p = read_file(files[i], &pn);
				uint8_t* out = NULL;
				size_t outN = 0;
				int r = p ? patch_apply(p, pn, rom, romN, &out, &outN) : PATCH_UNREADABLE;
				free(p);
				fprintf(stderr, "patch %s: %s\n", patch_name(files[i]),
				        r == PATCH_APPLIED     ? "applied"
				        : r == PATCH_WRONG_ROM ? "made for another ROM, not applied"
				                               : "can't be read, not applied");
				if (r == PATCH_APPLIED) {
					free(rom);
					rom = out;
					romN = outN;
					size_t l = strlen(patched.names);
					snprintf(patched.names + l, sizeof(patched.names) - l, "%s%s", l ? " + " : "", patch_name(files[i]));
					++applied;
				} else {
					if (failed == PATCH_NONE) failed = r;
					size_t l = strlen(patched.skipped);
					snprintf(patched.skipped + l, sizeof(patched.skipped) - l, "%s%s", l ? " + " : "", patch_name(files[i]));
				}
			}
			/* (none applied: why the first wasn't, under its name) */
			patched.result = failed == PATCH_NONE ? PATCH_APPLIED : applied ? PATCH_PARTIAL : failed;
			if (!applied) snprintf(patched.names, sizeof(patched.names), "%s", patched.skipped);
			if (applied) {
				patched.data = rom;
				patched.size = romN;
				rom = NULL;
			}
		}
		free(rom);
	}
	*result = patched.result;
	if (fileCrc) *fileCrc = patched.fileCrc;
	if (patchName) snprintf(patchName, 256, "%s", patched.names);
	if (skipped) snprintf(skipped, 256, "%s", patched.skipped);
	uint8_t* copy = NULL;
	if (patched.data && (copy = malloc(patched.size))) {
		memcpy(copy, patched.data, patched.size);
		*size = patched.size;
	}
	pthread_mutex_unlock(&patchedLock);
	return copy;
}

/* (with the planned patches, else the one beside the ROM) */
static uint8_t* patched_rom(const char* romPath, size_t* size, int* result, char* patchName, uint32_t* fileCrc, char* skipped) {
	char files[PLAN_MAX][1024];
	int n = 0;
	bool planned = false;
	pthread_mutex_lock(&patchedLock);
	if (plan.rom[0] && !strcmp(plan.rom, romPath)) {
		planned = true;
		for (int i = 0; i < plan.n; ++i) memcpy(files[n++], plan.files[i], sizeof(files[0]));
	}
	pthread_mutex_unlock(&patchedLock);
	if (!planned && patch_find(romPath, files[0], sizeof(files[0]))) n = 1; /* (beside the ROM) */
	return patched_with(romPath, files, n, size, result, patchName, fileCrc, skipped);
}

uint8_t* emu_rom_read_patched(const char* path, char files[][1024], int n, size_t* size, int* patch, char* patchName) {
	int r;
	uint8_t* p = patched_with(path, files, n, size, &r, patchName, NULL, NULL);
	if (patch) *patch = r;
	return p ? p : emu_rom_read_all(path, size);
}

uint8_t* emu_rom_read_played(const char* path, size_t* size, int* patch, char* patchName, uint32_t* fileCrc) {
	int r;
	uint8_t* p = patched_rom(path, size, &r, patchName, fileCrc, NULL);
	if (patch) *patch = r;
	if (p) return p;
	uint8_t* rom = emu_rom_read_all(path, size);
	if (rom && fileCrc) *fileCrc = emu_crc32(0, rom, *size);
	return rom;
}

/* ------------------------------------------------------------ callbacks */

static void log_cb(enum retro_log_level level, const char* fmt, ...) {
	if (level < RETRO_LOG_WARN && !debugLog()) return;
	Emu* e = cur;
	fprintf(stderr, "[%s] ", e && e->core ? e->core->name : "core");
	va_list ap;
	va_start(ap, fmt);
	vfprintf(stderr, fmt, ap);
	va_end(ap);
}

/* The core options RetroDS sets; the rest keep the core's defaults. */
static const struct {
	const char* key;
	const char* value;
} coreOptions[] = {
	/* SwanStation: the software renderer (RetroDS gives no GPU context),
	 * memory card 1 as the frontend's save RAM (written beside the disc as
	 * the game's .srm), no card 2, the digital pad's D-pad only (analog
	 * off: owner, Nov 25, 2026) */
	{ "swanstation_GPU_Renderer", "Software" },
	{ "swanstation_MemoryCards_Card1Type", "Libretro" },
	{ "swanstation_MemoryCards_Card2Type", "None" },
	{ "swanstation_Console_Region", "Auto" },
	{ "swanstation_BIOS_PatchFastBoot", "false" },
	{ "swanstation_Display_ShowOSDMessages", "false" },
	/* Flycast: its built-in BIOS when the player has none (it uses a real
	 * one in the system folder when there is one), the picture at the
	 * console's own size (it's read back each frame: emu_gl.h), a VMU in
	 * the first pad's first slot and a rumble pack in its second, one VMU
	 * file a game (named by the disc's product number), the VMU's beeps,
	 * and nothing of its own drawn over the picture (RetroDS shows the VMU
	 * on the second screen) */
	{ "reicast_hle_bios", "disabled" },
	{ "reicast_internal_resolution", "640x480" },
	{ "reicast_alpha_sorting", "per-triangle (normal)" },
	{ "reicast_device_port1_slot1", "VMU" },
	{ "reicast_device_port1_slot2", "Purupuru" },
	{ "reicast_per_content_vmus", "VMU A1" },
	{ "reicast_vmu_sound", "enabled" },
	{ "reicast_vmu1_screen_display", "disabled" },
	{ "reicast_threaded_rendering", "enabled" },
	/* one call of the core is one of the console's frames (a vblank), drawn
	 * or not: RetroDS calls it 60 times a second. Without this a call lasts
	 * until the game draws, and a game drawing 30 frames a second ran at
	 * twice its speed (Code: Veronica in play, on the owner's Duo, Dec 19,
	 * 2026; its title and menus draw 60 and looked right) */
	{ "reicast_vblank_pacing", "enabled" },
};

/* (the player's own, over those: emu_option_set) */
static struct {
	char key[48], value[48];
} playerOptions[8];

void emu_option_set(const char* key, const char* value) {
	int free = -1;
	for (int i = 0; i < 8; ++i) {
		if (!strcmp(playerOptions[i].key, key)) {
			if (value) snprintf(playerOptions[i].value, sizeof(playerOptions[i].value), "%s", value);
			else playerOptions[i].key[0] = 0;
			return;
		}
		if (free < 0 && !playerOptions[i].key[0]) free = i;
	}
	if (value && free >= 0) {
		snprintf(playerOptions[free].key, sizeof(playerOptions[free].key), "%s", key);
		snprintf(playerOptions[free].value, sizeof(playerOptions[free].value), "%s", value);
	}
}

void emu_options_changed(Emu* e) {
	if (e && e->core) e->core->optionsNew = true;
}

static const char* core_option(const char* key) {
	if (!key) return NULL;
	for (int i = 0; i < 8; ++i) {
		if (playerOptions[i].key[0] && !strcmp(playerOptions[i].key, key)) return playerOptions[i].value;
	}
	/* The tests' exact mode (RETRODS_SYNC=1, and the harness's
	 * RETRODS_ENTROPY=none): bsnes fills the console's memory at power-on
	 * from the system's random numbers, as a real console's is undefined,
	 * so a boot from power-on differed from run to run (Super Metroid's
	 * title, one run in six). None: the same memory every time. */
	if (!strcmp(key, "bsnes_entropy")) {
		static int fixed = -1;
		if (fixed < 0) fixed = (getenv("RETRODS_SYNC") && atoi(getenv("RETRODS_SYNC"))) || getenv("RETRODS_ENTROPY") != NULL;
		if (fixed) return "None";
	}
	for (size_t i = 0; i < sizeof(coreOptions) / sizeof(coreOptions[0]); ++i) {
		if (!strcmp(coreOptions[i].key, key)) return coreOptions[i].value;
	}
	return NULL;
}

/* (hardware rendering: the core asks where to draw and for GL's functions) */
static uintptr_t hw_framebuffer(void) {
	return cur && cur->core ? emu_gl_framebuffer(cur->core->gl) : 0;
}
static retro_proc_address_t hw_proc(const char* sym) {
	return (retro_proc_address_t) emu_gl_proc(sym);
}

static bool env_cb(unsigned cmd, void* data) {
	Emu* e = cur;
	if (!e || !e->core) return false;
	switch (cmd) {
	case RETRO_ENVIRONMENT_GET_DISK_CONTROL_INTERFACE_VERSION:
		/* (the Dreamcast's core only: a PlayStation set needs more, #259) */
		if (e->core->sys->id != SYS_DC) return false;
		*(unsigned*) data = 1;
		return true;
	case RETRO_ENVIRONMENT_SET_DISK_CONTROL_EXT_INTERFACE:
		if (e->core->sys->id != SYS_DC || !data) return false;
		e->core->disk = *(const struct retro_disk_control_ext_callback*) data;
		e->core->hasDisk = true;
		return true;
	case RETRO_ENVIRONMENT_GET_CAN_DUPE:
		if (data) *(bool*) data = true;
		return true;
	case RETRO_ENVIRONMENT_SET_PIXEL_FORMAT: {
		unsigned fmt = *(const enum retro_pixel_format*) data;
		if (fmt != RETRO_PIXEL_FORMAT_0RGB1555 && fmt != RETRO_PIXEL_FORMAT_RGB565 && fmt != RETRO_PIXEL_FORMAT_XRGB8888) return false;
		e->core->pixelFormat = fmt;
		return true;
	}
	case RETRO_ENVIRONMENT_GET_SYSTEM_DIRECTORY:
		/* (the player's BIOS files, for a core that needs one) */
		*(const char**) data = e->core->sys->bios && biosDir[0] ? biosDir : e->core->dataDir;
		return true;
	case RETRO_ENVIRONMENT_GET_SAVE_DIRECTORY:
		/* (its own folder: the core's own save files never meet the player's;
		 * but a Dreamcast game's VMU file is the player's save, and the core
		 * writes it itself: where RetroDS keeps the game's save) */
		*(const char**) data = e->core->saveDir[0] ? e->core->saveDir : e->core->dataDir;
		return true;
	case RETRO_ENVIRONMENT_GET_VARIABLE: {
		struct retro_variable* v = data;
		v->value = core_option(v->key);
		return v->value != NULL; /* (else the core's default) */
	}
	case RETRO_ENVIRONMENT_GET_VARIABLE_UPDATE:
		/* (once, after the game loads: Flycast plugs the VMU in only when
		 * it reads its options a second time) */
		*(bool*) data = e->core->optionsNew;
		e->core->optionsNew = false;
		return true;
	case RETRO_ENVIRONMENT_GET_PREFERRED_HW_RENDER:
		if (!e->core->gpu) return false;
#ifdef __ANDROID__
		*(unsigned*) data = RETRO_HW_CONTEXT_OPENGLES3;
#else
		*(unsigned*) data = RETRO_HW_CONTEXT_OPENGL_CORE;
#endif
		return true;
	case RETRO_ENVIRONMENT_SET_HW_RENDER: {
		struct retro_hw_render_callback* cb = data;
		if (!e->core->gpu) return false; /* (a core RetroDS runs with its software renderer) */
		/* (Flycast built for OpenGL ES asks for "ES 2" by name, libretro-common's
		 * default, and draws with ES 3: an ES 3 context does for all three) */
		if (cb->context_type != RETRO_HW_CONTEXT_OPENGL && cb->context_type != RETRO_HW_CONTEXT_OPENGL_CORE &&
		    cb->context_type != RETRO_HW_CONTEXT_OPENGLES2 && cb->context_type != RETRO_HW_CONTEXT_OPENGLES3 &&
		    cb->context_type != RETRO_HW_CONTEXT_OPENGLES_VERSION) {
			fprintf(stderr, "emu: the %s core asked for a GPU context RetroDS doesn't make (type %d)\n", e->core->sys->name, (int) cb->context_type);
			return false;
		}
		cb->get_current_framebuffer = hw_framebuffer;
		cb->get_proc_address = hw_proc;
		e->core->hw = *cb;
		e->core->hwAsked = true;
		return true;
	}
	case RETRO_ENVIRONMENT_GET_CORE_OPTIONS_VERSION:
		*(unsigned*) data = 0;
		return true;
	case RETRO_ENVIRONMENT_GET_LOG_INTERFACE:
		((struct retro_log_callback*) data)->log = log_cb;
		return true;
	case RETRO_ENVIRONMENT_GET_INPUT_BITMASKS:
		return true;
	case RETRO_ENVIRONMENT_GET_AUDIO_VIDEO_ENABLE:
		/* bit 0 video, bit 1 audio, bit 3 audio may be skipped outright (a
		 * copy whose state is thrown away: no audio wanted); bit 2 (fast
		 * states) with no audio: a frame run ahead, its state loaded back
		 * after (RetroDS's bsnes patch then sends no sound to bsnes's
		 * resampler, which a state doesn't hold, and draws nothing when
		 * no picture is wanted either; SwanStation goes by bits 0 and 1) */
		*(int*) data = (e->blind ? 0 : 1) | (e->mute ? 4 : e->audio ? 2 : 8);
		return true;
	case RETRO_ENVIRONMENT_GET_SAVESTATE_CONTEXT:
		*(int*) data = e->stateContext;
		return true;
	case RETRO_ENVIRONMENT_GET_FASTFORWARDING:
		*(bool*) data = false;
		return true;
	case RETRO_ENVIRONMENT_GET_LANGUAGE:
		*(unsigned*) data = RETRO_LANGUAGE_ENGLISH;
		return true;
	case RETRO_ENVIRONMENT_SET_SYSTEM_AV_INFO: {
		const struct retro_system_av_info* av = data;
		e->fps = av->timing.fps;
		e->sampleRate = av->timing.sample_rate;
		if (av->geometry.aspect_ratio > 0) e->aspect = av->geometry.aspect_ratio;
		return true;
	}
	case RETRO_ENVIRONMENT_SET_GEOMETRY: {
		/* (Flycast's widescreen: the same pixels, shown wider) */
		const struct retro_game_geometry* g = data;
		if (g->aspect_ratio > 0) e->aspect = g->aspect_ratio;
		return true;
	}
	case RETRO_ENVIRONMENT_SET_MESSAGE:
		if (debugLog()) fprintf(stderr, "[%s] message: %s\n", e->core->name, ((const struct retro_message*) data)->msg);
		return true;
	/* accepted and not needed */
	case RETRO_ENVIRONMENT_SET_VARIABLES:
	case RETRO_ENVIRONMENT_SET_INPUT_DESCRIPTORS:
	case RETRO_ENVIRONMENT_SET_CONTROLLER_INFO:
	case RETRO_ENVIRONMENT_SET_SUBSYSTEM_INFO:
	case RETRO_ENVIRONMENT_SET_MEMORY_MAPS:
	case RETRO_ENVIRONMENT_SET_PERFORMANCE_LEVEL:
	case RETRO_ENVIRONMENT_SET_SUPPORT_ACHIEVEMENTS:
	case RETRO_ENVIRONMENT_SET_SERIALIZATION_QUIRKS:
	case RETRO_ENVIRONMENT_SET_CORE_OPTIONS_DISPLAY:
	case RETRO_ENVIRONMENT_SET_CONTENT_INFO_OVERRIDE:
		return true;
	default:
		return false;
	}
}

static void video_cb(const void* data, unsigned w, unsigned h, size_t pitch) {
	Emu* e = cur;
	if (!e || !data || e->blind) return; /* NULL: the same picture again */
	if (data == RETRO_HW_FRAME_BUFFER_VALID) {
		/* drawn with the GPU into the core's framebuffer: read back, so
		 * fb is the picture as for any other core. One wider than fb
		 * (Flycast's widescreen at 1440 lines: 2560) is shrunk to fit, its
		 * shape kept: 1920 x 1080 */
		int outW = (int) w, outH = (int) h;
		if (outW > EMU_MAX_W) outH = outH * EMU_MAX_W / outW, outW = EMU_MAX_W;
		if (outH > EMU_MAX_H) outW = outW * EMU_MAX_H / outH, outH = EMU_MAX_H;
		if (e->core->gl && emu_gl_read(e->core->gl, (int) w, (int) h, outW, outH, e->fb)) e->w = outW, e->h = outH;
		return;
	}
	if (w > EMU_MAX_W) w = EMU_MAX_W;
	if (h > EMU_MAX_H) h = EMU_MAX_H;
	/* (a frame run ahead: its picture beside the real frame's, never over it) */
	uint32_t* fb = e->toAhead ? e->aheadFb : e->fb;
	if (e->toAhead) e->aheadW = (int) w, e->aheadH = (int) h;
	else e->w = (int) w, e->h = (int) h;
	unsigned fmt = e->core->pixelFormat;
	for (unsigned y = 0; y < h; ++y) {
		const uint8_t* row = (const uint8_t*) data + y * pitch;
		uint32_t* out = fb + (size_t) y * w;
		for (unsigned x = 0; x < w; ++x) {
			unsigned r, g, b;
			if (fmt == RETRO_PIXEL_FORMAT_XRGB8888) {
				uint32_t c = ((const uint32_t*) row)[x];
				r = (c >> 16) & 0xFF, g = (c >> 8) & 0xFF, b = c & 0xFF;
			} else if (fmt == RETRO_PIXEL_FORMAT_RGB565) {
				uint16_t c = ((const uint16_t*) row)[x];
				r = (c >> 11) & 31, g = (c >> 5) & 63, b = c & 31;
				r = (r << 3) | (r >> 2), g = (g << 2) | (g >> 4), b = (b << 3) | (b >> 2);
			} else {
				uint16_t c = ((const uint16_t*) row)[x];
				r = (c >> 10) & 31, g = (c >> 5) & 31, b = c & 31;
				r = (r << 3) | (r >> 2), g = (g << 3) | (g >> 2), b = (b << 3) | (b >> 2);
			}
			out[x] = 0xFF000000u | b << 16 | g << 8 | r;
		}
	}
}

#define AUDIO_RING (1 << 15) /* stereo frames */

/* RETRODS_AUDIO_DUMP=FILE (development): the playing game's sound, as the
 * core makes it, also written to FILE as raw 16-bit stereo at the core's
 * rate (for videos made from the headless app's frames: docs/TESTING.md) */
static void audio_dump(const Emu* e, const int16_t* data, size_t frames) {
	static FILE* f;
	static bool tried;
	if (!tried) {
		tried = true;
		const char* path = getenv("RETRODS_AUDIO_DUMP");
		if (path && *path && (f = fopen(path, "wb")))
			fprintf(stderr, "audio dump: %s, 16-bit stereo at %.3f Hz\n", path, e->sampleRate);
	}
	if (f) fwrite(data, 4, frames, f), fflush(f);
}

static size_t audio_push(Emu* e, const int16_t* data, size_t frames) {
	if (!e || !e->audio || !e->ring) return frames;
	if (e->mute) return frames; /* (a frame run ahead: the real frame's sound only, whatever the core does) */
	audio_dump(e, data, frames);
	for (size_t i = 0; i < frames; ++i) {
		size_t next = (e->ringHead + 1) % AUDIO_RING;
		if (next == e->ringTail) break; /* full: the rest is dropped */
		e->ring[e->ringHead * 2] = data[i * 2];
		e->ring[e->ringHead * 2 + 1] = data[i * 2 + 1];
		e->ringHead = next;
	}
	return frames;
}

static void audio_sample_cb(int16_t left, int16_t right) {
	int16_t s[2] = { left, right };
	audio_push(cur, s, 1);
}

static size_t audio_batch_cb(const int16_t* data, size_t frames) {
	return audio_push(cur, data, frames);
}

static void input_poll_cb(void) {}

static int16_t input_state_cb(unsigned port, unsigned device, unsigned index, unsigned id) {
	Emu* e = cur;
	if (!e || port != 0) return 0;
	uint32_t keys = e->keys & K_ALL;
	if (e->sys && e->sys->id == SYS_DC) {
		/* the Dreamcast pad has one pair of triggers: either pair here */
		if (keys & K_L) keys |= K_L2;
		if (keys & K_R) keys |= K_R2;
	}
	if ((device & RETRO_DEVICE_MASK) == RETRO_DEVICE_ANALOG) {
		if (index == RETRO_DEVICE_INDEX_ANALOG_LEFT) return id == RETRO_DEVICE_ID_ANALOG_X ? e->stickX : id == RETRO_DEVICE_ID_ANALOG_Y ? e->stickY : 0;
		/* (a trigger, pressed all the way or not at all) */
		if (index == RETRO_DEVICE_INDEX_ANALOG_BUTTON && id < 16) return (keys >> id) & 1 ? 0x7FFF : 0;
		return 0;
	}
	if ((device & RETRO_DEVICE_MASK) != RETRO_DEVICE_JOYPAD) return 0;
	if (id == RETRO_DEVICE_ID_JOYPAD_MASK) return (int16_t) keys;
	return id < 16 ? (keys >> id) & 1 : 0;
}

/* ------------------------------------------------------------ battery saves
 * The cartridge's RAM, loaded from savePath as the game opens and written
 * back (on a thread of its own) whenever it has changed, checked every
 * half second, and as the game closes. */

typedef struct EmuSave {
	char path[1024];
	uint8_t* last; /* as last written */
	size_t size;
	unsigned since;
} EmuSave;

static pthread_mutex_t saveLock = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t saveCond = PTHREAD_COND_INITIALIZER;
static pthread_cond_t saveDone = PTHREAD_COND_INITIALIZER; /* the worker has nothing left to write */
static bool saveStarted;
static bool saveWriting; /* the worker is writing a file now (outside the lock) */
static struct {
	char path[1024];
	uint8_t* data;
	size_t size;
} saveJob; /* the next file to write (a newer one replaces an older for the same path) */

static void* save_worker(void* arg) {
	for (;;) {
		pthread_mutex_lock(&saveLock);
		while (!saveJob.data) pthread_cond_wait(&saveCond, &saveLock);
		char path[1024];
		snprintf(path, sizeof(path), "%s", saveJob.path);
		uint8_t* data = saveJob.data;
		size_t size = saveJob.size;
		saveJob.data = NULL;
		saveWriting = true;
		pthread_mutex_unlock(&saveLock);
		if (!write_whole(path, data, size)) fprintf(stderr, "emu: can't write the save %s: %s\n", path, strerror(errno));
		free(data);
		pthread_mutex_lock(&saveLock);
		saveWriting = false;
		if (!saveJob.data) pthread_cond_broadcast(&saveDone);
		pthread_mutex_unlock(&saveLock);
	}
	return NULL;
}

static void save_queue(const char* path, const uint8_t* data, size_t size) {
	uint8_t* copy = malloc(size);
	if (!copy) return;
	memcpy(copy, data, size);
	pthread_mutex_lock(&saveLock);
	if (!saveStarted) {
		pthread_t t;
		saveStarted = pthread_create(&t, NULL, save_worker, NULL) == 0;
		if (saveStarted) pthread_detach(t);
	}
	if (!saveStarted) {
		/* (no worker: written here, now) */
		if (!write_whole(path, copy, size)) fprintf(stderr, "emu: can't write the save %s\n", path);
		free(copy);
		pthread_mutex_unlock(&saveLock);
		return;
	}
	if (saveJob.data && strcmp(saveJob.path, path)) {
		/* (another game's still waiting: written here, now) */
		write_whole(saveJob.path, saveJob.data, saveJob.size);
		free(saveJob.data);
	} else {
		free(saveJob.data);
	}
	snprintf(saveJob.path, sizeof(saveJob.path), "%s", path);
	saveJob.data = copy, saveJob.size = size;
	pthread_cond_signal(&saveCond);
	pthread_mutex_unlock(&saveLock);
}

/* Wait until every save handed to the worker is written (issue #10: a
 * close that wrote its own copy alongside the worker could have an older
 * copy, still being written, renamed over it). */
static void save_flush(void) {
	pthread_mutex_lock(&saveLock);
	while (saveStarted && (saveJob.data || saveWriting)) pthread_cond_wait(&saveDone, &saveLock);
	pthread_mutex_unlock(&saveLock);
}

static void save_open(Emu* e, const char* savePath) {
	size_t size = 0;
	uint8_t* sram = emu_memory(e, EMU_MEM_SRAM, &size);
	if (!savePath || !sram || !size) return;
	EmuSave* s = calloc(1, sizeof(*s));
	if (!s || !(s->last = malloc(size))) {
		free(s);
		return;
	}
	snprintf(s->path, sizeof(s->path), "%s", savePath);
	s->size = size;
	/* (an SNES cartridge's RAM from the player's file alone: bsnes keeps
	 * its own copy of the last one in its folder and loads it, so with no
	 * file (a new player, a save deleted to start over) the game found the
	 * old progress. Without a file, a new cartridge's: bsnes fills it with
	 * $FF. A PlayStation memory card has a format of its own: left as the
	 * core has it) */
	if (e->core->sys->id == SYS_SNES) memset(sram, 0xFF, size);
	size_t n = 0;
	uint8_t* b = read_file(savePath, &n);
	if (b) {
		memcpy(sram, b, n < size ? n : size);
		if (debugLog()) fprintf(stderr, "emu: save %s, %zu bytes (the game's %zu)\n", savePath, n, size);
	}
	free(b);
	memcpy(s->last, sram, size);
	e->save = s;
}

static void save_check(Emu* e, bool now) {
	EmuSave* s = e->save;
	if (!s || (!now && ++s->since < 30)) return;
	s->since = 0;
	size_t size = 0;
	uint8_t* sram = emu_memory(e, EMU_MEM_SRAM, &size);
	if (sram && size == s->size && memcmp(sram, s->last, size)) {
		memcpy(s->last, sram, size);
		/* (now, as the game closes, too: through the worker, the newest
		 * replacing anything older still waiting for the same file) */
		save_queue(s->path, sram, size);
	}
	if (now) save_flush(); /* (closing: the newest is on disk before going on) */
}

/* ------------------------------------------------------------ opening and closing */

#define LOAD_SYM(c, name)                                                     \
	do {                                                                      \
		*(void**) &(c)->name = dlsym((c)->handle, "retro_" #name);            \
		if (!(c)->name) {                                                     \
			fprintf(stderr, "emu: the core has no retro_" #name "\n");        \
			goto fail;                                                        \
		}                                                                     \
	} while (0)

/* The ROM as played, in the cache folder (by its CRC32), for cores that
 * load from a path; a .ips beside the original isn't seen there twice. */
static bool cached_rom(const uint8_t* rom, size_t n, uint32_t crc, char* out, size_t outN) {
	if (!cacheDir[0]) return false;
	snprintf(out, outN, "%s/rom-%08X.sfc", cacheDir, crc);
	struct stat st;
	if (!stat(out, &st) && (size_t) st.st_size == n) return true;
	return write_whole(out, rom, n);
}

/* (on the core's thread, for a GPU core) the core started and the game
 * loaded; a GPU core's context made, sized by what the core says it draws */
struct LoadJob {
	const char* played;
	size_t romN;
	bool loaded;
};
static void core_load(Emu* e, void* arg) {
	struct LoadJob* job = arg;
	EmuCore* c = e->core;
	const System* sys = c->sys;
	struct retro_system_info info = { 0 };
	c->get_system_info(&info);
	snprintf(c->name, sizeof(c->name), "%s", info.library_name ? info.library_name : "core");
	c->set_environment(env_cb);
	c->init();
	c->set_video_refresh(video_cb);
	c->set_audio_sample(audio_sample_cb);
	c->set_audio_sample_batch(audio_batch_cb);
	c->set_input_poll(input_poll_cb);
	c->set_input_state(input_state_cb);
	struct retro_game_info game = { .path = job->played, .data = c->rom, .size = job->romN };
	bool loaded = c->load_game(&game);
	struct retro_system_av_info av = { 0 };
	if (loaded) c->get_system_av_info(&av);
	if (loaded && c->gpu) {
		/* the context the core asked for while loading, and its framebuffer */
		int fw = (int) av.geometry.max_width, fh = (int) av.geometry.max_height;
		if (fw < EMU_MAX_W) fw = EMU_MAX_W;
		if (fh < EMU_MAX_H) fh = EMU_MAX_H;
		EmuGlApi api = c->hw.context_type == RETRO_HW_CONTEXT_OPENGL_CORE ? EMU_GL_CORE
			: c->hw.context_type == RETRO_HW_CONTEXT_OPENGL ? EMU_GL_COMPAT : EMU_GL_ES;
		int major = api == EMU_GL_ES ? 3 : (int) c->hw.version_major;
		if (c->hwAsked) c->gl = emu_gl_open(api, major, (int) c->hw.version_minor, fw, fh);
		if (c->gl) {
			if (debugLog()) fprintf(stderr, "emu: the %s core draws with %s\n", sys->name, emu_gl_renderer(c->gl));
			if (c->hw.context_reset) c->hw.context_reset();
		} else {
			fprintf(stderr, "emu: no GPU context for the %s core%s\n", sys->name, c->hwAsked ? "" : " (it never asked for one)");
			c->unload_game();
			loaded = false;
		}
	}
	if (loaded) {
		e->fps = av.timing.fps;
		e->sampleRate = av.timing.sample_rate;
		if (av.geometry.aspect_ratio > 0) e->aspect = av.geometry.aspect_ratio;
		e->w = (int) av.geometry.base_width;
		e->h = (int) av.geometry.base_height;
		if (sys->id == SYS_SNES && e->w > 256) e->w = 256, e->h = 224; /* (bsnes's base is its largest: 512 x 448) */
		if (e->w > EMU_MAX_W) e->w = EMU_MAX_W;
		if (e->h > EMU_MAX_H) e->h = EMU_MAX_H;
		c->set_controller_port_device(0, RETRO_DEVICE_JOYPAD);
		c->optionsNew = c->gpu;
		e->stateSize = c->serialize_size();
	} else {
		c->deinit();
	}
	job->loaded = loaded;
}

static void core_unload(Emu* e, void* arg) {
	EmuCore* c = e->core;
	c->unload_game();
	if (c->gl && c->hw.context_destroy) c->hw.context_destroy();
	c->deinit();
	emu_gl_close(c->gl);
	c->gl = NULL;
}

bool emu_open(Emu* e, const char* romPath, const char* savePath, bool audio) {
	memset(e, 0, sizeof(*e));
	e->audio = audio;
	const System* sys = system_for_path(romPath);
	if (!sys) {
		fprintf(stderr, "emu: %s isn't a game RetroDS plays\n", romPath);
		return false;
	}
	e->sys = sys;
	if (!emu_bios_present(sys, NULL, 0)) {
		fprintf(stderr, "emu: %s games need the BIOS %s in %s\n", sys->name, sys->bios, biosDir[0] ? biosDir : "(no BIOS folder)");
		return false;
	}

	pthread_mutex_lock(&coresLock);
	int slot = -1;
	for (int i = 0; i < nCorePaths[sys->id] && slot < 0; ++i) {
		if (!coreBusy[sys->id][i]) slot = i, coreBusy[sys->id][i] = true;
	}
	char corePath[1024];
	snprintf(corePath, sizeof(corePath), "%s", slot >= 0 ? corePaths[sys->id][slot] : "");
	pthread_mutex_unlock(&coresLock);
	if (slot < 0) {
		fprintf(stderr, "emu: no free %s core copy (%d in use)\n", sys->name, nCorePaths[sys->id]);
		return false;
	}

	EmuCore* c = calloc(1, sizeof(*c));
	if (!c) goto fail_slot;
	c->sys = sys;
	c->slot = slot;
	c->pixelFormat = RETRO_PIXEL_FORMAT_0RGB1555; /* libretro's default */
	char coreName[32];
	core_name(sys, slot, coreName, sizeof coreName);
	snprintf(c->dataDir, sizeof(c->dataDir), "%s/%s", cacheDir[0] ? cacheDir : "/tmp", coreName);
	mkdir(c->dataDir, 0755);
	c->handle = dlopen(corePath, RTLD_NOW | RTLD_LOCAL);
	if (!c->handle) {
		fprintf(stderr, "emu: can't load the core %s: %s\n", corePath, dlerror());
		free(c);
		goto fail_slot;
	}
	e->core = c;

	LOAD_SYM(c, set_environment);
	LOAD_SYM(c, set_video_refresh);
	LOAD_SYM(c, set_audio_sample);
	LOAD_SYM(c, set_audio_sample_batch);
	LOAD_SYM(c, set_input_poll);
	LOAD_SYM(c, set_input_state);
	LOAD_SYM(c, init);
	LOAD_SYM(c, deinit);
	LOAD_SYM(c, api_version);
	LOAD_SYM(c, get_system_info);
	LOAD_SYM(c, get_system_av_info);
	LOAD_SYM(c, set_controller_port_device);
	LOAD_SYM(c, reset);
	LOAD_SYM(c, run);
	LOAD_SYM(c, serialize_size);
	LOAD_SYM(c, serialize);
	LOAD_SYM(c, unserialize);
	LOAD_SYM(c, cheat_reset);
	LOAD_SYM(c, cheat_set);
	LOAD_SYM(c, load_game);
	LOAD_SYM(c, unload_game);
	LOAD_SYM(c, get_memory_data);
	LOAD_SYM(c, get_memory_size);
	*(void**) &c->hide = dlsym(c->handle, "retrods_hide"); /* (optional) */
	if (c->hide) c->hide(0, -1, -1);
	*(void**) &c->hide_sprites = dlsym(c->handle, "retrods_hide_sprites");
	if (c->hide_sprites) c->hide_sprites(NULL, 0);
	*(void**) &c->vmu_screen = dlsym(c->handle, "retrods_vmu_screen"); /* (optional: Flycast's) */
	if (c->api_version() != RETRO_API_VERSION) {
		fprintf(stderr, "emu: the core has libretro API %u, not %u\n", c->api_version(), RETRO_API_VERSION);
		goto fail;
	}

	/* the ROM as played; a disc as it is, from its path */
	size_t romN = 0;
	char played[1200];
	if (sys->fullPath) {
		if (!disc_code(romPath, e->gameCode, sizeof(e->gameCode))) {
			fprintf(stderr, "emu: can't read the disc %s\n", romPath);
			goto fail;
		}
		e->fileCrc = e->romCrc = emu_crc32(0, e->gameCode, strlen(e->gameCode));
		snprintf(played, sizeof(played), "%s", romPath);
		snprintf(c->disc, sizeof(c->disc), "%s", romPath);
	} else {
		char patchName[256] = "";
		c->rom = emu_rom_read_played(romPath, &romN, &e->patch, patchName, &e->fileCrc);
		if (!c->rom) {
			fprintf(stderr, "emu: can't read %s\n", romPath);
			goto fail;
		}
		c->romSize = romN;
		e->romCrc = emu_crc32(0, c->rom, romN);
		snprintf(e->gameCode, sizeof(e->gameCode), "%08X", e->fileCrc);
		snprintf(e->patchName, sizeof(e->patchName), "%s", patchName);
		if (e->patch == PATCH_PARTIAL) {
			pthread_mutex_lock(&patchedLock);
			snprintf(e->patchSkipped, sizeof(e->patchSkipped), "%s", patched.skipped);
			pthread_mutex_unlock(&patchedLock);
		}
		if (!cached_rom(c->rom, romN, e->romCrc, played, sizeof(played))) snprintf(played, sizeof(played), "%s", romPath);
	}

	e->fb = calloc((size_t) EMU_MAX_W * EMU_MAX_H, sizeof(*e->fb));
	if (audio) e->ring = calloc(AUDIO_RING * 2, sizeof(*e->ring));
	if (!e->fb || (audio && !e->ring)) goto fail;

	if (sys->gpu) {
		c->gpu = true;
		/* (the player's saves: the core writes a Dreamcast game's VMU file
		 * itself, into the folder its save would go in) */
		if (savePath) {
			snprintf(c->saveDir, sizeof(c->saveDir), "%s", savePath);
			char* slash = strrchr(c->saveDir, '/');
			if (slash) *slash = 0;
			else c->saveDir[0] = 0;
		}
		if (!core_thread_start(e)) {
			fprintf(stderr, "emu: no thread for the %s core\n", sys->name);
			goto fail;
		}
	}
	{
		struct LoadJob job = { .played = played, .romN = romN };
		on_core(e, core_load, &job);
		if (!job.loaded) {
			fprintf(stderr, "emu: the core couldn't load %s\n", romPath);
			core_thread_stop(c);
			goto fail;
		}
	}
	save_open(e, savePath);
	if (debugLog()) fprintf(stderr, "emu: %s on %s core copy %c (%s), game %s, state %zu bytes\n", romPath, sys->key, 'a' + slot, c->name, e->gameCode, e->stateSize);
	return true;

fail:
	if (c->handle) dlclose(c->handle);
	free(c->rom);
	free(c);
	free(e->fb);
	free(e->ring);
	e->core = NULL, e->fb = NULL, e->ring = NULL;
fail_slot:
	pthread_mutex_lock(&coresLock);
	coreBusy[sys->id][slot] = false;
	pthread_mutex_unlock(&coresLock);
	return false;
}

void emu_close(Emu* e) {
	EmuCore* c = e->core;
	if (!c) return;
	save_check(e, true);
	on_core(e, core_unload, NULL);
	core_thread_stop(c);
	dlclose(c->handle);
	pthread_mutex_lock(&coresLock);
	coreBusy[c->sys->id][c->slot] = false;
	pthread_mutex_unlock(&coresLock);
	if (e->save) free(e->save->last);
	free(e->save);
	free(c->rom);
	free(c);
	free(e->fb);
	free(e->ring);
	free(e->aheadFb);
	free(e->aheadState);
	e->core = NULL, e->fb = NULL, e->ring = NULL, e->save = NULL;
	e->aheadFb = NULL, e->aheadState = NULL, e->ahead = 0, e->aheadBroken = false;
}

/* ------------------------------------------------------------ running */

bool emu_cancelled(const Emu* e) {
	return e->cancel && *e->cancel;
}

/* frames run by the copies that aren't the game being played (no sound
 * kept: the logo's, the map's, a game's art run), on whatever thread */
static unsigned long hiddenFrames;
unsigned long emu_hidden_frames(void) {
	return __atomic_load_n(&hiddenFrames, __ATOMIC_RELAXED);
}

/* ---- another disc in the drive (#259) */

static bool disc_in(EmuCore* c, const char* path) {
	struct retro_game_info g = { .path = path };
	return c->disk.replace_image_index(0, &g) && c->disk.set_image_index(0) && c->disk.set_eject_state(false);
}

static void disc_close(Emu* e) {
	EmuCore* c = e->core;
	c->discWait = 0;
	if (disc_in(c, c->discNext)) {
		snprintf(c->disc, sizeof(c->disc), "%s", c->discNext);
		fprintf(stderr, "emu: the disc in the drive: %s\n", c->disc);
	} else {
		fprintf(stderr, "emu: the core couldn't open %s: the disc before it is back in\n", c->discNext);
		disc_in(c, c->disc);
	}
}

struct DiscJob {
	const char* path;
	int frames;
	bool ok;
};
static void core_disc(Emu* e, void* arg) {
	struct DiscJob* j = arg;
	EmuCore* c = e->core;
	snprintf(c->discNext, sizeof(c->discNext), "%s", j->path);
	if (j->frames > 0) {
		c->discWait = j->frames;
		j->ok = c->disk.set_eject_state(true);
		return;
	}
	disc_close(e);
	j->ok = !strcmp(c->disc, j->path);
}

bool emu_disc_put(Emu* e, const char* path, int openFrames) {
	if (!e->core || !e->core->hasDisk) return false;
	char code[GAME_CODE_N];
	if (!disc_code(path, code, sizeof(code))) return false; /* (gone, or not readable: the drive stays shut) */
	struct DiscJob j = { .path = path, .frames = openFrames };
	on_core(e, core_disc, &j);
	return j.ok;
}

static void core_run(Emu* e, void* arg) {
	if (e->core->discWait && !--e->core->discWait) disc_close(e);
	e->core->run();
}

static void run_frame(Emu* e, uint32_t keys, bool blind) {
	if (!e->core || emu_cancelled(e)) return;
	if (!e->audio) __atomic_add_fetch(&hiddenFrames, 1, __ATOMIC_RELAXED);
	e->keys = keys & K_ALL;
	e->blind = blind;
	e->ahead = 0; /* (emu_frame_ahead says when there's a picture run ahead of this one) */
	on_core(e, core_run, NULL);
	e->blind = false;
	++e->frames;
	save_check(e, false);
}

void emu_frame(Emu* e, uint32_t keys) {
	run_frame(e, keys, false);
}

void emu_frame_blind(Emu* e, uint32_t keys) {
	run_frame(e, keys, true);
}

void emu_disc_settle(Emu* e) {
	while (e->core && e->core->discWait && !emu_cancelled(e)) run_frame(e, 0, true);
}

/* Run-ahead: the real frame as emu_frame runs it (its picture in fb, its
 * sound kept, the battery save checked), then its state taken, `ahead`
 * more frames run with the same keys (no sound; the last one's picture in
 * aheadFb), and the state loaded back: on return the core is at the real
 * frame, as after emu_frame, so whatever reads it or writes to it next
 * never meets a frame run ahead. The state is a same-instance one (as
 * rewind's: bsnes takes it without running on to a sync point, SwanStation
 * loads it keeping its recompiled code). */
bool emu_frame_ahead(Emu* e, uint32_t keys, int ahead) {
	run_frame(e, keys, false);
	e->ahead = 0;
	/* (a GPU core: a state costs more than a frame, and its frames run on
	 * its own thread) */
	if (ahead <= 0 || !e->core || e->core->gpu || e->aheadBroken || emu_cancelled(e)) return false;
	ENTER(e);
	const int was = e->stateContext;
	e->stateContext = RETRO_SAVESTATE_CONTEXT_RUNAHEAD_SAME_INSTANCE;
	if (!e->aheadState) {
		e->aheadStateSize = e->core->serialize_size();
		e->aheadState = malloc(e->aheadStateSize);
		e->aheadFb = calloc((size_t) EMU_MAX_W * EMU_MAX_H, sizeof(*e->aheadFb));
	}
	bool ok = e->aheadState && e->aheadFb && e->core->serialize(e->aheadState, e->aheadStateSize);
	if (ok) {
		/* (a core that shows the same picture again gives none: the real frame's, then) */
		e->aheadW = 0;
		e->mute = true;
		for (int i = 0; i < ahead; ++i) {
			e->blind = i < ahead - 1;
			e->toAhead = !e->blind;
			e->core->run();
		}
		e->mute = e->blind = e->toAhead = false;
		/* RETRODS_RUN_AHEAD_REFUSE=N (a case, #183): from the Nth frame
		 * on, the state is taken as refused, the game left ahead */
		static long refuseAt = -1;
		if (refuseAt < 0) refuseAt = getenv("RETRODS_RUN_AHEAD_REFUSE") ? atol(getenv("RETRODS_RUN_AHEAD_REFUSE")) : 0;
		const bool refused = refuseAt > 0 && e->frames >= (unsigned long) refuseAt;
		if (!refused && e->core->unserialize(e->aheadState, e->aheadStateSize)) {
			if (e->aheadW > 0) e->ahead = ahead;
		} else {
			/* the game is `ahead` frames on, with no way back (SwanStation
			 * resets the console when it refuses one): it plays on from
			 * there, and no frame runs ahead again (game.c says so) */
			e->aheadBroken = true;
			fprintf(stderr, "[%s] run-ahead: the state didn't load back; run-ahead is off for this game\n", e->core->name);
		}
	}
	e->stateContext = was;
	LEAVE();
	return e->ahead > 0;
}

static void core_reset(Emu* e, void* arg) {
	e->core->reset();
}

void emu_reset(Emu* e) {
	if (!e->core) return;
	e->ahead = 0;
	on_core(e, core_reset, NULL);
}

/* ------------------------------------------------------------ states */

size_t emu_state_size(Emu* e) {
	return e->stateSize;
}

struct StateJob {
	void* buf;
	const void* from;
	size_t size;
	bool ok;
};
static void core_serialize(Emu* e, void* arg) {
	struct StateJob* j = arg;
	j->ok = e->core->serialize(j->buf, j->size);
}
static void core_unserialize(Emu* e, void* arg) {
	struct StateJob* j = arg;
	j->ok = e->core->unserialize(j->from, j->size);
}

static bool serialize_in(Emu* e, int context, void* buf, size_t size) {
	int was = e->stateContext;
	e->stateContext = context;
	struct StateJob j = { .buf = buf, .size = size };
	on_core(e, core_serialize, &j);
	e->stateContext = was;
	return j.ok;
}

bool emu_state_save(Emu* e, void* buf) {
	return e->core && serialize_in(e, RETRO_SAVESTATE_CONTEXT_NORMAL, buf, e->stateSize);
}

bool emu_state_save_live(Emu* e, uint32_t nextKeys, void* buf) {
	if (!e->core) return false;
	e->keys = nextKeys & K_ALL;
	return emu_state_save(e, buf);
}

static bool unserialize_in(Emu* e, const void* buf, size_t size) {
	e->ahead = 0; /* (the picture run ahead was another moment's) */
	struct StateJob j = { .from = buf, .size = size };
	on_core(e, core_unserialize, &j);
	return j.ok;
}

bool emu_state_load(Emu* e, const void* buf) {
	return e->core && unserialize_in(e, buf, e->stateSize);
}

/* ---- rewind: the newest state whole (`now`), and before it a ring of the
 * differences going back (each the XOR of a state and the one after it,
 * zero runs shortened), within a memory budget. States for this Emu only
 * (the same-instance context: taken without disturbing the game). */

#define REWIND_BUDGET (96u * 1024 * 1024)
static struct {
	Emu* owner;
	size_t size; /* a same-instance state's size */
	uint8_t* now;
	bool haveNow;
	uint8_t* scratch;
	uint8_t** deltas; /* ring, oldest at first */
	size_t* deltaN;
	size_t cap, first, count, bytes;
} rw;

void emu_rewind_deinit(void) {
	for (size_t i = 0; i < rw.count; ++i) free(rw.deltas[(rw.first + i) % rw.cap]);
	free(rw.deltas);
	free(rw.deltaN);
	free(rw.now);
	free(rw.scratch);
	memset(&rw, 0, sizeof(rw));
}

void emu_rewind_init(Emu* e, size_t entries) {
	emu_rewind_deinit();
	if (!e->core || e->core->gpu || !entries) return; /* (a GPU core's states are too big to keep by the second) */
	ENTER(e);
	e->stateContext = RETRO_SAVESTATE_CONTEXT_RUNAHEAD_SAME_INSTANCE;
	rw.size = e->core->serialize_size();
	e->stateContext = RETRO_SAVESTATE_CONTEXT_NORMAL;
	LEAVE();
	rw.cap = entries;
	rw.deltas = calloc(entries, sizeof(*rw.deltas));
	rw.deltaN = calloc(entries, sizeof(*rw.deltaN));
	rw.now = malloc(rw.size);
	rw.scratch = malloc(rw.size);
	if (!rw.deltas || !rw.deltaN || !rw.now || !rw.scratch) {
		emu_rewind_deinit();
		return;
	}
	rw.owner = e;
}

/* XOR of a and b, zero runs written as (0, count): any other byte as it is.
 * Room for the worst case first: a run of one zero takes 4 bytes, so
 * changed and unchanged bytes taking turns come to 2.5 times the state
 * (given back to the size used at the end) */
static uint8_t* delta_pack(const uint8_t* a, const uint8_t* b, size_t n, size_t* outN) {
	uint8_t* out = malloc(n / 2 * 5 + 16);
	if (!out) return NULL;
	size_t o = 0;
	for (size_t i = 0; i < n;) {
		uint8_t x = a[i] ^ b[i];
		if (x) {
			out[o++] = x;
			++i;
			continue;
		}
		size_t run = 0;
		while (i < n && !(a[i] ^ b[i]) && run < 0xFFFFFF) ++i, ++run;
		out[o++] = 0;
		out[o++] = (uint8_t) run, out[o++] = (uint8_t) (run >> 8), out[o++] = (uint8_t) (run >> 16);
	}
	*outN = o;
	return realloc(out, o ? o : 1);
}

/* dst ^= the difference */
static void delta_apply(uint8_t* dst, size_t n, const uint8_t* d, size_t dn) {
	size_t i = 0;
	for (size_t o = 0; o < dn && i < n;) {
		uint8_t x = d[o++];
		if (x) {
			dst[i++] ^= x;
		} else if (o + 3 <= dn) {
			i += (size_t) d[o] | (size_t) d[o + 1] << 8 | (size_t) d[o + 2] << 16;
			o += 3;
		}
	}
}

static void rewind_drop_oldest(void) {
	free(rw.deltas[rw.first]);
	rw.bytes -= rw.deltaN[rw.first];
	rw.deltas[rw.first] = NULL;
	rw.first = (rw.first + 1) % rw.cap;
	--rw.count;
}

void emu_rewind_append(Emu* e) {
	if (rw.owner != e || !e->core) return;
	if (!serialize_in(e, RETRO_SAVESTATE_CONTEXT_RUNAHEAD_SAME_INSTANCE, rw.scratch, rw.size)) return;
	if (rw.haveNow) {
		size_t dn = 0;
		uint8_t* d = delta_pack(rw.now, rw.scratch, rw.size, &dn);
		if (d) {
			if (rw.count == rw.cap) rewind_drop_oldest();
			while (rw.count && rw.bytes + dn > REWIND_BUDGET) rewind_drop_oldest();
			size_t at = (rw.first + rw.count) % rw.cap;
			rw.deltas[at] = d, rw.deltaN[at] = dn;
			rw.bytes += dn;
			++rw.count;
		}
	}
	memcpy(rw.now, rw.scratch, rw.size);
	rw.haveNow = true;
}

bool emu_rewind_step(Emu* e) {
	if (rw.owner != e || !e->core || !rw.count) return false;
	size_t at = (rw.first + rw.count - 1) % rw.cap;
	delta_apply(rw.now, rw.size, rw.deltas[at], rw.deltaN[at]);
	free(rw.deltas[at]);
	rw.bytes -= rw.deltaN[at];
	rw.deltas[at] = NULL;
	--rw.count;
	e->ahead = 0;
	ENTER(e);
	e->stateContext = RETRO_SAVESTATE_CONTEXT_RUNAHEAD_SAME_INSTANCE;
	bool ok = e->core->unserialize(rw.now, rw.size);
	e->stateContext = RETRO_SAVESTATE_CONTEXT_NORMAL;
	LEAVE();
	return ok;
}

size_t emu_rewind_count(void) {
	return rw.count;
}

/* ---- state files: RetroArch's format, "RASTATE" and version 1, then
 * blocks (a 4-character tag, a u32 size, the data, zeros to a multiple of
 * 8) up to "END ". Compressed by RetroArch as "#RZIPv" 1 "#", u32 chunk
 * size, u64 size, then each chunk as a u32 size and zlib's data. */

static const uint8_t RZIP_MAGIC[8] = { '#', 'R', 'Z', 'I', 'P', 'v', 1, '#' };
#define RZIP_CHUNK (128 * 1024) /* (RetroArch's) */
#define STATE_FILE_MAX (64 * 1024 * 1024)

typedef struct {
	uint8_t* b; /* the whole file, unwrapped */
	size_t n;
	bool compressed;
	const uint8_t* mem; size_t memN;
	const uint8_t* extra; size_t extraN;
	bool haveCrc; uint32_t crc;
} StateFile;

static bool state_file_read(const char* path, StateFile* sf, StateFileKind* kind) {
	memset(sf, 0, sizeof(*sf));
	*kind = STATE_FILE_NONE;
	size_t n = 0;
	uint8_t* b = read_file(path, &n);
	if (!b) return false;
	*kind = STATE_FILE_UNREADABLE;
	if (n >= 20 && !memcmp(b, RZIP_MAGIC, 8)) {
		uint32_t chunk = le32(b + 8);
		uint64_t total = (uint64_t) le32(b + 12) | (uint64_t) le32(b + 16) << 32;
		uint8_t* out = chunk && total && total <= STATE_FILE_MAX ? malloc((size_t) total) : NULL;
		size_t got = 0, at = 20;
		while (out && got < total) {
			uLongf dl = (uLongf) (total - got < chunk ? total - got : chunk);
			uint32_t zn = at + 4 <= n ? le32(b + at) : 0;
			if (!zn || zn > n - at - 4 || uncompress(out + got, &dl, b + at + 4, zn) != Z_OK || !dl) {
				free(out);
				out = NULL;
				break;
			}
			got += dl, at += 4 + zn;
		}
		free(b);
		if (!out) return false;
		b = out, n = got;
		sf->compressed = true;
	}
	sf->b = b, sf->n = n;
	if (n >= 8 && !memcmp(b, "RASTATE", 7) && b[7] == 1) {
		size_t at = 8;
		while (at + 8 <= n) {
			uint32_t sz = le32(b + at + 4);
			if (!memcmp(b + at, "END ", 4) || sz > n - at - 8) break;
			const uint8_t* d = b + at + 8;
			if (!memcmp(b + at, "MEM ", 4)) sf->mem = d, sf->memN = sz;
			else if (!memcmp(b + at, "SDSX", 4)) sf->extra = d, sf->extraN = sz;
			else if (!memcmp(b + at, "SDSC", 4) && sz >= 4) sf->haveCrc = true, sf->crc = le32(d);
			at += 8 + (((size_t) sz + 7) & ~(size_t) 7);
		}
	} else {
		/* (a core's bytes alone, as RetroArch wrote them before RASTATE) */
		sf->mem = b, sf->memN = n;
	}
	if (!sf->mem || !sf->memN) {
		free(sf->b);
		sf->b = NULL;
		return false;
	}
	*kind = sf->haveCrc && !sf->compressed ? STATE_FILE_OWN : STATE_FILE_RETROARCH;
	return true;
}

/* false if there's no memory for it (*p is then as it was) */
static bool block(uint8_t** p, size_t* n, size_t* cap, const char* tag, const void* data, size_t size) {
	size_t need = *n + 8 + ((size + 7) & ~(size_t) 7);
	if (need > *cap) {
		uint8_t* grown = realloc(*p, need * 2);
		if (!grown) return false;
		*p = grown, *cap = need * 2;
	}
	memcpy(*p + *n, tag, 4);
	put_le32(*p + *n + 4, (uint32_t) size);
	if (size) memcpy(*p + *n + 8, data, size);
	memset(*p + *n + 8 + size, 0, ((size + 7) & ~(size_t) 7) - size);
	*n = need;
	return true;
}

/* SwanStation's states are a fixed 11 MB buffer the state fills only
 * part of (a few MB): its files keep the bytes up to the last one that
 * isn't zero, and are given back padded with zeros (which it takes). */
static bool state_trims(const Emu* e) {
	return e->sys && e->sys->id != SYS_SNES; /* (Flycast's 36 MB buffer the same way) */
}

bool emu_state_save_file_as(Emu* e, const char* path, const void* extra, size_t extraN, StateFormat fmt) {
	if (!e->core) return false;
	uint8_t* mem = calloc(1, e->stateSize);
	if (!mem || !emu_state_save(e, mem)) {
		free(mem);
		return false;
	}
	size_t memN = e->stateSize;
	if (state_trims(e)) {
		while (memN > 1 && !mem[memN - 1]) --memN;
	}
	size_t cap = memN + extraN + 256, n = 8;
	uint8_t* p = malloc(cap);
	uint8_t crc[4];
	put_le32(crc, e->romCrc);
	bool built = p != NULL;
	if (built) memcpy(p, "RASTATE\x01", 8);
	built = built && block(&p, &n, &cap, "MEM ", mem, memN);
	built = built && block(&p, &n, &cap, "SDSC", crc, 4);
	if (extra && extraN) built = built && block(&p, &n, &cap, "SDSX", extra, extraN);
	built = built && block(&p, &n, &cap, "END ", NULL, 0);
	free(mem);
	if (!built) {
		free(p);
		return false;
	}
	bool ok;
	if (fmt == STATE_FORMAT_RETROARCH_RZIP) {
		size_t zcap = 20 + (n / RZIP_CHUNK + 1) * (compressBound(RZIP_CHUNK) + 4);
		uint8_t* z = malloc(zcap);
		size_t zn = 20;
		ok = z != NULL;
		if (ok) {
			memcpy(z, RZIP_MAGIC, 8);
			put_le32(z + 8, RZIP_CHUNK);
			put_le32(z + 12, (uint32_t) n), put_le32(z + 16, (uint32_t) ((uint64_t) n >> 32));
			for (size_t at = 0; ok && at < n; at += RZIP_CHUNK) {
				uLongf dl = (uLongf) (zcap - zn - 4);
				ok = compress2(z + zn + 4, &dl, p + at, (uLong) (n - at < RZIP_CHUNK ? n - at : RZIP_CHUNK), 6) == Z_OK;
				put_le32(z + zn, (uint32_t) dl);
				zn += 4 + dl;
			}
			ok = ok && write_whole(path, z, zn);
		}
		free(z);
	} else {
		ok = write_whole(path, p, n);
	}
	free(p);
	return ok;
}

bool emu_state_save_file(Emu* e, const char* path) {
	return emu_state_save_file_as(e, path, NULL, 0, STATE_FORMAT_OWN);
}

/* SwanStation's state names the disc file it was saved with (a block
 * after the machine's state: SWAN_DISC_MAGIC, version, flags, the disc's
 * number, the path's length and the path; older states only in the
 * header), and the core refuses the state unless that path, or its file
 * name, is the disc it's playing. A state of the same game saved with its
 * disc in another file (a .cue made into a .chd, #40) gets that block
 * written again with this disc's path, in a copy of the state: the file
 * stays as it was, and loads with either. NULL when the state needs none
 * (or isn't SwanStation's, or names no disc, or a disc in a playlist). */
#define SWAN_STATE_MAGIC 0x43435544u
#define SWAN_DISC_MAGIC "SWANDISC"
#define SWAN_HEADER 216 /* (SAVE_STATE_HEADER: the offsets below) */
static uint8_t* psx_state_for_disc(const uint8_t* s, size_t n, const char* disc) {
	if (!disc[0] || n < SWAN_HEADER || le32(s) != SWAN_STATE_MAGIC || !le32(s + 168)) return NULL;
	uint64_t dataEnd = (uint64_t) le32(s + 212) + le32(s + 208);
	size_t discN = strlen(disc);
	if (dataEnd + 24 + discN > n) return NULL;
	const uint8_t* t = s + dataEnd;
	const char* was;
	size_t wasN;
	uint32_t flags = 0;
	if (!memcmp(t, SWAN_DISC_MAGIC, 8)) {
		flags = le32(t + 12);
		if (le32(t + 8) != 1 || (flags & ~1u) || le32(t + 16) || dataEnd + 24 + le32(t + 20) > n) return NULL;
		was = (const char*) t + 24, wasN = le32(t + 20);
	} else {
		if ((uint64_t) le32(s + 172) + le32(s + 168) > n || le32(s + 176)) return NULL;
		was = (const char*) s + le32(s + 172), wasN = le32(s + 168);
	}
	/* (the same file name: the core finds it itself) */
	const char* name = strrchr(disc, '/') ? strrchr(disc, '/') + 1 : disc;
	size_t k = wasN;
	while (k && was[k - 1] != '/' && was[k - 1] != '\\') --k;
	if (wasN - k == strlen(name) && !memcmp(was + k, name, wasN - k)) return NULL;
	uint8_t* out = calloc(1, n);
	if (!out) return NULL;
	memcpy(out, s, dataEnd);
	uint8_t* o = out + dataEnd;
	memcpy(o, SWAN_DISC_MAGIC, 8);
	put_le32(o + 8, 1), put_le32(o + 12, flags), put_le32(o + 16, 0), put_le32(o + 20, (uint32_t) discN);
	memcpy(o + 24, disc, discN);
	fprintf(stderr, "load state: saved with %.*s, given to the core as %s's\n", (int) (wasN - k), was + k, name);
	return out;
}

bool emu_state_load_file(Emu* e, const char* path) {
	StateFile sf;
	StateFileKind kind;
	if (!e->core || !state_file_read(path, &sf, &kind)) return false;
	bool ok = false;
	const uint8_t* mem = sf.mem;
	uint8_t* whole = NULL;
	if (state_trims(e) && sf.memN < e->stateSize && (whole = calloc(1, e->stateSize))) {
		memcpy(whole, sf.mem, sf.memN);
		mem = whole;
	}
	if (mem == whole || sf.memN == e->stateSize) {
		/* (the same game, by RetroDS's own block: its disc's serial) */
		uint8_t* moved = state_trims(e) && sf.haveCrc && sf.crc == e->romCrc ? psx_state_for_disc(mem, e->stateSize, e->core->disc) : NULL;
		ok = unserialize_in(e, moved ? moved : mem, e->stateSize);
		free(moved);
	}
	free(whole);
	if (!ok) fprintf(stderr, "emu: the core didn't take the state %s (%zu bytes, its states %zu)\n", path, sf.memN, e->stateSize);
	fprintf(stderr, "load state: %s: %s (%s)\n", path, ok ? "loaded" : "not loaded",
	        kind == STATE_FILE_OWN ? "RetroDS's" : sf.compressed ? "RetroArch's, compressed" : "RetroArch's");
	free(sf.b);
	return ok;
}

StateFileKind emu_state_file_kind(Emu* e, const char* path, bool* fromRetrods) {
	StateFile sf;
	StateFileKind kind;
	if (fromRetrods) *fromRetrods = false;
	if (!state_file_read(path, &sf, &kind)) return kind;
	if (fromRetrods) *fromRetrods = sf.haveCrc;
	if (e && e->core && sf.memN != e->stateSize && !(state_trims(e) && sf.memN < e->stateSize)) kind = STATE_FILE_OTHER_CORE;
	free(sf.b);
	return kind;
}

/* RetroDS's own files: their blocks passed over to the checksum's, the rest
 * not read (28 MB for a Dreamcast game, asked before it starts, #259) */
static bool state_file_crc(const char* path, uint32_t* crc) {
	FILE* f = fopen(path, "rb");
	uint8_t h[12];
	bool ok = false;
	if (f && fread(h, 1, 8, f) == 8 && !memcmp(h, "RASTATE", 7) && h[7] == 1) {
		while (!ok && fread(h, 1, 8, f) == 8 && memcmp(h, "END ", 4)) {
			uint32_t sz = le32(h + 4);
			if (!memcmp(h, "SDSC", 4) && sz >= 4) {
				if (fread(h + 8, 1, 4, f) != 4) break;
				*crc = le32(h + 8), ok = true;
			} else if (fseek(f, (long) (((size_t) sz + 7) & ~(size_t) 7), SEEK_CUR)) {
				break;
			}
		}
	}
	if (f) fclose(f);
	return ok;
}

bool emu_state_file_rom_crc(const char* path, uint32_t* crc) {
	if (state_file_crc(path, crc)) return true;
	StateFile sf;
	StateFileKind kind;
	if (!state_file_read(path, &sf, &kind)) return false;
	bool ok = sf.haveCrc;
	if (ok) *crc = sf.crc;
	free(sf.b);
	return ok;
}

void* emu_state_file_get_extra(Emu* e, const char* path, size_t* n) {
	StateFile sf;
	StateFileKind kind;
	*n = 0;
	if (!state_file_read(path, &sf, &kind)) return NULL;
	void* out = NULL;
	if (sf.extra && sf.extraN && (out = malloc(sf.extraN))) {
		memcpy(out, sf.extra, sf.extraN);
		*n = sf.extraN;
	}
	free(sf.b);
	return out;
}

/* ------------------------------------------------------------ memory */

void emu_set_stick(Emu* e, int x, int y) {
	e->stickX = (int16_t) (x < -32767 ? -32767 : x > 32767 ? 32767 : x);
	e->stickY = (int16_t) (y < -32767 ? -32767 : y > 32767 ? 32767 : y);
}

bool emu_gpu(const Emu* e) {
	return e->core && e->core->gpu;
}

const uint8_t* emu_vmu_screen(Emu* e, uint64_t* writes) {
	if (writes) *writes = 0;
	if (!e || !e->core || !e->core->vmu_screen) return NULL;
	return e->core->vmu_screen(0, writes);
}

bool emu_hide(Emu* e, int bg3Lines, int objX, int objY) {
	if (!e || !e->core || !e->core->hide) return false;
	e->core->hide(bg3Lines, objX, objY);
	return true;
}

bool emu_hide_sprites(Emu* e, const int (*rules)[7], int n) {
	if (!e || !e->core || !e->core->hide_sprites) return false;
	e->core->hide_sprites(n > 0 ? rules[0] : NULL, n);
	return true;
}

uint8_t* emu_memory(Emu* e, int region, size_t* size) {
	if (size) *size = 0;
	if (!e->core) return NULL;
	unsigned id = region == EMU_MEM_SRAM ? RETRO_MEMORY_SAVE_RAM
		: region == EMU_MEM_VRAM ? RETRO_MEMORY_VIDEO_RAM : RETRO_MEMORY_SYSTEM_RAM;
	ENTER(e);
	uint8_t* p = e->core->get_memory_data(id);
	size_t n = e->core->get_memory_size(id);
	LEAVE();
	if (size) *size = p ? n : 0;
	return p;
}

/* index into work RAM for an address as the system's CPU sees it, or -1 */
static long wram_index(const Emu* e, uint32_t addr) {
	if (e->sys && e->sys->id == SYS_PSX) {
		/* KUSEG, KSEG0 and KSEG1 all reach physical memory; the first 8 MB
		 * of it are the 2 MB of RAM four times */
		uint32_t phys = addr & 0x1FFFFFFF;
		return addr < 0xC0000000u && phys < 0x800000 ? (long) (phys & e->sys->ramMask) : -1;
	}
	if (e->sys && e->sys->id == SYS_DC) {
		/* 16 MB at 0x0C000000 of physical memory, four times over up to
		 * 0x0FFFFFFF, seen through the SH-4's areas (0x8C..., 0xAC...) */
		uint32_t phys = addr & 0x1FFFFFFF;
		return phys >= 0x0C000000 && phys < 0x10000000 ? (long) (phys & e->sys->ramMask) : -1;
	}
	uint32_t bank = (addr >> 16) & 0xFF, off = addr & 0xFFFF;
	if (bank == 0x7E || bank == 0x7F) return (long) ((addr & 0xFFFFFF) - 0x7E0000);
	if ((bank < 0x40 || (bank >= 0x80 && bank < 0xC0)) && off < 0x2000) return (long) off;
	return -1;
}

uint8_t emu_read8(Emu* e, uint32_t addr) {
	size_t n;
	uint8_t* w = emu_memory(e, EMU_MEM_WRAM, &n);
	long i = wram_index(e, addr);
	return w && i >= 0 && (size_t) i < n ? w[i] : 0;
}

uint16_t emu_read16(Emu* e, uint32_t addr) {
	return (uint16_t) (emu_read8(e, addr) | emu_read8(e, addr + 1) << 8);
}

uint32_t emu_read24(Emu* e, uint32_t addr) {
	return (uint32_t) emu_read16(e, addr) | (uint32_t) emu_read8(e, addr + 2) << 16;
}

uint32_t emu_read32(Emu* e, uint32_t addr) {
	return (uint32_t) emu_read16(e, addr) | (uint32_t) emu_read16(e, addr + 2) << 16;
}

void emu_write8(Emu* e, uint32_t addr, uint8_t value) {
	size_t n;
	uint8_t* w = emu_memory(e, EMU_MEM_WRAM, &n);
	long i = wram_index(e, addr);
	if (w && i >= 0 && (size_t) i < n) w[i] = value;
}

int emu_apply(Emu* e, const char* what, const Write* w, int n, const WriteRange* ok, int nOk) {
	size_t size;
	uint8_t* ram = emu_memory(e, EMU_MEM_WRAM, &size);
	if (!ram || n < 0) return -1;
	for (int i = 0; i < n; ++i) {
		long at = wram_index(e, w[i].addr);
		bool listed = false;
		for (int k = 0; k < nOk && !listed; ++k) listed = w[i].addr >= ok[k].addr && w[i].addr - ok[k].addr < ok[k].size;
		if (at < 0 || (size_t) at >= size || !listed) {
			fprintf(stderr, "write %s: refused, $%06X isn't %s; nothing written\n", what, (unsigned) w[i].addr,
			        listed ? "work RAM" : "on the game's list");
			return -1;
		}
	}
	char line[2048];
	int len = snprintf(line, sizeof line, "write %s:", what);
	for (int i = 0; i < n; ++i) {
		long at = wram_index(e, w[i].addr);
		if (len < (int) sizeof line - 24) len += snprintf(line + len, sizeof line - (size_t) len, " $%06X %02X>%02X", (unsigned) w[i].addr, ram[at], w[i].value);
		ram[at] = w[i].value;
	}
	fprintf(stderr, "%s%s\n", line, len >= (int) sizeof line - 24 ? " ..." : "");
	return n;
}

void emu_write16(Emu* e, uint32_t addr, uint16_t value) {
	emu_write8(e, addr, (uint8_t) value);
	emu_write8(e, addr + 1, (uint8_t) (value >> 8));
}

/* ------------------------------------------------------------ audio */

size_t emu_audio_read(Emu* e, int16_t* out, size_t maxFrames) {
	size_t n = 0;
	while (e->ring && n < maxFrames && e->ringTail != e->ringHead) {
		out[n * 2] = e->ring[e->ringTail * 2];
		out[n * 2 + 1] = e->ring[e->ringTail * 2 + 1];
		e->ringTail = (e->ringTail + 1) % AUDIO_RING;
		++n;
	}
	return n;
}

unsigned emu_audio_rate(Emu* e) {
	return (unsigned) (e->sampleRate + 0.5);
}

/* ------------------------------------------------------------ cheats */

void emu_cheats_clear(Emu* e) {
	if (!e->core) return;
	ENTER(e);
	e->core->cheat_reset();
	LEAVE();
	e->core->cheats = 0;
}

/* One Super Nintendo code as bsnes reads it, into out (lowercase, no
 * spaces); "7E0DBE:09" (some cheat files) becomes bsnes's "7e0dbe=09".
 * False: not a form bsnes takes (Game Genie DDDD-DDDD, Pro Action Replay
 * AAAAAADD, AAAAAA=DD, AAAAAA=CC?DD) */
static bool snes_code(const char* in, size_t len, char* out, size_t outN) {
	size_t k = 0;
	for (size_t i = 0; i < len && k + 1 < outN; ++i) {
		unsigned char c = (unsigned char) in[i];
		if (isspace(c)) continue;
		out[k++] = (char) (c == ':' ? '=' : tolower(c));
	}
	out[k] = 0;
	bool hex = true;
	for (size_t i = 0; i < k; ++i)
		if (!isxdigit((unsigned char) out[i]) && out[i] != '-' && out[i] != '=' && out[i] != '?') hex = false;
	if (!hex) return false;
	if (k == 8) return !strpbrk(out, "-=?");
	if (k == 9) return out[4] == '-' || out[6] == '=';
	return k == 12 && out[6] == '=' && out[9] == '?';
}

int emu_cheats_add(Emu* e, const char* name, const char* const* codes, int n) {
	if (!e->core || n <= 0) return 0;
	if (e->sys && e->sys->id == SYS_SNES) {
		/* (bsnes reads one code a call: each of a cheat's codes on its own,
		 * those joined with '+' in a cheat file too) */
		int given = 0;
		for (int i = 0; i < n; ++i) {
			for (const char* p = codes[i]; *p;) {
				size_t len = strcspn(p, "+");
				char one[32];
				if (len && snes_code(p, len, one, sizeof one)) {
					ENTER(e);
					e->core->cheat_set(e->core->cheats++, true, one);
					LEAVE();
					++given;
					if (debugLog()) fprintf(stderr, "cheat %s: %s\n", name ? name : "", one);
				} else if (len) {
					fprintf(stderr, "cheat %s: \"%.*s\" isn't a code bsnes reads\n", name ? name : "", (int) len, p);
				}
				p += len;
				if (*p == '+') ++p;
			}
		}
		return given;
	}
	/* (SwanStation reads a cheat's lines joined with '+': a GameShark code's
	 * condition and what it guards stay together) */
	size_t len = 1;
	for (int i = 0; i < n; ++i) len += strlen(codes[i]) + 1;
	char* joined = calloc(1, len);
	if (!joined) return 0;
	for (int i = 0; i < n; ++i) {
		if (i) strcat(joined, "+");
		strcat(joined, codes[i]);
	}
	ENTER(e);
	e->core->cheat_set(e->core->cheats++, true, joined);
	LEAVE();
	if (debugLog()) fprintf(stderr, "cheat %s: %s\n", name ? name : "", joined);
	free(joined);
	return n;
}

/* ------------------------------------------------------------ CRC32 */

static uint32_t crcTable[256];
static pthread_once_t crcOnce = PTHREAD_ONCE_INIT;

static void crc_table_init(void) {
	for (uint32_t i = 0; i < 256; ++i) {
		uint32_t c = i;
		for (int k = 0; k < 8; ++k) c = c & 1 ? 0xEDB88320u ^ (c >> 1) : c >> 1;
		crcTable[i] = c;
	}
}

uint32_t emu_crc32(uint32_t crc, const void* data, size_t n) {
	pthread_once(&crcOnce, crc_table_init);
	const uint8_t* p = data;
	crc = ~crc;
	while (n--) crc = crcTable[(crc ^ *p++) & 0xFF] ^ (crc >> 8);
	return ~crc;
}
