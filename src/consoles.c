/* The game list's consoles: see consoles.h. */
#include "consoles.h"

#include "brand.h"
#include "retrodx.h"
#include "system.h"
#include "ui.h"

#include <math.h>
#include <string.h>

SDL_Surface* image_load_mem(const unsigned char* data, size_t size); /* image.c */

static const struct {
	const char *key, *name, *accent;
	int logo, logoLight; /* brand.h */
	SDL_Color line;      /* the logo's underline */
	/* RetroDS's logo in that picture, in thousandths of its width and
	 * height (tools/make_brand.py --consoles prints RetroDX's), and the
	 * picture's height beside that logo's, in hundredths */
	int in[4], size;
} consoles[CONSOLE_COUNT] = {
	[CONSOLE_SNES] = { "snes", "SNES", "red", BRAND_LOGO, BRAND_LOGO_LIGHT, { 224, 13, 29, 255 }, { 0, 0, 1000, 1000 }, 100 },
	[CONSOLE_PSX] = { "psx", "PSX", "blue", BRAND_LOGO_PSX, BRAND_LOGO_PSX_LIGHT, { 46, 123, 255, 255 }, { 0, 0, 1000, 1000 }, 100 },
	[CONSOLE_DC] = { "dreamcast", "Dreamcast", "orange", BRAND_LOGO_DC, BRAND_LOGO_DC, { 244, 122, 32, 255 }, { 0, 0, 1000, 1000 }, 100 },
	[CONSOLE_XBOX] = { "xbox", "Xbox", "retrodx", BRAND_LOGO_DX, BRAND_LOGO_DX_LIGHT, { 224, 13, 29, 255 }, { 20, 7, 737, 920 }, 90 },
};

int console_of(const char* rom, const char* code) {
	if (code && retrodx_code(code)) return CONSOLE_XBOX;
	const System* s = system_for_path(rom);
	return !s ? CONSOLE_SNES : s->id == SYS_DC ? CONSOLE_DC : s->id == SYS_PSX ? CONSOLE_PSX : CONSOLE_SNES;
}
const char* console_key(int console) {
	return consoles[console].key;
}

/* ---- the color. Told every turn of the game list's loop, so it's put to
 * use only when it's another than the last one told: a test script's THEME
 * (the theme check) stays until then. */
static char accentNow[24];
static void accent_use(const char* id) {
	if (!strcmp(accentNow, id)) return;
	snprintf(accentNow, sizeof(accentNow), "%s", id);
	ui_accent(id);
}
void console_accent(const Config* c, int console, bool chosen) {
	bool automatic = !strcmp(c->accent, "auto");
	accent_use(automatic || (console == CONSOLE_XBOX && !chosen) ? consoles[console].accent : c->accent);
}
void console_accent_retrodx(void) {
	accent_use(consoles[CONSOLE_XBOX].accent);
}

/* ---- the logo */
SDL_Surface* console_logo_surface(int console, bool light, bool bare) {
	const BrandImage* b = &brandImages[light ? consoles[console].logoLight : consoles[console].logo];
	SDL_Surface* s = image_load_mem(b->png, b->size);
	SDL_Surface* c = s ? SDL_ConvertSurfaceFormat(s, SDL_PIXELFORMAT_RGBA32, 0) : NULL;
	if (s) SDL_FreeSurface(s);
	if (!c || !bare || console == CONSOLE_XBOX) return c; /* (RetroDX's underline is painted: it never leaves) */
	/* the underline in RetroDS's logo, 1826 x 734: down from 556 to 626, across to 1190 */
	int y0 = c->h * 556 / 734, y1 = (int) ceilf(c->h * 626 / 734.f), x1 = (int) ceilf(c->w * 1190 / 1826.f);
	for (int y = y0; y < SDL_min(c->h, y1); ++y) {
		Uint8* p = (Uint8*) c->pixels + (size_t) y * c->pitch;
		for (int x = 0; x < SDL_min(c->w, x1); ++x) p[x * 4 + 3] = 0;
	}
	return c;
}

static struct {
	SDL_Texture* tex[2];
	int w, h;
} logos[CONSOLE_COUNT][2][2]; /* (by light and bare) */

SDL_Rect console_logo_rect(int console, SDL_Rect at) {
	if (consoles[console].size == 100) return at;
	/* (its left and its middle with RetroDS's) */
	const int* in = consoles[console].in;
	float h = at.h * consoles[console].size / 100.f, w = h * in[3] / 1000 * at.w / SDL_max(1, at.h) * 1000 / in[2];
	return (SDL_Rect) { at.x, at.y + (int) ((at.h - h) / 2), (int) lroundf(w), (int) lroundf(h) };
}
SDL_Rect console_logo_inner(int console, SDL_Rect at) {
	SDL_Rect r = console_logo_rect(console, at);
	const int* in = consoles[console].in;
	return (SDL_Rect) { r.x + r.w * in[0] / 1000, r.y + r.h * in[1] / 1000, r.w * in[2] / 1000, r.h * in[3] / 1000 };
}
SDL_Color console_logo_color(int console) {
	return consoles[console].line;
}

void console_logo_draw(int screen, int console, bool light, SDL_Rect at, bool bare, Uint8 alpha) {
	if (at.w <= 0 || at.h <= 0 || !alpha) return;
	SDL_Texture** tex = logos[console][light][bare].tex;
	int *w = &logos[console][light][bare].w, *h = &logos[console][light][bare].h;
	if (!tex[0] && !tex[1]) {
		SDL_Surface* s = console_logo_surface(console, light, bare);
		if (!s || !ui_load_surface(s, tex, w, h, true)) return;
	}
	SDL_Rect r = console_logo_rect(console, at);
	ui_image_alpha(screen, tex, *w, *h, "stretch", &r, alpha);
}
void console_logos_free(void) {
	for (int i = 0; i < CONSOLE_COUNT; ++i)
		for (int k = 0; k < 4; ++k) ui_free_image(logos[i][k / 2][k % 2].tex);
}

/* ---- the tabs */
int console_tabs(const int games[CONSOLE_COUNT], ConsoleTab out[CONSOLE_COUNT]) {
	int n = 0;
	for (int i = 0; i < CONSOLE_COUNT; ++i) {
		if (!games[i]) continue;
		if (i == CONSOLE_PSX && games[i] < CONSOLE_PSX_OWN_TAB && n) {
			out[n - 1].name = "SNES / PSX", out[n - 1].has |= 1u << i, out[n - 1].games += games[i];
			continue;
		}
		out[n++] = (ConsoleTab) { consoles[i].name, 1u << i, games[i] };
	}
	return n;
}
int console_tab(const ConsoleTab* tabs, int n, int console) {
	for (int i = 0; i < n; ++i)
		if (tabs[i].has & (1u << console)) return i;
	return -1;
}
