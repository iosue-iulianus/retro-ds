/* Resident Evil 2's sounds: see sap.h */
#include "sap.h"

#include <stdbool.h>
#include <stdlib.h>
#include <string.h>

static uint32_t le32(const uint8_t* p) {
	return (uint32_t) p[0] | (uint32_t) p[1] << 8 | (uint32_t) p[2] << 16 | (uint32_t) p[3] << 24;
}
static int clamp(int v, int lo, int hi) {
	return v < lo ? lo : v > hi ? hi : v;
}

void sap_adpcm(const uint8_t* data, size_t n, int16_t* out) {
	/* each half byte: a sign, and how many eighths of the step (odd ones); the
	 * step then shrinks or grows by the size, in 256ths */
	static const int grow[8] = { 230, 230, 230, 230, 307, 409, 512, 614 };
	int at = 0, step = 127;
	for (size_t i = 0; i < n * 2; ++i) {
		int v = i & 1 ? data[i / 2] >> 4 : data[i / 2] & 15, size = v & 7, move = step * (size * 2 + 1) / 8;
		at = clamp(at + (v & 8 ? -move : move), -32768, 32767);
		step = clamp(step * grow[size] >> 8, 127, 24576);
		out[i] = (int16_t) at;
	}
}

/* the WAVE file at p: its sound's bytes and rate; how long it all is, 0 when it isn't one of these */
static size_t wave(const uint8_t* p, size_t n, const uint8_t** data, size_t* dataN, int* rate) {
	if (n < 12 || memcmp(p, "RIFF", 4) || memcmp(p + 8, "WAVE", 4) || le32(p + 4) < 4 || le32(p + 4) > n - 8) return 0;
	size_t end = 8 + (size_t) le32(p + 4);
	bool known = false;
	*data = NULL;
	for (size_t at = 12; end - at >= 8;) {
		size_t size = le32(p + at + 4);
		const uint8_t* c = p + at + 8;
		if (size > end - at - 8) break;
		if (!memcmp(p + at, "fmt ", 4) && size >= 16) {
			known = c[0] == 0x20 && !c[1] && c[2] == 1 && !c[3] && c[14] == 4 && !c[15]; /* (ADPCM, one channel, 4 bits) */
			*rate = (int) le32(c + 4);
		} else if (!memcmp(p + at, "data", 4)) {
			*data = c, *dataN = size;
		}
		size += size & 1;
		if (size > end - at - 8) break;
		at += 8 + size;
	}
	return known && *data && *dataN && *rate >= 4000 && *rate <= 96000 ? end : 0;
}

int16_t* sap_decode(const uint8_t* file, size_t n, int* frames, int* rate) {
	if (n < 8 || le32(file) < 1 || le32(file) > 64 || le32(file + 4)) return NULL;
	const uint8_t* data[2];
	size_t dataN[2], at = 8;
	int count = 0, rates[2];
	for (size_t len; count < 2 && (len = wave(file + at, n - at, &data[count], &dataN[count], &rates[count])); ++count) at += len;
	if (!count) return NULL;
	if (count == 1) data[1] = data[0], dataN[1] = dataN[0], rates[1] = rates[0];
	if (rates[0] != rates[1]) return NULL;
	size_t bytes = dataN[0] < dataN[1] ? dataN[0] : dataN[1], made = bytes * 2;
	int16_t* one = malloc(made * sizeof *one);
	int16_t* out = malloc(made * 2 * sizeof *out);
	for (int c = 0; c < 2 && one && out; ++c) {
		sap_adpcm(data[c], bytes, one);
		for (size_t i = 0; i < made; ++i) out[i * 2 + c] = one[i];
	}
	if (!one) free(out), out = NULL;
	free(one);
	*frames = (int) made, *rate = rates[0];
	return out;
}
