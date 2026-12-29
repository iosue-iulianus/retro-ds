#include "logo.h"
#include "emu.h"
#include "modules.h"
#include "paths.h"
#include "profiles.h"
#ifdef __ANDROID__
#include "android.h"
#endif

#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/resource.h>
#include <sys/stat.h>
#include <sys/syscall.h>
#include <unistd.h>

#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wall"
#pragma GCC diagnostic ignored "-Wextra"
#pragma GCC diagnostic ignored "-Wunused-function"
#define STB_IMAGE_WRITE_IMPLEMENTATION
#define STBIW_WINDOWS_UTF8 0
#include "stb_image_write.h"
#pragma GCC diagnostic pop

static volatile bool cancelAll;

/* The black round a logo, reached from the box's edge through black,
 * made transparent; black next to the logo (a pixel's outline) kept */
/* a logo drawn over a picture with dark outlines (SMW-13): what a fill
 * from the edges reaches over all but dark pixels is the picture behind it:
 * made black (a letter's hole keeps its bit of sky) */
static void cut_out(uint8_t* px, int w, int h) {
	uint8_t* bg = calloc((size_t) w * (size_t) h, 1);
	int* todo = malloc((size_t) w * (size_t) h * sizeof(int));
	int n = 0;
	if (!bg || !todo) {
		free(bg), free(todo);
		return;
	}
#define DARK(i) (px[(i) * 4] + px[(i) * 4 + 1] + px[(i) * 4 + 2] < 160)
	/* (each pixel marked as it's put on the list: on it once at most) */
#define SEED(i) do { int i_ = (i); if (!bg[i_] && !DARK(i_)) bg[i_] = 1, todo[n++] = i_; } while (0)
	for (int x = 0; x < w; ++x) {
		SEED(x);
		SEED((h - 1) * w + x);
	}
	for (int y = 0; y < h; ++y) {
		SEED(y * w);
		SEED(y * w + w - 1);
	}
	while (n) {
		int i = todo[--n];
		int x = i % w, y = i / w;
		if (x > 0) SEED(i - 1);
		if (x < w - 1) SEED(i + 1);
		if (y > 0) SEED(i - w);
		if (y < h - 1) SEED(i + w);
	}
#undef SEED
	/* (and what's left that's a speck on its own, under 30 pixels: a bit of
	 * the scenery cut off by the box, not a letter) */
	uint8_t* done = calloc((size_t) w * (size_t) h, 1);
	for (int i0 = 0; done && i0 < w * h; ++i0) {
		if (bg[i0] || done[i0]) continue;
		int head = 0, tail = 0;
		todo[tail++] = i0, done[i0] = 1;
		while (head < tail) {
			int i = todo[head++], x = i % w, y = i / w;
			int nb[4] = { x > 0 ? i - 1 : -1, x < w - 1 ? i + 1 : -1, y > 0 ? i - w : -1, y < h - 1 ? i + w : -1 };
			for (int d = 0; d < 4; ++d)
				if (nb[d] >= 0 && !bg[nb[d]] && !done[nb[d]]) done[nb[d]] = 1, todo[tail++] = nb[d];
		}
		if (tail < 30)
			for (int k = 0; k < tail; ++k) bg[todo[k]] = 1;
	}
	free(done);
	for (int i = 0; i < w * h; ++i)
		if (bg[i]) px[i * 4] = px[i * 4 + 1] = px[i * 4 + 2] = 0;
#undef DARK
	free(bg), free(todo);
}

/* After trim_black, what's left on its own at the picture's edge and small
 * (under 100 pixels): scenery the box cut through (Super Mario World: a
 * bush's top under the O of WORLD, joined to the rest by the black round it
 * until trim_black took that away). A letter is bigger, and the TM's away
 * from the edge. */
static void drop_edge_specks(uint8_t* px, int w, int h) {
	uint8_t* done = calloc((size_t) w * (size_t) h, 1);
	int* todo = malloc((size_t) w * (size_t) h * sizeof(int));
	for (int i0 = 0; done && todo && i0 < w * h; ++i0) {
		if (!px[i0 * 4 + 3] || done[i0]) continue;
		int head = 0, tail = 0;
		bool edge = false;
		todo[tail++] = i0, done[i0] = 1;
		while (head < tail) {
			int i = todo[head++], x = i % w, y = i / w;
			if (x == 0 || y == 0 || x == w - 1 || y == h - 1) edge = true;
			int nb[4] = { x > 0 ? i - 1 : -1, x < w - 1 ? i + 1 : -1, y > 0 ? i - w : -1, y < h - 1 ? i + w : -1 };
			for (int d = 0; d < 4; ++d)
				if (nb[d] >= 0 && px[nb[d] * 4 + 3] && !done[nb[d]]) done[nb[d]] = 1, todo[tail++] = nb[d];
		}
		if (edge && tail < 100)
			for (int k = 0; k < tail; ++k) px[todo[k] * 4 + 3] = 0;
	}
	free(done), free(todo);
}

/* (bg: the background's colour, 0xRRGGBB: black for most games) */
static void trim_black(uint8_t* rgba, int w, int h, uint32_t bg) {
	uint8_t* mark = calloc((size_t) w * h, 1);
	int* stack = malloc(sizeof(int) * (size_t) w * h);
	if (!mark || !stack) {
		free(mark), free(stack);
		return;
	}
	#define BLACK(i) (rgba[(i) * 4] == (bg >> 16 & 0xFF) && rgba[(i) * 4 + 1] == (bg >> 8 & 0xFF) && rgba[(i) * 4 + 2] == (bg & 0xFF))
	int n = 0;
	for (int x = 0; x < w; ++x) {
		int e[2] = { x, (h - 1) * w + x };
		for (int k = 0; k < 2; ++k) if (BLACK(e[k]) && !mark[e[k]]) mark[e[k]] = 1, stack[n++] = e[k];
	}
	for (int y = 0; y < h; ++y) {
		int e[2] = { y * w, y * w + w - 1 };
		for (int k = 0; k < 2; ++k) if (BLACK(e[k]) && !mark[e[k]]) mark[e[k]] = 1, stack[n++] = e[k];
	}
	while (n) {
		int i = stack[--n], x = i % w, y = i / w;
		const int nb[4][2] = { { x - 1, y }, { x + 1, y }, { x, y - 1 }, { x, y + 1 } };
		for (int k = 0; k < 4; ++k) {
			int nx = nb[k][0], ny = nb[k][1];
			if (nx < 0 || ny < 0 || nx >= w || ny >= h) continue;
			int j = ny * w + nx;
			if (!mark[j] && BLACK(j)) mark[j] = 1, stack[n++] = j;
		}
	}
	/* kept: black next to (a corner counts) a pixel that isn't black */
	for (int y = 0; y < h; ++y) {
		for (int x = 0; x < w; ++x) {
			int i = y * w + x;
			if (!mark[i]) continue;
			bool edge = false;
			for (int dy = -1; dy <= 1 && !edge; ++dy) {
				for (int dx = -1; dx <= 1; ++dx) {
					int nx = x + dx, ny = y + dy;
					if (nx >= 0 && ny >= 0 && nx < w && ny < h && !BLACK(ny * w + nx)) edge = true;
				}
			}
			if (!edge) rgba[i * 4 + 3] = 0;
		}
	}
	#undef BLACK
	free(mark), free(stack);
}

/* The logo's second picture (dropRects), the frame after the logo's */
static void logo_drop(Emu* e, const LogoSteps* lg, const char* gameCode, const char* outPng) {
	if (lg->dropPokeAddr) emu_write8(e, lg->dropPokeAddr, lg->dropPokeVal);
	emu_frame_blind(e, 0);
	if (lg->dropPokeAddr) emu_write8(e, lg->dropPokeAddr, lg->dropPokeVal);
	emu_frame(e, 0);
	int x0 = e->w, y0 = e->h, x1 = 0, y1 = 0;
	for (int r = 0; r < 4 && lg->dropRects[r][2] > 0; ++r) {
		const int* q = lg->dropRects[r];
		x0 = q[0] < x0 ? q[0] : x0, y0 = q[1] < y0 ? q[1] : y0, x1 = q[2] > x1 ? q[2] : x1, y1 = q[3] > y1 ? q[3] : y1;
	}
	x1 = x1 > e->w ? e->w : x1, y1 = y1 > e->h ? e->h : y1;
	int w = x1 - x0, h = y1 - y0;
	uint8_t* rgba = w > 0 && h > 0 ? calloc((size_t) w * h, 4) : NULL;
	if (!rgba) return;
	for (int y = y0; y < y1; ++y) {
		for (int x = x0; x < x1; ++x) {
			bool in = false;
			for (int r = 0; r < 4 && lg->dropRects[r][2] > 0 && !in; ++r) {
				const int* q = lg->dropRects[r];
				in = x >= q[0] && x < q[2] && y >= q[1] && y < q[3];
			}
			uint32_t c = e->fb[y * e->w + x];
			/* (the backdrop, the frame's corner's colour: clear; a flash can colour it) */
			if (!in || (c & 0xFFFFFF) == (e->fb[0] & 0xFFFFFF)) continue;
			uint8_t* o = &rgba[((y - y0) * w + x - x0) * 4];
			o[0] = c & 0xFF, o[1] = (c >> 8) & 0xFF, o[2] = (c >> 16) & 0xFF, o[3] = 255;
		}
	}
	char path[1100], tmp[1100];
	logo_drop_path(outPng, path, sizeof path);
	snprintf(tmp, sizeof tmp, "%s.tmp", path);
	bool ok = stbi_write_png(tmp, w, h, 4, rgba, w * 4) && rename(tmp, path) == 0;
	free(rgba);
	fprintf(stderr, "logo: %s's drop %dx%d at %d,%d -> %s\n", gameCode, w, h, x0, y0, ok ? path : "write failed");
}

void logo_drop_path(const char* logoPng, char* out, size_t n) {
	snprintf(out, n, "%s", logoPng);
	char* dot = strrchr(out, '.');
	if (dot && (size_t) (dot - out) + 10 < n) strcpy(dot, "-drop.png");
}

bool logo_blank(const uint8_t* rgba, int w, int h) {
	const uint8_t* first = NULL;
	for (int i = 0; i < w * h; ++i) {
		const uint8_t* p = &rgba[i * 4];
		if (!p[3]) continue;
		if (!first) first = p;
		else if (memcmp(p, first, 3)) return false;
	}
	return true;
}

/* The logo from the game's own title screen: the ROM booted on a silent
 * core and run to its title (its module's logo: wait, pressStart and wait2,
 * or its steps); the picture inside the logo's box is kept as a PNG. */
bool logo_extract(const char* romPath, const char* gameCode, const char* outPng) {
	const GameModule* m = module_own(NULL, gameCode);
	if (m && m->logo_picture) {
		/* (made its module's own way: SOTN-1, from the disc, no core needed; YI-13) */
		int w = 0, h = 0;
		const char* from = "";
		uint8_t* rgba = m->logo_picture(romPath, &w, &h, &cancelAll, &from);
		char tmp[1100];
		snprintf(tmp, sizeof(tmp), "%s.tmp", outPng);
		bool ok = rgba && stbi_write_png(tmp, w, h, 4, rgba, w * 4) && rename(tmp, outPng) == 0;
		free(rgba);
		fprintf(stderr, "logo: %s %dx%d %s -> %s\n", gameCode, w, h, from, ok ? outPng : "not made");
		return ok;
	}
	const LogoSteps* lg = m ? m->logo : NULL;
	if (!lg || (!lg->wait && !lg->steps[0].frames)) return false;
	Emu e = { 0 };
	if (!emu_open(&e, romPath, NULL, false)) return false;
	e.cancel = &cancelAll;
	if (lg->steps[0].frames) {
		for (const MacroStep* s = lg->steps; s < lg->steps + 24 && s->frames; ++s) {
			for (int f = 0; f < s->frames; ++f) emu_frame_blind(&e, s->keys);
		}
	} else {
		for (int f = 0; f < lg->wait; ++f) emu_frame_blind(&e, 0);
		if (lg->pressStart) {
			for (int f = 0; f < 4; ++f) emu_frame_blind(&e, K_START);
			for (int f = 0; f < lg->wait2; ++f) emu_frame_blind(&e, 0);
		}
	}
	if (lg->pokeAddr) {
		/* (the game copies it to the PPU at the next frame's start) */
		emu_write8(&e, lg->pokeAddr, lg->pokeVal);
		emu_frame_blind(&e, 0);
		emu_write8(&e, lg->pokeAddr, lg->pokeVal);
	}
	emu_frame(&e, 0); /* (drawn: the picture taken) */
	bool ok = false;
	if (!emu_cancelled(&e)) {
		int x0 = lg->minX, y0 = lg->minY;
		int x1 = lg->maxX > 0 ? lg->maxX : e.w, y1 = lg->maxY > 0 ? lg->maxY : e.h;
		x1 = x1 > e.w ? e.w : x1, y1 = y1 > e.h ? e.h : y1;
		int w = x1 - x0, h = y1 - y0;
		uint8_t* rgba = w > 0 && h > 0 ? malloc((size_t) w * h * 4) : NULL;
		for (int y = 0; rgba && y < h; ++y) {
			for (int x = 0; x < w; ++x) {
				uint32_t c = e.fb[(y0 + y) * e.w + x0 + x];
				uint8_t* o = &rgba[(y * w + x) * 4];
				o[0] = c & 0xFF, o[1] = (c >> 8) & 0xFF, o[2] = (c >> 16) & 0xFF, o[3] = 255;
			}
		}
		if (rgba && lg->cutOut) cut_out(rgba, w, h);
		if (rgba && lg->trimBlack) trim_black(rgba, w, h, lg->trimRgb);
		if (rgba && lg->cutOut && lg->trimBlack) drop_edge_specks(rgba, w, h);
		/* (a changed copy whose title isn't where the game's is, #208: no
		 * logo, so its name shows; a blank one kept would show as black) */
		bool none = rgba && logo_blank(rgba, w, h);
		if (none) free(rgba), rgba = NULL;
		char tmp[1100];
		snprintf(tmp, sizeof(tmp), "%s.tmp", outPng);
		ok = rgba && stbi_write_png(tmp, w, h, 4, rgba, w * 4) && rename(tmp, outPng) == 0;
		free(rgba);
		fprintf(stderr, "logo: %s %dx%d -> %s\n", gameCode, w, h, ok ? outPng : none ? "blank, not kept" : "write failed");
		if (ok && lg->dropRects[0][2] > 0) logo_drop(&e, lg, gameCode, outPng);
	}
	emu_close(&e);
	return ok;
}

/* ------------------------------------------------------------ queue */

typedef struct Job {
	char rom[1024], code[GAME_CODE_N], out[1024];
	bool urgent; /* runs while the queue's paused: the game being started or played */
	struct Job* next;
} Job;

static pthread_mutex_t qlock = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t qcond = PTHREAD_COND_INITIALIZER;
static Job* queue;
static bool running, stopping;
static pthread_t thread;
static volatile uint32_t generation;
static int pending, finished; /* jobs queued or running / done since the queue last went idle */
static bool paused; /* a game's playing: only urgent jobs run */
static char current[GAME_CODE_N]; /* the code of the job running, "" if none */

static bool exists(const char* p) {
	struct stat st;
	return stat(p, &st) == 0;
}

static void do_job(Job* j) {
	if (!exists(j->out)) {
		char folder[1024];
		snprintf(folder, sizeof(folder), "%s", j->out);
		char* slash = strrchr(folder, '/');
		if (slash) *slash = 0, mkdirs(folder);
		logo_extract(j->rom, j->code, j->out);
	}
	free(j);
	__atomic_add_fetch(&generation, 1, __ATOMIC_SEQ_CST);
}

static void* worker(void* arg) {
	(void) arg;
	/* background work: let the game (and its audio) have the CPU first */
	setpriority(PRIO_PROCESS, (id_t) syscall(SYS_gettid), 19);
#ifdef __ANDROID__
	android_pin_worker_thread("logo extraction");
#endif
	pthread_mutex_lock(&qlock);
	while (!stopping) {
		/* the first job, or while paused the first urgent one */
		Job** at = &queue;
		while (*at && paused && !(*at)->urgent) at = &(*at)->next;
		Job* j = *at;
		if (!j) {
			pthread_cond_wait(&qcond, &qlock);
			continue;
		}
		*at = j->next;
		snprintf(current, sizeof(current), "%s", j->code);
		pthread_mutex_unlock(&qlock);
		do_job(j);
		pthread_mutex_lock(&qlock);
		current[0] = 0;
		--pending;
		++finished;
		pthread_cond_broadcast(&qcond);
	}
	pthread_mutex_unlock(&qlock);
	return NULL;
}

/* Outputs already tried this run. A job that couldn't make its file (the
 * logo not found on the title screen, or the folder not writable) isn't
 * queued again until the next start: each finished job makes the game list
 * reload its logos, which asked for the missing one again, so one failure
 * looped for ever (and "Preparing games" counted up without end). */
static char (*tried)[1024];
static int nTried, capTried;

static bool tried_before(const char* out) {
	for (int i = 0; i < nTried; ++i) {
		if (!strcmp(tried[i], out)) return true;
	}
	if (nTried == capTried) {
		int cap = capTried ? capTried * 2 : 32;
		char (*t)[1024] = realloc(tried, sizeof(*tried) * cap);
		if (!t) return false;
		tried = t;
		capTried = cap;
	}
	snprintf(tried[nTried++], sizeof(*tried), "%s", out);
	return false;
}

static void enqueue(const char* romPath, const char* gameCode, const char* outPng) {
	pthread_mutex_lock(&qlock);
	for (Job* j = queue; j; j = j->next) {
		if (!strcmp(j->out, outPng)) {
			pthread_mutex_unlock(&qlock);
			return;
		}
	}
	if (tried_before(outPng)) {
		pthread_mutex_unlock(&qlock);
		return;
	}
	Job* j = calloc(1, sizeof(*j));
	snprintf(j->rom, sizeof(j->rom), "%s", romPath);
	snprintf(j->code, sizeof(j->code), "%s", gameCode);
	snprintf(j->out, sizeof(j->out), "%s", outPng);
	j->urgent = paused; /* (asked for by the game being played: its own logo) */
	if (!pending) finished = 0;
	++pending;
	Job** tail = &queue;
	if (j->urgent) {
		while (*tail && (*tail)->urgent) tail = &(*tail)->next; /* (after the other urgent ones) */
		j->next = *tail;
	} else {
		while (*tail) tail = &(*tail)->next;
	}
	*tail = j;
	/* (RETRODS_SYNC=1, regression tests: inline) */
	if (!running && !(getenv("RETRODS_SYNC") && atoi(getenv("RETRODS_SYNC")))) running = pthread_create(&thread, NULL, worker, NULL) == 0;
	if (!running) {
		/* no thread (RETRODS_SYNC, or it couldn't start): the work now */
		while (queue) {
			Job* q = queue;
			queue = q->next;
			do_job(q);
			--pending;
			++finished;
		}
		pthread_mutex_unlock(&qlock);
		return;
	}
	pthread_cond_signal(&qcond);
	pthread_mutex_unlock(&qlock);
}

void logo_request(const char* romPath, const char* gameCode, const char* outPng) {
	if (exists(outPng)) return;
	const GameModule* m = module_own(NULL, gameCode);
	const LogoSteps* lg = m ? m->logo : NULL;
	if (!(m && m->logo_picture) && (!lg || (!lg->wait && !lg->steps[0].frames))) return;
	enqueue(romPath, gameCode, outPng);
}

void logo_front(const char* gameCode, bool urgent) {
	pthread_mutex_lock(&qlock);
	Job *mine = NULL, **mineTail = &mine;
	for (Job** at = &queue; *at;) {
		Job* j = *at;
		if (!strcmp(j->code, gameCode)) {
			*at = j->next;
			j->next = NULL;
			j->urgent |= urgent;
			*mineTail = j, mineTail = &j->next;
		} else {
			at = &j->next;
		}
	}
	if (mine) {
		*mineTail = queue;
		queue = mine;
		pthread_cond_signal(&qcond);
	}
	pthread_mutex_unlock(&qlock);
}

bool logo_busy(const char* gameCode) {
	pthread_mutex_lock(&qlock);
	bool busy = (gameCode && !strcmp(current, gameCode)) || (!gameCode && current[0]);
	for (Job* j = queue; j && gameCode && !busy; j = j->next) busy = !strcmp(j->code, gameCode);
	pthread_mutex_unlock(&qlock);
	return busy;
}

void logo_pause(bool on) {
	pthread_mutex_lock(&qlock);
	paused = on;
	pthread_cond_signal(&qcond);
	pthread_mutex_unlock(&qlock);
}

void logo_progress(int* done, int* total) {
	pthread_mutex_lock(&qlock);
	*done = finished;
	*total = finished + pending;
	pthread_mutex_unlock(&qlock);
}

uint32_t logo_generation(void) {
	return __atomic_load_n(&generation, __ATOMIC_SEQ_CST);
}

void logo_shutdown(void) {
	cancelAll = true;
	pthread_mutex_lock(&qlock);
	stopping = true;
	while (queue) {
		Job* j = queue;
		queue = j->next;
		free(j);
	}
	pending = 0;
	pthread_cond_signal(&qcond);
	pthread_mutex_unlock(&qlock);
	if (running) pthread_join(thread, NULL);
	running = false;
}
