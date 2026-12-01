/* Super Mario World's second screen in a play session (SMW-1 to 9, 16,
 * docs/games/super-mario-world.md): on the overworld, the collection
 * page: the list of the levels entered with their exits, in the game's
 * overworld border; in a level, the level page: the status bar's pieces,
 * the reserve box (a tap presses the game's Select: SMW-9), the list
 * beside it; src/smw.c reads the game and draws the pieces.
 * Nothing is written to the game. RetroDS's one record of its own, which
 * levels the player went into (SMW-3), is kept here: beside the battery
 * save and in save states, never in the save. */
#include "game_screens.h"
#include "smw.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

Smw* mw;
static bool shown;         /* the collection page is up (else the logo, SMW-13) */
static SmwState st;
static SmwRow rows[SMW_TILES + 8];
static int nRows;
static int curRow;         /* the row of the level Mario stands on (-1: not listed) */
static SmwLayout lay;
static SmwLevelLayout llay;
static bool inLevel;       /* the page up is the level page (SMW-8) */
static uint32_t levelHash; /* what the level page was drawn from */
static bool pendingDrop;   /* SMW-9: a tap on the reserve box, for the next frame's keys */
static bool tapOk;
static int tapX0, tapY0;
static int scale;          /* screen pixels to one of the game's */
static uint32_t *pagePx, *rowsPx;
static int rowsCap;
static uint32_t marioPx[16 * 32], cursorPx[64];
static int marioX, marioY;
static SDL_Texture *pageTex[2], *rowsTex[2], *marioTex[2], *curTex[2];
static int pageTexW, pageTexH, rowsTexH;
static bool pageDirty, rowsDirty, marioDirty, curDirty;
static bool composed;

/* SMW-3: the levels RetroDS saw the player go into, a bit a translevel,
 * for each of the game's three files */
#define MAGIC "SMW1"
static uint8_t entered[3][SMW_ENTERED];
static bool enteredDirty;
static int lastMode = -1;

/* SMW-7: the list's place, in the game's pixels down its rows */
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

void mw_state_block(Blob* b) {
	if (mw) blob_section(b, "SMWE", entered, sizeof entered);
}
/* a state brings the levels entered when it was made; what's been entered
 * since stays entered */
void mw_state_restore(const uint8_t* d, uint32_t n) {
	if (!mw || n != sizeof entered) return;
	for (size_t i = 0; i < sizeof entered; ++i) {
		uint8_t v = (uint8_t) (((uint8_t*) entered)[i] | d[i]);
		if (v != ((uint8_t*) entered)[i]) ((uint8_t*) entered)[i] = v, enteredDirty = true;
	}
}

void mw_open(const char* rom) {
	mw_free();
	if (!smw_is(emu.gameCode)) return;
	size_t n = 0;
	uint8_t* data = emu_rom_read_played(rom, &n, NULL, NULL, NULL);
	mw = data ? smw_new(data, n) : NULL;
	free(data);
	if (!mw) {
		fprintf(stderr, "Super Mario World: the ROM's tables aren't where they should be: the logo only\n");
		return;
	}
	record_load();
	fprintf(stderr, "second screen: drawn by RetroDS (Super Mario World's collection page)\n");
}

void mw_free(void) {
	if (mw) record_save();
	ui_free_image(pageTex);
	ui_free_image(rowsTex);
	ui_free_image(marioTex);
	ui_free_image(curTex);
	free(pagePx);
	free(rowsPx);
	pagePx = rowsPx = NULL;
	rowsCap = 0;
	smw_free(mw);
	mw = NULL;
	shown = composed = user = drag = inLevel = pendingDrop = false;
	levelHash = 0;
	nRows = 0, curRow = -1;
	scroll = target = 0;
	lastMode = -1;
	stepT = 0;
	enteredDirty = false;
}

void mw_textures(void) {
	ui_free_image(pageTex);
	ui_free_image(rowsTex);
	ui_free_image(marioTex);
	ui_free_image(curTex);
	pageDirty = rowsDirty = marioDirty = curDirty = composed;
}

bool mw_shown(void) {
	return mw && shown && composed && nScreens == 2;
}

/* the page's size for the second screen: the game's pixels at the game
 * screen's own size (SMW-2), whole screen pixels each */
static void fit(void) {
	SDL_Rect g = ui_image_rect(game_screen(), picW, picH, cfg->scale);
	SDL_Rect r = screens[list_screen()].rect;
	int gk = picW > 0 ? (g.w + picW / 2) / picW : 1, k = 0;
	if (gk < 1) gk = 1;
	/* whichever screen the list is on (the game can be on either): the
	 * game's own size if two columns fit there, else the biggest smaller
	 * one they fit at, down to half the game's; else one column, as big as
	 * it fits. On the Duo: 4 on the top screen, 3 on the bottom one. */
	for (int t = gk; t >= 1 && t * 2 >= gk && !k; --t) {
		if (r.w / t >= SMW_TWO_COLS_W && r.h / t >= 200) k = t;
	}
	for (int t = gk; t >= 1 && !k; --t) {
		if (r.w / t >= SMW_ONE_COL_W && r.h / t >= 200) k = t;
	}
	if (!k) k = 1;
	int w = r.w / k, h = r.h / k;
	if (k == scale && w == lay.w && h == lay.h && pagePx) return;
	scale = k;
	smw_layout(w, h, &lay);
	smw_level_layout(w, h, &llay);
	free(pagePx);
	pagePx = malloc((size_t) w * (size_t) h * 4);
	ui_free_image(pageTex);
	composed = false;
}

static int capacity(void) {
	return inLevel ? llay.rowsShown : lay.cols * lay.rowsShown;
}
static float max_scroll(void) {
	int over = nRows - capacity();
	return over > 0 ? (float) (over * SMW_ROW_H) : 0;
}
/* where the list rests: the highlighted level's row in view, a little down
 * from the top (SMW-7) */
static float rest(void) {
	if (curRow < 0 || nRows <= capacity()) return 0;
	float t = (float) ((curRow - 3) * SMW_ROW_H);
	return SDL_clamp(t, 0.0f, max_scroll());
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

/* once a frame, after the game's: read it, and redraw what changed */
void mw_tick(void) {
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
	/* at the file select: a file the game shows as empty (never used, or
	 * erased) has nothing entered */
	if ((now.mode == 0x08 || now.mode == 0x0A) && lastMode != now.mode) {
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
	if (nScreens != 2) return;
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
	if (now.level != inLevel) inLevel = now.level, composed = false, user = false;
	SmwRow r[SMW_TILES + 8];
	int n = smw_rows(mw, w, entered[now.file], r, SMW_TILES + 8);
	const SmwLevel* ls;
	smw_levels(mw, &ls);
	bool rowsChanged = !composed || n != nRows || memcmp(r, rows, (size_t) n * sizeof *r);
	bool pageChanged = !composed || now.lives != st.lives || now.translevel != st.translevel || now.exits != st.exits ||
	                   memcmp(now.switches, st.switches, sizeof now.switches);
	if (inLevel) {
		/* the level page is the status bar's pieces as the game has them on
		 * screen: drawn again when they, their colours or the state change */
		uint32_t hsh = 2166136261u;
		for (int i = 0; i < 32 * 4 * 2; ++i) hsh = (hsh ^ v[0xA000 + 64 + i]) * 16777619u;
		for (int i = 0; i < 64; ++i) hsh = (hsh ^ w[0x0703 + i]) * 16777619u;
		hsh = (hsh ^ (uint32_t) (now.reserve | now.secretFound << 8 | now.translevel << 16)) * 16777619u;
		if (hsh != levelHash) levelHash = hsh, pageChanged = true;
	}
	if (now.translevel != st.translevel || !composed) {
		if (user && now.translevel != userLevel) user = false;
	}
	st = now;
	if (rowsChanged) {
		memcpy(rows, r, (size_t) n * sizeof *r);
		nRows = n;
		int need = (n ? n : 1) * SMW_ROW_H;
		if (need > rowsCap) {
			free(rowsPx);
			rowsPx = malloc((size_t) SMW_COL_W * (size_t) need * 4);
			rowsCap = rowsPx ? need : 0;
			ui_free_image(rowsTex);
		}
		if (rowsPx) smw_draw_rows(mw, rows, n, rowsPx);
		rowsDirty = true;
	}
	curRow = -1;
	for (int i = 0; i < nRows; ++i) {
		if (rows[i].level >= 0 && ls[rows[i].level].translevel == st.translevel) curRow = i;
	}
	if (pageChanged) {
		if (inLevel) smw_draw_level(mw, &llay, &st, v, w, pagePx);
		else smw_draw_page(mw, &lay, &st, pagePx);
		pageDirty = true;
	}
	uint32_t m[16 * 32];
	smw_draw_mario(mw, v, w, m, &marioX, &marioY);
	if (!composed || memcmp(m, marioPx, sizeof m)) memcpy(marioPx, m, sizeof m), marioDirty = true;
	if (!composed) {
		smw_draw_cursor(mw, cursorPx);
		curDirty = true;
		scroll = target = rest();
	}
	composed = true;
	if (!user && !drag) target = rest();
}

/* SMW-7: a drag scrolls the list, at the screen's own rate; it stays where
 * it was dragged until Mario stands on another level */
int mw_touch(const Pointer* p) {
	if (!mw_shown()) return 0;
	int s = list_screen();
	if (p->screen != s && !(drag && p->kind != 1)) return 0;
	if (p->kind == 1) {
		drag = true;
		dragY0 = p->y, dragScroll0 = scroll;
		tapOk = true, tapX0 = p->x, tapY0 = p->y;
	} else if (drag && (p->kind == 3 || p->kind == 2)) {
		float to = dragScroll0 - (float) (p->y - dragY0) / (float) scale;
		scroll = SDL_clamp(to, 0.0f, max_scroll());
		if (abs(p->y - dragY0) > scale * 2) user = true, userLevel = st.translevel, target = scroll;
		if (abs(p->y - tapY0) > scale * 4 || abs(p->x - tapX0) > scale * 4) tapOk = false;
		if (p->kind == 2) {
			drag = false;
			/* SMW-9: a tap on the reserve box's band drops the item */
			if (tapOk && inLevel) {
				SDL_Rect r = screens[s].rect;
				int px = (p->x - (r.w - llay.w * scale) / 2) / scale, py = (p->y - (r.h - llay.h * scale) / 2) / scale;
				if (px >= llay.tapX && px < llay.tapX + llay.tapW && py >= llay.tapY && py < llay.tapY + llay.tapH) pendingDrop = true;
			}
		}
	}
	return 1;
}

/* SMW-9: the game's keys, with Select pressed for the frame after a tap
 * on the reserve box, where Select would drop the item (in a level, not
 * paused, no message, an item in the box). Nothing is written. */
uint32_t mw_keys(uint32_t keys) {
	if (!mw || !pendingDrop) return keys;
	pendingDrop = false;
	if (smw_can_drop(&st) && inLevel && shown) keys |= K_SELECT;
	return keys;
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

void draw_mw(int s) {
	if (!pagePx || !composed) return;
	SDL_Rect r = screens[s].rect;
	/* the list glides to where it rests */
	Uint64 nowT = SDL_GetPerformanceCounter();
	float dt = stepT ? (float) ((double) (nowT - stepT) / SDL_GetPerformanceFrequency()) : 0;
	stepT = nowT;
	if (!drag) {
		target = SDL_clamp(target, 0.0f, max_scroll());
		float k = 1 - expf(-SDL_min(dt, 0.1f) / 0.09f);
		scroll += (target - scroll) * k;
		if (fabsf(target - scroll) < 0.05f) scroll = target;
	}
	if (pageTexW != lay.w || pageTexH != lay.h) ui_free_image(pageTex), pageTexW = lay.w, pageTexH = lay.h;
	if (rowsTexH != rowsCap) ui_free_image(rowsTex), rowsTexH = rowsCap;
	texture(pageTex, lay.w, lay.h, SDL_BLENDMODE_NONE, &pageDirty);
	if (rowsCap) texture(rowsTex, SMW_COL_W, rowsCap, SDL_BLENDMODE_BLEND, &rowsDirty);
	texture(marioTex, 16, 32, SDL_BLENDMODE_BLEND, &marioDirty);
	texture(curTex, 8, 8, SDL_BLENDMODE_BLEND, &curDirty);
	upload(pageTex, pagePx, lay.w, &pageDirty);
	if (rowsCap && rowsPx) upload(rowsTex, rowsPx, SMW_COL_W, &rowsDirty);
	upload(marioTex, marioPx, 16, &marioDirty);
	upload(curTex, cursorPx, 8, &curDirty);
	/* the page, centred: what's left of the screen at its edges is the
	 * pattern's plain colour (filled by the caller) */
	int ox = (r.w - lay.w * scale) / 2, oy = (r.h - lay.h * scale) / 2;
	ui_image_part(s, pageTex, (SDL_Rect) { 0, 0, lay.w, lay.h }, (SDL_Rect) { ox, oy, lay.w * scale, lay.h * scale });
	ui_image_part(s, marioTex, (SDL_Rect) { 0, 0, 16, 32 },
	              (SDL_Rect) { ox + marioX * scale, oy + marioY * scale, 16 * scale, 32 * scale });
	if (!nRows || !rowsCap) return;
	/* the list: one strip of rows seen through each column's window, the
	 * second column carrying on where the first ends; moved by screen pixels */
	int nCols = inLevel ? (llay.hasList ? 1 : 0) : lay.cols;
	int visH = (inLevel ? llay.rowsShown : lay.rowsShown) * SMW_ROW_H;
	int off = (int) lroundf(scroll * (float) scale); /* screen pixels */
	bool blink = (frameCount & 0x18) != 0;            /* the cursor, as the game's menu cursor blinks */
	for (int c = 0; c < nCols; ++c) {
		int wx = ox + (inLevel ? llay.listX : lay.listX[c]) * scale, wy = oy + (inLevel ? llay.listY : lay.listY) * scale;
		SDL_Rect clip = { r.x + wx, r.y + wy, SMW_COL_W * scale, visH * scale };
		ui_clip(s, &clip);
		int top = wy - off - c * visH * scale; /* the strip's top on the screen, for this window */
		ui_image_part(s, rowsTex, (SDL_Rect) { 0, 0, SMW_COL_W, nRows * SMW_ROW_H },
		              (SDL_Rect) { wx, top, SMW_COL_W * scale, nRows * SMW_ROW_H * scale });
		if (curRow >= 0 && blink)
			ui_image_part(s, curTex, (SDL_Rect) { 0, 0, 8, 8 }, (SDL_Rect) { wx, top + (curRow * SMW_ROW_H + 4) * scale, 8 * scale, 8 * scale });
		ui_clip(s, NULL);
	}
}
