/* A voice read from a Dreamcast disc and decoded (src/disc.c, src/sap.c,
 * #263), as the app does it: sap-check DISC FILE OUT writes its frames as
 * raw 16-bit stereo. tools/test_sap.py makes the disc and compares them. */
#include "../src/disc.h"
#include "../src/sap.h"

#include <stdio.h>
#include <stdlib.h>
#include <zlib.h>

uint32_t emu_crc32(uint32_t crc, const void* data, size_t n) {
	return (uint32_t) crc32(crc, data, (uInt) n);
}

int main(int argc, char** argv) {
	if (argc != 4) return 2;
	size_t n;
	int frames = 0, rate = 0;
	uint8_t* file = disc_read_file(argv[1], argv[2], &n);
	int16_t* pcm = file ? sap_decode(file, n, &frames, &rate) : NULL;
	if (file)
		/* (cut short anywhere, or its sizes wrong: refused or shorter, never read past; run under the sanitizers) */
		for (size_t k = 0; k < n; k += k < 200 ? 1 : 997) {
			int f, r;
			uint8_t* cut = malloc(k ? k : 1);
			for (size_t i = 0; i < k; ++i) cut[i] = file[i];
			free(sap_decode(cut, k, &f, &r));
			for (size_t i = 0; i < k && i < 60; ++i) cut[i] ^= 0xFF, free(sap_decode(cut, k, &f, &r)), cut[i] ^= 0xFF;
			free(cut);
		}
	free(file);
	if (!pcm) {
		printf("none\n");
		return 1;
	}
	FILE* out = fopen(argv[3], "wb");
	bool ok = out && fwrite(pcm, 4, (size_t) frames, out) == (size_t) frames;
	if (out) fclose(out);
	free(pcm);
	printf("%d frames at %d Hz\n", frames, rate);
	return ok ? 0 : 2;
}
