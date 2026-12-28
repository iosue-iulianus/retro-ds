/* The microphone's file, tested with made-up sound (make test-mic; #268): a blow
 * is heard, talking and notes aren't, nothing of the sound is left once it's
 * closed, and it doesn't open while the network may be in use. With files
 * (16,000 a second, one channel, 16 bits, no header), how many blows each has.
 * mic.c is taken in whole, to look at the memory it says is empty. */
#include "../src/mic.c"
#include "../src/netgate.c"

#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>

static int bad;
static void is(const char* what, bool ok) {
	printf("%s %s\n", ok ? "ok  " : "FAIL", what);
	bad += !ok;
}
static bool nothing_left(void) {
	const unsigned char* p = (const unsigned char*) &heard;
	for (size_t i = 0; i < sizeof heard; ++i)
		if (p[i]) return false;
	return true;
}
static uint32_t seed = 7;
static float noise(void) {
	seed = seed * 1664525u + 1013904223u;
	return (float) (int32_t) seed / 2147483648.f;
}

/* seconds of a kind of sound, level dB; how long until it was taken for a blow (-1: it wasn't) */
enum { BLOW, SOFT_RUMBLE, TALK, HUM, HISS, CLICKS, QUIET };
static double heard_after(int kind, double secs, float level) {
	int n = (int) (secs * RATE);
	float* x = calloc((size_t) n, sizeof *x);
	float a = 0, b = 0, c = 0;
	double sq = 1e-12;
	for (int i = 0; i < n; ++i) {
		double t = (double) i / RATE;
		float w = noise();
		if (kind == BLOW) a = a * 0.85f + w * 0.15f, b += (a - b) * 0.4f, x[i] = b;
		if (kind == SOFT_RUMBLE) a = a * 0.985f + w * 0.015f, c += (a - c) * 0.004f, x[i] = a - c; /* (wind: twice the depth, a quarter the sound) */
		if (kind == TALK)
			for (int h = 1; h < 30; ++h) x[i] += (h * 120 > 350 && h * 120 < 900 ? 1 : 0.25f) * (float) sin(2 * M_PI * fmod(h * (120 * t + 2 * sin(t * 5)), 1)) * (float) (0.55 + 0.45 * sin(t * 24));
		if (kind == HUM) x[i] = (float) (sin(2 * M_PI * 50 * t) + 0.5 * sin(2 * M_PI * 100 * t) + 0.4 * sin(2 * M_PI * 150 * t));
		if (kind == HISS) x[i] = w;
		if (kind == CLICKS) x[i] = i % (RATE / 4) < 200 ? w : 0;
		if (kind == QUIET) x[i] = w * 0.001f;
		sq += x[i] * x[i];
	}
	float k = powf(10, level / 20) / (float) sqrt(sq / n);
	int16_t* s = malloc((size_t) n * 2);
	for (int i = 0; i < n; ++i) s[i] = (int16_t) (32767 * fminf(1, fmaxf(-1, x[i] * (kind == QUIET ? 1 : k))));
	net_hold();
	double at = -1;
	if (mic_open()) {
		for (int i = 0; i + 160 <= n && at < 0; i += 160) {
			mic_test_hear(s + i, 160);
			if (mic_blown()) at = (double) (i + 160) / RATE;
		}
		mic_close();
	}
	net_release();
	free(x), free(s);
	return at;
}

static atomic_int asked_net;
static void* request(void* arg) {
	(void) arg;
	bool in = net_begin();
	atomic_store(&asked_net, 1);
	usleep(150000);
	if (net_begin()) net_end(); /* (one inside another) */
	if (in) net_end();
	atomic_store(&asked_net, 2);
	return NULL;
}

static int blows_in(const char* file) {
	FILE* f = fopen(file, "rb");
	int16_t s[160];
	int n = 0;
	if (!f) return -1;
	net_hold();
	mic_open();
	while (fread(s, 2, 160, f) == 160) {
		mic_test_hear(s, 160);
		if (mic_blown()) ++n, mic_close(), mic_open();
	}
	mic_close(), net_release(), fclose(f);
	return n;
}

int main(int argc, char** argv) {
	mic_test(true, true, true);
	if (argc > 1) {
		for (int i = 1; i < argc; ++i) printf("%s: %d\n", argv[i], blows_in(argv[i]));
		return 0;
	}
	double t = heard_after(BLOW, 2, -18);
	printf("     (a blow taken for one after %.2f s)\n", t);
	is("a blow is heard within half a second", t > 0 && t < 0.5);
	is("a softer one too (-28 dB)", (t = heard_after(BLOW, 2, -28)) > 0 && t < 0.8);
	is("one that's mostly rumble", (t = heard_after(SOFT_RUMBLE, 3, -14)) > 0 && t < 1.5);
	is("talking isn't one", heard_after(TALK, 30, -16) < 0);
	is("a mains hum isn't", heard_after(HUM, 10, -16) < 0);
	is("a hiss with no depth isn't", heard_after(HISS, 10, -16) < 0);
	is("clicks aren't", heard_after(CLICKS, 10, -20) < 0);
	is("a quiet room isn't", heard_after(QUIET, 10, 0) < 0);
	is("a quarter of a second of blowing isn't", heard_after(BLOW, 0.24, -18) < 0);

	int16_t loud[1000];
	for (int i = 0; i < 1000; ++i) loud[i] = (int16_t) (20000 * noise());
	net_hold();
	is("it opens with the network held and quiet", mic_open() && mic_on());
	mic_test_hear(loud, 1000);
	is("(sound is in its buffer while it listens)", !nothing_left());
	mic_close();
	is("closed: nothing of the sound is left in memory", !mic_on() && nothing_left());
	mic_open(), mic_test_hear(loud, 1000), mic_front(false);
	is("RetroDS leaves the front: closed, and nothing left", !mic_on() && nothing_left());
	is("it doesn't open while RetroDS isn't in front", !mic_open());
	mic_front(true);
	is("it does once it's back", mic_open());
	mic_close();
	net_release();

	is("it doesn't open unless the network is held", !mic_open());
	pthread_t th;
	pthread_create(&th, NULL, request, NULL);
	while (!atomic_load(&asked_net)) usleep(1000);
	net_hold();
	is("nor while a request that was going already still is", !net_quiet() && !mic_open());
	pthread_join(th, NULL);
	is("it does when that has ended", net_quiet() && mic_open());
	atomic_store(&asked_net, 0);
	pthread_create(&th, NULL, request, NULL);
	usleep(100000);
	is("a new request waits while it's open", mic_on() && !atomic_load(&asked_net));
	is("one made on the thread that holds the gate is refused, not waited for", !net_begin());
	mic_close(), net_release();
	pthread_join(th, NULL);
	is("and goes on once it's closed", atomic_load(&asked_net) == 2);

	mic_test(true, false, false);
	net_hold(), mic_ask();
	is("a no: it doesn't open", mic_answer() < 0 && !mic_open());
	net_release();
	printf(bad ? "%d FAILED\n" : "the microphone's file: all right\n", bad);
	return bad != 0;
}
