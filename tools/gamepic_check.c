/* A scan of a disc or cartridge made ready, as the app does it (src/gamepic.c), without the app:
 *   gamepic-check disc|cart OUT.bmp SCAN     (prints "no" for one it doesn't take) */
#include "../src/gamepic.h"
#include <stdio.h>
#include <string.h>

SDL_Surface* image_load(const char* path);

int main(int argc, char** argv) {
	if (argc != 4) return fprintf(stderr, "gamepic-check disc|cart OUT.bmp SCAN\n"), 2;
	SDL_Surface* scan = image_load(argv[3]);
	SDL_Surface* s = scan ? gamepic_prepare(scan, !strcmp(argv[1], "cart")) : NULL;
	printf("%s: %s\n", argv[3], !scan ? "can't be read" : s ? "yes" : "no");
	if (s) SDL_SaveBMP(s, argv[2]);
	SDL_FreeSurface(scan), SDL_FreeSurface(s);
	return !scan;
}
