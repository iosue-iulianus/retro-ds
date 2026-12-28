/* A game's own voice as it starts: see startvoice.h */
#include "startvoice.h"
#include "disc.h"
#include "sap.h"
#include "sound.h"
#include "ui.h"

#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

/* whose, by the disc's product number, and where on it (the US release; the owner listened) */
static const struct {
	const char *product, *file;
} voices[] = { { "T1205N", "COMMON/SOUND/CORE/CORE17.SAP" } };

static char path[1100];
static const char* file;
static int gain; /* the volume, of 65536 */
static pthread_t reader;
static bool reading; /* the thread is to be joined */

/* the thread's and the start's: under L */
static pthread_mutex_t L = PTHREAD_MUTEX_INITIALIZER;
static SDL_AudioDeviceID dev; /* all of it queued on it, silent until it's wanted */
static SDL_AudioSpec opened;
static double length;         /* seconds of it */
static bool wanted;
static Uint64 since;          /* when it began (ui_clock); 0: not yet */
static bool given;            /* dev is the game's now */

/* read and wanted, whichever comes last: it's said */
static void say_locked(void) {
	if (!dev || !wanted || since) return;
	SDL_PauseAudioDevice(dev, 0);
	since = ui_clock() + 1;
	fprintf(stderr, "voice: %s, %.2f s\n", file, length);
}

/* all that's slow: the disc, the sound device */
static void* read_thread(void* arg) {
	(void) arg;
	size_t n;
	int frames = 0, rate = 0;
	uint8_t* raw = disc_read_file(path, file, &n);
	int16_t* pcm = raw ? sap_decode(raw, n, &frames, &rate) : NULL;
	free(raw);
	if (!pcm) {
		fprintf(stderr, "voice: none on this disc\n");
		return NULL;
	}
	SDL_AudioSpec want = { .freq = 48000, .format = AUDIO_S16SYS, .channels = 2, .samples = 512 }, have; /* (as a game's, which goes on with it) */
	SDL_AudioStream* conv = SDL_NewAudioStream(AUDIO_S16SYS, 2, rate, want.format, want.channels, want.freq);
	SDL_AudioDeviceID d = conv ? SDL_OpenAudioDevice(NULL, 0, &want, &have, 0) : 0;
	if (d) {
		static int16_t part[4096 * 2];
		int got;
		SDL_AudioStreamPut(conv, pcm, frames * 4);
		SDL_AudioStreamFlush(conv);
		while ((got = SDL_AudioStreamGet(conv, part, sizeof part)) > 0) {
			for (int i = 0; i < got / 2; ++i) part[i] = (int16_t) ((int64_t) part[i] * gain >> 16);
			SDL_QueueAudio(d, part, (Uint32) got);
		}
		pthread_mutex_lock(&L);
		dev = d, opened = have, length = (double) frames / rate;
		say_locked();
		pthread_mutex_unlock(&L);
	} else {
		fprintf(stderr, "voice: no sound device: %s\n", SDL_GetError());
	}
	if (conv) SDL_FreeAudioStream(conv);
	free(pcm);
	return NULL;
}

static void joined(void) {
	if (reading) pthread_join(reader, NULL), reading = false;
}

void startvoice_stop(void) {
	joined();
	if (dev && !given) SDL_CloseAudioDevice(dev);
	dev = 0, wanted = given = false, since = 0, length = 0, path[0] = 0;
}

void startvoice_ready(const char* discPath) {
	if (path[0] && !strcmp(path, discPath) && !wanted) return;
	startvoice_stop();
	char product[16];
	int disc, of;
	const char* dot = strrchr(discPath, '.');
	if (!dot || (strcasecmp(dot, ".gdi") && strcasecmp(dot, ".chd")) || !disc_dc_set(discPath, product, &disc, &of)) return;
	file = NULL;
	for (size_t i = 0; i < sizeof voices / sizeof voices[0]; ++i)
		if (!strcmp(voices[i].product, product)) file = voices[i].file;
	if (!file) return;
	snprintf(path, sizeof path, "%s", discPath);
	sound_preview_stop(); /* (one device at a time on Android) */
	if (!SDL_WasInit(SDL_INIT_AUDIO)) SDL_InitSubSystem(SDL_INIT_AUDIO);
	int vol = ui_volume();
	gain = vol * vol * 65536 / 10000; /* (squared, as the game's) */
	reading = pthread_create(&reader, NULL, read_thread, NULL) == 0;
	if (!reading) read_thread(NULL);
}

void startvoice_begin(const char* discPath) {
	if (!path[0] || wanted) startvoice_ready(discPath); /* (else read already, as the player chose: the same on both discs) */
	if (ui_scripted()) joined(); /* (a test's clock goes by its frames: the same one every time) */
	pthread_mutex_lock(&L);
	wanted = true;
	say_locked();
	pthread_mutex_unlock(&L);
}

static double left(void) {
	pthread_mutex_lock(&L);
	double l = since ? length - (double) (ui_clock() - since + 1) / (double) SDL_GetPerformanceFrequency() : 0;
	pthread_mutex_unlock(&L);
	return l > 0 ? l : 0;
}

bool startvoice_on(void) {
	return left() > 0;
}

bool startvoice_holds(double wipe) {
	double l = left();
	if (l <= wipe) {
		if (l > 0) fprintf(stderr, "voice: %.1f s of it left for the wipe\n", l);
		return false;
	}
	ui_read_buttons();
	for (int b = 0; b < B_COUNT; ++b) {
		if (!btn_pressed(b)) continue;
		fprintf(stderr, "voice: a button, the rest isn't said\n");
		SDL_ClearQueuedAudio(dev);
		length = 0;
		return false;
	}
	return true;
}

SDL_AudioDeviceID startvoice_take(const SDL_AudioSpec* want, SDL_AudioSpec* what) {
	joined();
	if (!dev) return 0;
	if (!wanted || want->freq != 48000 || want->channels != 2 || want->samples != 512) {
		startvoice_stop();
		return 0;
	}
	given = true;
	*what = opened;
	return dev;
}
