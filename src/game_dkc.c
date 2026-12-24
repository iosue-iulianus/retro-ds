/* Donkey Kong Country's second screen in a play session (DKC-1 to 11,
 * docs/games/donkey-kong-country.md): in a level the level page, on a map
 * the world page, elsewhere the logo. src/dkc.c reads the game and lays the
 * pages out as pieces of one picture, made once: a change of the numbers
 * costs no redraw and nothing sent to the GPU. A swipe looks at the other
 * worlds reached (DKC-12). Nothing is written to the game, and nothing kept
 * of RetroDS's own. */
#include "dkc.h"
#include "game_screens.h"
#include "i18n.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

static Dkc* dk;
static DkcState st;      /* what the page shows (DKC_NONE: the logo) */
static DkcQuad quads[DKC_QUADS], beside[DKC_QUADS]; /* the page; the world's coming in from the side */
static int nQuads, nBeside, slides, besideSlides, laidW, laidH;
/* DKC-12: the world looked at (-1: the Kongs'), where they stood then, and
 * how far its list is from its place: 1 a screen's width to the right */
static int look = -1, lookPlace, other = -1; /* (other: the world beside it as it slides) */
static float off;
static bool down, swiping;
static int downX, downY;
static float downOff;
static SDL_Texture* art[2];
static int rulesNow = -1; /* DKC-7: how many rules the core has now (-1: not told yet) */

static void dk_close(void) {
	ui_free_image(art);
	if (rulesNow > 0) emu_hide_sprites(&emu, NULL, 0);
	rulesNow = -1;
	dkc_free(dk);
	dk = NULL;
	memset(&st, 0, sizeof st);
	nQuads = laidW = laidH = 0;
	look = other = -1, off = 0, down = swiping = false;
}

/* False: not one of the three versions as they are: the logo only */
static bool dk_open(const char* rom, const char* code) {
	(void) code;
	dk_close();
	size_t n = 0;
	uint8_t* data = emu_rom_read_played(rom, &n, NULL, NULL, NULL);
	dk = data ? dkc_new(data, n) : NULL;
	free(data);
	if (!dk) {
		fprintf(stderr, "Donkey Kong Country: the ROM's tables aren't where they should be: the logo only\n");
		return false;
	}
	fprintf(stderr, "second screen: drawn by RetroDS (Donkey Kong Country's pages, %s)\n", dkc_version(dk));
	return true;
}

static void dk_textures(void) {
	ui_free_image(art);
}

/* DKC-7: the game's own counters left out while the level page shows them */
static void hide(const uint8_t* w) {
	int r[DKC_HIDE][7];
	int n = w && cfg->dkcHideCounters && nScreens == 2 && st.page == DKC_LEVEL ? dkc_hide(dk, w, r) : 0;
	if (!n && !rulesNow) return;
	emu_hide_sprites(&emu, r, n);
	rulesNow = n;
}

/* the worlds reached on either side of one; -1 none */
static int next_world(int from, int step) {
	for (int k = from + step; k >= 0 && k < 6; k += step) {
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
	if (!w || st.page != DKC_WORLD || to == from) return;
	lookPlace = w[0x3E];
	other = from;
	off += to > from ? 1 : -1;
	dkc_state(dk, w, look, &st);
	laidW = 0;
	char name[DKC_NAME];
	dkc_world_name(dk, to, name);
	fprintf(stderr, "Donkey Kong Country: looking at %s\n", name);
}

static void dk_tick(void) {
	if (!dk) return;
	const uint8_t* w = wram();
	if (!w) return;
	DkcState now;
	int place = w[0x3E]; /* (dkc.c's RAM_PLACE) */
	if (look >= 0 && place != lookPlace) turn_to(-1); /* they moved: back to their world */
	dkc_state(dk, w, look, &now);
	/* DKC-8: loading a turn, the game puts the players' records back and forth
	 * for a frame or two: the page waits for the one that stays */
	static int turn, turnFor;
	if (w[0x44] == turn) turnFor = 0;
	else if (++turnFor < 4) return;
	else turn = w[0x44], turnFor = 0;
	if (now.page != DKC_WORLD) look = other = -1, off = 0, down = swiping = false;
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

/* the second screen: its page; else the logo (DKC-6) */
static bool dk_draw(int s) {
	if (!dk || nScreens != 2 || st.page == DKC_NONE) return false;
	SDL_Rect r = screens[s].rect;
	if (laidW != r.w || laidH != r.h) nQuads = dkc_layout(dk, &st, r.w, r.h, quads, &slides), laidW = r.w, laidH = r.h;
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
		DkcState b;
		if (k >= 0 && w) {
			dkc_state(dk, w, k, &b);
			if (b.page == DKC_WORLD) nBeside = dkc_layout(dk, &b, r.w, r.h, beside, &besideSlides);
		}
	} else other = -1;
	int aw, ah;
	const uint32_t* px = dkc_atlas(dk, &aw, &ah);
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
		const DkcQuad* q = &quads[i];
		ui_image_part(s, art, (SDL_Rect) { q->sx, q->sy, q->sw, q->sh }, (SDL_Rect) { q->x + (i >= slides ? dx : 0), q->y, q->w, q->h });
	}
	for (int i = besideSlides; i < nBeside; ++i) {
		const DkcQuad* q = &beside[i];
		ui_image_part(s, art, (SDL_Rect) { q->sx, q->sy, q->sw, q->sh }, (SDL_Rect) { q->x + dx + side, q->y, q->w, q->h });
	}
	ui_clip(s, NULL);
	/* (the Shader setting, over the whole page: the lines of a picture the
	 * console's height, as the logo has them) */
	if (SHADER_ON) ui_shader_over(s, (SDL_Rect) { 0, 0, r.w, r.h }, SNES_H);
	return true;
}

/* DKC-12: a swipe across the world page: the list follows the finger, and
 * let go past a fifth of the screen it turns */
static int dk_touch(const Pointer* p) {
	int s = 1 - game_screen();
	if (!dk || nScreens != 2 || st.page != DKC_WORLD) return 0;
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
static void dk_setting_changed(const char* key) {
	if (dk && !strcmp(key, "dkc_hide_counters")) dk_tick();
}

/* ---- the module (modules.h) */
/* DKC-6: the logo: the title screen's picture, whole (the Kongs are drawn
 * through its letters), from the cartridge */
static uint8_t* dk_logo_picture(const char* rom, int* w, int* h, volatile bool* cancel, const char** from) {
	(void) cancel;
	*from = "from the cartridge";
	size_t n = 0;
	uint8_t* data = emu_rom_read_played(rom, &n, NULL, NULL, NULL);
	Dkc* d = data ? dkc_new(data, n) : NULL;
	uint8_t* p = d ? (uint8_t*) dkc_title(d, w, h) : NULL;
	dkc_free(d);
	free(data);
	return p;
}

static const char* const dkcSettings[] = { "dkc_hide_counters", NULL }; /* DKC-7 */
const GameModule dkcModule = {
	.sys = SYS_SNES,
	.ids = { "C946DCA0", "3EAA5697", "762AF827" }, /* USA 1.0, 1.1, 1.2 */
	.name = "Donkey Kong Country",
	.title = "Donkey Kong Country",
	.helpTitle = "Donkey Kong Country",
	.help = N_("In a level, your bananas, KONG letters, animal tokens, lives and the bonus rooms found; on the map, the world's levels and the bonus rooms still to find."),
	.secondScreen = true,
	.logoScreen = true,
	.settings = dkcSettings,
	.settingsOwn = true,
	.open = dk_open,
	.close = dk_close,
	.textures = dk_textures,
	.tick = dk_tick,
	.draw = dk_draw,
	.touch = dk_touch,
	.setting_changed = dk_setting_changed,
	.logo_picture = dk_logo_picture,
};
