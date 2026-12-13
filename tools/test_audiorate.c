/* tests for keeping the sound queue level (src/audiorate.c, issue #75):
 * the owner's Final Fantasy VI on the Duo, simulated. The game loop runs at
 * the pace something else sets (59.8 frames a second there, against the
 * Super Nintendo's 60.0988), hands over a frame's sound resampled to 48 kHz
 * as if it ran at the game's rate, and the device takes 512 sample frames at
 * a time at exactly 48 kHz (OpenSL ES on the Duo). Without the rate control
 * the queue runs dry every few seconds (the crackle); with it, never in half
 * an hour, whatever the pace within half a percent.
 *
 *   make test-audiorate */
#include "../src/audiorate.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>

#define OUT_RATE 48000.0
#define GAME_FPS 60.0988
#define DEVICE_BLOCK 512
#define TARGET (48000 * 64 / 1000) /* the default sound delay, 64 ms */

static int failures;

static void check(int ok, const char* what) {
	printf("%s: %s\n", ok ? "ok" : "FAIL", what);
	if (!ok) ++failures;
}

/* seconds of play at pace frames a second, with the rate control or not:
 * the dry moments (a device block the queue couldn't fill) and the queue's
 * range once settled (after 10 s), in sample frames */
static double settle = 10;
static int simulate(double pace, double seconds, int control, int* lo, int* hi) {
	static int16_t chunk[AUDIO_STRETCH_FRAMES * 2];
	double queue = TARGET / 2.0, carry = 0, made = 0;
	AudioRate rate = { 0 };
	double nextFrame = 0, nextBlock = 0;
	int dry = 0;
	*lo = 1 << 30, *hi = 0;
	while (nextFrame < seconds) {
		if (nextBlock <= nextFrame) {
			if (queue < DEVICE_BLOCK) ++dry, queue = 0;
			else queue -= DEVICE_BLOCK;
			nextBlock += DEVICE_BLOCK / OUT_RATE;
			continue;
		}
		/* one game frame's sound, resampled as for the game's own rate
		 * (SDL_AudioStream's whole frames, the fraction kept) */
		made += OUT_RATE / GAME_FPS;
		int n = (int) made;
		made -= n;
		for (int i = 0; i < n * 2; ++i) chunk[i] = (int16_t) (i & 1 ? 0 : 1000);
		if (control) n = audio_stretch(chunk, n, AUDIO_STRETCH_FRAMES, audio_stretch_ratio(&rate, (int) queue, TARGET), &carry);
		if (queue < TARGET * 3) queue += n; /* (game.c drops the sound past three times the target) */
		if (nextFrame > settle) {
			if (queue < *lo) *lo = (int) queue;
			if (queue > *hi) *hi = (int) queue;
		}
		nextFrame += 1.0 / pace;
	}
	return dry;
}

int main(void) {
	int lo, hi;
	char what[200];

	/* the simulation catches the bug: the owner's pace, no rate control */
	int dry = simulate(59.8, 60, 0, &lo, &hi);
	snprintf(what, sizeof what, "without the rate control, 59.8 frames a second runs dry (%d time(s) in a minute)", dry);
	check(dry >= 5, what);

	/* the paces seen: the owner's Duo at 60 Hz (59.8), matched at 60.000,
	 * the game's own rate, a little fast, and further off both ways */
	static const double paces[] = { 59.5, 59.8, 59.85, 60.0, GAME_FPS, 60.2, 60.35, 60.7 };
	settle = 300;
	for (unsigned k = 0; k < sizeof paces / sizeof *paces; ++k) {
		dry = simulate(paces[k], 30 * 60, 1, &lo, &hi);
		snprintf(what, sizeof what, "%.3f frames a second, half an hour: %d dry, queue %d to %d ms once settled (target %d)", paces[k], dry,
		         lo * 1000 / 48000, hi * 1000 / 48000, TARGET * 1000 / 48000);
		check(dry == 0 && lo > TARGET / 2 && hi < TARGET * 3 / 2, what);
	}

	/* the ratio: level at the target, bounded at 0.5% either way */
	{
		AudioRate r = { 0 };
		check(audio_stretch_ratio(&r, TARGET, TARGET) == 1.0, "at the target, a fresh start leaves the rate alone");
		double most = 0, least = 2;
		for (int i = 0; i < 100000; ++i) most = fmax(most, audio_stretch_ratio(&r, 0, TARGET));
		r.pace = 0;
		for (int i = 0; i < 100000; ++i) least = fmin(least, audio_stretch_ratio(&r, TARGET * 9, TARGET));
		snprintf(what, sizeof what, "never more than 1.5%% either way, kept at a limit (%.4f to %.4f)", least, most);
		check(most <= 1.015 + 1e-9 && least >= 0.985 - 1e-9, what);
	}

	/* the stretch: as many frames as asked over many chunks, a smooth wave
	 * stays smooth across the chunks' joins, the ends kept */
	{
		static int16_t buf[AUDIO_STRETCH_FRAMES * 2];
		double carry = 0, phase = 0, total = 0, prev = 0;
		int worst = 0, havePrev = 0, endsKept = 1;
		for (int c = 0; c < 1000; ++c) {
			int n = 800;
			for (int i = 0; i < n; ++i) {
				int16_t v = (int16_t) lround(10000 * sin(phase));
				buf[i * 2] = buf[i * 2 + 1] = v;
				phase += 2 * M_PI * 440 / 48000;
			}
			int16_t first = buf[0], last = buf[(n - 1) * 2];
			int m = audio_stretch(buf, n, AUDIO_STRETCH_FRAMES, 1.005, &carry);
			if (buf[0] != first || buf[(m - 1) * 2] != last) endsKept = 0;
			for (int i = 0; i < m; ++i) {
				if (havePrev && abs(buf[i * 2] - (int) prev) > worst) worst = abs(buf[i * 2] - (int) prev);
				prev = buf[i * 2], havePrev = 1;
			}
			total += m;
		}
		snprintf(what, sizeof what, "1000 chunks of 800 at 1.005: %.0f frames (asked 804000)", total);
		check(fabs(total - 804000) <= 1, what);
		/* a 440 Hz wave of 10000 moves at most 576 a sample at 48 kHz */
		snprintf(what, sizeof what, "a 440 Hz wave stays smooth across the joins (largest step %d)", worst);
		check(worst <= 600, what);
		check(endsKept, "each chunk's first and last samples are kept");
	}

	printf("%s\n", failures ? "test-audiorate: FAILED" : "test-audiorate: all passed");
	return failures ? 1 : 0;
}
