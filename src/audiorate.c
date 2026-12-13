/* Keeping the sound queue level (audiorate.h, issue #75) */
#include "audiorate.h"

#include <math.h>
#include <string.h>

/* the slow part moves 1/AUDIO_PACE_STEPS of the quick part's change a call:
 * at 60 calls a second, a pace 1% off is learnt in a few seconds without a
 * dry queue (tools/test_audiorate.c), too slowly to swing with a slow frame */
#define AUDIO_PACE_STEPS 200.0

double audio_stretch_ratio(AudioRate* r, int queued, int target) {
	if (target <= 0) return 1.0;
	double off = (double) (target - queued) / target;
	if (off > 1) off = 1;
	if (off < -1) off = -1;
	r->pace += AUDIO_STRETCH_MAX * off / AUDIO_PACE_STEPS;
	if (r->pace > AUDIO_PACE_MAX) r->pace = AUDIO_PACE_MAX;
	if (r->pace < -AUDIO_PACE_MAX) r->pace = -AUDIO_PACE_MAX;
	return 1.0 + r->pace + AUDIO_STRETCH_MAX * off;
}

int audio_stretch(int16_t* buf, int frames, int cap, double ratio, double* carry) {
	if (frames < 2 || frames > AUDIO_STRETCH_FRAMES) return frames;
	double want = frames * ratio + *carry;
	int out = (int) want;
	if (out > cap) out = cap;
	if (out > AUDIO_STRETCH_FRAMES) out = AUDIO_STRETCH_FRAMES;
	if (out < 2) out = 2;
	*carry = want - out;
	if (*carry > 1 || *carry < -1) *carry = 0; /* (clamped by cap: not owed) */
	if (out == frames) return frames;
	static int16_t src[AUDIO_STRETCH_FRAMES * 2];
	memcpy(src, buf, (size_t) frames * 4);
	double step = (double) (frames - 1) / (out - 1);
	for (int j = 0; j < out; ++j) {
		double p = j * step;
		int i = (int) p;
		if (i > frames - 2) i = frames - 2;
		double f = p - i;
		for (int c = 0; c < 2; ++c) {
			double a = src[i * 2 + c], b = src[(i + 1) * 2 + c];
			buf[j * 2 + c] = (int16_t) lround(a + (b - a) * f);
		}
	}
	return out;
}
