/* One play session: the emulator, pacing, input, states, the second
 * screens' hookup and the quick bar. The pause menu is pause_menu.c
 * (pause_menu.h: what the two share). */
#include "game.h"
#include "gamepage.h"
#include "icons.h"
#include "i18n.h"
#include "android.h"
#include "brand.h"
#include "consoles.h"
#include "disc.h"
#include "discset.h"
#include "emu.h"
#include "folders.h"
#include "mapcap.h"
#include "game_screens.h"
#include "pause_menu.h"
#include "sgdb.h"
#include <zlib.h>
#include "hotkeys.h"
#include "paths.h"
#include "vmusync_page.h"
#include "wipe.h"
#include "ui.h"
#include "bezel.h"
#include "sound.h"
#include "startvoice.h"
#include "blow.h"
#include "audiorate.h"
#include "haptics.h"
#include "ra.h"
#include "logo.h"
#include <ctype.h>
#include <dirent.h>
#include <strings.h>
#include <math.h>
#include "profiles.h"
#include "patch.h"
#include "cheats.h"
#include "clip.h"

#include <pthread.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <limits.h>
#include <sys/stat.h>
#include <sys/utsname.h>
#ifdef __ANDROID__
#include <sys/system_properties.h>
#endif
#ifdef __linux__
#include <sys/resource.h>
#include <sys/syscall.h>
#include <unistd.h>
#endif

/* Times the game thread was taken off its core (involuntary context
 * switches): another thread got it, so the frame ran late through no work
 * of ours. Linux only; 0 elsewhere. */
static long thread_preemptions(void) {
#if defined(__linux__) && defined(RUSAGE_THREAD)
	struct rusage ru;
	if (getrusage(RUSAGE_THREAD, &ru) == 0) return ru.ru_nivcsw;
#endif
	return 0;
}
static double thread_cpu_ms(void) {
	struct timespec t;
	if (clock_gettime(CLOCK_THREAD_CPUTIME_ID, &t) != 0) return 0;
	return t.tv_sec * 1000.0 + t.tv_nsec / 1e6;
}
/* CLOCK_MONOTONIC in seconds: the time the kernel log and the journal's
 * monotonic stamps use, so a stall can be matched with what the system did
 * (launch.sh logs both on ROCKNIX) */
static double mono_seconds(void) {
	struct timespec t;
	if (clock_gettime(CLOCK_MONOTONIC, &t) != 0) return 0;
	return t.tv_sec + t.tv_nsec / 1e9;
}
static int cpu_mhz(int cpu) {
#ifdef __linux__
	if (cpu < 0) return 0;
	char path[96];
	snprintf(path, sizeof(path), "/sys/devices/system/cpu/cpu%d/cpufreq/scaling_cur_freq", cpu);
	FILE* f = fopen(path, "r");
	long k = 0;
	if (f) {
		if (fscanf(f, "%ld", &k) != 1) k = 0;
		fclose(f);
	}
	return (int) (k / 1000);
#else
	(void) cpu;
	return 0;
#endif
}
static int current_cpu(void) {
#if defined(__linux__) && defined(SYS_getcpu)
	unsigned cpu = 0;
	return syscall(SYS_getcpu, &cpu, NULL, NULL) == 0 ? (int) cpu : -1;
#else
	return -1;
#endif
}

/* the game's frame rate, as the core gives it (an NTSC SNES: 60.0988) */
#define SNES_FPS_NTSC 60.0988
static double game_fps(void);
#define FF_MAX_RUNS 30 /* fast-forward at Max: at most this many frames a display frame */

Config* cfg;
Emu emu;
static double game_fps(void) {
	return emu.fps > 0 ? emu.fps : SNES_FPS_NTSC;
}

/* ------------------------------------------------- frame buffer (option)
 * With frame_buffer on, the next frame is emulated on this thread while the
 * game loop draws and shows the one before: a frame that runs long (the
 * game thread kept off the CPU for a few ms, common on Android) no longer
 * misses the screen's refresh, at the cost of one frame of input delay.
 * The worker only runs emu_frame; everything else that touches the core
 * (sound, RetroAchievements, map, probes, states, cheats, the menu) stays
 * on the game loop and runs while the worker is idle: the loop waits for
 * it at the top of each iteration and starts it again just before drawing. */
static struct {
	pthread_t thread;
	pthread_mutex_t lock;
	pthread_cond_t cond;
	bool started, busy, quit;
	uint32_t keys;
} ahead = { .lock = PTHREAD_MUTEX_INITIALIZER, .cond = PTHREAD_COND_INITIALIZER };
static bool aheadInFlight; /* the worker is emulating the next frame */
bool aheadReady;    /* it has: that frame is emulated but not yet used */
static uint32_t aheadFb[EMU_MAX_W * EMU_MAX_H]; /* the frame on screen, while the worker writes the next */

/* ---------------------------------------------------- run-ahead (option)
 * run_ahead N (#135; 1 or 2): each frame of play is the real frame, then N more
 * run with the same buttons and taken back (emu_frame_ahead). The game's
 * screen shows the last of those, so a press shows N frames sooner; the
 * core, emu.fb, the sound, and so every second screen, RetroAchievements,
 * the states, rewind's buffer, the bug log and the hidden copies' snapshots
 * are the real frame's, as with it off. Not while fast-forwarding or
 * rewinding. The frame buffer is off while run_ahead is set (the owner,
 * Dec 17, 2026: one adds a frame of delay, the other takes frames away;
 * both at once is work for nothing): frame_buffer_on. */
static bool frame_buffer_on(void) {
	return cfg->frameBuffer && cfg->runAhead <= 0;
}
#define RUN_AHEAD_MOST 2 /* (the owner, Dec 17, 2026: no game here needs a third) */
static bool ahead_hold(void);
/* A game the device can't run that far ahead at full speed: frames taken
 * off for this run (ahead_keep_up, below), the setting as it was. */
static int aheadCut;
static double aheadMs; /* what the last aheadTimed turns with run-ahead took to emulate, all told (the frames, RetroAchievements, the sound and a clip's) */
static int aheadTimed;
/* The whole of each turn with run-ahead, from its top to the next one's (#239):
 * what ahead_turn adds up, and the windows in a row that weren't held */
static double aheadTurnMs, aheadQueueMs;
static int aheadTurns, aheadLate;
static bool aheadOffSaid; /* the player told that a state didn't load back (#183) */
static int run_ahead_most(void) {
	if (emu_gpu(&emu)) return 0; /* (a state costs more than a frame: emu.h) */
	int n = (cfg->runAhead > RUN_AHEAD_MOST ? RUN_AHEAD_MOST : cfg->runAhead) - aheadCut;
	return n < 0 ? 0 : n;
}
/* While a hidden copy of the core is at work (a logo or a game's art being
 * made: Yoshi's Island's first start, half a minute on the Duo), nothing
 * runs ahead: the device is doing more than playing, and the game's speed
 * comes first (with run-ahead at 2 it ran at 44 frames a second there).
 * Said by ahead_keep_up, once a turn; only in a paced run (a test's
 * pictures mustn't depend on another thread's timing). */
static bool aheadWaits;
static int run_ahead(void) {
	int n = run_ahead_most();
	return n > 0 && !aheadWaits && !emu.aheadBroken && !ahead_hold() ? n : 0;
}
static void ahead_turns_forget(void) {
	aheadTurnMs = aheadQueueMs = 0, aheadTurns = aheadLate = 0;
}
/* One frame fewer from here on, and the player told. */
static void ahead_lower(const char* why) {
	++aheadCut;
	ahead_turns_forget();
	aheadMs = 0, aheadTimed = 0;
	int n = run_ahead_most();
	fprintf(stderr, "frame %llu: run-ahead %d %s: %d from here on (this run)\n", (unsigned long long) frameCount, n + 1, why, n);
	/* (what to do about it too: the owner, Dec 17, 2026. On the Duo the performance mode decides it) */
	if (n > 0) ui_osd_long("Run-ahead lowered to 1 frame: the game couldn't keep full speed with 2. Try a higher performance mode on your device.");
	else ui_osd_long("Run-ahead is off for now: the game couldn't keep full speed with it. Try a higher performance mode on your device.");
}
/* RETRODS_RUN_AHEAD_TURNS="17.2/25*5 16.7/75" (a case, #239): each five
 * seconds' turns taken as this long and the sound's queue as this full (ms),
 * *N for N of them, the last going on, paced or not. */
static bool ahead_turns_given(double* turnMs, double* queueMs) {
	static const char* at;
	static int left = -1;
	if (left < 0) at = getenv("RETRODS_RUN_AHEAD_TURNS"), left = 0;
	if (!at) return false;
	static double turn, queue;
	if (!left) {
		int n = 0, times = 1;
		if (sscanf(at, " %lf/%lf%n", &turn, &queue, &n) == 2) {
			at += n;
			if (*at == '*') times = (int) strtol(at + 1, (char**) &at, 10);
		}
		left = SDL_max(1, times);
	}
	--left;
	*turnMs = turn, *queueMs = queue;
	return true;
}
/* A turn with run-ahead is over: it took ms, all told, with queueMs of sound
 * waiting at its end (below 0: no sound) of the wantMs aimed at. Whatever
 * made it long counts here: a shader, a clip, a heavy second screen (#239).
 * Its parts can't be added up instead: the drawing's time has waiting for
 * the display in it, and Yoshi's Island at 2 with a clip added up to 16.3 ms
 * of 16.6 at full speed. What tells is the result, over 300 turns:
 *  - the game more than 1% slow. On the Duo it held 59.8 frames a second
 *    without a shader and 58.1 with CRT gdv-mini (Dec 24, 2026); and
 *  - the sound's queue under three quarters of what it aims at: 75 ms of
 *    64 there, against 25. A display that's only a little slower than it
 *    says is learnt by the sound (audiorate.h) and the queue stays full.
 *    (The queue running quite dry is too rare to go by: one window in five.)
 * Three such windows in a row, so one bad moment, which can fall across two,
 * lowers nothing. */
#define AHEAD_LATE_WINDOWS 3
static void ahead_turn(double ms, double frameMs, int queueMs, int wantMs) {
	aheadTurnMs += ms, aheadQueueMs += queueMs;
	if (++aheadTurns < 300) return;
	double turn = aheadTurnMs / aheadTurns, queue = aheadQueueMs / aheadTurns;
	aheadTurnMs = aheadQueueMs = 0, aheadTurns = 0;
	bool given = ahead_turns_given(&turn, &queue);
	bool late = turn > frameMs * 1.01 && (queue < 0 || queue < wantMs * 0.75);
	aheadLate = late ? aheadLate + 1 : 0;
	if (late || given) {
		fprintf(stderr, "frame %llu: run-ahead %d: %.2f ms a turn of %.2f, the sound's queue at %.0f ms of %d: %s\n", (unsigned long long) frameCount, run_ahead_most(), turn,
		        frameMs, queue, wantMs, late ? "full speed not held" : "held");
	}
	if (aheadLate < AHEAD_LATE_WINDOWS || run_ahead_most() <= 0 || getenv("RETRODS_RUN_AHEAD_KEEP")) return;
	char why[96];
	snprintf(why, sizeof why, "didn't hold full speed for %d windows of 5 s", aheadLate);
	ahead_lower(why);
}
/* Once a turn, between frames. Every five seconds of play with run-ahead:
 * if a turn's emulation (the frames, RetroAchievements, the sound, a
 * clip's sound) took longer on average than the frame has for it beside
 * the drawing, one frame fewer from here on, and the player told. The line is
 * 92% of the frame: on the Duo full speed held at 90% (Super Metroid at 2)
 * and not at 95% (Yoshi's Island at 1 beside its art run: 53 to 56 frames
 * a second, the sound breaking up). Not in a run that isn't paced. That's
 * the emulation alone; the whole turn is ahead_turn's, above. */
static void ahead_keep_up(double frameMs, bool paced) {
	static unsigned long hiddenAt;
	static int quiet = 1 << 20; /* turns since a hidden copy last ran a frame */
	unsigned long hidden = emu_hidden_frames();
	if (hidden != hiddenAt) hiddenAt = hidden, quiet = 0;
	else if (quiet < (1 << 20)) ++quiet;
	aheadWaits = paced && quiet < 30;
	if (aheadWaits) ahead_turns_forget(); /* (the windows in a row start again after it) */
	/* #183: a frame run ahead the core couldn't take back (emu_frame_ahead)
	 * ends run-ahead for the game; the player is told, as for the
	 * lowering below. SwanStation resets the console when it refuses one
	 * (its own states, since scripts/cores/swanstation-states.patch, it
	 * takes back) */
	if (emu.aheadBroken && run_ahead_most() > 0 && !aheadOffSaid) {
		aheadOffSaid = true;
		fprintf(stderr, "frame %llu: run-ahead off for this game: a state didn't load back\n", (unsigned long long) frameCount);
		if (emu.sys->id == SYS_PSX) ui_osd_long("Run-ahead is off until you open the game again: a frame couldn't be taken back, and the PlayStation restarted.");
		else ui_osd_long("Run-ahead is off until you open the game again: a frame couldn't be taken back.");
	}
	if (aheadTimed < 300) return;
	double ms = aheadMs / aheadTimed, most = frameMs * 0.92;
	aheadMs = 0, aheadTimed = 0;
	/* RETRODS_RUN_AHEAD_KEEP=1 (measuring: scripts/duo-run.sh --env): never stepped down, its time said */
	if (getenv("RETRODS_RUN_AHEAD_KEEP")) {
		if (run_ahead()) fprintf(stderr, "frame %llu: run-ahead %d: %.2f ms a frame of %.1f (kept)\n", (unsigned long long) frameCount, run_ahead(), ms, frameMs);
		return;
	}
	/* RETRODS_RUN_AHEAD_SLOW=1 (a case, #183): every five seconds taken as
	 * too slow, paced or not: the notices below at any screen's size */
	static int slow = -1;
	if (slow < 0) slow = getenv("RETRODS_RUN_AHEAD_SLOW") != NULL;
	if ((!slow && (!paced || ms <= most)) || run_ahead_most() <= 0) return;
	char why[64];
	snprintf(why, sizeof why, "took %.1f ms a frame of %.1f", ms, frameMs);
	ahead_lower(why);
}
/* the picture the game's screen shows: the one run ahead when the last
 * frame had one, else the real frame's */
static const uint32_t* game_picture(int* w, int* h) {
	if (emu.ahead > 0) {
		*w = emu.aheadW, *h = emu.aheadH;
		return emu.aheadFb;
	}
	*w = emu.w, *h = emu.h;
	return emu.fb;
}

bool debug; /* RETRODS_DEBUG (declared again below) */

/* One frame of the game with these keys (on the worker too, while the main
 * thread leaves the core alone). */
static uint32_t frameKeys; /* the GBA keys of the last frame run */
/* Bug reports (the quick bar's bug button): the keys of every frame run
 * and a state a second, kept for the last ~11 seconds, so a report can
 * hold the game from 10 seconds before and every key since. bugFrame
 * counts the frames run on the game's core (run_frame, on the worker
 * too); the states are taken between frames (bug_tick). Loading a state,
 * rewinding or restarting starts the log again (bug_reset). */
#define BUG_LOG 2048    /* frames of keys kept (a power of two) */
#define BUG_SNAPS 12    /* states kept */
#define BUG_EVERY 60    /* frames between them */
#define BUG_BACK 600    /* how far back a report goes: 10 seconds */
static uint64_t bugFrame, bugStart;
static uint16_t bugKeys[BUG_LOG];
static struct {
	void* st;
	size_t stN;     /* st's size: the game's state size when it was made (a later game's may be bigger) */
	uint64_t frame;
	bool have;
	uint64_t turn;  /* the loop turn it was taken in (bugTurn) */
	void* blob;     /* the second screen then (screen_blob), for the report's state */
	size_t blobN;
} bugSnap[BUG_SNAPS];
/* What the player did, for a report that plays back in the app itself
 * (tools/replay.py): by loop turn (one pass of the play loop: bugTurn), the
 * buttons as pressed (before the second screens add presses of their own:
 * a tap that presses the game's buttons is replayed as the tap) and every
 * touch as the loop took it, on either screen. */
#define BUG_TURNS 4096 /* loop turns kept (a power of two): over a minute */
#define BUG_PTRS 4096  /* touch events kept (a power of two) */
static uint64_t bugTurn, bugPtrN;
static struct {
	uint32_t btns;  /* the buttons down (bits by B_*) */
	uint64_t frame; /* bugFrame as the turn began: the frame it starts */
	bool menu;      /* RetroDS's menu was open */
} bugTurns[BUG_TURNS];
static struct {
	uint64_t turn;
	Pointer p;
} bugPtrs[BUG_PTRS];
static bool bugQuick;     /* a report asked for from outside (.capture "report"): made at the loop's top, no note */
static char bugShot[1500]; /* the report's picture of both screens, due at the next draw */

/* a loop turn begins: the buttons down in it. A stay in RetroDS's menu is
 * one turn, however long it lasts: the game stands still meanwhile, what's
 * pressed there isn't the game's, and a report made from the menu (its
 * System page's Submit a bug report) must still reach back to its state */
static void bug_turn(bool menu) {
	if (!(menu && bugTurns[bugTurn & (BUG_TURNS - 1)].menu)) ++bugTurn;
	uint32_t m = 0;
	for (int i = 0; i < B_COUNT; ++i)
		if (btnNow[i]) m |= 1u << i;
	bugTurns[bugTurn & (BUG_TURNS - 1)].btns = m;
	bugTurns[bugTurn & (BUG_TURNS - 1)].frame = bugFrame;
	bugTurns[bugTurn & (BUG_TURNS - 1)].menu = menu;
}
static void bug_pointer(const Pointer* p) {
	if (bugTurns[bugTurn & (BUG_TURNS - 1)].menu) return; /* (the menu's touches aren't the game's) */
	bugPtrs[bugPtrN & (BUG_PTRS - 1)].turn = bugTurn;
	bugPtrs[bugPtrN & (BUG_PTRS - 1)].p = *p;
	++bugPtrN;
}
uint64_t frameCount;
static bool gameFrozen; /* the game stopped for its module's page (SOTN-6: its menu's; reset each session) */

/* This session's module (modules.h): the game's own with what it leaves
 * NULL filled in from its system's default (module_session), or, when its
 * open() said no, its names over the default's hooks. Between sessions:
 * one with nothing in it, so a hook is never called without a game. */
static const GameModule gmNone;
static GameModule gmNow;
const GameModule* gm = &gmNone;
static const GameModule* gmDef = &gmNone; /* its system's default */
static bool gmOwn;                        /* its own second screen is up: its open() said yes */

static void run_frame(uint32_t keys, int runAhead) {
	frameKeys = keys;
	if (emu.sys && emu.sys->stick) {
		/* the pad's analog stick (the Dreamcast's): the left stick, as it is */
		int x = 0, y = 0;
		ui_left_stick(&x, &y);
		emu_set_stick(&emu, x, y);
	}
	bugKeys[bugFrame & (BUG_LOG - 1)] = keys & K_ALL;
	emu_frame_ahead(&emu, keys & K_ALL, runAhead); /* (the bug log's frames are the real ones) */
	++bugFrame;
}

/* Start the bug log again from here (the frames before belong to another moment). */
void bug_reset(void) {
	bugStart = bugFrame;
	for (int i = 0; i < BUG_SNAPS; ++i) bugSnap[i].have = false;
}

/* Between frames (the worker idle): a state a second for the bug log. */
static void* screen_blob(size_t* n, bool log);
static uint32_t fb_hash(void);
/* The game screen's scale as it's drawn: the player's, unless the module
 * says (a Dreamcast game shown wide, game_dc.c) */
static const char* game_scale(void) {
	return gm->scale ? gm->scale() : cfg->scale;
}

static void bug_tick(uint32_t nextKeys) {
	if (!emu.core) return;
	/* (a GPU core's state stops its emulation for some 20 ms, a dropped
	 * frame every time: none kept while playing; a report has its note,
	 * its pictures and the log) */
	if (emu_gpu(&emu)) return;
	/* (a PlayStation state is megabytes: two of them, ten seconds apart,
	 * so a report goes back ten to twenty seconds; the SNES's twelve, a
	 * second apart) */
	const bool big = emu.sys->id != SYS_SNES;
	const int snaps = big ? 2 : BUG_SNAPS;
	const uint64_t every = big ? BUG_BACK : BUG_EVERY;
	int oldest = 0;
	uint64_t newest = 0;
	bool any = false;
	for (int i = 0; i < snaps; ++i) {
		if (!bugSnap[i].have) {
			oldest = i;
			continue;
		}
		if (!any || bugSnap[i].frame > newest) newest = bugSnap[i].frame;
		any = true;
		if (bugSnap[oldest].have && bugSnap[i].frame < bugSnap[oldest].frame) oldest = i;
	}
	if (any && bugFrame < newest + every) return;
	if (any && bugFrame == newest) return;
	/* (sized for this game: the buffers outlive a game, and one closed for
	 * the list may have had smaller states. Yoshi's Island's after Super
	 * Mario World's were written 31 KB past their end: a crash on the Duo) */
	size_t need = emu_state_size(&emu);
	if (bugSnap[oldest].st && bugSnap[oldest].stN != need) {
		fprintf(stderr, "bug log: a state is now %zu bytes, not %zu: its buffer made again\n", need, bugSnap[oldest].stN);
		free(bugSnap[oldest].st);
		bugSnap[oldest].st = NULL;
	}
	if (!bugSnap[oldest].st) bugSnap[oldest].st = malloc(need), bugSnap[oldest].stN = need;
	if (!bugSnap[oldest].st) return;
	Uint64 t0 = SDL_GetPerformanceCounter();
	bugSnap[oldest].have = emu_state_save_live(&emu, nextKeys, bugSnap[oldest].st);
	bugSnap[oldest].frame = bugFrame;
	bugSnap[oldest].turn = bugTurn;
	free(bugSnap[oldest].blob);
	bugSnap[oldest].blob = screen_blob(&bugSnap[oldest].blobN, true);
	if (big) {
		/* (what the state costs the frame it's taken in: said the first few times) */
		static int said;
		if (said < 4) ++said, fprintf(stderr, "bug log: a %s state (%.1f MB) kept in %.1f ms\n", emu.sys->name, emu_state_size(&emu) / 1048576.0,
		                              (double) (SDL_GetPerformanceCounter() - t0) * 1000.0 / SDL_GetPerformanceFrequency());
	}
}

static void* ahead_worker(void* arg) {
	(void) arg;
#ifdef __ANDROID__
	int nice = android_raise_thread();
#else
	int nice = 0;
#endif
	fprintf(stderr, "frame buffer: emulation thread started%s\n", nice ? " (priority raised)" : "");
	pthread_mutex_lock(&ahead.lock);
	for (;;) {
		while (!ahead.busy && !ahead.quit) pthread_cond_wait(&ahead.cond, &ahead.lock);
		if (ahead.quit) break;
		uint32_t keys = ahead.keys;
		pthread_mutex_unlock(&ahead.lock);
		run_frame(keys, 0); /* (no run-ahead with the frame buffer: frame_buffer_on) */
		pthread_mutex_lock(&ahead.lock);
		ahead.busy = false;
		pthread_cond_broadcast(&ahead.cond);
	}
	pthread_mutex_unlock(&ahead.lock);
	return NULL;
}

/* false: no thread (emulate inline instead) */
static bool ahead_start(uint32_t keys) {
	pthread_mutex_lock(&ahead.lock);
	if (!ahead.started) {
		ahead.quit = false;
		ahead.started = pthread_create(&ahead.thread, NULL, ahead_worker, NULL) == 0;
	}
	bool ok = ahead.started;
	if (ok) {
		ahead.keys = keys;
		ahead.busy = true;
		pthread_cond_broadcast(&ahead.cond);
	}
	pthread_mutex_unlock(&ahead.lock);
	return ok;
}

/* Wait for the frame being emulated, if any (then the core is ours again). */
static void ahead_sync(void) {
	if (!aheadInFlight) return;
	pthread_mutex_lock(&ahead.lock);
	while (ahead.busy) pthread_cond_wait(&ahead.cond, &ahead.lock);
	pthread_mutex_unlock(&ahead.lock);
	aheadInFlight = false;
	aheadReady = true;
}

static void ahead_stop(void) {
	ahead_sync();
	aheadReady = false;
	pthread_mutex_lock(&ahead.lock);
	bool started = ahead.started;
	ahead.quit = true;
	pthread_cond_broadcast(&ahead.cond);
	pthread_mutex_unlock(&ahead.lock);
	if (started) pthread_join(ahead.thread, NULL);
	ahead.started = false;
}
static MapCapture* mc;

/* Run-ahead's holds (#135). Where RetroDS places something by the game's
 * picture (a cover that follows it, a piece carried from one screen onto
 * the other, the game's own menu shown on the second screen), the picture
 * and the frame it's placed from must be the same one, as with run-ahead
 * off: the game's screen shows the real frame for as long as that's up,
 * and no frame runs ahead. Each game says when; its page lists them. (A
 * cover that stands still needs none: Super Metroid's mini-map.) */
static bool ahead_hold(void) {
	if (nScreens != 2) return false; /* (one screen: nothing is placed by another) */
	return gm->ahead_hold && gm->ahead_hold();
}
static char subCode[GAME_CODE_N];          /* the game's code, which its module goes by */
/* The second screen is the module's from the start, the logo (or the game's
 * name) standing in: for a module that has it only beside the game
 * (logoBeside), not with one screen (#208). */
static bool logo_screen(void) {
	return gm->logoScreen && (nScreens > 1 || !gm->logoBeside);
}
/* what the ROM is, by its CRC32 (the log, bug reports) */
static const char* dump_text(char* buf, size_t n) {
	const char* name;
	switch (profile_dump(emu.gameCode, emu.romCrc, &name)) {
	case DUMP_TESTED: snprintf(buf, n, "CRC32 %08x, the dump RetroDS is tested on (%s)", emu.romCrc, name); break;
	case DUMP_OFFICIAL: snprintf(buf, n, "CRC32 %08x, an official dump RetroDS isn't tested on (%s)", emu.romCrc, name); break;
	case DUMP_MOD_TESTED: snprintf(buf, n, "CRC32 %08x, a mod RetroDS is tested on (%s)", emu.romCrc, name); break;
	case DUMP_MOD: snprintf(buf, n, "CRC32 %08x, a known mod RetroDS isn't tested on (%s)", emu.romCrc, name); break;
	case DUMP_MODIFIED:
		snprintf(buf, n, "CRC32 %08x, not a known dump of %s: modified (a patch or hack), trimmed or a bad dump", emu.romCrc,
		         emu.gameCode);
		break;
	default: snprintf(buf, n, "CRC32 %08x, not checked (no list of %s's dumps)", emu.romCrc, emu.gameCode); break;
	}
	/* a patch file beside the ROM (GEN-9): which, and what the file was before it */
	size_t l = strlen(buf);
	if (emu.patch == PATCH_APPLIED || emu.patch == PATCH_PARTIAL) {
		const char* fname = NULL;
		DumpKind fk = profile_dump(emu.gameCode, emu.fileCrc, &fname);
		snprintf(buf + l, n - l, "; patched as it started with %s, the ROM file itself CRC32 %08x (%s)", emu.patchName,
		         emu.fileCrc,
		         fk == DUMP_TESTED     ? "the tested dump"
		         : fk == DUMP_OFFICIAL ? "an official dump"
		         : fk == DUMP_MODIFIED ? "not a known dump"
		                               : "a known mod");
		l = strlen(buf);
		if (emu.patch == PATCH_PARTIAL)
			snprintf(buf + l, n - l, "; not applied: %s (made for another ROM, or for the ROM before the patches above it, or can't be read)",
			         emu.patchSkipped);
	} else if (emu.patch == PATCH_WRONG_ROM) {
		snprintf(buf + l, n - l, "; %s beside it was made for another ROM, not applied", emu.patchName);
	} else if (emu.patch == PATCH_UNREADABLE) {
		snprintf(buf + l, n - l, "; %s beside it can't be read, not applied", emu.patchName);
	}
	return buf;
}
GamePaths gp;

static SDL_Texture* gameTex[2];
/* The game's picture: texW x texH as the core draws it (made again when
 * that changes), shown as picW x picH: the SNES screen, 256 wide (hi-res
 * pictures are 512 wide) and 224 or 239 tall (interlaced ones twice that);
 * a PlayStation picture as wide as it's drawn (256, 320, 368), its 512 and
 * 640-wide ones (the same width on a television) and interlaced ones
 * halved. */
int texW, texH;
int picW = SNES_W, picH = SNES_H;
static void game_tex_fit(int w, int h) {
	if (w <= 0 || h <= 0 || (w == texW && h == texH && gameTex[0])) return;
	for (int i = 0; i < nViews; ++i) {
		if (gameTex[i]) SDL_DestroyTexture(gameTex[i]);
		gameTex[i] = SDL_CreateTexture(views[i].ren, SDL_PIXELFORMAT_ABGR8888, SDL_TEXTUREACCESS_STREAMING, w, h);
		if (gameTex[i]) SDL_SetTextureBlendMode(gameTex[i], SDL_BLENDMODE_NONE);
	}
	texW = w, texH = h;
	/* (the size it's shown at: its system's, modules.c; a Dreamcast game's, game_dc.c) */
	if (gm->picture) gm->picture(w, h, &picW, &picH);
	else picW = SNES_W, picH = h > 240 ? h / 2 : h;
	if (debug) fprintf(stderr, "frame %llu: picture %dx%d, shown as %dx%d\n", (unsigned long long) frameCount, w, h, picW, picH);
}
static SDL_Texture* mapTex[2];
SDL_Texture* logoTex[2];
/* the logo centred in a GBA-sized picture, so it's scaled (and gridded)
 * like the game; NULL for a user's high-resolution logo */
static SDL_Texture* logoCanvasTex[2];
/* user overlay PNGs: [0] top screen, [1] bottom (load_overlay) */
static SDL_Texture* overlayTex[2][2];
static int overlayW[2], overlayH[2];
char overlayMode[2][32];
/* RetroDS's own bezel (draw_bezel, bezel.c): [0] top screen, [1] bottom,
 * made again when anything it's drawn from changes */
static SDL_Texture* bezelTex[2][2];
static int bezelW[2], bezelH[2];
static char bezelKey[2][96];
int logoW, logoH;
static bool logoPixel;
static int logoSub = 1; /* logoTex's pixels per GBA pixel (LOGO_SUB: a scraped logo at full resolution) */
static bool logoProvisional; /* a scraped logo sized before the extracted one existed (GEN-11) */
static MapResult mapRes;
static int mapW = SNES_W, mapH = SNES_H;
int mapShownIdx = -1;
/* "Map Animations: Off" shows this composed still instead of mapRes.frames[] */
#define STILL_IDX MAP_MAX_FRAMES
static uint32_t* stillPx;        /* mapW * mapH */
static int stillW, stillH;
static bool stillValid;
/* The map button did nothing at the last attempt (A Link to the Past indoors
 * without a map): keep showing the last map, dimmed. */
static bool mapInactive;
/* the profile's logoIf probes match: the logo, the map picture and HUD kept */
static bool logoForced;
bool hudHide; /* the profile's hide rectangles are covered now (SM-6) */
/* SM-7, touch on the second screen's map: the view asked for (page 0 the
 * map, 1 the second page; the map scrolled dx, dy SNES pixels from where
 * the game centres it), and a drag under way (screen pixels) */
static int viewPage, viewDx, viewDy;
static bool mapDrag;
static int dragX0, dragY0, dragX, dragY;
static uint32_t movedKey;
static bool mapReupload; /* upload the shown map frame again (its window moved) */
static void map_reshow(void);
static bool stitch_on(void);
/* logoIf just stopped matching: the logo still, until the second screen has
 * a new picture to show (a HUD picture drawn, a map picture taken), at
 * most a second; not the last picture from before for a frame (SM4-11) */
static int logoHolding;
static void upload_map_frame(int idx);
static const uint32_t* map_px(int idx);
static bool logo_draw(uint32_t* px, int cw, int ch, int k, int top, int alpha);
static void logo_refresh(void);
static uint64_t mapAnimStart;
/* which of the map's frames shows now (they turn every frameStep frames
 * from mapAnimStart); never out of range, even with mapAnimStart ahead of
 * frameCount (it once came from the game played before: frames[-1]) */
static int map_anim_index(void) {
	if (mapRes.nFrames < 1 || frameCount < mapAnimStart) return 0;
	return (int) (((frameCount - mapAnimStart) / (uint64_t) SDL_max(1, mapRes.frameStep)) % (uint64_t) mapRes.nFrames);
}
static bool singleShowsMap;
static double fps, speedPct;
static Uint64 emuTicks, drawTicks; /* time spent emulating / drawing, for the 5 s report */

/* Slow frames (work over a frame's time): the worst each second, broken down,
 * logged on Android (where frame time is tight) or with RETRODS_DEBUG. */
typedef struct {
	double total, input, emulate, ra, map, draw, top, bottom;
	int redraws;

	unsigned long long frame;
	long preempted; /* times the thread was put off its core during the frame */
	int cpu, mhz;   /* where it ended, and that core's clock then */
	double cpuMs;   /* time the thread actually ran (the rest it waited) */
	double waitEmu, waitDraw; /* of the waiting: during emulation, during drawing */
	double audio;   /* of emulating: handing the sound to SDL (its lock is shared with the audio thread) */
} SlowFrame;
static SlowFrame slowWorst;
static int slowCount;

/* Stalls (issue #50): a loop iteration over STALL_MS from top to top, any
 * build, no RETRODS_DEBUG needed. Each part of the iteration is timed, the
 * wait before the frame and the sleep after it included (slow frames above
 * only see the work in between), so one line in a player's log says where
 * the time went. At most STALL_LINES lines per 5 s; the 5 s report counts
 * them all. */
#define STALL_MS 100
#define STALL_LINES 4
typedef struct {
	Uint64 top, synced, work, emu0, emu1, draw0, draw1, sleep0, end;
	double sleepWant;  /* s */
	double audio;      /* ms handing sound to SDL */
	double presentTop, presentBottom;
	double cpuMs;      /* the thread's CPU time at the top */
	long preempt;      /* its involuntary switches at the top */
	int queueMs;       /* the sound queue at the top */
	unsigned long long frame;
	int kept;          /* frames the keeper ran during the present */
	bool valid;
	bool ahead;        /* play with run-ahead, at the game's own pace: ahead_turn's */
} LoopMarks;
static LoopMarks loopCur;
static int stallCount, stallLogged;
static unsigned keptTotal; /* frames the keeper ran (the 5 s report) */
static double stallWorst;

static void slow_frame_note(SlowFrame f) {
	++slowCount;
	if (f.total > slowWorst.total) slowWorst = f;
}

/* The second screen's GPU work in the last second, for the slow frames'
 * line (A Link to the Past's map: what it sent to the GPU) */
MapWork mapWork;

/* A redraw of the map begins: the last one's count of pieces kept if the most */
void map_work_frame(void) {
	if (mapWork.drawn > mapWork.mostDrawn) mapWork.mostDrawn = mapWork.drawn;
	mapWork.drawn = 0;
}

static void slow_frame_report(bool debug) {
	char work[160] = "";
	if (mapWork.on) {
		snprintf(work, sizeof work, "; this second the map sent %d piece(s) (%d new texture(s), %d dropped), the dungeon map %d time(s), drew %d piece(s) at most a frame",
		         mapWork.uploads, mapWork.made, mapWork.dropped, mapWork.dungeon, mapWork.mostDrawn);
	}
	memset(&mapWork, 0, sizeof mapWork);
#ifndef __ANDROID__
	if (!debug) {
		slowCount = 0;
		slowWorst.total = 0;
		return;
	}
#endif
	if (!slowCount) return;
	const SlowFrame* w = &slowWorst;
	fprintf(stderr,
	        "slow frames: %d in the last second; worst (frame %llu) %.1f ms: input/menu %.1f, emulating %.1f (sound hand-off %.1f), "
	        "RetroAchievements %.1f, map %.1f, drawing %.1f (top screen %s %.1f, bottom %s %.1f); "
	        "ran %.1f ms of it (waited %.1f: %.1f while emulating, %.1f while drawing), preempted %ld time(s), on cpu %d at %d MHz%s\n",
	        slowCount, w->frame, w->total, w->input, w->emulate, w->audio, w->ra, w->map, w->draw,
	        w->redraws & 1 ? "redrawn" : "kept", w->top, w->redraws & 2 ? "redrawn" : "kept", w->bottom, w->cpuMs, w->total - w->cpuMs, w->waitEmu, w->waitDraw, w->preempted, w->cpu, w->mhz, work);
	slowCount = 0;
	slowWorst.total = 0;
}
bool debug;

static bool pacedFallback; /* Match Display Rate fell back to the game's rate (pacing_update) */
/* Buttons still held when the menu closes (or after a HOME combo) are kept
 * from the game until released, so e.g. the A that picked "Save state"
 * doesn't make Samus jump. */
static bool suppress[B_COUNT];
#define HELD(b) (btnNow[b] && !suppress[b])
/* the hotkeys (hotkeys.c): the hotkey button, each action's button or -1 */
static int hkMod = B_HOME;
static int hkBtn[HK_COUNT];

static void suppress_held(void) {
	for (int b = 0; b < B_COUNT; ++b) suppress[b] = btnNow[b];
}
/* ---------------------------------------------------------------- the quick bar
 *
 * Swiping up from the bottom of the touchscreen brings up a bar along its
 * bottom, over whatever it shows, without pausing: the time, the battery
 * and the frames a second, then icon buttons: Save State, Load State,
 * Settings (the pause menu), Bug Report (bug_report) and Close RetroDS
 * (tapped twice). In games with another button layout, Controls above.
 * Swiping down, the pause menu opening or 5 seconds untouched put it
 * away. Greys only, to sit over any game's colours. */
static bool barOpen;
float barShown;          /* 0 hidden .. 1 all the way up (sliding) */
static Uint32 barSince;         /* last touched */
static Uint32 barLitAt;         /* a button's action just done: it shows white a moment */
static int barLit = -1;
static Uint32 barExitArmed;     /* Close RetroDS tapped once (a second tap within 3 s closes) */
enum { G_NONE, G_TRACK, G_DONE, G_BTN, G_PIN };
static int barGesture = G_NONE;
static int barBtn = -1;         /* the button under the finger (G_BTN) */
static int barGX, barGY;        /* where the finger went down */
static bool barDownOpen;        /* the bar was up when it went down */
enum { BB_SAVE, BB_LOAD, BB_SETTINGS, BB_BUG, BB_EXIT, BB_COUNT };

static const SDL_Color G_BG = { 22, 22, 22, 238 }, G_EDGE = { 128, 128, 128, 255 }, G_BTN_C = { 60, 60, 60, 255 },
                       G_BTN_DOWN = { 120, 120, 120, 255 }, G_TEXT = { 236, 236, 236, 255 }, G_DIS = { 110, 110, 110, 255 },
                       G_LIT = { 255, 255, 255, 255 };

static const char* const icon_save[] = {
	"XXXXXXXXXXXXX...",
	"XX.XXXXXXX.XXX..",
	"XX.XXXXXXX.XXXX.",
	"XX.XXXX..X.XXXXX",
	"XX.XXXX..X.XXXXX",
	"XX.XXXXXXX.XXXXX",
	"XX.........XXXXX",
	"XXXXXXXXXXXXXXXX",
	"XXXXXXXXXXXXXXXX",
	"XX............XX",
	"XX............XX",
	"XX.XXXXXXXXXX.XX",
	"XX............XX",
	"XX.XXXXXXXXXX.XX",
	"XX............XX",
	"XXXXXXXXXXXXXXXX",
	NULL,
};
static const char* const icon_load[] = {
	"................",
	"XXXXXX..........",
	"XXXXXXX.........",
	"XX...XXXXXXXXX..",
	"XX..........XX..",
	"XX..........XX..",
	"XX..XXXXXXXXXXXX",
	"XX.XXXXXXXXXXXXX",
	"XX.XX........XX.",
	"XXXX........XX..",
	"XXX.........XX..",
	"XXX........XX...",
	"XXXXXXXXXXXXX...",
	"XXXXXXXXXXXX....",
	"................",
	"................",
	NULL,
};
static const char* const icon_gear[] = {
	"......XXXX......",
	"......XXXX......",
	"..XX.XXXXXX.XX..",
	"..XXXXXXXXXXXX..",
	"...XXXXXXXXXX...",
	"..XXXX....XXXX..",
	"XXXXX......XXXXX",
	"XXXXX......XXXXX",
	"XXXXX......XXXXX",
	"XXXXX......XXXXX",
	"..XXXX....XXXX..",
	"...XXXXXXXXXX...",
	"..XXXXXXXXXXXX..",
	"..XX.XXXXXX.XX..",
	"......XXXX......",
	"......XXXX......",
	NULL,
};
static const char* const icon_bug[] = {
	"..X.......X..",
	"...X.....X...",
	"....XXXXX....",
	"...XXXXXXX...",
	".............",
	"X..XXX.XXX..X",
	".X.XXX.XXX.X.",
	"..XXXX.XXXX..",
	"...XXX.XXX...",
	"XXXXXX.XXXXXX",
	"...XXX.XXX...",
	"..XXXX.XXXX..",
	".X.XXX.XXX.X.",
	"X...XX.XX...X",
	NULL,
};
static const char* const icon_exit[] = {
	"XXXXXXX.........",
	"X.....X.....XX..",
	"X.....X.....XX..",
	"X.....X.........",
	"X.....X....XXX..",
	"X.....X...XXXXX.",
	"X.....X..XX.XX.X",
	"X.....X....XX...",
	"X.....X....XXX..",
	"X.....X...XX.XX.",
	"X.....X..XX...XX",
	"X.....X.XX......",
	"X.....X.........",
	"X.....X.........",
	"X.....X.........",
	"XXXXXXX.........",
	NULL,
};

/* Top to bottom: in games with another button layout (profile
 * controls), the Controls picker, centred; the status row (time, battery,
 * FPS); the buttons, across the whole width. */
static int bar_status_h(int s) {
	return ui_px(s) * 14;
}
static int bar_buttons_h(int s) {
	return ui_px(s) * 22;
}
static int bar_pick_h(int s) {
	return 0;
}
/* under the buttons: a line for messages (State saved...) */
static int bar_msg_h(int s) {
	return ui_px(s) * 13;
}

static SDL_Rect bar_rect(int s) {
	SDL_Rect r = screens[s].rect;
	float px = ui_px(s);
	int m = px * 4, h = bar_pick_h(s) + bar_status_h(s) + bar_buttons_h(s) + bar_msg_h(s);
	int slide = (int) ((1.0f - barShown) * (h + m));
	return (SDL_Rect) { m, r.h - m - h + slide, r.w - m * 2, h };
}

/* the buttons: the bottom row, sharing its width */
static SDL_Rect bar_button(int s, int i) {
	SDL_Rect b = bar_rect(s);
	float px = ui_px(s);
	int in = px * 3, gap = px * 3, h = bar_buttons_h(s) - in;
	int x0 = b.x + in + (b.w - in * 2 + gap) * i / BB_COUNT, x1 = b.x + in + (b.w - in * 2 + gap) * (i + 1) / BB_COUNT - gap;
	return (SDL_Rect) { x0, b.y + bar_pick_h(s) + bar_status_h(s), x1 - x0, h };
}

/* the pin, a square in the top right corner */
static SDL_Rect bar_pin(int s) {
	SDL_Rect b = bar_rect(s);
	float px = ui_px(s);
	int in = px * 2, w = px * 10;
	return (SDL_Rect) { b.x + b.w - in - w, b.y + in, w, w };
}

/* the time, FPS and battery: three cells across the row above the buttons */
static SDL_Rect bar_cell(int s, int i) {
	SDL_Rect b = bar_rect(s);
	int x0 = b.x + b.w * i / 3, x1 = b.x + b.w * (i + 1) / 3;
	return (SDL_Rect) { x0, b.y + bar_pick_h(s), x1 - x0, bar_status_h(s) };
}

static int bar_button_at(int s, int x, int y) {
	SDL_Point pt = { x, y };
	for (int i = 0; i < BB_COUNT; ++i) {
		SDL_Rect r = bar_button(s, i);
		if (SDL_PointInRect(&pt, &r)) return i;
	}
	return -1;
}


static const char* const icon_pin[] = {
	"...XXXXXX...",
	"...XXXXXX...",
	"....XXXX....",
	"....XXXX....",
	"....XXXX....",
	"...XXXXXX...",
	"..XXXXXXXX..",
	"XXXXXXXXXXXX",
	".....XX.....",
	".....XX.....",
	".....XX.....",
	"......X.....",
	NULL,
};

void bar_close(void) {
	barOpen = false;
	barGesture = G_NONE;
	barExitArmed = 0;
}
/* The quick bar (GBA DS's, up with a swipe from the bottom edge) is off:
 * the owner found it ugly (Nov 24, 2026). A tap opens the pause menu, and so
 * does the quick menu hotkey (bar_toggle). The code stays, unreachable
 * while QUICK_BAR is 0. L3 opens nothing (#164: pressed by accident when
 * playing with the stick). */
#define QUICK_BAR 0
/* the quick menu hotkey: up, as with a swipe; again: down */
static void bar_toggle(void) {
	if (!QUICK_BAR) {
		open_menu();
		return;
	}
	if (barOpen) {
		bar_close();
		return;
	}
	barOpen = true;
	barSince = ui_clock_ms();
}

/* pixel art ('X' rows, NULL-ended), as big as fits size, centred on cx, cy */
static void draw_icon(int s, const char* const* art, int cx, int cy, int size, SDL_Color c) {
	int rows = 0, cols = (int) strlen(art[0]);
	while (art[rows]) ++rows;
	int n = SDL_max(rows, cols), u = SDL_max(1, (size + n / 2) / n); /* (rounded: on 640x480 screens 2 rather than 1) */
	int x0 = cx - cols * u / 2, y0 = cy - rows * u / 2;
	for (int y = 0; y < rows; ++y) {
		for (int x = 0; x < cols;) {
			if (art[y][x] != 'X') {
				++x;
				continue;
			}
			int e = x;
			while (e < cols && art[y][e] == 'X') ++e;
			ui_fill(s, (SDL_Rect) { x0 + x * u, y0 + y * u, (e - x) * u, u }, c);
			x = e;
		}
	}
}

/* The hint at a game's start, "Tap the screen to open the menu", at the
 * bottom of the touchscreen: it slides down and away 3 seconds in, or at the
 * first touch, or as the menu comes up (not with quick_bar_hint = 0). */
static int hintState;     /* 0 not yet shown, 1 up, 2 going */
static Uint32 hintSince;  /* its first frame */
static float hintShown;   /* 0 away .. 1 all the way up */

static void hint_dismiss(void) {
	if (hintState == 1) hintState = 2;
}

static void draw_hint(void) {
	if (hintState == 0) {
		if (!cfg->barHint) {
			hintState = 2;
			return;
		}
		hintState = 1, hintSince = ui_clock_ms(), hintShown = 1;
	}
	if (menuOpen) hintState = 2, hintShown = 0;
	if (hintState == 1 && (barOpen || ui_clock_ms() - hintSince >= 3000)) hintState = 2;
	if (hintState == 2) hintShown = SDL_max(0.0f, hintShown - 0.12f);
	if (hintShown <= 0) return;
	int s = ui_touch_screen();
	float px = ui_px(s);
	const char* text = tr(N_("Tap the screen to open the menu"));
	/* a glass capsule, as the Paused label and the game list's hints (the owner, Dec 7, 2026) */
	int cap = px * 6, tw = ui_font_width(TF_BOLD, cap, text);
	int padX = px * 9, m = px * 6;
	SDL_Rect r = screens[s].rect;
	while (tw + padX * 2 > r.w - m * 2 && cap > px * 4) tw = ui_font_width(TF_BOLD, --cap, text);
	int w = tw + padX * 2, h = cap * 3 + px * 2;
	int y = r.h - m - h + (int) ((1.0f - hintShown) * (h + m + 1));
	SDL_Rect b = { (r.w - w) / 2, y, w, h };
	ui_key(s, b, h / 2, KEY_PLAIN);
	SDL_Color ink = ui_theme_light() ? (SDL_Color) { 52, 54, 70, 255 } : C_TEXT;
	ui_font_text(s, TF_BOLD, r.w / 2, b.y + b.h / 2, cap, text, ink, 0);
}

/* While rewinding (L2): "Rewinding..." after a rewind sign (two arrows
 * pointing left) in a box like the hint's, larger, in the middle of the
 * second screen (with one screen, of the game screen); "Can't rewind
 * further" at the rewind buffer's start. While fast-forwarding (R2) the
 * same box says "Fast forwarding..." after two arrows pointing right. It
 * fades as rewinding or fast-forwarding stops. */
int game_screen(void);
static int rewindBox;       /* 0 none, 1 rewinding, 2 at the buffer's start (this frame) */
static bool ffBox;          /* fast-forwarding (this frame) */
static float rewindShown;   /* 0 .. 1 */
static bool rewindRight;    /* the sign shown points right (fast-forward) */
static const char* rewindText = N_("Rewinding...");

static void draw_rewind(void) {
	if (rewindBox) {
		rewindShown = 1;
		rewindRight = false;
		rewindText = rewindBox == 2 ? N_("Can't rewind further"): N_("Rewinding...");
	} else if (ffBox) {
		rewindShown = 1;
		rewindRight = true;
		rewindText = N_("Fast forwarding...");
	} else {
		rewindShown = SDL_max(0.0f, rewindShown - 0.15f);
	}
	if (rewindShown <= 0) return;
	int s = nScreens > 1 ? 1 - game_screen() : 0;
	float px = ui_px(s);
	int cap = px * 10, tw = ui_font_width(TF_BOLD, cap, rewindText);
	int padX = px * 8, padY = px * 6, ih = cap * 3 / 2, iw = ih, gap = px * 6;
	int w = padX + iw + gap + tw + padX, h = SDL_max(cap, ih) + padY * 2;
	SDL_Rect r = screens[s].rect;
	SDL_Rect b = { (r.w - w) / 2, (r.h - h) / 2, w, h };
	if (rewindShown < 0.35f) return; /* (a key doesn't fade: it goes) */
	SDL_Color fg = ui_key_ink();
	ui_key(s, b, px * 4, KEY_PLAIN);
	/* the sign: two triangles side by side, pointing left (rewind) or right (fast-forward) */
	int ix = b.x + padX, cy = b.y + b.h / 2, half = ih / 2, tri = iw / 2;
	for (int t = 0; t < 2; ++t) {
		int x0 = ix + t * tri;
		for (int i = 0; i < tri; ++i) {
			int hh = half * (i + 1) / tri;
			int x = rewindRight ? x0 + tri - 1 - i : x0 + i;
			ui_fill(s, (SDL_Rect) { x, cy - hh, 1, hh * 2 }, fg);
		}
	}
	ui_font_text(s, TF_BOLD, ix + iw + gap + tw / 2, cy, cap, rewindText, fg, 0);
}

static void draw_bar(void) {
	barShown = barOpen ? SDL_min(1.0f, barShown + 0.25f) : SDL_max(0.0f, barShown - 0.25f);
	if (barShown <= 0) return;
	if (barExitArmed && ui_clock_ms() - barExitArmed > 3000) barExitArmed = 0;
	int s = ui_touch_screen();
	float px = ui_px(s);
	SDL_Rect b = bar_rect(s);
	ui_fill_round(s, (SDL_Rect) { b.x - 1, b.y - 1, b.w + 2, b.h + 2 }, G_EDGE, px * 4 + 1);
	ui_fill_round(s, b, G_BG, px * 4);
	int cap = px * 6;
	char buf[3][24] = { "", "", "" };
	time_t now = time(NULL);
	struct tm tm;
	if (localtime_r(&now, &tm)) snprintf(buf[0], sizeof(buf[0]), "%02d:%02d", tm.tm_hour, tm.tm_min);
	int pct = battery_percent();
	if (fps > 0) snprintf(buf[1], sizeof(buf[1]), "%.1f FPS", fps);
	else snprintf(buf[1], sizeof(buf[1]), "\u2014 FPS"); /* (the first second) */
	if (pct >= 0) snprintf(buf[2], sizeof(buf[2]), "%d%%", pct);
	else snprintf(buf[2], sizeof(buf[2]), "\u2014"); /* (no battery found) */
	for (int i = 0; i < 3; ++i) {
		SDL_Rect c = bar_cell(s, i);
		int w = ui_font_width(TF_BOLD, cap, buf[i]), fc = w > c.w - px * 2 ? cap * (c.w - px * 2) / SDL_max(1, w) : cap;
		ui_font_text(s, TF_BOLD, c.x + c.w / 2, c.y + c.h / 2, fc, buf[i], G_TEXT, 0);
	}
	static const char* const* const art[BB_COUNT] = { icon_save, icon_load, icon_gear, icon_bug, icon_exit };
	bool lit = barLit >= 0 && ui_clock_ms() - barLitAt < 1500;
	for (int i = 0; i < BB_COUNT; ++i) {
		SDL_Rect r = bar_button(s, i);
		bool down = barGesture == G_BTN && barBtn == i;
		bool armed = i == BB_EXIT && barExitArmed;
		bool en = i != BB_LOAD || file_exists(gp.quick);
		bool done = lit && barLit == i; /* (just saved, loaded or reported) */
		ui_fill_round(s, r, down || armed || done ? G_BTN_DOWN : G_BTN_C, px * 3);
		draw_icon(s, art[i], r.x + r.w / 2, r.y + r.h / 2, r.h * 7 / 10, !en ? G_DIS : done || armed ? G_LIT : G_TEXT);
	}
	/* the pin: grey, or white while pinned */
	SDL_Rect pin = bar_pin(s);
	ui_fill_round(s, pin, cfg->barPinned ? G_BTN_DOWN : G_BTN_C, px * 2);
	draw_icon(s, icon_pin, pin.x + pin.w / 2, pin.y + pin.h / 2, pin.h * 7 / 10, cfg->barPinned ? G_LIT : G_DIS);
	/* messages (the OSD's, while the bar covers where it's drawn) */
	const char* msg = ui_osd_text();
	if (msg) {
		SDL_Rect last = bar_button(s, 0);
		int my = last.y + last.h + bar_msg_h(s) / 2, mc = px * 5;
		int w = ui_font_width(TF_BOLD, mc, msg);
		if (w > b.w - px * 8) mc = mc * (b.w - px * 8) / SDL_max(1, w);
		ui_font_text(s, TF_BOLD, b.x + b.w / 2, my, mc, msg, G_TEXT, 0);
	}
}

/* Display > Shader: the label and the note under the buttons, by SH_* */
static const char* const shaderLabels[SH_COUNT] = {
	N_("Shader: Off"), N_("Shader: LCD Grid"), N_("Shader: Basic scanlines"), N_("Shader: Soft Cells"),
	N_("Shader: Subpixels (Light)"), N_("Shader: Subpixels"), N_("Shader: Subpixels (Strong)"),
	N_("Shader: CRT gdv-mini"), N_("Shader: CRT pi"), N_("Shader: CRT zfast"),
};
static const char* shader_label(int sh) {
	return shaderLabels[sh >= 0 && sh < SH_COUNT ? sh : 0];
}
/* Display > LCD Ghosting: the game's last frame (as the emulator drew it),
 * to show each frame half and half with it */
static uint32_t ghostPrev[EMU_MAX_W * EMU_MAX_H], ghostOut[EMU_MAX_W * EMU_MAX_H];
static bool ghostHave;
static int ghostW, ghostH;
static uint64_t ghostFrame;
static const uint32_t* ghost_frame(const uint32_t* fb, int w, int h) {
	if (ghostHave && frameCount == ghostFrame && w == ghostW && h == ghostH) return ghostOut; /* (the same frame drawn again) */
	if (!ghostHave || w != ghostW || h != ghostH) {
		memcpy(ghostPrev, fb, (size_t) w * h * sizeof(uint32_t));
		ghostHave = true, ghostW = w, ghostH = h;
	}
	/* half this frame, half the one before: a sprite the game flickers
	 * every other frame shows half see-through, as on a slow LCD */
	for (int i = 0; i < w * h; ++i) {
		uint32_t a = fb[i], b = ghostPrev[i];
		ghostOut[i] = (a | b) - (((a ^ b) & 0xFEFEFEFEu) >> 1); /* the rounded-up average of each byte */
		ghostPrev[i] = a;
	}
	ghostFrame = frameCount;
	return ghostOut;
}

/* RRGGBB to 0xRRGGBB */
uint32_t hex_rgb(const char* h) {
	return (uint32_t) strtoul(h, NULL, 16) & 0xFFFFFF;
}

/* ---------------------------------------------------------------- face buttons
 *
 * GEN-10: what each button gives the game, by its place on the pad (right,
 * bottom, top, left, the shoulders, the D-pad): one of the RetroPad's
 * buttons (a Super Nintendo's A, B, X, Y, L, R; a PlayStation's circle,
 * cross, triangle, square, L1, R1, L2, R2), Start, Select, Turbo or
 * nothing. Controls > the button rows (button_right ... in retrods.cfg, for
 * this game or for all games); with none chosen, the pad's own layout.
 * Before v1.5.4 a game's choices were kept in <game>.buttons: read once into
 * the game's own settings (fb_load). Only the game's keys change: RetroDS's
 * own screens keep B_A / B_B. L2 and R2 are the game's only where they
 * aren't rewind and fast forward (the PlayStation's). */
enum { FB_RIGHT, FB_BOTTOM, FB_TOP, FB_LEFT, FB_FACES, FB_L = FB_FACES, FB_R, FB_UP, FB_DOWN, FB_PADLEFT, FB_PADRIGHT, FB_L2, FB_R2, FB_COUNT };
enum { FG_A, FG_B, FG_X, FG_Y, FG_L, FG_R, FG_L2, FG_R2, FG_UP, FG_DOWN, FG_LEFT, FG_RIGHT, FG_START, FG_SELECT, FG_TURBO_A, FG_TURBO_B, FG_NONE, FG_COUNT };
static const char* const fbNames[FB_COUNT] = { "right", "bottom", "top", "left", "l", "r", "dpad_up", "dpad_down", "dpad_left", "dpad_right", "l2", "r2" };
static const char* const fgNames[FG_COUNT] = { "a", "b", "x", "y", "l", "r", "l2", "r2", "up", "down", "left", "right", "start", "select", "turbo_a", "turbo_b", "none" };
static const char* const fgLabels[FG_COUNT] = { "A", "B", "X", "Y", "L", "R", "L2", "R2", "Up", "Down", "Left", "Right", "Start", "Select", "Turbo A", "Turbo B", "Nothing" };
static int fbMap[FB_COUNT]; /* each button's FG_ */
static bool fbSet;          /* a choice in force (else the pad's own) */

/* from the settings in force (called again whenever one changes) */
static void fb_default(void) {
	/* the pad's own layout by place: A right, B bottom, X top, Y left */
	fbMap[FB_RIGHT] = FG_A, fbMap[FB_BOTTOM] = FG_B, fbMap[FB_TOP] = FG_X, fbMap[FB_LEFT] = FG_Y;
	fbMap[FB_L] = FG_L, fbMap[FB_R] = FG_R, fbMap[FB_UP] = FG_UP, fbMap[FB_DOWN] = FG_DOWN, fbMap[FB_PADLEFT] = FG_LEFT, fbMap[FB_PADRIGHT] = FG_RIGHT;
	fbMap[FB_L2] = FG_L2, fbMap[FB_R2] = FG_R2;
	fbSet = false;
	_Static_assert(FB_COUNT == FACE_BUTTONS, "faceBtn holds one choice per button");
	for (int i = 0; i < FB_COUNT; ++i)
		for (int j = 0; j < FG_COUNT && cfg->faceBtn[i][0]; ++j)
			if (!strcmp(cfg->faceBtn[i], fgNames[j])) fbMap[i] = j, fbSet = true;
}

/* "right GBA A, bottom GBA B, ..." for the log and bug reports */
static const char* fb_describe(void) {
	static char s[320];
	s[0] = 0;
	for (int i = 0; i < FB_COUNT; ++i)
		snprintf(s + strlen(s), sizeof(s) - strlen(s), "%s%s %s", i ? ", " : "", fbNames[i], fgLabels[fbMap[i]]);
	return s;
}

static void fb_load(void) {
	/* a game's <game>.buttons from before v1.5.4: moved into its own settings */
	char old[1400];
	snprintf(old, sizeof(old), "%s/%s.buttons", cfg->stateDir, gp.base);
	FILE* f = fopen(old, "r");
	if (f) {
		char k[16], v[16], lines[FB_COUNT][2][24];
		const char* kv[FB_COUNT][2];
		int n = 0;
		while (fscanf(f, "%15s %15s", k, v) == 2 && n < FB_COUNT) {
			for (int i = 0; i < FB_COUNT; ++i) {
				if (strcmp(k, fbNames[i])) continue;
				snprintf(lines[n][0], 24, "button_%s", fbNames[i]);
				snprintf(lines[n][1], 24, "%s", v);
				kv[n][0] = lines[n][0], kv[n][1] = lines[n][1];
				++n;
			}
		}
		fclose(f);
		if (n) {
			config_kv_update(gp.settings, "# this game's own settings: they win over the ones for all games", n, kv);
			config_load_game_file(cfg, gp.settings); /* (put over the settings now) */
			fprintf(stderr, "buttons: %s.buttons moved into %s\n", gp.base, gp.settings);
		}
		remove(old);
		game_keys_reload();
	}
	fb_default();
	if (fbSet) fprintf(stderr, "buttons: %s\n", fb_describe());
}

/* the SNES keys the buttons give the game */
static uint32_t fb_keys(bool faces) {
	static const uint32_t key[FG_COUNT] = { K_A, K_B, K_X, K_Y, K_L, K_R, K_L2, K_R2, K_UP, K_DOWN, K_LEFT, K_RIGHT, K_START, K_SELECT, K_A, K_B, 0 };
	/* Turbo A / B (#55): the key goes down and up turbo_rate times a second (60 frames a second) */
	int period = SDL_clamp(60 / SDL_max(1, cfg->turboRate), 2, 12);
	bool turboOn = (frameCount % (uint64_t) period) < (uint64_t) (period / 2);
	static const int phys[FB_COUNT] = { B_A, B_B, B_X, B_Y, B_L, B_R, B_UP, B_DOWN, B_LEFT, B_RIGHT, B_L2, B_R2 };
	uint32_t keys = 0;
	/* faces only, or the shoulders and the D-pad (only = false) */
	for (int i = faces ? 0 : FB_FACES; i < (faces ? FB_FACES : FB_COUNT); ++i) {
		if ((i == FB_L2 || i == FB_R2) && emu.sys->rewindKeys) continue; /* (rewind and fast forward's) */
		if (HELD(phys[i]) && (fbMap[i] != FG_TURBO_A && fbMap[i] != FG_TURBO_B ? true : turboOn)) keys |= key[fbMap[i]];
	}
	return keys;
}

/* ---------------------------------------------------------------- helpers */

/* Renders the current frame again without these sprites (on top of the
 * ones already hidden: `kept`, put back afterwards) into out, then puts the
 * game back exactly as it was (state, picture, sound). */

static bool frame_is_dark(const uint32_t* fb);

int stbi_write_png(char const* filename, int w, int h, int comp, const void* data, int stride_in_bytes);

int game_screen(void);

/* The part of the game's picture a state's picture shows: all of it, or the
 * middle 4:3 of a wide one (Flycast's widescreen adds to the sides and leaves
 * the game's own counters in the middle; the menus' frames are 4:3). */
void state_picture_part(int* x, int* w) {
	*w = emu.aspect > 1.4 ? (int) lround(emu.w * (4.0 / 3) / emu.aspect) : emu.w;
	*x = (emu.w - *w) / 2;
}

static void save_thumbs(void) {
	int x, w;
	state_picture_part(&x, &w);
	SDL_Surface* s = SDL_CreateRGBSurfaceWithFormatFrom(emu.fb + x, w, emu.h, 32, emu.w * 4, SDL_PIXELFORMAT_XBGR8888);
	if (s) {
		SDL_SaveBMP(s, gp.thumb);
		SDL_FreeSurface(s);
	}
	const uint32_t* still = stillValid ? stillPx : mapRes.frames[0];
	if (mapShownIdx >= 0 && still) {
		s = SDL_CreateRGBSurfaceWithFormatFrom((void*) still, mapW, mapH, 32, mapW * 4, SDL_PIXELFORMAT_XBGR8888);
		if (s) {
			SDL_SaveBMP(s, gp.mapThumb);
			SDL_FreeSurface(s);
		}
	}
}

static void map_show_new(bool fresh);

/* The second screen kept with save states (inside the state file: emu.c
 * emu_state_file_*_extra): what it holds that the loaded game can't give
 * back at once. A block "GDS2", version, the game's code, then sections
 * (a 4-letter tag, a size, the data):
 *   MAP  the map or status pictures shown (w, h, frames, step, frames' pixels)
 *   TITL the level name kept above the HUD (Super Mario Advance 2)
 *   CARD the title card taken (Sonic Advance)
 * Put back at the next frame after the load (screen_restore_apply), where
 * the game's code is the same; anything else of the second screen comes
 * back from the loaded game as usual. A section nothing reads is passed
 * over (blob_find): SNAP, a screen copied to the second screen, was GBA
 * DS's and is no longer written or read (issue #14); a state that holds
 * one loads as any other. */
void blob_add(Blob* b, const void* d, size_t n) {
	if (b->n + n > b->cap) {
		size_t c = SDL_max(b->cap * 2, b->n + n + 4096);
		uint8_t* q = realloc(b->p, c);
		if (!q) return;
		b->p = q, b->cap = c;
	}
	memcpy(b->p + b->n, d, n), b->n += n;
}
void blob_u32(Blob* b, uint32_t v) { blob_add(b, &v, 4); }
void blob_section(Blob* b, const char* tag, const void* d, size_t n) {
	blob_add(b, tag, 4), blob_u32(b, (uint32_t) n), blob_add(b, d, n);
}
/* (A Link to the Past's seen record in states: game_alttp.c) */

/* The second screen's block in a state: "SDS2", version 1, the game's
 * 8-character code, then tagged sections (blob_find) */
#define SCREEN_BLOB_HEAD 16
static void* screen_blob(size_t* n, bool log) {
	Blob b = { .log = log };
	blob_add(&b, "SDS2", 4), blob_u32(&b, 1), blob_add(&b, subCode, 8);
	if (mapShownIdx >= 0 && mapRes.ok && mapRes.frames[0] && mapRes.nFrames > 0 && mapRes.w > 0 && mapRes.h > 0) {
		Blob m = { 0 };
		size_t px = (size_t) mapRes.w * mapRes.h * 4;
		blob_u32(&m, (uint32_t) mapRes.w), blob_u32(&m, (uint32_t) mapRes.h), blob_u32(&m, (uint32_t) mapRes.nFrames), blob_u32(&m, (uint32_t) mapRes.frameStep);
		for (int i = 0; i < mapRes.nFrames; ++i) blob_add(&m, mapRes.frames[i], px);
		if (m.p) blob_section(&b, "MAP ", m.p, m.n);
		free(m.p);
	}
	if (gm->state_save) gm->state_save(&b);
	*n = b.n;
	return b.p;
}
/* a slot or the automatic state in RetroArch's folder (shared with it: issue #39) */
static bool state_is_retroarch(const char* path) {
	size_t n = strlen(gp.raDir);
	return n && !strncmp(path, gp.raDir, n) && path[n] == '/';
}
/* RetroArch's thumbnail beside a state (<state>.png, for its menu): the
 * game's picture as it is now, as the core drew it */
static void state_thumbnail(const char* path) {
	size_t n = (size_t) emu.w * emu.h;
	uint8_t* px = malloc(n * 4);
	if (!px) return;
	memcpy(px, emu.fb, n * 4); /* (bytes R, G, B, X) */
	for (size_t i = 0; i < n; ++i) px[i * 4 + 3] = 255;
	char png[1100], tmp[1110];
	snprintf(png, sizeof(png), "%s.png", path);
	snprintf(tmp, sizeof(tmp), "%s.tmp.png", path);
	if (!stbi_write_png(tmp, emu.w, emu.h, 4, px, emu.w * 4) || rename(tmp, png) != 0) {
		remove(tmp);
		fprintf(stderr, "save state: no thumbnail %s\n", png);
	}
	free(px);
}
static bool state_file_save(const char* path) {
	size_t n;
	emu_disc_settle(&emu); /* (#259: not with the drive open) */
	void* blob = screen_blob(&n, false);
	bool ra = state_is_retroarch(path);
	StateFormat fmt = !ra ? STATE_FORMAT_OWN : gp.raCompress ? STATE_FORMAT_RETROARCH_RZIP : STATE_FORMAT_RETROARCH;
	if (ra) mkdirs(gp.raDir);
	bool ok = emu_state_save_file_as(&emu, path, blob, blob ? n : 0, fmt);
	free(blob);
	if (ok && ra) state_thumbnail(path);
	return ok;
}
static uint8_t* screenRestore; /* a loaded state's block, put back at the next frame */
static size_t screenRestoreN;
static bool screenRestorePending;
const uint8_t* blob_find(const uint8_t* b, size_t n, const char* tag, uint32_t* size) {
	for (size_t at = SCREEN_BLOB_HEAD; at + 8 <= n;) {
		uint32_t sz;
		memcpy(&sz, b + at + 4, 4);
		if (at + 8 + sz > n) break;
		if (!memcmp(b + at, tag, 4)) return *size = sz, b + at + 8;
		at += 8 + sz;
	}
	return NULL;
}
uint32_t rd32(const uint8_t* p) { uint32_t v; memcpy(&v, p, 4); return v; }
/* (at the start of a frame, everything set up) */
static void screen_restore_apply(void) {
	if (!screenRestorePending) return;
	screenRestorePending = false;
	const uint8_t* b = screenRestore;
	size_t n = screenRestoreN;
	bool ours = b && n >= SCREEN_BLOB_HEAD && !memcmp(b, "SDS2", 4) && rd32(b + 4) == 1 && !memcmp(b + 8, subCode, 8);
	logoForced = false, logoHolding = 0;
	if (!ours) {
		if (b && debug) fprintf(stderr, "load state: its second screen is for another game or version: not used\n");
		return;
	}
	uint32_t sz;
	const uint8_t* d;
	if ((d = blob_find(b, n, "MAP ", &sz)) && sz >= 16) {
		int w = (int) rd32(d), h = (int) rd32(d + 4), nf = (int) rd32(d + 8), step = (int) rd32(d + 12);
		size_t px = (size_t) w * h * 4;
		/* (only at the size this game's captures are now, its texture's: a
		 * state saved before the profile's crop changed keeps a map of
		 * another size, left out) */
		bool sized = w == mapW && h == mapH;
		if (!sized && debug) fprintf(stderr, "load state: its map is %dx%d, captures are %dx%d now: not used\n", w, h, mapW, mapH);
		if (sized && mapRes.frames[0] && w == mapRes.w && h == mapRes.h && nf >= 1 && nf <= MAP_MAX_FRAMES && sz == 16 + px * nf) {
			for (int i = 0; i < nf; ++i) memcpy(mapRes.frames[i], d + 16 + px * i, px);
			mapRes.nFrames = nf, mapRes.frameStep = step, mapRes.ok = true, mapRes.pixels = mapRes.frames[0];
			map_show_new(false);
		} else if (sized && !mapRes.frames[0] && w > 0 && h > 0 && nf >= 1 && nf <= MAP_MAX_FRAMES && sz == 16 + px * nf) {
			/* (no capture yet this session: the frames made here, as mapcap_poll does) */
			for (int i = 0; i < MAP_MAX_FRAMES; ++i) mapRes.frames[i] = malloc(px);
			bool ok = true;
			for (int i = 0; i < MAP_MAX_FRAMES; ++i) ok = ok && mapRes.frames[i];
			if (ok) {
				for (int i = 0; i < nf; ++i) memcpy(mapRes.frames[i], d + 16 + px * i, px);
				mapRes.w = w, mapRes.h = h, mapRes.nFrames = nf, mapRes.frameStep = step, mapRes.ok = true, mapRes.pixels = mapRes.frames[0];
				map_show_new(false);
			}
		}
	}
	/* (the module's own blocks; replay: a bug report's replay starts from this state: the page, zoom and place the player had too) */
	if (gm->state_load) gm->state_load(b, n, cfg->replayStart);
	if (debug) fprintf(stderr, "load state: the second screen from it (%s)\n", blob_find(b, n, "MAP ", &sz) ? " map" : "");
}
/* Save states, with the RetroAchievements progress beside them (<state>.ra;
 * for one in RetroArch's folder, in RetroDS's own: <state_dir>/retroarch/) */
static const char* state_ra_side(const char* path) {
	static char side[1200];
	if (!state_is_retroarch(path)) return path;
	snprintf(side, sizeof(side), "%s/retroarch", cfg->stateDir);
	mkdirs(side);
	snprintf(side, sizeof(side), "%s/retroarch/%s", cfg->stateDir, strrchr(path, '/') + 1);
	return side;
}
bool state_save(const char* path) {
	bool ok = state_file_save(path);
	if (ok) ra_state_saved(state_ra_side(path));
	return ok;
}
static bool state_load(const char* path);

/* Undo for the player's own saves and loads (the menu, the quick bar, the
 * hotkeys), one step back: a load first keeps the game as it was
 * (<auto state>.undo-load), a save over a state keeps the old one
 * (<state>.undo). "Undo load" / "Undo save" in the menu puts it back. A disc
 * changed keeps the game as a load does ("Undo disc change", #259). The
 * files go when the game closes. */
static char undoPath[1100]; /* the load's: the kept game; the save's: the state saved over */
static void undo_file(char* out, size_t size) {
	if (undoKind != UNDO_SAVE) snprintf(out, size, "%s.undo-load", gp.autoState);
	else snprintf(out, size, "%s.undo", undoPath);
}
static void undo_clear(void) {
	char f[1200];
	if (undoKind != UNDO_NONE) undo_file(f, sizeof(f)), remove(f);
	if (undoKind == UNDO_SAVE) snprintf(f, sizeof(f), "%s.png.undo", undoPath), remove(f);
	undoKind = UNDO_NONE;
}
/* (a state saved keeps a picture beside it, and the one saved over keeps
 * its own for Undo: <state>.png.undo) */
bool user_save(const char* path) {
	undo_clear();
	char f[1200], pic[1200], picUndo[1200];
	snprintf(f, sizeof(f), "%s.undo", path);
	slot_pic_path(path, pic, sizeof(pic));
	snprintf(picUndo, sizeof(picUndo), "%s.undo", pic);
	remove(picUndo);
	bool kept = file_exists(path) && rename(path, f) == 0;
	bool picKept = kept && file_exists(pic) && rename(pic, picUndo) == 0;
	bool ok = state_save(path);
	if (!ok && kept) rename(f, path); /* (the old one stays as it was) */
	if (!ok && picKept) rename(picUndo, pic);
	if (ok) slot_pic_write(path, false);
	if (ok && kept) {
		undoKind = UNDO_SAVE;
		snprintf(undoPath, sizeof(undoPath), "%s", path);
	}
	slot_pics_dirty();
	return ok;
}
bool user_load(const char* path) {
	undo_clear();
	char f[1200];
	snprintf(f, sizeof(f), "%s.undo-load", gp.autoState);
	bool kept = state_file_save(f);
	bool ok = state_load(path);
	if (ok && kept) undoKind = UNDO_LOAD;
	else if (kept) remove(f);
	return ok;
}
/* ---- a game on more than one disc (#259; docs/games/dreamcast.md, DC-15 to DC-19) */
const DiscSet* discSet; /* (Change disc's: not one whose discs are games of their own) */
int discIn;             /* the disc in the drive, 1 on */
char stateWhy[200];
static DiscSet discSetNow;
static char cardDate[9]; /* the disc's date, for its card's backups */

/* another disc in the drive: frames, how long its lid is open first */
static bool disc_put(int disc, int frames) {
	if (!discSet || disc < 1 || disc > DISC_SET_MAX || !discSet->path[disc - 1][0] || !emu_disc_put(&emu, discSet->path[disc - 1], frames)) return false;
	fprintf(stderr, "disc: %d of %d in (was %d)%s\n", disc, discSet->of, discIn, frames ? ", as the player asked" : ", for a state");
	discIn = disc;
	emu.romCrc = emu.fileCrc = discset_crc(discSet, disc); /* (what a state saved now says it was saved with) */
	discset_set_in(cfg, discSet, disc);
	ra_disc_in(discSet->path[disc - 1]);
	return true;
}

bool user_disc(int disc) {
	undo_clear();
	char f[1200];
	snprintf(f, sizeof(f), "%s.undo-load", gp.autoState);
	bool kept = state_file_save(f);
	if (!disc_put(disc, DISC_OPEN_FRAMES)) {
		if (kept) remove(f);
		return false;
	}
	if (kept) undoKind = UNDO_DISC;
	return true;
}

/* the disc a state was saved with, in: false (and why) when it isn't there */
static bool disc_for_state(const char* path) {
	uint32_t crc;
	if (!discSet || !emu_state_file_rom_crc(path, &crc)) return true;
	for (int d = 1; d <= discSet->of && d <= DISC_SET_MAX; ++d) {
		if (discset_crc(discSet, d) != crc) continue;
		if (d == discIn) return true;
		if (disc_put(d, 0)) return true;
		snprintf(stateWhy, sizeof(stateWhy), tr("Saved with Disc %d, which isn't in the Dreamcast games folder"), d);
		fprintf(stderr, "load state: %s needs disc %d, which isn't there\n", path, d);
		return false;
	}
	return true;
}

/* Auto-load (the owner, Dec 7, 2026): with Save on quit on, the state it
 * keeps; off, the newest slot saved by hand (the next newest when one won't
 * load), never the quit save left from when it was on. *slot: the slot it
 * came from, -1 the quit save. */
static bool resume_any(void) {
	if (cfg->autoSave) return file_exists(gp.autoState);
	for (int i = 0; i < 10; ++i)
		if (file_exists(gp.slot[i])) return true;
	return false;
}
static bool resume_newest(int* slot) {
	if (cfg->autoSave) {
		*slot = -1;
		return state_load(gp.autoState);
	}
	time_t when[10];
	int who[10], n = 0;
	for (int i = 0; i < 10; ++i) {
		struct stat st;
		if (stat(gp.slot[i], &st) != 0) continue;
		int k = n++;
		while (k > 0 && when[k - 1] < st.st_mtime) when[k] = when[k - 1], who[k] = who[k - 1], --k;
		when[k] = st.st_mtime, who[k] = i;
	}
	for (int k = 0; k < n; ++k) {
		if (state_load(gp.slot[who[k]])) {
			*slot = who[k];
			stateSlot = who[k];
			fprintf(stderr, "auto-load: slot %d, the newest saved by hand (save on quit off)\n", who[k]);
			return true;
		}
	}
	return false;
}
/* Undo Load: back to where the game was; Undo Save: the old state back */
bool user_undo(void) {
	char f[1200];
	undo_file(f, sizeof(f));
	bool ok;
	if (undoKind != UNDO_SAVE) {
		ok = state_load(f);
		remove(f);
		ui_osd(!ok ? "Undo failed" : undoKind == UNDO_DISC ? "Back to where you were before the disc change" : "Back to where you were before loading");
		if (ok) osd_icon(PI_UNDO);
	} else {
		ok = rename(f, undoPath) == 0;
		char pic[1200], picUndo[1200];
		slot_pic_path(undoPath, pic, sizeof(pic));
		snprintf(picUndo, sizeof(picUndo), "%s.undo", pic);
		if (ok && (!file_exists(picUndo) || rename(picUndo, pic) != 0)) remove(pic); /* (its picture, or none) */
		slot_pics_dirty();
		ui_osd(ok ? "The state saved over is back" : "Undo failed");
		if (ok) osd_icon(PI_UNDO);
	}
	undoKind = UNDO_NONE;
	return ok;
}

/* GEN-9: a state saved with another ROM than the one playing (other
 * patches, none, another dump) still loads, with a note */
bool stateWarned; /* (the last load's note is up: callers' "loaded" notes wait) */
static bool stateNoCheck;
static void state_rom_check(const char* path) {
	uint32_t crc;
	stateWarned = false;
	if (!emu_state_file_rom_crc(path, &crc) || crc == emu.romCrc) return;
	const char* name = NULL;
	DumpKind k = profile_dump(emu.gameCode, crc, &name);
	char what[300];
	bool patched = emu.patch == PATCH_APPLIED || emu.patch == PATCH_PARTIAL;
	if (patched && crc == emu.fileCrc) snprintf(what, sizeof(what), tr("without the patches on"));
	else if (name && (k == DUMP_MOD || k == DUMP_MOD_TESTED)) snprintf(what, sizeof(what), tr("with %s"), name);
	else if (name) {
		/* (an official dump: the unchanged game, if this one's changed) */
		DumpKind now = profile_dump(emu.gameCode, emu.romCrc, NULL);
		bool changed = patched || now == DUMP_MOD || now == DUMP_MOD_TESTED || now == DUMP_MODIFIED;
		snprintf(what, sizeof(what), changed ? tr("with the unchanged game (%s)"): tr("with another dump of the game (%s)"), name);
	}
	else snprintf(what, sizeof(what), tr("with another version of the game (other patches, or another ROM)"));
	fprintf(stderr, "load state: %s was saved %s (ROM CRC32 %08x, playing %08x)\n", path, what, crc, emu.romCrc);
	ui_osd_long("This state was saved %s: it may not work", what);
	stateWarned = true;
}

StateFileKind stateLoadKind; /* (what the last state_load found: why it failed) */
static bool sceneNow; /* (#178: below) */
static bool state_load(const char* path) {
	bool fromRetrods = false;
	sceneNow = true; /* (#178: a state's scene: its screen at once) */
	stateLoadKind = emu_state_file_kind(&emu, path, &fromRetrods);
	stateWhy[0] = 0;
	int discWas = discIn;
	bool cardKept = false;
	if (frameCount > 0 && emu.sys && emu.sys->id == SYS_DC && file_exists(path)) {
		/* (the state brings the VMU card back as it was then, and the
		 * game's next save writes that over the file: the card as it is
		 * now is kept, DC-20) */
		char card[1100], name[32], *slash;
		snprintf(card, sizeof(card), "%s", gp.sav);
		if ((slash = strrchr(card, '/')) && disc_dc_card(romPath, name, sizeof(name))) {
			snprintf(slash + 1, sizeof(card) - (size_t) (slash + 1 - card), "%s", name);
			cardKept = discset_keep_card(cfg, card, emu.gameCode, cardDate);
		}
	}
	bool ok = disc_for_state(path) && emu_state_load_file(&emu, path);
	if (!ok && discIn != discWas) disc_put(discWas, 0);
	{
		static const char* const kinds[] = { "no file", "RetroDS's", "RetroArch's", "another emulator's", "unreadable" };
		fprintf(stderr, "load state: %s: %s (%s%s)\n", path, ok ? "loaded" : "not loaded", kinds[stateLoadKind],
		        stateLoadKind == STATE_FILE_RETROARCH ? (fromRetrods ? ", saved by RetroDS" : ", saved by RetroArch") : "");
	}
	stateWarned = false;
	if (ok && !stateNoCheck) state_rom_check(path);
	if (ok && cardKept && !stateWarned) ui_osd_long("The VMU card from before is kept in VMU Manager, Backups."), stateWarned = true;
	if (ok) {
		/* (saved by RetroArch over one of RetroDS's: the progress kept with
		 * that one is another moment's, so achievements start over) */
		const char* side = state_ra_side(path);
		if (side != path && !fromRetrods) {
			char ra[1210];
			snprintf(ra, sizeof(ra), "%s.ra", side);
			remove(ra);
		}
		ra_state_loaded(side);
	}
	/* (the second screen kept with it: put back at the next frame) */
	if (ok) {
		free(screenRestore);
		screenRestore = emu_state_file_get_extra(&emu, path, &screenRestoreN);
		screenRestorePending = true;
	}
	if (ok) bug_reset();
	if (ok) aheadReady = false; /* a frame emulated before the load: emulate afresh */
	return ok;
}

/* ---------------------------------------------------------------- bug reports
 *
 * The quick bar's bug button: <asset_dir>/bug-reports/GAME-DATE_TIME.zip
 * holding the game now (GAME-DATE_TIME.state), 10 seconds before
 * (...-rewound.state) and every key the game got in between
 * (...-keys.txt: the presses and lifts to read, then the same as a
 * harness script that plays it back from the rewound state, exactly). */

/* README.txt in the bug-reports folder: how to send a report (written with
 * the first report, if it isn't there; replaced when the text changes) */
static const char bugReadme[] =
	"RetroDS bug reports\n"
	"==================\n"
	"\n"
	"Each zip in this folder is one bug report, saved by Submit a bug report\n"
	"in a game's menu (the last row of its System page), after a note you\n"
	"can type (or skip) while the game waits. It holds:\n"
	"\n"
	"  - GAME-DATE.state           the game at the moment you made the report\n"
	"  - GAME-DATE-rewound.state   the game about 10 seconds before\n"
	"  - GAME-DATE-keys.txt        every button you pressed in between\n"
	"  - GAME-DATE-info.txt        your note (if you typed one), your device,\n"
	"                              system, screens and settings, and the end\n"
	"                              of RetroDS's log\n"
	"\n"
	"In the pinball games' two-screen view, also what both screens showed\n"
	"(GAME-DATE-tall.png, with the two extra copies' own pictures), the\n"
	"view's last 10 seconds (GAME-DATE-tall.txt) and the copies themselves\n"
	"(GAME-DATE-copy0.state, -copy1.state).\n"
	"\n"
	"A report made on the game list (Settings > System) is named\n"
	"RetroDS-DATE.zip: it is about the app, not a game, and holds the info\n"
	"file (your note, device, settings, the end of the log) and a picture of\n"
	"the screens.\n"
	"\n"
	"With these, the problem can be played back exactly as it happened.\n"
	"Your game itself (the ROM) is not in the report, and lines of the log\n"
	"that mention passwords or tokens are left out.\n"
	"\n"
	"\n"
	"How to send a report\n"
	"--------------------\n"
	"\n"
	"1. Make the report right after the problem shows (it keeps only the\n"
	"   last 10 seconds or so). If it takes a while to happen, make one\n"
	"   while it's on the screen. After loading a state, rewinding or\n"
	"   restarting, play on for 10 seconds before making one.\n"
	"2. Copy the zip from this folder to a computer or phone.\n"
	"3. Open a new issue on GitHub:\n"
	"   https://github.com/iosue-iulianus/retro-ds/issues/new\n"
	"   (you need a free GitHub account).\n"
	"4. Give it a short title: the game and what's wrong, for example\n"
	"   \"F-Zero: GP Legend: the course map flickers\".\n"
	"5. Drag the zip into the description box to attach it.\n"
	"6. Write what's below, then press Create.\n"
	"\n"
	"\n"
	"What to write\n"
	"-------------\n"
	"\n"
	"  - The game and its release (USA, Europe, Japan...), if it isn't in\n"
	"    the title.\n"
	"  - What you were doing: where you were in the game (a level, a race,\n"
	"    a menu, a battle) and what you pressed.\n"
	"  - What happened, on which screen (the game screen or the second one).\n"
	"  - What you expected to see instead. For the second screen, say what\n"
	"    you'd like it to show there and when.\n"
	"  - Whether it happens every time, and how to make it happen again.\n"
	"  - Photos or screenshots of both screens, if it's something you see.\n"
	"    A photo of the device is fine.\n"
	"  - Anything you changed in Settings or retrods.cfg, and whether cheats\n"
	"    were on.\n"
	"\n"
	"If RetroDS crashes, won't start, or a game won't load (so there's no way\n"
	"to make a report), attach retrods.log instead: it's in the RetroDS folder,\n"
	"next to this bug-reports folder. Say which system you use (ROCKNIX,\n"
	"BananaOS, Anbernic's own system, Android) and which device.\n"
	"\n"
	"Please don't attach game ROMs or BIOS files.\n";

static void write_bug_readme(const char* dir) {
	char path[1200];
	snprintf(path, sizeof(path), "%s/README.txt", dir);
	FILE* f = fopen(path, "rb");
	if (f) {
		static char old[sizeof(bugReadme) + 1];
		size_t n = fread(old, 1, sizeof(old), f);
		fclose(f);
		if (n == sizeof(bugReadme) - 1 && !memcmp(old, bugReadme, n)) return;
	}
	f = fopen(path, "wb");
	if (!f) return;
	fwrite(bugReadme, 1, sizeof(bugReadme) - 1, f);
	fclose(f);
}

static uint32_t crc32_of(const uint8_t* p, size_t n) {
	static uint32_t table[256];
	if (!table[1]) {
		for (uint32_t i = 0; i < 256; ++i) {
			uint32_t c = i;
			for (int k = 0; k < 8; ++k) c = c & 1 ? 0xEDB88320u ^ (c >> 1) : c >> 1;
			table[i] = c;
		}
	}
	uint32_t c = 0xFFFFFFFFu;
	for (size_t i = 0; i < n; ++i) c = table[(c ^ p[i]) & 0xFF] ^ (c >> 8);
	return c ^ 0xFFFFFFFFu;
}

static void put16(FILE* f, unsigned v) {
	fputc(v & 0xFF, f), fputc((v >> 8) & 0xFF, f);
}
static void put32(FILE* f, uint32_t v) {
	put16(f, v & 0xFFFF), put16(f, v >> 16);
}

/* A .zip of n files, stored (states don't shrink much, and it needs no zlib). */
int stbi_write_png(char const* filename, int w, int h, int comp, const void* data, int stride_in_bytes);
static bool zip_write(const char* path, const char* const* names, uint8_t* const* data, const size_t* sizes, int n) {
	FILE* f = fopen(path, "wb");
	if (!f) return false;
	time_t now = time(NULL);
	struct tm tm;
	localtime_r(&now, &tm);
	unsigned dosTime = (tm.tm_hour << 11) | (tm.tm_min << 5) | (tm.tm_sec / 2);
	unsigned dosDate = ((tm.tm_year - 80) << 9) | ((tm.tm_mon + 1) << 5) | tm.tm_mday;
	uint32_t offs[8], crcs[8];
	for (int i = 0; i < n; ++i) {
		offs[i] = (uint32_t) ftell(f);
		crcs[i] = crc32_of(data[i], sizes[i]);
		put32(f, 0x04034b50), put16(f, 20), put16(f, 0x0800), put16(f, 0), put16(f, dosTime), put16(f, dosDate);
		put32(f, crcs[i]), put32(f, (uint32_t) sizes[i]), put32(f, (uint32_t) sizes[i]);
		put16(f, (unsigned) strlen(names[i])), put16(f, 0);
		fwrite(names[i], 1, strlen(names[i]), f);
		fwrite(data[i], 1, sizes[i], f);
	}
	uint32_t cd = (uint32_t) ftell(f);
	for (int i = 0; i < n; ++i) {
		put32(f, 0x02014b50), put16(f, 20), put16(f, 20), put16(f, 0x0800), put16(f, 0), put16(f, dosTime), put16(f, dosDate);
		put32(f, crcs[i]), put32(f, (uint32_t) sizes[i]), put32(f, (uint32_t) sizes[i]);
		put16(f, (unsigned) strlen(names[i])), put16(f, 0), put16(f, 0), put16(f, 0), put16(f, 0), put32(f, 0), put32(f, offs[i]);
		fwrite(names[i], 1, strlen(names[i]), f);
	}
	uint32_t cdEnd = (uint32_t) ftell(f);
	put32(f, 0x06054b50), put16(f, 0), put16(f, 0), put16(f, n), put16(f, n), put32(f, cdEnd - cd), put32(f, cd), put16(f, 0);
	bool ok = !ferror(f);
	return fclose(f) == 0 && ok;
}

static uint8_t* read_whole(const char* path, size_t* size) {
	FILE* f = fopen(path, "rb");
	if (!f) return NULL;
	fseek(f, 0, SEEK_END);
	long n = ftell(f);
	fseek(f, 0, SEEK_SET);
	uint8_t* b = n > 0 ? malloc(n) : NULL;
	if (b && fread(b, 1, n, f) != (size_t) n) free(b), b = NULL;
	fclose(f);
	*size = b ? (size_t) n : 0;
	return b;
}

static void keys_name(char* out, size_t size, unsigned k) {
	/* (emu.h's bit order; the names tools/retrods-harness.c reads) */
	static const char* const names[12] = { "B", "Y", "SELECT", "START", "UP", "DOWN", "LEFT", "RIGHT", "A", "X", "L", "R" };
	out[0] = 0;
	for (int i = 0; i < 12; ++i) {
		if (k & (1u << i)) snprintf(out + strlen(out), size - strlen(out), "%s%s", out[0] ? "+" : "", names[i]);
	}
	if (!out[0]) snprintf(out, size, "-");
}

typedef struct {
	char* s;
	size_t n, cap;
} Text;
static void text_add(Text* t, const char* fmt, ...) {
	va_list ap;
	va_start(ap, fmt);
	char line[512];
	int k = vsnprintf(line, sizeof(line), fmt, ap);
	va_end(ap);
	if (k < 0) return;
	if ((size_t) k >= sizeof(line)) k = sizeof(line) - 1;
	if (t->n + k + 1 > t->cap) {
		size_t cap = (t->cap ? t->cap * 2 : 16384) + k;
		char* s = realloc(t->s, cap);
		if (!s) return;
		t->s = s, t->cap = cap;
	}
	memcpy(t->s + t->n, line, k + 1);
	t->n += k;
}

/* the first line of a small file, or "" */
static void read_line(const char* path, char* out, size_t size) {
	out[0] = 0;
	FILE* f = fopen(path, "r");
	if (!f) return;
	if (fgets(out, (int) size, f)) out[strcspn(out, "\r\n")] = 0;
	fclose(f);
}

/* where the log (stderr) is being written, or "" */
static void log_path(char* out, size_t size) {
	out[0] = 0;
#ifdef __ANDROID__
	if (android_home()) snprintf(out, size, "%s/retrods.log", android_home());
#else
	struct stat st;
	if (fstat(2, &st) != 0 || !S_ISREG(st.st_mode)) return;
	ssize_t n = readlink("/proc/self/fd/2", out, size - 1);
	out[n > 0 ? n : 0] = 0;
#endif
}

/* The report's -info.txt: the device and system, RetroDS's settings, the
 * game and the end of the log (without lines about passwords or tokens). */
/* a report's info, the parts every report has: the device and system (in
 * a game: which screen has it) ... */
static void info_device(Text* t, bool inGame) {
	text_add(t, "== Device\n");
	char line[256];
#ifdef __ANDROID__
	char v[PROP_VALUE_MAX];
	__system_property_get("ro.product.manufacturer", v);
	text_add(t, "Device: %s", v);
	__system_property_get("ro.product.model", v);
	text_add(t, " %s\n", v);
	__system_property_get("ro.soc.model", v); /* (the chip: how RetroDS tells the Duo from the Duo Lite, #188) */
	text_add(t, "Chip: %s\n", v[0] ? v : "?");
	__system_property_get("ro.build.version.release", v);
	text_add(t, "Android %s", v);
	__system_property_get("ro.build.version.sdk", v);
	text_add(t, " (API %s)\n", v);
	__system_property_get("ro.build.display.id", v);
	text_add(t, "Build: %s\n", v);
#else
	read_line("/sys/firmware/devicetree/base/model", line, sizeof(line));
	if (line[0]) text_add(t, "Device: %s\n", line);
	FILE* f = fopen("/etc/os-release", "r");
	while (f && fgets(line, sizeof(line), f)) {
		if (!strncmp(line, "PRETTY_NAME=", 12) || !strncmp(line, "VERSION=", 8) || !strncmp(line, "BUILD_ID=", 9)) text_add(t, "os-release %s", line);
	}
	if (f) fclose(f);
	if (file_exists("/etc/banana")) text_add(t, "BananaOS (/etc/banana)\n");
#endif
	struct utsname u;
	if (uname(&u) == 0) text_add(t, "Kernel: %s %s %s\n", u.sysname, u.release, u.machine);
	text_add(t, "SDL video %s, audio %s\n", SDL_GetCurrentVideoDriver() ? SDL_GetCurrentVideoDriver() : "?",
	         SDL_GetCurrentAudioDriver() ? SDL_GetCurrentAudioDriver() : "?");
	for (int i = 0; i < nScreens; ++i) {
		text_add(t, "Screen %d: %dx%d%s%s\n", i, screens[i].rect.w, screens[i].rect.h, i == ui_touch_screen() ? ", touch" : "",
		         inGame && i == game_screen() ? ", game" : "");
	}
	int pct = battery_percent();
	if (pct >= 0) text_add(t, "Battery: %d%%\n", pct);

}

/* ... and the end of the log (without lines about passwords or tokens) */
static void info_log(Text* t) {
	char line[256];
	char lp[1024];
	log_path(lp, sizeof(lp));
	text_add(t, "\n== The end of the log%s%s\n", lp[0] ? ", " : " (not found)", lp);
	fflush(stderr);
	FILE* lf = lp[0] ? fopen(lp, "rb") : NULL;
	if (!lf) return;
	fseek(lf, 0, SEEK_END);
	long n = ftell(lf), keep = 48 * 1024;
	fseek(lf, n > keep ? n - keep : 0, SEEK_SET);
	if (n > keep && !fgets(line, sizeof(line), lf)) line[0] = 0; /* (from the next whole line) */
	char big[1024];
	while (fgets(big, sizeof(big), lf)) {
		if (strstr(big, "password") || strstr(big, "token")) continue;
		text_add(t, "%s", big);
	}
	fclose(lf);
}

static void bug_info(Text* t, const char* date, uint64_t back) {
#ifdef RETRODS_VERSION
	text_add(t, "RetroDS %s bug report, %s\n\n", RETRODS_VERSION, date);
#endif
	info_device(t, true);

	text_add(t, "\n== Game\n");
	/* (its module: the title, or the module's name; a system's default by its system) */
	const GameModule* mod = module_for(emu.sys, subCode);
	char modName[96];
	if (mod && mod->ids[0]) snprintf(modName, sizeof(modName), "%s", mod->title ? mod->title : mod->name);
	else snprintf(modName, sizeof(modName), "no module of its own (%s's default)", mod ? mod->name : "no system");
	text_add(t, "ROM: %s (%s%s%s), %s\n", gp.base, emu.gameCode, strcmp(subCode, emu.gameCode) ? ", playing " : "",
	         strcmp(subCode, emu.gameCode) ? subCode : "", modName);
	{
		char d[640];
		text_add(t, "ROM dump: %s\n", dump_text(d, sizeof(d)));
	}
	text_add(t, "Running %.1f minutes (%llu frames), %.1f FPS (%.0f%%) when the report was made\n", ui_clock_ms() / 60000.0,
	         (unsigned long long) frameCount, fps, speedPct);
	/* (whose it is: the capture's picture, the module's own, its system's
	 * default's, else the logo standing in, or nothing: one screen) */
	text_add(t, "Second screen: %s%s\n", mapShownIdx >= 0 ? "map / status picture" : gmOwn ? "its module's own: " : gm->draw ? "its system's default's: " : logo_screen() ? "logo (logo-only game)" : "none",
	         mapShownIdx < 0 && (gmOwn || gm->draw) ? gm->name : "");
	if (mc) {
		const char* why = NULL;
		int fails = mapcap_failures(mc, &why);
		if (fails) text_add(t, "Last capture: failed (%d in a row): %s\n", fails, why ? why : "?");
		else text_add(t, "Last capture: ok\n");
	}
	text_add(t, "Cheats on: %d. RetroAchievements: %s\n", cheats_on(&cheats),
	         ra_enabled() ? "signed in" : "off");
	text_add(t, "The rewound state is %llu frames before the other\n", (unsigned long long) back);
	/* (issue #39: slots 0-9 and the resume point shared with RetroArch, and where) */
	if (gp.raDir[0])
		text_add(t, "Save states: shared with RetroArch in %s (%s, %s); slot %d\n", gp.raDir, cfg->raStateDir[0] ? "chosen by hand" : "from its settings",
		         gp.raCompress ? "compressed" : "uncompressed", stateSlot);
	else
		text_add(t, "Save states: RetroDS's own%s; slot %d\n", !strcmp(cfg->stateFolder, "retroarch") ? " (shared with RetroArch, but its folder wasn't found)" : "",
		         stateSlot);

	text_add(t, "\n== Settings\n");
	text_add(t, "layout %s, swap %d, scale %s, map_scale %s, shader %s, color_correction %d, lcd_ghosting %d, smooth %d, overlays %d (screens %d, logo %d, %s / %s), border_color %s\n", cfg->layout,
	         cfg->swap, cfg->scale, cfg->mapScale, shaderNames[cfg->shader], cfg->colorCorrection, cfg->ghosting, cfg->smooth, cfg->overlayMode, cfg->overlays, cfg->bezelLogo, cfg->bezelInner, cfg->bezelOuter, cfg->borderColor);
	text_add(t, "logo_folder %s, custom_logos %s; logo: %s\n", cfg->logoFolder[0] ? cfg->logoFolder : "(not set)",
	         cfg->customLogos == CL_OFF ? "off" : cfg->customLogos == CL_FULL ? "full" : "pixelated", ui_logo_note());
	text_add(t, "frame_buffer %d, run_ahead %d, match_display %d, vsync %d, audio_latency %d, rewind %d (%d s), fast_forward %d, ff_speed %d\n", frame_buffer_on(),
	         cfg->runAhead, cfg->matchDisplay, cfg->vsync, cfg->audioLatency, cfg->rewind, cfg->rewindSeconds, cfg->fastForward, cfg->ffSpeed);
	text_add(t, "hotkey %s, menu_combo %s, home_button %d, touch_map %s, touch_screen %s\n", cfg->hotkey, cfg->menuCombo,
	         cfg->homeButton, cfg->touchMap, cfg->touchScreen);
	text_add(t, "hotkeys: %s +", hotkeyBtnNames[hkMod]);
	for (int i = 0; i < HK_COUNT; ++i) text_add(t, " %s %s%s", hotkeyNames[i], hkBtn[i] >= 0 ? hotkeyBtnNames[hkBtn[i]] : "none", i + 1 < HK_COUNT ? "," : "\n");
	text_add(t, "save_on_quit %d, auto_load %d, quick_bar_pinned %d\n", cfg->autoSave, cfg->autoLoad, cfg->barPinned);
	text_add(t, "buttons (this game): %s%s\n", fb_describe(), fbSet ? "" : " (the default)");

	info_log(t);
}

/* Writes the report; out gets its file name (or why it failed). */
/* a report's files, gathered when the button was pressed, until it's zipped (bug_finish) */
static struct {
	bool pending;
	int nf;
	uint64_t back;
	char names[8][340], paths[8][1500], zip[1500], base[300];
} bugPend;

bool bug_report(char* out, size_t outSize) {
	if (bugPend.pending) {
		char o[200];
		bug_finish("", o, sizeof(o)); /* (one still waiting for its note: saved as it is) */
	}
	/* the state closest to 10 seconds back (the oldest there is, if the log's younger) */
	int pick = -1;
	for (int i = 0; i < BUG_SNAPS; ++i) {
		if (!bugSnap[i].have) continue;
		if (pick < 0) {
			pick = i;
			continue;
		}
		bool fits = bugSnap[i].frame + BUG_BACK <= bugFrame, pickFits = bugSnap[pick].frame + BUG_BACK <= bugFrame;
		if (fits && (!pickFits || bugSnap[i].frame > bugSnap[pick].frame)) pick = i;
		else if (!fits && !pickFits && bugSnap[i].frame < bugSnap[pick].frame) pick = i;
	}
	if (pick < 0 || bugFrame - bugSnap[pick].frame >= BUG_LOG) {
		snprintf(out, outSize, tr("Nothing to report yet."));
		return false;
	}
	uint64_t from = bugSnap[pick].frame, to = bugFrame;

	char dir[1100], stamp[32], base[300], name[6][340], tmp[6][1500], zip[1500];
	snprintf(dir, sizeof(dir), "%s/bug-reports", cfg->assetDir);
	mkdirs(dir);
	write_bug_readme(dir);
	time_t now = time(NULL);
	struct tm tm;
	localtime_r(&now, &tm);
	strftime(stamp, sizeof(stamp), "%Y-%m-%d_%H-%M-%S", &tm);
	/* (a name the harness reads as one word: no spaces) */
	snprintf(base, sizeof(base), "%s-%s", gp.base, stamp);
	for (char* c = base; *c; ++c) {
		if (!((*c >= 'a' && *c <= 'z') || (*c >= 'A' && *c <= 'Z') || (*c >= '0' && *c <= '9') || *c == '-' || *c == '_' || *c == '.')) *c = '_';
	}
	snprintf(name[0], sizeof(name[0]), "%s.state", base);
	snprintf(name[1], sizeof(name[1]), "%s-rewound.state", base);
	snprintf(name[2], sizeof(name[2]), "%s-keys.txt", base);
	snprintf(name[3], sizeof(name[3]), "%s-info.txt", base);
	snprintf(name[4], sizeof(name[4]), "%s-replay.txt", base);
	snprintf(name[5], sizeof(name[5]), "%s-screens.png", base);
	for (int i = 0; i < 6; ++i) snprintf(tmp[i], sizeof(tmp[i]), "%s/%s", dir, name[i]);
	snprintf(zip, sizeof(zip), "%s/%s.zip", dir, base);

	/* the game now; then the state from back then, written the same way, and the game put back */
	bool ok = state_file_save(tmp[0]);
	size_t sz = emu_state_size(&emu);
	void* cur = malloc(sz);
	if (ok && cur && emu_state_save(&emu, cur)) {
		/* (with the second screen as it was then: a replay in the app starts from both) */
		ok = emu_state_load(&emu, bugSnap[pick].st) &&
		     emu_state_save_file_as(&emu, tmp[1], bugSnap[pick].blob, bugSnap[pick].blob ? bugSnap[pick].blobN : 0, STATE_FORMAT_OWN);
		emu_state_load(&emu, cur);
	} else {
		ok = false;
	}
	free(cur);

	/* the keys: presses and lifts to read, then the frames to play back */
	Text t = { 0 };
	double fps60 = game_fps();
	char date[64], k[64];
	strftime(date, sizeof(date), "%Y-%m-%d %H:%M:%S", &tm);
#ifdef RETRODS_VERSION
	const char* version = RETRODS_VERSION;
#else
	const char* version = "?";
#endif
	text_add(&t, "# RetroDS bug report, %s\n", date);
	text_add(&t, "# RetroDS %s, %s (%s%s%s)\n", version, gp.base, emu.gameCode, strcmp(subCode, emu.gameCode) ? ", playing " : "",
	         strcmp(subCode, emu.gameCode) ? subCode : "");
	text_add(&t, "# Cheats on: %d.\n", cheats_on(&cheats));
	text_add(&t, "# %s is the game %.1f seconds (%llu frames) before %s.\n", name[1], (to - from) / fps60,
	         (unsigned long long) (to - from), name[0]);
	text_add(&t, "# The keys the game got from then on (after RetroDS's button layouts), by frame:\n#\n");
	text_add(&t, "#  frame    time  event\n");
	unsigned prev = 0;
	uint64_t since[12] = { 0 };
	for (uint64_t f = from; f <= to; ++f) {
		unsigned cur = f < to ? bugKeys[f & (BUG_LOG - 1)] : prev; /* (at the end: the keys still held) */
		unsigned on = cur & ~prev, off = prev & ~cur;
		for (int b = 0; b < 12; ++b) {
			keys_name(k, sizeof(k), 1u << b);
			if (off & (1u << b)) {
				text_add(&t, "# %6llu %6.2fs  lift %s (held %llu frames)\n", (unsigned long long) (f - from), (f - from) / fps60, k,
				         (unsigned long long) (f - since[b]));
			}
		}
		for (int b = 0; b < 12; ++b) {
			keys_name(k, sizeof(k), 1u << b);
			if (on & (1u << b)) {
				text_add(&t, "# %6llu %6.2fs  %s %s\n", (unsigned long long) (f - from), (f - from) / fps60, f == from ? "already holding" : "press", k);
				since[b] = f;
			}
		}
		prev = cur;
	}
	for (int b = 0; b < 12; ++b) {
		if (prev & (1u << b)) {
			keys_name(k, sizeof(k), 1u << b);
			text_add(&t, "# %6llu %6.2fs  still holding %s (for %llu frames)\n", (unsigned long long) (to - from), (to - from) / fps60, k,
			         (unsigned long long) (to - since[b]));
		}
	}
	text_add(&t, "#\n# To play it back: build/host/retrods-harness CORE ROM OUTDIR %s, run in the folder this\n", name[2]);
	text_add(&t, "# report was unzipped to; it ends where %s is.\n", name[0]);
	text_add(&t, "load ./%s\n", name[1]);
	for (uint64_t f = from; f < to;) {
		unsigned kf = bugKeys[f & (BUG_LOG - 1)];
		uint64_t e = f + 1;
		while (e < to && bugKeys[e & (BUG_LOG - 1)] == kf) ++e;
		keys_name(k, sizeof(k), kf);
		text_add(&t, "hold %s %llu\n", k, (unsigned long long) (e - f));
		f = e;
	}
	if (t.s) {
		FILE* f = fopen(tmp[2], "wb");
		if (!f || fwrite(t.s, 1, t.n, f) != t.n) ok = false;
		if (f) fclose(f);
	} else {
		ok = false;
	}
	free(t.s);

	/* the device, settings and log */
	Text info = { 0 };
	bug_info(&info, date, to - from);
	FILE* inf = info.s ? fopen(tmp[3], "wb") : NULL;
	if (!inf || fwrite(info.s, 1, info.n, inf) != info.n) ok = false;
	if (inf) fclose(inf);
	free(info.s);

	/* The replay file (tools/replay.py turns it into an input script for
	 * the desktop app): from the rewound state's loop turn on, the buttons
	 * as pressed and every touch by turn, the settings and screens they
	 * were made with, the keys the game got (to compare) and a hash of the
	 * game's picture now (the replay must end on the same one). */
	{
		Text r = { 0 };
		const uint64_t S = bugSnap[pick].turn;
		uint64_t E = bugTurn;
		bool lost = E - S >= BUG_TURNS, menu = false;
		/* (made from the menu: the replay ends where the menu opened; the
		 * game's picture is the same now as then) */
		while (menuOpen && E > S && bugTurns[E & (BUG_TURNS - 1)].menu) --E;
		text_add(&r, "# RetroDS replay 1\n");
		text_add(&r, "game %s %s\n", emu.gameCode, gp.base);
		text_add(&r, "version %s\n", version);
		text_add(&r, "system %s\n", emu.sys->key);
		text_add(&r, "state %s\n", name[1]);
		if (nScreens == 2) text_add(&r, "screens %dx%d,%dx%d\n", screens[0].rect.w, screens[0].rect.h, screens[1].rect.w, screens[1].rect.h);
		else text_add(&r, "screens %dx%d\n", screens[0].rect.w, screens[0].rect.h);
		text_add(&r, "game_screen %d\n", game_screen());
		text_add(&r, "frame_buffer %d\n", frame_buffer_on() ? 1 : 0); /* (as it ran: off with run-ahead) */
		text_add(&r, "cheats %d\n", cheats_on(&cheats));
		for (int i = 0; i < config_setting_count(); ++i) {
			char lines[2][2][24];
			int n = config_setting_lines(cfg, config_setting_at(i), lines);
			for (int k = 0; k < n; ++k) text_add(&r, "set %s=%s\n", lines[k][0], lines[k][1]);
		}
		text_add(&r, "set screen_gap_mm=%d\n", cfg->screenGapMm);
		uint32_t pb = ~0u;
		unsigned pk = ~0u;
		uint64_t np = bugPtrN > BUG_PTRS ? bugPtrN - BUG_PTRS : 0;
		while (np < bugPtrN && bugPtrs[np & (BUG_PTRS - 1)].turn <= S) ++np;
		if (bugPtrN > BUG_PTRS && np == bugPtrN - BUG_PTRS && bugPtrs[np & (BUG_PTRS - 1)].turn > S + 1) lost = true;
		for (uint64_t t = S; t <= E && !lost; ++t) {
			const uint32_t b = bugTurns[t & (BUG_TURNS - 1)].btns;
			const uint64_t f = bugTurns[t & (BUG_TURNS - 1)].frame;
			if (t > S && bugTurns[t & (BUG_TURNS - 1)].menu) menu = true;
			/* (turn 0 is the state's: its touches were taken before it) */
			for (; np < bugPtrN && bugPtrs[np & (BUG_PTRS - 1)].turn == t; ++np) {
				const Pointer* q = &bugPtrs[np & (BUG_PTRS - 1)].p;
				text_add(&r, "p %llu %d %d %d %d %.1f\n", (unsigned long long) (t - S), q->kind, q->screen, q->x, q->y, q->span);
			}
			if (b != pb) text_add(&r, "b %llu %x\n", (unsigned long long) (t - S), b), pb = b;
			if (t < E && f < to && f >= from) {
				unsigned k = bugKeys[f & (BUG_LOG - 1)];
				if (k != pk) text_add(&r, "k %llu %x\n", (unsigned long long) (t - S), k), pk = k;
			}
		}
		text_add(&r, "menu %d\n", menu ? 1 : 0);
		if (lost) text_add(&r, "lost 1\n"); /* (the log didn't reach back to the state: too long in a menu, or too many touches) */
		text_add(&r, "end %llu %08x\n", (unsigned long long) (E - S), fb_hash());
		FILE* rf = r.s ? fopen(tmp[4], "wb") : NULL;
		if (!rf || fwrite(r.s, 1, r.n, rf) != r.n) ok = false;
		if (rf) fclose(rf);
		free(r.s);
	}

	/* kept for bug_finish, which zips them with the player's note */
	int nf = 5;
	const char* names[6] = { name[0], name[1], name[2], name[3], name[4], name[5] };
	const char* paths[6] = { tmp[0], tmp[1], tmp[2], tmp[3], tmp[4], tmp[5] };
	if (!ok) {
		for (int i = 0; i < nf; ++i) remove(paths[i]);
		fprintf(stderr, "bug report: %s failed\n", zip);
		snprintf(out, outSize, tr("Couldn't save the bug report."));
		return false;
	}
	bugPend.pending = true;
	bugPend.nf = nf;
	bugPend.back = to - from;
	snprintf(bugPend.names[5], sizeof(bugPend.names[5]), "%s", names[5]);
	snprintf(bugPend.paths[5], sizeof(bugPend.paths[5]), "%s", paths[5]);
	for (int i = 0; i < nf; ++i) {
		snprintf(bugPend.names[i], sizeof(bugPend.names[i]), "%s", names[i]);
		snprintf(bugPend.paths[i], sizeof(bugPend.paths[i]), "%s", paths[i]);
	}
	snprintf(bugPend.zip, sizeof(bugPend.zip), "%s", zip);
	snprintf(bugPend.base, sizeof(bugPend.base), "%s", base);
	snprintf(out, outSize, "bug-reports/%s.zip", base);
	return true;
}

/* The report's files into one .zip, with the player's note (if any) at the
 * top of its info file. */
bool bug_finish(const char* note, char* out, size_t outSize) {
	if (!bugPend.pending) {
		snprintf(out, outSize, tr("Couldn't save the bug report."));
		return false;
	}
	bugPend.pending = false;
	bool ok = true;
	/* (the picture of both screens, when one was taken: a quick report's) */
	if (bugPend.nf == 5 && file_exists(bugPend.paths[5])) bugPend.nf = 6;
	uint8_t* data[8] = { 0 };
	size_t sizes[8] = { 0 };
	const char* names[8];
	for (int i = 0; i < bugPend.nf; ++i) {
		names[i] = bugPend.names[i];
		ok = ok && (data[i] = read_whole(bugPend.paths[i], &sizes[i])) != NULL;
	}
	/* (the info file is the fourth: the note after its first line) */
	if (ok && note && note[0]) {
		const char* nl = memchr(data[3], '\n', sizes[3]);
		size_t head = nl ? (size_t) (nl - (const char*) data[3]) + 1 : 0;
		Text t = { 0 };
		text_add(&t, "%.*s\n== Note from the player\n%s\n", (int) head, (const char*) data[3], note);
		if (t.s) {
			size_t n = t.n + sizes[3] - head;
			uint8_t* m = malloc(n);
			if (m) {
				memcpy(m, t.s, t.n);
				memcpy(m + t.n, data[3] + head, sizes[3] - head);
				free(data[3]), data[3] = m, sizes[3] = n;
			}
			free(t.s);
		}
	}
	if (ok) ok = zip_write(bugPend.zip, names, data, sizes, bugPend.nf);
	for (int i = 0; i < bugPend.nf; ++i) free(data[i]), remove(bugPend.paths[i]);
	if (!ok) remove(bugPend.zip);
	fprintf(stderr, "bug report: %s %s (%llu frames back%s)\n", bugPend.zip, ok ? "saved" : "failed", (unsigned long long) bugPend.back,
	        note && note[0] ? ", with a note" : "");
	if (ok) snprintf(out, outSize, "bug-reports/%s.zip", bugPend.base);
	else snprintf(out, outSize, tr("Couldn't save the bug report."));
	return ok;
}

void game_app_report_shot(const Config* c, char* out, size_t size) {
	char dir[1100];
	snprintf(dir, sizeof(dir), "%s/bug-reports", c->assetDir);
	mkdirs(dir);
	snprintf(out, size, "%s/.app-screens.png", dir);
}

bool game_app_report(const Config* c, const char* note, const char* shotPng, char* out, size_t outSize) {
	char dir[1100], stamp[32], date[64], base[80], names[2][120], zip[1500];
	snprintf(dir, sizeof(dir), "%s/bug-reports", c->assetDir);
	mkdirs(dir);
	write_bug_readme(dir);
	time_t now = time(NULL);
	struct tm tm;
	localtime_r(&now, &tm);
	strftime(stamp, sizeof(stamp), "%Y-%m-%d_%H-%M-%S", &tm);
	strftime(date, sizeof(date), "%Y-%m-%d %H:%M:%S", &tm);
	snprintf(base, sizeof(base), "RetroDS-%s", stamp);
	snprintf(names[0], sizeof(names[0]), "%s-info.txt", base);
	snprintf(names[1], sizeof(names[1]), "%s-screens.png", base);
	snprintf(zip, sizeof(zip), "%s/%s.zip", dir, base);
	Text t = { 0 };
#ifdef RETRODS_VERSION
	text_add(&t, "RetroDS %s bug report, %s\n", RETRODS_VERSION, date);
#endif
	text_add(&t, "Made from the game list (Settings > System): the app, with no game running. No state and no keys.\n\n");
	if (note && note[0]) text_add(&t, "== Note from the player\n%s\n\n", note);
	info_device(&t, false);
	text_add(&t, "\n== Settings\n");
	for (int i = 0; i < config_setting_count(); ++i) {
		char lines[2][2][24];
		int n = config_setting_lines(c, config_setting_at(i), lines);
		for (int k = 0; k < n; ++k) text_add(&t, "%s = %s\n", lines[k][0], lines[k][1]);
	}
	text_add(&t, "ROM folder: %s\n", c->romDir[0] ? c->romDir : "(not set)");
	info_log(&t);
	const char* zn[2] = { names[0], names[1] };
	uint8_t* data[2] = { (uint8_t*) t.s, NULL };
	size_t sizes[2] = { t.n, 0 };
	int nf = 1;
	if (shotPng && shotPng[0] && (data[1] = read_whole(shotPng, &sizes[1])) != NULL) nf = 2;
	bool ok = t.s && zip_write(zip, zn, data, sizes, nf);
	free(data[1]);
	free(t.s);
	if (shotPng && shotPng[0]) remove(shotPng);
	if (!ok) remove(zip);
	fprintf(stderr, "bug report: %s %s (the app, no game running%s%s)\n", zip, ok ? "saved" : "failed", nf == 2 ? ", with the screens' picture" : "",
	        note && note[0] ? ", with a note" : "");
	if (ok) snprintf(out, outSize, "bug-reports/%s.zip", base);
	else snprintf(out, outSize, "%s", tr("Couldn't save the bug report."));
	return ok;
}

static void auto_save(void) {
	if (!cfg->autoSave) return;
	if (state_save(gp.autoState)) {
		save_thumbs();
		fprintf(stderr, "auto-saved %s\n", gp.autoState);
	} else {
		fprintf(stderr, "auto-save failed\n");
	}
}

/* The app is being put in the background (Android may kill it there):
 * keep a resume point. Called between frames, from ui_events. */
/* ---- <state_dir>/<game>.played (#170): how long the game has been played in all and when it
 * was last, for its page in the game list; the achievements as they stand go in it too (ra.c).
 * Counted while the game is open and in front (the pause menu too), written as it closes and
 * when RetroDS goes to the background, where Android may end it without a word. In a scripted
 * run it's the frames played, so a test's file is the same every time. */
static Uint64 playMark;       /* counted from here (SDL's ms; 0: not counting) */
static unsigned long long playFrames; /* (a scripted run: the frames counted so far) */
static void played_path(char* out, size_t n) {
	snprintf(out, n, "%s/%s.played", cfg->stateDir, gp.base);
}
static void played_begin(void) {
	playMark = SDL_GetTicks64() + 1, playFrames = frameCount;
}
static void played_write(void) {
	if (!playMark) return;
	long add = ui_scripted() ? (long) ((frameCount - playFrames) / 60) : (long) ((SDL_GetTicks64() + 1 - playMark) / 1000);
	playMark += (Uint64) add * 1000, playFrames += (unsigned long long) add * 60;
	char file[1300], v[40];
	const char* header = "# written by RetroDS as the game closes: its play time, and its achievements for its page in the game list";
	played_path(file, sizeof(file));
	long was = kv_get(file, "seconds", v, sizeof(v)) ? atol(v) : 0;
	snprintf(v, sizeof(v), "%ld", was + add);
	kv_set(file, "seconds", v, header);
	snprintf(v, sizeof(v), "%lld", (long long) gamepage_now());
	kv_set(file, "last", v, header);
	char list[1300];
	snprintf(list, sizeof(list), "%s/%s.achievements", cfg->stateDir, gp.base);
	ra_page_record(file, list);
	fprintf(stderr, "played: %ld s more, %ld s in all\n", add, was + add);
}

static void on_background(void) {
	if (blow_asking()) return; /* (#268: Android's question over a game about to start) */
	auto_save();
	played_write();
	playMark = 0; /* (not counted while RetroDS isn't in front) */
	if (bugPend.pending) {
		/* (Android may kill the app there: a report waiting for its note saved with what's typed) */
		char out[200];
		bug_finish(noteOpen ? noteText : "", out, sizeof(out));
		if (noteOpen) noteOpen = false, menuNote[0] = 0;
	}
}


/* Back from Home / the app switcher: paused, rather than straight into the action. */
static void on_foreground(void) {
	if (blow_asking()) return;
	played_begin();
	if (!menuOpen) open_menu();
}

static const uint32_t* map_px(int idx) {
	return idx == STILL_IDX ? (stillValid ? stillPx : NULL) : mapRes.frames[idx];
}

/* (set to upload the picture shown again: the textures were made again) */
static const uint32_t* stitch_compose(const uint32_t* px);
static void upload_map_frame(int idx) {
	const uint32_t* px = map_px(idx);
	if ((idx == mapShownIdx && !mapReupload) || !px) return;
	if (stitch_on()) px = stitch_compose(px);
	mapReupload = false;
	for (int i = 0; i < nViews; ++i) ui_update_texture(mapTex[i], px, mapW * 4);
	mapShownIdx = idx;
}

static int cmp_u32(const void* a, const void* b) {
	uint32_t x = *(const uint32_t*) a, y = *(const uint32_t*) b;
	return x < y ? -1 : x > y;
}

/* Builds the still map for "Map Animations: Off" into out (w * h), and marks
 * the pixels that animate in mask. Each animated spot (pixels that change,
 * grouped when they're within a few pixels of each other) is taken from the
 * frame where it is most visible: its brightest state (a marker that blinks
 * on and off, a pulsing glow at its peak), with STILL_RED its reddest if it
 * has red in it, or with STILL_COVER the state that
 * covers the most pixels unlike the spot's surroundings, ties going to the
 * one with the most contrast. */
static void compose_still(const MapResult* r, int pick, uint32_t* out, unsigned char* mask) {
	int n = r->nFrames, w = r->w, h = r->h, wh = w * h;
	memcpy(out, r->frames[0], (size_t) wh * 4);
	memset(mask, 0, (size_t) wh);
	if (n < 2 || pick == STILL_FIRST) return;
	for (int i = 0; i < wh; ++i) {
		uint32_t p = r->frames[0][i] & 0xFFFFFF;
		for (int f = 1; f < n && !mask[i]; ++f) mask[i] = (r->frames[f][i] & 0xFFFFFF) != p;
	}
	int* label = calloc((size_t) wh, sizeof(int));
	int* queue = malloc((size_t) wh * sizeof(int));
	if (!label || !queue) {
		free(label);
		free(queue);
		return;
	}
	static uint32_t sample[4096];
	const int R = 3; /* animated pixels this close belong to the same spot */
	int spots = 0;
	for (int seed = 0; seed < wh; ++seed) {
		if (!mask[seed] || label[seed]) continue;
		/* flood-fill one spot; list its pixels in queue[0..len) */
		int id = ++spots, len = 0, head = 0;
		int x0 = w, y0 = h, x1 = 0, y1 = 0;
		label[seed] = id;
		queue[len++] = seed;
		while (head < len) {
			int p = queue[head++], px = p % w, py = p / w;
			x0 = SDL_min(x0, px), x1 = SDL_max(x1, px), y0 = SDL_min(y0, py), y1 = SDL_max(y1, py);
			for (int dy = -R; dy <= R; ++dy) {
				for (int dx = -R; dx <= R; ++dx) {
					int nx = px + dx, ny = py + dy;
					if (nx < 0 || ny < 0 || nx >= w || ny >= h) continue;
					int q = ny * w + nx;
					if (mask[q] && !label[q]) label[q] = id, queue[len++] = q;
				}
			}
		}
		x0 = SDL_max(x0 - 2, 0), y0 = SDL_max(y0 - 2, 0), x1 = SDL_min(x1 + 2, w - 1), y1 = SDL_min(y1 + 2, h - 1);
		/* the surroundings' colour: most common still pixel around the spot */
		uint32_t bg = 0;
		if (pick == STILL_COVER) {
			int ns = 0;
			for (int y = y0; y <= y1; ++y) {
				for (int x = x0; x <= x1 && ns < (int) SDL_arraysize(sample); ++x) {
					if (!mask[y * w + x]) sample[ns++] = r->frames[0][y * w + x] & 0xFFFFFF;
				}
			}
			qsort(sample, ns, sizeof(sample[0]), cmp_u32);
			for (int i = 0, run = 0, top = 0; i < ns; ++i) {
				run = i && sample[i] == sample[i - 1] ? run + 1 : 1;
				if (run > top) top = run, bg = sample[i];
			}
		}
		int best = 0;
		long bestA = -1, bestB = -1;
		/* STILL_RED: a spot with real red in any frame is judged by how red it
		 * is (red above the mean of green and blue, summed); else brightest */
		bool red = false;
		for (int f = 0; f < n && pick == STILL_RED && !red; ++f) {
			for (int i = 0; i < len && !red; ++i) {
				uint32_t p = r->frames[f][queue[i]];
				int pr = p & 0xFF, pg = (p >> 8) & 0xFF, pb = (p >> 16) & 0xFF;
				red = pr - (pg > pb ? pg : pb) > 80;
			}
		}
		for (int f = 0; f < n; ++f) {
			const uint32_t* fr = r->frames[f];
			long a = 0, b = 0;
			for (int i = 0; i < len; ++i) {
				uint32_t p = fr[queue[i]];
				if (pick == STILL_COVER) a += (p & 0xFFFFFF) != bg;
				else if (red) a += SDL_max(0, (int) (p & 0xFF) - (int) (((p >> 8) & 0xFF) + ((p >> 16) & 0xFF)) / 2);
				else a += (p & 0xFF) + ((p >> 8) & 0xFF) + ((p >> 16) & 0xFF);
			}
			if (pick == STILL_COVER) {
				for (int y = y0; y <= y1; ++y) {
					for (int x = x0; x <= x1; ++x) {
						uint32_t p = fr[y * w + x];
						if (x < x1) {
							uint32_t q = fr[y * w + x + 1];
							for (int c = 0; c < 24; c += 8) b += abs((int) ((p >> c) & 0xFF) - (int) ((q >> c) & 0xFF));
						}
						if (y < y1) {
							uint32_t q = fr[(y + 1) * w + x];
							for (int c = 0; c < 24; c += 8) b += abs((int) ((p >> c) & 0xFF) - (int) ((q >> c) & 0xFF));
						}
					}
				}
			}
			if (a > bestA || (a == bestA && b > bestB)) best = f, bestA = a, bestB = b;
		}
		for (int i = 0; i < len; ++i) out[queue[i]] = r->frames[best][queue[i]];
	}
	free(label);
	free(queue);
}

/* After a fresh capture: rebuild the still map. A capture that only differs
 * from the one on screen where the markers animate (a pulse caught at
 * another point of its loop) keeps the old still, so it doesn't jump around
 * every time the map is refreshed. Returns true if the still changed. */
static bool stillStale; /* stillPx is from an older map (built only when it's shown) */
/* The map animates, unless the game's is always still */
static bool map_anim(void) {
	const MapProfile* p = mc ? mapcap_profile(mc) : NULL;
	return !(p && p->mapStill);
}

static bool update_still(void) {
	int w = mapRes.w, h = mapRes.h, wh = w * h;
	uint32_t* px = malloc((size_t) wh * 4);
	unsigned char* mask = malloc((size_t) wh);
	if (!px || !mask) {
		free(px);
		free(mask);
		return false;
	}
	const MapProfile* prof = mc ? mapcap_profile(mc) : NULL;
	compose_still(&mapRes, prof ? (int) prof->stillPick : STILL_BRIGHT, px, mask);
	if (stillValid && stillW == w && stillH == h) {
		bool same = true;
		for (int i = 0; i < wh && same; ++i) same = px[i] == stillPx[i] || mask[i];
		if (same) {
			free(px);
			free(mask);
			return false;
		}
	}
	free(stillPx);
	free(mask);
	stillPx = px, stillW = w, stillH = h, stillValid = true;
	return true;
}

/* A new map picture in mapRes (a capture; or one kept with a save state,
 * `fresh` false) */
static void map_show_new(bool fresh) {
	mapInactive = false;
	mapShownIdx = -1;
	/* (pages, a few seconds each: Fire Emblem's unit status; they
	 * keep turning at their pace through new captures) */
	bool pages = mapRes.nFrames > 1 && mapRes.frameStep >= 60;
	if (!pages) mapAnimStart = frameCount;
	/* the still (each marker frozen) is only shown with map animations
	 * off, and building it is real work: only then */
	bool stillChanged = false;
	stillStale = map_anim();
	if (!stillStale) stillChanged = update_still();
	int first = pages ? map_anim_index() : 0;
	upload_map_frame(map_anim() ? first : STILL_IDX);
	if (debug) fprintf(stderr, "frame %llu: map %s (%d frame(s) %d apart%s)\n", (unsigned long long) frameCount, fresh ? "updated" : "from the save state",
	                   mapRes.nFrames, mapRes.frameStep, stillStale ? "" : stillChanged ? ", still changed" : ", still unchanged");
}

/* a profile's own live picture is up (liveView): drawn as it is */

static bool frame_is_dark(const uint32_t* fb) {
	int bright = 0, total = 0;
	for (int i = 0; i < emu.w * emu.h; i += 7) {
		uint32_t c = fb[i];
		int lum = ((c & 0xFF) + ((c >> 8) & 0xFF) * 2 + ((c >> 16) & 0xFF)) >> 2;
		bright += lum > 40;
		++total;
	}
	return bright * 40 < total;
}

/* #178: what crosses the gap in a scene (A Link to the Past's title sword
 * in its intro, ALTTP-14; Yoshi's Island's Toadies, YI-19) takes the second
 * screen to be above the game's. With the game on the top screen, the game
 * goes to the lower screen for the scene, then back; nothing changes with
 * the game below, and the player's Game screen is kept as it was. */
static bool sceneBelow;      /* the game is on the lower screen for a scene */

int game_screen(void) {
	if (nScreens < 2) return 0;
	return cfg->swap || sceneBelow ? 1 : 0;
}

/* Frame pacing. The GBA runs at 59.73 frames a second; a 60 Hz screen then
 * shows one frame twice about every 3.7 s (a small, regular stutter).
 * "Match Display Rate" runs the game at the display's rate instead when it's
 * within 1.5% (60 Hz: 0.46% faster, sound resampled to match, a pitch change
 * nobody hears), and presents the game's screen in step with the display
 * (vsync), so each frame gets exactly one refresh. */
static double frameSec = 1.0 / SNES_FPS_NTSC;
static int clipRate; /* the sound's rate for video clips (0: none) */
static double pacedHz;    /* the game's rate when matched to a display (its refresh / pacedEvery), else 0 */
static int pacedView = -1, pacedEvery = 1; /* the view presented in step, and every how many refreshes */
static double audioSpeed = 1.0; /* emulated time per real time */
static AudioRate audioRate; /* the sound's small change of rate (audiorate.h), learnt over the run */

/* ---- Keeping the game and its sound going while a frame's present is held
 * up (issue #50). On one player's RG DS Plus (ROCKNIX, a second SD card),
 * presenting a frame stalled for half a second every few seconds: the
 * graphics driver waiting for sway to give a buffer back. Nothing in RetroDS
 * can make the screen take the frame sooner, but the emulator isn't needed
 * for presenting: once a present has taken 1.5 frames, this thread runs the
 * game's frames on time with the last keys held (run_frame, as the frame
 * buffer's worker does, so the bug log keeps every frame's keys) and hands
 * their sound over, until the present returns. The picture freezes for the
 * stall and then carries on from where the game is; the sound doesn't
 * break and the game doesn't fall behind. Not run: RetroAchievements'
 * frame check (main thread only), the rewind buffer's states, the map's
 * room checks; those carry on with the next frame. keep_sound = 0: off. */
static struct {
	pthread_t thread;
	pthread_mutex_t lock;
	pthread_cond_t cond;
	bool started, quit, armed, running;
	Uint64 armedAt;
	uint32_t keys;
	int ran;      /* frames run while armed */
	int ahead;    /* frames already emulated ahead when armed (the frame buffer's) */
	double ms;    /* how long the present took, as the keeper saw it */
	SDL_AudioDeviceID audio;
	int outRate, maxQueued;
	SDL_AudioStream* conv;
	int convFrom;
} keeper = { .lock = PTHREAD_MUTEX_INITIALIZER, .cond = PTHREAD_COND_INITIALIZER };

/* the frames' sound, converted as the main loop does (not fast-forwarding,
 * not matched: none of its other adjustments apply) */
static void keeper_audio(void) {
	static int16_t in[4096 * 2], out[8192 * 2];
	size_t got;
	while ((got = emu_audio_read(&emu, in, 4096)) > 0) {
		if (!keeper.audio) continue;
		if ((int) (SDL_GetQueuedAudioSize(keeper.audio) / 4) > keeper.maxQueued) continue;
		int rate = (int) lround(emu_audio_rate(&emu) * audioSpeed);
		if (rate != keeper.convFrom || !keeper.conv) {
			if (keeper.conv) SDL_FreeAudioStream(keeper.conv);
			keeper.conv = SDL_NewAudioStream(AUDIO_S16SYS, 2, rate, AUDIO_S16SYS, 2, keeper.outRate);
			keeper.convFrom = rate;
		}
		if (!keeper.conv) continue;
		SDL_AudioStreamPut(keeper.conv, in, (int) got * 4);
		int bytes;
		while ((bytes = SDL_AudioStreamGet(keeper.conv, out, sizeof(out))) > 0) {
			int vol = ui_volume();
			if (vol < 100) {
				int gain = vol * vol * 65536 / 10000;
				for (int k = 0; k < bytes / 2; ++k) out[k] = (int16_t) (out[k] * gain >> 16);
			}
			SDL_QueueAudio(keeper.audio, out, bytes);
		}
	}
}

static void* keeper_worker(void* arg) {
	(void) arg;
	const double freq = (double) SDL_GetPerformanceFrequency();
	pthread_mutex_lock(&keeper.lock);
	for (;;) {
		while (!keeper.armed && !keeper.quit) pthread_cond_wait(&keeper.cond, &keeper.lock);
		if (keeper.quit) break;
		Uint64 t0 = keeper.armedAt;
		int n = 0;
		while (keeper.armed && !keeper.quit) {
			/* the first frame once the present has taken 1.5 frames (one more if the
			 * frame buffer's worker already ran the next), then one a frame */
			double due = (1.5 + keeper.ahead + n) * frameSec, now = (double) (SDL_GetPerformanceCounter() - t0) / freq;
			if (now < due) {
				struct timespec ts;
				clock_gettime(CLOCK_REALTIME, &ts);
				long ns = (long) ((due - now) * 1e9);
				ts.tv_sec += (ts.tv_nsec + ns) / 1000000000L;
				ts.tv_nsec = (ts.tv_nsec + ns) % 1000000000L;
				pthread_cond_timedwait(&keeper.cond, &keeper.lock, &ts);
				continue;
			}
			keeper.running = true;
			uint32_t keys = keeper.keys;
			pthread_mutex_unlock(&keeper.lock);
			/* (a frame the frame buffer's worker is running comes first) */
			pthread_mutex_lock(&ahead.lock);
			while (ahead.busy) pthread_cond_wait(&ahead.cond, &ahead.lock);
			pthread_mutex_unlock(&ahead.lock);
			run_frame(keys, 0); /* (frames nobody sees: none run ahead) */
			keeper_audio();
			pthread_mutex_lock(&keeper.lock);
			keeper.running = false;
			++keeper.ran;
			++n;
			pthread_cond_broadcast(&keeper.cond);
		}
	}
	pthread_mutex_unlock(&keeper.lock);
	return NULL;
}

/* Before a present: the keeper may run frames until keeper_disarm. */
static void keeper_arm(uint32_t keys, SDL_AudioDeviceID audio, int outRate, int maxQueued, int ahead) {
	pthread_mutex_lock(&keeper.lock);
	if (!keeper.started) {
		keeper.quit = false;
		keeper.started = pthread_create(&keeper.thread, NULL, keeper_worker, NULL) == 0;
	}
	if (keeper.started) {
		keeper.keys = keys;
		keeper.audio = audio, keeper.outRate = outRate, keeper.maxQueued = maxQueued;
		keeper.armedAt = SDL_GetPerformanceCounter();
		keeper.ran = 0;
		keeper.ahead = ahead;
		keeper.armed = true;
		pthread_cond_broadcast(&keeper.cond);
	}
	pthread_mutex_unlock(&keeper.lock);
}

/* After the present: the emulator is the loop's again; the frames run meanwhile. */
static int keeper_disarm(void) {
	pthread_mutex_lock(&keeper.lock);
	keeper.armed = false;
	pthread_cond_broadcast(&keeper.cond);
	while (keeper.running) pthread_cond_wait(&keeper.cond, &keeper.lock);
	int n = keeper.ran;
	keeper.ran = 0;
	pthread_mutex_unlock(&keeper.lock);
	return n;
}

static void keeper_stop(void) {
	pthread_mutex_lock(&keeper.lock);
	bool started = keeper.started;
	keeper.armed = false;
	keeper.quit = true;
	pthread_cond_broadcast(&keeper.cond);
	pthread_mutex_unlock(&keeper.lock);
	if (started) pthread_join(keeper.thread, NULL);
	keeper.started = false;
	if (keeper.conv) SDL_FreeAudioStream(keeper.conv);
	keeper.conv = NULL, keeper.convFrom = 0;
}
/* Matched, a frame that misses its refresh waits for the next one, and the
 * time is never made up: the game slows down (the GBA's rate catches up
 * after a slow frame). A game that keeps missing (three seconds in a row
 * with 3 or more) goes back to the GBA's rate until the setting is turned
 * on again or the game is started again (pacedFallback). */
static int pacedMisses, pacedMissSecs;

static void pacing_update(void) {
	/* the game's screen's display, else (its rate not known: the Duo's
	 * second display, a surface of its own) the other screen's */
	int view = nScreens > 0 ? screens[game_screen()].view : -1;
	double hz = view >= 0 ? ui_display_hz(view) : 0;
	if (hz <= 0 && nScreens == 2) view = screens[1 - game_screen()].view, hz = ui_display_hz(view);
	pacedHz = 0, pacedView = -1, pacedEvery = 1;
	pacedMisses = pacedMissSecs = 0;
	/* matched at the display's rate (the setting), or at a half, third or
	 * quarter of it whatever the setting: a 120 Hz display with the game's
	 * own clock gave each frame one, two or three refreshes (judder; the
	 * Duo's 120 Hz mode), matched each frame gets two */
	for (int k = 1; k <= 4 && !pacedFallback && hz > 0; ++k) {
		if ((k == 1 ? cfg->matchDisplay : true) && fabs(hz / k / game_fps() - 1) <= 0.015) {
			pacedHz = hz / k, pacedView = view, pacedEvery = k;
			break;
		}
	}
	frameSec = 1.0 / (pacedHz > 0 ? pacedHz : game_fps());
	audioSpeed = pacedHz > 0 ? pacedHz / game_fps() : 1.0;
	fprintf(stderr, "frame pacing: display %.3f Hz (every %d refresh(es)), game %.3f frames a second (%s)\n", hz, pacedEvery, 1.0 / frameSec,
	        pacedHz > 0 ? "matched to the display" : cfg->matchDisplay && pacedFallback ? "the game's rate: frames kept missing the display's refresh" :
	        cfg->matchDisplay ? "display too far off to match" : "the game's rate");
}

/* Rewind (hold L2): mGBA's rewind buffer, a state every second frame,
 * rewind_seconds long (default 30 s: 900 states, each kept as its
 * difference from the next, a few MB). */
static int rewindTick;
static bool wasRewinding;

/* Rewind (L2) and fast forward (R2) are the SNES's: a PlayStation game
 * uses L2 and R2 itself (owner, Nov 25, 2026) */
static bool rewind_on(void) {
	return cfg->rewind && emu.sys && emu.sys->rewindKeys;
}
static bool ff_on(void) {
	return cfg->fastForward && emu.sys && emu.sys->rewindKeys;
}

static void rewind_setup(void) {
	emu_rewind_deinit();
	rewindTick = 0;
	if (!rewind_on() || !emu.core) return;
	int secs = cfg->rewindSeconds < 5 ? 5 : cfg->rewindSeconds > 300 ? 300 : cfg->rewindSeconds;
	emu_rewind_init(&emu, (size_t) secs * 30);
	fprintf(stderr, "rewind: %d s (%d states)\n", secs, secs * 30);
}

/* ff_speed as retrods.cfg writes it: a number, or max (0, as atoi reads it) */
static const char* ff_speed_name(const Config* c) {
	static char s[12];
	if (c->ffSpeed <= 0) return "max";
	snprintf(s, sizeof(s), "%d", c->ffSpeed);
	return s;
}

/* Display choices made in the menu are remembered for next time (and the
 * game list's Performance setting: prefs_save from library.c). */
void save_prefs(void) {
	prefs_save(cfg);
}

void prefs_save(Config* cfg) {
	/* what the settings table doesn't hold (it writes its own lines: the game
	 * list's Settings, the pause menu): the quick bar's pin, the shader the
	 * hotkey turns back on, the generated bezel's colours. Every other line
	 * stays (config_kv_update). */
	char prefs[1100];
	snprintf(prefs, sizeof(prefs), "%s/prefs.cfg", cfg->stateDir);
	const char* kv[4][2] = {
		{ "quick_bar_pinned", cfg->barPinned ? "1" : "0" },
		{ "shader_last", shaderNames[cfg->shaderLast > SH_OFF && cfg->shaderLast < SH_COUNT ? cfg->shaderLast : SH_SCANLINES] },
		{ "bezel_inner", cfg->bezelInner },
		{ "bezel_outer", cfg->bezelOuter },
	};
	config_kv_update(prefs, "# written by retrods's menus; overrides retrods.cfg", 4, kv);
}

static bool gameTexAll = true; /* upload the game's frame to every view next time */
/* On two screens, a game whose screen is a setting of its own (its module's
 * screenKey: a Dreamcast game's dc_game_screen), not swap's: that setting, in
 * cfg. NULL: swap's. */
static bool* ownScreen;
static bool ownSwapChosenWas; /* (swapChosen before it, put back when the game ends) */

/* #178: the scene's swap (the owner's pick, Dec 20, 2026: A). The game
 * moves only while its own picture is black, so nobody sees it move: the
 * two scenes start and end on black (A Link to the Past from power-on, and
 * its cut to black at Start on the title; Yoshi's Island's fade out before
 * the Toadies, and the retry question's fade once answered). */
static int sceneWait;         /* frames waited for the game's picture to be black */
static bool sceneNow = true;  /* the next change at once: a game's start, a state loaded */
#define SCENE_WAIT 120        /* (at most 2 s for the black, then anyway) */

/* the game's picture is black: nothing on it can be seen move (a fade's
 * end; a few letters on black, the retry question, aren't) */
static bool scene_black(void) {
	if (!emu.fb) return true;
	for (int i = 0; i < emu.w * emu.h; i += 3) {
		uint32_t c = emu.fb[i];
		if ((c & 0xFF) > 24 || ((c >> 8) & 0xFF) > 24 || ((c >> 16) & 0xFF) > 24) return false;
	}
	return true;
}

/* once a frame, after the module's tick, before the frame's upload */
/* a module's second screen played on to its sides: a swipe in from them is the
 * game's, not Android's back gesture. Not while a menu of ours is up */
static void edges_update(bool over) {
	static int last; /* a bit a view */
	const int want = !over && !menuOpen && gm->edges && gm->edges() ? 1 << screens[1 - game_screen()].view : 0;
	if (want == last) return;
	last = want;
	fprintf(stderr, "edges: %s\n", want ? "the second screen's are the game's" : "Android's again");
#ifdef __ANDROID__
	android_game_edges(want & 1, want & 2);
#endif
}

static void scene_update(void) {
	if (nScreens < 2 || cfg->swap) {
		/* (the game below anyway; the player's own swap back up: at once) */
		sceneBelow = false, sceneWait = 0, sceneNow = true;
		return;
	}
	bool want = gm->scene_below && gm->scene_below();
	if (want == sceneBelow) {
		sceneWait = 0, sceneNow = false;
		return;
	}
	if (!sceneNow && !scene_black() && ++sceneWait < SCENE_WAIT) return;
	sceneWait = 0, sceneNow = false;
	sceneBelow = want;
	fprintf(stderr, "screens: the game on the %s screen for %s (#178)\n", want ? "lower" : "top", gm->scene ? gm->scene : "a scene");
	/* (the frame goes to every view: the one the game moves to may be old) */
	if (emu.fb) {
		int w, h;
		const uint32_t* px = game_picture(&w, &h);
		game_tex_fit(w, h);
		for (int i = 0; i < nViews; ++i) ui_update_texture(gameTex[i], px, w * 4);
	}
	pacing_update(); /* (paced by the game's screen's display: it moved, issue #21) */
}

static void swap_screens(void) {
	/* the game moves to the other view, whose copy of the frame may be old
	 * (frames go only where the game is shown; the menu uploads none) */
	if (emu.fb) {
		int w, h;
		const uint32_t* px = game_picture(&w, &h);
		game_tex_fit(w, h);
		for (int i = 0; i < nViews; ++i) ui_update_texture(gameTex[i], px, w * 4);
	}
	if (nScreens < 2) {
		singleShowsMap = !singleShowsMap;
		return;
	}
	cfg->swap = !cfg->swap;
	cfg->swapChosen = true;
	if (ownScreen) {
		*ownScreen = cfg->swap;
		commit_current(gm->screenKey); /* (the Dreamcast's own: the other games' screen stays) */
	} else {
		commit_current("swap"); /* (the layer in force: this game's own, or all games') */
	}
	pacing_update(); /* (paced by the game's screen's display: it moved, issue #21) */
}

/* Display > Shader, or the shader hotkey */
#define SHADER_SUBPIXELS(sh) ((sh) >= SH_SUB_LIGHT && (sh) <= SH_SUB_STRONG)
static void set_shader(int sh) {
	bool subBefore = SHADER_SUBPIXELS(cfg->shader);
	cfg->shader = sh;
	if (sh != SH_OFF) cfg->shaderLast = sh;
	ui_shader(cfg->shader);
	if (subBefore || SHADER_SUBPIXELS(cfg->shader)) rebuild_textures(); /* (the subpixels' brightening is in the colour table) */
	commit_current("shader");
	save_prefs();
}

/* ---- hotkeys (hotkeys.c): the hotkey button (HOME, SELECT, START or L3)
 * held with an action's button (Settings > Hotkeys, retrods.cfg).
 * SELECT or START as the hotkey still reach the game when tapped alone;
 * L3 tapped alone does nothing, as it does when it isn't the hotkey (#164). */
static void hotkeys_setup(void) {
	hotkeys_resolve(cfg, &hkMod, hkBtn, true);
	char line[200];
	int n = snprintf(line, sizeof(line), "hotkey: %s +", hotkeyBtnNames[hkMod]);
	for (int i = 0; i < HK_COUNT && n < (int) sizeof(line); ++i)
		n += snprintf(line + n, sizeof(line) - n, " %s %s%s", hotkeyNames[i], hkBtn[i] >= 0 ? hotkeyBtnNames[hkBtn[i]] : "none", i + 1 < HK_COUNT ? "," : "");
	fprintf(stderr, "%s\n", line);
}

SDL_Color borderColor;

/* User overlay PNGs in <asset_dir>/overlays/, drawn over a whole screen
 * (transparent where the picture should show). A name is the parts that
 * apply, in this order, joined by dashes: the game's code (optional), the
 * screen (top or bottom; or, from before v1.5, primary: the game screen,
 * secondary: the other, which follow the picture when the screens are
 * swapped), the scaling (integer, fit, zoom, stretch; optional) and the
 * screen shapes (aspect or size, for screen_match; optional, and only
 * looked for while it's on and the screens' shapes differ). The most
 * specific found wins, top / bottom before primary / secondary at each step:
 *   <CODE>-<screen>-<scale>, <CODE>-<screen>,
 *   (the second screen only, older names: <CODE>-<scale>, <CODE>)
 *   <screen>-<scale>, <screen>
 * (load_overlay). wiki/Overlays.md explains them for players (top and bottom only). */

/* s: the physical screen (0 top, 1 bottom); which: what's on it (0 the game, 1 the second screen) */
static void load_overlay(int s, int which) {
	/* (4:3 as 4x3 in file names) */
	const char* scale = which ? cfg->mapScale : !strcmp(cfg->scale, "4:3") ? "4x3" : cfg->scale;
	char key[sizeof(overlayMode[0])];
	snprintf(key, sizeof(key), "%d|%s", which, scale);
	if (!strcmp(overlayMode[s], key)) return;
	snprintf(overlayMode[s], sizeof(overlayMode[s]), "%s", key);
	ui_free_image(overlayTex[s]);
	const char* sides[2] = { s == 1 && nScreens == 2 ? "bottom" : "top", which ? "secondary" : "primary" };
	char names[20][64];
	int n = 0;
	for (int g = 0; g < 2; ++g) { /* this game's, then every game's */
		char code[GAME_CODE_N + 1] = "";
		if (!g) snprintf(code, sizeof(code), "%s-", emu.gameCode);
		for (int k = 0; k < 2; ++k) snprintf(names[n++], 64, "%s%s-%s", code, sides[k], scale);
		for (int k = 0; k < 2; ++k) snprintf(names[n++], 64, "%s%s", code, sides[k]);
		if (!g && which) {
			snprintf(names[n++], 64, "%s-%s", emu.gameCode, scale); /* older names */
			snprintf(names[n++], 64, "%s", emu.gameCode);
		}
	}
	char path[1200];
	for (int i = 0; i < n; ++i) {
		snprintf(path, sizeof(path), "%s/overlays/%s.png", cfg->assetDir, names[i]);
		if (ui_load_image(path, overlayTex[s], &overlayW[s], &overlayH[s], true)) {
			if (debug) fprintf(stderr, "overlay (%s screen): %s\n", sides[0], path);
			return;
		}
	}
}

/* RetroDS's own bezel round screen s's picture (bezel.c): in the player's
 * colours and with their logo setting (Overlays: Generated; while the
 * colour picker is open, its colour as it's picked), or in the defaults
 * (a screen without a PNG in Overlays: Custom). Nothing where the picture
 * fills the screen. */
/* The profile, when the second screen takes touch (SM-7) */
static const MapProfile* touch_prof(void) {
	const MapProfile* p = mc ? mapcap_profile(mc) : NULL;
	return p && p->touch.scrollX && nScreens == 2 ? p : NULL;
}

static int round8(int v) {
	return (v + (v >= 0 ? 4 : -4)) / 8 * 8;
}

/* SM-7 with the whole map (touch.bgW): the frame's inside shows a window
 * of it, the game's own view moved by the drag */
static bool stitch_on(void) {
	const MapProfile* tp = touch_prof();
	return tp && tp->touch.bgW && mapRes.bigOk && mapRes.big && mapRes.page == 0 && viewPage == 0;
}

/* the window's top left in the whole map: the committed scroll, and the
 * drag under way; kept on the map (the game's own view always allowed) */
static void stitch_window(int* ox, int* oy) {
	const MapProfile* tp = touch_prof();
	int dx = viewDx, dy = viewDy;
	if (mapDrag) {
		SDL_Rect img = ui_image_rect(1 - game_screen(), mapW, mapH, cfg->mapScale);
		if (img.w > 0 && img.h > 0) dx -= (dragX - dragX0) * mapW / img.w, dy -= (dragY - dragY0) * mapH / img.h;
	}
	int bx = mapRes.bigX, by = mapRes.bigY;
	*ox = SDL_clamp(bx + dx, SDL_min(0, bx), SDL_max(mapRes.bigW - tp->touch.inner.w, bx));
	*oy = SDL_clamp(by + dy, SDL_min(0, by), SDL_max(mapRes.bigH - tp->touch.inner.h, by));
}

/* a captured frame with its inside from the whole map, at the window */
static const uint32_t* stitch_compose(const uint32_t* px) {
	static uint32_t* buf;
	static size_t cap;
	const MapProfile* tp = touch_prof();
	size_t n = (size_t) mapW * mapH;
	if (cap < n) {
		uint32_t* b = realloc(buf, n * sizeof(uint32_t));
		if (!b) return px;
		buf = b, cap = n;
	}
	memcpy(buf, px, n * sizeof(uint32_t));
	int ox, oy;
	stitch_window(&ox, &oy);
	int W = mapRes.bigW, H = mapRes.bigH;
	int cx = tp->touch.inner.x - tp->crop_x, cy = tp->touch.inner.y - tp->crop_y;
	for (int y = 0; y < tp->touch.inner.h && cy + y < mapH; ++y) {
		const uint32_t* row = &mapRes.big[(((oy + y) % H + H) % H) * W];
		for (int x = 0; x < tp->touch.inner.w && cx + x < mapW; ++x) buf[(cy + y) * mapW + cx + x] = row[((ox + x) % W + W) % W];
	}
	return buf;
}

/* the map shown again as it is (its window moved) */
static void map_reshow(void) {
	if (mapShownIdx < 0) return;
	mapReupload = true;
	upload_map_frame(mapShownIdx);
}

/* the screen RetroAchievements' notices slide in on: the second screen; for
 * Final Fantasy VI the game's (its second screen is the page being touched,
 * FF6-6) */
static int ra_screen(void) {
	return nScreens > 1 ? (gm->noticesOnGame ? game_screen() : 1 - game_screen()) : 0;
}

/* A touch on the second screen (SM-7): a drag scrolls the map, a tap on
 * the profile's plate switches the page; never the menu. 0: not the
 * second screen's; 1: taken; 2: taken, and the view changed (capture). */
static int map_touch(const Pointer* p) {
	if (gm->touch) {
		/* (its module's; what it doesn't take goes on to the capture's) */
		int t = gm->touch(p);
		if (t) return t;
	}
	const MapProfile* tp = touch_prof();
	if (!tp || (p->screen == game_screen() && !(mapDrag && p->kind != 1))) return 0;
	if (p->kind == 1) {
		mapDrag = mapShownIdx >= 0 && !logoForced;
		dragX0 = dragX = p->x, dragY0 = dragY = p->y;
		return 1;
	}
	if (!mapDrag) return 1;
	dragX = p->x, dragY = p->y;
	if (p->kind != 2) {
		if (stitch_on()) map_reshow(); /* (the whole map: the window follows the finger) */
		return 1;
	}
	if (stitch_on() && (abs(dragX - dragX0) > 8 || abs(dragY - dragY0) > 8)) {
		/* the whole map: the drag kept where it ended, no capture */
		int ox, oy;
		stitch_window(&ox, &oy);
		viewDx = ox - mapRes.bigX, viewDy = oy - mapRes.bigY;
		mapDrag = false;
		map_reshow();
		return 1;
	}
	mapDrag = false;
	int s = 1 - game_screen();
	SDL_Rect img = ui_image_rect(s, mapW, mapH, cfg->mapScale);
	if (img.w <= 0 || img.h <= 0) return 1;
	/* (SNES pixels) */
	int ddx = (dragX - dragX0) * mapW / img.w, ddy = (dragY - dragY0) * mapH / img.h;
	if (abs(ddx) < 4 && abs(ddy) < 4) {
		int sx = (dragX - img.x) * mapW / img.w + tp->crop_x, sy = (dragY - img.y) * mapH / img.h + tp->crop_y;
		const __typeof__(tp->touch.tap[0])* t = &tp->touch.tap[viewPage & 1];
		if (sx < t->x || sy < t->y || sx >= t->x + t->w || sy >= t->y + t->h) return 1;
		viewPage ^= 1, viewDx = viewDy = 0;
	} else if (viewPage == 0) {
		/* (the map follows the finger: the view goes the other way) */
		viewDx -= round8(ddx), viewDy -= round8(ddy);
	} else {
		return 1;
	}
	if (debug) fprintf(stderr, "map view: page %d, scrolled %d,%d\n", viewPage, viewDx, viewDy);
	mapcap_set_view(mc, viewPage, viewDx, viewDy);
	mapcap_cancel(mc);
	return 2;
}

/* While a drag is under way: the map's inside follows the finger (the
 * capture for where it ends replaces it) */
static void draw_drag_preview(int s) {
	const MapProfile* tp = touch_prof();
	if (!mapDrag || viewPage != 0 || !tp || stitch_on()) return;
	SDL_Rect img = ui_image_rect(s, mapW, mapH, cfg->mapScale);
	/* the frame's inside (crop coordinates): x 6 to 249, y 46 to 191 on screen */
	int ix0 = 6, iy0 = 46 - tp->crop_y, ix1 = 250, iy1 = 192 - tp->crop_y;
	SDL_Rect in = { img.x + ix0 * img.w / mapW, img.y + iy0 * img.h / mapH, 0, 0 };
	in.w = img.x + ix1 * img.w / mapW - in.x, in.h = img.y + iy1 * img.h / mapH - in.y;
	ui_fill(s, in, (SDL_Color) { 0, 0, 0, 255 });
	SDL_Rect clip = { in.x + screens[s].rect.x, in.y + screens[s].rect.y, in.w, in.h };
	ui_clip(s, &clip);
	/* only the frame's inside moves (the frame, the area's name and the
	 * plates stay where they are) */
	SDL_Rect src = { ix0, iy0, ix1 - ix0, iy1 - iy0 };
	SDL_Rect moved = { in.x + dragX - dragX0, in.y + dragY - dragY0, in.w, in.h };
	ui_image_part(s, mapTex, src, moved);
	ui_clip(s, NULL);
}

/* The suite's cover check (tools/regress.py, a check of type "cover"): with
 * RETRODS_NO_COVERS=1 nothing RetroDS draws over a part of the game's
 * picture is drawn (SM-6's rectangles, FF6-2's party list, SMW's item, YI-14's
 * map cover), so the same frame with and without shows how far each reaches.
 * A test's switch: no setting, never on a player's device. */
static bool covers_off(void) {
	static int off = -1;
	if (off < 0) {
		const char* e = getenv("RETRODS_NO_COVERS");
		off = e && e[0] == '1';
	}
	return off;
}

/* The screen pixels a run of the game's pixels [a, b) shows in, along one
 * axis (n of them drawn size screen pixels wide): those whose middles are
 * in it (nearest sampling's choice) and, where the picture is smoothed
 * (spread, ui_image_pixels_spread), those it bleeds into. *p0 first, *p1
 * one past the last. */
static void pic_run(int a, int b, int size, int n, double spread, int* p0, int* p1) {
	double v0 = (a - spread) * size / n - 0.5, v1 = (b + spread) * size / n - 0.5;
	*p0 = spread > 0 ? (int) floor(v0) + 1 : (int) ceil(v0);
	*p1 = (int) ceil(v1);
}

/* The profile's hide rectangles (SM-6), black over the game's picture:
 * every screen pixel any of them shows in, and no other */
static void draw_hud_hide(int s) {
	const MapProfile* p = mc ? mapcap_profile(mc) : gmOwn ? gm->capture : NULL;
	if (!hudHide || !p || picW <= 0 || picH <= 0) return;
	SDL_Rect img = ui_image_rect(s, picW, picH, game_scale());
	double spread = ui_image_pixels_spread(s, picW, picH, game_scale(), SHADER_ON);
	for (int i = 0; i < 2 && p->hide[i].w > 0; ++i) {
		int x0, x1, y0, y1;
		pic_run(p->hide[i].x, p->hide[i].x + p->hide[i].w, img.w, picW, spread, &x0, &x1);
		pic_run(p->hide[i].y, p->hide[i].y + p->hide[i].h, img.h, picH, spread, &y0, &y1);
		ui_fill(s, (SDL_Rect) { img.x + x0, img.y + y0, x1 - x0, y1 - y0 }, (SDL_Color) { 0, 0, 0, 255 });
	}
}

/* w x h: the picture inside (the game's, the map's or the logo's) */
static void draw_bezel(int s, const char* mode, bool defaults, int w, int h) {
	SDL_Rect r = ui_image_rect(s, w, h, mode), sr = screens[s].rect;
	/* (Zoom: the part on the screen) */
	int x0 = SDL_max(r.x, 0), y0 = SDL_max(r.y, 0), x1 = SDL_min(r.x + r.w, sr.w), y1 = SDL_min(r.y + r.h, sr.h);
	if (x0 <= 0 && y0 <= 0 && x1 >= sr.w && y1 >= sr.h) return;
	r = (SDL_Rect) { x0, y0, x1 - x0, y1 - y0 };
	uint32_t in = BEZEL_INNER_DEFAULT, out = BEZEL_OUTER_DEFAULT;
	bool logo = true;
	if (!defaults) {
		in = hex_rgb(cfg->bezelInner), out = hex_rgb(cfg->bezelOuter), logo = cfg->bezelLogo;
		if (pickWhich == 0) in = pick_rgb();
		if (pickWhich == 1) out = pick_rgb();
	}
	bool bottom = s == 1 && nScreens == 2;
	/* the logo by the hinge (below the top screen's picture, above the
	 * bottom one's); Screen Placement: Closest to Gap leaves no room there,
	 * so it's on the bottom screen only, below the picture (GEN-12) */
	bool above = bottom;
	char key[96];
	snprintf(key, sizeof(key), "%dx%d %d,%d,%d,%d %d%d %06X %06X %d", sr.w, sr.h, r.x, r.y, r.w, r.h, bottom, above, (unsigned) in, (unsigned) out, logo);
	if (strcmp(key, bezelKey[s])) {
		snprintf(bezelKey[s], sizeof(bezelKey[s]), "%s", key);
		ui_free_image(bezelTex[s]);
		Uint64 t0 = SDL_GetPerformanceCounter();
		SDL_Surface* srf = bezel_surface(sr.w, sr.h, r, above, in, out, logo);
		if (srf) ui_load_surface(srf, bezelTex[s], &bezelW[s], &bezelH[s], false);
		if (debug) fprintf(stderr, "bezel (%s screen): %s, %.1f ms\n", bottom ? "bottom" : "top", key,
		                   (SDL_GetPerformanceCounter() - t0) * 1000.0 / SDL_GetPerformanceFrequency());
	}
	if (bezelTex[s][0] || bezelTex[s][1]) ui_image(s, bezelTex[s], bezelW[s], bezelH[s], "stretch", NULL);
}

/* Overlays: on for this physical screen (one screen: the top one's setting) */
static bool overlay_on(int s) {
	return cfg->overlays != OVL_OFF && (cfg->overlays & (s == 1 && nScreens == 2 ? OVL_BOTTOM : OVL_TOP));
}

/* which: what's on the screen (0 the game, 1 the second screen) */
static void draw_overlay(int s, int which) {
	if (cfg->overlayMode == OVM_CUSTOM) {
		load_overlay(s, which);
		if (overlayTex[s][0] || overlayTex[s][1]) {
			ui_image(s, overlayTex[s], overlayW[s], overlayH[s], "stretch", NULL);
			return;
		}
	}
	/* round the second screen's picture: the map at its own size (a crop
	 * smaller than the SNES screen is scaled up on its own), else a whole
	 * SNES screen (the logo) */
	bool map = which && mapShownIdx >= 0 && !logoForced;
	int w = !which ? picW : map ? mapW : SNES_W, h = !which ? picH : map ? mapH : SNES_H;
	draw_bezel(s, which ? cfg->mapScale : cfg->scale, cfg->overlayMode != OVM_GENERATED, w, h);
}

/* Text size for the FPS counter and messages: fits the empty band (gap px tall)
 * above or below the picture, even in full-width scaling. */
static int small_text_px(int s, int gap) {
	return SDL_max(1, SDL_min(SDL_min(ui_px(s) - 1, 3), (gap - 6) / 7)); /* 7 rows tall, 3px margin each side */
}

/* Messages ("RESUMED", "STATE SAVED"...): bottom left of the touchscreen (the
 * bottom screen), in the band below the picture, at the FPS counter's size. */
bool shotPending; /* Take Screenshot: capture the next frame drawn */

/* a Chinese or Japanese character starts at t (kana, the ideographs, their
 * punctuation and full-width forms; not Hangul: Korean spaces its words) */
static bool osd_cjk(const char* t) {
	unsigned char c = (unsigned char) *t;
	return (c >= 0xE3 && c <= 0xE9) || c == 0xEF;
}
/* closing punctuation a line mustn't start with: 、。，：！？ */
static bool osd_closing(const char* t) {
	static const char* const close[] = { "\u3001", "\u3002", "\uFF0C", "\uFF1A", "\uFF01", "\uFF1F" };
	for (size_t k = 0; k < SDL_arraysize(close); ++k) {
		if (!strncmp(t, close[k], strlen(close[k]))) return true;
	}
	return false;
}

/* Where a notice too wide for one line breaks into two (#183): at a space,
 * or between Chinese or Japanese characters, the place nearest its middle
 * by width, so the wider line is as short as it can be. Worked out once a
 * notice. */
static int osd_split(const char* t, int cap) {
	static char last[512];
	static int at;
	if (!strcmp(t, last)) return at;
	snprintf(last, sizeof last, "%s", t);
	at = -1;
	int best = 1 << 30, prev = 0; /* (prev: where the character before i starts) */
	char a[512];
	for (int i = 1; t[i]; ++i) {
		if ((t[i] & 0xC0) == 0x80) continue; /* (inside a character) */
		const int before = prev;
		prev = i;
		if (t[i] != ' ' && (!(osd_cjk(t + i) || osd_cjk(t + before)) || osd_closing(t + i) || t[before] == ' ')) continue;
		snprintf(a, sizeof a, "%.*s", i, t);
		const char* b = t + i + (t[i] == ' ');
		int w = SDL_max(ui_font_width(TF_BOLD, cap, a), ui_font_width(TF_BOLD, cap, b));
		if (w < best) best = w, at = i;
	}
	return at;
}

static void draw_osd(void) {
	/* plain words, no box (the owner, Dec 7, 2026): centred at the foot of the
	 * screen where the menu hint sits, fading in and out, a soft dark glow
	 * behind them so they read over any picture, and for a save, a load, an
	 * undo or a resume the menu's own icon in front. Too wide for the screen
	 * even made smaller (a translation, the Thor's narrow bottom screen): on
	 * two lines (#183) */
	const char* osd = ui_osd_text();
	if (!osd || menuOpen || shotPending || barShown > 0) return; /* (the quick bar shows it) */
	float fade = ui_osd_fade();
	if (fade <= 0) return;
	int s = ui_touch_screen();
	SDL_Rect r = screens[s].rect;
	float px = ui_px(s);
	int m = px * 6, cap = px * 6, cy = r.h - m - (int) (cap * 3 + px * 2) / 2;
	int icon = osdIcon != PI_NONE && !strcmp(osd, osdIconFor) ? osdIcon : PI_NONE;
	int isz = cap * 17 / 10, gap = icon != PI_NONE ? cap * 7 / 10 : 0, iw = icon != PI_NONE ? isz : 0;
	int tw = ui_font_width(TF_BOLD, cap, osd);
	while (iw + gap + tw > r.w - m * 2 && cap > px * 3) {
		--cap;
		tw = ui_font_width(TF_BOLD, cap, osd);
		isz = cap * 17 / 10, gap = icon != PI_NONE ? cap * 7 / 10 : 0, iw = icon != PI_NONE ? isz : 0;
	}
	char line[2][512];
	int lines = 1, lw[2] = { tw, 0 };
	snprintf(line[0], sizeof line[0], "%s", osd);
	int at = iw + gap + tw > r.w - m * 2 ? osd_split(osd, (int) (px * 6)) : -1;
	if (at > 0) {
		lines = 2;
		snprintf(line[0], sizeof line[0], "%.*s", at, osd);
		snprintf(line[1], sizeof line[1], "%s", osd + at + (osd[at] == ' '));
		for (cap = px * 6;; --cap) {
			isz = cap * 17 / 10, gap = icon != PI_NONE ? cap * 7 / 10 : 0, iw = icon != PI_NONE ? isz : 0;
			lw[0] = ui_font_width(TF_BOLD, cap, line[0]), lw[1] = ui_font_width(TF_BOLD, cap, line[1]);
			if (iw + gap + SDL_max(lw[0], lw[1]) <= r.w - m * 2 || cap <= px * 3) break;
		}
		tw = SDL_max(lw[0], lw[1]);
		static char said[512]; /* (the log: once a notice) */
		if (strcmp(said, osd)) {
			snprintf(said, sizeof said, "%s", osd);
			fprintf(stderr, "notice on two lines: %d and %d px wide, %d to fit in (%s)\n", lw[0], lw[1], r.w - m * 2 - iw - gap,
			        tw <= r.w - m * 2 - iw - gap ? "fits" : "DOESN'T FIT");
		}
	}
	int lh = cap * 19 / 10; /* (the lines' distance: the first above the foot's line) */
	int x0 = (r.w - (iw + gap + tw)) / 2;
	SDL_Rect ib = { x0, cy - (lines - 1) * lh / 2 - isz / 2, isz, isz };
	/* the glow: the words and icon in black, a little round them, two rings */
	int d = SDL_max(1, (int) (px * 0.9f));
	for (int ring = 1; ring <= 2; ++ring) {
		Uint8 a = (Uint8) ((ring == 1 ? 70 : 34) * fade);
		SDL_Color sh = { 0, 0, 0, a };
		for (int k = 0; k < 8; ++k) {
			static const int ox[8] = { 1, 1, 0, -1, -1, -1, 0, 1 }, oy[8] = { 0, 1, 1, 1, 0, -1, -1, -1 };
			int dx = ox[k] * d * ring, dy = oy[k] * d * ring + d; /* (a touch lower: light from above) */
			for (int l = 0; l < lines; ++l) {
				int tx = x0 + iw + gap + (lines > 1 ? (tw - lw[l]) / 2 : 0);
				ui_font_text(s, TF_BOLD, tx + dx, cy - (lines - 1 - l) * lh + dy, cap, line[l], sh, -1);
			}
			if (icon != PI_NONE) pause_icon(s, icon, (SDL_Rect) { ib.x + dx, ib.y + dy, ib.w, ib.h }, isz, sh, sh);
		}
	}
	SDL_Color ink = { 255, 255, 255, (Uint8) (255 * fade) };
	if (icon != PI_NONE) pause_icon(s, icon, ib, isz, ink, (SDL_Color) { 0, 0, 0, 0 });
	for (int l = 0; l < lines; ++l) {
		int tx = x0 + iw + gap + (lines > 1 ? (tw - lw[l]) / 2 : 0);
		ui_font_text(s, TF_BOLD, tx, cy - (lines - 1 - l) * lh, cap, line[l], ink, -1);
	}
}

/* The game's logo at its own size (GEN-1) onto a cw x ch canvas: k canvas
 * pixels to a logo pixel (one GBA pixel each for an extracted logo),
 * centred, blended over what's there at `alpha` (255: opaque; the logo
 * alone, with nothing live to show, at half: LOGO_IDLE); with `top` (a HUD
 * above it), centred in the rows below that. A user's own logo too big
 * for that is shrunk to fit. False if there's no logo. */
#define LOGO_IDLE 128
static bool logo_draw(uint32_t* px, int cw, int ch, int k, int top, int alpha) {
	bool pixelArt = false;
	int sub = 1;
	SDL_Surface* lg = ui_logo_surface(cfg, romPath, emu.gameCode, &pixelArt, &sub);
	if (!lg) return false;
	int room = ch - top;
	if (room <= 0) {
		/* (no room below what fills the screen) */
		SDL_FreeSurface(lg);
		return false;
	}
	int w = SDL_max(1, lg->w * k / sub), h = SDL_max(1, lg->h * k / sub);
	if (sub > k) {
		/* a scraped logo at full resolution, onto a canvas with fewer
		 * pixels per GBA pixel: averaged down to them (GEN-11) */
		SDL_Surface* sm = ui_resample(lg, w, h);
		if (sm) SDL_FreeSurface(lg), lg = sm;
	}
	if (w > cw || h > room) {
		float sc = SDL_min((float) cw / lg->w, (float) room / lg->h);
		w = SDL_max(1, (int) (lg->w * sc)), h = SDL_max(1, (int) (lg->h * sc));
	}
	/* centred on the canvas, or with a HUD above it in the room below */
	int x0 = (cw - w) / 2, y0 = top ? top + (room - h) / 2 : (ch - h) / 2;
	SDL_LockSurface(lg);
	for (int y = 0; y < h; ++y) {
		const uint8_t* row = (const uint8_t*) lg->pixels + (size_t) (y * lg->h / h) * lg->pitch;
		for (int x = 0; x < w; ++x) {
			const uint8_t* p = row + (size_t) (x * lg->w / w) * 4; /* RGBA32: bytes R, G, B, A */
			int a = p[3] * alpha / 255;
			if (!a) continue;
			uint32_t* o = &px[(y0 + y) * cw + x0 + x];
			uint32_t out = 0xFF000000;
			for (int c = 0; c < 3; ++c) {
				int bg = (*o >> (c * 8)) & 0xFF;
				out |= (uint32_t) (bg + (p[c] - bg) * a / 255) << (c * 8); /* ABGR8888 */
			}
			*o = out;
		}
	}
	SDL_UnlockSurface(lg);
	SDL_FreeSurface(lg);
	return true;
}

/* The game's logo as a GBA screen would show it: centred on black in a
 * 240x160 picture, at half strength (nothing live to show), drawn with the second screen's scaling and the LCD grid.
 * Logos extracted from the ROM are at GBA resolution; a user's own logo
 * that's bigger stays a high-resolution image (logoCanvasTex NULL). */
/* a logo that is the console's whole picture (Donkey Kong Country's title
 * screen, DKC-6): shown as a TV shows the game's, 4:3 (Pixel Perfect: as it is) */
static bool logoWhole;
static SDL_Texture* logoOverTex[2]; /* (draw_logo_over's, made when first drawn) */

static void make_logo_canvas(void) {
	ui_free_image(logoCanvasTex);
	ui_free_image(logoOverTex);
	bool pixelArt = false;
	int sub = 1;
	SDL_Surface* lg = ui_logo_surface(cfg, romPath, emu.gameCode, &pixelArt, &sub);
	if (!lg) return;
	logoSub = sub;
	bool big = lg->w > SNES_W * sub || lg->h > SNES_H * sub;
	logoWhole = lg->w == SNES_W && lg->h == SNES_H;
	SDL_FreeSurface(lg);
	if (big) return;
	if (sub > 1) {
		/* a scraped logo at full resolution (GEN-11): the same picture at
		 * sub pixels per GBA pixel, smoothly scaled to the GBA picture's place */
		int cw = SNES_W * sub, ch = SNES_H * sub;
		uint32_t* big4 = malloc((size_t) cw * ch * 4);
		if (!big4) return;
		for (int i = 0; i < cw * ch; ++i) big4[i] = 0xFF000000u; /* (OLED black, the owner's choice) */
		logo_draw(big4, cw, ch, sub, 0, LOGO_IDLE);
		for (int i = 0; i < nViews; ++i) {
			logoCanvasTex[i] = SDL_CreateTexture(views[i].ren, SDL_PIXELFORMAT_ABGR8888, SDL_TEXTUREACCESS_STREAMING, cw, ch);
			if (!logoCanvasTex[i]) continue;
			SDL_SetTextureBlendMode(logoCanvasTex[i], SDL_BLENDMODE_NONE);
			SDL_SetTextureScaleMode(logoCanvasTex[i], SDL_ScaleModeLinear);
			ui_update_texture(logoCanvasTex[i], big4, cw * 4);
		}
		free(big4);
		return;
	}
	static uint32_t px[SNES_W * SNES_H];
	for (int i = 0; i < SNES_W * SNES_H; ++i) px[i] = 0xFF000000u; /* (OLED black, the owner's choice) */
	logo_draw(px, SNES_W, SNES_H, 1, 0, LOGO_IDLE);
	for (int i = 0; i < nViews; ++i) {
		logoCanvasTex[i] = SDL_CreateTexture(views[i].ren, SDL_PIXELFORMAT_ABGR8888, SDL_TEXTUREACCESS_STREAMING, SNES_W, SNES_H);
		if (!logoCanvasTex[i]) continue;
		SDL_SetTextureBlendMode(logoCanvasTex[i], SDL_BLENDMODE_NONE);
		ui_update_texture(logoCanvasTex[i], px, SNES_W * 4);
	}
}

static const char* logo_mode(void) {
	return logoWhole && strcmp(cfg->mapScale, "integer") ? "4:3" : cfg->mapScale;
}

/* The game's logo on the second screen (or its name, without one), dy
 * pixels down from its place (A Link to the Past's slide: ALTTP-7, 12) */
void draw_logo_at(int s, int dy) {
	if ((logoCanvasTex[0] || logoCanvasTex[1]) && logoSub > 1) {
		/* a scraped logo at full resolution (GEN-11): its picture made at
		 * LOGO_SUB pixels per GBA pixel, onto where the GBA picture goes */
		SDL_Rect area = ui_image_rect(s, SNES_W, SNES_H, logo_mode());
		area.y += dy;
		ui_image(s, logoCanvasTex, SNES_W * logoSub, SNES_H * logoSub, "stretch", &area);
		if (ui_crt_page_on()) ui_shader_over(s, area, SNES_H); /* (Basic scanlines have never been over this one) */
	} else if (logoCanvasTex[0] || logoCanvasTex[1]) {
		/* no map yet (title screen, intro...): the game's logo, as if the
		 * game drew it on a second GBA screen */
		ui_image_pixels_at(s, logoCanvasTex, SNES_W, SNES_H, logo_mode(), SHADER_ON, dy);
	} else if (logoTex[0] || logoTex[1]) {
		/* a user's high-resolution logo: fitted to where the picture goes */
		SDL_Rect area = ui_image_rect(s, SNES_W, SNES_H, cfg->mapScale);
		area.y += dy;
		ui_image(s, logoTex, logoW, logoH, logoPixel ? "integer" : "fit", &area);
		if (SHADER_ON) ui_shader_over(s, area, SNES_H);
	} else if (gm->logoScreen) {
		/* no logo to show (none extracted for this game yet): its name */
		const GameModule* tp = module_own(emu.sys, emu.gameCode);
		SDL_Rect area = ui_image_rect(s, SNES_W, SNES_H, cfg->mapScale);
		int in = area.w / 10;
		area = (SDL_Rect) { area.x + in, area.y + in + dy, area.w - in * 2, area.h - in * 2 };
		char name[300];
		snprintf(name, sizeof(name), "%s", gp.base);
		char* tag = strstr(name, " (");
		if (tag && tag > name) *tag = 0; /* ("(USA)" and the like off) */
		ui_title_block(s, area, tp && tp->title ? tp->title : name, (int) (ui_px(s) * 14), (SDL_Color) { 236, 236, 244, 255 });
	}
}

/* The game's logo fitted into `area` (Symphony of the Night's map, SOTN-4) */
/* The game's logo where draw_logo_at puts it and as it shows it (at half
 * strength: LOGO_IDLE), without its black: over whatever the second
 * screen already shows (FF6-7: the march's ground). A picture of its own,
 * made once at that strength (the same canvas as the black one's, clear
 * where that is black): a texture's colour set for one draw doesn't reach
 * a drawing that is recorded and played back later, as on Android, where
 * the logo came out at full white. Only a logo that goes on the canvas at
 * the game's pixels (the game's own, from its title): no other is drawn.
 * alpha: 255 as it is; less while it comes up (FF6-1: with the march). */
void draw_logo_over(int s, Uint8 alpha) {
	if (!(logoCanvasTex[0] || logoCanvasTex[1]) || logoSub != 1 || !alpha) return;
	if (!logoOverTex[0] && !logoOverTex[1]) {
		bool pixelArt = false;
		int sub = 1;
		SDL_Surface* lg = ui_logo_surface(cfg, romPath, emu.gameCode, &pixelArt, &sub);
		if (!lg) return;
		if (sub == 1 && lg->w <= SNES_W && lg->h <= SNES_H) {
			static uint32_t px[SNES_W * SNES_H];
			memset(px, 0, sizeof px);
			int x0 = (SNES_W - lg->w) / 2, y0 = (SNES_H - lg->h) / 2; /* (as logo_draw centres it) */
			SDL_LockSurface(lg);
			for (int y = 0; y < lg->h; ++y) {
				const uint8_t* row = (const uint8_t*) lg->pixels + (size_t) y * lg->pitch;
				for (int x = 0; x < lg->w; ++x) {
					const uint8_t* p = row + (size_t) x * 4; /* RGBA32: bytes R, G, B, A */
					if (!p[3]) continue;
					px[(y0 + y) * SNES_W + x0 + x] = (uint32_t) p[3] << 24 | (uint32_t) (p[2] * LOGO_IDLE / 255) << 16 |
					                                 (uint32_t) (p[1] * LOGO_IDLE / 255) << 8 | (uint32_t) (p[0] * LOGO_IDLE / 255); /* ABGR8888 */
				}
			}
			SDL_UnlockSurface(lg);
			for (int i = 0; i < nViews; ++i) {
				logoOverTex[i] = SDL_CreateTexture(views[i].ren, SDL_PIXELFORMAT_ABGR8888, SDL_TEXTUREACCESS_STREAMING, SNES_W, SNES_H);
				if (!logoOverTex[i]) continue;
				SDL_SetTextureBlendMode(logoOverTex[i], SDL_BLENDMODE_BLEND);
				ui_update_texture(logoOverTex[i], px, SNES_W * 4);
			}
		}
		SDL_FreeSurface(lg);
	}
	if (!logoOverTex[0] && !logoOverTex[1]) return;
	SDL_Rect to = ui_image_rect(s, SNES_W, SNES_H, cfg->mapScale);
	/* (coming up: the alpha goes with the drawing itself, ui_image_alpha) */
	if (alpha < 255) ui_image_alpha(s, logoOverTex, SNES_W, SNES_H, "stretch", &to, alpha);
	else ui_image_part(s, logoOverTex, (SDL_Rect) { 0, 0, SNES_W, SNES_H }, to);
}

void draw_logo_in(int s, SDL_Rect area) {
	if (!logoTex[0] && !logoTex[1]) return;
	ui_image(s, logoTex, logoW, logoH, "fit", &area);
}

void game_picture_whole(int s, SDL_Rect dst) {
	ui_image_pixels_to(s, gameTex, picW, picH, dst, SHADER_ON);
}

SDL_Rect game_picture_rect(int s) {
	return ui_image_rect(s, picW, picH, game_scale());
}

void game_picture_lines(int s, SDL_FRect src, SDL_Rect dst) {
	const float k = texH / 480.0f, kx = k * ((float) texW / texH) / ((float) picW / picH);
	ui_image_part_smooth(s, gameTex, (SDL_Rect) { (int) lroundf(src.x * kx), (int) lroundf(src.y * k), (int) lroundf(src.w * kx), (int) lroundf(src.h * k) }, dst);
}

void game_picture_part(int s, SDL_Rect src, SDL_Rect dst) {
	ui_image_part(s, gameTex, src, dst);
}

static void draw_game(void) {
	/* the second screen is in use: the capture's, the module's own, or its from the start (the logo stands in) */
	/* (logoScreen: its module's from the start, the logo until it shows
	 * something: a game without a module of its own too; the owner, Nov 25,
	 * 2026, for the PlayStation's; the Super Nintendo's too since #208) */
	bool mapOn = mc || gmOwn || logo_screen();
	if (gm->before_draw) gm->before_draw();
	for (int s = 0; s < nScreens; ++s) {
		bool showGame = nScreens == 1 ? !(singleShowsMap && mapOn) : (s == game_screen() || !mapOn);
		SDL_Rect r = screens[s].rect;
		if (showGame) {
			if (nScreens == 2 && !mapOn && s != game_screen()) {
				/* no map: the other screen black, in its bezel if it has one */
				if (overlay_on(s)) draw_overlay(s, 1);
				continue;
			}
			if (gm->draw_game && gm->draw_game(s)) continue; /* (the module's, in the game's place: the logo while the game's own menu is the second screen's) */
			/* a CRT shader reads the finished picture, what covers part of it
			 * and all: made in the game's own pixels first. (Not a Dreamcast's
			 * picture at more lines than a television's.) */
			bool crt = SHADER_IS_CRT(cfg->shader) && texH <= 512 && ui_crt_begin(s, texW, texH, ui_image_rect(s, picW, picH, game_scale()));
			ui_image_pixels(s, gameTex, picW, picH, game_scale(), SHADER_ON);
			if (!covers_off()) draw_hud_hide(s);
			if (gm->draw_over_game) gm->draw_over_game(s, ui_image_rect(s, picW, picH, game_scale()), !covers_off());
			if (crt) ui_crt_end(s);
			if (overlay_on(s)) draw_overlay(s, 0);
			if (cfg->showFps) {
				/* sized to sit in the empty band above the picture */
				char buf[48];
				snprintf(buf, sizeof(buf), "%.1f FPS  %d%%", fps, (int) (speedPct + 0.5));
				SDL_Rect img = ui_image_rect(s, picW, picH, game_scale());
				int gap = img.y;
				int fpx = small_text_px(s, gap);
				int fy = gap >= 7 * fpx + 2 ? (gap - 7 * fpx) / 2 : fpx * 2;
				int fx = img.x + fpx * 2;
				ui_text(s, fx + 1, fy + 1, fpx, buf, (SDL_Color) { 0, 0, 0, 255 });
				ui_text(s, fx, fy, fpx, buf, C_TEXT);
			}
			continue;
		}
		/* the map screen: the module's own; else the capture's picture, its
		 * system's default's, the logo */
		bool crtPage = !gmDef->draw && ui_crt_page_begin(s); /* (not a Dreamcast game's VMU: an LCD of its own) */
		if (gm->draw && gm->draw != gmDef->draw && gm->draw(s)) {
			/* (its own) */
		} else if (mapShownIdx >= 0 && !logoForced) {
			ui_fill(s, (SDL_Rect) { 0, 0, r.w, r.h }, borderColor);
			ui_image_pixels(s, mapTex, mapW, mapH, cfg->mapScale, SHADER_ON);
			draw_drag_preview(s);
		} else if (gmDef->draw && gmDef->draw(s)) {
			/* (a Dreamcast game: what it draws on its VMU, game_dc.c) */
		} else {
			draw_logo_at(s, 0);
		}
		if (crtPage) ui_crt_end(s);
		/* whatever this screen shows: map, logo or nothing */
		if (overlay_on(s)) draw_overlay(s, 1);
		if (mapShownIdx >= 0 && mapInactive && !logoForced) {
			ui_dim(s, 120);
		}
	}
	draw_osd();
}

/* ---- settings in layers (docs/MENUS.md): states/prefs.cfg for all games,
 * states/<game>.cfg over it for this one. uniCfg holds the settings for all
 * games while the game runs (cfg has this game's put over them). */
Config uniCfg;
const char* const gameHeader = "# this game's own settings: they win over the ones for all games";
const char* const prefsHeader = "# written by retrods's menus; overrides retrods.cfg";

void game_keys_reload(void) {
	nGameKeys = config_kv_keys(gp.settings, 48, gameKeys);
}

/* The pause menu's settings pages, row by row (a setting's key, or "@name" for a button that
 * opens something), for a game, by its module (modules.h): its own rows on This game (its
 * settings: Super Mario World's, Yoshi's Island's, Final Fantasy VI's), then its system's
 * default's (a Dreamcast game's), and the setting that says which screen the game is on (its
 * screenKey: a Dreamcast game's own, #171). The play session's menu, and a game's page in the
 * game list (Settings for this game, #170: the same rows with no game running). n: how many
 * each page has so far. */
void game_setting_rows(const GameModule* m, bool twoScreens, const char* keys[N_PAGES][ROW_MAX], int n[N_PAGES]) {
#define ROW(pg, key) keys[pg][n[pg]++] = key
	const GameModule* d = m ? module_default(m->sys) : NULL;
	const char* screenKey = m && m->screenKey ? m->screenKey : d && d->screenKey ? d->screenKey : "swap";
	/* (the pages, owner, Nov 24, 2026: Screens says where things go and how
	 * big, Look how the pixels look, Fast forward and System the rest) */
	if (twoScreens) ROW(PG_SCREENS, screenKey);
	ROW(PG_SCREENS, "scale");
	ROW(PG_SCREENS, "map_scale");
	if (twoScreens) ROW(PG_SCREENS, m && m->gapKey ? m->gapKey : "screen_gap_mm");
	ROW(PG_SCREENS, "match_display");
	ROW(PG_SCREENS, "pause_menu"); /* (the owner, Dec 7, 2026: here too, to try both with the menu open) */
	ROW(PG_LOOK, "shader");
	ROW(PG_LOOK, "lcd_strength");
	ROW(PG_LOOK, "overlays");
	ROW(PG_LOOK, "overlay_style");
	ROW(PG_LOOK, "@overlay");
	/* This game: the module's own, then its system's default's */
	for (const char* const* k = m ? m->settings : NULL; k && *k; ++k) ROW(PG_THISGAME, *k);
	for (const char* const* k = d && (!m || d->settings != m->settings) ? d->settings : NULL; k && *k; ++k) ROW(PG_THISGAME, *k);
	ROW(PG_CONTROLS, "left_stick_dpad");
	ROW(PG_CONTROLS, "button_right");
	ROW(PG_CONTROLS, "button_bottom");
	ROW(PG_CONTROLS, "button_top");
	ROW(PG_CONTROLS, "button_left");
	ROW(PG_CONTROLS, "button_l");
	ROW(PG_CONTROLS, "button_r");
	ROW(PG_CONTROLS, "button_l2");
	ROW(PG_CONTROLS, "button_r2");
	ROW(PG_CONTROLS, "button_dpad_up");
	ROW(PG_CONTROLS, "button_dpad_down");
	ROW(PG_CONTROLS, "button_dpad_left");
	ROW(PG_CONTROLS, "button_dpad_right");
	ROW(PG_CONTROLS, "turbo_rate");
	ROW(PG_FF, "rewind");
	ROW(PG_FF, "rewind_seconds");
	ROW(PG_FF, "fast_forward");
#ifdef __ANDROID__
	ROW(PG_SYSTEM, "clip_seconds");
	ROW(PG_SYSTEM, "clip_fps");
#endif
	ROW(PG_SYSTEM, "show_fps");
	ROW(PG_SYSTEM, "frame_buffer");
	ROW(PG_SYSTEM, "run_ahead");
	ROW(PG_SYSTEM, "save_on_quit");
	ROW(PG_SYSTEM, "auto_load");
	ROW(PG_SYSTEM, "@bug"); /* (Submit a bug report, back in the menu: the owner, Dec 8, 2026; last on the page) */
#undef ROW
}

void write_setting(const char* path, const char* header, const Config* c, const Setting* st) {
	char lines[2][2][24];
	const char* kv[2][2];
	int n = config_setting_lines(c, st, lines);
	for (int i = 0; i < n; ++i) kv[i][0] = lines[i][0], kv[i][1] = lines[i][1];
	config_kv_update(path, header, n, kv);
}
void prefs_file(char* out, size_t n) {
	snprintf(out, n, "%s/prefs.cfg", cfg->stateDir);
}

/* a choice made some other way (the hotkeys, the overlay page): kept in the layer
 * in force, this game's own file if it has a value there, else all games' */
void commit_current(const char* key) {
	const Setting* st = config_setting(key);
	if (!st) return;
	if (game_has(st)) {
		write_setting(gp.settings, gameHeader, cfg, st);
	} else {
		char path[1100];
		prefs_file(path, sizeof(path));
		config_setting_copy(&uniCfg, cfg, st);
		write_setting(path, prefsHeader, &uniCfg, st);
	}
}

/* put a changed setting to use in the game now */
void setting_applied(const Setting* st) {
	const char* k = st->key;
	if (!strcmp(k, "shader") || !strcmp(k, "lcd_strength")) {
		if (cfg->shader != SH_OFF) cfg->shaderLast = cfg->shader;
		ui_shader(cfg->shader);
		rebuild_textures();
	} else if (!strcmp(k, "color_correction")) {
		ui_color_correction(cfg->colorCorrection);
		rebuild_textures(); /* (every picture given again, through it or not) */
	} else if (!strcmp(k, "lcd_ghosting")) {
		ghostHave = false;
	} else if (!strcmp(k, "swap") || (gm->screenKey && !strcmp(k, gm->screenKey))) {
		if (strcmp(k, "swap")) cfg->swap = *(const bool*) ((const char*) cfg + st->off); /* (the module's own screen setting) */
		cfg->swapChosen = true;
		if (emu.fb) {
			int w, h;
			const uint32_t* px = game_picture(&w, &h);
			game_tex_fit(w, h);
			for (int i = 0; i < nViews; ++i) ui_update_texture(gameTex[i], px, w * 4);
		}
		pacing_update(); /* (issue #21) */
	} else if (!strcmp(k, "match_display")) {
		pacedFallback = false;
		pacing_update();
	} else if (!strcmp(k, "run_ahead")) {
		aheadCut = 0; /* (the player's word: tried again from there) */
		ahead_turns_forget();
	} else if (!strcmp(k, "rewind") || !strcmp(k, "rewind_seconds")) {
		rewind_setup();
	} else if (!strcmp(k, "clip_seconds") || !strcmp(k, "clip_fps")) {
		clip_start(cfg->clipSeconds, clipRate, cfg->clipFps); /* (what was kept so far goes) */
		clip_item();
	} else if (!strcmp(k, "custom_logos")) {
		logo_refresh();
	} else if (!strncmp(k, "button_", 7)) {
		fb_default();
	} else if (gm->setting_changed) {
		gm->setting_changed(k); /* (the module's own settings) */
	}
}

/* a test script's SHOT:file.png: both screens as they are drawn now
 * (called before a frame is shown: in play, and with the menu open) */
static void script_shot(void) {
	const char* sp = ui_script_shot_png();
	if (sp) fprintf(stderr, "script: shot %s %s (frame %llu)\n", sp, ui_screenshot_stacked(sp) ? "saved" : "FAILED", (unsigned long long) frameCount);
}

/* Saves what's on the screens now (before ui_present) as
 * <screenshot_dir>/<game>-YYYYMMDD-HHMMSS.png, screens stacked top to bottom. */
static void take_screenshot(void) {
	char dir[600], path[1400];
	snprintf(dir, sizeof(dir), "%s", cfg->screenshotDir);
	mkdirs(dir);
	struct stat st;
	/* (a session's run on the device keeps its pictures in its own folder, never the owner's Pictures) */
	if (cfg->testRun || stat(dir, &st) != 0 || !S_ISDIR(st.st_mode)) {
		snprintf(dir, sizeof(dir), "%s/screenshots", cfg->stateDir);
		mkdirs(dir);
	}
	time_t now = time(NULL);
	struct tm tmv;
	localtime_r(&now, &tmv);
	char stamp[32];
	strftime(stamp, sizeof(stamp), "%Y%m%d-%H%M%S", &tmv);
	snprintf(path, sizeof(path), "%s/%s-%s.png", dir, gp.base, stamp);
	for (int n = 2; file_exists(path) && n < 100; ++n) snprintf(path, sizeof(path), "%s/%s-%s-%d.png", dir, gp.base, stamp, n);
	free(cardPx);
	cardPx = NULL;
	bool ok = ui_screenshot_stacked_keep(path, shotCard ? &cardPx : NULL, &cardPxW, &cardPxH);
#ifdef __ANDROID__
	if (ok) android_media_scan(path, "image/png"); /* (the gallery shows it) */
#endif
	if (ok && shotCard && cardPx) card_open(path, false, 0);
	else ui_osd(ok ? "Screenshot saved" : "Screenshot failed");
	shotCard = false;
}

/* A clip just saved, for the game's gallery in the game list (#170, gamepage.c): its picture,
 * the game's screen as it is now (the clip's last moment), kept in art/clips (folders.h)
 * as <the clip's file name>.png (not beside the clip: Android's own gallery would list it),
 * and its length in lengths.cfg there. */
static void clip_gallery_picture(const char* path, double seconds) {
	char dir[1200], f[2700], len[96];
	const char* name = strrchr(path, '/') ? strrchr(path, '/') + 1 : path;
	art_folder("clips", dir, sizeof(dir));
	snprintf(f, sizeof(f), "%s/%s", dir, name);
	slot_pic_write(f, true); /* (<f>.png: the game's picture, a wide one whole) */
	snprintf(f, sizeof(f), "%s/lengths.cfg", dir);
	/* its length, and where the game's picture is in the clip's frame (ten-thousandths of the
	 * frame: x y w h), so the gallery plays the game alone, not both screens stacked */
	float place[4];
	int s = game_screen();
	SDL_Rect pic = ui_image_rect(s, picW, picH, game_scale()), sr = screens[s].rect;
	if (clip_screen_place(s, place) && sr.w > 0 && sr.h > 0 && pic.w > 0 && pic.h > 0)
		snprintf(len, sizeof(len), "%d %d %d %d %d", (int) (seconds + 0.5), (int) ((place[0] + place[2] * pic.x / sr.w) * 10000), (int) ((place[1] + place[3] * pic.y / sr.h) * 10000),
		         (int) (place[2] * pic.w / sr.w * 10000), (int) (place[3] * pic.h / sr.h * 10000));
	else snprintf(len, sizeof(len), "%d", (int) (seconds + 0.5));
	kv_set(f, name, len, "# written by RetroDS: each saved clip's length (seconds) and the game's picture's place in it (for the game's gallery)");
}

/* Save Clip (issue #28): the last seconds of play, written on a thread of
 * clip.c's own as <Pictures/RetroDS>/<game>-YYYYMMDD-HHMMSS.mp4; the message
 * when it's done comes from the loop (clip_poll). */
bool save_clip(void) {
	char dir[600], path[1400];
#ifdef __ANDROID__
	if (cfg->testRun || !android_media_dir(true, dir, sizeof(dir))) /* (a session's run on the device: its own folder, never the owner's Pictures) */
#endif
	{
		snprintf(dir, sizeof(dir), "%s/clips", cfg->stateDir);
		mkdirs(dir);
	}
	time_t now = time(NULL);
	struct tm tmv;
	localtime_r(&now, &tmv);
	char stamp[32];
	strftime(stamp, sizeof(stamp), "%Y%m%d-%H%M%S", &tmv);
	snprintf(path, sizeof(path), "%s/%s-%s.mp4", dir, gp.base, stamp);
	for (int n = 2; file_exists(path) && n < 100; ++n) snprintf(path, sizeof(path), "%s/%s-%s-%d.mp4", dir, gp.base, stamp, n);
	bool started = clip_save(path);
	ui_osd(started ? "Saving the clip..." : "No clip to save yet");
	return started;
}

/* Captures asked for from outside (scripts/duo-capture.sh, over adb): a
 * file .capture in RetroDS's folder (the state folder elsewhere) saying
 * "clip" or "shot", looked for about once a second while a game plays,
 * acted on as the menu's Save Clip or Take Screenshot, then deleted. */
static void remote_capture(void) {
	static unsigned tick;
	if (++tick % 60) return;
	char path[700];
	const char* home = NULL;
#ifdef __ANDROID__
	home = android_home();
#endif
	snprintf(path, sizeof(path), "%s/.capture", home ? home : cfg->stateDir);
	FILE* f = fopen(path, "r");
	if (!f) return;
	char what[16] = "";
	if (!fgets(what, sizeof(what), f)) what[0] = 0;
	fclose(f);
	unlink(path);
	if (!strncmp(what, "clip", 4)) {
		fprintf(stderr, "remote capture: a clip%s\n", clip_running() ? "" : " (clips are off: Speed and Sound > Video clips)");
		save_clip();
	} else if (!strncmp(what, "shot", 4)) {
		fprintf(stderr, "remote capture: a screenshot\n");
		shotPending = true;
	} else if (!strncmp(what, "report", 6)) {
		/* (scripts/duo-reports.sh --now: the last seconds as a bug report, no note) */
		fprintf(stderr, "remote capture: a bug report\n");
		bugQuick = true;
	} else {
		fprintf(stderr, "remote capture: %s? (clip, shot or report)\n", what);
	}
}

/* the game's picture as a number (FNV-1a over its pixels): a bug report's
 * replay ends on it, and a script's HASH line prints it */
static uint32_t fb_hash(void) {
	uint32_t h = 2166136261u;
	if (!emu.core || !emu.fb) return 0;
	const uint8_t* p = (const uint8_t*) emu.fb;
	for (size_t i = 0, n = (size_t) emu.w * emu.h * 4; i < n; ++i) {
		if ((i & 3) == 3) continue; /* (the unused byte) */
		h = (h ^ p[i]) * 16777619u;
	}
	return h;
}

/* a test script's UNTIL and PEEK lines (ui.c): the game's memory by CPU
 * address, read between frames (the loop has the core while scripts run) */
static bool script_read(uint32_t addr, uint8_t* out, int n) {
	if (!emu.core) return false;
	for (int i = 0; i < n; ++i) out[i] = emu_read8(&emu, addr + (uint32_t) i);
	return true;
}

/* ---------------------------------------------------------------- session */

/* The second screen's set-up for the game with this code: its module
 * (modules.h) opened, or the capture where it has a profile for one and
 * its own drawing can't open; the game's screen where the module says. */
static void ss_setup(const char* rom, const char* code) {
	viewPage = viewDx = viewDy = 0, mapDrag = false, movedKey = 0;
	mapW = SNES_W;
	mapH = SNES_H;
	memset(&mapRes, 0, sizeof(mapRes));
	mapShownIdx = -1;
	stillValid = false;
	mapInactive = false;
	singleShowsMap = false;
	fb_load(); /* GEN-10 */
	{ /* (the second screen: always on) */
#ifdef __ANDROID__
		android_set_pinning(cfg->pinCores);
#endif
		/* (the game's module, modules.h: its own, else its system's default;
		 * for the session, with what it leaves to its system's default) */
		const GameModule* lp = module_for(emu.sys, code);
		if (!lp) lp = module_default(SYS_SNES);
		gmDef = module_default(lp->sys);
		if (!gmDef) gmDef = &gmNone;
		/* (its hooks only once its open() has said yes; when it says no, its
		 * names over its system's default's hooks) */
		gmOwn = lp->open && lp->open(rom, code);
		module_session(&gmNow, lp, !lp->open || gmOwn);
		gm = &gmNow;
		/* (the capture, where the module has a profile for it and its own drawing isn't up) */
		mc = gmOwn ? NULL : mapcap_create(rom, lp->capture, true);
		/* (FF6-6: the game on the first screen, unless the player chose) */
		uiGameFirst = lp->gameFirst;
		if (uiGameFirst) ui_layout();
		/* (a Dreamcast game: the television above, the VMU in the pad below,
		 * as the console was, whatever screen the other games are on: its
		 * screen is a setting of its own, dc_game_screen. The owner, Dec
		 * 19, 2026: "games are launching on the bottom screen by default.
		 * They should go to the top") */
		const Setting* own = gm->screenKey && nScreens >= 2 ? config_setting(gm->screenKey) : NULL;
		ownScreen = own ? (bool*) ((char*) cfg + own->off) : NULL;
		if (ownScreen) {
			ownSwapChosenWas = cfg->swapChosen;
			cfg->swap = *ownScreen, cfg->swapChosen = true;
			ui_layout();
			fprintf(stderr, "screens: a %s game, on the %s screen (its own Game screen setting)\n", emu.sys->name, *ownScreen ? "bottom" : "top");
		}
		if (mc) mapcap_set_still(mc, !map_anim());
		if (logo_screen()) fprintf(stderr, "logo only: %s\n", lp->title ? lp->title : gp.base);
		if (mc) {
			fprintf(stderr, "map profile: %s\n", lp->title);
			mapcap_size(mc, &mapW, &mapH);
		} else if (!logo_screen() && !gmOwn) {
			fprintf(stderr, "no map profile for %s\n", code);
		}
	}
}

/* the texture the second screen's set-up needs */
static void ss_textures(void) {
	for (int i = 0; i < nViews; ++i) {
		if (mapTex[i]) SDL_DestroyTexture(mapTex[i]);
		mapTex[i] = SDL_CreateTexture(views[i].ren, SDL_PIXELFORMAT_ABGR8888, SDL_TEXTUREACCESS_STREAMING, mapW, mapH);
		SDL_SetTextureBlendMode(mapTex[i], SDL_BLENDMODE_NONE);
	}
	if (gm->textures) gm->textures();
}

/* After the device sleeps (or the renderer is reset), the GPU's copies of
 * the pictures may be gone: every texture is made again and given its
 * picture again (the game's comes with the next frame). */
const char* romPath;
static Uint32 lastLoop; /* the last pass of the play loop (SDL_GetTicks) */
void rebuild_textures(void) {
	texW = texH = 0; /* (made again) */
	if (emu.fb) {
		int w, h;
		const uint32_t* px = game_picture(&w, &h);
		game_tex_fit(w, h);
		for (int i = 0; i < nViews; ++i) ui_update_texture(gameTex[i], px, w * 4);
	}
	ss_textures();
	if (mapShownIdx >= 0) mapReupload = true, upload_map_frame(mapShownIdx);
	slot_pics_free();
	menu_textures_free();
	sgdb_picker_textures_free();
	ui_free_image(logoTex);
	if (romPath && ui_load_logo(cfg, romPath, emu.gameCode, logoTex, &logoW, &logoH, &logoPixel)) make_logo_canvas();
	else make_logo_canvas();
	logoProvisional = ui_logo_provisional();
	ui_textures_reset();
}

/* ---------------------------------------------------------------- patches (GEN-9)
 * The game's patches folder (made if it isn't there), what's switched on
 * (<game>.patches), and the patches every core opens the ROM with; with one
 * applied, the saves and states named "<game> + <patch>" as the switches
 * say. */

static void patches_setup(const char* rom) {
	const System* sys = system_for_path(rom);
	if (sys && sys->fullPath) { /* (a disc is played as it is: no patches) */
		emu_patch_plan(NULL, NULL, 0);
		patchDir[0] = 0;
		memset(&patchChoice, 0, sizeof(patchChoice));
		patchStarted = patchChoice;
		patchReload = patchReloadNext = patchHandoffNext = false;
		patchHandoff[0] = 0;
		return;
	}
	char code[GAME_CODE_N] = "????????";
	emu_rom_code(rom, code);
	patch_folder(cfg, rom, code, patchDir, sizeof(patchDir), true);
	patch_choice_load(gp.patches, &patchChoice);
	patchStarted = patchChoice;
	char files[PATCH_ON_MAX + 1][1024];
	int n = patch_plan(cfg, rom, code, &patchChoice, files, PATCH_ON_MAX + 1);
	emu_patch_plan(rom, files, n);
	if (patchChoice.nOn) {
		/* their own saves only when something applies: patches that don't
		 * fit leave the game as it is, with its own saves */
		size_t sz = 0;
		int r = PATCH_NONE;
		free(emu_rom_read_played(rom, &sz, &r, NULL, NULL));
		if (r == PATCH_APPLIED || r == PATCH_PARTIAL) game_paths_patched(cfg, &gp, &patchChoice);
	}
	patchReload = patchReloadNext;
	patchReloadNext = false;
	if (!patchHandoffNext) patchHandoff[0] = 0;
	patchHandoffNext = false;
	char on[PATCH_ON_MAX * 260] = "";
	for (int i = 0, l = 0; i < patchChoice.nOn; ++i) l += snprintf(on + l, sizeof(on) - (size_t) l, "%s%s", i ? ", " : ", on: ", patchChoice.on[i]);
	fprintf(stderr, "patches: %s, %d to apply%s\n", patchDir, n, on);
}

/* The logo loaded again, and every picture it's in made again (extracted at
 * last, or a scraped / own logo's pixelate switched: GEN-11). */
static void logo_refresh(void) {
	ui_free_image(logoTex);
	ui_free_image(logoCanvasTex);
	ui_free_image(logoOverTex);
	logoSub = 1;
	bool got = ui_load_logo(cfg, romPath, emu.gameCode, logoTex, &logoW, &logoH, &logoPixel);
	logoProvisional = ui_logo_provisional();
	if (!got) return;
	make_logo_canvas();
}

static enum GameExit game_run_inner(Config* c, const char* rom, bool fromLibrary);

/* A game's own settings (issue #53, states/<game>.cfg) are put over the
 * settings for the length of the game: what the file changed goes back to
 * what it was when the game ends, unless it was changed again meanwhile
 * (a menu choice for all games, which is saved already). */
/* A game on more than one disc (#259): the file it goes by, its first
 * disc's, for any of them (a frontend may send a later one: that one goes
 * in); discStart: the disc the core opens. */
static bool inSet; /* (discSetNow holds the game's discs) */
static char discStart[1024];
static const char* disc_session(const Config* c, const char* rom, bool fromLibrary) {
	discSet = NULL, discIn = 0, inSet = false, cardDate[0] = 0;
	snprintf(discStart, sizeof(discStart), "%s", rom);
	const System* sys = system_for_path(rom);
	if (!sys || sys->id != SYS_DC) return rom;
	disc_dc_date(rom, cardDate);
	const DiscSet* s = discset_find(rom);
	if (!s) return rom;
	discSetNow = *s, inSet = true;
	int sent = discset_disc(&discSetNow, rom);
	if (!fromLibrary) discset_adopt(c, &discSetNow); /* (the list does it as it finds the set) */
	if (discSetNow.names) {
		discset_set_in(c, &discSetNow, sent); /* (the one played last) */
		return rom;
	}
	const char* lead = discset_lead(&discSetNow);
	discSet = &discSetNow;
	discIn = strcmp(rom, lead) ? sent : discset_start(c, &discSetNow);
	discset_set_in(c, &discSetNow, discIn);
	snprintf(discStart, sizeof(discStart), "%s", discSetNow.path[discIn - 1]);
	fprintf(stderr, "disc: %d of %d in the drive, %d there\n", discIn, discSet->of, discset_there(discSet));
	return lead;
}

/* its VMU card's folder, in the save's path (the core keeps the card where
 * the save would go): asked first when two discs have one with saves. False
 * when it was put off. */
static bool disc_card(void) {
	if (!inSet) return true;
	DiscCards* cards = malloc(sizeof(*cards));
	if (!cards) return true;
	discset_cards(cfg, &discSetNow, cards);
	bool ok = true;
	if (cards->ask) {
		char name[160];
		snprintf(name, sizeof(name), "%.159s", gp.base);
		vmusync_tidy_name(name);
		discset_strip_name(name);
		ok = discset_ask_card(cfg, &discSetNow, cards, name, NULL, NULL);
	}
	char file[300];
	const char* slash = strrchr(gp.sav, '/');
	snprintf(file, sizeof(file), "%s", slash ? slash + 1 : gp.sav);
	snprintf(gp.sav, sizeof(gp.sav), "%.700s/%.300s", cards->card[cards->use].dir, file);
	free(cards);
	return ok;
}

enum GameExit game_run(Config* c, const char* rom, bool fromLibrary) {
	rom = disc_session(c, rom, fromLibrary);
	GamePaths p;
	game_paths(c, rom, &p);
	Config before = *c;
	int n = config_load_game_file(c, p.settings);
	Config after = *c;
	uniCfg = before;
	if (n) {
		fprintf(stderr, "game settings: %d from %s\n", n, p.settings);
		ui_layout_pictures();
	}
	console_accent(c, console_of(rom, NULL), true); /* (Color on Automatic: this game's console's, #194) */
	enum GameExit x = game_run_inner(c, rom, fromLibrary);
	wipe_cancel(); /* (#95: a game that didn't open: no band waiting for it) */
	startvoice_stop();
	ui_stick_dpad(true);
	/* back to the settings for all games (with what was changed for them meanwhile) */
	const unsigned char *b = (const unsigned char*) &before, *a = (const unsigned char*) &after;
	unsigned char* cur = (unsigned char*) c;
	for (size_t i = 0; i < sizeof(Config); ++i)
		if (a[i] != b[i] && cur[i] == a[i]) cur[i] = b[i];
	for (int i = 0; i < config_setting_count(); ++i) {
		const Setting* st = config_setting_at(i);
		if (config_key_per_game(st->key)) config_setting_copy(c, &uniCfg, st);
	}
	ui_layout_pictures();
	return x;
}

typedef struct {
	const SDL_AudioSpec* want;
	SDL_AudioSpec* have;
	SDL_AudioDeviceID dev;
} AudioOpen;
static void audio_open(void* arg) {
	AudioOpen* o = arg;
	o->dev = SDL_OpenAudioDevice(NULL, 0, o->want, o->have, 0);
}

static enum GameExit game_run_inner(Config* c, const char* rom, bool fromLibrary) {
	cfg = c;
	debug = getenv("RETRODS_DEBUG") != NULL;
	romPath = rom, lastLoop = 0;
	game_paths(cfg, rom, &gp);
	game_keys_reload();
	patches_setup(rom); /* GEN-9: the patches folder, what's on, and the plan every core opens the ROM with */
	const System* sys = system_for_path(rom);
	/* (a game that doesn't open: back to the list with why; one a frontend
	 * sent as well, rather than quitting with nothing said, #53) */
	enum GameExit notOpened = fromLibrary ? GAME_TO_LIBRARY : GAME_NOT_OPENED;
	const char* name = strrchr(rom, '/') ? strrchr(rom, '/') + 1 : rom;
	if (!disc_card()) return notOpened;
	if (!fromLibrary) {
		wipe_start(cfg, discStart, false); /* #95: from a frontend: the logo on black, then the band, or its console */
		if (wipe_speaks()) startvoice_begin(discStart);
	}
	struct stat romSt;
	if (stat(rom, &romSt) != 0) {
		/* (a frontend's list from before the file was renamed or moved: Cocoon FE sent one) */
		fprintf(stderr, "game: %s isn't there\n", rom);
		ui_osd_long("Couldn't find %s. If it was moved or renamed, rescan your games in the app you started it from.", name);
		return notOpened;
	}
	if (!sys) {
		fprintf(stderr, "game: %s isn't a kind of game RetroDS plays\n", rom);
		ui_osd_long("RetroDS doesn't play %s: it plays Super Nintendo and PlayStation games.", name);
		return notOpened;
	}
	char biosPath[1200];
	if (!emu_bios_present(sys, biosPath, sizeof(biosPath))) {
		/* (the player's own BIOS, never shipped) */
		fprintf(stderr, "game: no BIOS, %s isn't there\n", biosPath);
		ui_osd_long("%s games need the BIOS %s: put it in %s", sys->name, sys->bios, emu_bios_dir());
		return notOpened;
	}
	{
		/* (the player's settings as the core's options, which it reads as it
		 * starts: its system's default's, the game's code not known yet) */
		const GameModule* d = module_default(sys->id);
		if (d && d->core_options) d->core_options();
	}
	if (!wipe_emu_open(&emu, discStart, gp.sav)) { /* (#95: the band moves on while the core opens) */
		ui_osd_long("Couldn't open %s.", name);
		return notOpened;
	}
	if (inSet) snprintf(emu.gameCode, sizeof(emu.gameCode), "%s", discSetNow.product); /* (whichever disc is in: a state's checksum says that, romCrc) */
	fprintf(stderr, "game %s (%s), save %s\n", gp.base, emu.gameCode, gp.sav);
	{
		char d[640];
		fprintf(stderr, "ROM: %s\n", dump_text(d, sizeof(d)));
	}
	if (emu.patch != PATCH_NONE) {
		ra_game_patched(); /* (RetroAchievements doesn't allow patched games) */
	} else {
		ra_game_start(&emu, rom);
		if (discSet && strcmp(rom, discStart)) ra_disc_in(discStart);
	}
	wipe_pump();
	cheats_load(&cheats, cfg, rom, emu.gameCode, gp.cheats);
	if (cheats_on(&cheats)) game_cheats_apply();
	cheatsOpen = false;
	patchesOpen = false;
	ovl_close_all();
	ui_on_background(on_background);
	ui_on_foreground(on_foreground);

	mc = NULL;
	gameTexAll = true;
	sceneBelow = false, sceneNow = true; /* (#178: the game's first scene's screen at once) */
	frameCount = 0;
	gameFrozen = false; /* (the last game's menu freeze: a new session's sound starts unpaused, #25) */
	aheadCut = 0, aheadMs = 0, aheadTimed = 0, aheadOffSaid = false;
	ahead_turns_forget(); /* (run-ahead: each game starts with what the setting says) */
	if (emu_gpu(&emu) && cfg->runAhead > 0) fprintf(stderr, "run-ahead: off for this game (its core draws with the GPU: a state costs more than a frame)\n");
	else fprintf(stderr, "run-ahead: %s%s\n", cfg->runAhead <= 0 ? "off" : cfg->runAhead == 1 ? "1 frame" : "2 frames", cfg->runAhead > 0 && cfg->frameBuffer ? " (the frame buffer off with it)" : "");
	mapAnimStart = 0; /* (the last game's count was further on) */
	menuOpen = false;
	snprintf(subCode, sizeof(subCode), "%s", emu.gameCode);
	ss_setup(rom, subCode);
	texW = texH = 0;
	game_tex_fit(emu.w, emu.h);
	ss_textures();
	wipe_pump();
	unsigned bc = (unsigned) strtoul(cfg->borderColor, NULL, 16);
	borderColor = (SDL_Color) { (bc >> 16) & 0xFF, (bc >> 8) & 0xFF, bc & 0xFF, 255 };
	overlayMode[0][0] = overlayMode[1][0] = 0;
	bezelKey[0][0] = bezelKey[1][0] = 0;
	uint32_t logoGen = logo_generation();
	logoSub = 1;
	if (ui_load_logo(cfg, rom, emu.gameCode, logoTex, &logoW, &logoH, &logoPixel)) wipe_pump(), make_logo_canvas();
	logoProvisional = ui_logo_provisional();
	wipe_pump();

	memset(pageLen, 0, sizeof(pageLen));
	memset(rowN, 0, sizeof(rowN));
	pages[PG_GAME][pageLen[PG_GAME]++] = M_RESUME;
	pages[PG_GAME][pageLen[PG_GAME]++] = M_RESTART;
	if (discSet) pages[PG_GAME][pageLen[PG_GAME]++] = M_DISC;
	pages[PG_GAME][pageLen[PG_GAME]++] = M_SAVE;
	pages[PG_GAME][pageLen[PG_GAME]++] = M_LOAD;
	pages[PG_GAME][pageLen[PG_GAME]++] = M_UNDO;
	pages[PG_GAME][pageLen[PG_GAME]++] = M_SLOT;
	pages[PG_GAME][pageLen[PG_GAME]++] = M_CHEATS;
	pages[PG_GAME][pageLen[PG_GAME]++] = M_SHOT;
	if (ra_enabled()) pages[PG_GAME][pageLen[PG_GAME]++] = M_ACH;
	clip_item();
	/* (Patches left out, owner, Nov 24, 2026. Submit a bug report: the
	 * System page's last row, "@bug", since Dec 8, 2026) */
	if (fromLibrary) pages[PG_GAME][pageLen[PG_GAME]++] = M_LIBRARY;
	pages[PG_GAME][pageLen[PG_GAME]++] = M_EXIT;
	ui_color_correction(cfg->colorCorrection); /* (Display > Color Correction, for this session's pictures) */
	ui_shader(cfg->shader);
	game_setting_rows(gm, nScreens >= 2, rowKeys, rowN);
	set_page(0);
	slot_pick_newest();

	ui_script_reader(script_read, fb_hash); /* (a test script's UNTIL, PEEK and HASH) */
	if (cfg->loadState[0]) {
		if (!state_load(cfg->loadState)) fprintf(stderr, "could not load %s\n", cfg->loadState);
		cfg->loadState[0] = 0;
		/* replay_start (tools/replay.py): the state is a bug report's, taken
		 * with the frame buffer's next frame already run: the first turn
		 * doesn't run one of its own, as the turn it was taken in didn't */
		if (cfg->replayStart && frame_buffer_on()) aheadReady = true;
	} else if (patchHandoff[0] && file_exists(patchHandoff)) {
		/* GEN-9: patches switched without upsetting the saves: on from that very moment */
		stateNoCheck = true; /* (saved with the ROM before the change, on purpose) */
		bool ok = state_load(patchHandoff);
		stateNoCheck = false;
		remove(patchHandoff);
		patchHandoff[0] = 0;
		if (!stateWarned) ui_osd(ok ? "Patches changed: carrying on from where you were" : "Patches changed");
	} else if (cfg->autoLoad && !patchReload && resume_any()) { /* (not right after switching a patch) */
		int from = -1;
		if (resume_newest(&from)) {
			if (!stateWarned && !cfg->barHint) { /* (the hint says it, when it's on; off, no word of the menu: the owner, Dec 7, 2026) */
				if (from >= 0) ui_osd("Resumed from slot %d", from);
				else ui_osd("Resumed");
				osd_icon(PI_PLAY);
			}
		} else if (stateLoadKind == STATE_FILE_OTHER_CORE) {
			/* (RetroArch's automatic state, from another of its GBA cores) */
			ui_osd_long("Not resumed: RetroArch saved this state with another SNES core. Set RetroArch's SNES core to bsnes to share states.");
		}
	}
	played_begin();
	if (QUICK_BAR && cfg->barPinned) barOpen = true, barSince = ui_clock_ms(); /* (pinned: up from the start) */
	wipe_pump();
	rewind_setup();

	/* The device runs at a fixed rate. The GBA's own rate follows the game's
	 * sound settings (32768 Hz at power-on, 65536 Hz once Zero Mission is
	 * running...) and can change at any moment, so samples go through a
	 * converter that is rebuilt whenever it does. Opening the device at the
	 * rate of the moment made resumed games starve and fresh boots overflow. */
	SDL_AudioSpec want = { 0 }, have;
	want.freq = 48000;
	want.format = AUDIO_S16SYS;
	want.channels = 2;
	/* RETRODS_AUDIO_SAMPLES: testing only (SDL's dummy driver keeps exact time
	 * only when the buffer is a whole number of milliseconds, e.g. 480) */
	want.samples = getenv("RETRODS_AUDIO_SAMPLES") ? atoi(getenv("RETRODS_AUDIO_SAMPLES")) : 512;
	sound_preview_stop(); /* (Settings' Unlock sound, on a device of its own) */
	SDL_AudioDeviceID audio = startvoice_take(&want, &have); /* (the game's own voice still speaking, #263: its sound comes after it) */
	if (!audio) {
		/* (30 ms and more on the Duo: a spinning disc stood still for it) */
		AudioOpen o = { &want, &have, 0 };
		wipe_beside(audio_open, &o);
		audio = o.dev;
	}
#if !defined(__ANDROID__)
	if (!audio && getenv("AUDIODEV")) {
		/* the device launch.sh asked for (the RG DS Plus's Stock Linux OS: ALSA's pulse)
		 * won't open: the driver's own default instead */
		fprintf(stderr, "no audio on %s (%s): the default device instead\n", getenv("AUDIODEV"), SDL_GetError());
		unsetenv("AUDIODEV");
		SDL_AudioQuit();
		SDL_AudioInit(NULL);
		audio = SDL_OpenAudioDevice(NULL, 0, &want, &have, 0);
	}
#endif
	if (!audio) {
		/* (a player on ROCKNIXDS heard nothing: the driver SDL picked may
		 * not reach the sound server; the others, in turn) */
		fprintf(stderr, "no audio with %s: %s\n", SDL_GetCurrentAudioDriver() ? SDL_GetCurrentAudioDriver() : "no driver", SDL_GetError());
		static const char* const tryDrivers[] = { "pipewire", "pulseaudio", "alsa" };
		const char* first = SDL_GetCurrentAudioDriver();
		for (int i = 0; i < 3 && !audio; ++i) {
			if (first && !strcmp(first, tryDrivers[i])) continue;
			SDL_AudioQuit();
			if (SDL_AudioInit(tryDrivers[i]) != 0) continue;
			audio = SDL_OpenAudioDevice(NULL, 0, &want, &have, 0);
			if (!audio) fprintf(stderr, "no audio with %s: %s\n", tryDrivers[i], SDL_GetError());
		}
		if (!audio) SDL_AudioQuit(), SDL_AudioInit(NULL);
	}
	if (audio) {
		SDL_PauseAudioDevice(audio, 0);
		fprintf(stderr, "audio: %s%s%s, %d Hz, %d channels, %d samples\n", SDL_GetCurrentAudioDriver(), getenv("AUDIODEV") ? " on " : "",
		        getenv("AUDIODEV") ? getenv("AUDIODEV") : "", have.freq, have.channels, have.samples);
	} else {
		fprintf(stderr, "no audio: %s\n", SDL_GetError());
	}
	/* video clips (issue #28): the sound as it's queued, at the rate asked for */
	clipRate = audio ? want.freq : 0;
	clip_start(cfg->clipSeconds, clipRate, cfg->clipFps);
	SDL_AudioStream* audioConv = NULL;
	int convFrom = 0;
	/* The sound delay in use: the setting, raised a step when the sound keeps
	 * running dry (audio_auto; only for this run, the setting is left alone) */
	int audioMs = cfg->audioLatency;
	int targetQueued = want.freq * audioMs / 1000;
	uint64_t audioQuietUntil = 0; /* no dry-queue counting before this frame: the sound was being started again */
	uint64_t dryWindowStart = 0;
	int dryQueueBefore = 1, dryEvents = 0;
	/* testing only: RETRODS_TEST_STARVE=1 throws away the sound of 20 frames in every 100 (after frame 200) */
	const bool testStarve = getenv("RETRODS_TEST_STARVE") && atoi(getenv("RETRODS_TEST_STARVE"));

	static int16_t samples[4096 * 2];
	uint32_t lastRoomKey = 0;
	/* the room key as it is now, and for how many frames it's held */
	uint32_t seenRoomKey = 0;
	int seenRoomFor = 0;
	int sinceMapRequest = 1 << 20;
	bool mapWant = false; /* a capture is due: asked for before the next frame */
	uint32_t mapWantKey = 0;
	int lastFails = 0;
	bool forceMap = true, wasDark = false;
	long refreshAt = -1;
	hotkeys_setup();
	const int modBtn = hkMod;
	/* SELECT or START as the hotkey: a GBA button, held back from the game
	 * while it's down and handed over if it comes up with nothing pressed */
	const bool modIsGame = modBtn == B_SELECT || modBtn == B_START;
	bool comboUsed = false, ffModUsed = false; /* (ffModUsed: hotkey + R2 fast-forwarded) */
	int comboHold = -1, comboFrames = 0; /* menu combo: the button held back, frames since */
	int comboPulse[2] = { 0, 0 };        /* SELECT, START handed to the game late */
	int modPulse = 0; /* the hotkey button (SELECT or START), tapped alone: handed to the game */
	unsigned ffPhase = 0;
	bool noPace = getenv("RETRODS_NOPACE") != NULL;
	enum GameExit exitTo = GAME_QUIT_APP;
	bool done = false;
	bool wasMenu = false;
	bool wipedNow = false; /* (#95: this turn played the start's wipe: its time isn't a stall or a slow frame) */

	/* #95: the game's loaded: the band up at the left edge before its first frame */
	wipe_wait_band();
	pacedFallback = false; /* (a new game: matched again, if it's on) */
	pacing_update();
	const double freq = (double) SDL_GetPerformanceFrequency();
	double next = SDL_GetPerformanceCounter() / freq;
	double fpsT0 = next;
	int fpsFrames = 0;

#ifdef __ANDROID__
	/* a target well under the frame time: the system clocks the CPU so each
	 * frame's work takes about this long, leaving room for heavier frames
	 * (with the full 16.7 ms it clocked down until frames barely fit; with
	 * 65% the average was 11 ms and uneven frames went to 17-21 ms) */
	android_perf_init((int64_t) (frameSec * 0.5 * 1e9));
	android_set_pinning(cfg->pinCores);
	android_pin_game_thread();
#endif
	wipe_pump();
	while (!done) {
		{
			/* the last iteration, if it was a stall (issue #50) */
			Uint64 t = SDL_GetPerformanceCounter();
			const double msPer = 1000.0 / (double) SDL_GetPerformanceFrequency();
			const LoopMarks* p = &loopCur;
			int queueMs = audio ? (int) (SDL_GetQueuedAudioSize(audio) / 4 * 1000 / want.freq) : 0;
			double gap = p->valid ? (double) (t - p->top) * msPer : 0;
			if (gap > STALL_MS && gap < 5000 && !wipedNow) {
				++stallCount;
				if (gap > stallWorst) stallWorst = gap;
				if (stallLogged < STALL_LINES) {
					++stallLogged;
					char keptNote[96] = "";
					if (p->kept) snprintf(keptNote, sizeof(keptNote), "; the game and its sound went on meanwhile (%d frame(s))", p->kept);
					fprintf(stderr,
					        "frame %llu: stall: %.0f ms between frames: waiting for the frame buffer %.1f, input and menu %.1f, emulating %.1f "
					        "(sound hand-off %.1f), second screen %.1f, drawing %.1f (top screen %.1f, bottom %.1f), after drawing %.1f, "
					        "sleeping %.1f (of %.1f asked); ran %.1f ms of it, preempted %ld time(s); sound queue %d -> %d ms; "
					        "ended at %.3f s on the system clock (as the kernel's and the journal's)%s\n",
					        p->frame, gap, (double) (p->synced - p->top) * msPer, (double) (p->emu0 - p->synced) * msPer,
					        (double) (p->emu1 - p->emu0) * msPer, p->audio, (double) (p->draw0 - p->emu1) * msPer,
					        (double) (p->draw1 - p->draw0) * msPer, p->presentTop, p->presentBottom, (double) (p->sleep0 - p->draw1) * msPer,
					        (double) (p->end - p->sleep0) * msPer, p->sleepWant * 1000.0, thread_cpu_ms() - p->cpuMs,
					        thread_preemptions() - p->preempt, p->queueMs, queueMs, mono_seconds(), p->kept ? keptNote : "");
				}
			}
			/* (a stall is one bad moment, whatever its length; after the menu the sound is still filling up) */
			if (p->ahead && gap > 0 && gap <= STALL_MS && !wipedNow) ahead_turn(gap, frameSec * 1000.0, audio ? queueMs : -1, audioMs);
			loopCur = (LoopMarks) { .top = t, .cpuMs = thread_cpu_ms(), .preempt = thread_preemptions(), .queueMs = queueMs, .frame = (unsigned long long) frameCount };
			wipedNow = false;
		}
		ahead_sync(); /* the core is the loop's again */
		loopCur.synced = SDL_GetPerformanceCounter();
		screen_restore_apply();
		Uint64 workT0 = SDL_GetPerformanceCounter(); /* this frame's work, without the wait at the end */
		long preempt0 = thread_preemptions();
		double cpuMs0 = thread_cpu_ms();
		if (((!logoTex[0] && !logoTex[1]) || logoProvisional) && logo_generation() != logoGen) {
			/* a logo finished extracting: the game's, or the one a scraped
			 * logo takes its size from (GEN-11) */
			logoGen = logo_generation();
			logo_refresh();
		}
		{
			/* back from sleep (frames stopped for over 2 seconds) or the
			 * renderer reset: the textures again */
			Uint32 nowT = ui_clock_ms();
			bool reset = ui_render_reset();
			if (reset || (lastLoop && nowT - lastLoop > 2000)) {
				fprintf(stderr, "frame %llu: %s, pictures rebuilt\n", (unsigned long long) frameCount,
				        reset ? "renderer reset" : "back after a pause");
				rebuild_textures();
			}
			lastLoop = ui_clock_ms();
		}
		/* (#57: off for the game only; a Dreamcast game has the stick to itself) */
		ui_stick_dpad((cfg->leftStickDpad && !(emu.sys && emu.sys->stick)) || menuOpen || barShown > 0);
		if (!ui_events()) {
			exitTo = GAME_QUIT_APP;
			break;
		}
		ui_tick();
		ui_read_buttons();
		bug_turn(menuOpen);
		if (ui_script_report()) bugQuick = true; /* (a test script's REPORT line) */
		const char* raNoteKind = ui_script_ra_note();
		if (raNoteKind) {
			/* (a test script's RA_NOTE line: a notice as RetroAchievements' own, and where it goes) */
			ra_test_note(raNoteKind);
			fprintf(stderr, "script: RA_NOTE: on screen %d (the game's screen is %d)\n", ra_screen(), game_screen());
		}
		ui_set_pinch(gm->pinch && gm->pinch() && !menuOpen && nScreens == 2);
		{
			const char* ld = ui_script_load();
			if (ld && !state_load(ld)) fprintf(stderr, "could not load %s\n", ld);
		}
		/* A bug report asked for from outside (.capture "report", a script's
		 * REPORT): made here, where the core is the loop's, with no note;
		 * its picture of both screens at this turn's draw, then it's zipped. */
		if (bugShot[0]) {
			/* (the draw that should have taken the picture didn't happen: saved without) */
			char o[200];
			bugShot[0] = 0;
			bug_finish("", o, sizeof(o));
		}
		if (bugQuick && !menuOpen) {
			char what[200];
			bugQuick = false;
			if (bug_report(what, sizeof(what))) snprintf(bugShot, sizeof(bugShot), "%s", bugPend.paths[5]);
			else fprintf(stderr, "bug report: %s\n", what);
		}

		note_poll();
		edges_update(false);

		/* ---- pointer: any tap opens the menu; taps in the menu press buttons */
		Pointer p;
		while (ui_next_pointer(&p)) {
			bug_pointer(&p);
			if (p.kind == 1) hint_dismiss(); /* (any touch puts the hint away) */
			if (p.kind >= 4) {
				if (!menuOpen) map_touch(&p);
				continue;
			}
			int mt = menuOpen ? 0 : map_touch(&p);
			if (mt == 2) forceMap = true;
			if (mt) continue;
			if (!menuOpen) {
				/* the quick bar: up from the bottom edge of the touchscreen
				 * brings it up, down puts it away; a tap still opens the
				 * menu (from the bottom edge or with the bar up: once the
				 * finger lifts without having swiped) */
				int ts = ui_touch_screen();
				float u = ui_px(ts);
				if (p.kind == 1) {
					barGesture = G_NONE;
					barDownOpen = barOpen;
					if (QUICK_BAR && p.screen == ts && barOpen) {
						SDL_Rect pin = bar_pin(ts);
						SDL_Point pt = { p.x, p.y };
						barSince = ui_clock_ms();
						barBtn = bar_button_at(ts, p.x, p.y);
						barGesture = barBtn >= 0 ? G_BTN : SDL_PointInRect(&pt, &pin) ? G_PIN : G_TRACK;
						barGX = p.x, barGY = p.y;
						continue;
					}
					if (QUICK_BAR && p.screen == ts && p.y >= screens[ts].rect.h - u * 36) {
						barGesture = G_TRACK;
						barGX = p.x, barGY = p.y;
						continue;
					}
					open_menu();
					ignorePointerUp = true;
				} else if (p.kind == 3 && (barGesture == G_TRACK || barGesture == G_BTN || barGesture == G_PIN) && p.screen == ts) {
					int dy = p.y - barGY;
					if (!barOpen && dy <= -u * 10) {
						barOpen = true;
						barSince = ui_clock_ms();
						barGesture = G_DONE;
						if (debug) fprintf(stderr, "frame %llu: quick bar up\n", (unsigned long long) frameCount);
					} else if (barOpen && dy >= u * 10) {
						bar_close();
						barGesture = G_DONE;
					}
				} else if (p.kind == 2) {
					int g = barGesture;
					barGesture = G_NONE;
					if (g == G_BTN && p.screen == ts && bar_button_at(ts, p.x, p.y) == barBtn) {
						int bb = barBtn;
						barSince = ui_clock_ms();
						if (bb != BB_EXIT) barExitArmed = 0;
						if (bb == BB_SAVE) {
							bool ok = user_save(gp.quick);
							ui_osd(ok ? "State saved." : "Save failed.");
							if (ok) barLit = bb, barLitAt = barSince;
						} else if (bb == BB_LOAD) {
							if (!file_exists(gp.quick)) ui_osd("No quick state saved yet.");
							else if (user_load(gp.quick)) { if (!stateWarned) ui_osd("State loaded."); forceMap = true, barLit = bb, barLitAt = barSince; }
							else ui_osd("Load failed.");
						} else if (bb == BB_SETTINGS) {
							open_menu();
							ignorePointerUp = false;
						} else if (bb == BB_BUG) {
							char what[200];
							/* the moment now, then the game paused for a note */
							if (bug_report(what, sizeof(what))) barLit = bb, barLitAt = barSince, open_menu(), note_open(true);
							else ui_osd("%s", what);
						} else if (bb == BB_EXIT) {
							if (!barExitArmed) {
								barExitArmed = barSince;
								ui_osd("Tap again to close RetroDS.");
							} else {
								exitTo = GAME_QUIT_APP;
								done = true;
							}
						}
					} else if (g == G_PIN && p.screen == ts) {
						SDL_Rect pin = bar_pin(ts);
						SDL_Point pt = { p.x, p.y };
						if (SDL_PointInRect(&pt, &pin)) {
							cfg->barPinned = !cfg->barPinned;
							barSince = ui_clock_ms();
							save_prefs();
							ui_osd(cfg->barPinned ? "Pinned: the bar stays up." : "Unpinned: the bar hides after 5 seconds.");
						}
					} else if (g == G_TRACK) {
						/* a tap, not a swipe: with the bar up, it goes away (pinned,
						 * it stays, and a tap outside it opens the menu);
						 * otherwise the menu */
						SDL_Rect b = bar_rect(ts);
						SDL_Point pt = { barGX, barGY };
						if (barDownOpen && !cfg->barPinned) {
							bar_close();
						} else if (!barDownOpen || !SDL_PointInRect(&pt, &b)) {
							open_menu();
							ignorePointerUp = false;
						}
					}
				}
				continue;
			}
			if (p.screen != ui_touch_screen()) continue;
			if (menu_touch(p, &exitTo)) done = true;
		}
		if (done) break;

		/* ---- the menu combo (menu_combo = select+start; on Android, where HOME
		 * belongs to the system): pressing both opens the menu. The first of
		 * the two is held back from the game for a few frames, so that a combo
		 * doesn't also press SELECT (a map in some games) or START (pause);
		 * if the other doesn't follow, it goes to the game after all. */
		bool comboOpened = false;
		if (!menuOpen && !strcmp(cfg->menuCombo, "select+start")) {
			if (comboHold < 0) {
				if (btn_pressed(B_SELECT) && btn_pressed(B_START)) comboHold = B_START, comboFrames = 0;
				else if (btn_pressed(B_SELECT) && !btnNow[B_START]) comboHold = B_SELECT, comboFrames = 0;
				else if (btn_pressed(B_START) && !btnNow[B_SELECT]) comboHold = B_START, comboFrames = 0;
			}
			if (comboHold >= 0) {
				int other = comboHold == B_SELECT ? B_START : B_SELECT;
				if (btnNow[comboHold] && btnNow[other]) {
					open_menu();
					comboOpened = true;
					/* (not a hotkey, nor a plain SELECT for the game: only when the
					 * hotkey is one of the two; with HOME, marking it ate the next
					 * HOME, the device's Back on Android, that should close the menu, #124) */
					if (modBtn == B_SELECT || modBtn == B_START) comboUsed = true;
					comboHold = -1;
				} else if (!btnNow[comboHold]) {
					comboPulse[comboHold == B_START] = 4; /* a quick tap: give it to the game now */
					comboHold = -1;
				} else if (++comboFrames > 5) {
					comboHold = -1; /* just held: the game gets it from here */
				}
			}
		} else {
			comboHold = -1;
		}

		/* ---- HOME (or the hotkey modifier) alone toggles the menu; with a button it's a hotkey */
		bool mod = btnNow[modBtn];
		/* Hotkey + R2 (R2 no action's button): fast-forward, as R2 alone,
		 * with the game's buttons going through, so text can still be
		 * skipped (RetroArch's habit; issue #44). No hotkeys meanwhile,
		 * and letting go of the hotkey doesn't open the menu. */
		bool ffMod = false;
		if (mod && !menuOpen && ff_on() && btnNow[B_R2] && !(rewind_on() && btnNow[B_L2])) {
			ffMod = true;
			for (int i = 0; i < HK_COUNT; ++i) ffMod = ffMod && hkBtn[i] != B_R2;
			if (ffMod) comboUsed = ffModUsed = true;
		}
		if (mod && !menuOpen && !ffMod) {
			for (int i = 0; i < HK_COUNT; ++i) {
				if (hkBtn[i] < 0 || !btn_pressed(hkBtn[i])) continue;
				comboUsed = true;
				if (debug) fprintf(stderr, "hotkey: %s\n", hotkeyNames[i]);
				switch (i) {
				case HK_QUIT: exitTo = GAME_QUIT_APP, done = true; break;
				/* (the quick state, as the quick bar's buttons) */
				case HK_SAVE:
					if (user_save(gp.quick)) ui_osd("State saved."), osd_icon(PI_SAVE);
					else ui_osd("Save failed.");
					break;
				case HK_LOAD:
					if (!file_exists(gp.quick)) ui_osd("No quick state saved yet.");
					else if (user_load(gp.quick)) { if (!stateWarned) ui_osd("State loaded."), osd_icon(PI_LOAD); forceMap = true; }
					else ui_osd("Load failed.");
					break;
				case HK_BAR: bar_toggle(); break;
				case HK_SWAP: swap_screens(); break;
				case HK_SHADER:
					set_shader(cfg->shader != SH_OFF ? SH_OFF : cfg->shaderLast > SH_OFF && cfg->shaderLast < SH_COUNT ? cfg->shaderLast : SH_SCANLINES);
					ui_osd("%s", tr(shader_label(cfg->shader)));
					break;
				}
			}
		}
#ifdef RETRODS_LOCAL_BUILD
		/* (local builds only, scripts/build-local.sh and make LOCAL=1: HOME +
		 * SELECT saves a bug report, no note, as .capture "report" does; for
		 * the owner's checklists. CI's builds don't have it.) */
		if (btnNow[B_HOME] && btn_pressed(B_SELECT) && !menuOpen && modBtn == B_HOME) {
			bool taken = false;
			for (int i = 0; i < HK_COUNT; ++i) taken = taken || hkBtn[i] == B_SELECT;
			if (!taken) {
				fprintf(stderr, "hotkey: bug report (local build)\n");
				bugQuick = true;
				comboUsed = true;
			}
		}
#endif
		bool menuBack = false; /* (HOME in the menu, the device's Back on Android: a step back there, as B, #124) */
		if (btn_released(B_HOME) && !(modBtn == B_HOME && comboUsed)) {
			if (menuOpen) menuBack = true;
			else open_menu();
		}
		if (btn_released(modBtn)) {
			if (comboUsed && !ffModUsed) suppress_held(); /* (not after hotkey + R2: the game had them) */
			else if (!menuOpen && modIsGame) modPulse = 4; /* tapped alone: the game gets it */
			comboUsed = ffModUsed = false;
		}
		if (done) break;

		if (menu_pad(comboOpened, wasMenu, menuBack, audio, &exitTo, &done)) break;
		if (!menuOpen) haptics_none(); /* (the game plays: nothing, #109) */
		if (wasMenu && !menuOpen) {
			fprintf(stderr, "menu: closed\n"); /* (for the tests) */
			if (noteOpen) note_done(true); /* (closed some other way: saved with what's typed) */
			suppress_held();
			if (QUICK_BAR && cfg->barPinned) barOpen = true, barSince = ui_clock_ms(); /* (pinned: back after the menu) */
			if (audio) SDL_PauseAudioDevice(audio, 0);
			next = SDL_GetPerformanceCounter() / freq;
			fpsT0 = next;
			fpsFrames = 0;
			pacedMisses = pacedMissSecs = 0; /* (the menu's time isn't the game's) */
			forceMap = true;
			audioQuietUntil = frameCount + 150; /* (the queue was cleared for the menu: refilling) */
		}
		wasMenu = menuOpen;

		if (menuOpen) {
			menu_haptics(); /* (#109) */
			ra_idle();
			ui_clear();
			draw_game();
			draw_menu();
			script_shot(); /* (a test's picture of the menu: scripts/duo-run.sh's on the Duo) */
			ui_present();
			SDL_Delay(16);
			next = SDL_GetPerformanceCounter() / freq;
			continue;
		}

		/* ---- emulate */
		uint32_t keys = 0;
		for (int b = 0; b < B_COUNT; ++b) {
			if (!btnNow[b]) suppress[b] = false; /* released: counts again */
		}
		if (modIsGame && btnNow[modBtn]) {
			/* the hotkey (SELECT or START) held: the actions' buttons are
			 * kept from the game until released, the rest go through */
			for (int i = 0; i < HK_COUNT; ++i) {
				if (hkBtn[i] >= 0 && btnNow[hkBtn[i]]) suppress[hkBtn[i]] = true;
			}
		}
		if (!btnNow[modBtn] || modIsGame || ffMod) {
			keys |= fb_keys(true); /* the player's choices (GEN-10), else the pad's own */
			if (HELD(B_START) && modBtn != B_START && comboHold != B_START) keys |= K_START;
			if (HELD(B_SELECT) && modBtn != B_SELECT && comboHold != B_SELECT) keys |= K_SELECT;
			keys |= fb_keys(false); /* the shoulders and the D-pad, as chosen (GEN-10; L2 and R2 where they're the game's) */
		}
		if (modPulse > 0) keys |= modBtn == B_START ? K_START : K_SELECT, --modPulse;
		if (comboPulse[0] > 0) keys |= K_SELECT, --comboPulse[0];
		if (comboPulse[1] > 0) keys |= K_START, --comboPulse[1];
		if (gm->keys) keys = gm->keys(keys); /* (the module's: keys taken for its pages, a tap's presses added) */
		{
			/* SOTN-6: the game stopped for the menu page: no frames, no sound */
			bool now = gm->frozen && gm->frozen();
			if (now != gameFrozen && audio) {
				SDL_PauseAudioDevice(audio, now);
				if (now) SDL_ClearQueuedAudio(audio);
				else audioQuietUntil = frameCount + 150;
			}
			if (gameFrozen && !now) next = SDL_GetPerformanceCounter() / freq;
			gameFrozen = now;
			if (now) {
				ra_idle();
				ui_clear();
				draw_game();
				ui_present();
				SDL_Delay(16);
				next = SDL_GetPerformanceCounter() / freq;
				continue;
			}
		}
		{
			static uint32_t lastKeys;
			if (debug && keys != lastKeys) fprintf(stderr, "frame %llu: game keys %03x\n", (unsigned long long) frameCount, keys);
			lastKeys = keys;
		}

		bool rewinding = rewind_on() && btnNow[B_L2];
		bool ff = ff_on() && btnNow[B_R2] && !rewinding;
		ffBox = ff;
		/* Max (ff_speed 0): as many frames as fit in about 70% of a display
		 * frame (the rest for drawing it), up to FF_MAX_RUNS; the sound
		 * thinned out by the last count */
		const bool ffMax = ff && cfg->ffSpeed <= 0;
		static int maxRan = 4;
		int runs = ffMax ? FF_MAX_RUNS : ff ? cfg->ffSpeed : 1;
		int thin = ffMax ? maxRan : runs; /* every thin-th sound sample kept */
		/* Audio keeps flowing during fast-forward: every runs-th sample is kept,
		 * so the device gets real-time worth of (sped-up) sound. Starving it
		 * makes PulseAudio/PipeWire grow their buffers after each underrun,
		 * which is what made the lag worse every time. */
		int queuedNow = audio ? (int) (SDL_GetQueuedAudioSize(audio) / 4) : 0;
		bool dropAudio = queuedNow > targetQueued * 3; /* hard cap on drift */
		/* Health report (always on, every 5 s when something went wrong): audio
		 * underruns (the queue ran dry = a crackle), slow loop iterations, and
		 * how often the background map capture was running. */
		{
			static int underruns, slow, captureBusy, dropped, n;
			static int queueLo = 1 << 30, queueHi = -1, quietWindows; /* the queue's range this window (ms) */
			static long preemptT0 = -1;
			if (preemptT0 < 0) preemptT0 = thread_preemptions();
			static Uint64 lastIter;
			Uint64 nowT = SDL_GetPerformanceCounter();
			if (lastIter && !ff && (nowT - lastIter) * 1000 / SDL_GetPerformanceFrequency() > 25) ++slow;
			lastIter = nowT;
			if (audio && frameCount > 120 && queuedNow == 0 && !ff) ++underruns;
			/* The sound keeps running dry (a queue that had sound in it a frame ago and has
			 * none now, three times in about 10 s): the sound delay goes up a step. Not while
			 * fast-forwarding or rewinding, nor for 2.5 s after either or after the menu
			 * (the queue is being filled again then). */
			if (ff || rewinding || dropAudio) audioQuietUntil = frameCount + 150;
			if (audio && cfg->audioAuto && frameCount > 120 && frameCount >= audioQuietUntil) {
				if (queuedNow == 0 && dryQueueBefore > 0) {
					if (!dryEvents || frameCount - dryWindowStart > 600) dryWindowStart = frameCount, dryEvents = 0;
					if (++dryEvents >= 3) {
						static const int steps[] = { 32, 64, 96, 128, 192 };
						int to = audioMs;
						for (size_t k = 0; k < sizeof(steps) / sizeof(steps[0]); ++k)
							if (steps[k] > audioMs) { to = steps[k]; break; }
						if (to != audioMs) {
							fprintf(stderr, "frame %llu: the sound ran dry %d times in %.0f s: sound delay raised from %d to %d ms "
							                "for this run (audio_auto = 0 turns this off)\n",
							        (unsigned long long) frameCount, dryEvents, (double) (frameCount - dryWindowStart) / 60.0, audioMs, to);
							audioMs = to;
							targetQueued = want.freq * audioMs / 1000;
							ui_osd_long("Sound delay raised to %d ms: the sound kept breaking up", audioMs);
						}
						dryEvents = 0;
						audioQuietUntil = frameCount + 150; /* (the queue climbs to the new level first) */
					}
				}
				dryQueueBefore = queuedNow;
			} else {
				dryQueueBefore = 1;
			}
			if (audio && frameCount > 120 && !ff && !rewinding) {
				int qMs = queuedNow * 1000 / want.freq;
				if (qMs < queueLo) queueLo = qMs;
				if (qMs > queueHi) queueHi = qMs;
			}
			if (mc && mapcap_busy(mc)) ++captureBusy;
			if (dropAudio && !ff) ++dropped; /* (the queue over 3x its target: this frame's sound thrown away, a gap) */
			if (++n >= 300) {
#ifdef __ANDROID__
				const bool report = true; /* performance on Android devices is still being measured */
#else
				const bool report = underruns || slow || dropped || stallCount || keptTotal || debug;
#endif
				/* (all well: the line still comes every 30 s, for the queue's range) */
				bool show = report;
				if (!show && audio && ++quietWindows >= 6) show = true;
				if (show) quietWindows = 0;
				if (show) {
					double ms = 1000.0 / SDL_GetPerformanceFrequency() / n;
					fprintf(stderr, "frame %llu: last 5 s: %.1f fps, %d audio underrun(s), %d slow frame(s), map capture busy %d%%, "
					                "audio queue %d ms; per frame: emulating %.2f ms, drawing %.2f ms; game thread preempted %ld time(s)",
					        (unsigned long long) frameCount, fps, underruns, slow, captureBusy * 100 / n,
					        queuedNow * 1000 / want.freq, emuTicks * ms, drawTicks * ms, thread_preemptions() - preemptT0);
					if (queueHi >= 0) fprintf(stderr, "; audio queue between %d and %d ms (sound delay %d ms)", queueLo, queueHi, audioMs);
					if (stallCount) fprintf(stderr, "; %d stall(s) over %d ms, the longest %.0f ms", stallCount, STALL_MS, stallWorst);
					if (dropped) fprintf(stderr, "; sound thrown away on %d frame(s) (queue too long)", dropped);
					if (keptTotal) fprintf(stderr, "; %u frame(s) run while the screen held a frame up", keptTotal);
					if (cfg->runAhead > 0) {
						fprintf(stderr, "; run-ahead %d", run_ahead());
						if (aheadCut) fprintf(stderr, " (set to %d: the game couldn't keep up)", cfg->runAhead);
						else if (emu.aheadBroken) fprintf(stderr, " (off for this game: a state didn't load back)");
						else if (aheadWaits) fprintf(stderr, " (waiting: a hidden copy of the core is at work)");
						else if (!run_ahead()) fprintf(stderr, " (held: the second screen goes with the game's picture here)");
					}
					fputc('\n', stderr);
				}
				underruns = slow = captureBusy = dropped = n = 0;
				queueLo = 1 << 30, queueHi = -1;
				stallCount = stallLogged = 0, stallWorst = 0;
				keptTotal = 0;
				preemptT0 = thread_preemptions();
				emuTicks = drawTicks = 0;
			}
		}
		if (debug && audio && frameCount % 30 == 0) {
			fprintf(stderr, "audio queue %d ms%s\n", queuedNow * 1000 / want.freq, ff ? " (ff)" : "");
		}
		ahead_keep_up(frameSec * 1000.0, !noPace && !ff && !rewinding);
		Uint64 emuT0 = SDL_GetPerformanceCounter(), raT = 0, audT = 0;
		double emuCpu0 = thread_cpu_ms();
		if (rewinding) {
			/* Rewinding: each frame goes back one state of the buffer (two
			 * frames) and runs one frame to draw it, so it plays backwards at
			 * double speed; silent, no achievements. At the buffer's start
			 * the picture stays. */
			aheadReady = false; /* (a frame emulated ahead belongs to the present) */
			bug_reset();
			if (emu_rewind_step(&emu)) {
				emu_frame(&emu, 0);
				rewindBox = 1;
			} else {
				rewindBox = 2;
			}
			while (emu_audio_read(&emu, samples, 4096) > 0) {}
			rewindTick = 0;
			wasRewinding = true;
		} else if (wasRewinding) {
			wasRewinding = false;
			rewindBox = 0;
			forceMap = true; /* the map, as of where the rewind stopped */
		}
		/* Snapshots of the game between frames are taken here, with the keys
		 * the next frame runs with: bsnes runs the emulation to a sync point to
		 * take a state, and the game may read the controller on the way
		 * (emu_state_save_live). */
		if (!rewinding && runs > 0) {
			bug_tick(keys);
			if (gm->before_frame) gm->before_frame(keys);
			if (mapWant && mc && !mapcap_busy(mc) && mapcap_request(mc, &emu, keys)) {
				sinceMapRequest = 0;
				lastRoomKey = mapWantKey;
				forceMap = false;
			}
			mapWant = false;
		}
		int ran = 0;
		for (int i = 0; i < (rewinding ? 0 : runs); ++i) {
			if (ffMax && i > 0 && (SDL_GetPerformanceCounter() - emuT0) / freq > frameSec * 0.7) break;
			++ran;
			if (i == 0 && aheadReady) aheadReady = false; /* emulated by the worker while the last frame was shown */
			else run_frame(keys, ff ? 0 : run_ahead());
			Uint64 raT0 = SDL_GetPerformanceCounter();
			ra_frame();
			raT += SDL_GetPerformanceCounter() - raT0;
			Uint64 audT0 = SDL_GetPerformanceCounter();
			size_t got;
			while ((got = emu_audio_read(&emu, samples, 4096)) > 0) {
				if (!audio || dropAudio) continue;
				if (testStarve && frameCount > 200 && frameCount % 100 >= 20 && frameCount % 100 < 40) continue;
				if (thin > 1) {
					size_t outN = 0;
					for (size_t f = 0; f < got; ++f) {
						if (ffPhase++ % thin == 0) {
							samples[outN * 2] = samples[f * 2];
							samples[outN * 2 + 1] = samples[f * 2 + 1];
							++outN;
						}
					}
					got = outN;
				}
				if (!got) continue;
				/* matched to the display, the game makes its sound audioSpeed times
				 * faster than real time: resample it from that much higher a rate */
				int rate = (int) lround(emu_audio_rate(&emu) * audioSpeed);
				if (rate != convFrom || !audioConv) {
					if (audioConv) SDL_FreeAudioStream(audioConv);
					audioConv = SDL_NewAudioStream(AUDIO_S16SYS, 2, rate, AUDIO_S16SYS, 2, want.freq);
					if (debug || convFrom) fprintf(stderr, "frame %llu: game audio rate %d Hz\n", (unsigned long long) frameCount, rate);
					convFrom = rate;
				}
				if (!audioConv) continue;
				SDL_AudioStreamPut(audioConv, samples, (int) got * 4);
				static int16_t conv[8192 * 2];
				int bytes;
				while ((bytes = SDL_AudioStreamGet(audioConv, conv, sizeof(conv))) > 0) {
					/* The loop's pace is the display's more often than its own clock's
					 * (matched, and on the Duo even when not): the sound gives
					 * instead, kept level by a small change of rate (issue #75). */
					if (!ff && !rewinding && bytes >= 8) {
						static double carry;
						int q = (int) (SDL_GetQueuedAudioSize(audio) / 4);
						bytes = audio_stretch(conv, bytes / 4, (int) sizeof(conv) / 4, audio_stretch_ratio(&audioRate, q, targetQueued), &carry) * 4;
					}
					sound_mix(conv, bytes / 4); /* (an unlock's sound, RetroAchievements' notices) */
					clip_audio(conv, bytes / 4); /* (as played, before the volume) */
					int vol = ui_volume();
					if (vol < 100) {
						/* (squared: closer to how loud it sounds) */
						int gain = vol * vol * 65536 / 10000;
						for (int k = 0; k < bytes / 2; ++k) conv[k] = (int16_t) (conv[k] * gain >> 16);
					}
					SDL_QueueAudio(audio, conv, bytes);
				}
			}
			audT += SDL_GetPerformanceCounter() - audT0;
		}
		if (ran > 0) clip_advance((int64_t) (ran * frameSec * 1e6));
		if (ffMax) maxRan = SDL_max(1, ran);
		runs = rewinding ? runs : SDL_max(1, ran); /* (the frames run, for the rewind buffer and the speed) */
		Uint64 emuT1 = SDL_GetPerformanceCounter();
		double emuCpu1 = thread_cpu_ms();
		emuTicks += emuT1 - emuT0;
		/* (run-ahead's step-down goes by all of this, not the frames alone:
		 * with clips on, the clip's sound is another millisecond here, and
		 * Yoshi's Island at 2 on the Duo was 15.0 ms of frames in a turn of
		 * 16.1, at 56 frames a second) */
		if (emu.ahead > 0) aheadMs += (double) (emuT1 - emuT0) * 1000.0 / SDL_GetPerformanceFrequency(), ++aheadTimed;
		++frameCount;
		/* the rewind buffer: a state every second emulated frame */
		if (rewind_on() && !rewinding && (rewindTick += runs) >= 2) {
			emu_rewind_append(&emu);
			rewindTick = 0;
		}

		/* ---- map refresh */
		if (mc) {
			++sinceMapRequest;
			{
				/* (logoIf: the logo for now, SM4-11) */
				const MapProfile* lp = mapcap_profile(mc);
				bool lf = lp && ((lp->logoIf[0].addr && memprobes_match(lp->logoIf, 2, &emu)) ||
				                 (lp->logoIfOr[0].addr && memprobes_match(lp->logoIfOr, 2, &emu)));
				if (lf) logoHolding = 60;
				else if (logoHolding > 0) --logoHolding;
				lf = lf || logoHolding > 0;
				if (debug && lf != logoForced) fprintf(stderr, "frame %llu: logo only %s\n", (unsigned long long) frameCount, lf ? "on" : "off");
				logoForced = lf;
			}
			bool dark = frame_is_dark(emu.fb);
			if (wasDark && !dark) refreshAt = (long) frameCount + 6;
			wasDark = dark;
			if (refreshAt >= 0 && (long) frameCount >= refreshAt) {
				forceMap = true;
				refreshAt = -1;
				if (debug) fprintf(stderr, "frame %llu: room transition\n", (unsigned long long) frameCount);
			}
			if (mapShownIdx >= 0 && frameCount % 30 == 0 && mapcap_in_menu(mc, &emu)) {
				/* quit to the title: the map belongs to the old session */
				mapShownIdx = -1;
				mapInactive = false;
				forceMap = true;
				/* (always logged: what sends the second screen back to the logo) */
				fprintf(stderr, "frame %llu: second screen back to the logo (the profile's menu probes matched)\n", (unsigned long long) frameCount);
			}
			uint32_t rk = mapcap_room_key(mc, &emu);
			if (rk != seenRoomKey) seenRoomKey = rk, seenRoomFor = 0;
			else ++seenRoomFor;
			/* a change counts once it has held for 3 frames (a cursor
			 * gliding to its place, Mario walking a path: not each step);
			 * a capture still running for the old one is called off, so
			 * the new one starts as soon as it has stopped */
			bool roomChanged = rk && rk != lastRoomKey && seenRoomFor >= 2;
			if (roomChanged && mapcap_busy(mc)) mapcap_cancel(mc);
			/* Back off while captures keep failing (e.g. the game says "playing"
			 * but the map can't open: intro cutscenes, briefings). Each failed
			 * attempt emulates a few seconds in the background, which starves
			 * the game and its audio on slower devices. */
			const char* why = NULL;
			int fails = mapcap_failures(mc, &why);
			if (fails != lastFails) {
				if (debug && fails) fprintf(stderr, "frame %llu: map capture failed (%d in a row): %s\n",
				                            (unsigned long long) frameCount, fails, why ? why : "?");
				const MapProfile* dp = mapcap_profile(mc);
				if (fails && why && dp && dp->dimWhenUnavailable &&
				    (!strcmp(why, "map screen did not appear") || !strcmp(why, "map button did nothing"))) {
					mapInactive = true;
				}
				lastFails = fails;
			}
			/* quick "no map here" failures (A Link to the Past indoors) cost little
			 * and are expected, so they don't back off */
			bool cheapFail = why && !strcmp(why, "map button did nothing");
			/* (a profile's own interval, when it's quicker: Swordcraft Story) */
			const MapProfile* ip = mapcap_profile(mc);
			int every = ip && ip->interval > 0 && ip->interval < cfg->mapInterval ? ip->interval : cfg->mapInterval;
			int interval = cheapFail ? every : every << SDL_min(fails, 3);
			/* after failures, a room change still triggers a try, but no more
			 * often than the normal interval */
			bool due = sinceMapRequest >= interval ||
			           ((forceMap || roomChanged) && (!fails || sinceMapRequest >= every));
			/* (requested just before the next frame, when its keys are known) */
			if (due && !mapcap_busy(mc) && mapcap_live_ok(mc, &emu)) mapWant = true, mapWantKey = rk;
			hudHide = ip && ip->hide[0].w > 0 && memprobes_match(ip->hideIf, 3, &emu);
			/* SM-7: the player moving puts the map back, centred */
			if (ip && ip->touch.scrollX) {
				uint32_t mk = (uint32_t) emu_read16(&emu, ip->touch.moved[0]) | (uint32_t) emu_read16(&emu, ip->touch.moved[1]) << 16;
				if (mk != movedKey) {
					movedKey = mk;
					if ((viewPage || viewDx || viewDy) && !mapDrag) {
						bool onlyScroll = viewPage == 0 && stitch_on();
						viewPage = viewDx = viewDy = 0;
						if (onlyScroll) {
							map_reshow(); /* (the whole map: back to the game's view, no capture) */
						} else {
							mapcap_set_view(mc, 0, 0, 0);
							mapcap_cancel(mc);
							forceMap = true;
						}
					}
				}
			}
			bool fresh = mapcap_poll(mc, mapRes.serial, &mapRes);
			if (fresh && mapcap_in_menu(mc, &emu)) {
				/* a capture that finished after quitting to the title: drop it */
			} else if (fresh) {
				/* SM-7: the scroll the game allowed (stopped at its map's edges) */
				if (!ip->touch.bgW && mapRes.page == viewPage && mapRes.askedDx == viewDx && mapRes.askedDy == viewDy && (mapRes.dx != viewDx || mapRes.dy != viewDy)) {
					viewDx = mapRes.dx, viewDy = mapRes.dy;
					mapcap_set_view(mc, viewPage, viewDx, viewDy);
				}
				map_show_new(true);
			} else if (map_anim() && mapRes.nFrames > 1 && mapShownIdx >= 0) {
				int idx = map_anim_index();
				upload_map_frame(idx);
			}
		}

		if (gm->tick) gm->tick();
		scene_update(); /* #178 */

		Uint64 drawT0 = SDL_GetPerformanceCounter();
		double drawCpu0 = thread_cpu_ms();
		/* frame buffer: start the next frame now; this one is drawn from a copy */
		int shownW, shownH;
		const uint32_t* shownFb = game_picture(&shownW, &shownH);
		if (frame_buffer_on() && !ff && !rewinding) {
			memcpy(aheadFb, shownFb, (size_t) shownW * shownH * sizeof(uint32_t));
			if (ahead_start(keys)) aheadInFlight = true, shownFb = aheadFb;
		}
		if (cfg->ghosting) shownFb = ghost_frame(shownFb, shownW, shownH);
		/* only the view the game is on needs it (all of them right after a swap,
		 * since the menu draws the game without uploading, and while the second
		 * screen shows a part of it) */
		game_tex_fit(shownW, shownH);
		if (gm->shows_picture && gm->shows_picture()) gameTexAll = true;
		for (int i = 0; i < nViews; ++i) {
			if (gameTexAll || i == screens[game_screen()].view) ui_update_texture(gameTex[i], shownFb, shownW * 4);
		}
		gameTexAll = false;
		/* (tests, RETRODS_DRAW_SHOTS_ONLY: only the frames a screenshot or a
		 * touch needs are drawn) */
		if (!ui_script_quiet()) {
			ui_sync_view(pacedHz > 0 ? pacedView : cfg->vsync ? screens[game_screen()].view : -1, pacedHz > 0 ? pacedEvery : 1); /* Match Display Rate; vsync: testing (docs/ANDROID.md) */
			{
				/* the other screen's redraw waits a frame if this one is past 70% of its time */
				/* (from this game's frame time: a PAL game's is longer, issue #21) */
				double budget = getenv("RETRODS_DRAW_BUDGET") ? atof(getenv("RETRODS_DRAW_BUDGET")) : frameSec * 1000.0 * 0.7;
				ui_present_budget(ff ? -1 : screens[game_screen()].view, workT0, budget);
			}
			ui_clear();
			draw_game();
			if (shotPending) {
				shotPending = false;
				take_screenshot();
			}
			if (bugShot[0]) {
				char o[200];
				ui_screenshot_stacked(bugShot);
				bugShot[0] = 0;
				if (bug_finish("", o, sizeof(o))) ui_osd("Bug report saved in bug-reports.");
			}
			if (clipPreview) {
				/* (the clip's card picture: the screens as Save Clip was chosen, without the menu) */
				clipPreview = false;
				free(cardPx);
				cardPx = NULL;
				ui_screenshot_stacked_keep(NULL, &cardPx, &cardPxW, &cardPxH);
			}
			{
				char clipPath[1400];
				int saved = clip_poll(clipPath, sizeof(clipPath));
				if (saved > 0) clip_gallery_picture(clipPath, clip_saved_seconds());
				if (saved > 0 && clipCard && cardPx) card_open(clipPath, true, clip_saved_seconds());
				else if (saved) ui_osd(saved > 0 ? "Clip saved" : "Clip failed");
				if (saved) clipCard = false;
			}
			if (card.open && !menuOpen) card_close(); /* (the menu closed some other way) */
			if (!menuOpen) remote_capture();
			/* (after the screenshot: not in it. On the second screen; for Final
			 * Fantasy VI on the game's: its second screen is the page being
			 * touched, FF6-6) */
			ra_draw(ra_screen());
			if (barOpen && !cfg->barPinned && barGesture == G_NONE && ui_clock_ms() - barSince > 5000) bar_close();
			draw_rewind();
			draw_hint(); /* (under the bar, as it comes up) */
			draw_bar();
			/* (the keeper: the game and its sound go on if this is held up; not
			 * for tests, whose frames are counted exactly) */
			const bool keep = cfg->keepSound && audio && !ff && !rewinding && !noPace && !ui_scripted();
			if (keep) keeper_arm(keys, audio, want.freq, targetQueued * 3, aheadInFlight ? 1 : 0);
			if (wipe_wipe_due()) {
				/* #95: the band's wipe over the game's first frame, at the
				 * display's rate; the game (and its sound) held until it's done */
				if (audio && !startvoice_on()) SDL_PauseAudioDevice(audio, 1); /* (its voice goes on, the first frame's sound behind it) */
				wipe_play_over_game(draw_game);
				if (audio) SDL_PauseAudioDevice(audio, 0);
				wipedNow = true; /* (its time isn't this frame's: no slow frame noted) */
				audioQuietUntil = frameCount + 150;
			}
			script_shot();
			ui_present();
			if (keep) {
				int kept = keeper_disarm();
				if (kept) {
					/* those frames are the game's time since: the next one is
					 * due a frame after the last of them */
					next += kept * (pacedHz > 0 && !ui_present_timed() ? frameSec / 1.005 : frameSec);
					frameCount += (unsigned) kept;
					loopCur.kept = kept;
					keptTotal += kept;
				}
			}
		} else {
			ra_undrawn_frame();
		}
		Uint64 drawT1 = SDL_GetPerformanceCounter();
		drawTicks += drawT1 - drawT0;
		{
			const double msPer = 1000.0 / (double) SDL_GetPerformanceFrequency();
			int vTop = screens[0].view, vBot = nScreens > 1 ? screens[1].view : vTop;
			loopCur.emu0 = emuT0, loopCur.emu1 = emuT1, loopCur.draw0 = drawT0, loopCur.draw1 = drawT1;
			loopCur.audio = (double) audT * msPer;
			loopCur.presentTop = ui_last_present_ms(vTop);
			loopCur.presentBottom = vBot != vTop ? ui_last_present_ms(vBot) : 0;
			loopCur.ahead = emu.ahead > 0 && !ff && !rewinding && (getenv("RETRODS_RUN_AHEAD_TURNS") || (!noPace && frameCount >= audioQuietUntil));
			loopCur.valid = !ff && !rewinding; /* (fast-forward and rewind run their own way) */
		}
		{
			double msPer = 1000.0 / (double) SDL_GetPerformanceFrequency();
			double total = (double) (drawT1 - workT0) * msPer;
			/* matched, each frame includes the wait for the display's refresh:
			 * only one that missed its refresh (about two frames long) is slow */
			if (!ff && !rewinding && !wipedNow && pacedHz > 0 && total > frameSec * 1000.0 * 1.4) ++pacedMisses;
			if (!ff && !wipedNow && total > frameSec * 1000.0 * (pacedHz > 0 ? 1.4 : 1.0)) {
				SlowFrame f = { total, (double) (emuT0 - workT0) * msPer, (double) (emuT1 - emuT0 - raT) * msPer, (double) raT * msPer,
					            (double) (drawT0 - emuT1) * msPer, (double) (drawT1 - drawT0) * msPer, 0, 0, 0,
					            (unsigned long long) frameCount };
				/* by screen (top first, as they're stacked), not by view */
				int sTop = 0, sBot = nScreens > 1 ? 1 : 0;
				int vTop = screens[sTop].view, vBot = screens[sBot].view;
				f.top = ui_last_present_ms(vTop);
				f.bottom = vBot != vTop ? ui_last_present_ms(vBot) : 0;
				int red = ui_last_redraws();
				f.redraws = ((red >> vTop) & 1) | (vBot != vTop ? ((red >> vBot) & 1) << 1 : 0);
				f.preempted = thread_preemptions() - preempt0;
				f.cpu = current_cpu();
				f.mhz = cpu_mhz(f.cpu);
				double cpuNow = thread_cpu_ms();
				f.cpuMs = cpuNow - cpuMs0;
				f.waitEmu = SDL_max(0.0, (double) (emuT1 - emuT0) * msPer - (emuCpu1 - emuCpu0));
				f.waitDraw = SDL_max(0.0, (double) (drawT1 - drawT0) * msPer - (cpuNow - drawCpu0));
				f.audio = (double) audT * msPer;
				slow_frame_note(f);
			}
			static Uint64 lastReport;
			if (drawT1 - lastReport > SDL_GetPerformanceFrequency()) {
				slow_frame_report(debug);
				lastReport = drawT1;
			}
		}
#ifdef __ANDROID__
		if (frameCount == 1) fprintf(stderr, "startup: first frame shown\n");
#endif

		/* ---- pacing: real-time clock nudged by audio queue depth */
		double now = SDL_GetPerformanceCounter() / freq;
		fpsFrames += runs; /* emulated frames */
		if (now - fpsT0 >= 1.0) {
			fps = fpsFrames / (now - fpsT0);
			speedPct = fps / game_fps() * 100.0;
			if (debug) fprintf(stderr, "speed %.1f fps (%.0f%%)\n", fps, speedPct);
			fpsFrames = 0;
			fpsT0 = now;
			if (pacedHz > 0) {
				pacedMissSecs = pacedMisses >= 3 ? pacedMissSecs + 1 : 0;
				if (pacedMisses >= 3) fprintf(stderr, "frame %llu: %d frame(s) missed the display's refresh in the last second\n", (unsigned long long) frameCount, pacedMisses);
				pacedMisses = 0;
				if (pacedMissSecs >= 3) {
					pacedFallback = true;
					pacing_update(); /* (logs the "frame pacing:" line again) */
					next = now;
				}
			}
		}
		/* fast-forward is paced too: ff_speed frames per real frame. Matched to
		 * the display, presenting in step with it sets the pace; the clock runs
		 * a little faster, as a limit for when the display doesn't make us wait. */
		next += pacedHz > 0 && !ui_present_timed() ? frameSec / 1.005 : frameSec;
		if (audio) {
			int queued = (int) (SDL_GetQueuedAudioSize(audio) / 4);
			if (queued > targetQueued * 3 / 2) next += frameSec * 0.015;
			else if (queued < targetQueued / 2) next -= frameSec * 0.015;
		}
		if (next < now - 4 * frameSec) next = now;
		if (noPace) next = now; /* benchmarking: run as fast as possible */
#ifdef __ANDROID__
		android_perf_report((int64_t) ((SDL_GetPerformanceCounter() - workT0) * 1e9 / freq));
#endif
		double wait = next - now;
		loopCur.sleep0 = SDL_GetPerformanceCounter();
		loopCur.sleepWant = wait > 0 ? wait : 0;
		if (wait > 0) {
			struct timespec ts = { 0, (long) (wait * 1e9) };
			nanosleep(&ts, NULL);
		}
		loopCur.end = SDL_GetPerformanceCounter();
	}

	keeper_stop();
	ahead_stop(); /* before anything else touches the core */
	if (!uiQuit && (exitTo == GAME_TO_LIBRARY || exitTo == GAME_TO_INTEGRATIONS || exitTo == GAME_QUIT_APP)) {
		/* #95: the game's screens as they are, without the menu: the band
		 * wipes them back to the list, or away as RetroDS closes */
		ui_clear();
		draw_game();
		if (exitTo != GAME_QUIT_APP) wipe_close(cfg);
		else wipe_exit(cfg);
	}
	ui_script_reader(NULL, NULL);
	ui_on_background(NULL);
	ui_on_foreground(NULL);
	ui_sync_view(-1, 1);
	fprintf(stderr, "leaving game after %llu frames\n", (unsigned long long) frameCount);
	undo_clear();
	if (bugPend.pending) {
		/* (a report waiting for its note: saved with what's typed) */
		char out[200];
		bug_finish(noteOpen ? noteText : "", out, sizeof(out));
		noteOpen = false;
	}
	auto_save();
	played_write();
	playMark = 0;
	ra_game_end();
	clip_stop();
	if (audio) SDL_CloseAudioDevice(audio);
	if (audioConv) SDL_FreeAudioStream(audioConv);
	mapcap_destroy(mc);
	mc = NULL;
	edges_update(true);
	if (gm->close) gm->close(); /* (saves what it keeps beside the save) */
	if (uiGameFirst) uiGameFirst = false, ui_layout(); /* (the screens as for every game again) */
	if (ownScreen) {
		/* (the other games' screen again: game_run puts swap itself back) */
		ownScreen = NULL;
		cfg->swap = uniCfg.swap, cfg->swapChosen = ownSwapChosenWas;
		ui_layout();
	}
	gm = gmDef = &gmNone, gmOwn = false;
	emu_rewind_deinit();
	emu_close(&emu); /* flushes the battery save */
	for (int i = 0; i < MAP_MAX_FRAMES; ++i) {
		free(mapRes.frames[i]);
		mapRes.frames[i] = NULL;
	}
	free(stillPx);
	stillPx = NULL;
	stillValid = false;
	for (int i = 0; i < nViews; ++i) {
		SDL_DestroyTexture(gameTex[i]);
		SDL_DestroyTexture(mapTex[i]);
		gameTex[i] = mapTex[i] = NULL;
	}
	slot_pics_free();
	menu_textures_free();
	ui_free_image(logoTex);
	ui_free_image(logoCanvasTex);
	ui_free_image(logoOverTex);
	ui_free_image(overlayTex[0]);
	ui_free_image(overlayTex[1]);
	overlayMode[0][0] = overlayMode[1][0] = 0;
	ui_free_image(bezelTex[0]);
	ui_free_image(bezelTex[1]);
	bezelKey[0][0] = bezelKey[1][0] = 0;
	return exitTo;
}
