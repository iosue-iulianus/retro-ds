/* CRT shaders (Look > Shader, #229): libretro's one-pass shaders run over the
 * game's screen once its picture is finished, by SDL's OpenGL ES 2 renderer.
 * Not a pattern: they read the picture (ui_shader_over only darkens what's
 * already drawn). ui.c's ui_crt_begin / ui_crt_end make the picture. */
#pragma once
#include <SDL.h>
#include <stdbool.h>

enum { CRT_GDV_MINI, CRT_PI, CRT_ZFAST, CRT_COUNT };
typedef struct {
	const char* name;
	const char* source; /* both stages: the VERTEX or FRAGMENT define picks one */
} CrtShader;
extern const CrtShader crtShaders[CRT_COUNT]; /* crt_data.c */

/* Draws src (w x h, RGBA32, a picture of the game's own pixels) at dst through
 * the shader, onto ren's screen; dst and clip in the renderer's coordinates
 * (its viewport's). False: nothing was drawn, and the caller draws it plain
 * (another renderer, or the shader didn't compile: the log says which). */
bool crt_draw(SDL_Renderer* ren, SDL_Texture* src, int w, int h, SDL_Rect dst, SDL_Rect clip, int shader);
/* the renderer is going, or its context was lost: compiled again when next used */
void crt_drop(void);
