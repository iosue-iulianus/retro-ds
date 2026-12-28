/* A microphone for the desktop Android build (#268), so src/mic.c's own Android
 * half runs here: its thread, its pieces, its closing. STUB_MIC=blow@1.5 (a
 * blow from so many seconds after it opens), quiet, or broken (it doesn't
 * open); without it, one that isn't allowed, and STUB_MIC_ASK=yes answers
 * Android's question. In real time, as a device's: a run without RETRODS_SYNC. */
#include "android.h"
#include <SDL_system.h>
#include <aaudio/AAudio.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

struct AAudioStream {
	int64_t at;
	uint32_t seed;
	float air, hiss;
};
static int opened;
static bool said_yes;

bool android_allowed(const char* permission) { (void) permission; return said_yes || (getenv("STUB_MIC") && !getenv("STUB_MIC_ASK")); }
bool android_audio_property(const char* name, char* out, size_t size) { (void) name; if (size) out[0] = 0; return false; }
SDL_bool SDL_AndroidRequestPermission(const char* permission) {
	const char* a = getenv("STUB_MIC_ASK");
	fprintf(stderr, "stub: asked for %s\n", permission);
	usleep(400000);
	said_yes = a && !strcmp(a, "yes");
	return said_yes ? SDL_TRUE : SDL_FALSE;
}

aaudio_result_t AAudio_createStreamBuilder(AAudioStreamBuilder** b) { *b = malloc(1); return AAUDIO_OK; }
void AAudioStreamBuilder_setDirection(AAudioStreamBuilder* b, int32_t v) { (void) b, (void) v; }
void AAudioStreamBuilder_setFormat(AAudioStreamBuilder* b, int32_t v) { (void) b, (void) v; }
void AAudioStreamBuilder_setChannelCount(AAudioStreamBuilder* b, int32_t v) { (void) b, (void) v; }
void AAudioStreamBuilder_setSampleRate(AAudioStreamBuilder* b, int32_t v) { (void) b, (void) v; }
void AAudioStreamBuilder_setPerformanceMode(AAudioStreamBuilder* b, int32_t v) { (void) b, (void) v; }
aaudio_result_t AAudioStreamBuilder_openStream(AAudioStreamBuilder* b, AAudioStream** s) {
	(void) b;
	const char* m = getenv("STUB_MIC");
	if (m && !strcmp(m, "broken")) return -1;
	*s = calloc(1, sizeof **s), (*s)->seed = 9;
	fprintf(stderr, "stub: the microphone opens (%d open)\n", ++opened);
	return AAUDIO_OK;
}
aaudio_result_t AAudioStreamBuilder_delete(AAudioStreamBuilder* b) { free(b); return AAUDIO_OK; }
int32_t AAudioStream_getSampleRate(AAudioStream* s) { (void) s; return 16000; }
int32_t AAudioStream_getChannelCount(AAudioStream* s) { (void) s; return 1; }
int32_t AAudioStream_getFormat(AAudioStream* s) { (void) s; return AAUDIO_FORMAT_PCM_I16; }
aaudio_result_t AAudioStream_requestStart(AAudioStream* s) { (void) s; return AAUDIO_OK; }
aaudio_result_t AAudioStream_requestStop(AAudioStream* s) { (void) s; return AAUDIO_OK; }
aaudio_result_t AAudioStream_read(AAudioStream* s, void* to, int32_t frames, int64_t wait_ns) {
	(void) wait_ns;
	const char* m = getenv("STUB_MIC");
	const char* at = m ? strchr(m, '@') : NULL;
	int n = frames < 320 ? frames : 320; /* (20 ms at a time: a device gives less than asked too) */
	int16_t* out = to;
	usleep((useconds_t) n * 1000000 / 16000);
	for (int i = 0; i < n; ++i, ++s->at) {
		s->seed = s->seed * 1664525u + 1013904223u;
		float w = (float) (int32_t) s->seed / 2147483648.f, v = w * 0.001f;
		s->air = s->air * 0.85f + w * 0.08f, s->hiss += (s->air - s->hiss) * 0.4f;
		if (at && s->at >= (int64_t) (atof(at + 1) * 16000)) v += s->hiss * 2;
		out[i] = (int16_t) (32767 * (v > 1 ? 1 : v < -1 ? -1 : v));
	}
	return n;
}
aaudio_result_t AAudioStream_close(AAudioStream* s) {
	fprintf(stderr, "stub: the microphone closes after %.1f s of sound (%d open)\n", (double) s->at / 16000, --opened);
	free(s);
	return AAUDIO_OK;
}
