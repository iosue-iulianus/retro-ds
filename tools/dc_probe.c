/* dc_probe: a throwaway test for issue #171 (Dreamcast: the VMU on the
 * second screen). Not part of RetroDS, not in the suite, never shipped.
 *
 * It answers, by running it: can a libretro core that draws with the GPU
 * (Flycast) live beside SDL's renderer, the way RetroDS draws? What it does:
 *
 *   - an SDL window with SDL's own renderer, as ui.c makes one;
 *   - a second OpenGL context for the core, sharing SDL's textures (what
 *     clip.c already does on Android for the video encoder);
 *   - the core draws into a framebuffer whose colour is an SDL texture, and
 *     SDL's renderer draws that texture like any other picture;
 *   - the VMU's screen is read each frame through retrods_vmu_screen (a
 *     read-only accessor patched into the core, as bsnes's memory is);
 *   - it times frames, states (run-ahead's and rewind's cost) and the
 *     switch between the two contexts.
 *
 * The core: Flycast (github.com/flyinghead/flycast, master ec8e7148, Dec 19,
 * 2026) built as a libretro core for the PC, with scripts/cores/flycast-vmu.patch
 * (21 lines, read only: retrods_vmu_screen):
 *   git apply scripts/cores/flycast-vmu.patch     (in Flycast's checkout)
 *   cmake -G Ninja -DLIBRETRO=ON -DCMAKE_BUILD_TYPE=Release .. && ninja
 *
 * Build (from the worktree):
 *   cc -O2 -o build/host/dc_probe tools/dc_probe.c -Isrc \
 *      $(deps/sdl-host/bin/sdl2-config --cflags --libs) \
 *      -Wl,-rpath,$PWD/deps/sdl-host/lib -lGL -ldl -lm
 * Run:
 *   build/host/dc_probe CORE.so GAME.gdi OUTDIR [--frames N] [--mash F0,PERIOD]
 *      [--script FRAME:BUTTON:HOLD,...] [--shots f1,f2,...] [--every N]
 *      [--states F] [--compat] [--show]
 * Buttons are the Dreamcast pad's: start a b x y up down left right l r.
 * The core's own files (its flash, its VMU file) go to OUTDIR, never beside
 * the disc. */
#define _GNU_SOURCE
#include "libretro.h"

#define GL_GLEXT_PROTOTYPES
#include <SDL.h>
#include <SDL_opengl.h>
#include <SDL_opengl_glext.h>

#include <dlfcn.h>
#include <stdarg.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

#define STB_IMAGE_WRITE_IMPLEMENTATION
#define STBI_ONLY_PNG
#include "stb_image_write.h"

#define VMU_W 48
#define VMU_H 32

static struct {
	void* handle;
	void (*set_environment)(retro_environment_t);
	void (*set_video_refresh)(retro_video_refresh_t);
	void (*set_audio_sample)(retro_audio_sample_t);
	void (*set_audio_sample_batch)(retro_audio_sample_batch_t);
	void (*set_input_poll)(retro_input_poll_t);
	void (*set_input_state)(retro_input_state_t);
	void (*init)(void);
	void (*deinit)(void);
	void (*get_system_av_info)(struct retro_system_av_info*);
	void (*set_controller_port_device)(unsigned, unsigned);
	void (*run)(void);
	size_t (*serialize_size)(void);
	bool (*serialize)(void*, size_t);
	bool (*unserialize)(const void*, size_t);
	bool (*load_game)(const struct retro_game_info*);
	void (*unload_game)(void);
	void* (*get_memory_data)(unsigned);
	size_t (*get_memory_size)(unsigned);
	const uint8_t* (*vmu_screen)(int, uint64_t*);
} core;

static char outDir[1024];
static bool verbose, wantCompat;
static struct retro_hw_render_callback hw;
static bool hwAsked;
static GLuint fbo;
static unsigned frameW, frameH; /* what the core last drew */
static bool frameDrawn;
static uint32_t keys;
static unsigned long audioFrames;
static bool optionsNew; /* the core reads its options again once after the game loads: only then does it plug the VMU in */

static double now_ms(void) {
	return (double) SDL_GetPerformanceCounter() * 1000.0 / (double) SDL_GetPerformanceFrequency();
}

static void log_cb(enum retro_log_level level, const char* fmt, ...) {
	if (!verbose && level < RETRO_LOG_WARN) return;
	va_list ap;
	va_start(ap, fmt);
	fprintf(stderr, "[core] ");
	vfprintf(stderr, fmt, ap);
	va_end(ap);
}

static uintptr_t get_fbo(void) {
	return fbo;
}

static retro_proc_address_t get_proc(const char* sym) {
	return (retro_proc_address_t) SDL_GL_GetProcAddress(sym);
}

static const char* option(const char* key) {
	static const struct {
		const char* key;
		const char* value;
	} opts[] = {
		{ "reicast_hle_bios", "enabled" }, /* no BIOS file here */
		{ "reicast_internal_resolution", "640x480" },
		{ "reicast_alpha_sorting", "per-triangle (normal)" },
		{ "reicast_per_content_vmus", "VMU A1" },
		{ "reicast_device_port1_slot1", "VMU" },
		{ "reicast_device_port1_slot2", "Purupuru" },
	};
	const char* forced = getenv("DC_PROBE_THREADED");
	if (forced && !strcmp(key, "reicast_threaded_rendering")) return forced;
	for (size_t i = 0; i < sizeof(opts) / sizeof(opts[0]); ++i) {
		if (!strcmp(opts[i].key, key)) return opts[i].value;
	}
	return NULL;
}

static bool env_cb(unsigned cmd, void* data) {
	switch (cmd) {
	case RETRO_ENVIRONMENT_GET_CAN_DUPE:
		*(bool*) data = true;
		return true;
	case RETRO_ENVIRONMENT_SET_PIXEL_FORMAT:
		return true;
	case RETRO_ENVIRONMENT_GET_SYSTEM_DIRECTORY:
	case RETRO_ENVIRONMENT_GET_SAVE_DIRECTORY:
		*(const char**) data = outDir;
		return true;
	case RETRO_ENVIRONMENT_GET_VARIABLE: {
		struct retro_variable* v = data;
		v->value = option(v->key);
		return v->value != NULL;
	}
	case RETRO_ENVIRONMENT_GET_VARIABLE_UPDATE:
		*(bool*) data = optionsNew;
		optionsNew = false;
		return true;
	case RETRO_ENVIRONMENT_GET_CORE_OPTIONS_VERSION:
		*(unsigned*) data = 0;
		return true;
	case RETRO_ENVIRONMENT_GET_LOG_INTERFACE:
		((struct retro_log_callback*) data)->log = log_cb;
		return true;
	case RETRO_ENVIRONMENT_GET_INPUT_BITMASKS:
		return true;
	case RETRO_ENVIRONMENT_GET_LANGUAGE:
		*(unsigned*) data = RETRO_LANGUAGE_ENGLISH;
		return true;
	case RETRO_ENVIRONMENT_GET_FASTFORWARDING:
		*(bool*) data = false;
		return true;
	case RETRO_ENVIRONMENT_GET_PREFERRED_HW_RENDER:
		*(unsigned*) data = wantCompat ? RETRO_HW_CONTEXT_OPENGL : RETRO_HW_CONTEXT_OPENGL_CORE;
		return true;
	case RETRO_ENVIRONMENT_SET_HW_RENDER: {
		struct retro_hw_render_callback* cb = data;
		if (cb->context_type != RETRO_HW_CONTEXT_OPENGL && cb->context_type != RETRO_HW_CONTEXT_OPENGL_CORE) {
			fprintf(stderr, "probe: the core asked for context type %d: refused\n", (int) cb->context_type);
			return false;
		}
		cb->get_current_framebuffer = get_fbo;
		cb->get_proc_address = get_proc;
		hw = *cb;
		hwAsked = true;
		fprintf(stderr, "probe: SET_HW_RENDER: %s %u.%u, depth %d, stencil %d, bottom-left origin %d\n",
		        cb->context_type == RETRO_HW_CONTEXT_OPENGL_CORE ? "OpenGL core" : "OpenGL", cb->version_major,
		        cb->version_minor, cb->depth, cb->stencil, cb->bottom_left_origin);
		return true;
	}
	case RETRO_ENVIRONMENT_SET_MESSAGE:
		fprintf(stderr, "probe: the core says: %s\n", ((const struct retro_message*) data)->msg);
		return true;
	case RETRO_ENVIRONMENT_SHUTDOWN:
		fprintf(stderr, "probe: the core asked to shut down\n");
		return true;
	case RETRO_ENVIRONMENT_SET_VARIABLES:
	case RETRO_ENVIRONMENT_SET_INPUT_DESCRIPTORS:
	case RETRO_ENVIRONMENT_SET_CONTROLLER_INFO:
	case RETRO_ENVIRONMENT_SET_SUBSYSTEM_INFO:
	case RETRO_ENVIRONMENT_SET_MEMORY_MAPS:
	case RETRO_ENVIRONMENT_SET_GEOMETRY:
	case RETRO_ENVIRONMENT_SET_SYSTEM_AV_INFO:
	case RETRO_ENVIRONMENT_SET_PERFORMANCE_LEVEL:
	case RETRO_ENVIRONMENT_SET_SUPPORT_ACHIEVEMENTS:
	case RETRO_ENVIRONMENT_SET_SERIALIZATION_QUIRKS:
	case RETRO_ENVIRONMENT_SET_CORE_OPTIONS_DISPLAY:
	case RETRO_ENVIRONMENT_SET_SUPPORT_NO_GAME:
	case RETRO_ENVIRONMENT_SET_KEYBOARD_CALLBACK:
	case RETRO_ENVIRONMENT_SET_ROTATION:
	case RETRO_ENVIRONMENT_SET_DISK_CONTROL_INTERFACE:
		return true;
	default:
		return false;
	}
}

static void video_cb(const void* data, unsigned w, unsigned h, size_t pitch) {
	(void) pitch;
	if (data == RETRO_HW_FRAME_BUFFER_VALID) frameW = w, frameH = h, frameDrawn = true;
}

static void audio_sample_cb(int16_t l, int16_t r) {
	(void) l, (void) r;
	++audioFrames;
}

static size_t audio_batch_cb(const int16_t* d, size_t frames) {
	(void) d;
	audioFrames += frames;
	return frames;
}

static void input_poll_cb(void) {}

static int16_t input_state_cb(unsigned port, unsigned device, unsigned index, unsigned id) {
	(void) index;
	if (port != 0 || (device & RETRO_DEVICE_MASK) != RETRO_DEVICE_JOYPAD) return 0;
	if (id == RETRO_DEVICE_ID_JOYPAD_MASK) return (int16_t) keys;
	return id < 16 ? (keys >> id) & 1 : 0;
}

#define SYM(name) \
	do { \
		*(void**) &core.name = dlsym(core.handle, "retro_" #name); \
		if (!core.name) { \
			fprintf(stderr, "probe: the core has no retro_" #name "\n"); \
			return 1; \
		} \
	} while (0)

static bool in_list(const char* list, unsigned long f) {
	if (!list) return false;
	for (const char* p = list; *p;) {
		if (strtoul(p, (char**) &p, 10) == f) return true;
		while (*p == ',') ++p;
	}
	return false;
}

/* --script: the Dreamcast pad's buttons by name, as libretro's (Flycast: the
 * pad's A is libretro's B, its X libretro's Y, the triggers L2 and R2) */
static uint32_t script_keys(const char* script, unsigned long f) {
	static const struct {
		const char* name;
		unsigned id;
	} names[] = {
		{ "start", RETRO_DEVICE_ID_JOYPAD_START }, { "a", RETRO_DEVICE_ID_JOYPAD_B },     { "b", RETRO_DEVICE_ID_JOYPAD_A },
		{ "x", RETRO_DEVICE_ID_JOYPAD_Y },         { "y", RETRO_DEVICE_ID_JOYPAD_X },     { "up", RETRO_DEVICE_ID_JOYPAD_UP },
		{ "down", RETRO_DEVICE_ID_JOYPAD_DOWN },   { "left", RETRO_DEVICE_ID_JOYPAD_LEFT }, { "right", RETRO_DEVICE_ID_JOYPAD_RIGHT },
		{ "l", RETRO_DEVICE_ID_JOYPAD_L2 },        { "r", RETRO_DEVICE_ID_JOYPAD_R2 },
	};
	uint32_t k = 0;
	for (const char* p = script; p && *p;) {
		char* end;
		unsigned long at = strtoul(p, &end, 10);
		if (*end != ':') break;
		const char* name = end + 1;
		const char* colon = strchr(name, ':');
		if (!colon) break;
		unsigned long hold = strtoul(colon + 1, &end, 10);
		if (f >= at && f < at + hold) {
			for (size_t i = 0; i < sizeof(names) / sizeof(names[0]); ++i) {
				if (strlen(names[i].name) == (size_t) (colon - name) && !strncmp(names[i].name, name, (size_t) (colon - name))) k |= 1u << names[i].id;
			}
		}
		p = *end == ',' ? end + 1 : end;
		if (p == end && *end) break;
	}
	return k;
}

/* the VMU pictures seen, each once, with the frame it first showed */
#define SEEN_MAX 512
static uint8_t seen[SEEN_MAX][VMU_W * VMU_H];
static unsigned long seenFrame[SEEN_MAX];
static int nSeen;

static void write_vmu_png(const char* path, const uint8_t* lcd, int scale) {
	int w = VMU_W * scale, h = VMU_H * scale;
	uint8_t* px = malloc((size_t) w * h * 3);
	for (int y = 0; y < h; ++y) {
		for (int x = 0; x < w; ++x) {
			/* the core keeps the last row first */
			bool on = lcd[(VMU_H - 1 - y / scale) * VMU_W + x / scale] == 0;
			uint8_t* p = px + ((size_t) y * w + x) * 3;
			/* the VMU's own look: dark pixels on its grey-green glass */
			p[0] = on ? 8 : 170, p[1] = on ? 16 : 204, p[2] = on ? 74 : 170;
		}
	}
	stbi_write_png(path, w, h, 3, px, w * 3);
	free(px);
}

static void write_sheet(const char* path) {
	if (!nSeen) return;
	const int scale = 3, gap = 6, cols = 8;
	int rows = (nSeen + cols - 1) / cols;
	int cw = VMU_W * scale + gap, ch = VMU_H * scale + gap;
	int w = cols * cw + gap, h = rows * ch + gap;
	uint8_t* px = malloc((size_t) w * h * 3);
	memset(px, 40, (size_t) w * h * 3);
	for (int i = 0; i < nSeen; ++i) {
		int ox = gap + (i % cols) * cw, oy = gap + (i / cols) * ch;
		for (int y = 0; y < VMU_H * scale; ++y) {
			for (int x = 0; x < VMU_W * scale; ++x) {
				bool on = seen[i][(VMU_H - 1 - y / scale) * VMU_W + x / scale] == 0;
				uint8_t* p = px + ((size_t) (oy + y) * w + ox + x) * 3;
				p[0] = on ? 8 : 170, p[1] = on ? 16 : 204, p[2] = on ? 74 : 170;
			}
		}
	}
	stbi_write_png(path, w, h, 3, px, w * 3);
	free(px);
}

int main(int argc, char** argv) {
	if (argc < 4) {
		fprintf(stderr, "usage: dc_probe CORE.so GAME.gdi OUTDIR [--frames N] [--mash F0,PERIOD] [--shots f1,f2,...] [--states F] [--compat] [--show] [-v]\n");
		return 2;
	}
	const char* corePath = argv[1];
	const char* game = argv[2];
	snprintf(outDir, sizeof outDir, "%s", argv[3]);
	mkdir(outDir, 0755);
	unsigned long frames = 1800, mashFrom = 0, mashPeriod = 0, statesAt = 0;
	const char* shots = NULL;
	const char* script = NULL;
	unsigned long every = 0;
	bool show = false;
	for (int i = 4; i < argc; ++i) {
		if (!strcmp(argv[i], "--frames") && i + 1 < argc) frames = strtoul(argv[++i], NULL, 10);
		else if (!strcmp(argv[i], "--mash") && i + 1 < argc) sscanf(argv[++i], "%lu,%lu", &mashFrom, &mashPeriod);
		else if (!strcmp(argv[i], "--shots") && i + 1 < argc) shots = argv[++i];
		else if (!strcmp(argv[i], "--script") && i + 1 < argc) script = argv[++i];
		else if (!strcmp(argv[i], "--every") && i + 1 < argc) every = strtoul(argv[++i], NULL, 10);
		else if (!strcmp(argv[i], "--states") && i + 1 < argc) statesAt = strtoul(argv[++i], NULL, 10);
		else if (!strcmp(argv[i], "--compat")) wantCompat = true;
		else if (!strcmp(argv[i], "--show")) show = true;
		else if (!strcmp(argv[i], "-v")) verbose = true;
	}

	/* ---- SDL's window and renderer, as ui.c's create_view */
	if (SDL_Init(SDL_INIT_VIDEO)) {
		fprintf(stderr, "SDL_Init: %s\n", SDL_GetError());
		return 1;
	}
	SDL_SetHint(SDL_HINT_RENDER_DRIVER, "opengl");
	SDL_Window* win = SDL_CreateWindow("dc_probe", SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED, 640, 480,
	                                   SDL_WINDOW_OPENGL | (show ? 0 : SDL_WINDOW_HIDDEN));
	SDL_Renderer* ren = win ? SDL_CreateRenderer(win, -1, SDL_RENDERER_ACCELERATED | SDL_RENDERER_TARGETTEXTURE) : NULL;
	if (!ren) {
		fprintf(stderr, "SDL: %s\n", SDL_GetError());
		return 1;
	}
	SDL_RendererInfo ri;
	SDL_GetRendererInfo(ren, &ri);
	SDL_GLContext sdlCtx = SDL_GL_GetCurrentContext();
	fprintf(stderr, "probe: SDL's renderer: %s, %s, %s\n", ri.name, (const char*) glGetString(GL_RENDERER), (const char*) glGetString(GL_VERSION));

	/* ---- the core */
	core.handle = dlopen(corePath, RTLD_NOW | RTLD_LOCAL);
	if (!core.handle) {
		fprintf(stderr, "probe: %s\n", dlerror());
		return 1;
	}
	SYM(set_environment);
	SYM(set_video_refresh);
	SYM(set_audio_sample);
	SYM(set_audio_sample_batch);
	SYM(set_input_poll);
	SYM(set_input_state);
	SYM(init);
	SYM(deinit);
	SYM(get_system_av_info);
	SYM(set_controller_port_device);
	SYM(run);
	SYM(serialize_size);
	SYM(serialize);
	SYM(unserialize);
	SYM(load_game);
	SYM(unload_game);
	SYM(get_memory_data);
	SYM(get_memory_size);
	*(void**) &core.vmu_screen = dlsym(core.handle, "retrods_vmu_screen");
	fprintf(stderr, "probe: retrods_vmu_screen %s\n", core.vmu_screen ? "found" : "missing (an unpatched core)");

	core.set_environment(env_cb);
	core.init();
	core.set_video_refresh(video_cb);
	core.set_audio_sample(audio_sample_cb);
	core.set_audio_sample_batch(audio_batch_cb);
	core.set_input_poll(input_poll_cb);
	core.set_input_state(input_state_cb);
	struct retro_game_info info = { .path = game };
	double t0 = now_ms();
	if (!core.load_game(&info)) {
		fprintf(stderr, "probe: the core couldn't load %s\n", game);
		return 1;
	}
	if (!hwAsked) {
		fprintf(stderr, "probe: the core never asked for hardware rendering\n");
		return 1;
	}
	struct retro_system_av_info av = { 0 };
	core.get_system_av_info(&av);
	fprintf(stderr, "probe: loaded in %.0f ms; %ux%u (max %ux%u), %.3f fps, %.0f Hz sound\n", now_ms() - t0, av.geometry.base_width,
	        av.geometry.base_height, av.geometry.max_width, av.geometry.max_height, av.timing.fps, av.timing.sample_rate);
	core.set_controller_port_device(0, RETRO_DEVICE_JOYPAD);
	optionsNew = true;

	/* ---- the game's picture: an SDL texture, like any other of ui.c's */
	int texW = (int) av.geometry.max_width, texH = (int) av.geometry.max_height;
	if (texW < 640) texW = 640;
	if (texH < 480) texH = 480;
	SDL_Texture* tex = SDL_CreateTexture(ren, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_TARGET, texW, texH);
	if (!tex) {
		fprintf(stderr, "SDL_CreateTexture: %s\n", SDL_GetError());
		return 1;
	}
	SDL_RenderFlush(ren);
	GLint texName = 0;
	SDL_GL_BindTexture(tex, NULL, NULL);
	glGetIntegerv(GL_TEXTURE_BINDING_2D, &texName);
	SDL_GL_UnbindTexture(tex);
	fprintf(stderr, "probe: the game's SDL texture is GL texture %d (%dx%d)\n", texName, texW, texH);

	/* ---- the core's own context, sharing SDL's textures */
	SDL_GL_SetAttribute(SDL_GL_SHARE_WITH_CURRENT_CONTEXT, 1);
	SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK,
	                    hw.context_type == RETRO_HW_CONTEXT_OPENGL_CORE ? SDL_GL_CONTEXT_PROFILE_CORE : SDL_GL_CONTEXT_PROFILE_COMPATIBILITY);
	SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, hw.version_major ? (int) hw.version_major : 3);
	SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, (int) hw.version_minor);
	SDL_GLContext coreCtx = SDL_GL_CreateContext(win);
	if (!coreCtx) {
		fprintf(stderr, "probe: no second context sharing SDL's: %s\n", SDL_GetError());
		return 1;
	}
	/* (SDL_GL_CreateContext leaves the new context current) */
	fprintf(stderr, "probe: the core's context: %s\n", (const char*) glGetString(GL_VERSION));
	GLuint depth = 0;
	glGenFramebuffers(1, &fbo);
	glBindFramebuffer(GL_FRAMEBUFFER, fbo);
	glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, (GLuint) texName, 0);
	glGenRenderbuffers(1, &depth);
	glBindRenderbuffer(GL_RENDERBUFFER, depth);
	glRenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH24_STENCIL8, texW, texH);
	glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_STENCIL_ATTACHMENT, GL_RENDERBUFFER, depth);
	GLenum st = glCheckFramebufferStatus(GL_FRAMEBUFFER);
	if (st != GL_FRAMEBUFFER_COMPLETE) {
		fprintf(stderr, "probe: the framebuffer over SDL's texture isn't complete (0x%x)\n", st);
		return 1;
	}
	glBindFramebuffer(GL_FRAMEBUFFER, 0);
	fprintf(stderr, "probe: a framebuffer in the core's context draws into SDL's texture: complete\n");
	hw.context_reset();

	/* ---- frames */
	size_t stateSize = core.serialize_size();
	uint8_t* stateA = malloc(stateSize);
	uint8_t* stateB = malloc(stateSize);
	uint8_t lastLcd[VMU_W * VMU_H];
	memset(lastLcd, 0xFF, sizeof lastLcd);
	uint64_t lastWrites = 0;
	unsigned long lcdChanges = 0, firstLcd = 0, lastChangeFrame = 0, minGap = 0;
	double runMs = 0, runMax = 0, switchMs = 0, drawMs = 0;
	unsigned long drawn = 0;
	char path[1300];
	snprintf(path, sizeof path, "%s/vmu-log.txt", outDir);
	FILE* vlog = fopen(path, "w");

	for (unsigned long f = 1; f <= frames; ++f) {
		keys = script_keys(script, f);
		if (mashPeriod && f >= mashFrom) {
			unsigned long k = (f - mashFrom) % mashPeriod;
			if (k < 4) keys |= 1u << RETRO_DEVICE_ID_JOYPAD_START;
			else if (k >= mashPeriod / 2 && k < mashPeriod / 2 + 4) keys |= 1u << RETRO_DEVICE_ID_JOYPAD_B; /* (the pad's A: libretro's B) */
		}

		double a = now_ms();
		SDL_GL_MakeCurrent(win, coreCtx);
		double b = now_ms();
		frameDrawn = false;
		core.run();
		glFlush(); /* what the core drew has to be on its way before SDL's context samples it */
		double c = now_ms();
		SDL_GL_MakeCurrent(win, sdlCtx);
		double d = now_ms();
		switchMs += (b - a) + (d - c);
		runMs += c - b;
		if (c - b > runMax && f > 60) runMax = c - b;
		if (frameDrawn) ++drawn;

		/* SDL draws the game's texture as it would any picture */
		SDL_SetRenderDrawColor(ren, 0, 0, 0, 255);
		SDL_RenderClear(ren);
		SDL_Rect src = { 0, 0, (int) frameW, (int) frameH };
		if (frameW) SDL_RenderCopyEx(ren, tex, &src, NULL, 0, NULL, SDL_FLIP_VERTICAL);
		if (in_list(shots, f) || (every && f % every == 0)) {
			uint8_t* px = malloc(640 * 480 * 4);
			if (!SDL_RenderReadPixels(ren, NULL, SDL_PIXELFORMAT_ABGR8888, px, 640 * 4)) {
				snprintf(path, sizeof path, "%s/game-%06lu.png", outDir, f);
				stbi_write_png(path, 640, 480, 4, px, 640 * 4);
			}
			free(px);
		}
		SDL_RenderPresent(ren);
		drawMs += now_ms() - d;

		/* the VMU's screen */
		if (core.vmu_screen) {
			uint64_t writes = 0;
			const uint8_t* lcd = core.vmu_screen(0, &writes);
			if (lcd && writes != lastWrites) {
				if (memcmp(lcd, lastLcd, sizeof lastLcd)) {
					++lcdChanges;
					if (!firstLcd) firstLcd = f;
					if (lastChangeFrame && (!minGap || f - lastChangeFrame < minGap)) minGap = f - lastChangeFrame;
					lastChangeFrame = f;
					memcpy(lastLcd, lcd, sizeof lastLcd);
					int at = -1;
					for (int i = 0; i < nSeen && at < 0; ++i) {
						if (!memcmp(seen[i], lcd, sizeof lastLcd)) at = i;
					}
					if (at < 0 && nSeen < SEEN_MAX) {
						at = nSeen;
						memcpy(seen[nSeen], lcd, sizeof lastLcd);
						seenFrame[nSeen++] = f;
						if (nSeen <= 200) {
							snprintf(path, sizeof path, "%s/vmu-%03d-f%06lu.png", outDir, at, f);
							write_vmu_png(path, lcd, 8);
						}
					}
					if (vlog) fprintf(vlog, "frame %lu: picture %d (write %llu)\n", f, at, (unsigned long long) writes);
				}
				lastWrites = writes;
			}
		}

		/* states: what run-ahead and rewind would pay */
		if (statesAt && f == statesAt) {
			SDL_GL_MakeCurrent(win, coreCtx);
			size_t n = core.serialize_size();
			double s0 = now_ms();
			bool ok1 = core.serialize(stateA, stateSize);
			double s1 = now_ms();
			core.run();
			double s2 = now_ms();
			bool ok2 = core.serialize(stateB, stateSize);
			double s3 = now_ms();
			size_t diff = 0;
			for (size_t i = 0; i < stateSize; ++i) diff += stateA[i] != stateB[i];
			bool ok3 = core.unserialize(stateA, stateSize);
			double s4 = now_ms();
			/* run-ahead's loop, 60 times: a state, a frame ahead, the state back */
			double ra0 = now_ms();
			int raOk = 0;
			for (int i = 0; i < 60; ++i) {
				core.run();
				bool ok = core.serialize(stateA, stateSize);
				core.run();
				ok = ok && core.unserialize(stateA, stateSize);
				raOk += ok;
			}
			double ra1 = now_ms();
			SDL_GL_MakeCurrent(win, sdlCtx);
			fprintf(stderr,
			        "probe: states at frame %lu: size the core gives %zu bytes (%.1f MB) (asked again: %zu); save %s %.1f ms, a frame %.1f ms, "
			        "save %s %.1f ms, load %s %.1f ms; %zu bytes (%.1f%%) differ a frame apart\n",
			        f, stateSize, stateSize / 1048576.0, n, ok1 ? "ok" : "FAILED", s1 - s0, s2 - s1, ok2 ? "ok" : "FAILED", s3 - s2,
			        ok3 ? "ok" : "FAILED", s4 - s3, diff, 100.0 * diff / stateSize);
			fprintf(stderr, "probe: run-ahead's loop (frame, state, frame ahead, state back) x60: %d ok, %.1f ms each (a plain frame so far: %.1f ms)\n",
			        raOk, (ra1 - ra0) / 60, runMs / f);
		}
		SDL_Event ev;
		while (SDL_PollEvent(&ev)) {
			if (ev.type == SDL_QUIT) frames = f;
		}
	}

	snprintf(path, sizeof path, "%s/vmu-sheet.png", outDir);
	write_sheet(path);
	if (vlog) {
		for (int i = 0; i < nSeen; ++i) fprintf(vlog, "picture %d first at frame %lu\n", i, seenFrame[i]);
		fclose(vlog);
	}
	fprintf(stderr,
	        "probe: %lu frames, %lu drawn by the core; retro_run %.2f ms a frame (longest after the first second %.1f); "
	        "switching contexts %.3f ms a frame; SDL's own draw and present %.2f ms; sound %lu frames\n",
	        frames, drawn, runMs / frames, runMax, switchMs / frames, drawMs / frames, audioFrames);
	fprintf(stderr, "probe: VMU: %llu writes by the game, %lu changes of picture, %d different pictures, the first at frame %lu, the closest two %lu frames apart\n",
	        (unsigned long long) lastWrites, lcdChanges, nSeen, firstLcd, minGap);
	size_t ramN = core.get_memory_size(RETRO_MEMORY_SYSTEM_RAM);
	{
		/* the same run twice: the same memory? (what a bug report's replay needs) */
		const uint8_t* ram = core.get_memory_data(RETRO_MEMORY_SYSTEM_RAM);
		uint64_t h = 1469598103934665603ull;
		for (size_t i = 0; ram && i < ramN; ++i) h = (h ^ ram[i]) * 1099511628211ull;
		fprintf(stderr, "probe: system RAM after %lu frames: hash %016llx\n", frames, (unsigned long long) h);
	}
	fprintf(stderr, "probe: system RAM through retro_get_memory: %zu bytes at %p; save RAM: %zu bytes\n", ramN, core.get_memory_data(RETRO_MEMORY_SYSTEM_RAM),
	        core.get_memory_size(RETRO_MEMORY_SAVE_RAM));

	SDL_GL_MakeCurrent(win, coreCtx);
	core.unload_game();
	if (hw.context_destroy) hw.context_destroy();
	core.deinit();
	SDL_GL_MakeCurrent(win, sdlCtx);
	SDL_GL_DeleteContext(coreCtx);
	SDL_DestroyTexture(tex);
	SDL_DestroyRenderer(ren);
	SDL_DestroyWindow(win);
	SDL_Quit();
	free(stateA);
	free(stateB);
	return 0;
}
