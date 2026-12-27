/* The app's own work on the disc and cartridge pictures (src/gamepic.c), without the app:
 *   gamepic-check disc|cart OUT.bmp SCAN   a scan made ready (prints "no" for one it doesn't take)
 *   gamepic-check name FILE...             the picture the table has for a file of that name
 * tools/checks_app.py runs it (app-disc-pictures). */
#include "../src/gamepic.h"
#include "../src/http.h"
#include "../src/paths.h"
#include "../src/ui.h"
#include <stdio.h>
#include <string.h>

#define STB_IMAGE_WRITE_IMPLEMENTATION
#include "../src/stb_image_write.h"

SDL_Surface* image_load(const char* path);

/* (what gamepic.c asks the app for: nothing is fetched here) */
void mkdirs(const char* path) {
	(void) path;
}
bool ui_scripted(void) {
	return true;
}
int http_request(const char* url, const char* userAgent, const char* headers, int timeoutSec, const char* outPath, char** body, size_t* len, char* err, size_t errSize, volatile bool* cancel) {
	(void) url, (void) userAgent, (void) headers, (void) timeoutSec, (void) outPath, (void) body, (void) len, (void) err, (void) errSize, (void) cancel;
	return -1;
}

int main(int argc, char** argv) {
	if (argc > 2 && !strcmp(argv[1], "name")) {
		for (int i = 2; i < argc; ++i) {
			char p[64];
			printf("%s\t%s\n", argv[i], gamepic_picture(argv[i], p, sizeof p) ? p : "none");
		}
		return 0;
	}
	if (argc != 4) return fprintf(stderr, "gamepic-check disc|cart OUT.bmp SCAN, or name FILE...\n"), 2;
	SDL_Surface* scan = image_load(argv[3]);
	SDL_Surface* s = scan ? gamepic_prepare(scan, !strcmp(argv[1], "cart")) : NULL;
	printf("%s: %s\n", argv[3], !scan ? "can't be read" : s ? "yes" : "no");
	if (s) SDL_SaveBMP(s, argv[2]);
	SDL_FreeSurface(scan), SDL_FreeSurface(s);
	return !scan;
}
