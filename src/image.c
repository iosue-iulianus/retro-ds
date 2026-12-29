/* PNG/BMP/JPEG loading via stb_image (public domain); WebP via libwebp's
 * decoder (BSD, third_party/libwebp), told by its contents, not its name. */
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wall"
#pragma GCC diagnostic ignored "-Wextra"
#pragma GCC diagnostic ignored "-Wsign-compare"
#pragma GCC diagnostic ignored "-Wunused-but-set-variable"
#pragma GCC diagnostic ignored "-Wunused-function"
#define STB_IMAGE_IMPLEMENTATION
#define STBI_ONLY_PNG
#define STBI_ONLY_BMP
#define STBI_ONLY_JPEG /* scraped logos (GEN-11) */
#define STBI_NO_STDIO_WARNINGS
#include "stb_image.h"
#pragma GCC diagnostic pop

#include <SDL.h>
#include <math.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "src/webp/decode.h"

static bool is_webp(const unsigned char* h, size_t n) {
	return n >= 12 && !memcmp(h, "RIFF", 4) && !memcmp(h + 8, "WEBP", 4);
}

/* RGBA32 pixels (w x h, tightly packed) into a new surface. */
static SDL_Surface* surface_from(const unsigned char* px, int w, int h) {
	SDL_Surface* s = SDL_CreateRGBSurfaceWithFormat(0, w, h, 32, SDL_PIXELFORMAT_RGBA32);
	if (s) {
		for (int y = 0; y < h; ++y) memcpy((Uint8*) s->pixels + y * s->pitch, px + (size_t) y * w * 4, (size_t) w * 4);
	}
	return s;
}

/* A WebP image (a still one: an animation needs libwebp's demuxer). */
static SDL_Surface* webp_load(const unsigned char* data, size_t size) {
	int w, h;
	uint8_t* px = WebPDecodeRGBA(data, size, &w, &h);
	if (!px) return NULL;
	SDL_Surface* s = surface_from(px, w, h);
	WebPFree(px);
	return s;
}

/* The whole file, or NULL (*size set). */
static unsigned char* read_all(const char* path, size_t* size) {
	FILE* f = fopen(path, "rb");
	if (!f) return NULL;
	unsigned char* b = NULL;
	if (fseek(f, 0, SEEK_END) == 0) {
		long n = ftell(f);
		if (n > 0 && n < (64L << 20) && fseek(f, 0, SEEK_SET) == 0 && (b = malloc((size_t) n)) && fread(b, 1, (size_t) n, f) != (size_t) n) {
			free(b);
			b = NULL;
		}
		if (b) *size = (size_t) n;
	}
	fclose(f);
	return b;
}

/* Returns an RGBA32 surface (caller frees) or NULL. */
SDL_Surface* image_load(const char* path) {
	unsigned char head[12] = { 0 };
	size_t got = 0;
	FILE* f = fopen(path, "rb");
	if (!f) return NULL;
	got = fread(head, 1, sizeof(head), f);
	fclose(f);
	if (is_webp(head, got)) {
		size_t size = 0;
		unsigned char* b = read_all(path, &size);
		if (!b) return NULL;
		SDL_Surface* s = webp_load(b, size);
		free(b);
		return s;
	}
	int w, h, n;
	unsigned char* px = stbi_load(path, &w, &h, &n, 4);
	if (!px) return NULL;
	SDL_Surface* s = SDL_CreateRGBSurfaceWithFormat(0, w, h, 32, SDL_PIXELFORMAT_RGBA32);
	if (s) {
		for (int y = 0; y < h; ++y) memcpy((Uint8*) s->pixels + y * s->pitch, px + y * w * 4, w * 4);
	}
	stbi_image_free(px);
	return s;
}

/* Why image_load(path) gave nothing, in a few words for the log: a format
 * it doesn't read (WebP, GIF...) whatever the file's name says, or stb's
 * reason. */
const char* image_why(const char* path) {
	unsigned char h[12] = { 0 };
	FILE* f = fopen(path, "rb");
	if (!f) return "can't be opened";
	size_t n = fread(h, 1, sizeof(h), f);
	fclose(f);
	if (is_webp(h, n)) return "a WebP image that couldn't be decoded (an animated one, or damaged)";
	if (n >= 6 && !memcmp(h, "GIF8", 4)) return "it's a GIF image (PNG, JPG, WebP or BMP only)";
	if (n >= 12 && !memcmp(h + 4, "ftyp", 4)) return "it's an AVIF / HEIF image (PNG, JPG, WebP or BMP only)";
	const char* why = stbi_failure_reason();
	return why ? why : "unreadable";
}

/* Same, from an image held in memory. */
SDL_Surface* image_load_mem(const unsigned char* data, size_t size) {
	if (is_webp(data, size)) return webp_load(data, size);
	int w, h, n;
	unsigned char* px = stbi_load_from_memory(data, (int) size, &w, &h, &n, 4);
	if (!px) return NULL;
	SDL_Surface* s = SDL_CreateRGBSurfaceWithFormat(0, w, h, 32, SDL_PIXELFORMAT_RGBA32);
	if (s) {
		for (int y = 0; y < h; ++y) memcpy((Uint8*) s->pixels + y * s->pitch, px + y * w * 4, w * 4);
	}
	stbi_image_free(px);
	return s;
}

/* A part of an RGBA32 picture at another size (the caller frees), for one made smaller */
SDL_Surface* image_scaled(const SDL_Surface* s, SDL_Rect from, int w, int h) {
	SDL_Surface* o = SDL_CreateRGBSurfaceWithFormat(0, w, h, 32, SDL_PIXELFORMAT_RGBA32);
	if (!o) return NULL;
	/* (each pixel the mean of what's under it: these are made smaller; never past the picture) */
	for (int y = 0; y < h; ++y) {
		float fy0 = from.y + (float) from.h * y / h, fy1 = from.y + (float) from.h * (y + 1) / h;
		int sy0 = SDL_clamp((int) fy0, 0, s->h - 1), sy1 = SDL_clamp((int) ceilf(fy1) - 1, sy0, s->h - 1);
		for (int x = 0; x < w; ++x) {
			float fx0 = from.x + (float) from.w * x / w, fx1 = from.x + (float) from.w * (x + 1) / w;
			int sx0 = SDL_clamp((int) fx0, 0, s->w - 1), sx1 = SDL_clamp((int) ceilf(fx1) - 1, sx0, s->w - 1);
			unsigned c[4] = { 0 }, n = 0;
			for (int yy = sy0; yy <= sy1; ++yy)
				for (int xx = sx0; xx <= sx1; ++xx) {
					Uint32 p = ((const Uint32*) ((const Uint8*) s->pixels + yy * s->pitch))[xx];
					unsigned a = p >> 24;
					c[0] += (p & 255) * a, c[1] += (p >> 8 & 255) * a, c[2] += (p >> 16 & 255) * a, c[3] += a, ++n;
				}
			unsigned a = c[3] / n;
			Uint32 v = a ? c[0] / c[3] | c[1] / c[3] << 8 | c[2] / c[3] << 16 | a << 24 : 0;
			((Uint32*) ((Uint8*) o->pixels + y * o->pitch))[x] = v;
		}
	}
	return o;
}
