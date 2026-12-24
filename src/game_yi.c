/* Super Mario World 2: Yoshi's Island's second screen in a play session
 * (docs/games/yoshis-island.md, YI-1 to 11): on the world map the
 * overworld page, in a level the level page, elsewhere the logo. The art
 * is made on a hidden core copy on a thread of its own (YI-7): the glyph
 * sheet once per ROM, the player's world panels whenever the file's save
 * changes; both kept as pictures. RetroDS's own record, each level's best
 * run (YI-10), is kept here: beside the battery save and in save states,
 * never in the save. Nothing is written to the game. */
#include "game_screens.h"
#include "yi.h"
#include "i18n.h"
#ifdef __ANDROID__
#include "android.h"
#endif

#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/resource.h>
#include <sys/stat.h>
#include <sys/syscall.h>
#include <unistd.h>

#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wall"
#pragma GCC diagnostic ignored "-Wextra"
#include "stb_image.h"
#include "stb_image_write.h"
#pragma GCC diagnostic pop

static bool yiOn;         /* the game is Yoshi's Island (its module is open) */
static void yi_close(void);
static void yi_tick(void);
static bool yi_pause_cover(void);
static Yi* yi;            /* the pieces, once the glyph sheet is made */
static Yi* chalkYi;       /* YI-24: the chalk alone, from the run's first pictures, till then */
static uint32_t* doneChalk; /* the run's first pictures, for the game's thread to take */
static int loadTick;      /* YI-24: frames of "Loading . . ." so far */
static char rom_[1024], glyphPath[1100], panelPath[1100], recordPath[1100], tmpDir[1100];

static YiState st;
static YiFile file;
static bool haveFile;
static YiView view;
static int viewWorldGame = -1, viewCursorGame = -1; /* what the game showed when the player last chose */
static bool userWorld, userCard;

/* the page */
static uint32_t* pagePx;
static int pageW, pageH;
static uint32_t pageHash;
static SDL_Texture* pageTex[2];
static bool pageDirty;
static YiHits hits;
static bool pageLevel; /* the page up is the level page */
/* YI-17: the top screen around a level's start and a death, as the game screen */
enum { TOP_PAGE, TOP_BLACK, TOP_WIPE, TOP_LOGO, TOP_KID, TOP_MASK };
static int topMode;
static uint8_t wipeL[YI_FH], wipeR[YI_FH];
static int fbH = YI_FH;
static bool keyBlack;   /* YI-21: the boss key's wipe has closed */
/* YI-21: the game's window shape (the Super FX draws it; HDMA channel 5,
 * indirect from $7E5B18, 4 bytes a line: window 1 left, right, window 2
 * left, right), as the picture shown used it: the table in RAM is the
 * next frame's, so the one from the frame before; its line 0 is the
 * picture's line 8 */
#define WIN_LINES 224
static uint8_t winNow[WIN_LINES][4], winShown[WIN_LINES][4];
static int winNowN, winShownN;
static uint8_t maskRow[YI_FH][6]; /* each picture line's black: up to 3 spans, start and end (end 0: none) */
static int bright = 15; /* the game's brightness ($7E0200: 0 to 15, 0 in forced blank) */
static bool dimPage;    /* the page as bright as the game (its fades) */
static bool codesOn;   /* YI-18: the codes given to the core */
/* YI-15: a tapped level reached with the game's own D-pad, a press at a
 * time (the game moves its cursor, Yoshi and the map's scroll itself) */
static int walkTo = -1;  /* the slot (-1: none) */
static int walkWorld = -1; /* YI-20: the world tapped, reached by the game's own tabs (-1: none) */
static int tabHover;     /* $7E1117: the game's cursor on its world tabs (the world x 2 + 2; 0: on the levels) */
static int walkSteps;    /* presses so far */
static int walkHold;     /* frames left of the press */
static int walkGap;      /* frames left before the next is chosen */
static uint32_t walkKey;
/* YI-23: a tapped item used with the game's own buttons: START (if not
 * paused), LEFT or RIGHT to it, A; a press at a time, as YI-15 */
static int itemTo = -1;   /* its place in the game's list (-1: none) */
static int itemWant;      /* the item that was there */
static bool itemStart;    /* START pressed for it */
static bool itemPaused;   /* the game's pause screen was up for it */
static int itemSteps, itemTicks, itemWait, itemHold, itemGap;
static uint32_t itemKey;
static bool itemOff;      /* $7E0B48: the game has items off here */
static bool msgUp;        /* $7E0D0F: a message up (START closes it) */
static uint8_t mapTiles[12]; /* $7E030F: the world's tiles as the game moves its cursor over them (low nibble 0: none) */
static int mapBusy;          /* $7E1118: the map doing something of its own (0: waiting on the player) */
/* YI-19: the retry cutscene's Toadies carrying Baby Mario off, on up the
 * top screen: their pictures from the game's (on black, nothing else in
 * it) while they're all on it, the game's loop of them, where they are */
#define KID_MAX 48  /* pictures kept (the loop is 24) */
#define KID_W 128
#define KID_H 112
typedef struct {
	int x, y, w, h; /* in the game's picture */
	uint32_t px[KID_W * KID_H];
} KidPic;
static KidPic* kidPics;   /* a ring of KID_MAX */
static int kidN;          /* pictures taken (kidPics[i % KID_MAX]) */
static int kidLoop;       /* the game's loop of them, in frames (0: not found) */
static bool kidBelow;     /* #178: from the cutscene's start till the retry question's gone */
static int kidState;      /* 0 none, 1 on the game screen, 2 leaving its top, 3 off it, 4 done */
static int kidT;          /* frames since the last whole picture */
static float kidY, kidV;  /* the pictures' top, in the game's pixels (above it: below 0), and its speed a frame */
static int kidFrames;     /* frames since the cutscene began */
static int kidShown = -1; /* the picture in the texture */
static SDL_Texture* kidTex[2];
static SDL_Texture* tapTex[2]; /* YI-22 */
static bool tapMade;
static int pressA;     /* YI-15: frames left of the game's A held (START's tap) */
/* YI-14: the game screen's map without its panel */
static uint32_t coverPx[YI_FW * YI_COVER_H];
static uint32_t coverBase[YI_FW * YI_COVER_H]; /* the cover with the scroll open (its rolls at the screen's edges) */
static int coverBaseLum;
static int coverTop;                            /* the cover's paper top, as first found (0: not yet) */                        /* its left roll's lightest then (R + G + B) */
static bool coverMade, coverDirty;
static SDL_Texture* coverTex[2];
static uint8_t* coverLogo;  /* YI-13's logo (RGBA), loaded once made */
static int coverLogoW, coverLogoH;
/* YI-14: while the game animates its panel (a level opening $24, a score
 * written $26, the flip $28) the top screen shows the game's own, live */
static uint32_t livePx[YI_PAN_W * YI_PAN_H];
static SDL_Texture* liveTex[2];
static bool liveOn, liveDirty;

/* ---- YI-10: each level's best run, for each of the game's files */
#define MAGIC "YI01"
static YiRun runs[3][YI_STAGES];
static bool runsDirty;
static YiRun last = { 0xFF, 0xFF, 0xFF }; /* the last run's counts, as the level ended */
static int lastStage = -1, lastFile = -1;
static uint8_t prevScore[YI_STAGES];
static int prevFileIdx = -1;

static void record_load(void) {
	memset(runs, 0xFF, sizeof runs);
	FILE* f = recordPath[0] ? fopen(recordPath, "rb") : NULL;
	if (!f) return;
	uint8_t buf[4 + sizeof runs];
	if (fread(buf, 1, sizeof buf, f) == sizeof buf && !memcmp(buf, MAGIC, 4)) memcpy(runs, buf + 4, sizeof runs);
	fclose(f);
}
static void record_save(void) {
	if (!runsDirty || !recordPath[0]) return;
	char tmp[1110];
	snprintf(tmp, sizeof tmp, "%s.tmp", recordPath);
	FILE* f = fopen(tmp, "wb");
	if (!f) return;
	bool ok = fwrite(MAGIC, 1, 4, f) == 4 && fwrite(runs, 1, sizeof runs, f) == sizeof runs;
	ok = fclose(f) == 0 && ok;
	if (ok && rename(tmp, recordPath) == 0) runsDirty = false;
	else remove(tmp);
}
static void yi_state_block(Blob* b) {
	if (yiOn) blob_section(b, "YIRB", runs, sizeof runs);
}
/* a state brings the runs kept when it was made; a run kept since that
 * scores higher stays */
static void yi_state_restore(const uint8_t* d, uint32_t n) {
	if (!yiOn || n != sizeof runs) return;
	memcpy(runs, d, sizeof runs);
	runsDirty = true;
	record_save();
	pageHash = 0;
}

/* ---- the hidden copy's thread (YI-7) */
static pthread_t worker;
static bool workerOn;
static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t cond = PTHREAD_COND_INITIALIZER;
static volatile bool cancel, stopping;
static bool wantGlyphs, wantPanels;
static uint8_t* wantSram;   /* the save to draw the panels from (a copy) */
static void* wantState;     /* the game's state on its map (the hidden copy starts there: no boot) */
static bool panelsWanted;   /* yi_tick asks, yi_before_frame takes the state and hands it over */
static uint32_t wantedKey;
static int wantFile, wantFirst;
static uint32_t wantKey;
static uint32_t* doneGlyphs; /* made, for the game's thread to take */
static uint32_t* donePanels;
static int doneWorlds;
static uint32_t doneKey;
static bool doneFinal;      /* donePanels are the whole run's (else a world of it, shown early) */
static uint32_t* lastPanels; /* the thread's copy of the panels shown: a world drawn goes in, then shown at once */
static int lastWorlds;
static bool glyphsFailed;
static uint32_t panelsKey;  /* the panels shown are of this save */
static uint32_t failedKey;  /* a save the run couldn't draw (not tried again till it changes) */
static bool panelsBusy;

static bool png_out(const char* path, const uint32_t* px, int w, int h) {
	char tmp[1200];
	snprintf(tmp, sizeof tmp, "%s.tmp", path);
	bool ok = stbi_write_png(tmp, w, h, 4, px, w * 4) && rename(tmp, path) == 0;
	if (!ok) remove(tmp);
	return ok;
}
static uint32_t* png_in(const char* path, int w, int h) {
	int iw = 0, ih = 0, n = 0;
	uint8_t* d = stbi_load(path, &iw, &ih, &n, 4);
	if (!d) return NULL;
	if (iw != w || ih != h) {
		stbi_image_free(d);
		return NULL;
	}
	uint32_t* px = malloc((size_t) w * h * 4);
	if (px) memcpy(px, d, (size_t) w * h * 4);
	stbi_image_free(d);
	return px;
}

/* a world of the run drawn (the one the player's in comes first): shown
 * at once, with the others as they were (the thread's own copy) */
static void world_drawn(int w, void* ctx) {
	const uint32_t* p = ctx;
	size_t np = (size_t) YI_FW * YI_PANEL_H, n = np * 12;
	pthread_mutex_lock(&lock);
	if (!lastPanels) lastPanels = calloc(n, 4), lastWorlds = 0;
	uint32_t* copy = lastPanels ? malloc(n * 4) : NULL;
	if (copy) {
		memcpy(lastPanels + (size_t) (w * 2) * np, p + (size_t) (w * 2) * np, np * 2 * 4);
		lastWorlds |= 1 << w;
		memcpy(copy, lastPanels, n * 4);
		free(donePanels);
		donePanels = copy, doneWorlds = lastWorlds, doneFinal = false;
	}
	fprintf(stderr, "Yoshi's Island: world %d's panel drawn\n", w + 1);
	pthread_mutex_unlock(&lock);
}

/* YI-24: the run's first pictures (the messages: the chalkboard and the
 * letters), on the run's thread: a copy for the game's thread */
static void chalk_ready(const uint32_t* out, void* ctx) {
	(void) ctx;
	size_t n = (size_t) YI_FW * YI_FH * YI_GLYPH_PLATES;
	uint32_t* c = malloc(n * 4);
	if (!c) return;
	memcpy(c, out, n * 4);
	pthread_mutex_lock(&lock);
	free(doneChalk);
	doneChalk = c;
	pthread_mutex_unlock(&lock);
}
static void* work(void* arg) {
	(void) arg;
	setpriority(PRIO_PROCESS, (id_t) syscall(SYS_gettid), 19);
#ifdef __ANDROID__
	android_pin_worker_thread("yoshi's island art");
#endif
	pthread_mutex_lock(&lock);
	while (!stopping) {
		if (!wantGlyphs && !wantPanels) {
			pthread_cond_wait(&cond, &lock);
			continue;
		}
		if (wantGlyphs) {
			wantGlyphs = false;
			pthread_mutex_unlock(&lock);
			char save[1200];
			snprintf(save, sizeof save, "%s/yi-art.srm", tmpDir);
			size_t n = (size_t) YI_FW * YI_FH * YI_GLYPH_PLATES;
			uint32_t* g = malloc(n * 4);
			Emu e = { 0 };
			Uint64 t0 = SDL_GetTicks64();
			bool opened = g && yi_art_save(save) && emu_open(&e, rom_, save, false), ok = opened;
			if (ok) e.cancel = &cancel, ok = yi_run_glyphs(&e, g, chalk_ready, NULL);
			if (opened) emu_close(&e);
			remove(save);
			fprintf(stderr, "Yoshi's Island: the glyph sheet %s in %.1f s\n", ok ? "made" : "NOT made", (SDL_GetTicks64() - t0) / 1000.0);
			if (ok) png_out(glyphPath, g, YI_FW, YI_FH * YI_GLYPH_PLATES);
			pthread_mutex_lock(&lock);
			if (ok) doneGlyphs = g;
			else free(g), glyphsFailed = true;
			continue;
		}
		wantPanels = false;
		uint8_t* sram = wantSram;
		void* state = wantState;
		wantSram = NULL, wantState = NULL;
		int f = wantFile, first = wantFirst;
		uint32_t key = wantKey;
		pthread_mutex_unlock(&lock);
		char save[1200];
		snprintf(save, sizeof save, "%s/yi-player.srm", tmpDir);
		FILE* o = fopen(save, "wb");
		bool ok = o && fwrite(sram, 1, 0x8000, o) == 0x8000;
		if (o) ok = fclose(o) == 0 && ok;
		free(sram);
		size_t n = (size_t) YI_FW * YI_PANEL_H * 12;
		uint32_t* p = ok ? calloc(n, 4) : NULL;
		int worlds = 0;
		Emu e = { 0 };
		Uint64 t0 = SDL_GetTicks64();
		bool opened = p && emu_open(&e, rom_, save, false);
		ok = opened;
		if (ok) e.cancel = &cancel, ok = yi_run_panels(&e, f, first, state, p, &worlds, world_drawn, p);
		free(state);
		if (opened) emu_close(&e);
		remove(save);
		fprintf(stderr, "Yoshi's Island: the panels %s (file %d, worlds %02X) in %.1f s\n", ok ? "made" : "NOT made", f + 1, worlds,
		        (SDL_GetTicks64() - t0) / 1000.0);
		if (ok) {
			png_out(panelPath, p, YI_FW, YI_PANEL_H * 12);
			char k[1200];
			snprintf(k, sizeof k, "%s.key", panelPath);
			FILE* kf = fopen(k, "w");
			if (kf) fprintf(kf, "%08X %02X\n", key, worlds), fclose(kf);
		}
		pthread_mutex_lock(&lock);
		if (ok) {
			free(donePanels);
			donePanels = p, doneWorlds = worlds, doneKey = key, doneFinal = true;
			free(lastPanels);
			lastPanels = malloc(n * 4);
			if (lastPanels) memcpy(lastPanels, p, n * 4), lastWorlds = worlds;
		} else {
			free(p);
			failedKey = key;
		}
		panelsBusy = false;
	}
	pthread_mutex_unlock(&lock);
	return NULL;
}

/* RETRODS_SYNC=1 (the tests' exact frames, as logo.c and mapcap.c): the
 * game's thread waits for the art it has just asked for, so a page comes
 * at the same tick every run. glyphs: the sheet; else the panels. */
static void sync_wait(bool glyphs) {
	static int sync = -1;
	if (sync < 0) sync = getenv("RETRODS_SYNC") && atoi(getenv("RETRODS_SYNC"));
	if (!sync || !workerOn) return;
	for (;;) {
		pthread_mutex_lock(&lock);
		bool done = glyphs ? doneGlyphs || glyphsFailed : !panelsBusy;
		pthread_mutex_unlock(&lock);
		if (done) return;
		SDL_Delay(2);
	}
}

static void start_worker(void) {
	if (workerOn) return;
	stopping = cancel = false;
	workerOn = pthread_create(&worker, NULL, work, NULL) == 0;
}

static uint32_t fnv(uint32_t h, const void* d, size_t n) {
	for (size_t i = 0; i < n; ++i) h = (h ^ ((const uint8_t*) d)[i]) * 16777619u;
	return h;
}

/* the panels kept from before (their save's key beside them), on yi
 * (yi_open; and a glyph sheet made again, in yi_tick: the lock held) */
static void cached_panels(void) {
	uint32_t* p = png_in(panelPath, YI_FW, YI_PANEL_H * 12);
	char k[1200];
	snprintf(k, sizeof k, "%s.key", panelPath);
	FILE* kf = fopen(k, "r");
	unsigned key = 0, worlds = 0;
	if (p && kf && fscanf(kf, "%x %x", &key, &worlds) == 2) {
		yi_set_panels(yi, p, (int) worlds), panelsKey = key;
		free(lastPanels);
		lastPanels = p, lastWorlds = (int) worlds, p = NULL; /* (the thread's copy: a new run's worlds go into it) */
	}
	if (kf) fclose(kf);
	free(p);
}

static bool yi_open(const char* rom, const char* code) {
	(void) code;
	yi_close();
	yiOn = true;
	snprintf(rom_, sizeof rom_, "%s", rom);
	snprintf(tmpDir, sizeof tmpDir, "%s/cache", cfg->stateDir);
	mkdir(tmpDir, 0755);
	snprintf(glyphPath, sizeof glyphPath, "%s/logos/%s-yi-glyphs.png", cfg->stateDir, emu.gameCode);
	snprintf(panelPath, sizeof panelPath, "%s/cache/yi-%s-panels.png", cfg->stateDir, gp.base);
	snprintf(recordPath, sizeof recordPath, "%s.yi", gp.sav);
	record_load();
	uint32_t* g = png_in(glyphPath, YI_FW, YI_FH * YI_GLYPH_PLATES);
	if (g) {
		yi = yi_new(g);
		free(g);
		if (!yi) remove(glyphPath); /* (doesn't check out: made again) */
	}
	if (yi) cached_panels();
	start_worker();
	if (!yi) {
		pthread_mutex_lock(&lock);
		wantGlyphs = true;
		pthread_cond_signal(&cond);
		pthread_mutex_unlock(&lock);
		sync_wait(true);
	}
	view = (YiView) { .chalk = true, .world = 0, .card = -1, .hand = -1, .tab = -1 };
	fprintf(stderr, "second screen: drawn by RetroDS (Yoshi's Island's pages)%s\n", yi ? "" : ", the art being made");
	return true;
}

static void yi_close(void) {
	if (workerOn) {
		cancel = true;
		pthread_mutex_lock(&lock);
		stopping = true;
		pthread_cond_signal(&cond);
		pthread_mutex_unlock(&lock);
		pthread_join(worker, NULL);
		workerOn = false;
	}
	if (yiOn) record_save();
	free(wantSram), wantSram = NULL;
	free(wantState), wantState = NULL;
	panelsWanted = false;
	free(doneGlyphs), doneGlyphs = NULL;
	free(doneChalk), doneChalk = NULL;
	free(donePanels), donePanels = NULL;
	free(lastPanels), lastPanels = NULL, lastWorlds = 0;
	wantGlyphs = wantPanels = panelsBusy = glyphsFailed = false;
	yi_free(yi);
	yi = NULL;
	yi_free(chalkYi);
	chalkYi = NULL;
	ui_free_image(pageTex);
	ui_free_image(coverTex);
	ui_free_image(liveTex);
	ui_free_image(kidTex);
	ui_free_image(tapTex), tapMade = false;
	free(kidPics), kidPics = NULL, kidState = 0, kidShown = -1, kidBelow = false;
	liveOn = false;
	coverMade = false, coverTop = 0;
	if (coverLogo) stbi_image_free(coverLogo), coverLogo = NULL;
	free(pagePx);
	pagePx = NULL;
	pageW = pageH = 0;
	pageHash = 0, panelsKey = failedKey = 0;
	yiOn = codesOn = false;
	userWorld = userCard = false;
	lastStage = prevFileIdx = -1;
	pressA = 0;
	walkTo = walkWorld = -1, walkHold = 0;
	itemTo = -1, itemHold = 0;
	topMode = TOP_PAGE;
}

static void yi_textures(void) {
	ui_free_image(pageTex);
	ui_free_image(coverTex);
	ui_free_image(liveTex);
	ui_free_image(kidTex);
	ui_free_image(tapTex);
	kidShown = -1, tapMade = false;
	liveDirty = liveOn;
	coverDirty = coverMade;
	pageDirty = pagePx != NULL;
}

static int other_screen(void) {
	return nScreens == 2 ? 1 - game_screen() : 0;
}

/* YI-24: the art still being made, its chalk there: "Loading . . ." where a page would be */
static bool loading(void) {
	if (!yiOn || !pagePx || nScreens != 2 || !(st.level || st.map)) return false;
	if (!yi) return chalkYi != NULL;
	/* (and on the map while the player's panels are first drawn: the page needs them) */
	return st.map && !yi_has_panels(yi) && (panelsBusy || panelsWanted);
}
static bool yi_shown(void) {
	if (yiOn && yi && pagePx && nScreens == 2 && topMode == TOP_KID) return true;
	if (loading()) return topMode != TOP_LOGO && topMode != TOP_KID;
	return yiOn && yi && pagePx && nScreens == 2 && topMode != TOP_LOGO && (st.level || (st.map && yi_has_panels(yi)));
}

/* Just before a frame, with its keys (game.c): the game's state for the
 * panels run, taken as the bug report's snapshots are (emu_state_save_live:
 * the game left exactly where it would have been) */
static void yi_before_frame(uint32_t keys) {
	if (!yiOn || !panelsWanted) return;
	panelsWanted = false;
	size_t sn = 0, n = emu_state_size(&emu);
	const uint8_t* sr = emu_memory(&emu, EMU_MEM_SRAM, &sn);
	if (!sr || sn < 0x8000 || !st.map) return;
	uint8_t* save = malloc(0x8000);
	void* state = n ? malloc(n) : NULL;
	if (state && !emu_state_save_live(&emu, keys, state)) free(state), state = NULL;
	if (!save) {
		free(state);
		return;
	}
	memcpy(save, sr, 0x8000);
	pthread_mutex_lock(&lock);
	free(wantSram), free(wantState);
	wantSram = save, wantState = state;
	wantFile = st.file, wantFirst = st.world, wantKey = wantedKey, wantPanels = panelsBusy = true;
	pthread_cond_signal(&cond);
	pthread_mutex_unlock(&lock);
	sync_wait(false);
}

static bool yi_map_cover_on(void) {
	/* (on the map, and while the game comes back to it and animates its panel: YI-14) */
	return yi_shown() && !pageLevel && coverMade && ((st.mode >= 0x21 && st.mode <= 0x28) || (st.mode == 0x08 && st.map)); /* ($08 from the map: a world's end, the map fading out) */
}
/* YI-14: over the game's picture (img: where it is on screen s) */
static void yi_draw_map_cover(int s, SDL_Rect img) {
	for (int i = 0; i < nViews; ++i) {
		if (coverTex[i]) continue;
		coverTex[i] = SDL_CreateTexture(views[i].ren, SDL_PIXELFORMAT_ABGR8888, SDL_TEXTUREACCESS_STREAMING, YI_FW, YI_COVER_H);
		if (coverTex[i]) SDL_SetTextureScaleMode(coverTex[i], SDL_ScaleModeNearest), coverDirty = true;
	}
	if (coverDirty) {
		for (int i = 0; i < nViews; ++i)
			if (coverTex[i]) ui_update_texture(coverTex[i], coverPx, YI_FW * 4);
		coverDirty = false;
	}
	float ky = img.h / (float) picH;
	/* (made while the game is at its full brightness; as bright as the game now: its fades) */
	Uint8 mod = (Uint8) (bright * 255 / 15);
	for (int i = 0; i < nViews; ++i)
		if (coverTex[i]) SDL_SetTextureColorMod(coverTex[i], mod, mod, mod);
	SDL_Rect to = { img.x, img.y, img.w, (int) lroundf(YI_COVER_H * ky) };
	ui_image_part(s, coverTex, (SDL_Rect) { 0, 0, YI_FW, YI_COVER_H }, to);
	if (SHADER_ON) ui_shader_over(s, to, YI_COVER_H);
}

/* the keys before the game gets them (game.c): START's A (YI-15) */
static uint32_t yi_keys(uint32_t keys) {
	if (pressA > 0) {
		--pressA;
		if (st.mode == 0x22) keys |= K_A;
	}
	if (walkHold > 0) {
		--walkHold;
		if (st.mode == 0x22) keys |= walkKey;
	}
	if (itemHold > 0) {
		--itemHold;
		if (st.mode == 0x0F) keys |= itemKey;
	}
	return keys;
}

/* YI-15, once a frame: the next press toward the tapped level, as the
 * game moves its cursor (up and down a row; left and right along the
 * slots in order, round from the last to the first, past those not there) */
static uint32_t walk_key(int c, int t) {
#define TILE(i) ((mapTiles[(i)] & 0x0F) != 0)
	uint32_t key = 0;
	int rc = c / 6, rt = t / 6, v = c + (rt - rc) * 6;
	if (rc != rt && v >= 0 && v < 12 && TILE(v)) key = rt > rc ? K_DOWN : K_UP;
	if (!key) {
		int r = 0, l = 0;
		for (int i = c; i != t; i = (i + 1) % 12) r += TILE((i + 1) % 12);
		for (int i = c; i != t; i = (i + 11) % 12) l += TILE((i + 11) % 12);
		key = r <= l ? K_RIGHT : K_LEFT;
	}
#undef TILE
	return key;
}

static void walk_tick(void) {
	if ((walkTo < 0 && walkWorld < 0) || walkHold > 0) return;
	if (walkGap > 0) {
		--walkGap;
		return;
	}
	uint32_t key = 0;
	if (walkWorld >= 0) {
		/* YI-20: up onto the game's tabs from its top row, along them to the
		 * world, A (the game skips the worlds not open, and plays its own
		 * move to the world chosen) */
		if (st.mode != 0x22 || mapBusy || st.world == walkWorld || ++walkSteps > 24) {
			if (st.world != walkWorld) fprintf(stderr, "YI-20: stopped in world %d short of %d\n", st.world + 1, walkWorld + 1);
			walkWorld = -1;
			return;
		}
		if (!tabHover) key = st.cursor < 6 ? K_UP : walk_key(st.cursor, 0);
		else if (tabHover != walkWorld * 2 + 2) key = tabHover < walkWorld * 2 + 2 ? K_RIGHT : K_LEFT;
		else key = K_A;
	} else {
		int c = st.cursor, t = walkTo;
		if (st.mode != 0x22 || mapBusy || (c == t && !tabHover) || ++walkSteps > 16) {
			if (c != t) fprintf(stderr, "YI-15: the cursor stopped at %d short of %d\n", c, t);
			walkTo = -1;
			return;
		}
		key = tabHover ? K_DOWN : walk_key(c, t); /* (on the tabs: down to the levels first) */
	}
	walkKey = key, walkHold = 2, walkGap = 6;
}

/* YI-23, once a frame: the next press toward the tapped item */
static void item_stop(const char* why) {
	fprintf(stderr, "YI-23: stopped (%s)\n", why);
	itemTo = -1;
}
static void item_tick(void) {
	if (itemTo < 0 || itemHold > 0) return;
	if (itemGap > 0) {
		--itemGap;
		return;
	}
	if (st.mode != 0x0F) return item_stop("not in the level's play");
	if (++itemTicks > 600) return item_stop("10 seconds");
	if (st.items[itemTo] != itemWant) return item_stop("the game's list changed");
	uint32_t key;
	if (st.pause == 0) {
		if (itemPaused) return item_stop("the game unpaused");
		if (itemStart) {
			/* (its pause screen on its way; the game doesn't always pause: Yoshi
			 * hurt, swallowing, a door) */
			if (++itemWait > 45) item_stop("the game didn't pause");
			return;
		}
		if (itemOff || msgUp) return item_stop("the game can't pause or use items now");
		key = K_START, itemStart = true;
	} else if (st.pause != 0x13) {
		return; /* (fading in or out) */
	} else {
		itemPaused = true;
		if (itemOff) return item_stop("the game has items off here");
		if (!st.selBox) return item_stop("no box chosen");
		if (++itemSteps > 40) return item_stop("40 presses");
		int cur = st.page + st.selBox - 1;
		key = cur < itemTo ? K_RIGHT : cur > itemTo ? K_LEFT : K_A;
		if (key == K_A) {
			fprintf(stderr, "YI-23: A on item %d (%02X)\n", itemTo + 1, itemWant);
			itemTo = -1;
		}
	}
	itemKey = key, itemHold = 2, itemGap = 6;
}

/* #135: run-ahead is for the level as it's played. The map (its panel
 * covered where the game scrolls it, YI-14), the pause screen (YI-12), and
 * a wipe, a mask or the Toadies carried from the game's screen onto the
 * other are placed from the real frame, with the game's picture: the
 * game's screen shows that frame meanwhile. */
static bool yi_ahead_hold(void) {
	return yiOn && yi && (!st.level || topMode != TOP_PAGE || yi_map_cover_on() || yi_pause_cover());
}

static bool yi_pause_cover(void) {
	return yi && yi_shown() && pageLevel && yi_pause_screen(&st);
}

/* YI-18: a sound the player turned off: the game's code changed where it
 * starts it, as a Game Genie would (the core's cheat codes: the ROM as
 * read, never its file; each only where the ROM has the byte expected) */
static void yi_cheat_codes(Emu* e) {
	if (!yiOn) return;
	codesOn = true;
	if (!cfg->yiCrying) {
		/* ($06C64C: the bubble's BNE past the cry, sound $44, made BRA: on to where the BNE went) */
		const char* c[] = { "06c64c=d0?80" };
		emu_cheats_add(e, "YI-18 crying", c, 1);
	}
	if (!cfg->yiBeeps) {
		/* ($01C27B: JSL push_sound_queue for $57 / $58, made BRA +2: on past
		 * it. Rev 1: the same code 13 bytes on, $01C288; the crying's is
		 * where it was) */
		bool r1 = yi_rev1(emu.gameCode);
		const char* c1[] = { r1 ? "01c288=22?80" : "01c27b=22?80" }, *c2[] = { r1 ? "01c289=d2?02" : "01c27c=d2?02" };
		emu_cheats_add(e, "YI-18 beeps", c1, 1);
		emu_cheats_add(e, "YI-18 beeps", c2, 1);
	}
	fprintf(stderr, "YI-18: crying %s, beeps %s\n", cfg->yiCrying ? "on" : "off", cfg->yiBeeps ? "on" : "off");
}

static void yi_settings_changed(void) {
	game_cheats_apply();
	pageHash = 0;
	yi_tick();
}

/* YI-19: the picture shown now: the last whole one, on in the game's loop */
static const KidPic* kid_pic(void) {
	if (!kidPics || !kidN) return NULL;
	int last = kidN - 1, i = last;
	if (kidLoop > 0 && kidT > 0) i = last - (kidLoop - kidT % kidLoop) % kidLoop;
	if (i < 0 || i <= kidN - 1 - KID_MAX) i = last;
	return &kidPics[i % KID_MAX];
}

static bool kid_same(const KidPic* a, const KidPic* b) {
	return a->w == b->w && a->h == b->h && a->x == b->x && !memcmp(a->px, b->px, sizeof(uint32_t) * KID_W * (size_t) a->h);
}

/* YI-19, once a frame from the retry cutscene ($13) on: the game's picture
 * (in the cutscene, $15: black but for the Toadies and Baby Mario) */
static void kid_tick(int m, bool cutscene) {
	if (!cutscene && kidState == 0) return;
	if (kidState == 0) {
		if (!kidPics) kidPics = malloc(sizeof(KidPic) * KID_MAX);
		if (!kidPics) return;
		kidN = kidLoop = kidT = kidFrames = 0, kidShown = -1, kidV = 0;
		kidState = 1;
	}
	if (kidState == 4) return;
	if (++kidFrames > 900) { /* (a cutscene that isn't the one: back to the logo) */
		kidState = 4;
		return;
	}
	if (kidState == 3 || (m != 0x15 && kidState != 1)) {
		/* off the game screen: on up at its speed */
		if (kidState == 2) kidState = 3;
		++kidT, kidY += kidV;
		return;
	}
	if (m != 0x15 || bright < 15 || !emu.fb || emu.w != YI_FW || emu.h < YI_FH) {
		if (m != 0x13 && m != 0x14 && m != 0x15) kidState = kidN ? 3 : 4; /* (the cutscene over before they left: on from where they were) */
		return;
	}
	int x0 = YI_FW, y0 = YI_FH, x1 = -1, y1 = -1;
	for (int y = 0; y < YI_FH; ++y)
		for (int x = 0; x < YI_FW; ++x)
			if (emu.fb[y * YI_FW + x] & 0xFFFFFF) {
				x0 = x < x0 ? x : x0, x1 = x > x1 ? x : x1;
				y0 = y < y0 ? y : y0, y1 = y > y1 ? y : y1;
			}
	if (x1 < 0) {
		/* gone from the game screen */
		if (kidState == 2) kidState = 3, ++kidT, kidY += kidV;
		return;
	}
	int w = x1 - x0 + 1, h = y1 - y0 + 1;
	if (kidState == 1 && y0 > 0 && y1 < YI_FH - 1 && w <= KID_W && h <= KID_H) {
		/* all on the game screen: its picture, black left out */
		KidPic* p = &kidPics[kidN % KID_MAX];
		p->x = x0, p->y = y0, p->w = w, p->h = h;
		for (int y = 0; y < h; ++y)
			for (int x = 0; x < KID_W; ++x) {
				uint32_t c = x < w ? emu.fb[(y0 + y) * YI_FW + x0 + x] : 0;
				p->px[y * KID_W + x] = (c & 0xFFFFFF) ? c | 0xFF000000u : 0;
			}
		float was = kidY;
		kidY = (float) y0;
		if (kidN) kidV = kidV * 0.5f + (kidY - was) * 0.5f;
		++kidN, kidT = 0;
		/* (the game's loop: the newest two pictures as they were a loop ago) */
		if (!kidLoop)
			for (int P = 2; P < KID_MAX - 1 && P + 2 <= kidN; ++P)
				if (kid_same(&kidPics[(kidN - 1) % KID_MAX], &kidPics[(kidN - 1 - P) % KID_MAX]) &&
				    kid_same(&kidPics[(kidN - 2) % KID_MAX], &kidPics[(kidN - 2 - P) % KID_MAX])) {
					kidLoop = P;
					fprintf(stderr, "YI-19: the Toadies' loop is %d frames\n", P);
					break;
				}
		return;
	}
	if (kidN && y0 == 0) {
		/* leaving the game screen's top: where the picture is by its bottom edge (still on it) */
		kidState = 2, ++kidT;
		const KidPic* p = kid_pic();
		float y = (float) (y1 - (p->h - 1)), was = kidY;
		kidV = kidV * 0.5f + (y - was) * 0.5f;
		kidY = y;
	}
}

/* YI-21: the window table the game set for its next frame */
static int win_read(const uint8_t* w, uint8_t out[WIN_LINES][4]) {
	int n = 0;
	for (int p = 0x5B18; p < 0x5B18 + 3 * 16 && n < WIN_LINES; p += 3) {
		int c = w[p], ptr = w[p + 1] | w[p + 2] << 8;
		if (!c) break;
		for (int i = 0; i < (c & 0x7F) && n < WIN_LINES; ++i) {
			int q = ptr + ((c & 0x80) ? 4 * i : 0);
			if (q + 4 > 0x10000) return n;
			memcpy(out[n++], w + q, 4);
		}
	}
	return n;
}

/* YI-21: each picture line's black from the window shape shown and the
 * game's window settings for its first layer (W12SEL, WBGLOG) */
static void win_mask(uint8_t sel, uint8_t logic) {
	for (int y = 0; y < YI_FH; ++y) {
		memset(maskRow[y], 0, 6);
		if (!winShownN) continue;
		int k = y - 8;
		k = k < 0 ? 0 : k >= winShownN ? winShownN - 1 : k;
		const uint8_t* v = winShown[k];
		int spans = 0, start = -1;
		for (int x = 0; x <= YI_FW; ++x) {
			bool m = false;
			if (x < YI_FW) {
				bool a = (sel & 2) && ((x >= v[0] && x <= v[1]) != ((sel & 1) != 0));
				bool b = (sel & 8) && ((x >= v[2] && x <= v[3]) != ((sel & 4) != 0));
				if ((sel & 2) && (sel & 8)) {
					int l = logic & 3;
					m = l == 0 ? (a || b) : l == 1 ? (a && b) : l == 2 ? (a != b) : (a == b);
				} else m = a || b;
			}
			if (m && start < 0) start = x;
			if (!m && start >= 0) {
				if (spans < 3) maskRow[y][spans * 2] = (uint8_t) start, maskRow[y][spans * 2 + 1] = (uint8_t) (x - 1), ++spans;
				start = -1;
			}
		}
		if (spans == 0) maskRow[y][1] = 0, maskRow[y][0] = 1; /* (none: start past end) */
	}
}

/* once a frame, after the game's */
static void yi_tick(void) {
	if (!yiOn) return;
	if (!codesOn) game_cheats_apply(); /* (YI-18: once the game is up) */
	/* what the thread made */
	pthread_mutex_lock(&lock);
	if (doneChalk) {
		if (!yi) {
			yi_free(chalkYi);
			chalkYi = yi_new_chalk(doneChalk);
			loadTick = 0, pageHash = 0;
		}
		free(doneChalk), doneChalk = NULL;
	}
	if (doneGlyphs) {
		yi_free(chalkYi);
		chalkYi = NULL;
		yi_free(yi);
		yi = yi_new(doneGlyphs);
		free(doneGlyphs), doneGlyphs = NULL;
		if (yi && !donePanels && !panelsBusy) cached_panels(); /* (the panels kept from before: no need to wait for the map) */
		pageHash = 0;
	}
	if (donePanels && yi) {
		yi_set_panels(yi, donePanels, doneWorlds);
		if (doneFinal) panelsKey = doneKey;
		free(donePanels), donePanels = NULL;
		pageHash = 0;
	}
	pthread_mutex_unlock(&lock);

	size_t wn = 0, sn = 0;
	const uint8_t* w = emu_memory(&emu, EMU_MEM_WRAM, &wn);
	const uint8_t* sr = emu_memory(&emu, EMU_MEM_SRAM, &sn);
	if (!w || wn < 0x20000) return;
	yi_state(w, wn, &st);
	st.eggs = yi_eggs(sr, sn);
	/* (a world's end: the map fades out in $08, the mode the game also fades
	 * its cutscenes out in; from the map it's still the map's) */
	static bool wasMap;
	if (st.mode == 0x08 && wasMap) st.map = true;
	wasMap = st.map;
	memcpy(mapTiles, w + 0x030F + (st.world % 6) * 12, 12);
	mapBusy = w[0x1118];
	tabHover = w[0x1117];
	itemOff = st.itemsOff;
	msgUp = w[0x0D0F] != 0;
	walk_tick();
	item_tick();
	/* YI-17: the level's name on black: black; the game's wipe in, and out
	 * at a death: the same wipe over the page; the retry prompt and the
	 * restarts: the logo (and the fade out after them, $0B, till the
	 * name) */
	{
		int m = st.mode, was = topMode;
		bright = (w[0x0200] & 0x80) ? 0 : w[0x0200] & 0x0F;
		/* (the level's fades out: a door or pipe, Yoshi lost to the countdown, leaving it) */
		bool fadeOut = m == 0x0B || m == 0x12 || m == 0x1E || m == 0x1F;
		bool retry = (m >= 0x13 && m <= 0x15) || (m >= 0x33 && m <= 0x36) || (m >= 0x3A && m <= 0x3D);
		int flags = 0;
		/* YI-19: the Toadies carrying Baby Mario off, on up the top screen, till they're off it */
		bool cutscene = m >= 0x13 && m <= 0x15;
		if (!cutscene && kidState == 4 && !retry) kidState = 0; /* (ready for the next) */
		if (m == 0x0F || m == 0x0C || m == 0x22) kidState = 0;
		kid_tick(m, cutscene);
		if (cutscene) kidBelow = true;
		else if (!retry) kidBelow = false;
		/* YI-21: a boss's key (sprite $14) taken: its phase 2 the game's wipe, 3 the keyhole, 4 on to the count */
		int keyPhase = -1;
		if (m == 0x0F && sr && sn >= 0x2000)
			for (int x = 0; x <= 0x5C; x += 4)
				if ((sr[0x0F00 + x] | sr[0x0F01 + x]) && sr[0x1360 + x] == 0x14 && sr[0x1361 + x] == 0) {
					keyPhase = sr[0x1978 + x];
					break;
				}
		if (keyPhase < 2) keyBlack = false;
		if (kidState >= 1 && kidState <= 3) topMode = TOP_KID;
		else if (keyPhase >= 3 || (keyPhase == 2 && keyBlack)) topMode = TOP_BLACK;
		else if (keyPhase == 2) topMode = TOP_MASK;
		else if (retry || (fadeOut && was == TOP_LOGO)) topMode = TOP_LOGO;
		else if (m == 0x0C) topMode = TOP_BLACK;
		else if (m == 0x0D) topMode = TOP_WIPE, flags = YI_WIPE_BOTH; /* (the star after a door or pipe) */
		else if (m == 0x0E) topMode = TOP_WIPE, flags = YI_WIPE_STEP | YI_WIPE_SMOOTH;
		else if (m == 0x11) topMode = TOP_WIPE, flags = YI_WIPE_SMOOTH; /* ($12 is the game's brightness fade: dimPage) */
		else if (!st.level && !st.map) topMode = TOP_LOGO; /* (the logo: a fade out from it keeps it) */
		else topMode = TOP_PAGE;
		/* (on the map the game's brightness always: it fades out there into a
		 * level; in a level in its fades out, and as it pauses and unpauses:
		 * out to black, the pause screen in, and back, the page with it) */
		dimPage = st.map || fadeOut || (st.level && st.pause != 0);
		/* YI-6: the page's paused layout (the items over the tally) switched
		 * while the game is black between the two (pause states $02 to $0A:
		 * counting up into the pause screen, down out of it) */
		{
			static int prevPause;
			bool was = view.items;
			if (!st.level || st.pause == 0) view.items = false;
			else if (st.pause >= 0x0C) view.items = true;
			else if (bright == 0 && st.pause != prevPause) view.items = st.pause > prevPause;
			prevPause = st.pause;
			if (view.items != was) pageHash = 0;
		}
		if (topMode == TOP_WIPE && emu.fb && emu.w == YI_FW)
			fbH = emu.h < YI_FH ? emu.h : YI_FH, yi_wipe_profile(emu.fb, emu.w, fbH, flags, wipeL, wipeR);
		/* YI-21: the window shape the picture shown was drawn with */
		memcpy(winShown, winNow, sizeof winShown), winShownN = winNowN;
		winNowN = win_read(w, winNow);
		if (topMode == TOP_MASK) {
			win_mask(w[0x0964], w[0x094C]);
			bool all = winShownN > 0;
			for (int y = 0; y < YI_FH && all; ++y) all = maskRow[y][0] == 0 && maskRow[y][1] == 255;
			keyBlack = all; /* (then black: Yoshi left on it, and the keyhole) */
		}
	}
	haveFile = yi_file(sr, sn, st.file, &file);

	/* YI-10: the counts as the run goes (the level played, not lost) */
	if (st.level && st.mode == 0x0F) {
		last = (YiRun) { (uint8_t) (st.stars > 255 ? 255 : st.stars), (uint8_t) st.red, (uint8_t) st.flowers };
		lastStage = st.stage, lastFile = st.file;
	}
	/* a new high score in the save for the level just played: that run, if its counts add up */
	if (haveFile && prevFileIdx == st.file) {
		for (int s = 0; s < YI_STAGES; ++s) {
			if (file.score[s] == prevScore[s] || !(file.score[s] & 0x80)) continue;
			int sc = file.score[s] & 0x7F, old = prevScore[s] & 0x80 ? prevScore[s] & 0x7F : -1;
			if (sc <= old || s != lastStage || lastFile != st.file || last.stars == 0xFF) continue;
			int sum = (last.stars > 30 ? 30 : last.stars) + last.red + last.flowers * 10;
			if (sum == sc) {
				runs[st.file][s] = last;
				runsDirty = true;
				record_save();
				fprintf(stderr, "YI-10: stage %d's best run kept: %d stars, %d red coins, %d flowers (%d)\n", s, last.stars, last.red, last.flowers, sc);
			}
		}
	}
	if (haveFile) memcpy(prevScore, file.score, YI_STAGES), prevFileIdx = st.file;

	/* the panels: drawn again on the hidden copy when the file's save isn't the one they show */
	if (yi && st.map && haveFile && sr && sn >= 0x8000) {
		uint32_t key = fnv(2166136261u, sr + 0x7C00 + 104 * st.file, 104) ^ (uint32_t) st.file;
		pthread_mutex_lock(&lock);
		if (key != panelsKey && key != failedKey && !panelsBusy && !wantPanels && !donePanels) panelsWanted = true, wantedKey = key;
		pthread_mutex_unlock(&lock);
	}

	/* the view: the game's world and cursor, unless the player chose */
	if (st.map) {
		if (st.world != viewWorldGame) userWorld = false, viewWorldGame = st.world;
		if (st.cursor != viewCursorGame) userCard = false, viewCursorGame = st.cursor;
		if (!userWorld) view.world = st.world;
		/* (the cursor on a level, else the level the game is on, if it's in this world) */
		if (!userCard) view.card = st.cursor < 10 ? st.cursor : st.stage / 12 == view.world && st.stage % 12 < 10 ? st.stage % 12 : -1;
		if (!userWorld && !userCard) view.scores = view.scores; /* (SCORE stays as the player left it) */
	}
	view.chalk = strcmp(cfg->yiBackground, "black") != 0;
	view.hand = st.map && view.world == st.world && !tabHover ? st.cursor : -1;
	view.tab = st.map && view.world == st.world && tabHover >= 2 ? (tabHover - 2) / 2 : -1; /* YI-20 */
	/* YI-15: START while the game waits on its map with its cursor on an open level of the world shown */
	view.start = st.mode == 0x22 && !tabHover && view.world == st.world && st.cursor < 10 && st.open[st.world * 12 + st.cursor];
	/* YI-14: the cover, from the game's own map picture each frame while
	 * the game is at full brightness (its scroll's rolls turn as the map
	 * scrolls); in its fades the last one, as bright as the game */
	if (!coverLogo && (frameCount % 120 == 0 || !coverMade)) {
		/* (YI-13's logo, as the logo job made it; tried again now and then till it's there) */
		char lp[1200];
		snprintf(lp, sizeof lp, "%s/logos/%s-r%d.png", cfg->stateDir, emu.gameCode, yiModule.logo->rev);
		int ln = 0;
		coverLogo = stbi_load(lp, &coverLogoW, &coverLogoH, &ln, 4);
	}
	if (((st.mode >= 0x21 && st.mode <= 0x28) || (st.mode == 0x08 && st.map)) && bright == 15 && emu.fb && emu.w == YI_FW && emu.h >= YI_FH) {
		/* (the scroll's edges on its line 106, the first under the cover:
		 * the rolls' outline isn't straight, lines further down differ by
		 * a few pixels; and its left roll's lightest) */
		const uint32_t* row = emu.fb + 106 * YI_FW;
		int L = 0, R = YI_FW - 1;
		while (L < YI_FW && !(row[L] & 0xFFFFFF)) ++L;
		while (R > L && !(row[R] & 0xFFFFFF)) --R;
		int lum = 0;
		for (int yy = 120; yy < 190 && L < YI_FW; ++yy)
			for (int x = L + 2; x < L + 16 && x < YI_FW; ++x) {
				uint32_t c = emu.fb[yy * YI_FW + x];
				int l = (int) (c & 0xFF) + (int) ((c >> 8) & 0xFF) + (int) ((c >> 16) & 0xFF);
				if (l < 3 * 240) lum = l > lum ? l : lum; /* (white left out: the game's L arrow) */
			}
		if (L == 0 && R == YI_FW - 1) {
			yi_map_cover(emu.fb, emu.w, coverLogo, coverLogoW, coverLogoH, &coverTop, coverBase);
			coverBaseLum = lum;
			memcpy(coverPx, coverBase, sizeof coverPx);
			coverMade = coverDirty = true;
		} else if (coverMade) {
			/* YI-14: the game rolling its scroll in (a change of world): the
			 * open cover's rolls moved in with the game's, the paper between
			 * them where it was (the logo too), black outside, as dark as the
			 * game's roll now (the game darkens it with its colours, not its
			 * brightness) */
			int k = coverBaseLum > 0 ? lum * 256 / coverBaseLum : 0;
			k = k > 256 ? 256 : k;
			for (int yy = 0; yy < YI_COVER_H; ++yy) {
				/* (where the rolls are the game's own, 64 lines down below the
				 * panel: each one up to its black outline, the map past it is
				 * left out; their tops, still under the panel, the open
				 * cover's moved in) */
				bool live = yy + 64 >= YI_COVER_H && L < YI_FW;
				const uint32_t* src = emu.fb + (yy + 64) * YI_FW;
				int ls = L, rs = R; /* (the live rolls: [L, ls) and (rs, R]) */
				if (live) {
					/* (black before the roll, its body, its black outline: the map after) */
					int phase = 0;
					while (ls <= R && ls < L + 30) {
						bool blk = !(src[ls] & 0xFFFFFF);
						if (phase == 0 && !blk) phase = 1;
						else if (phase == 1 && blk) phase = 2;
						else if (phase == 2 && !blk) break;
						++ls;
					}
					phase = 0;
					while (rs > ls && rs > R - 30) {
						bool blk = !(src[rs] & 0xFFFFFF);
						if (phase == 0 && !blk) phase = 1;
						else if (phase == 1 && blk) phase = 2;
						else if (phase == 2 && !blk) break;
						--rs;
					}
				}
				for (int x = 0; x < YI_FW; ++x) {
					uint32_t c = 0xFF000000u;
					if (L >= YI_FW || x < L || x > R) c = 0xFF000000u;
					else if (live && (x < ls || x > rs)) {
						/* (inside the open cover's roll moved in: its ragged top kept) */
						uint32_t cb = coverBase[yy * YI_FW + (x < ls ? x - L : x + (YI_FW - 1 - R))];
						coverPx[yy * YI_FW + x] = (cb & 0xFFFFFF) ? src[x] | 0xFF000000u : 0xFF000000u;
						continue;
					} else if (!live && (x < L + 25 || x > R - 24))
						c = coverBase[yy * YI_FW + (x < L + 25 ? x - L : x + (YI_FW - 1 - R))];
					else if (live || (x >= L + 25 && x <= R - 24))
						c = coverBase[yy * YI_FW + x];
					uint32_t r = ((c & 0xFF) * (uint32_t) k) >> 8, g = (((c >> 8) & 0xFF) * (uint32_t) k) >> 8, b = (((c >> 16) & 0xFF) * (uint32_t) k) >> 8;
					coverPx[yy * YI_FW + x] = 0xFF000000u | b << 16 | g << 8 | r;
				}
			}
			coverDirty = true;
		}
	}

	/* YI-14: the game's panel animating: its picture, live, on the top screen's */
	liveOn = (st.mode == 0x24 || st.mode == 0x26 || st.mode == 0x28) && emu.fb && emu.w == YI_FW && emu.h >= YI_FH;
	if (liveOn) yi_live_panel(emu.fb, emu.w, view.chalk, livePx), liveDirty = true;
	if ((!yi && !chalkYi) || nScreens != 2) return;
	SDL_Rect r = screens[other_screen()].rect;
	if (r.w != pageW || r.h != pageH || !pagePx) {
		free(pagePx);
		pagePx = malloc((size_t) r.w * r.h * 4);
		pageW = r.w, pageH = r.h;
		ui_free_image(pageTex);
		pageHash = 0;
	}
	if (!pagePx || !(st.level || st.map)) return;
	if (loading()) {
		/* YI-24: "Loading . . ." written a character at a time, as the game
		 * writes its messages (but slower: a chalk stroke's pace), held,
		 * rubbed out, and again */
		const int per = 8, hold = 90, gap = 20, n = yi_loading_len();
		int t = loadTick++ % (n * per + hold + gap);
		int shown = t < n * per ? t / per + 1 : t < n * per + hold ? n : 0;
		uint32_t h = fnv(2166136261u, &shown, sizeof shown) ^ (uint32_t) view.chalk ^ 0x51ED270Bu;
		if (h == pageHash) return;
		pageHash = h;
		pageLevel = st.level;
		memset(&hits, 0, sizeof hits);
		yi_draw_loading(yi ? yi : chalkYi, view.chalk, shown, pageW, pageH, pagePx);
		pageDirty = true;
		return;
	}
	uint32_t h = fnv(2166136261u, &view, sizeof view);
	h = fnv(h, &st, sizeof st);
	h = fnv(h, &file, sizeof file);
	h = fnv(h, runs[st.file], sizeof runs[0]);
	h = fnv(h, &panelsKey, sizeof panelsKey);
	h ^= (uint32_t) st.level * 0x9E3779B9u;
	if (h == pageHash) return;
	pageHash = h;
	pageLevel = st.level;
	if (st.level) yi_draw_level_page(yi, &st, haveFile ? &file : NULL, &view, pageW, pageH, pagePx, &hits);
	else yi_draw_map_page(yi, &st, haveFile ? &file : NULL, runs[st.file], &view, pageW, pageH, pagePx, &hits);
	pageDirty = true;
}

/* YI-19: black, and the Toadies with Baby Mario on up from the game
 * screen's top: the two screens in millimetres (each one's pixels per inch,
 * the gap between them, screen_gap_mm), as A Link to the Past's title
 * sword comes down (ALTTP-14) */
static bool yi_scene_below(void) {
	return kidBelow;
}

static void draw_kid(int s) {
	ui_fill(s, (SDL_Rect) { 0, 0, pageW, pageH }, (SDL_Color) { 0, 0, 0, 255 });
	const KidPic* p = kidState >= 2 ? kid_pic() : NULL;
	if (!p) return;
	int g = game_screen();
	SDL_Rect img = ui_image_rect(g, picH ? picW : YI_FW, picH ? picH : YI_FH, cfg->scale);
	float k = picH > 0 ? img.h / (float) picH : 1, kx = picW > 0 ? img.w / (float) picW : k;
	float pt = ui_screen_ppi(s), pb = ui_screen_ppi(g), gap = ui_screen_gap_mm();
	float ratio = pt > 0 && pb > 0 ? pt / pb : 1, gapPx = pt > 0 ? gap / 25.4f * pt : 0;
	int w = (int) lroundf(p->w * kx * ratio), h = (int) lroundf(p->h * k * ratio);
	int ty = pageH + (int) lroundf(gapPx + img.y * ratio + kidY * k * ratio);
	int tx = pageW / 2 + (int) lroundf((img.x + p->x * kx - screens[g].rect.w / 2.0f) * ratio);
	if (ty + h <= 0) {
		kidState = 4; /* (off the top screen's top: the logo) */
		return;
	}
	if (ty >= pageH) return;
	int at = (int) (p - kidPics);
	for (int i = 0; i < nViews; ++i) {
		if (kidTex[i]) continue;
		kidTex[i] = SDL_CreateTexture(views[i].ren, SDL_PIXELFORMAT_ABGR8888, SDL_TEXTUREACCESS_STREAMING, KID_W, KID_H);
		if (kidTex[i]) SDL_SetTextureScaleMode(kidTex[i], SDL_ScaleModeNearest), SDL_SetTextureBlendMode(kidTex[i], SDL_BLENDMODE_BLEND);
		kidShown = -1;
	}
	if (at != kidShown) {
		for (int i = 0; i < nViews; ++i)
			if (kidTex[i]) ui_update_texture(kidTex[i], p->px, KID_W * 4);
		kidShown = at;
	}
	ui_image_part(s, kidTex, (SDL_Rect) { 0, 0, p->w, p->h }, (SDL_Rect) { tx, ty, w, h });
}

static void draw_yi(int s) {
	if (!pagePx) return;
	for (int i = 0; i < nViews; ++i) {
		if (pageTex[i]) continue;
		pageTex[i] = SDL_CreateTexture(views[i].ren, SDL_PIXELFORMAT_ABGR8888, SDL_TEXTUREACCESS_STREAMING, pageW, pageH);
		if (pageTex[i]) SDL_SetTextureScaleMode(pageTex[i], SDL_ScaleModeNearest), pageDirty = true;
	}
	if (pageDirty) {
		for (int i = 0; i < nViews; ++i)
			if (pageTex[i]) ui_update_texture(pageTex[i], pagePx, pageW * 4);
		pageDirty = false;
	}
	if (topMode == TOP_BLACK) {
		ui_fill(s, (SDL_Rect) { 0, 0, pageW, pageH }, (SDL_Color) { 0, 0, 0, 255 });
		return;
	}
	if (topMode == TOP_KID) {
		draw_kid(s);
		return;
	}
	ui_image_part(s, pageTex, (SDL_Rect) { 0, 0, pageW, pageH }, (SDL_Rect) { 0, 0, pageW, pageH });
	if (topMode == TOP_MASK) {
		/* YI-21: the game's own window shape over the page, line for line */
		for (int y = 0; y < YI_FH; ++y) {
			int y0 = y * pageH / YI_FH, y1 = (y + 1) * pageH / YI_FH;
			for (int i = 0; i < 3; ++i) {
				int a = maskRow[y][i * 2], b = maskRow[y][i * 2 + 1];
				if (b < a || (i && !a && !b)) continue;
				int x0 = a * pageW / YI_FW, x1 = (b + 1) * pageW / YI_FW;
				ui_fill(s, (SDL_Rect) { x0, y0, x1 - x0, y1 - y0 }, (SDL_Color) { 0, 0, 0, 255 });
			}
		}
	}
	if (topMode == TOP_WIPE) {
		/* (each of the game's rows: its black's reach, across the page at the same share of its width) */
		for (int y = 0; y < fbH; ++y) {
			int y0 = y * pageH / fbH, y1 = (y + 1) * pageH / fbH;
			int x1 = wipeL[y] >= 255 ? pageW : wipeL[y] * pageW / YI_FW;
			if (x1) ui_fill(s, (SDL_Rect) { 0, y0, x1, y1 - y0 }, (SDL_Color) { 0, 0, 0, 255 });
			int x2 = wipeR[y] * pageW / YI_FW;
			if (x2 && x1 < pageW) ui_fill(s, (SDL_Rect) { pageW - x2, y0, x2, y1 - y0 }, (SDL_Color) { 0, 0, 0, 255 });
		}
	}
	/* YI-22: Tap!, on half of each second */
	if (!pageLevel && hits.tap[2] > 0 && yi && (ui_clock_ms() / 500) % 2 == 0) {
		int tw = 0, th = 0;
		yi_tap_word(yi, NULL, &tw, &th);
		for (int i = 0; i < nViews; ++i) {
			if (tapTex[i]) continue;
			tapTex[i] = SDL_CreateTexture(views[i].ren, SDL_PIXELFORMAT_ABGR8888, SDL_TEXTUREACCESS_STREAMING, tw, th);
			if (tapTex[i]) SDL_SetTextureScaleMode(tapTex[i], SDL_ScaleModeNearest), SDL_SetTextureBlendMode(tapTex[i], SDL_BLENDMODE_BLEND);
			tapMade = false;
		}
		if (!tapMade) {
			uint32_t px[64 * 12];
			if (tw <= 64) {
				yi_tap_word(yi, px, &tw, &th);
				for (int i = 0; i < nViews; ++i)
					if (tapTex[i]) ui_update_texture(tapTex[i], px, tw * 4);
				tapMade = true;
			}
		}
		ui_image_part(s, tapTex, (SDL_Rect) { 0, 0, tw, th }, (SDL_Rect) { hits.tap[0], hits.tap[1], hits.tap[2], hits.tap[3] });
	}
	if (liveOn && !pageLevel && hits.panel[2] > 0) {
		for (int i = 0; i < nViews; ++i) {
			if (liveTex[i]) continue;
			liveTex[i] = SDL_CreateTexture(views[i].ren, SDL_PIXELFORMAT_ABGR8888, SDL_TEXTUREACCESS_STREAMING, YI_PAN_W, YI_PAN_H);
			if (liveTex[i]) SDL_SetTextureScaleMode(liveTex[i], SDL_ScaleModeNearest), SDL_SetTextureBlendMode(liveTex[i], SDL_BLENDMODE_BLEND), liveDirty = true;
		}
		if (liveDirty) {
			for (int i = 0; i < nViews; ++i)
				if (liveTex[i]) ui_update_texture(liveTex[i], livePx, YI_PAN_W * 4);
			liveDirty = false;
		}
		ui_image_part(s, liveTex, (SDL_Rect) { 0, 0, YI_PAN_W, YI_PAN_H }, (SDL_Rect) { hits.panel[0], hits.panel[1], hits.panel[2], hits.panel[3] });
	}
	/* YI-17: as bright as the game in its fades */
	if (dimPage && bright < 15)
		ui_fill(s, (SDL_Rect) { 0, 0, pageW, pageH }, (SDL_Color) { 0, 0, 0, (Uint8) (255 - bright * 255 / 15) });
}

static bool in(const int r[4], int x, int y) {
	return r[2] > 0 && x >= r[0] && y >= r[1] && x < r[0] + r[2] && y < r[1] + r[3];
}

/* YI-3: a tap on a tab, SCORE (back), a level */
static int downX, downY;
static bool downOk;
static int yi_touch(const Pointer* p) {
	if (!yi_shown() || p->screen != other_screen()) return 0;
	if (p->kind == 1) {
		downX = p->x, downY = p->y, downOk = true;
		return 1;
	}
	if (p->kind == 3) {
		if (abs(p->x - downX) > 24 || abs(p->y - downY) > 24) downOk = false;
		return 1;
	}
	if (p->kind != 2 || !downOk) return 1;
	downOk = false;
	if (pageLevel) {
		/* YI-23: an item, used with the game's own buttons */
		int at = -1;
		for (int i = 0; i < YI_ITEMS && at < 0; ++i)
			if (in(hits.item[i], p->x, p->y)) at = i;
		for (int b = 0; b < 3 && at < 0; ++b)
			if (in(hits.bar[b], p->x, p->y)) at = hits.barAt[b];
		if (at >= 0 && st.items[at] && st.mode == 0x0F && !itemOff && (st.pause == 0x13 || (st.pause == 0 && !msgUp))) {
			itemTo = at, itemWant = st.items[at], itemStart = false, itemPaused = st.pause == 0x13;
			itemSteps = itemTicks = itemWait = itemGap = 0;
			fprintf(stderr, "YI-23: item %d (%02X) with the game's buttons\n", at + 1, itemWant);
		}
		return 1;
	}
	for (int t = 0; t < 6; ++t) {
		if (in(hits.tab[t], p->x, p->y)) {
			view.world = t, view.card = -1, userWorld = userCard = true;
			pageHash = 0;
			/* YI-20: another world the game has open: the game taken there with its own tabs */
			if (t != st.world && st.mode == 0x22) {
				walkWorld = t, walkTo = -1, walkSteps = 0, walkGap = 0;
				fprintf(stderr, "YI-20: world %d to %d with the game's tabs\n", st.world + 1, t + 1);
			}
			return 1;
		}
	}
	if (view.start && in(hits.start, p->x, p->y)) {
		/* YI-15: START: the game's A, a moment (it enters the level its cursor is on) */
		pressA = 4;
		fprintf(stderr, "YI-15: START: A for the game (stage %d)\n", st.world * 12 + st.cursor);
		return 1;
	}
	if (in(hits.score, p->x, p->y)) {
		view.scores = !view.scores;
		pageHash = 0;
		return 1;
	}
	for (int s = 0; s < 10; ++s) {
		if (in(hits.slot[s], p->x, p->y)) {
			view.card = s, userCard = true;
			/* YI-15: on the world the game shows, an open level: the game's cursor taken there with its D-pad (A then enters it) */
			if (view.world == st.world && st.mode == 0x22 && st.open[st.world * 12 + s] && (mapTiles[s] & 0x0F)) {
				walkTo = s, walkWorld = -1, walkSteps = 0, walkGap = 0;
				fprintf(stderr, "YI-15: the cursor from %d to %d with the game's D-pad\n", st.cursor, s);
			}
			pageHash = 0;
			return 1;
		}
	}
	return 1;
}

/* ---- the module (modules.h) */

/* the second screen: a page (YI-2, YI-6: the page is the screen's size); else the logo (YI-1) */
static bool yi_draw(int s) {
	if (!yi_shown()) return false;
	draw_yi(s);
	/* (its pieces are of several sizes: the lines of a picture the console's height) */
	if (SHADER_ON) ui_shader_over(s, (SDL_Rect) { 0, 0, screens[s].rect.w, screens[s].rect.h }, SNES_H);
	return true;
}

/* over the game's picture (img: where it is on screen s): the map without
 * its panel (YI-14, a cover: not with covers off), and at the pause screen
 * only its title (YI-12) */
static void yi_over_game(int s, SDL_Rect img, bool covers) {
	if (covers && yi_map_cover_on()) yi_draw_map_cover(s, img);
	if (yi_pause_cover()) {
		/* YI-12: the game's pause screen is the second screen's: here
		 * only its PAUSE title, as the game draws it, in the middle */
		ui_fill(s, img, (SDL_Color) { 0, 0, 0, 255 });
		float kx = img.w / (float) picW, ky = img.h / (float) picH;
		int dw = (int) lroundf(YI_TITLE_W * kx), dh = (int) lroundf(YI_TITLE_H * ky);
		game_picture_part(s, (SDL_Rect) { YI_TITLE_X, YI_TITLE_Y, YI_TITLE_W, YI_TITLE_H },
		                  (SDL_Rect) { img.x + (img.w - dw) / 2, img.y + (img.h - dh) / 2, dw, dh });
		if (SHADER_ON) ui_shader_over(s, img, picH);
	}
}

/* a tap on a page: the game's buttons (YI-3; nothing while the logo shows) */
static int yi_page_touch(const Pointer* p) {
	return yi_shown() ? yi_touch(p) : 0;
}

static void yi_state_load(const uint8_t* b, size_t n, bool replay) {
	(void) replay;
	uint32_t sz;
	const uint8_t* d;
	if ((d = blob_find(b, n, "YIRB", &sz))) yi_state_restore(d, sz);
}

/* YI-9, YI-18: the page's and the sounds' settings changed */
static void yi_setting_changed(const char* key) {
	if (!strncmp(key, "yi_", 3)) yi_settings_changed();
}

/* #135, on the Duo: it holds full speed at 2 frames in medium performance
 * mode (15.0 ms a frame; 18.0 and 51 frames a second below it), and with
 * Video clips on, a millisecond more a frame, only in high (13.7 ms; 16.1
 * and 56 in medium); below that it lowers itself to 1 (the owner, Dec 17,
 * 2026, from the Duo's runs and from playing) */
static const char* yi_run_ahead_note(void) {
	if (cfg->runAhead < 2) return NULL;
	const bool clips = cfg->clipSeconds > 0;
	static int said; /* (once each: for a test's log) */
	int which = clips ? 2 : 1;
	if (!(said & which)) {
		said |= which;
		fprintf(stderr, "menu: Run-ahead's note is Yoshi's Island's on the Duo (%s performance mode for 2 frames)\n", clips ? "clips on: high" : "medium");
	}
	return clips ? N_("With Video clips on, Yoshi's Island requires high performance mode on the Duo for 2 frames of run-ahead. Otherwise run-ahead defaults to 1.")
	             : N_("Yoshi's Island requires medium performance mode on the Duo for 2 frames of run-ahead. Otherwise run-ahead defaults to 1.");
}

/* YI-13: what the title's day and night pictures share */
static uint8_t* yi_logo_picture(const char* rom, int* w, int* h, volatile bool* cancel, const char** from) {
	*from = "from the title's day and night";
	return yi_title_logo(rom, w, h, cancel);
}

/* (YI-13: the logo is src/yi.c's, what the title's day and night pictures
 * share; the steps here only say the game has a logo to make, logo_request,
 * and which one: rev) */
static const LogoSteps yiLogo = { .wait = 400, .pressStart = true, .wait2 = 200, .minX = 30, .minY = 15, .maxX = 216, .maxY = 75, .rev = 5 };

/* Super Mario World 2: Yoshi's Island (docs/games/yoshis-island.md): the
 * pages put together from the game's own pictures */
static const char* const yiSettings[] = { "yi_background", "yi_crying", "yi_beeps", NULL }; /* YI-9, YI-18 */
const GameModule yiModule = {
	.sys = SYS_SNES,
	.ids = { "D138F224", "CF98DDAA" }, /* USA 1.0; USA and Asia Rev 1 */
	.name = "Yoshi's Island",
	.title = "Super Mario World 2: Yoshi's Island",
	.helpTitle = "Super Mario World 2: Yoshi's Island",
	.help = N_("On the world map, the level panel to tap (the game's cursor goes there), each level's best run, your lives and items; in a level, the pause screen's tally, your eggs, the countdown and items to tap and use."),
	.secondScreen = true,
	.logoScreen = true,
	.settings = yiSettings,
	.settingsOwn = true,
	.logo = &yiLogo,
	.scene = "the Toadies",
	.open = yi_open,
	.close = yi_close, /* (saves the best runs, YI-10) */
	.textures = yi_textures,
	.cheat_codes = yi_cheat_codes,
	.before_frame = yi_before_frame, /* YI-7: the game's state for the panels' run */
	.keys = yi_keys, /* YI-15: START presses the game's A */
	.tick = yi_tick,
	.draw = yi_draw,
	.draw_over_game = yi_over_game,
	.touch = yi_page_touch,
	.ahead_hold = yi_ahead_hold,
	.scene_below = yi_scene_below, /* #178: the Toadies' cutscene, and the retry question after it */
	.state_save = yi_state_block,
	.state_load = yi_state_load,
	.setting_changed = yi_setting_changed,
	.run_ahead_note = yi_run_ahead_note,
	.logo_picture = yi_logo_picture,
};
