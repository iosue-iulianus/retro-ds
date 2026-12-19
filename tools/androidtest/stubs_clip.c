/* desktop stand-in for src/clip.c's Android half (video clips, issue #28):
 * its encoder is the NDK's media codecs, which the desktop doesn't have, so
 * build.sh leaves src/clip.c out and links this instead. Clips are
 * available, so the menus show their rows (Video clips, Clip frame rate,
 * Save Clip) as on a device; STUB_CLIPS=0 makes them unavailable, as on a
 * device without an H.264 encoder. Nothing is recorded: Save Clip says
 * there's no clip yet. */
#include "clip.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static int running, fps;
bool clip_available(void) {
	const char* v = getenv("STUB_CLIPS");
	return !v || strcmp(v, "0");
}
void clip_start(int seconds, int audioRate, int rate) {
	(void) audioRate;
	running = seconds > 0 && clip_available(), fps = rate;
	fprintf(stderr, "stub: clips %ds at %d fps%s\n", seconds, rate, running ? "" : " (off)");
}
void clip_stop(void) { running = 0; }
bool clip_running(void) { return running; }
void clip_advance(int64_t us) { (void) us; }
void clip_audio(const int16_t* stereo, int frames) { (void) stereo, (void) frames; }
int clip_frame_mode(void) { return 0; } /* (ui.c copies nothing for a clip) */
void clip_grab(int screen, int x, int y, int w, int h) { (void) screen, (void) x, (void) y, (void) w, (void) h; }
bool clip_screen_stale(int screen) { (void) screen; return false; }
bool clip_screen_place(int screen, float out[4]) { (void) screen, (void) out; return false; } /* (no frame is composed here: a clip's place in it isn't known) */
void clip_compose(int screens) { (void) screens; }
void clip_log(int frames, int forced) { (void) frames, (void) forced; }
bool clip_save(const char* path) { fprintf(stderr, "stub: clip save %s (nothing recorded here)\n", path); return false; }
int clip_poll(char* path, int size) { (void) path, (void) size; return 0; }
double clip_saved_seconds(void) { return 0; }
