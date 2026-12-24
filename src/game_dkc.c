/* Donkey Kong Country's second screen in a play session (DKC-1 to 11,
 * docs/games/donkey-kong-country.md): in a level the level page, on a map
 * the world page, elsewhere the logo. src/dkc.c reads the game and lays the
 * pages out as pieces of one picture, made once: a change of the numbers
 * costs no redraw and nothing sent to the GPU. Nothing is written to the
 * game, and nothing kept of RetroDS's own. */
#include "dkc.h"
#include "game_screens.h"
#include "i18n.h"

#include <stdlib.h>
#include <string.h>

static Dkc* dk;
static DkcState st;      /* what the page shows (DKC_NONE: the logo) */
static DkcQuad quads[DKC_QUADS];
static int nQuads, laidW, laidH;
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

static void dk_tick(void) {
	if (!dk) return;
	size_t n = 0;
	const uint8_t* w = emu_memory(&emu, EMU_MEM_WRAM, &n);
	if (!w || n < 0x20000) return;
	DkcState now;
	dkc_state(dk, w, &now);
	if (memcmp(&now, &st, sizeof st)) st = now, laidW = 0;
	hide(w);
}

/* the second screen: its page; else the logo (DKC-6) */
static bool dk_draw(int s) {
	if (!dk || nScreens != 2 || st.page == DKC_NONE) return false;
	SDL_Rect r = screens[s].rect;
	if (laidW != r.w || laidH != r.h) nQuads = dkc_layout(dk, &st, r.w, r.h, quads), laidW = r.w, laidH = r.h;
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
		ui_image_part(s, art, (SDL_Rect) { q->sx, q->sy, q->sw, q->sh }, (SDL_Rect) { q->x, q->y, q->w, q->h });
	}
	ui_clip(s, NULL);
	/* (the Shader setting, over the whole page: the lines of a picture the
	 * console's height, as the logo has them) */
	if (SHADER_ON) ui_shader_over(s, (SDL_Rect) { 0, 0, r.w, r.h }, SNES_H);
	return true;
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
	.setting_changed = dk_setting_changed,
	.logo_picture = dk_logo_picture,
};
