/* Keeping the sound queue level (issue #75). Whatever sets the game loop's
 * pace (the display's refresh when matched to it; on the Duo, presenting
 * even when not: the owner's Final Fantasy VI ran at 59.8 frames a second
 * against the game's 60.1), the game's sound comes at that pace while the
 * device plays it at its own rate: 0.5% short emptied a 30 ms queue every
 * few seconds, a crackle each time. So the sound is stretched or squeezed a
 * little: a slow part that learns the pace the loop really keeps (up to
 * AUDIO_PACE_MAX, 1%: a steady rate, as matched pacing's audioSpeed is),
 * and a quick part in proportion to how far the queue is off its target, up
 * to AUDIO_STRETCH_MAX (0.5%: under 9 cents, as RetroArch's rate control).
 * Proportion alone left the queue near empty at the owner's 59.8: just at
 * its limit. */
#ifndef RETRODS_AUDIORATE_H
#define RETRODS_AUDIORATE_H

#include <stdint.h>

#define AUDIO_STRETCH_MAX 0.005
#define AUDIO_PACE_MAX 0.01
#define AUDIO_STRETCH_FRAMES 8192 /* the most sample frames one chunk can have */

typedef struct {
	double pace; /* the slow part, learnt: the loop's pace against the game's, less 1 */
} AudioRate;

/* the rate change for a queue of queued sample frames against target (once
 * a frame): above 1 when it's running low (more sound), below when high */
double audio_stretch_ratio(AudioRate* r, int queued, int target);

/* frames stereo 16-bit sample frames in buf (room for cap) become about
 * frames * ratio of them, resampled linearly with the first and last kept
 * (chunks join without a step); the fraction left over is carried to the
 * next chunk in *carry. Returns how many there are now. */
int audio_stretch(int16_t* buf, int frames, int cap, double ratio, double* carry);

#endif
