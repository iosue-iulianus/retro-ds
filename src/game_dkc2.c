/* Donkey Kong Country 2's second screen in a play session (DKC2-1 on,
 * docs/games/donkey-kong-country-2.md): in a level the level page, on a map
 * the world page, elsewhere the logo. src/dkc2.c reads the game and lays the
 * pages out as pieces of one picture, made once: a change of the numbers
 * costs no redraw and nothing sent to the GPU. A swipe looks at the other
 * worlds reached (DKC2-11), as in the first game (game_dkc.c). Nothing is
 * written to the game, and nothing kept of RetroDS's own. */
#include "dkc2.h"
#include "game_screens.h"
#include "i18n.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

static Dkc2* k2;
static Dkc2State st;      /* what the page shows (DKC2_NONE: the logo) */
static Dkc2Quad quads[DKC2_QUADS], beside[DKC2_QUADS]; /* the page; the world's coming in from the side */
static int nQuads, nBeside, slides, besideSlides, laidW, laidH;
/* DKC2-11: the world looked at (-1: the Kongs'), where they stood then, and
 * how far its list is from its place: 1 a screen's width to the right */
static int look = -1, lookPlace, other = -1; /* (other: the world beside it as it slides) */
static float off;
static bool down, swiping;
static int downX, downY;
static float downOff;
static SDL_Texture* art[2];
static int rulesNow = -1; /* DKC2-7: how many rules the core has now (-1: not told yet) */

static void k2_close(void) {
	ui_free_image(art);
	if (rulesNow > 0) emu_hide_sprites(&emu, NULL, 0);
	rulesNow = -1;
	dkc2_free(k2);
	k2 = NULL;
	memset(&st, 0, sizeof st);
	nQuads = laidW = laidH = 0;
	look = other = -1, off = 0, down = swiping = false;
}

/* False: not one of the two versions as they are: the logo only */
static bool k2_open(const char* rom, const char* code) {
	(void) code;
	k2_close();
	size_t n = 0;
	uint8_t* data = emu_rom_read_played(rom, &n, NULL, NULL, NULL);
	k2 = data ? dkc2_new(data, n) : NULL;
	free(data);
	if (!k2) {
		fprintf(stderr, "Donkey Kong Country 2: the ROM's tables aren't where they should be: the logo only\n");
		return false;
	}
	fprintf(stderr, "second screen: drawn by RetroDS (Donkey Kong Country 2's pages, %s)\n", dkc2_version(k2));
	return true;
}

static void k2_textures(void) {
	ui_free_image(art);
}

/* DKC2-7: the game's own counters left out while the level page shows them */
static void hide(const uint8_t* w) {
	int r[DKC2_HIDE][7];
	int n = w && cfg->dkc2HideCounters && nScreens == 2 && st.page == DKC2_LEVEL ? dkc2_hide(k2, w, r) : 0;
	if (!n && !rulesNow) return;
	emu_hide_sprites(&emu, r, n);
	rulesNow = n;
}

/* the worlds reached on either side of one; -1 none */
static int next_world(int from, int step) {
	for (int k = from + step; k >= 0 && k < DKC2_WORLDS; k += step) {
		if (st.worlds >> k & 1) return k;
	}
	return -1;
}
static const uint8_t* wram(void) {
	size_t n = 0;
	const uint8_t* w = emu_memory(&emu, EMU_MEM_WRAM, &n);
	return n >= 0x20000 ? w : NULL;
}
/* the page turns to world k (-1: the Kongs'), its list coming in from its
 * side; what's shown now goes out on the other */
static void turn_to(int k) {
	const uint8_t* w = wram();
	int to = k < 0 ? st.kongs : k, from = st.world;
	look = k == st.kongs ? -1 : k;
	if (!w || st.page != DKC2_WORLD || to == from) return;
	Dkc2State now;
	dkc2_state(k2, w, look, &now);
	if (now.page != DKC2_WORLD) return; /* (on its way out of the map) */
	lookPlace = dkc2_spot(w);
	other = from;
	off += to > from ? 1 : -1;
	st = now, laidW = 0;
	char name[DKC2_NAME];
	dkc2_world_name(k2, to, false, name);
	fprintf(stderr, "Donkey Kong Country 2: looking at %s\n", name);
}

static void k2_tick(void) {
	if (!k2) return;
	const uint8_t* w = wram();
	if (!w) return;
	Dkc2State now;
	int place = dkc2_spot(w);
	if (look >= 0 && place != lookPlace) turn_to(-1); /* they moved: back to their world */
	dkc2_state(k2, w, look, &now);
	/* DKC2-8: loading a turn, the game puts the players' records back and forth
	 * for a frame or two: the page waits for the one that stays */
	static int turn, turnFor;
	if (w[0x60F] == turn) turnFor = 0;
	else if (++turnFor < 4) return;
	else turn = w[0x60F], turnFor = 0;
	if (now.page == DKC2_SAME) { /* DKC2-1: between two screens the last page stays */
		hide(w);
		return;
	}
	if (now.page != DKC2_WORLD) look = other = -1, off = 0, down = swiping = false;
	if (memcmp(&now, &st, sizeof st)) st = now, laidW = 0;
	hide(w);
}

/* how much of its way the list goes this drawing: a glide as Symphony of the
 * Night's pages have it */
static float page_glide(void) {
	static Uint64 was;
	Uint64 now = ui_clock();
	float dt = was ? (float) ((double) (now - was) / (double) SDL_GetPerformanceFrequency()) : 0;
	was = now;
	return 1 - expf(-SDL_min(dt, 0.1f) / 0.06f);
}

/* the second screen: its page; else the logo (DKC2-6) */
static bool k2_draw(int s) {
	if (!k2 || nScreens != 2 || st.page == DKC2_NONE) return false;
	SDL_Rect r = screens[s].rect;
	if (laidW != r.w || laidH != r.h) nQuads = dkc2_layout(k2, &st, r.w, r.h, quads, &slides), laidW = r.w, laidH = r.h;
	/* the list on its way to its place, and the one it takes the place of */
	float glide = page_glide();
	if (off != 0 && !swiping) {
		off -= off * glide;
		if (fabsf(off) < .002f) off = 0;
	}
	int dx = (int) lroundf(off * (float) r.w), side = dx > 0 ? -r.w : r.w;
	nBeside = 0;
	if (dx) {
		int k = swiping ? next_world(st.world, dx > 0 ? -1 : 1) : other;
		const uint8_t* w = wram();
		Dkc2State b;
		if (k >= 0 && w) {
			dkc2_state(k2, w, k, &b);
			if (b.page == DKC2_WORLD) nBeside = dkc2_layout(k2, &b, r.w, r.h, beside, &besideSlides);
		}
	} else other = -1;
	int aw, ah;
	const uint32_t* px = dkc2_atlas(k2, &aw, &ah);
	for (int i = 0; i < nViews; ++i) {
		if (art[i]) continue;
		art[i] = SDL_CreateTexture(views[i].ren, SDL_PIXELFORMAT_ABGR8888, SDL_TEXTUREACCESS_STATIC, aw, ah);
		if (!art[i]) continue;
		SDL_SetTextureBlendMode(art[i], SDL_BLENDMODE_BLEND);
		SDL_SetTextureScaleMode(art[i], SDL_ScaleModeNearest);
		ui_update_texture(art[i], px, aw * 4);
	}
	ui_clip(s, &r); /* (the background runs over the screen's edges) */
	for (int i = 0; i < nQuads; ++i) {
		const Dkc2Quad* q = &quads[i];
		ui_image_part(s, art, (SDL_Rect) { q->sx, q->sy, q->sw, q->sh }, (SDL_Rect) { q->x + (i >= slides ? dx : 0), q->y, q->w, q->h });
	}
	for (int i = besideSlides; i < nBeside; ++i) {
		const Dkc2Quad* q = &beside[i];
		ui_image_part(s, art, (SDL_Rect) { q->sx, q->sy, q->sw, q->sh }, (SDL_Rect) { q->x + dx + side, q->y, q->w, q->h });
	}
	ui_clip(s, NULL);
	/* (the Shader setting, over the whole page: the lines of a picture the
	 * console's height, as the logo has them) */
	if (SHADER_ON) ui_shader_over(s, (SDL_Rect) { 0, 0, r.w, r.h }, SNES_H);
	return true;
}

/* DKC2-11: a swipe across the world page: the list follows the finger, and
 * let go past a fifth of the screen it turns */
static int k2_touch(const Pointer* p) {
	int s = 1 - game_screen();
	if (!k2 || nScreens != 2 || st.page != DKC2_WORLD) return 0;
	if (p->screen != s && !down) return 0;
	float w = (float) screens[s].rect.w;
	if (p->kind == 1) {
		down = true, swiping = false, downX = p->x, downY = p->y;
		return 1;
	}
	if (!down || (p->kind != 2 && p->kind != 3)) return 1;
	int dx = p->x - downX;
	if (!swiping && abs(dx) > screens[s].rect.w / 40 && abs(dx) > abs(p->y - downY)) swiping = true, downOff = off;
	if (swiping) {
		off = SDL_clamp(downOff + (float) dx / w, -1.0f, 1.0f);
		int k = next_world(st.world, off > 0 ? -1 : 1);
		if (k < 0) off = 0; /* (nothing on that side: the list stays) */
		if (p->kind == 2 && k >= 0 && fabsf(off) > .2f) turn_to(k);
	}
	if (p->kind == 2) {
		if (swiping && other < 0) other = next_world(st.world, off > 0 ? -1 : 1);
		down = swiping = false;
	}
	return 2;
}

/* a setting of its own changed, the menu open and the game paused */
static void k2_setting_changed(const char* key) {
	if (k2 && !strcmp(key, "dkc2_hide_counters")) k2_tick();
}

/* ---- the module (modules.h) */
/* DKC2-6: the logo: the title screen's picture, from the cartridge */
static uint8_t* k2_logo_picture(const char* rom, int* w, int* h, volatile bool* cancel, const char** from) {
	(void) cancel;
	*from = "from the cartridge";
	size_t n = 0;
	uint8_t* data = emu_rom_read_played(rom, &n, NULL, NULL, NULL);
	Dkc2* d = data ? dkc2_new(data, n) : NULL;
	uint8_t* p = d ? (uint8_t*) dkc2_title(d, w, h) : NULL;
	dkc2_free(d);
	free(data);
	return p;
}

static const char* const dkc2Settings[] = { "dkc2_hide_counters", NULL }; /* DKC2-7 */
const GameModule dkc2Module = {
	.sys = SYS_SNES,
	.ids = { "006364DB", "4E2D90F4" }, /* USA 1.0, 1.1 */
	.name = "Donkey Kong Country 2",
	.title = "Donkey Kong Country 2",
	.helpTitle = "Donkey Kong Country 2",
	.help = N_("In a level, your KONG letters, bananas, Banana Coins and lives, its DK Coin and the bonus rooms won; on the map, the world's levels, what's still to find in each, and your coins."),
	.secondScreen = true,
	.logoScreen = true,
	.settings = dkc2Settings,
	.settingsOwn = true,
	.open = k2_open,
	.close = k2_close,
	.textures = k2_textures,
	.tick = k2_tick,
	.draw = k2_draw,
	.touch = k2_touch,
	.setting_changed = k2_setting_changed,
	.logo_picture = k2_logo_picture,
};
