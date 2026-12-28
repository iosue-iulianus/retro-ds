/* The microphone: see mic.h, and its rules, first. Nothing here may write a
 * file, send, or log: tools/mic_check.py reads this file and fails if it could. */
#define _GNU_SOURCE /* (RTLD_DEFAULT, in the desktop Android build) */
#include "mic.h"
#include "netgate.h"

#include <math.h>
#include <pthread.h>
#include <stdatomic.h>
#include <string.h>
#ifdef __ANDROID__
#include "android.h"
#include <SDL_system.h>
#include <aaudio/AAudio.h>
#include <dlfcn.h>
#include <time.h>
#endif

#define RATE 16000
#define PIECE (RATE / 20) /* 50 ms */
#define LOW 100           /* a blow is under HIGH, in Hz; from LOW up in BANDS of WIDE steps */
#define HIGH 1000
#define BANDS 5
#define WIDE 9
#define TOP 4000          /* nothing above is looked at */
#define BIN (RATE / PIECE)
#define IN_A_ROW 6
#define OPEN_AT_MOST 17 /* seconds: a little over what blow.c waits, whatever becomes of it */

/* all there ever is of the sound, and of what's worked out of it */
static struct {
	int16_t in[PIECE];
	float x[PIECE], d[PIECE];
	float power[TOP / BIN + 1];
	int n, row;
} heard;

static atomic_bool on, closing, blown, away;
static atomic_int answer;
static _Atomic float strength;
static float loud = -34; /* dB: a blow is over this (what a voice's source gives; the raw one is quieter) */

static void forget(void) {
	volatile unsigned char* p = (volatile unsigned char*) &heard;
	for (size_t i = 0; i < sizeof heard; ++i) p[i] = 0;
	atomic_thread_fence(memory_order_seq_cst);
}

/* One piece: is it like a blow? Loud, low, a hiss and not a tone, steadily: 6
 * pieces in a row. A hiss is even in each narrow band, however steeply a blow
 * falls off from low to high; a voice's bands have its tones in them. (The
 * numbers: tools/test_mic.c, and the workspace's findings.md) */
static bool piece(void) {
	float mean = 0, all = 0;
	for (int i = 0; i < PIECE; ++i) mean += heard.in[i];
	mean /= PIECE;
	for (int i = 0; i < PIECE; ++i) heard.x[i] = (heard.in[i] - mean) / 32768.f, all += heard.x[i] * heard.x[i];
	float level = 10 * log10f(all / PIECE + 1e-10f);
	/* a voice or a note repeats itself: how much, 75 to 400 times a second (from
	 * one sample to the next, or a rumble's slow swing looks like one) */
	for (int i = PIECE - 1; i > 0; --i) heard.d[i] = heard.x[i] - heard.x[i - 1];
	heard.d[0] = 0;
	float tone = 0;
	for (int lag = RATE / 400; lag < RATE / 75; ++lag) {
		float s = 0, a = 1e-9f, b = 1e-9f;
		for (int i = 0; i + lag < PIECE; ++i) s += heard.d[i] * heard.d[i + lag], a += heard.d[i] * heard.d[i], b += heard.d[i + lag] * heard.d[i + lag];
		tone = fmaxf(tone, s / sqrtf(a * b));
	}
	/* how much of it is low, and how evenly spread it is there */
	for (int i = 0; i < PIECE; ++i) heard.x[i] *= 0.5f - 0.5f * cosf(2 * (float) M_PI * (i + 0.5f) / PIECE);
	float total = 1e-14f, low = 0;
	for (int k = 60 / BIN; k <= TOP / BIN; ++k) {
		float c = 2 * cosf(2 * (float) M_PI * k / PIECE), s1 = 0, s2 = 0;
		for (int i = 0; i < PIECE; ++i) {
			float s0 = heard.x[i] + c * s1 - s2;
			s2 = s1, s1 = s0;
		}
		heard.power[k] = s1 * s1 + s2 * s2 - c * s1 * s2 + 1e-12f;
		total += heard.power[k];
		if (k * BIN <= HIGH) low += heard.power[k];
	}
	float even = 0;
	for (int band = 0; band < BANDS; ++band) {
		float sum = 0, logs = 0;
		for (int k = 0; k < WIDE; ++k) sum += heard.power[LOW / BIN + band * WIDE + k], logs += logf(heard.power[LOW / BIN + band * WIDE + k]);
		even += expf(logs / WIDE) / (sum / WIDE) / BANDS;
	}
	bool like = level > loud && low / total > 0.55f && even > 0.48f && tone < 0.24f;
	heard.row = like ? heard.row + 1 : 0;
	atomic_store(&strength, like ? fminf(1, fmaxf(0, (level - loud) / 24)) : 0);
	heard.n = 0;
	return heard.row >= IN_A_ROW;
}

bool mic_on(void) {
	return atomic_load(&on);
}
bool mic_blown(void) {
	return atomic_load(&blown);
}
float mic_strength(void) {
	return atomic_load(&strength);
}
int mic_answer(void) {
	return atomic_load(&answer);
}
void mic_front(bool front) {
	atomic_store(&away, !front);
	if (!front) mic_close();
}
static void begin(void) {
	forget();
	atomic_store(&blown, false), atomic_store(&closing, false), atomic_store(&strength, 0);
}

#ifdef __ANDROID__
#define ALLOW "android.permission.RECORD_AUDIO"

bool mic_there(void) {
	return true; /* (one that isn't there doesn't open) */
}
bool mic_allowed(void) {
	return android_allowed(ALLOW);
}
static void* ask_thread(void* arg) {
	(void) arg;
	atomic_store(&answer, SDL_AndroidRequestPermission(ALLOW) == SDL_TRUE ? 1 : -1);
	return NULL;
}
void mic_ask(void) {
	pthread_t th;
	atomic_store(&answer, 0);
	if (pthread_create(&th, NULL, ask_thread, NULL)) atomic_store(&answer, -1);
	else pthread_detach(th);
}

static AAudioStream* open_stream(void) {
	AAudioStreamBuilder* b = NULL;
	AAudioStream* s = NULL;
	if (AAudio_createStreamBuilder(&b) != AAUDIO_OK) return NULL;
	AAudioStreamBuilder_setDirection(b, AAUDIO_DIRECTION_INPUT);
	AAudioStreamBuilder_setFormat(b, AAUDIO_FORMAT_PCM_I16);
	AAudioStreamBuilder_setChannelCount(b, 1);
	AAudioStreamBuilder_setSampleRate(b, RATE);
	/* (not low latency: Android then keeps no more of it than its one short buffer) */
	AAudioStreamBuilder_setPerformanceMode(b, AAUDIO_PERFORMANCE_MODE_NONE);
	/* a source nothing has cleaned the breath out of (Android 9; before it, the default is one) */
	void (*preset)(AAudioStreamBuilder*, int) = (void (*)(AAudioStreamBuilder*, int)) dlsym(RTLD_DEFAULT, "AAudioStreamBuilder_setInputPreset");
	char raw[8] = "";
	bool unprocessed = android_audio_property("android.media.property.SUPPORT_AUDIO_SOURCE_UNPROCESSED", raw, sizeof raw) && !strcmp(raw, "true");
	if (preset) preset(b, unprocessed ? 9 : 6); /* (AAUDIO_INPUT_PRESET_UNPROCESSED, _VOICE_RECOGNITION) */
	/* (Android asks of a device that the same sound is 16 dB lower on the raw one) */
	loud = preset && unprocessed ? -50 : -34;
	aaudio_result_t r = AAudioStreamBuilder_openStream(b, &s);
	AAudioStreamBuilder_delete(b);
	if (r != AAUDIO_OK) return NULL;
	if (AAudioStream_getSampleRate(s) != RATE || AAudioStream_getChannelCount(s) != 1 || AAudioStream_getFormat(s) != AAUDIO_FORMAT_PCM_I16) return AAudioStream_close(s), NULL;
	return s;
}

static void* listen_thread(void* arg) {
	(void) arg;
	struct timespec from, now;
	clock_gettime(CLOCK_MONOTONIC, &from);
	AAudioStream* s = atomic_load(&closing) ? NULL : open_stream();
	if (s) {
		bool started = AAudioStream_requestStart(s) == AAUDIO_OK;
		while (started && !atomic_load(&closing) && !atomic_load(&away)) {
			clock_gettime(CLOCK_MONOTONIC, &now);
			if (now.tv_sec - from.tv_sec >= OPEN_AT_MOST) break;
			aaudio_result_t got = AAudioStream_read(s, heard.in + heard.n, PIECE - heard.n, 50 * 1000000LL);
			if (got < 0) break;
			heard.n += got;
			if (heard.n == PIECE && piece()) {
				atomic_store(&blown, true);
				break;
			}
		}
		AAudioStream_requestStop(s);
		forget(); /* (before it closes: the rule) */
		AAudioStream_close(s);
	}
	forget();
	atomic_store(&on, false);
	return NULL;
}

bool mic_open(void) {
	if (atomic_load(&on) || atomic_load(&away) || !mic_allowed() || !net_quiet()) return false;
	begin();
	atomic_store(&on, true);
	pthread_t th;
	if (pthread_create(&th, NULL, listen_thread, NULL)) return atomic_store(&on, false), false;
	pthread_detach(th);
	return true;
}
void mic_close(void) {
	atomic_store(&closing, true);
}
void mic_close_now(void) {
	atomic_store(&closing, true);
	const struct timespec ms = { 0, 1000000 };
	while (atomic_load(&on)) nanosleep(&ms, NULL);
}

#else

static bool there, allowed, yes;
void mic_test(bool there_, bool allowed_, bool says_yes) {
	there = there_, allowed = allowed_, yes = says_yes;
}
bool mic_there(void) {
	return there;
}
bool mic_allowed(void) {
	return there && allowed;
}
void mic_ask(void) {
	allowed = yes;
	atomic_store(&answer, yes ? 1 : -1);
}
bool mic_open(void) {
	if (atomic_load(&on) || atomic_load(&away) || !mic_allowed() || !net_quiet()) return false;
	begin();
	atomic_store(&on, true);
	return true;
}
void mic_test_hear(const int16_t* sound, int n) {
	while (atomic_load(&on) && n > 0) {
		int k = n < PIECE - heard.n ? n : PIECE - heard.n;
		memcpy(heard.in + heard.n, sound, (size_t) k * 2);
		heard.n += k, sound += k, n -= k;
		if (heard.n == PIECE && piece()) atomic_store(&blown, true), mic_close();
	}
}
void mic_close(void) {
	atomic_store(&closing, true);
	forget();
	atomic_store(&on, false);
}
void mic_close_now(void) {
	mic_close();
}
#endif
