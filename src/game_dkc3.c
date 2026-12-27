/* Donkey Kong Country 3's second screen in a play session (DKC3-1 on,
 * docs/games/donkey-kong-country-3.md): in a level the level page, on a
 * world's map its list, on the big map and in the houses the status page,
 * elsewhere the logo. src/dkc3.c reads the game and lays the pages out as
 * pieces of one picture, made once: a change of the numbers costs no redraw
 * and nothing sent to the GPU. A swipe looks at the other pages (DKC3-10),
 * as in the second game (game_dkc2.c). Nothing is written to the game, and
 * nothing kept of RetroDS's own. */
#include "dkc3.h"
#include "game_screens.h"
#include "i18n.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

static Dkc3* k3;
static Dkc3State st;      /* what the page shows (DKC3_NONE: the logo) */
static Dkc3Quad quads[DKC3_QUADS], beside[DKC3_QUADS]; /* the page; the one coming in from the side */
static int nQuads, nBeside, slides, besideSlides, laidW, laidH;
/* DKC3-10: the page looked at (0 the status page, 1 and on a world's list;
 * -1: the game's own), where the Kongs stood then, and how far it is from its
 * place: 1 a screen's width to the right */
static int look = -1, lookPlace, other = -1; /* (other: the page beside it as it slides) */
static float off;
static bool down, swiping;
static int downX, downY;
static float downOff;
static SDL_Texture* art[2];
static int rulesNow = -1; /* DKC3-8: how many rules the core has now (-1: not told yet) */

static void k3_close(void) {
	ui_free_image(art);
	if (rulesNow > 0) emu_hide_sprites(&emu, NULL, 0);
	rulesNow = -1;
	dkc3_free(k3);
	k3 = NULL;
	memset(&st, 0, sizeof st);
	nQuads = laidW = laidH = 0;
	look = other = -1, off = 0, down = swiping = false;
}

/* False: not the game as it is: the logo only */
static bool k3_open(const char* rom, const char* code) {
	(void) code;
	k3_close();
	size_t n = 0;
	uint8_t* data = emu_rom_read_played(rom, &n, NULL, NULL, NULL);
	k3 = data ? dkc3_new(data, n) : NULL;
	free(data);
	if (!k3) {
		fprintf(stderr, "Donkey Kong Country 3: the ROM's tables aren't where they should be: the logo only\n");
		return false;
	}
	fprintf(stderr, "second screen: drawn by RetroDS (Donkey Kong Country 3's pages)\n");
	return true;
}

static void k3_textures(void) {
	ui_free_image(art);
}

static void backdrop(void) {
	const char* b = cfg->dkc3Backdrop;
	dkc3_backdrop(k3, !strcmp(b, "mountains") ? DKC3_MOUNTAINS : !strcmp(b, "select") ? DKC3_SELECT : !strcmp(b, "world") ? DKC3_MAP : DKC3_TV);
}

/* DKC3-8: the game's own counters left out while the level page shows them */
static void hide(const uint8_t* w) {
	int r[DKC3_HIDE][7];
	int n = w && cfg->dkc3HideCounters && nScreens == 2 && st.page == DKC3_LEVEL ? dkc3_hide(k3, w, r) : 0;
	if (!n && !rulesNow) return;
	emu_hide_sprites(&emu, r, n);
	rulesNow = n;
}

/* the page that's up, as a place to swipe from; the ones on either side of
 * it, -1 none */
static int page_here(void) {
	return st.page == DKC3_LIST ? st.world + 1 : 0;
}
static bool turns(void) {
	return st.page == DKC3_LIST || st.page == DKC3_STATUS;
}
static int next_page(int step) {
	for (int k = page_here() + step; k >= 0 && k <= DKC3_WORLDS; k += step) {
		if (!k || st.worlds >> (k - 1) & 1) return k;
	}
	return -1;
}
static const uint8_t* wram(void) {
	size_t n = 0;
	const uint8_t* w = emu_memory(&emu, EMU_MEM_WRAM, &n);
	return n >= 0x20000 ? w : NULL;
}
/* the page turns to page k (-1: the game's own), coming in from its side;
 * what's shown now goes out on the other */
static void turn_to(int k) {
	const uint8_t* w = wram();
	int to = k < 0 ? st.home : k, from = page_here();
	look = k == st.home ? -1 : k;
	if (!w || !turns() || to == from) return;
	Dkc3State now;
	dkc3_state(k3, w, look, &now);
	if (now.page != DKC3_LIST && now.page != DKC3_STATUS) return; /* (on its way out of the map) */
	lookPlace = dkc3_spot(w);
	other = from;
	off += to > from ? 1 : -1;
	st = now, laidW = 0;
	char name[DKC3_NAME] = "the status page";
	if (to) dkc3_world_name(k3, to - 1, false, name);
	fprintf(stderr, "Donkey Kong Country 3: looking at %s\n", name);
}

static void k3_tick(void) {
	if (!k3) return;
	const uint8_t* w = wram();
	if (!w) return;
	backdrop();
	Dkc3State now;
	int place = dkc3_spot(w);
	if (look >= 0 && place != lookPlace) turn_to(-1); /* they moved: back to the game's own */
	dkc3_state(k3, w, look, &now);
	/* DKC3-13: loading a turn, the game puts the players' records back and forth
	 * for a frame or two: the page waits for the one that stays */
	static int turn, turnFor;
	if (w[0x4C6] == turn) turnFor = 0;
	else if (++turnFor < 4) return;
	else turn = w[0x4C6], turnFor = 0;
	if (now.page == DKC3_SAME) { /* DKC3-1: between two screens the last page stays */
		hide(w);
		return;
	}
	if (now.page != DKC3_LIST && now.page != DKC3_STATUS) look = other = -1, off = 0, down = swiping = false;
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

/* the second screen: its page; else the logo (DKC3-7) */
static bool k3_draw(int s) {
	if (!k3 || nScreens != 2 || st.page == DKC3_NONE) return false;
	SDL_Rect r = screens[s].rect;
	if (laidW != r.w || laidH != r.h) nQuads = dkc3_layout(k3, &st, r.w, r.h, quads, &slides), laidW = r.w, laidH = r.h;
	/* the page on its way to its place, and the one it takes the place of */
	float glide = page_glide();
	if (off != 0 && !swiping) {
		off -= off * glide;
		if (fabsf(off) < .002f) off = 0;
	}
	int dx = (int) lroundf(off * (float) r.w), side = dx > 0 ? -r.w : r.w;
	nBeside = 0;
	bool all = false; /* DKC3-16: what's behind them isn't the same: it moves too */
	if (dx) {
		int k = swiping ? next_page(dx > 0 ? -1 : 1) : other;
		const uint8_t* w = wram();
		Dkc3State b;
		if (k >= 0 && w) {
			dkc3_state(k3, w, k, &b);
			if (b.page == DKC3_LIST || b.page == DKC3_STATUS) nBeside = dkc3_layout(k3, &b, r.w, r.h, beside, &besideSlides), all = b.behind != st.behind;
		}
	} else other = -1;
	int aw, ah;
	const uint32_t* px = dkc3_atlas(k3, &aw, &ah);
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
		const Dkc3Quad* q = &quads[i];
		ui_image_part(s, art, (SDL_Rect) { q->sx, q->sy, q->sw, q->sh }, (SDL_Rect) { q->x + (all || i >= slides ? dx : 0), q->y, q->w, q->h });
	}
	for (int i = all ? 0 : besideSlides; i < nBeside; ++i) {
		const Dkc3Quad* q = &beside[i];
		ui_image_part(s, art, (SDL_Rect) { q->sx, q->sy, q->sw, q->sh }, (SDL_Rect) { q->x + dx + side, q->y, q->w, q->h });
	}
	ui_clip(s, NULL);
	/* (the Shader setting, over the whole page: the lines of a picture the
	 * console's height, as the logo has them) */
	if (SHADER_ON) ui_shader_over(s, (SDL_Rect) { 0, 0, r.w, r.h }, SNES_H);
	return true;
}

/* DKC3-10: a swipe across a page outside a level: it follows the finger, and
 * let go past a fifth of the screen it turns */
static int k3_touch(const Pointer* p) {
	int s = 1 - game_screen();
	if (!k3 || nScreens != 2 || !turns()) return 0;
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
		int k = next_page(off > 0 ? -1 : 1);
		if (k < 0) off = 0; /* (nothing on that side: the page stays) */
		if (p->kind == 2 && k >= 0 && fabsf(off) > .2f) turn_to(k);
	}
	if (p->kind == 2) {
		if (swiping && other < 0) other = next_page(off > 0 ? -1 : 1);
		down = swiping = false;
	}
	return 2;
}

/* a setting of its own changed, the menu open and the game paused */
static void k3_setting_changed(const char* key) {
	if (k3 && (!strcmp(key, "dkc3_hide_counters") || !strcmp(key, "dkc3_backdrop"))) k3_tick();
}

/* ---- the module (modules.h) */
/* DKC3-7: the logo: the title screen's picture, from the cartridge */
static uint8_t* k3_logo_picture(const char* rom, int* w, int* h, volatile bool* cancel, const char** from) {
	(void) cancel;
	*from = "from the cartridge";
	size_t n = 0;
	uint8_t* data = emu_rom_read_played(rom, &n, NULL, NULL, NULL);
	Dkc3* d = data ? dkc3_new(data, n) : NULL;
	uint8_t* p = d ? (uint8_t*) dkc3_title(d, w, h) : NULL;
	dkc3_free(d);
	free(data);
	return p;
}

static const char* const dkc3Settings[] = { "dkc3_backdrop", "dkc3_hide_counters", NULL }; /* DKC3-16, 8 */
const GameModule dkc3Module = {
	.sys = SYS_SNES,
	.ids = { "448EEC19" }, /* USA */
	.name = "Donkey Kong Country 3",
	.title = "Donkey Kong Country 3",
	.helpTitle = "Donkey Kong Country 3",
	.help = N_("In a level, your letters, coins, lives and the bonus rooms won; on the maps, what's still to find, your items and your birds."),
	.secondScreen = true,
	.logoScreen = true,
	.settings = dkc3Settings,
	.settingsOwn = true,
	.open = k3_open,
	.close = k3_close,
	.textures = k3_textures,
	.tick = k3_tick,
	.draw = k3_draw,
	.touch = k3_touch,
	.setting_changed = k3_setting_changed,
	.logo_picture = k3_logo_picture,
};
