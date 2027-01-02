#define _GNU_SOURCE /* (sched_setaffinity: before any header) */
#include "android.h"
void android_second_set_interval(int i) { (void) i; }
bool android_present_at(int64_t ns) { (void) ns; return false; } /* (no EGL presentation times here: the swap interval refused, frames go as they are) */
int64_t android_refresh_time(void) { return 0; }
#include <sched.h>
#include <stdio.h>
void android_set_pinning(bool on) { (void) on; }
void android_pin_game_thread(void) { cpu_set_t s; CPU_ZERO(&s); CPU_SET(1, &s); fprintf(stderr, "stub pin game: %d\n", sched_setaffinity(0, sizeof s, &s)); }
void android_pin_worker_thread(const char* w) { (void) w; cpu_set_t s; CPU_ZERO(&s); CPU_SET(0, &s); fprintf(stderr, "stub pin worker: %d\n", sched_setaffinity(0, sizeof s, &s)); }
int android_raise_thread(void) { return 0; }
/* RetroDS's folder (issue #34): data-folder.cfg in $RETRODS_APP_FILES if set,
 * else none; the move itself isn't run here (android.c's android_data_setup) */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
bool android_data_record(char* out, size_t size) {
	const char* files = getenv("RETRODS_APP_FILES");
	if (!files || !*files) return false;
	snprintf(out, size, "%s/data-folder.cfg", files);
	return true;
}
void android_data_setup(void) {}
/* a hinge across one display (issue #48): STUB_HINGE=PIXELS when the
 * window's long side is STUB_HINGE_LONG (a Surface Duo spanned: 84, 2784) */
int android_hinge_gap(int w, int h) {
	const char* g = getenv("STUB_HINGE");
	const char* l = getenv("STUB_HINGE_LONG");
	int lw = w > h ? w : h;
	return g && (!l || atoi(l) == lw) ? atoi(g) : 0;
}

/* Settings > Rotation (issue #60): STUB_SECOND=none is one display; the mode is kept in memory */
static int stubRotation;
bool android_one_display(void) {
	const char* v = getenv("STUB_SECOND");
	return v && !strcmp(v, "none");
}
int android_rotation_get(void) { return stubRotation; }
void android_rotation_set(int mode) { stubRotation = mode; }

/* Java's touches (their own event type): none here, touches come as SDL's */
Uint32 android_touch_event(void) { return 0; }
void android_touch_pos(const SDL_Event* ev, float* x, float* y) { (void) ev, *x = 0, *y = 0; }
/* the screens' gap by the model's name (the Duo's): STUB_GAP_MM, else none */
int android_screen_gap_mm(void) { return getenv("STUB_GAP_MM") ? atoi(getenv("STUB_GAP_MM")) : 0; }

/* screenshots and clips: STUB_MEDIA as Pictures/RetroDS, else the state
 * folder's as on the desktop; media store and share sheet logged */
bool android_media_dir(bool video, char* out, size_t size) {
	(void) video;
	const char* d = getenv("STUB_MEDIA");
	if (!d || !*d) return false;
	snprintf(out, size, "%s", d);
	return true;
}
void android_media_scan(const char* path, const char* mime) { fprintf(stderr, "stub: media scan %s (%s)\n", path, mime); }
void android_share(const char* path, const char* mime) { fprintf(stderr, "stub: share %s (%s)\n", path, mime); }
/* the gallery's clip player (#170): Android's own, over the picture; here only said */
void android_clip_play(const char* path, bool second, int x, int y, int w, int h, const float crop[4]) {
	(void) crop;
	fprintf(stderr, "stub: clip play %s (%s display, %dx%d at %d,%d)\n", path, second ? "second" : "main", w, h, x, y);
}
void android_clip_stop(void) {}
/* menu haptics (#109): a vibrator unless STUB_VIBRATOR=0; the ticks asked for logged */
bool android_has_vibrator(void) { return !getenv("STUB_VIBRATOR") || atoi(getenv("STUB_VIBRATOR")); }
void android_menu_ticks(int n, int delayMs, int gapMs) { fprintf(stderr, "stub: menu ticks %d, in %d ms, %d ms apart\n", n, delayMs, gapMs); }

/* Android's text dialogs (SteamGridDB's key and search, a bug report's
 * note): each answers at once with STUB_TEXT, or is cancelled without it */
static int textAsked = -1;
bool android_text_dialog(int id, const char* title, const char* message, const char* hint, const char* text, bool secret) {
	(void) message, (void) hint, (void) text, (void) secret;
	fprintf(stderr, "stub: text dialog %d: %s\n", id, title);
	textAsked = id;
	return true;
}
bool android_note_dialog(int id, const char* title, const char* message, const char* hint) {
	return android_text_dialog(id, title, message, hint, "", false);
}
int android_take_text(int id, char* out, size_t size) {
	if (id != textAsked) return 0;
	textAsked = -1;
	const char* t = getenv("STUB_TEXT");
	if (!t) return -1;
	snprintf(out, size, "%s", t);
	return 1;
}

/* secret.h's Android storage (RetroDsActivity.secretLoad / secretSave, the
 * Keystore): kept in memory for the run, the log saying only which (#90) */
#define STUB_SECRETS 8
static struct { char id[120]; char text[1024]; } stubSecrets[STUB_SECRETS];
bool android_secret_load(const char* id, char* out, size_t n) {
	out[0] = 0;
	for (int i = 0; i < STUB_SECRETS; ++i)
		if (!strcmp(stubSecrets[i].id, id) && stubSecrets[i].text[0]) return snprintf(out, n, "%s", stubSecrets[i].text), true;
	return false;
}
bool android_secret_save(const char* id, const char* text) {
	int free_ = -1;
	for (int i = 0; i < STUB_SECRETS; ++i) {
		if (!strcmp(stubSecrets[i].id, id)) free_ = i;
		else if (free_ < 0 && !stubSecrets[i].id[0]) free_ = i;
	}
	if (free_ < 0) return false;
	snprintf(stubSecrets[free_].id, sizeof(stubSecrets[free_].id), "%s", text[0] ? id : "");
	snprintf(stubSecrets[free_].text, sizeof(stubSecrets[free_].text), "%s", text);
	fprintf(stderr, "stub: secret %s %s\n", id, text[0] ? "kept" : "forgotten");
	return true;
}
void android_game_edges(bool main, bool second) { (void) main, (void) second; }
