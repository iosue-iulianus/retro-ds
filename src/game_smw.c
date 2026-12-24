/* Super Mario World's second screen in a play session (SMW-1 to 11, 16,
 * 17, 20, docs/games/super-mario-world.md): on the overworld, the
 * collection page: the totals and a panel for each map with the levels
 * entered, Mario on his; in a level, the level page: the progress strip,
 * this visit's Dragon Coins, the status, over the level's own background
 * moving with the game's camera (SMW-20); src/smw.c reads the game and
 * draws them.
 * Nothing is written to the game (SMW-11 only holds Select back a moment). RetroDS's one record of its own, which
 * levels the player went into (SMW-3), is kept here: beside the battery
 * save and in save states, never in the save. */
#include "game_screens.h"
#include "i18n.h"
#include "smw.h"
#ifdef __ANDROID__
#include "android.h"
#endif

#include <math.h>
#include <stdlib.h>
#include <string.h>

static Smw* mw;
static bool shown;         /* a page is up (else the logo, SMW-13) */
static SmwState st;
static SmwRow rows[SMW_TILES + 8];
static int nRows;
static SmwLevelLayout llay;
static SmwMaps maps;
static int pageW, pageH;   /* the page, the game's pixels */
static bool inLevel;       /* the page up is the level page (SMW-8) */
static uint32_t pageHash;  /* what the page was drawn from */
static int scale;          /* screen pixels to one of the game's */
static uint32_t *pagePx, *mapsPx;
static int mapsCap;        /* rows mapsPx holds */
static uint32_t marioPx[16 * 32];
static uint32_t playerPx[SMW_PLAYER * SMW_PLAYER]; /* SMW-10: on the strip, as the game draws him (and Yoshi) */
static SDL_Texture* playerTex[2];
static bool playerDirty;
static int marioX, marioY; /* on the page (level) or the maps (overworld); -1: not shown */
static int marioK = 1;     /* the maps' Mario at k times his size (SMW-7) */
static SDL_Texture *pageTex[2], *mapsTex[2], *marioTex[2], *arrowTex[2][2]; /* (down, up) */
static uint32_t arrowPx[2][256];
static bool arrowDirty[2];
static int pageTexW, pageTexH, mapsTexW, mapsTexH;
static bool pageDirty, mapsDirty, marioDirty;
static bool composed;
/* SMW-20's Game's own in a level: the level's background, its own picture under the page */
static uint32_t* bgPx;
static SDL_Texture* bgTex[2];
static bool bgDirty, bgShown;
static uint32_t bgHash;
static int bgU, bgV;       /* where the page's top left is on it */
static int room = -1;
static int groundRoom = -2; /* SMW-10: the room Mario's last picture on the ground is from */
static int hidden = -1;     /* SMW-21: what the core was last told (-1: nothing yet) */
/* SMW-7: a level tapped on the maps: its name in the tab for a while */
static int tapLevel;
static uint64_t tapUntil;      /* the room seen loading ($17BB in mode $11), -1 none */

/* SMW-11: the reserve item falling (below, before mw_tick) */
#define DROP_X 0x78   /* where the game drops it (CODE_028008): x on the picture */
#define DROP_Y 32     /* the picture's row its top is on the frame it shows */
typedef struct {
	int state;        /* 0 none, 1 falling (Select held back), 2 Select given */
	int item;         /* the reserve item ($0DC2) */
	uint8_t start;    /* the game's frame counter ($13) when it began */
	uint8_t last;     /* and when last seen (a jump: a state loaded, a rewind)*/
	int t, T;         /* frames since then; the frame Select reaches the game */
	int zeroT;        /* the frame the game emptied its box (-1 not yet) */
	bool flash;       /* hidden this frame, as the game flashes its own ($14 & $0C) */
	float y0;         /* where it starts: the box's place, in the game's picture rows (above it: negative) */
} Drop;
static Drop drop;
static void texture(SDL_Texture** t, int w, int h, SDL_BlendMode blend, bool* dirty);
static void upload(SDL_Texture** t, const uint32_t* px, int w, bool* dirty);
static uint32_t dropPx[16 * 16];
static SDL_Texture* dropTex[2];
/* SMW-8: the level page's status, drawn apart at the game screen's size */
static uint32_t statusPx[SMW_STATUS_W * SMW_STATUS_H];
static SDL_Texture* statusTex[2];
static bool statusDirty;
static bool dropDirty;

/* SMW-3: the levels RetroDS saw the player go into, a bit a translevel,
 * for each of the game's three files */
#define MAGIC "SMW1"
static uint8_t entered[3][SMW_ENTERED];
static bool enteredDirty;
static int lastMode = -1;

/* SMW-7: the maps' place, in the game's pixels down them */
static float scroll, target;
static bool user;          /* dragged: stays till Mario stands on another level */
static int userLevel;
static bool drag;
static int dragY0;
static float dragScroll0;
static Uint64 stepT;

static int list_screen(void) {
	return nScreens == 2 ? 1 - game_screen() : 0;
}

/* ---- the entered record's file: <save>.smw */
static void record_path(char* out, size_t n) {
	snprintf(out, n, "%s.smw", gp.sav);
}
static void record_load(void) {
	memset(entered, 0, sizeof entered);
	if (!gp.sav[0]) return;
	char path[1100];
	record_path(path, sizeof path);
	FILE* f = fopen(path, "rb");
	if (!f) return;
	uint8_t buf[4 + sizeof entered];
	if (fread(buf, 1, sizeof buf, f) == sizeof buf && !memcmp(buf, MAGIC, 4)) memcpy(entered, buf + 4, sizeof entered);
	fclose(f);
}
static void record_save(void) {
	if (!enteredDirty || !gp.sav[0]) return;
	char path[1100], tmp[1110];
	record_path(path, sizeof path);
	snprintf(tmp, sizeof tmp, "%s.tmp", path);
	FILE* f = fopen(tmp, "wb");
	if (!f) return;
	bool ok = fwrite(MAGIC, 1, 4, f) == 4 && fwrite(entered, 1, sizeof entered, f) == sizeof entered;
	ok = fclose(f) == 0 && ok;
	if (ok && rename(tmp, path) == 0) enteredDirty = false;
	else remove(tmp);
}

static void mw_state_block(Blob* b) {
	if (mw) blob_section(b, "SMWE", entered, sizeof entered);
}
/* a state brings the levels entered when it was made; what's been entered
 * since stays entered */
static void mw_state_restore(const uint8_t* d, uint32_t n) {
	if (!mw || n != sizeof entered) return;
	for (size_t i = 0; i < sizeof entered; ++i) {
		uint8_t v = (uint8_t) (((uint8_t*) entered)[i] | d[i]);
		if (v != ((uint8_t*) entered)[i]) ((uint8_t*) entered)[i] = v, enteredDirty = true;
	}
}

static void mw_free(void);
static void mw_tick(void);
/* False: the ROM's tables aren't where they should be: the logo only */
static bool mw_open(const char* rom, const char* code) {
	(void) code;
	mw_free();
	size_t n = 0;
	uint8_t* data = emu_rom_read_played(rom, &n, NULL, NULL, NULL);
	mw = data ? smw_new(data, n) : NULL;
	free(data);
	if (!mw) {
		fprintf(stderr, "Super Mario World: the ROM's tables aren't where they should be: the logo only\n");
		return false;
	}
	record_load();
	fprintf(stderr, "second screen: drawn by RetroDS (Super Mario World's pages)\n");
	return true;
}

static void mw_free(void) {
	if (mw) record_save();
	ui_free_image(pageTex);
	ui_free_image(mapsTex);
	ui_free_image(marioTex);
	ui_free_image(playerTex);
	ui_free_image(arrowTex[0]);
	ui_free_image(arrowTex[1]);
	ui_free_image(bgTex);
	ui_free_image(dropTex);
	ui_free_image(statusTex);
	drop.state = 0;
	free(pagePx);
	free(mapsPx);
	free(bgPx);
	pagePx = mapsPx = NULL;
	bgPx = NULL;
	bgHash = 0, bgShown = false;
	mapsCap = 0;
	smw_free(mw);
	mw = NULL;
	shown = composed = user = drag = inLevel = false;
	pageHash = 0;
	nRows = 0;
	scroll = target = 0;
	lastMode = -1;
	room = -1;
	if (hidden > 0) emu_hide(&emu, 0, -1, -1);
	hidden = -1;
	stepT = 0;
	enteredDirty = false;
}

static void mw_textures(void) {
	ui_free_image(pageTex);
	ui_free_image(mapsTex);
	ui_free_image(marioTex);
	ui_free_image(playerTex);
	ui_free_image(arrowTex[0]);
	ui_free_image(arrowTex[1]);
	ui_free_image(bgTex);
	ui_free_image(dropTex);
	ui_free_image(statusTex);
	dropDirty = statusDirty = true;
	pageDirty = mapsDirty = marioDirty = composed;
	playerDirty = composed;
	arrowDirty[0] = arrowDirty[1] = composed;
	bgDirty = bgPx != NULL;
}

static void mw_settings_changed(void) {
	/* (the menu has the game paused: drawn again now, from its memory as it is) */
	pageHash = 0;
	mw_tick();
}

static bool mw_shown(void) {
	return mw && shown && composed && nScreens == 2;
}

/* SMW-20: the player's choices */
static SmwLook look_now(void) {
	SmwLook l = { SMW_BACK_PATTERN, false, cfg->smwRunMeter };
	const char* b = cfg->smwBackdrop;
	/* (Game's own isn't offered for now: a setting saved as it, or anything else, is the pattern) */
	l.back = !strcmp(b, "sea") ? SMW_BACK_SEA : !strcmp(b, "black") ? SMW_BACK_BLACK : SMW_BACK_PATTERN;
	l.cream = !strcmp(cfg->smwPanels, "cream");
	l.hideStatus = cfg->smwHideStatus;
	l.statusApart = true; /* (drawn at the game screen's size: draw_mw) */
	return l;
}

/* the page's size for the second screen: the game's pixels at the game
 * screen's own size where the pages fit (400 x 248), else the biggest
 * smaller one, down to half the game's; whole screen pixels each. On the
 * Duo: 4 on the top screen (480 x 270), 3 on the bottom one. */
static void fit(void) {
	SDL_Rect g = ui_image_rect(game_screen(), picW, picH, cfg->scale);
	SDL_Rect r = screens[list_screen()].rect;
	int gk = picW > 0 ? (g.w + picW / 2) / picW : 1, k = 0;
	if (gk < 1) gk = 1;
	for (int t = gk; t >= 1 && !k; --t) {
		if (r.w / t >= 400 && r.h / t >= 248) k = t;
	}
	if (!k) k = 1;
	int w = r.w / k, h = r.h / k;
	if (k == scale && w == pageW && h == pageH && pagePx) return;
	scale = k, pageW = w, pageH = h;
	smw_level_layout(w, h, 5, &llay); /* (the coins: mw_tick) */
	free(pagePx);
	pagePx = malloc((size_t) w * (size_t) h * 4);
	ui_free_image(pageTex);
	composed = false, pageHash = 0;
}

static int view_h(void) {
	return pageH - SMW_MAPS_Y;
}
static float restTop;      /* rest()'s last: the maps may scroll as far as it */
static float frame(int top, int h);
static float max_scroll(void) {
	int over = maps.h - view_h();
	float m = SDL_max(over > 0 ? (float) over : 0, restTop);
	for (int i = 0; i < maps.nRows; ++i) m = SDL_max(m, frame(maps.rowTop[i], maps.rowH[i])); /* (each world framed, the last too) */
	return m;
}
/* where the maps rest: the map Mario is on all in view, from the top of a
 * row of panels (never one cut in half under the tabs), else from the top
 * (SMW-7) */
/* where the maps rest to frame a panel (the owner, Dec 3, 2026: a page a
 * world): in the middle of the view if it fits, else from its top */
static float frame(int top, int h) {
	int v = view_h();
	return (float) SDL_max(0, h + 8 <= v ? top - (v - h) / 2 : top - 4);
}
/* SMW-7: the world the maps are at or going to (the nearest framed), -1 none */
static int world_at(void) {
	int best = -1;
	float bd = -1;
	for (int i = 0; i < maps.nRows; ++i) {
		float d = fabsf(frame(maps.rowTop[i], maps.rowH[i]) - target);
		if (bd < 0 || d < bd) bd = d, best = i;
	}
	return best;
}
/* the arrows' places on the page: 0 down (at the bottom), 1 up (under the totals) */
static SDL_Rect arrow_rect(int d) {
	return (SDL_Rect) { pageW - 56, d == 0 ? pageH - 40 : SMW_MAPS_Y + 4, 32, 32 };
}
static float rest(void) {
	restTop = 0;
	if (maps.curTop < 0) return 0;
	/* Mario's world framed */
	int t = (int) frame(maps.curTop, maps.curH);
	/* (past the maps' end if need be: some backdrop under the last panel
	 * rather than half a panel under the tabs) */
	restTop = (float) SDL_max(t, 0);
	return restTop;
}

/* a battery save's file as the game checks it: its bytes and its last word
 * add up to $5A5A */
static bool file_used(const uint8_t* sram, size_t n, int f) {
	if (!sram || n < 143 * 6) return true; /* (can't tell: leave the record alone) */
	for (int copy = 0; copy < 2; ++copy) {
		const uint8_t* p = sram + (f + copy * 3) * 143;
		unsigned sum = (unsigned) (p[141] | p[142] << 8);
		for (int i = 0; i < 141; ++i) sum += p[i];
		if ((sum & 0xFFFF) == 0x5A5A) return true;
	}
	return false;
}

static uint32_t fnv(uint32_t h, const void* d, size_t n) {
	for (size_t i = 0; i < n; ++i) h = (h ^ ((const uint8_t*) d)[i]) * 16777619u;
	return h;
}

/* once a frame, after the game's: read it, and redraw what changed */
/* ---- SMW-11: the reserve item falls from the level page's box (the
 * second screen, above) into the game's, Select held back from the game
 * while it does; then the game's own item carries on from the same place */
static uint32_t dropKeys; /* the player's keys last time (Select's press) */

/* the two screens as one: the game's picture rows to the top screen's
 * pixels (as the title's sword does, ALTTP-14: each screen's pixels per
 * inch, the gap between them) */
typedef struct {
	SDL_Rect img; /* the game's picture on its screen */
	float k, kx;  /* the game screen's pixels to a picture pixel, down and across (4:3: not the same) */
	float ratio;  /* the top screen's pixels to a game screen pixel */
	float gapPx;  /* the gap, the top screen's pixels */
} DropGeo;
static DropGeo drop_geo(void) {
	DropGeo d;
	int g = game_screen();
	d.img = ui_image_rect(g, picW, picH, cfg->scale);
	d.k = picH > 0 ? d.img.h / (float) picH : 1;
	d.kx = picW > 0 ? d.img.w / (float) picW : d.k;
	float pt = ui_screen_ppi(1 - g), pb = ui_screen_ppi(g), gap = ui_screen_gap_mm();
	d.ratio = pt > 0 && pb > 0 ? pt / pb : 1;
	d.gapPx = pt > 0 ? gap / 25.4f * pt : 0;
	return d;
}
/* a picture row to the top screen's y, and back */
static float drop_top_y(const DropGeo* d, float row) {
	return (float) screens[1 - game_screen()].rect.h + d->gapPx + d->img.y * d->ratio + row * d->k * d->ratio;
}
static float drop_row(const DropGeo* d, float topY) {
	return (topY - (float) screens[1 - game_screen()].rect.h - d->gapPx - d->img.y * d->ratio) / (d->k * d->ratio);
}
/* where its top is at frame t, in picture rows: from the box, falling,
 * slowing to the game's pixel a frame as it comes to the game's place
 * (a cubic: still at the start, a pixel a frame at T), then on at that */
static float drop_at(float t) {
	float y1 = DROP_Y - 1; /* (the frame before the game shows its own at DROP_Y) */
	if (t >= drop.T) return y1 + (t - drop.T);
	float s = t / (float) drop.T;
	return (2 * s * s * s - 3 * s * s + 1) * drop.y0 + (-2 * s * s * s + 3 * s * s) * y1 + (s * s * s - s * s) * (float) drop.T;
}
/* SMW-8: the level page's status at the game screen's size: the game's
 * own pixels as big as the game screen shows them (across and down, each
 * screen's pixels per inch), to the nearest whole screen pixel, smaller
 * only where the panel is too narrow for it, never smaller than the page's.
 * Its picture's left (from srcX) and top on the screen, and the scale. */
typedef struct {
	int x, y, sx, sy, srcX;
} StatusPlace;
static StatusPlace status_place(void) {
	StatusPlace p;
	SDL_Rect r = screens[list_screen()].rect;
	int ox = (r.w - pageW * scale) / 2, oy = (r.h - pageH * scale) / 2;
	int mx = llay.mx, pw = llay.pw;
	DropGeo d = drop_geo();
	p.sx = SDL_max(scale, (int) lroundf(d.kx * d.ratio)), p.sy = SDL_max(scale, (int) lroundf(d.k * d.ratio));
	p.srcX = SMW_STATUS_BAR_X - SMW_METER_IN; /* (the run meter starts a little left of the bar) */
	int gw = SMW_STATUS_W - SMW_STATUS_BAR_X, inner = (pw - 16) * scale; /* (inside the frame, a little room each side) */
	while ((gw + 2 * SMW_METER_IN) * p.sx > inner && p.sx > scale) --p.sx, p.sy = SDL_max(scale, p.sy - 1);
	/* the bar in the panel's middle: its reserve box in the middle */
	p.x = ox + (mx + pw / 2) * scale - (gw / 2 + SMW_METER_IN) * p.sx;
	p.y = oy + (llay.oy + 184 + 32) * scale - SMW_STATUS_H / 2 * p.sy;
	return p;
}
/* the status's reserve box on the second screen: its item's top left and size, screen pixels */
static void drop_box(float* x, float* y, float* w, float* h) {
	StatusPlace p = status_place();
	*x = (float) (p.x + (SMW_STATUS_ITEM_X - p.srcX) * p.sx), *y = (float) (p.y + SMW_STATUS_ITEM_Y * p.sy);
	*w = 16.0f * p.sx, *h = 16.0f * p.sy;
}

/* The keys before the game gets them (game.c, each time round its loop) */
static uint32_t mw_keys(uint32_t keys) {
	bool press = (keys & K_SELECT) && !(dropKeys & K_SELECT);
	dropKeys = keys;
	if (!mw || hidden != 1) return keys;
	size_t wn = 0;
	const uint8_t* w = emu_memory(&emu, EMU_MEM_WRAM, &wn);
	if (!w || wn < 0x20000) return keys;
	int item = w[0x0DC2];
	if (press && !drop.state && mw_shown() && inLevel && game_screen() == 1 && item >= 1 && item <= 4 && w[0x0100] == 0x14 &&
	    !w[0x13D4] && !w[0x9D] && !w[0x71]) {
		/* (in a level, playing: not paused, nothing stopped, Mario not in an animation) */
		DropGeo d = drop_geo();
		float bx, by, bw, bh;
		drop_box(&bx, &by, &bw, &bh);
		drop = (Drop) { .state = 1, .item = item, .start = w[0x13], .last = w[0x13], .zeroT = -1, .y0 = drop_row(&d, by) };
		/* quick: the whole way in about 0.4 s on the Duo (some 145 of the game's pixels) */
		drop.T = SDL_clamp((int) lroundf((DROP_Y - 1 - drop.y0) / 6), 12, 40);
		smw_item_pixels(mw, item, dropPx), dropDirty = true;
		pageHash = 0; /* (the box empties as it leaves) */
		fprintf(stderr, "SMW-11: the item falls (%d frames, from row %.0f)\n", drop.T, drop.y0);
	}
	if (drop.state == 1) {
		keys &= ~(uint32_t) K_SELECT;
		if (drop.t + 1 >= drop.T) keys |= K_SELECT, drop.state = 2; /* (the next frame is the one: the game's item shows the frame after) */
	}
	return keys;
}

/* after the frames: where it is, and whether it's done */
static void drop_tick(const uint8_t* w, SmwState* now) {
	if (!drop.state) return;
	/* (the game's frame counter jumped: a state loaded or a rewind, the
	 * held press mustn't reach that game: the fall's off) */
	if ((uint8_t) (w[0x13] - drop.last) > 8) {
		drop.state = 0, pageHash = 0;
		return;
	}
	drop.last = w[0x13];
	drop.t = (uint8_t) (w[0x13] - drop.start);
	drop.flash = !(w[0x14] & 0x0C);
	bool playing = hidden == 1 && now->mode == 0x14 && !w[0x13D4] && game_screen() == 1;
	if (drop.state == 1 && (!playing || w[0x0DC2] != drop.item)) {
		/* the game dropped it itself (Mario hurt), stopped, or left: the press goes */
		drop.state = 0, pageHash = 0;
		return;
	}
	if (drop.state == 2) {
		if (!w[0x0DC2] && drop.zeroT < 0) drop.zeroT = drop.t;
		/* the game's own shows from the frame after it took it out of its box;
		 * if it didn't take it (the press came at a moment it doesn't drop), back in the box */
		if ((drop.zeroT >= 0 && drop.t > drop.zeroT) || drop.t > drop.T + 4 || now->mode != 0x14) {
			drop.state = 0, pageHash = 0;
			return;
		}
	}
	now->reserve = 0; /* (the page's box: empty while it falls) */
}

/* where it is on the top screen and the game's: false, not shown now */
static bool drop_place(DropGeo* d, float* row, float* topX, float* topY, float* topW, float* topH) {
	if (!drop.state || drop.flash || !mw_shown() || !inLevel) return false;
	*d = drop_geo();
	*row = drop_at((float) drop.t);
	float bx, by, bw, bh;
	drop_box(&bx, &by, &bw, &bh);
	/* from the box's place and size to the game's, over the first third of the way */
	float s = SDL_min(1.0f, drop.t / (drop.T * 0.3f));
	float gx = screens[list_screen()].rect.w / 2.0f + (d->img.x + DROP_X * d->kx - screens[game_screen()].rect.w / 2.0f) * d->ratio;
	*topX = bx + (gx - bx) * s;
	*topW = bw + (16 * d->kx * d->ratio - bw) * s;
	*topH = bh + (16 * d->k * d->ratio - bh) * s;
	*topY = drop_top_y(d, *row);
	return true;
}
static void drop_draw_top(int s) {
	DropGeo d;
	float row, x, y, ww, hh;
	if (!drop_place(&d, &row, &x, &y, &ww, &hh)) return;
	if (y >= screens[s].rect.h) return;
	texture(dropTex, 16, 16, SDL_BLENDMODE_BLEND, &dropDirty);
	upload(dropTex, dropPx, 16, &dropDirty);
	ui_image_part(s, dropTex, (SDL_Rect) { 0, 0, 16, 16 }, (SDL_Rect) { (int) lroundf(x), (int) lroundf(y), (int) lroundf(ww), (int) lroundf(hh) });
}
/* #135: the item RetroDS draws meets the game's own in its picture: both
 * from the same frame, so the game's screen shows the real one meanwhile */
static bool mw_ahead_hold(void) {
	return mw && drop.state != 0;
}
/* over the game's picture: only while its top part is there (the rows above the game's place) */
static void mw_draw_over_game(int s) {
	DropGeo d;
	float row, x, y, ww, hh;
	if (s != game_screen() || !drop_place(&d, &row, &x, &y, &ww, &hh)) return;
	int r = (int) lroundf(row);
	if (r <= -16) return;
	int skip = r < 0 ? -r : 0; /* (the item's rows still above the picture) */
	texture(dropTex, 16, 16, SDL_BLENDMODE_BLEND, &dropDirty);
	upload(dropTex, dropPx, 16, &dropDirty);
	/* (the picture's pixels as the game's picture has them: whole rows) */
	int x0 = d.img.x + (int) lroundf(DROP_X * d.kx), x1 = d.img.x + (int) lroundf((DROP_X + 16) * d.kx);
	int y0 = d.img.y + (int) lroundf((r + skip) * d.k), y1 = d.img.y + (int) lroundf((r + 16) * d.k);
	ui_image_part(s, dropTex, (SDL_Rect) { 0, skip, 16, 16 - skip }, (SDL_Rect) { x0, y0, x1 - x0, y1 - y0 });
}

static void mw_tick(void) {
	if (!mw) return;
	size_t wn = 0, vn = 0, sn = 0;
	const uint8_t* w = emu_memory(&emu, EMU_MEM_WRAM, &wn);
	const uint8_t* v = emu_memory(&emu, EMU_MEM_VRAM, &vn);
	if (!w || !v || wn < 0x20000 || vn < 0x10000) return;
	SmwState now;
	smw_state(mw, w, &now);
	/* (walking between two levels the game's top bar keeps the name of the
	 * one he left: so does the page) */
	if (now.overworld && !now.translevel && composed) now.translevel = st.translevel;
	/* SMW-3: the player goes into a level (mode $11 loads it and names it
	 * in $13BF, some frames in; $14 plays it: a state loaded in a level
	 * counts too) */
	if (now.mode >= 0x11 && now.mode <= 0x14) {
		int tl = w[0x13BF];
		if (tl > 0 && tl < SMW_ENTERED * 8 && !(entered[now.file][tl >> 3] & (0x80 >> (tl & 7)))) {
			entered[now.file][tl >> 3] |= (uint8_t) (0x80 >> (tl & 7));
			enteredDirty = true;
			record_save();
		}
	}
	/* SMW-10: the room loading ($17BB while mode $11 loads it; the second
	 * half of the rooms for the levels from $25 on) */
	if (now.mode == 0x11 && w[0x17BB]) room = w[0x17BB] | (w[0x13BF] >= 0x25 ? 0x100 : 0);
	else if (now.mode < 0x0F || now.mode > 0x14) room = -1;
	/* at the file select: a file the game shows as empty (never used, or
	 * erased) has nothing entered; checked all the while it's up (a file
	 * erased there, then started again, is a new game) */
	if (now.mode >= 0x07 && now.mode <= 0x0A) {
		const uint8_t* sram = emu_memory(&emu, EMU_MEM_SRAM, &sn);
		for (int f = 0; f < 3; ++f) {
			if (file_used(sram, sn, f)) continue;
			for (int i = 0; i < SMW_ENTERED; ++i) {
				if (entered[f][i]) entered[f][i] = 0, enteredDirty = true;
			}
		}
		record_save();
	}
	lastMode = now.mode;
	/* SMW-21: the game screen's status bar (its layer 3 above line 37, the
	 * item in its box at $78, 15) left out of the picture in a level, when
	 * the player asks and the second screen shows it; drawn everywhere else */
	int hide = cfg->smwHideStatus && now.mode == 0x14 && nScreens == 2;
	if (hide != hidden) hidden = hide, emu_hide(&emu, hide ? 37 : 0, hide ? 0x78 : -1, hide ? 0x0F : -1);
	if (nScreens != 2) return;
	drop_tick(w, &now);
	bool art = smw_art(mw, v, w);
	/* SMW-1: the collection page on the overworld, the level page in a
	 * level, and between the two (the fades, a level loading, a pipe) the
	 * page as it was; the logo elsewhere */
	bool was = shown;
	shown = art && (now.overworld || now.level || (was && now.mode >= 0x0B && now.mode <= 0x13));
	if (!shown) return;
	if (!now.overworld && !now.level) return; /* between: the page as it was */
	fit();
	if (!pagePx) return;
	if (now.level != inLevel) inLevel = now.level, composed = false, user = false, pageHash = 0;
	if (now.level) smw_set_room(mw, w, &now, room);
	SmwLook look = look_now();
	{
		/* (SMW-8: the level's Dragon Coins, more if more are taken than its
		 * rooms say: the ones up where Yoshi's Wings go aren't counted) */
		int coins = SDL_max(now.dragonTotal, now.dragon);
		if (coins != llay.coins) smw_level_layout(pageW, pageH, coins, &llay);
	}
	if (now.translevel != st.translevel && user && now.translevel != userLevel) user = false;
	/* the page is drawn again when anything it shows changes: the state
	 * (but where Mario is: he's a picture of his own), the choices, and in a
	 * level the background and the colours as the game has them now */
	SmwState h = now;
	h.x = h.y = 0;
	if (now.translevel != st.translevel) tapLevel = 0; /* (Mario moved: his level's name again) */
	if (tapLevel && frameCount >= tapUntil) tapLevel = 0;
	uint32_t hsh = fnv(2166136261u, &h, sizeof h);
	hsh = fnv(hsh, &tapLevel, sizeof tapLevel);
	hsh = fnv(hsh, &look, sizeof look);
	hsh = fnv(hsh, &llay, sizeof llay);
	SmwRow r[SMW_TILES + 8];
	int n = 0;
	if (inLevel) {
		hsh = fnv(hsh, w + 0x0701, 0x202); /* (the coins' and posts' colours) */
	} else {
		n = smw_rows(mw, w, entered[now.file], r, SMW_TILES + 8);
		hsh = fnv(hsh, r, (size_t) n * sizeof *r);
		hsh = fnv(hsh, w + 0x0701, 0x202);
		hsh = fnv(hsh, w + 0xC800, 0x800); /* (a castle ruined, a palace pressed) */
	}
	st = now;
	if (hsh != pageHash || !composed) {
		pageHash = hsh;
		if (inLevel) {
			smw_draw_level(mw, &llay, &st, &look, v, w, pagePx);
		} else {
			SmwState named = st;
			if (tapLevel && frameCount < tapUntil) named.translevel = tapLevel;
			smw_draw_page(mw, pageW, pageH, &named, &look, v, w, pagePx);
			memcpy(rows, r, (size_t) n * sizeof *r);
			nRows = n;
			smw_draw_maps(mw, rows, nRows, &st, &look, v, w, pageW, view_h(), NULL, &maps);
			if (maps.h > mapsCap) {
				free(mapsPx);
				mapsPx = malloc((size_t) pageW * (size_t) maps.h * 4);
				mapsCap = mapsPx ? maps.h : 0;
				ui_free_image(mapsTex);
			}
			if (mapsPx) smw_draw_maps(mw, rows, nRows, &st, &look, v, w, pageW, view_h(), mapsPx, &maps);
			mapsDirty = true;
		}
		pageDirty = true;
	}
	/* SMW-20: the level's own background, drawn again when the game changes
	 * it or its colours, placed each frame where the game's camera has it */
	bgShown = inLevel && look.back == SMW_BACK_GAME;
	if (bgShown) {
		if (!bgPx) bgPx = malloc((size_t) SMW_BG * SMW_BG * 4), bgHash = 0;
		uint32_t bh = fnv(fnv(fnv(2166136261u, v + 0x6000, 0x2000), w + 0x0701, 0x202), w + 0x0D9B, 1);
		if (bgPx && bh != bgHash) {
			bgHash = bh;
			smw_draw_background(mw, v, w, bgPx);
			bgDirty = true;
		}
		smw_background_place(w, pageW, pageH, &bgU, &bgV);
	}
	/* Mario as the game draws him now: on his level, or on the strip */
	uint32_t m[16 * 32];
	smw_draw_mario(mw, v, w, m);
	if (!composed || memcmp(m, marioPx, sizeof m)) memcpy(marioPx, m, sizeof m), marioDirty = true;
	if (inLevel) {
		static uint32_t sp[SMW_STATUS_W * SMW_STATUS_H];
		smw_draw_status(mw, &st, &look, v, w, sp);
		if (memcmp(sp, statusPx, sizeof sp)) memcpy(statusPx, sp, sizeof sp), statusDirty = true;
		static uint32_t pl[SMW_PLAYER * SMW_PLAYER];
		int low = smw_draw_player(mw, v, w, pl);
		/* SMW-10: on the strip he walks and stands, no jumps: in the air
		 * ($72, not swimming: $75) his last picture on the ground stays,
		 * turned as he turns ($76) */
		static uint32_t ground[SMW_PLAYER * SMW_PLAYER];
		static int groundLow = -1, groundFace;
		if (room != groundRoom) groundLow = -1, groundRoom = room;
		bool air = w[0x72] && !w[0x75];
		if (!air && low >= 0) {
			memcpy(ground, pl, sizeof pl), groundLow = low, groundFace = w[0x76];
		} else if (air && groundLow >= 0) {
			bool turn = w[0x76] != groundFace;
			for (int y = 0; y < SMW_PLAYER; ++y)
				for (int x = 0; x < SMW_PLAYER; ++x) pl[y * SMW_PLAYER + x] = ground[y * SMW_PLAYER + (turn ? SMW_PLAYER - 1 - x : x)];
			low = groundLow;
		}
		if (memcmp(pl, playerPx, sizeof pl)) memcpy(playerPx, pl, sizeof pl), playerDirty = true;
		if (low < 0 || !smw_strip_mario(&llay, &st, &marioX, &marioY)) marioX = marioY = -1;
		else marioY += SMW_PLAYER - 1 - low; /* (his feet, or Yoshi's, on the line) */
	} else {
		marioX = maps.marioX, marioY = maps.marioY, marioK = SDL_max(1, maps.marioK);
	}
	if (!composed) {
		scroll = target = rest();
		for (int d = 0; d < 2; ++d) smw_draw_arrow(mw, arrowPx[d], d == 0), arrowDirty[d] = true;
	}
	composed = true;
	if (!user && !drag) target = rest();
}

/* SMW-7: a drag scrolls the maps, at the screen's own rate; they stay
 * where they were dragged until Mario stands on another level. A tap on a
 * level shows its name in the tab. */
static bool tapOk;
static int tapX0, tapY0;
static int mw_touch(const Pointer* p) {
	if (!mw_shown()) return 0;
	int s = list_screen();
	if (p->screen != s && !(drag && p->kind != 1)) return 0;
	if (p->kind == 1) {
		drag = true;
		dragY0 = p->y, dragScroll0 = scroll;
		tapOk = true, tapX0 = p->x, tapY0 = p->y;
	} else if (drag && (p->kind == 3 || p->kind == 2)) {
		if (!inLevel) {
			float to = dragScroll0 - (float) (p->y - dragY0) / (float) scale;
			scroll = SDL_clamp(to, 0.0f, max_scroll());
			if (abs(p->y - dragY0) > scale * 2) user = true, userLevel = st.translevel, target = scroll;
		}
		if (abs(p->y - tapY0) > scale * 4 || abs(p->x - tapX0) > scale * 4) tapOk = false;
		if (p->kind == 2) {
			drag = false;
			/* SMW-7: a scroll comes to rest on the world nearest, framed */
			if (!inLevel && !tapOk && maps.nRows) {
				int best = 0;
				float bd = -1;
				for (int i = 0; i < maps.nRows; ++i) {
					float d = fabsf(frame(maps.rowTop[i], maps.rowH[i]) - scroll);
					if (bd < 0 || d < bd) bd = d, best = i;
				}
				target = SDL_min(frame(maps.rowTop[best], maps.rowH[best]), max_scroll());
				user = true, userLevel = st.translevel;
			}
			/* SMW-7: a tap on a level shows its name in the tab; on an arrow,
			 * the next world that way */
			if (tapOk && !inLevel) {
				SDL_Rect r = screens[s].rect;
				int ox = (r.w - pageW * scale) / 2, oy = (r.h - pageH * scale) / 2;
				int px = (p->x - ox) / scale, py = (p->y - oy) / scale, at = world_at();
				for (int d = 0; d < 2 && at >= 0; ++d) {
					SDL_Rect a = arrow_rect(d);
					int to = d == 0 ? at + 1 : at - 1;
					if (px < a.x - 4 || px >= a.x + a.w + 4 || py < a.y - 4 || py >= a.y + a.h + 4 || to < 0 || to >= maps.nRows) continue;
					target = SDL_min(frame(maps.rowTop[to], maps.rowH[to]), max_scroll());
					user = true, userLevel = st.translevel;
					return 1;
				}
				int mx = (p->x - ox) / scale, my = (p->y - oy) / scale - SMW_MAPS_Y + (int) lroundf(scroll);
				for (int i = 0; i < maps.nNodes; ++i) {
					const SmwNode* nd = &maps.node[i];
					if (abs(mx - nd->x) <= nd->r && abs(my - nd->y) <= nd->r + 4) {
						tapLevel = nd->translevel, tapUntil = frameCount + 180, pageHash = 0;
						break;
					}
				}
			}
		}
	}
	return 1;
}

static void texture(SDL_Texture** t, int w, int h, SDL_BlendMode blend, bool* dirty) {
	for (int i = 0; i < nViews; ++i) {
		if (t[i]) continue;
		t[i] = SDL_CreateTexture(views[i].ren, SDL_PIXELFORMAT_ABGR8888, SDL_TEXTUREACCESS_STREAMING, w, h);
		if (!t[i]) continue;
		SDL_SetTextureBlendMode(t[i], blend);
		SDL_SetTextureScaleMode(t[i], SDL_ScaleModeNearest);
		*dirty = true;
	}
}
static void upload(SDL_Texture** t, const uint32_t* px, int w, bool* dirty) {
	if (!*dirty) return;
	for (int i = 0; i < nViews; ++i) {
		if (t[i]) ui_update_texture(t[i], px, w * 4);
	}
	*dirty = false;
}

static void draw_mw(int s) {
	if (!pagePx || !composed) return;
	SDL_Rect r = screens[s].rect;
	/* the maps glide to where they rest */
	Uint64 nowT = ui_clock();
	float dt = stepT ? (float) ((double) (nowT - stepT) / SDL_GetPerformanceFrequency()) : 0;
	stepT = nowT;
	if (!drag) {
		target = SDL_clamp(target, 0.0f, max_scroll());
		float k = 1 - expf(-SDL_min(dt, 0.1f) / 0.09f);
		scroll += (target - scroll) * k;
		if (fabsf(target - scroll) < 0.05f) scroll = target;
	}
	if (pageTexW != pageW || pageTexH != pageH) ui_free_image(pageTex), pageTexW = pageW, pageTexH = pageH;
	if (mapsTexW != pageW || mapsTexH != mapsCap) ui_free_image(mapsTex), mapsTexW = pageW, mapsTexH = mapsCap;
	texture(pageTex, pageW, pageH, SDL_BLENDMODE_BLEND, &pageDirty);
	if (bgShown && bgPx) texture(bgTex, SMW_BG, SMW_BG, SDL_BLENDMODE_NONE, &bgDirty);
	if (mapsCap) texture(mapsTex, pageW, mapsCap, SDL_BLENDMODE_BLEND, &mapsDirty);
	texture(marioTex, 16, 32, SDL_BLENDMODE_BLEND, &marioDirty);
	upload(pageTex, pagePx, pageW, &pageDirty);
	if (bgShown && bgPx) upload(bgTex, bgPx, SMW_BG, &bgDirty);
	if (mapsCap && mapsPx) upload(mapsTex, mapsPx, pageW, &mapsDirty);
	upload(marioTex, marioPx, 16, &marioDirty);
	int ox = (r.w - pageW * scale) / 2, oy = (r.h - pageH * scale) / 2;
	if (bgShown && bgPx) {
		/* the background round and round: up to four pieces cover the page */
		for (int y = 0; y < pageH;) {
			int v = (bgV + y) % SMW_BG, h = SDL_min(pageH - y, SMW_BG - v);
			for (int x = 0; x < pageW;) {
				int u = (bgU + x) % SMW_BG, w = SDL_min(pageW - x, SMW_BG - u);
				ui_image_part(s, bgTex, (SDL_Rect) { u, v, w, h }, (SDL_Rect) { ox + x * scale, oy + y * scale, w * scale, h * scale });
				x += w;
			}
			y += h;
		}
	}
	ui_image_part(s, pageTex, (SDL_Rect) { 0, 0, pageW, pageH }, (SDL_Rect) { ox, oy, pageW * scale, pageH * scale });
	if (inLevel) {
		if (marioX >= 0) {
			texture(playerTex, SMW_PLAYER, SMW_PLAYER, SDL_BLENDMODE_BLEND, &playerDirty);
			upload(playerTex, playerPx, SMW_PLAYER, &playerDirty);
			ui_image_part(s, playerTex, (SDL_Rect) { 0, 0, SMW_PLAYER, SMW_PLAYER }, (SDL_Rect) { ox + marioX * scale, oy + marioY * scale, SMW_PLAYER * scale, SMW_PLAYER * scale });
		}
		StatusPlace sp = status_place();
		texture(statusTex, SMW_STATUS_W, SMW_STATUS_H, SDL_BLENDMODE_BLEND, &statusDirty);
		upload(statusTex, statusPx, SMW_STATUS_W, &statusDirty);
		ui_image_part(s, statusTex, (SDL_Rect) { sp.srcX, 0, SMW_STATUS_W - sp.srcX, SMW_STATUS_H },
		              (SDL_Rect) { sp.x, sp.y, (SMW_STATUS_W - sp.srcX) * sp.sx, SMW_STATUS_H * sp.sy });
		drop_draw_top(s);
		return;
	}
	if (!mapsCap) return;
	/* the maps under the tabs, moved by screen pixels; Mario on his level with them */
	int off = (int) lroundf(scroll * (float) scale), wy = oy + SMW_MAPS_Y * scale;
	SDL_Rect clip = { r.x + ox, r.y + wy, pageW * scale, view_h() * scale };
	ui_clip(s, &clip);
	ui_image_part(s, mapsTex, (SDL_Rect) { 0, 0, pageW, maps.h }, (SDL_Rect) { ox, wy - off, pageW * scale, maps.h * scale });
	if (marioX >= 0)
		ui_image_part(s, marioTex, (SDL_Rect) { 0, 0, 16, 32 }, (SDL_Rect) { ox + marioX * scale, wy - off + marioY * scale, 16 * scale * marioK, 32 * scale * marioK });
	ui_clip(s, NULL);
	/* SMW-7: another world below, or above: the arrow at the screen's right,
	 * twice its size, blinking as the game's menu cursor does; a tap on it
	 * goes there (mw_touch) */
	int at = world_at();
	bool more[2] = { at >= 0 && at < maps.nRows - 1, at > 0 };
	if (frameCount & 0x18) {
		for (int d = 0; d < 2; ++d) {
			if (!more[d]) continue;
			texture(arrowTex[d], 16, 16, SDL_BLENDMODE_BLEND, &arrowDirty[d]);
			upload(arrowTex[d], arrowPx[d], 16, &arrowDirty[d]);
			SDL_Rect a = arrow_rect(d);
			ui_image_part(s, arrowTex[d], (SDL_Rect) { 0, 0, 16, 16 }, (SDL_Rect) { ox + a.x * scale, oy + a.y * scale, a.w * scale, a.h * scale });
		}
	}
}

/* ---- the module (modules.h) */

/* the second screen: its page, on black (SMW-2: the page fills the screen;
 * the few pixels a whole scale leaves at its edges, black); else the logo (SMW-13) */
static bool mw_draw(int s) {
	if (!mw_shown()) return false;
	ui_fill(s, (SDL_Rect) { 0, 0, screens[s].rect.w, screens[s].rect.h }, (SDL_Color) { 0, 0, 0, 255 });
	draw_mw(s);
	if (SHADER_ON) ui_shader_over(s, (SDL_Rect) { 0, (screens[s].rect.h - pageH * scale) / 2, screens[s].rect.w, pageH * scale }, pageH);
	return true;
}

/* SMW-11: the item over the game's picture's top (a cover: not with covers off) */
static void mw_over_game(int s, SDL_Rect img, bool covers) {
	(void) img;
	if (covers) mw_draw_over_game(s);
}

static void mw_state_load(const uint8_t* b, size_t n, bool replay) {
	(void) replay;
	uint32_t sz;
	const uint8_t* d;
	if ((d = blob_find(b, n, "SMWE", &sz))) mw_state_restore(d, sz);
}

/* SMW-20: the second screen's settings changed: drawn again */
static void mw_setting_changed(const char* key) {
	if (!strncmp(key, "smw_", 4)) mw_settings_changed();
}

/* SMW-13: SUPER MARIO WORLD from the title screen (frame 600 from
 * power-on), cut out of the title's sky and hills by its dark outlines (the
 * title sets its layers on the hardware, so they can't be switched off from
 * the game's memory), on black */
static const LogoSteps smwLogo = { .wait = 600, .minX = 22, .minY = 37, .maxX = 233, .maxY = 105, .rev = 3, .cutOut = true, .trimBlack = true };

/* Super Mario World (docs/games/super-mario-world.md): the collection page
 * on the overworld and the level page, drawn by RetroDS (src/smw.c); the
 * logo elsewhere (SMW-13) */
static const char* const smwSettings[] = { "smw_backdrop", "smw_panels", "smw_run_meter", "smw_hide_status", NULL }; /* SMW-20 */
const GameModule smwModule = {
	.sys = SYS_SNES,
	.ids = { "B19ED489" }, /* USA */
	.name = "Super Mario World",
	.title = "Super Mario World",
	.helpTitle = "Super Mario World",
	.help = N_("On the overworld, your exits and each world's paths as you find them; in a level, how far you've got, this visit's Dragon Coins, the run meter and the status bar."),
	.secondScreen = true,
	.logoScreen = true,
	.settings = smwSettings,
	.settingsOwn = true,
	.logo = &smwLogo,
	.open = mw_open,
	.close = mw_free, /* (saves which levels were entered) */
	.textures = mw_textures,
	.keys = mw_keys, /* SMW-11: Select waits while the item falls */
	.tick = mw_tick,
	.draw = mw_draw,
	.draw_over_game = mw_over_game,
	.touch = mw_touch, /* SMW-7: a drag scrolls the maps */
	.ahead_hold = mw_ahead_hold,
	.state_save = mw_state_block,
	.state_load = mw_state_load,
	.setting_changed = mw_setting_changed,
};
