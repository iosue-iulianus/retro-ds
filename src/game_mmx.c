/* Mega Man X's second screen in a play session (MMX-1 on,
 * docs/games/mega-man-x.md): in a stage the game's weapons screen, at the
 * stage select the page of its stages, elsewhere the logo. src/mmx.c reads the
 * game and lays the pages out as pieces of one picture: a change of the
 * numbers sends nothing to the GPU. A tap on a weapon presses the game's own
 * buttons till it's the one in use (MMX-5), two on a Sub Tank use it (MMX-13).
 * Nothing is written to the game; which weaknesses were found (MMX-14) is kept
 * for the session and in its states. */
#include "game_screens.h"
#include "i18n.h"
#include "mmx.h"

#include <stdlib.h>
#include <string.h>

static Mmx* mx;
static MmxState st;       /* what the page shows (MMX_NONE: the logo) */
static MmxQuad quads[MMX_QUADS];
static int nQuads, laidW, laidH;
static int hits[MMX_HITS][4];
static SDL_Texture* art[2];
static bool artOld[2];    /* the frame made again since it was sent */
/* MMX-5: a tapped weapon reached with the game's own Select L and Select R */
static int tapTo = -1;    /* the weapon (-1: none) */
static int tapWait;       /* frames waited for a shot to go */
static int tapFrom, tapStuck; /* the weapon before the last press; presses it hasn't answered */
static int tapHold, tapGap; /* frames left of the press, and before the next is chosen */
static uint32_t tapKeys;
#define TAP_WAIT 60       /* a second */
#define TAP_HOLD 2
#define TAP_GAP 2
#define TAP_STUCK 5
/* MMX-13: the tank lit, for how many frames more, and the one being used */
static int lit = -1, litFor;
static MmxTankUse use = { .tank = -1 };
#define LIT_FOR 300       /* five seconds */
static MmxWeak weak;      /* MMX-14 */

/* what was tapped let go: another moment of the game, or the session's end */
static void forget_taps(void) {
	tapTo = -1, tapHold = 0;
	lit = -1;
	use.tank = -1, use.hold = 0;
}

static void mx_close(void) {
	ui_free_image(art);
	mmx_free(mx);
	mx = NULL;
	memset(&st, 0, sizeof st);
	nQuads = laidW = laidH = 0;
	forget_taps();
	memset(&weak, 0, sizeof weak);
}

/* False: not one of the two versions as they are: the logo only */
static bool mx_open(const char* rom, const char* code) {
	(void) code;
	mx_close();
	size_t n = 0;
	uint8_t* data = emu_rom_read_played(rom, &n, NULL, NULL, NULL);
	mx = data ? mmx_new(data, n) : NULL;
	free(data);
	if (!mx) {
		fprintf(stderr, "Mega Man X: the ROM's tables aren't where they should be: the logo only\n");
		return false;
	}
	fprintf(stderr, "second screen: drawn by RetroDS (Mega Man X's weapons screen)\n");
	return true;
}

static void mx_textures(void) {
	ui_free_image(art);
}

static const uint8_t* wram(void) {
	size_t n = 0;
	const uint8_t* w = emu_memory(&emu, EMU_MEM_WRAM, &n);
	return n >= 0x20000 ? w : NULL;
}

/* ---- MMX-5: the tap */
static void tap_stop(const char* why) {
	fprintf(stderr, "MMX-5: stopped (%s)\n", why);
	tapTo = -1;
}
static uint32_t keys_of(int pad) {
	static const struct { int bit; uint32_t key; } K[] = {
		{ 0x8000, K_B }, { 0x4000, K_Y }, { 0x2000, K_SELECT }, { 0x1000, K_START }, { 0x80, K_A }, { 0x40, K_X }, { 0x20, K_L }, { 0x10, K_R },
		{ 0x0800, K_UP }, { 0x0400, K_DOWN }, { 0x0200, K_LEFT }, { 0x0100, K_RIGHT },
	};
	uint32_t keys = 0;
	for (size_t i = 0; i < sizeof K / sizeof *K; ++i) {
		if (pad & K[i].bit) keys |= K[i].key;
	}
	return keys;
}
/* once a frame: the next press toward the tapped weapon, each one checked */
static void tap_tick(const uint8_t* w) {
	if (tapTo < 0 || tapHold > 0) return;
	if (tapGap > 0) {
		--tapGap;
		return;
	}
	MmxSwitch can = mmx_can_switch(w);
	if (can == MMX_CANT) {
		tap_stop("the game doesn't switch now");
		return;
	}
	if (st.weapon == tapTo) { /* there */
		fprintf(stderr, "MMX-5: weapon %d in use\n", tapTo);
		tapTo = -1;
		return;
	}
	if (can == MMX_WAIT) {
		if (++tapWait > TAP_WAIT) tap_stop("a shot on the screen for a second");
		return;
	}
	int pad = mmx_press(w, tapTo);
	if (!pad) {
		tap_stop("no button for it");
		return;
	}
	tapStuck = tapFrom == st.weapon ? tapStuck + 1 : 0;
	if (tapStuck >= TAP_STUCK) { /* (the player holding the same button) */
		tap_stop("the game doesn't answer");
		return;
	}
	tapFrom = st.weapon, tapKeys = keys_of(pad), tapHold = TAP_HOLD, tapGap = TAP_GAP;
}
/* the keys before the game gets them (game.c) */
static uint32_t mx_keys(uint32_t keys) {
	if (use.tank >= 0) { /* MMX-13 */
		const uint8_t* w = wram();
		bool alone;
		int tank = use.tank;
		uint32_t mine = w ? keys_of(mmx_tank_frame(&use, w, &alone)) : 0;
		if (use.tank < 0) fprintf(stderr, "MMX-13: Sub Tank %d: %s\n", tank + 1, use.why);
		return w && alone ? mine : keys | mine;
	}
	if (tapHold <= 0) return keys;
	--tapHold;
	/* (a press that came with the weapons screen or a scene isn't made: a
	 * button moved to START or a shot would do something else there) */
	const uint8_t* w = wram();
	return w && mmx_can_switch(w) != MMX_CANT ? keys | tapKeys : keys;
}

static void mx_tick(void) {
	const uint8_t* w = mx ? wram() : NULL;
	if (!w) return;
	MmxState now;
	int was = weak.boss ? weak.known[weak.boss] : 0, mark = mmx_weak_tick(mx, w, &weak);
	if (mark && !was) fprintf(stderr, "MMX-14: boss %02X: weapon %d is his weakness\n", (unsigned) weak.boss, mark);
	/* (lit five seconds, while it could still be used, and while it is) */
	if (lit >= 0 && use.tank < 0 && (--litFor <= 0 || !mmx_tank_usable(w, lit))) lit = -1;
	mmx_state(mx, w, &now);
	if (now.page == MMX_WEAPONS_PAGE) now.mark = mark, now.lit = lit;
	if (now.page != MMX_SAME && memcmp(&now, &st, sizeof st)) st = now, laidW = 0; /* MMX-1: loading, the last page stays */
	tap_tick(w);
}

/* the second screen: its page; else the logo (MMX-7) */
static bool mx_draw(int s) {
	if (!mx || nScreens != 2 || (st.page != MMX_WEAPONS_PAGE && st.page != MMX_STAGE_PAGE)) return false;
	SDL_Rect r = screens[s].rect;
	if (laidW != r.w || laidH != r.h) {
		bool again;
		nQuads = mmx_layout(mx, &st, r.w, r.h, quads, hits, &again), laidW = r.w, laidH = r.h;
		if (again) artOld[0] = artOld[1] = true;
	}
	if (!nQuads) return false; /* (a screen too small for it) */
	int aw, ah;
	const uint32_t* px = mmx_atlas(mx, &aw, &ah);
	for (int i = 0; i < nViews; ++i) {
		if (!art[i]) {
			art[i] = SDL_CreateTexture(views[i].ren, SDL_PIXELFORMAT_ABGR8888, SDL_TEXTUREACCESS_STATIC, aw, ah);
			if (!art[i]) continue;
			SDL_SetTextureBlendMode(art[i], SDL_BLENDMODE_BLEND);
			SDL_SetTextureScaleMode(art[i], SDL_ScaleModeNearest);
			artOld[i] = true;
		}
		if (artOld[i]) ui_update_texture(art[i], px, aw * 4), artOld[i] = false;
	}
	ui_clip(s, &r); /* (the frame's pipes run over the screen's edges) */
	for (int i = 0; i < nQuads; ++i) {
		const MmxQuad* q = &quads[i];
		ui_image_part(s, art, (SDL_Rect) { q->sx, q->sy, q->sw, q->sh }, (SDL_Rect) { q->x, q->y, q->w, q->h });
	}
	ui_clip(s, NULL);
	if (SHADER_ON) ui_shader_over(s, (SDL_Rect) { 0, 0, r.w, r.h }, SNES_H);
	return true;
}

/* a tap on a weapon (MMX-5) or a Sub Tank (MMX-13): at once, as the finger
 * comes down */
static bool hit(int i, const Pointer* p) {
	const int* h = hits[i];
	return p->x >= h[0] && p->y >= h[1] && p->x < h[0] + h[2] && p->y < h[1] + h[3];
}
static int mx_touch(const Pointer* p) {
	if (!mx || nScreens != 2 || st.page != MMX_WEAPONS_PAGE || p->screen != 1 - game_screen()) return 0;
	if (p->kind != 1) return 1;
	const uint8_t* w = wram();
	if (!w || use.tank >= 0) return 1; /* (a tank being used: nothing else till it's done) */
	int tank = -1;
	for (int i = 0; i < MMX_TANKS; ++i) {
		if (hit(MMX_ITEMS + i, p) && mmx_tank_usable(w, i)) tank = i;
	}
	if (tank >= 0 && tank == lit) {
		fprintf(stderr, "MMX-13: Sub Tank %d used with the game's buttons\n", tank + 1);
		tapTo = -1, tapHold = 0;
		mmx_tank_start(&use, tank);
		return 1;
	}
	lit = tank, litFor = LIT_FOR;
	if (tank >= 0) return 1;
	for (int i = 0; i < MMX_WEAPONS; ++i) {
		if (st.energy[i] < 0 || !hit(i, p)) continue;
		if (mmx_can_switch(w) == MMX_CANT || (i == st.weapon && tapTo < 0)) break;
		fprintf(stderr, "MMX-5: weapon %d to %d with the game's buttons\n", st.weapon, i);
		tapTo = i, tapWait = tapStuck = 0, tapFrom = -1;
		break;
	}
	return 1;
}

/* another moment of the game: the tap was for the one before */
static void mx_state_load(const uint8_t* b, size_t n, bool replay) {
	(void) replay;
	forget_taps();
	weak.boss = 0;
	/* MMX-14: what the state's player had found, beside what this one has */
	uint32_t size = 0;
	const uint8_t* k = blob_find(b, n, "MMXW", &size);
	for (uint32_t i = 0; k && size == sizeof weak.known && i < size; ++i) {
		if (k[i] && k[i] <= MMX_STAGES) weak.known[i] = k[i];
	}
}
static void mx_state_save(Blob* b) {
	if (mx) blob_section(b, "MMXW", weak.known, sizeof weak.known);
}
static void mx_restart(void) {
	forget_taps();
	weak.boss = 0;
}

/* ---- the module (modules.h) */
/* MMX-7: the logo: the title screen's, from the cartridge */
static uint8_t* mx_logo_picture(const char* rom, int* w, int* h, volatile bool* cancel, const char** from) {
	(void) cancel;
	*from = "from the cartridge";
	size_t n = 0;
	uint8_t* data = emu_rom_read_played(rom, &n, NULL, NULL, NULL);
	Mmx* d = data ? mmx_new(data, n) : NULL;
	uint8_t* p = d ? (uint8_t*) mmx_title(d, w, h) : NULL;
	mmx_free(d);
	free(data);
	return p;
}

const GameModule mmxModule = {
	.sys = SYS_SNES,
	.ids = { "1033EBA4", "DED53C64" }, /* USA 1.0, 1.1 */
	.name = "Mega Man X",
	.title = "Mega Man X",
	.helpTitle = "Mega Man X",
	.help = N_("The weapons screen, always in view: tap a weapon to switch to it, a Sub Tank twice to use it; at the stage select, what you've found in each stage."),
	.secondScreen = true,
	.logoScreen = true,
	.open = mx_open,
	.close = mx_close,
	.textures = mx_textures,
	.keys = mx_keys,
	.tick = mx_tick,
	.draw = mx_draw,
	.touch = mx_touch,
	.state_save = mx_state_save,
	.state_load = mx_state_load,
	.restart = mx_restart,
	.logo_picture = mx_logo_picture,
};
