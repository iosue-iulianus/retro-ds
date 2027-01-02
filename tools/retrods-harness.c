/* RetroDS M0 harness: two instances of a libretro core, driven by a script.
 *
 *   retrods-harness CORE ROM OUTDIR SCRIPT
 *
 * ROM may be a PlayStation disc (.cue, .chd, .pbp) with its core (SwanStation): then
 * only instance A runs, and RETRODS_BIOS_DIR names the BIOS folder.
 *
 * CORE is copied to OUTDIR/core-a.so and OUTDIR/core-b.so so the two
 * instances (A: the live game, B: the hidden copy) get separate globals.
 * Each has its own data directory (OUTDIR/a, OUTDIR/b) for SRAM.
 *
 * Script: one command per line, '#' comments. Prefix a command with "b " to
 * run it on instance B (default A).
 *   wait N                 run N frames, no keys
 *   hold KEYS N            hold KEYS for N frames (A B X Y L R START SELECT
 *                          UP DOWN LEFT RIGHT, joined with '+'; '-' none)
 *   tap KEYS [COUNT]       press 3 frames, release 9, COUNT times
 *   until ADDR:VAL[:MASK] ... [max=N] [keys=KEYS]
 *                          run frames (KEYS held, else none) until every
 *                          condition holds (hex; a MASK above FF reads 16
 *                          bits), at most N frames (600). If they don't in
 *                          time the script stops there and the harness
 *                          exits 3: a script that has drifted fails
 *                          instead of going on to take a wrong picture
 *   shot NAME              OUTDIR/NAME.png of the current picture
 *   save NAME / load NAME  OUTDIR/NAME.state (a path with '/' as it is;
 *                          loading also takes RetroArch state files)
 *   peek ADDR [LEN]        print LEN bytes (hex SNES address: 7E0998)
 *   hide LINES X Y         SNES (the bsnes patch): layer 3 left out of the
 *                          first LINES lines, the sprite at (X, Y) (hex) too
 *   vmu                    Dreamcast: the VMU's screen, 32 rows of 48 from the
 *                          top, a hex digit for every four pixels
 *   poke ADDR LEN VAL      write 1, 2 or 4 bytes (all hex but LEN; any other
 *                          LEN stops the script: it used to write one byte
 *                          and say nothing); an address
 *                          that isn't work RAM (FC31, where 7EFC31 was
 *                          meant) stops the script: nothing would be written
 *   (each game's own commands, ff6, sm..., alttp, smw, yi, sotn and disc,
 *   and ra: at the top of its part, tools/harness_<game>.c; the mapping
 *   kit's watch and trace: tools/harness_watch.c)
 *   sigs N KEYS            N frames (KEYS held), and after each a line for the
 *                          frame's work RAM, video memory and picture: two
 *                          cores that play the same print the same lines
 *   cheat CODE|off         give the core a cheat code as the app does
 *                          (emu_cheats_add: "06c64c=d0?80"); off: none
 *   sram OFFSET VAL        write a byte of the battery save's memory (hex), as
 *                          the game saving would (its file is written as the app
 *                          writes it: checked each 30 frames, and on closing)
 *   pokefile ADDR FILE [OFF LEN]  write FILE's bytes (LEN from OFF, else all)
 *                          from ADDR (Final Fantasy VI: a save slot's block
 *                          into $1600 for its party in the menu)
 *   dumpram NAME           OUTDIR/NAME.ram: the 128 KB of work RAM
 *   dumpvram NAME          OUTDIR/NAME.vram: the 64 KB of video RAM
 *   runahead KEYS [FRAMES] run-ahead (emu_frame_ahead, #135) at 1 and 2
 *                          frames against none, each from the same moment:
 *                          FRAMES (600) with KEYS and the pad's directions
 *                          by turns, and after every frame the real frame's
 *                          memory, video memory, picture and sound compared
 *                          (they must be the same: "DIFFERENT" if not), and
 *                          the states at the end; then KEYS pressed and
 *                          held, and the frames until the picture shown
 *                          differs from the one with nothing pressed. A
 *                          script with it opens the copies with their
 *                          sound on, and should run nothing before it but
 *                          `load` (see runahead_cmd)
 *   states N [KEYS]        #183: N frames (KEYS held), and after each the
 *                          state taken and loaded back both ways RetroDS
 *                          loads one: as a state file (Load state,
 *                          Continue) and as run-ahead and rewind do (the
 *                          same instance). Stops at the first refused
 *                          (SwanStation then resets the console)
 *   rewind N [KEYS]        #183: rewind as the app keeps it (emu_rewind_*):
 *                          N frames (KEYS held), each recorded, then N steps
 *                          back, each of which must load; then the game's
 *                          memory and video memory against before the first
 *   copy                   A's state into B (timed)
 *   mapcap NAME [opts]     copy A into B, press a button on B and run B
 *                          until the screen is up and settled; writes
 *                          NAME-a.png (A, untouched) and NAME-b.png (B).
 *                          opts (key=value): press=START hold=4
 *                          until=ADDR:VAL[:MASK] (up to 4, all must hold)
 *                          stable=8 maxdiff=64 max=600 blind=1 (frames
 *                          before `until` holds run without drawing)
 *                          verbose=1 (pixels changed, frame by frame)
 *   bench [FRAMES]         the M0 measurements (git show 25d462c:docs/M0-results.md)
 *   context N              savestate context for both (0 normal,
 *                          1 runahead same instance, 2 same binary)
 *   pattern N              bench's input: 0 none, 1 right/left/jump/stand
 *                          30 frames each (default), 2 right held, 3 as 1
 *                          but changing 15 frames off the serializes
 *   keysfirst 0|1          bench serializes A with emu_state_save_live
 *                          (the next frame's keys given first) or not (0,
 *                          the default, shows the problem it fixes)
 */
#include "harness.h"
#include "../src/libretro.h"

#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>

static const char* outDir;
Emu inst[2];

/* the games' parts (tools/harness_<game>.c) */
static const HarnessGame* const games[] = { &harnessFf6, &harnessAlttp, &harnessDkc, &harnessDkc2, &harnessDkc3, &harnessDrill, &harnessMmx, &harnessRa, &harnessRecv, &harnessSm, &harnessSmw, &harnessSotn, &harnessWatch, &harnessYi };
#define N_GAMES (sizeof games / sizeof games[0])

double now_ms(void) {
	struct timespec t;
	clock_gettime(CLOCK_MONOTONIC, &t);
	return t.tv_sec * 1e3 + t.tv_nsec / 1e6;
}

void out_path(char* buf, size_t n, const char* name, const char* ext) {
	if (strchr(name, '/')) snprintf(buf, n, "%s", name);
	else snprintf(buf, n, "%s/%s%s", outDir, name, ext);
}

uint32_t parse_keys(const char* s) {
	static const struct { const char* name; uint32_t bit; } names[] = {
		{ "A", K_A }, { "B", K_B }, { "X", K_X }, { "Y", K_Y }, { "L", K_L }, { "R", K_R },
		{ "START", K_START }, { "SELECT", K_SELECT },
		{ "UP", K_UP }, { "DOWN", K_DOWN }, { "LEFT", K_LEFT }, { "RIGHT", K_RIGHT },
	};
	uint32_t keys = 0;
	char tmp[128];
	snprintf(tmp, sizeof tmp, "%s", s);
	char* save = NULL;
	for (char* tok = strtok_r(tmp, "+", &save); tok; tok = strtok_r(NULL, "+", &save)) {
		if (!strcmp(tok, "-")) continue;
		bool found = false;
		for (size_t i = 0; i < sizeof names / sizeof *names; ++i) {
			if (!strcmp(tok, names[i].name)) keys |= names[i].bit, found = true;
		}
		if (!found) fprintf(stderr, "unknown key %s\n", tok);
	}
	return keys;
}

static void shot(Emu* e, const char* name) {
	char path[1200];
	out_path(path, sizeof path, name, ".png");
	if (!write_png(path, e->fb, e->w, e->h, e->w)) fprintf(stderr, "can't write %s\n", path);
	else printf("shot %s (%dx%d)\n", path, e->w, e->h);
}

/* One frame of A or B, with the games' hooks */
void frame(Emu* e, uint32_t keys) {
	for (size_t i = 0; i < N_GAMES; ++i) {
		if (games[i]->keys) keys = games[i]->keys(e, keys);
	}
	emu_frame(e, keys);
	for (size_t i = 0; i < N_GAMES; ++i) {
		if (games[i]->frame) games[i]->frame(e);
	}
}

/* ---- state copy ---- */

static uint8_t* stateBuf;
static size_t stateCap;

/* A's state into B; returns ms, or -1 */
static double copy_state(Emu* from, Emu* to, size_t* sizeOut) {
	double t0 = now_ms();
	size_t n = emu_state_size(from);
	if (n > stateCap) {
		free(stateBuf);
		stateBuf = malloc(n);
		stateCap = n;
	}
	if (!emu_state_save(from, stateBuf) || !emu_state_load(to, stateBuf)) return -1;
	if (sizeOut) *sizeOut = n;
	return now_ms() - t0;
}

/* ---- map capture ---- */

typedef struct { uint32_t addr, value, mask; } Cond;

static bool conds_hold(Emu* e, const Cond* c, int n) {
	for (int i = 0; i < n; ++i) {
		uint32_t v = c[i].mask > 0xFF ? emu_read16(e, c[i].addr) : emu_read8(e, c[i].addr);
		if ((v & c[i].mask) != c[i].value) return false;
	}
	return true;
}

static int count_diff(const uint32_t* a, const uint32_t* b, size_t n) {
	int d = 0;
	for (size_t i = 0; i < n; ++i) d += (a[i] & 0xFFFFFF) != (b[i] & 0xFFFFFF);
	return d;
}

static bool all_black(const Emu* e) {
	for (size_t i = 0; i < (size_t) e->w * e->h; ++i) {
		if (e->fb[i] & 0xFFFFFF) return false;
	}
	return true;
}

static void mapcap(char* args) {
	char name[256] = "map";
	uint32_t press = K_START;
	int hold = 4, stable = 8, maxdiff = 64, maxFrames = 600;
	bool blind = true, verbose = false;
	Cond conds[4];
	int nConds = 0;
	char* save = NULL;
	for (char* tok = strtok_r(args, " \t", &save); tok; tok = strtok_r(NULL, " \t", &save)) {
		char* eq = strchr(tok, '=');
		if (!eq) {
			snprintf(name, sizeof name, "%s", tok);
			continue;
		}
		*eq = 0;
		const char* v = eq + 1;
		if (!strcmp(tok, "press")) press = parse_keys(v);
		else if (!strcmp(tok, "hold")) hold = atoi(v);
		else if (!strcmp(tok, "stable")) stable = atoi(v);
		else if (!strcmp(tok, "maxdiff")) maxdiff = atoi(v);
		else if (!strcmp(tok, "max")) maxFrames = atoi(v);
		else if (!strcmp(tok, "blind")) blind = atoi(v) != 0;
		else if (!strcmp(tok, "verbose")) verbose = atoi(v) != 0;
		else if (!strcmp(tok, "until") && nConds < 4) {
			unsigned a = 0, val = 0, mask = 0xFF;
			if (sscanf(v, "%x:%x:%x", &a, &val, &mask) >= 2) conds[nConds++] = (Cond) { a, val, mask };
		}
	}
	Emu* a = &inst[0];
	Emu* b = &inst[1];
	double t0 = now_ms();
	size_t stateSize = 0;
	double copyMs = copy_state(a, b, &stateSize);
	if (copyMs < 0) {
		printf("mapcap %s: state copy failed\n", name);
		return;
	}
	int f = 0;
	for (; f < hold; ++f) blind ? emu_frame_blind(b, press) : emu_frame(b, press);

	/* until the conditions hold: without drawing if blind */
	int condFrame = -1;
	while (f < maxFrames && nConds && !conds_hold(b, conds, nConds)) {
		blind ? emu_frame_blind(b, 0) : emu_frame(b, 0);
		++f;
	}
	if (nConds && f < maxFrames) condFrame = f;

	/* then until the picture holds still (not black) for `stable` frames */
	size_t cap = 0;
	uint32_t* prev = NULL;
	int quiet = 0, settleFrame = -1;
	while (f < maxFrames) {
		emu_frame(b, 0);
		++f;
		size_t n = (size_t) b->w * b->h;
		int diff = prev && n == cap ? count_diff(prev, b->fb, n) : -1;
		if (verbose) printf("  frame %d: %d pixels changed%s\n", f, diff, all_black(b) ? " (black)" : "");
		if (nConds && !conds_hold(b, conds, nConds)) quiet = 0;
		else if (diff >= 0 && !all_black(b) && diff <= maxdiff) ++quiet;
		else quiet = 0;
		if (n != cap) {
			free(prev);
			prev = malloc(n * sizeof *prev);
			cap = n;
		}
		memcpy(prev, b->fb, n * sizeof *prev);
		if (quiet >= stable) {
			settleFrame = f;
			break;
		}
	}
	free(prev);
	double ms = now_ms() - t0;
	if (settleFrame < 0) printf("mapcap %s: FAILED, not settled within %d frames (conditions %s)\n", name, maxFrames, condFrame >= 0 ? "held" : nConds ? "never held" : "none");
	else printf("mapcap %s: ok: state %zu bytes copied in %.2f ms; conditions at frame %d; settled at frame %d (%d stable); %.1f ms in all\n", name, stateSize, copyMs, condFrame, settleFrame, stable, ms);
	char nm[300];
	snprintf(nm, sizeof nm, "%s-a", name);
	shot(a, nm);
	snprintf(nm, sizeof nm, "%s-b", name);
	shot(b, nm);
}

/* ---- bench ---- */

static void* run_frames(void* p) {
	Emu* e = p;
	emu_frame(e, 0);
	return NULL;
}

/* a fixed input pattern for the comparisons: run right, run left, jump,
 * stand, 30 frames each, so the game state actually moves */
static bool keysFirst; /* script: keysfirst 1 */
static int patternMode = 1; /* script: pattern 0 (no keys), 1 (the pattern), 2 (RIGHT held), 3 (the pattern 15 frames later) */

static uint32_t pattern(int i) {
	static const uint32_t keys[4] = { K_RIGHT, K_LEFT, K_A, 0 };
	if (patternMode == 0) return 0;
	if (patternMode == 2) return K_RIGHT;
	if (patternMode == 3) return keys[((i + 15) / 30) % 4]; /* changes away from the serializes */
	return keys[(i / 30) % 4];
}

static bool same_machine(Emu* x, Emu* y, int* wramDiff, int* fbDiff) {
	size_t nx, ny;
	uint8_t* wx = emu_memory(x, EMU_MEM_WRAM, &nx);
	uint8_t* wy = emu_memory(y, EMU_MEM_WRAM, &ny);
	*wramDiff = 0;
	for (size_t i = 0; wx && wy && i < nx && i < ny; ++i) {
		if (wx[i] == wy[i]) continue;
		if (*wramDiff < 24) printf("%s%06zX:%02X/%02X", *wramDiff ? " " : "    differing (A/B): ", 0x7E0000 + i, wx[i], wy[i]);
		++*wramDiff;
	}
	if (*wramDiff) printf("\n");
	*fbDiff = x->w == y->w && x->h == y->h ? count_diff(x->fb, y->fb, (size_t) x->w * x->h) : -1;
	return *wramDiff == 0 && *fbDiff == 0;
}

static void bench(int frames) {
	Emu* a = &inst[0];
	Emu* b = &inst[1];
	printf("bench: ROM %s, %d frames per run, state context %d\n", a->gameCode, frames, a->stateContext);

	/* keep a starting point so every test starts from the same moment */
	size_t n = emu_state_size(a);
	uint8_t* start = malloc(n);
	uint8_t* tmp = malloc(n);
	uint8_t* tmp2 = malloc(n);
	emu_state_save(a, start);
	emu_state_load(b, start);

	double t0 = now_ms();
	for (int i = 0; i < frames; ++i) emu_frame(a, 0);
	double vis = (now_ms() - t0) / frames;
	emu_state_load(a, start);
	t0 = now_ms();
	for (int i = 0; i < frames; ++i) emu_frame_blind(a, 0);
	double blind = (now_ms() - t0) / frames;
	printf("  one instance: %.3f ms/frame drawn (%.0f fps), %.3f ms/frame blind (%.0f fps)\n", vis, 1000 / vis, blind, 1000 / blind);

	emu_state_load(a, start);
	t0 = now_ms();
	for (int i = 0; i < frames; ++i) {
		pthread_t t;
		pthread_create(&t, NULL, run_frames, b);
		emu_frame(a, 0);
		pthread_join(t, NULL);
	}
	double par = (now_ms() - t0) / frames;
	printf("  A and B at once on two threads: %.3f ms per frame pair (%.0f fps)\n", par, 1000 / par);

	int reps = 200;
	emu_state_load(a, start);
	t0 = now_ms();
	size_t sz = 0;
	for (int i = 0; i < reps; ++i) sz = emu_state_size(a);
	double sizeMs = (now_ms() - t0) / reps;
	t0 = now_ms();
	for (int i = 0; i < reps; ++i) emu_state_save(a, tmp);
	double saveMs = (now_ms() - t0) / reps;
	t0 = now_ms();
	for (int i = 0; i < reps; ++i) emu_state_load(a, tmp);
	double loadMs = (now_ms() - t0) / reps;
	t0 = now_ms();
	for (int i = 0; i < reps; ++i) emu_state_load(b, tmp);
	double loadBMs = (now_ms() - t0) / reps;
	printf("  state: %zu bytes; serialize_size %.3f ms, serialize %.3f ms, unserialize %.3f ms (same instance), %.3f ms (into B)\n", sz, sizeMs, saveMs, loadMs, loadBMs);

	/* does serializing run the core? two saves in a row with no frame between */
	emu_state_load(a, start);
	emu_frame(a, 0);
	emu_state_save(a, tmp);
	emu_state_save(a, tmp2);
	size_t diffBytes = 0;
	for (size_t i = 0; i < n; ++i) diffBytes += tmp[i] != tmp2[i];
	printf("  two serializes in a row differ in %zu bytes (%s)\n", diffBytes, diffBytes ? "the core ran between them: serialize advances it" : "serialize doesn't run the core");

	/* does serializing the live game every second change where it goes?
	 * A: serialize every 60 frames; B: never; same start, same (no) input */
	emu_state_load(a, start);
	emu_state_load(b, start);
	for (int i = 0; i < 600; ++i) {
		if (i % 60 == 0) {
			if (keysFirst) emu_state_save_live(a, pattern(i), tmp);
			else emu_state_save(a, tmp);
		}
		emu_frame(a, pattern(i));
		emu_frame(b, pattern(i));
	}
	int wd, fd;
	bool same = same_machine(a, b, &wd, &fd);
	printf("  600 frames with input, A serialized every 60, B never: %s (WRAM bytes differing %d, pixels differing %d)\n", same ? "identical" : "DIFFERENT", wd, fd);

	/* is a state copied from A into B faithful? both run 120 frames after */
	emu_state_load(a, start);
	for (int i = 0; i < 30; ++i) emu_frame(a, pattern(i));
	copy_state(a, b, NULL);
	for (int i = 0; i < 240; ++i) {
		emu_frame(a, pattern(i));
		emu_frame(b, pattern(i));
	}
	same = same_machine(a, b, &wd, &fd);
	printf("  copied A into B, 240 frames with input on both: %s (WRAM bytes differing %d, pixels differing %d)\n", same ? "identical" : "DIFFERENT", wd, fd);

	emu_state_load(a, start);
	emu_state_load(b, start);
	free(start);
	free(tmp);
	free(tmp2);
}

/* ---- run-ahead (#135): the real frame must be the same with it on */

static uint64_t fnv(uint64_t h, const void* data, size_t n) {
	const uint8_t* p = data;
	for (size_t i = 0; i < n; ++i) h = (h ^ p[i]) * 1099511628211ull;
	return h;
}
#define FNV0 1469598103934665603ull

typedef struct {
	uint64_t mem, vram, pic;
} AheadSig;

/* a run's sound, every sample in order */
typedef struct {
	int16_t* s;
	size_t n, cap; /* stereo frames */
} AheadSound;

/* the frame just run, as everything but the game's screen reads it; its
 * sound added to snd (NULL: thrown away) */
static void ahead_sig(Emu* e, AheadSig* g, AheadSound* snd) {
	size_t n = 0;
	const uint8_t* m = emu_memory(e, EMU_MEM_WRAM, &n);
	g->mem = m ? fnv(FNV0, m, n) : 0;
	m = emu_memory(e, EMU_MEM_VRAM, &n);
	g->vram = m ? fnv(FNV0, m, n) : 0;
	g->pic = fnv(fnv(FNV0, &e->w, sizeof e->w), e->fb, (size_t) e->w * e->h * 4);
	static int16_t smp[4096 * 2];
	size_t got;
	while ((got = emu_audio_read(e, smp, 4096)) > 0) {
		if (!snd) continue;
		if (snd->n + got > snd->cap) snd->cap = (snd->n + got) * 2, snd->s = realloc(snd->s, snd->cap * 4);
		memcpy(snd->s + snd->n * 2, smp, got * 4);
		snd->n += got;
	}
}

/* the picture the game's screen shows */
static uint64_t ahead_shown(const Emu* e) {
	if (e->ahead > 0) return fnv(fnv(FNV0, &e->aheadW, sizeof e->aheadW), e->aheadFb, (size_t) e->aheadW * e->aheadH * 4);
	return fnv(fnv(FNV0, &e->w, sizeof e->w), e->fb, (size_t) e->w * e->h * 4);
}

/* Two runs' sound, sample for sample; *diff: how many differ */
static bool ahead_same_sound(const AheadSound* a, const AheadSound* b, size_t* diff) {
	*diff = a->n > b->n ? a->n - b->n : b->n - a->n;
	for (size_t i = 0; i < a->n && i < b->n; ++i) *diff += a->s[i * 2] != b->s[i * 2] || a->s[i * 2 + 1] != b->s[i * 2 + 1];
	return !*diff;
}

/* KEYS and the directions by turns, changing every 7 frames: presses that
 * land on every phase of a run-ahead step */
static uint32_t ahead_keys(uint32_t keys, int i) {
	const uint32_t turn[6] = { keys, K_RIGHT, keys | K_LEFT, 0, K_DOWN, keys | K_UP };
	return turn[(i / 7) % 6];
}

/* Against what the real frames are compared. A core with a second copy
 * (bsnes): B, run frame for frame beside A with no run-ahead. bsnes's
 * resampler and the buffer it hands its sound over in are outside its
 * states and live on from run to run, so one copy's sound can't be held
 * against its own of an earlier run; A's and B's can, as long as both have
 * made the same sound until now (none, with nothing run before this; then
 * each run here that comes out the same leaves them so). A core with one
 * copy (SwanStation, which keeps nothing of the kind): A's own run without
 * run-ahead, first. */
static void runahead_cmd(Emu* a, uint32_t keys, const char* keyName, int frames) {
	enum { LAG = 90, MOST = 2 }; /* (the app's most: game.c's RUN_AHEAD_MOST) */
	Emu* b = inst[1].core ? &inst[1] : NULL;
	if (frames <= 0) frames = 600;
	size_t n = emu_state_size(a);
	uint8_t* start = malloc(n);
	uint8_t* endRef = calloc(1, n);
	uint8_t* end = calloc(1, n);
	AheadSig* ref = calloc((size_t) frames, sizeof *ref);
	AheadSound sndRef = { 0 }, snd = { 0 };
	if (!start || !endRef || !end || !ref || !emu_state_save(a, start)) {
		printf("runahead: FAILED (no state)\n");
		return;
	}
	if (b && b->frames != a->frames) printf("runahead: A has run %lu frames and B %lu: their sound may not compare\n", a->frames, b->frames);
	bool same[MOST + 1] = { false };
	char why[MOST + 1][240] = { "" };
	double ms[MOST + 1] = { 0 };
	size_t samples[MOST + 1] = { 0 };
	for (int ahead = b ? 1 : 0; ahead <= MOST; ++ahead) {
		AheadSig g, gb;
		emu_state_load(a, start);
		ahead_sig(a, &g, NULL); /* (the sound still waiting isn't this run's) */
		if (b) emu_state_load(b, start), ahead_sig(b, &gb, NULL);
		snd.n = 0;
		if (b || !ahead) sndRef.n = 0;
		int dMem = 0, dVram = 0, dPic = 0, none = 0, first = -1;
		double plain = 0;
		for (int i = 0; i < frames; ++i) {
			double t0 = now_ms();
			emu_frame_ahead(a, ahead_keys(keys, i), ahead);
			ms[ahead] += (now_ms() - t0) / frames;
			if (ahead && !a->ahead) ++none;
			ahead_sig(a, &g, ahead ? &snd : &sndRef);
			if (b) {
				t0 = now_ms();
				emu_frame(b, ahead_keys(keys, i));
				plain += (now_ms() - t0) / frames;
				ahead_sig(b, &ref[i], &sndRef);
			} else if (!ahead) {
				ref[i] = g;
				continue;
			}
			bool bad = g.mem != ref[i].mem || g.vram != ref[i].vram || g.pic != ref[i].pic;
			dMem += g.mem != ref[i].mem, dVram += g.vram != ref[i].vram, dPic += g.pic != ref[i].pic;
			if (bad && first < 0) first = i;
		}
		if (b) ms[0] = plain;
		if (b) emu_state_save(b, endRef);
		emu_state_save(a, ahead ? end : endRef);
		if (!ahead) continue;
		size_t dState = 0, dSound = 0;
		for (size_t k = 0; k < n; ++k) dState += end[k] != endRef[k];
		bool sameSound = ahead_same_sound(&sndRef, &snd, &dSound);
		samples[ahead] = snd.n;
		same[ahead] = !dMem && !dVram && !dPic && sameSound && !dState && !none;
		if (!same[ahead]) snprintf(why[ahead], sizeof why[ahead], " (frames differing: memory %d, video memory %d, picture %d, the first %d; sound: %zu samples of %zu; the state at the end: %zu bytes; no picture run ahead in %d frames)",
		                           dMem, dVram, dPic, first, dSound, snd.n, dState, none);
	}

	/* KEYS pressed and held from the first frame: how many frames run
	 * before the game's screen shows a picture it wouldn't have. (After
	 * the comparisons: only A runs here.) */
	int lag[MOST + 1] = { 0 };
	for (int ahead = 0; ahead <= MOST; ++ahead) {
		uint64_t still[LAG];
		emu_state_load(a, start);
		for (int i = 0; i < LAG; ++i) emu_frame_ahead(a, 0, ahead), still[i] = ahead_shown(a);
		emu_state_load(a, start);
		for (int i = 0; i < LAG && !lag[ahead]; ++i) {
			emu_frame_ahead(a, keys, ahead);
			if (ahead_shown(a) != still[i]) lag[ahead] = i + 1;
		}
	}
	printf("runahead 0: %d frames, %.3f ms a frame; %s shows in frame %d after the press\n", frames, ms[0], keyName, lag[0]);
	for (int ahead = 1; ahead <= MOST; ++ahead) {
		printf("runahead %d: the real frame %s in %d frames (memory, video memory, picture, %zu samples of sound, the state at the end)%s; %.3f ms a frame; %s shows in frame %d after the press (%d without)\n",
		       ahead, same[ahead] ? "the same" : "DIFFERENT", frames, samples[ahead], why[ahead], ms[ahead], keyName, lag[ahead], lag[0]);
	}
	AheadSig g;
	emu_state_load(a, start);
	ahead_sig(a, &g, NULL);
	free(start), free(endRef), free(end), free(ref), free(sndRef.s), free(snd.s);
}

/* states N [KEYS] (#183): a core that refuses a state it has just saved
 * (SwanStation did, two seconds into Symphony of the Night: its check of the
 * GPU's timing event) can't take back a frame run ahead or rewound, and
 * resets the console when it's asked to; the player's state saved then
 * never loads. After each frame the state is taken and loaded back as a
 * state file is (the normal context) and as run-ahead and rewind load
 * theirs (the same instance). */
static void states_cmd(Emu* e, int frames, uint32_t keys) {
	static const struct { int context; const char* how; } ways[] = {
		{ RETRO_SAVESTATE_CONTEXT_NORMAL, "as a state file" },
		{ RETRO_SAVESTATE_CONTEXT_RUNAHEAD_SAME_INSTANCE, "as run-ahead and rewind" },
	};
	uint8_t* buf = malloc(emu_state_size(e));
	if (!buf) return;
	const int was = e->stateContext;
	bool failed = false;
	for (int i = 0; i < frames && !failed; ++i) {
		frame(e, keys);
		if (!emu_state_save(e, buf)) {
			printf("states: frame %d: FAILED (no state)\n", i + 1);
			failed = true;
		}
		for (size_t w = 0; w < 2 && !failed; ++w) {
			e->stateContext = ways[w].context;
			if (!emu_state_load(e, buf)) {
				printf("states: frame %d of %d (%lu since power-on): the state didn't load back %s: FAILED\n", i + 1, frames, e->frames, ways[w].how);
				failed = true;
			}
		}
	}
	e->stateContext = was;
	if (!failed) printf("states: %d frames, every state loaded back as a state file and as run-ahead and rewind\n", frames);
	free(buf);
}

/* rewind N [KEYS] (#183): N frames recorded as the app's rewind records
 * them, then N steps back */
static void rewind_cmd(Emu* e, int frames, uint32_t keys) {
	if (frames <= 0) frames = 60;
	emu_rewind_init(e, (size_t) frames + 1);
	AheadSig before, after;
	ahead_sig(e, &before, NULL);
	emu_rewind_append(e);
	for (int i = 0; i < frames; ++i) frame(e, keys), emu_rewind_append(e);
	int back = 0;
	while (back < frames && emu_rewind_step(e)) ++back;
	ahead_sig(e, &after, NULL);
	emu_rewind_deinit();
	if (back < frames) printf("rewind: step %d of %d back didn't load: FAILED\n", back + 1, frames);
	else printf("rewind: %d frames back, every step loaded; the game's memory %s and its video memory %s as before them\n", frames,
	            before.mem == after.mem ? "the same" : "DIFFERENT", before.vram == after.vram ? "the same" : "DIFFERENT");
}

/* ---- script ---- */

int main(int argc, char** argv) {
	if (argc != 5) {
		fprintf(stderr, "usage: retrods-harness CORE ROM OUTDIR SCRIPT\n");
		return 2;
	}
	const char* core = argv[1];
	const char* rom = argv[2];
	outDir = argv[3];
	mkdir(outDir, 0755);

	/* the core copied to OUTDIR/core-a.so and core-b.so: one copy per instance.
	 * RETRODS_SAVE: a battery save for instance A, copied to OUTDIR/game.srm
	 * first (the game writes to its save: the original is never touched) */
	const System* sys = system_for_path(rom);
	if (!sys) {
		fprintf(stderr, "%s isn't a game RetroDS plays\n", rom);
		return 2;
	}
	if (!emu_set_core_copies(sys->id, core, outDir)) return 1;
	/* RETRODS_BIOS_DIR: the folder with the player's BIOS files
	 * (PlayStation: scph5501.bin) */
	if (getenv("RETRODS_BIOS_DIR")) emu_set_bios_dir(getenv("RETRODS_BIOS_DIR"));
	char save[1200] = "";
	if (getenv("RETRODS_SAVE") && getenv("RETRODS_SAVE")[0]) {
		snprintf(save, sizeof save, "%s/game.srm", outDir);
		size_t n = 0;
		FILE* in = fopen(getenv("RETRODS_SAVE"), "rb");
		FILE* out = in ? fopen(save, "wb") : NULL;
		char buf[1 << 16];
		while (in && out && (n = fread(buf, 1, sizeof buf, in)) > 0) fwrite(buf, 1, n, out);
		if (in) fclose(in);
		if (out) fclose(out);
		if (!in || !out) {
			fprintf(stderr, "can't copy the save %s to %s\n", getenv("RETRODS_SAVE"), save);
			return 1;
		}
	}
	/* (a script with `runahead` compares the sound too: opened with it on) */
	bool sound = false;
	{
		FILE* sf = fopen(argv[4], "r");
		char l[1024];
		while (sf && fgets(l, sizeof l, sf)) sound = sound || !strncmp(l + strspn(l, " \t"), "runahead", 8);
		if (sf) fclose(sf);
	}
	/* (one core copy for a system that has one: instance B stays closed) */
	for (int i = 0; i < 2 && i < sys->coreCopies; ++i) {
		if (!emu_open(&inst[i], rom, i == 0 && save[0] ? save : NULL, sound)) return 1;
	}
	size_t wn = 0, sn = 0;
	emu_memory(&inst[0], EMU_MEM_WRAM, &wn);
	emu_memory(&inst[0], EMU_MEM_SRAM, &sn);
	printf("ROM %s (as played %08X), %dx%d at %.3f fps, work RAM %zu bytes, save RAM %zu bytes, state %zu bytes\n",
	       inst[0].gameCode, inst[0].romCrc, inst[0].w, inst[0].h, inst[0].fps, wn, sn, emu_state_size(&inst[0]));

	FILE* f = fopen(argv[4], "r");
	if (!f) {
		fprintf(stderr, "can't read %s\n", argv[4]);
		return 1;
	}
	char line[1024];
	while (fgets(line, sizeof line, f)) {
		char* hash = strchr(line, '#');
		if (hash) *hash = 0;
		char* p = line + strspn(line, " \t");
		p[strcspn(p, "\r\n")] = 0;
		if (!*p) continue;
		Emu* e = &inst[0];
		if (!strncmp(p, "b ", 2)) e = &inst[1], p += 2;
		else if (!strncmp(p, "a ", 2)) p += 2;

		char cmd[32] = "", s1[512] = "", s2[64] = "", s3[64] = "", s4[64] = "", s5[64] = "";
		sscanf(p, "%31s %511s %63s %63s %63s %63s", cmd, s1, s2, s3, s4, s5);
		/* a game's own command, else one of these */
		HarnessLine l = { p, cmd, s1, s2, s3, s4, s5 };
		int rc = HARNESS_NOT_MINE;
		for (size_t i = 0; i < N_GAMES && rc == HARNESS_NOT_MINE; ++i) rc = games[i]->script(e, rom, &l);
		if (rc > 0) return rc;
		if (rc == 0) {
			/* (done) */
		} else if (!strcmp(cmd, "wait")) {
			for (int i = atoi(s1); i > 0; --i) frame(e, 0);
		} else if (!strcmp(cmd, "hold")) {
			uint32_t k = parse_keys(s1);
			for (int i = atoi(s2); i > 0; --i) frame(e, k);
		} else if (!strcmp(cmd, "tap")) {
			uint32_t k = parse_keys(s1);
			int count = *s2 ? atoi(s2) : 1;
			for (int c = 0; c < count; ++c) {
				for (int i = 0; i < 3; ++i) frame(e, k);
				for (int i = 0; i < 9; ++i) frame(e, 0);
			}
		} else if (!strcmp(cmd, "until")) {
			/* wait for the game, not for a count of frames */
			Cond conds[8];
			int nConds = 0, maxFrames = 600, n = 0;
			uint32_t keys = 0;
			char args[1024];
			snprintf(args, sizeof args, "%s", p + strlen("until"));
			for (char* tok = strtok(args, " \t"); tok; tok = strtok(NULL, " \t")) {
				unsigned a = 0, val = 0, mask = 0xFF;
				if (!strncmp(tok, "max=", 4)) maxFrames = atoi(tok + 4);
				else if (!strncmp(tok, "keys=", 5)) keys = parse_keys(tok + 5);
				else if (nConds < 8 && sscanf(tok, "%x:%x:%x", &a, &val, &mask) >= 2) conds[nConds++] = (Cond) { a, val, mask };
				else fprintf(stderr, "until: can't read %s\n", tok);
			}
			while (n < maxFrames && !conds_hold(e, conds, nConds)) frame(e, keys), ++n;
			if (nConds && conds_hold(e, conds, nConds)) {
				printf("until%s: after %d frames\n", p + strlen("until"), n);
			} else {
				printf("until%s: TIMED OUT after %d frames:", p + strlen("until"), n);
				for (int i = 0; i < nConds; ++i)
					printf(" %06X is %X", (unsigned) conds[i].addr, (unsigned) (conds[i].mask > 0xFF ? emu_read16(e, conds[i].addr) : emu_read8(e, conds[i].addr)));
				printf("\nthe script stops here (line: %s)\n", p);
				fflush(stdout);
				fclose(f);
				emu_close(&inst[1]);
				emu_close(&inst[0]);
				return 3;
			}
		} else if (!strcmp(cmd, "srampeek")) {
			/* srampeek OFFSET LEN: the battery RAM's bytes (hex offset) */
			size_t sn = 0;
			uint8_t* sr = emu_memory(e, EMU_MEM_SRAM, &sn);
			unsigned long off = strtoul(s1, NULL, 16), len = *s2 ? strtoul(s2, NULL, 0) : 16;
			printf("srampeek %06lX:", off);
			for (unsigned long i = 0; sr && i < len && off + i < sn; ++i) printf(" %02X", sr[off + i]);
			printf("\n");
		} else if (!strcmp(cmd, "hide")) {
			int x = *s2 ? (int) strtol(s2, NULL, 16) : -1, y = *s3 ? (int) strtol(s3, NULL, 16) : -1;
			printf("hide %d lines, sprite %d,%d: %s\n", atoi(s1), x, y, emu_hide(e, atoi(s1), x, y) ? "ok" : "the core can't");
		} else if (!strcmp(cmd, "shot")) {
			shot(e, s1);
		} else if (!strcmp(cmd, "save") || !strcmp(cmd, "load")) {
			char path[1200];
			out_path(path, sizeof path, s1, ".state");
			bool ok = cmd[0] == 's' ? emu_state_save_file(e, path) : emu_state_load_file(e, path);
			printf("%s %s: %s\n", cmd, path, ok ? "ok" : "FAILED");
			for (size_t i = 0; cmd[0] == 'l' && i < N_GAMES; ++i) {
				if (games[i]->loaded) games[i]->loaded(e);
			}
		} else if (!strcmp(cmd, "peek")) {
			unsigned addr = (unsigned) strtoul(s1, NULL, 16);
			int len = *s2 ? atoi(s2) : 1;
			printf("peek %06X:", addr);
			for (int i = 0; i < len; ++i) printf(" %02X", emu_read8(e, addr + i));
			printf("\n");
		} else if (!strcmp(cmd, "vmu")) {
			const uint8_t* v = emu_vmu_screen(e, NULL);
			printf("vmu:");
			for (int y = VMU_H - 1; v && y >= 0; --y) {
				printf(" ");
				for (int x = 0; x < VMU_W; x += 4) printf("%X", !v[y * VMU_W + x] << 3 | !v[y * VMU_W + x + 1] << 2 | !v[y * VMU_W + x + 2] << 1 | !v[y * VMU_W + x + 3]);
			}
			printf("%s\n", v ? "" : " none");
		} else if (!strcmp(cmd, "poke")) {
			unsigned addr = (unsigned) strtoul(s1, NULL, 16);
			unsigned v = (unsigned) strtoul(s3, NULL, 16);
			int size = atoi(s2);
			if (size != 1 && size != 2 && size != 4) {
				printf("poke %X: FAILED: %s bytes? 1, 2 or 4: the script stops here\n", addr, s2);
				fclose(f);
				emu_close(&inst[1]);
				emu_close(&inst[0]);
				return 1;
			}
			/* (is there memory to write? what isn't reads as 0 and stays 0) */
			for (int i = 0; i < size; ++i) {
				uint8_t was = emu_read8(e, addr + i), other = was ^ 0xFF;
				emu_write8(e, addr + i, other);
				bool there = emu_read8(e, addr + i) == other;
				emu_write8(e, addr + i, was);
				if (there) continue;
				printf("poke %X: FAILED: that isn't work RAM%s: the script stops here\n", addr + i, addr < 0x10000 ? " (7Exxxx is, on the Super Nintendo)" : "");
				fclose(f);
				emu_close(&inst[1]);
				emu_close(&inst[0]);
				return 1;
			}
			if (size == 2) emu_write16(e, addr, (uint16_t) v);
			else
				for (int i = 0; i < size; ++i) emu_write8(e, addr + (unsigned) i, (uint8_t) (v >> (8 * i)));
		} else if (!strcmp(cmd, "pokefile")) {
			unsigned addr = (unsigned) strtoul(s1, NULL, 16);
			FILE* in = fopen(s2, "rb");
			long off = s3[0] ? strtol(s3, NULL, 0) : 0, len = -1, n = 0;
			char lenArg[32] = "";
			if (sscanf(line, "%*s %*s %*s %*s %31s", lenArg) == 1) len = strtol(lenArg, NULL, 0);
			int c;
			if (in && off) fseek(in, off, SEEK_SET);
			while (in && (len < 0 || n < len) && (c = fgetc(in)) != EOF) emu_write8(e, addr + (unsigned) n++, (uint8_t) c);
			if (in) fclose(in);
			printf("pokefile %s: %ld bytes at %06X\n", s2, n, addr);
		} else if (!strcmp(cmd, "cheat")) {
			if (!strcmp(s1, "off")) emu_cheats_clear(e);
			else {
				const char* c[] = { s1 };
				emu_cheats_add(e, "harness", c, 1);
			}
			printf("cheat %s\n", s1);
		} else if (!strcmp(cmd, "sram")) {
			size_t n = 0;
			uint8_t* m = emu_memory(e, EMU_MEM_SRAM, &n);
			unsigned off = (unsigned) strtoul(s1, NULL, 16);
			if (m && off < n) m[off] = (uint8_t) strtoul(s2, NULL, 16);
			else printf("sram %s: no such byte\n", s1);
		} else if (!strcmp(cmd, "dumpram") || !strcmp(cmd, "dumpvram")) {
			bool video = cmd[4] == 'v';
			char path[1200];
			out_path(path, sizeof path, s1, video ? ".vram" : ".ram");
			size_t n;
			uint8_t* w = emu_memory(e, video ? EMU_MEM_VRAM : EMU_MEM_WRAM, &n);
			FILE* o = w ? fopen(path, "wb") : NULL;
			if (o) {
				fwrite(w, 1, n, o);
				fclose(o);
			}
			printf("dumpram %s: %s\n", path, o ? "ok" : "FAILED");
		} else if (!strcmp(cmd, "frame")) {
			printf("frame %lu\n", e->frames);
		} else if (!strcmp(cmd, "copy")) {
			size_t n = 0;
			double ms = copy_state(&inst[0], &inst[1], &n);
			printf("copy: %zu bytes, %.3f ms%s\n", n, ms, ms < 0 ? " FAILED" : "");
		} else if (!strcmp(cmd, "mapcap")) {
			mapcap(p + strlen("mapcap"));
		} else if (!strcmp(cmd, "runahead")) {
			runahead_cmd(e, parse_keys(s1), s1, atoi(s2));
		} else if (!strcmp(cmd, "states")) {
			states_cmd(e, atoi(s1), parse_keys(s2));
		} else if (!strcmp(cmd, "rewind")) {
			rewind_cmd(e, atoi(s1), parse_keys(s2));
		} else if (!strcmp(cmd, "bench")) {
			bench(*s1 ? atoi(s1) : 600);
		} else if (!strcmp(cmd, "sigs")) {
			uint32_t k = parse_keys(s2);
			for (int i = atoi(s1); i > 0; --i) {
				AheadSig g;
				frame(e, k);
				ahead_sig(e, &g, NULL);
				printf("sig %lu: %016llx %016llx %016llx\n", e->frames, (unsigned long long) g.mem, (unsigned long long) g.vram, (unsigned long long) g.pic);
			}
		} else if (!strcmp(cmd, "keysfirst")) {
			keysFirst = atoi(s1) != 0;
		} else if (!strcmp(cmd, "pattern")) {
			patternMode = atoi(s1);
		} else if (!strcmp(cmd, "context")) {
			inst[0].stateContext = inst[1].stateContext = atoi(s1);
		} else {
			fprintf(stderr, "unknown command: %s\n", p);
		}
		fflush(stdout);
	}
	fclose(f);
	emu_close(&inst[1]);
	emu_close(&inst[0]);
	int code = 0;
	for (size_t i = 0; i < N_GAMES; ++i) {
		int c = games[i]->closed ? games[i]->closed() : 0;
		if (c) code = c;
	}
	return code;
}
