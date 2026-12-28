/* The 3D consoles' pictures, from the app's own drawing (con3d.c,
 * console_pose.c) without the app, for a look at one moment (make tools).
 *   con3d-check OUTFOLDER W H KIND PICTURE FOLD T...   (PICTURE, FOLD: a file, or -;
 *   T: seconds from the press, or c and the seconds from a game's closing;
 *   either after an a: the disc or cartridge alone) */
#include "../src/con3d.h"
#include "../src/console_pose.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

SDL_Surface* image_load(const char* path);

int main(int argc, char** argv) {
	if (argc < 8) return fprintf(stderr, "con3d-check OUTFOLDER W H KIND PICTURE FOLD T...\n"), 2;
	int w = atoi(argv[2]), h = atoi(argv[3]), kind = atoi(argv[4]);
	SDL_SetHint(SDL_HINT_RENDER_DRIVER, "opengles2");
	if (SDL_Init(SDL_INIT_VIDEO)) return fprintf(stderr, "%s\n", SDL_GetError()), 1;
	SDL_Window* win = SDL_CreateWindow("con3d", 0, 0, w, h, SDL_WINDOW_HIDDEN | SDL_WINDOW_OPENGL);
	SDL_Renderer* ren = win ? SDL_CreateRenderer(win, -1, SDL_RENDERER_ACCELERATED) : NULL;
	if (!ren) return fprintf(stderr, "%s\n", SDL_GetError()), 1;
	SDL_Surface* face = strcmp(argv[5], "-") ? image_load(argv[5]) : NULL;
	SDL_Surface* fold = strcmp(argv[6], "-") ? image_load(argv[6]) : NULL;
	con3d_picture(face, fold);
	SDL_Surface* s = SDL_CreateRGBSurfaceWithFormat(0, w, h, 32, SDL_PIXELFORMAT_RGBA32);
	int bad = 0;
	for (int i = 7; i < argc; ++i) {
		const char* t = argv[i];
		bool alone = *t == 'a';
		if (alone) ++t;
		Con3DPose p = *t == 'c' ? console_pose_close(kind, alone, atof(t + 1)) : console_pose(kind, alone, atof(t));
		SDL_SetRenderDrawColor(ren, 0, 0, 0, 255);
		SDL_RenderClear(ren);
		if (!con3d_draw(ren, (SDL_Rect) { 0, 0, w, h }, &p)) ++bad;
		if (SDL_RenderReadPixels(ren, NULL, SDL_PIXELFORMAT_RGBA32, s->pixels, s->pitch)) fprintf(stderr, "%s\n", SDL_GetError()), ++bad;
		char out[1200];
		snprintf(out, sizeof out, "%s/%d-%s.bmp", argv[1], kind, argv[i]);
		SDL_SaveBMP(s, out);
	}
	con3d_keep(-1);
	SDL_FreeSurface(face), SDL_FreeSurface(fold), SDL_FreeSurface(s);
	SDL_DestroyRenderer(ren), SDL_DestroyWindow(win), SDL_Quit();
	return bad != 0;
}
