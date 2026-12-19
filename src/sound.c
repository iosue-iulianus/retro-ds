/* RetroDS's own sounds (sound.h) */
#include "sound.h"
#include "ui.h"

#include <SDL.h>
#include <stdio.h>
#include <string.h>

extern const unsigned char sound_green_common[], sound_green_rare[], sound_blue_common[], sound_blue_rare[];
extern const unsigned sound_green_common_frames, sound_green_rare_frames, sound_blue_common_frames, sound_blue_rare_frames;

static const unsigned char* sound_data(int id, unsigned* frames) {
	switch (id) {
	case SND_GREEN_COMMON: *frames = sound_green_common_frames; return sound_green_common;
	case SND_GREEN_RARE: *frames = sound_green_rare_frames; return sound_green_rare;
	case SND_BLUE_COMMON: *frames = sound_blue_common_frames; return sound_blue_common;
	case SND_BLUE_RARE: *frames = sound_blue_rare_frames; return sound_blue_rare;
	}
	*frames = 0;
	return NULL;
}

/* (the frames are little-endian 16-bit: read byte by byte, any machine) */
static int16_t sample(const unsigned char* d, unsigned i) {
	return (int16_t) (d[i * 2] | d[i * 2 + 1] << 8);
}

int sound_for(const char* set, bool rare) {
	if (!set) return -1;
	if (!strcmp(set, "green")) return rare ? SND_GREEN_RARE : SND_GREEN_COMMON;
	if (!strcmp(set, "blue")) return rare ? SND_BLUE_RARE : SND_BLUE_COMMON;
	return -1;
}

/* ---- in a game: mixed into its sound */
static const unsigned char* playing;
static unsigned playFrames, playAt;

void sound_play(int id) {
	playing = sound_data(id, &playFrames);
	playAt = 0;
	if (playing) fprintf(stderr, "sound: %d playing (%u frames)\n", id, playFrames);
}

void sound_mix(int16_t* buf, int frames) {
	if (!playing) return;
	for (int f = 0; f < frames && playAt < playFrames; ++f, ++playAt)
		for (int c = 0; c < 2; ++c) {
			int v = buf[f * 2 + c] + sample(playing, playAt * 2 + c);
			buf[f * 2 + c] = (int16_t) (v > 32767 ? 32767 : v < -32768 ? -32768 : v);
		}
	if (playAt >= playFrames) playing = NULL;
}

/* ---- outside a game: a device of its own, at the volume set */
static SDL_AudioDeviceID dev;

void sound_preview_stop(void) {
	if (dev) SDL_CloseAudioDevice(dev), dev = 0;
}

void sound_preview_idle(void) {
	if (dev && SDL_GetQueuedAudioSize(dev) == 0) sound_preview_stop();
}

static void queue(int id) {
	unsigned n;
	const unsigned char* d = sound_data(id, &n);
	if (!d) return;
	int vol = ui_volume();
	int gain = vol * vol * 65536 / 10000; /* (squared, as the game's) */
	static int16_t chunk[4096 * 2];
	for (unsigned at = 0; at < n;) {
		unsigned k = SDL_min(n - at, 4096u);
		for (unsigned i = 0; i < k * 2; ++i) chunk[i] = (int16_t) (sample(d, at * 2 + i) * gain >> 16);
		SDL_QueueAudio(dev, chunk, k * 4);
		at += k;
	}
}

void sound_preview(int first, int second) {
	sound_preview_stop();
	if (first < 0) return;
	if (!SDL_WasInit(SDL_INIT_AUDIO) && SDL_InitSubSystem(SDL_INIT_AUDIO) != 0) return;
	SDL_AudioSpec want = { 0 }, have;
	want.freq = 48000;
	want.format = AUDIO_S16SYS;
	want.channels = 2;
	want.samples = 1024;
	dev = SDL_OpenAudioDevice(NULL, 0, &want, &have, 0);
	if (!dev) {
		fprintf(stderr, "sound: no device for the preview: %s\n", SDL_GetError());
		return;
	}
	queue(first);
	if (second >= 0) {
		static const int16_t gap[48000 * 2 * 4 / 10] = { 0 }; /* (0.4 s between them) */
		SDL_QueueAudio(dev, gap, sizeof(gap));
		queue(second);
	}
	SDL_PauseAudioDevice(dev, 0);
	fprintf(stderr, "sound: preview %d, then %d\n", first, second);
}

void sound_beep(int hz, int ms) {
	sound_preview_stop();
	if (hz <= 0 || ms <= 0) return;
	if (!SDL_WasInit(SDL_INIT_AUDIO) && SDL_InitSubSystem(SDL_INIT_AUDIO) != 0) return;
	SDL_AudioSpec want = { 0 }, have;
	want.freq = 48000;
	want.format = AUDIO_S16SYS;
	want.channels = 2;
	want.samples = 1024;
	dev = SDL_OpenAudioDevice(NULL, 0, &want, &have, 0);
	if (!dev) {
		fprintf(stderr, "sound: no device for the beep: %s\n", SDL_GetError());
		return;
	}
	int vol = ui_volume();
	int gain = vol * vol * 65536 / 10000; /* (squared, as the game's) */
	const int frames = (int) ((long long) ms * 48000 / 1000);
	static int16_t chunk[4096 * 2];
	for (int at = 0; at < frames;) {
		int k = SDL_min(frames - at, 4096);
		for (int i = 0; i < k; ++i) {
			int f = at + i;
			/* (a piezo's square wave, quiet, eased in and out so it doesn't click) */
			int edge = SDL_min(f, frames - 1 - f);
			int level = 5200 * SDL_min(edge, 240) / 240;
			int v = ((long long) f * hz * 2 / 48000) % 2 == 0 ? level : -level;
			chunk[i * 2] = chunk[i * 2 + 1] = (int16_t) (v * gain >> 16);
		}
		SDL_QueueAudio(dev, chunk, (Uint32) k * 4);
		at += k;
	}
	SDL_PauseAudioDevice(dev, 0);
	fprintf(stderr, "sound: a beep, %d Hz for %d ms\n", hz, ms);
}
