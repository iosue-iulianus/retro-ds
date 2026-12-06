/* Super Mario World 2: Yoshi's Island's second screen in a play session
 * (docs/games/yoshis-island.md, YI-1 to 11): on the world map the
 * overworld page, in a level the level page, elsewhere the logo. The art
 * is made on a hidden core copy on a thread of its own (YI-7): the glyph
 * sheet once per ROM, the player's world panels whenever the file's save
 * changes; both kept as pictures. RetroDS's own record, each level's best
 * run (YI-10), is kept here: beside the battery save and in save states,
 * never in the save. Nothing is written to the game. */
#include "game_screens.h"
#include "writes.h"
#include "yi.h"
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

bool yiOn;                /* the game is Yoshi's Island */
static Yi* yi;            /* the pieces, once the glyph sheet is made */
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
enum { TOP_PAGE, TOP_BLACK, TOP_WIPE, TOP_LOGO };
static int topMode;
static uint8_t wipeL[YI_FH], wipeR[YI_FH];
static int fbH = YI_FH;
static int bright = 15; /* the game's brightness ($7E0200: 0 to 15, 0 in forced blank) */
static bool dimPage;    /* the page as bright as the game (its fades) */
static bool codesOn;   /* YI-18: the codes given to the core */
static int pressA;     /* YI-15: frames left of the game's A held (START's tap) */
/* YI-14: the game screen's map without its panel */
static uint32_t coverPx[YI_FW * YI_COVER_H];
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
void yi_state_block(Blob* b) {
	if (yiOn) blob_section(b, "YIRB", runs, sizeof runs);
}
/* a state brings the runs kept when it was made; a run kept since that
 * scores higher stays */
void yi_state_restore(const uint8_t* d, uint32_t n) {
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
			if (ok) e.cancel = &cancel, ok = yi_run_glyphs(&e, g);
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

static void start_worker(void) {
	if (workerOn) return;
	stopping = cancel = false;
	workerOn = pthread_create(&worker, NULL, work, NULL) == 0;
}

static uint32_t fnv(uint32_t h, const void* d, size_t n) {
	for (size_t i = 0; i < n; ++i) h = (h ^ ((const uint8_t*) d)[i]) * 16777619u;
	return h;
}

void yi_open(const char* rom) {
	yi_close();
	if (!yi_is(emu.gameCode)) return;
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
	if (yi) {
		uint32_t* p = png_in(panelPath, YI_FW, YI_PANEL_H * 12);
		char k[1200];
		snprintf(k, sizeof k, "%s.key", panelPath);
		FILE* kf = fopen(k, "r");
		unsigned key = 0, worlds = 0;
		if (p && kf && fscanf(kf, "%x %x", &key, &worlds) == 2) {
			yi_set_panels(yi, p, (int) worlds), panelsKey = key;
			lastPanels = p, lastWorlds = (int) worlds, p = NULL; /* (the thread's copy: a new run's worlds go into it) */
		}
		if (kf) fclose(kf);
		free(p);
	}
	start_worker();
	if (!yi) {
		pthread_mutex_lock(&lock);
		wantGlyphs = true;
		pthread_cond_signal(&cond);
		pthread_mutex_unlock(&lock);
	}
	view = (YiView) { .chalk = true, .world = 0, .card = -1 };
	fprintf(stderr, "second screen: drawn by RetroDS (Yoshi's Island's pages)%s\n", yi ? "" : ", the art being made");
}

void yi_close(void) {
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
	free(donePanels), donePanels = NULL;
	free(lastPanels), lastPanels = NULL, lastWorlds = 0;
	wantGlyphs = wantPanels = panelsBusy = glyphsFailed = false;
	yi_free(yi);
	yi = NULL;
	ui_free_image(pageTex);
	ui_free_image(coverTex);
	ui_free_image(liveTex);
	liveOn = false;
	coverMade = false;
	if (coverLogo) stbi_image_free(coverLogo), coverLogo = NULL;
	free(pagePx);
	pagePx = NULL;
	pageW = pageH = 0;
	pageHash = 0, panelsKey = failedKey = 0;
	yiOn = codesOn = false;
	userWorld = userCard = false;
	lastStage = prevFileIdx = -1;
	pressA = 0;
	topMode = TOP_PAGE;
}

void yi_textures(void) {
	ui_free_image(pageTex);
	ui_free_image(coverTex);
	ui_free_image(liveTex);
	liveDirty = liveOn;
	coverDirty = coverMade;
	pageDirty = pagePx != NULL;
}

static int other_screen(void) {
	return nScreens == 2 ? 1 - game_screen() : 0;
}

bool yi_shown(void) {
	return yiOn && yi && pagePx && nScreens == 2 && topMode != TOP_LOGO && (st.level || (st.map && yi_has_panels(yi)));
}

/* Just before a frame, with its keys (game.c): the game's state for the
 * panels run, taken as the bug report's snapshots are (emu_state_save_live:
 * the game left exactly where it would have been) */
void yi_before_frame(uint32_t keys) {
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
}

bool yi_map_cover_on(void) {
	/* (on the map, and while the game comes back to it and animates its panel: YI-14) */
	return yi_shown() && !pageLevel && coverMade && st.mode >= 0x21 && st.mode <= 0x28;
}
/* YI-14: over the game's picture (img: where it is on screen s) */
void yi_draw_map_cover(int s, SDL_Rect img) {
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
	ui_image_part(s, coverTex, (SDL_Rect) { 0, 0, YI_FW, YI_COVER_H }, (SDL_Rect) { img.x, img.y, img.w, (int) lroundf(YI_COVER_H * ky) });
}

/* the keys before the game gets them (game.c): START's A (YI-15) */
uint32_t yi_keys(uint32_t keys) {
	if (pressA > 0) {
		--pressA;
		if (st.mode == 0x22) keys |= K_A;
	}
	return keys;
}

bool yi_pause_cover(void) {
	return yi_shown() && pageLevel && yi_pause_screen(&st);
}

/* YI-18: a sound the player turned off: the game's code changed where it
 * starts it, as a Game Genie would (the core's cheat codes: the ROM as
 * read, never its file; each only where the ROM has the byte expected) */
void yi_cheat_codes(Emu* e) {
	if (!yiOn) return;
	codesOn = true;
	if (!cfg->yiCrying) {
		/* ($06C64C: the bubble's BNE past the cry, sound $44, made BRA: on to where the BNE went) */
		const char* c[] = { "06c64c=d0?80" };
		emu_cheats_add(e, "YI-18 crying", c, 1);
	}
	if (!cfg->yiBeeps) {
		/* ($01C27B: JSL push_sound_queue for $57 / $58, made BRA +2: on past it) */
		const char* c1[] = { "01c27b=22?80" }, *c2[] = { "01c27c=d2?02" };
		emu_cheats_add(e, "YI-18 beeps", c1, 1);
		emu_cheats_add(e, "YI-18 beeps", c2, 1);
	}
	fprintf(stderr, "YI-18: crying %s, beeps %s\n", cfg->yiCrying ? "on" : "off", cfg->yiBeeps ? "on" : "off");
}

void yi_settings_changed(void) {
	game_cheats_apply();
	pageHash = 0;
	yi_tick();
}

/* once a frame, after the game's */
void yi_tick(void) {
	if (!yiOn) return;
	if (!codesOn) game_cheats_apply(); /* (YI-18: once the game is up) */
	/* what the thread made */
	pthread_mutex_lock(&lock);
	if (doneGlyphs) {
		yi_free(yi);
		yi = yi_new(doneGlyphs);
		free(doneGlyphs), doneGlyphs = NULL;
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
		if (retry || (fadeOut && was == TOP_LOGO)) topMode = TOP_LOGO;
		else if (m == 0x0C) topMode = TOP_BLACK;
		else if (m == 0x0D) topMode = TOP_WIPE, flags = YI_WIPE_BOTH; /* (the star after a door or pipe) */
		else if (m == 0x0E) topMode = TOP_WIPE, flags = YI_WIPE_STEP | YI_WIPE_SMOOTH;
		else if (m == 0x11 || m == 0x12) topMode = TOP_WIPE, flags = YI_WIPE_SMOOTH;
		else topMode = TOP_PAGE;
		/* (on the map the game's brightness always: it fades out there into a level; in a level only in its fades: the pause screen darkens the game too) */
		dimPage = st.map || fadeOut;
		if (topMode == TOP_WIPE && emu.fb && emu.w == YI_FW)
			fbH = emu.h < YI_FH ? emu.h : YI_FH, yi_wipe_profile(emu.fb, emu.w, fbH, flags, wipeL, wipeR);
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
	view.hand = st.map && view.world == st.world ? st.cursor : -1;
	/* YI-15: START while the game waits on its map with its cursor on an open level of the world shown */
	view.start = st.mode == 0x22 && view.world == st.world && st.cursor < 10 && st.open[st.world * 12 + st.cursor];
	/* YI-14: the cover, from the game's own map picture each frame while
	 * the game is at full brightness (its scroll's rolls turn as the map
	 * scrolls); in its fades the last one, as bright as the game */
	if (!coverLogo && (frameCount % 120 == 0 || !coverMade)) {
		/* (YI-13's logo, as the logo job made it; tried again now and then till it's there) */
		char lp[1200];
		const MapProfile* pr = profile_find(emu.gameCode);
		snprintf(lp, sizeof lp, "%s/logos/%s-r%d.png", cfg->stateDir, emu.gameCode, pr ? pr->logo.rev : 0);
		int ln = 0;
		coverLogo = stbi_load(lp, &coverLogoW, &coverLogoH, &ln, 4);
	}
	if (st.mode >= 0x21 && st.mode <= 0x28 && bright == 15 && emu.fb && emu.w == YI_FW && emu.h >= YI_FH) {
		yi_map_cover(emu.fb, emu.w, coverLogo, coverLogoW, coverLogoH, coverPx);
		coverMade = coverDirty = true;
	}

	/* YI-14: the game's panel animating: its picture, live, on the top screen's */
	liveOn = (st.mode == 0x24 || st.mode == 0x26 || st.mode == 0x28) && emu.fb && emu.w == YI_FW && emu.h >= YI_FH;
	if (liveOn) yi_live_panel(emu.fb, emu.w, view.chalk, livePx), liveDirty = true;
	if (!yi || nScreens != 2) return;
	SDL_Rect r = screens[other_screen()].rect;
	if (r.w != pageW || r.h != pageH || !pagePx) {
		free(pagePx);
		pagePx = malloc((size_t) r.w * r.h * 4);
		pageW = r.w, pageH = r.h;
		ui_free_image(pageTex);
		pageHash = 0;
	}
	if (!pagePx || !(st.level || st.map)) return;
	uint32_t h = fnv(2166136261u, &view, sizeof view);
	h = fnv(h, &st, sizeof st);
	h = fnv(h, &file, sizeof file);
	h = fnv(h, runs[st.file], sizeof runs[0]);
	h = fnv(h, &panelsKey, sizeof panelsKey);
	h ^= (uint32_t) st.level * 0x9E3779B9u;
	if (h == pageHash) return;
	pageHash = h;
	pageLevel = st.level;
	if (st.level) yi_draw_level_page(yi, &st, haveFile ? &file : NULL, &view, pageW, pageH, pagePx);
	else yi_draw_map_page(yi, &st, haveFile ? &file : NULL, runs[st.file], &view, pageW, pageH, pagePx, &hits);
	pageDirty = true;
}

void draw_yi(int s) {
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
	ui_image_part(s, pageTex, (SDL_Rect) { 0, 0, pageW, pageH }, (SDL_Rect) { 0, 0, pageW, pageH });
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
int yi_touch(const Pointer* p) {
	if (!yi_shown() || p->screen != other_screen()) return 0;
	if (p->kind == 1) {
		downX = p->x, downY = p->y, downOk = true;
		return 1;
	}
	if (p->kind == 3) {
		if (abs(p->x - downX) > 24 || abs(p->y - downY) > 24) downOk = false;
		return 1;
	}
	if (p->kind != 2 || !downOk || pageLevel) return 1;
	downOk = false;
	for (int t = 0; t < 6; ++t) {
		if (in(hits.tab[t], p->x, p->y)) {
			view.world = t, view.card = -1, userWorld = userCard = true;
			pageHash = 0;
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
			/* YI-15: on the world the game shows, an open level: the game's cursor moved there (A then enters it) */
			if (view.world == st.world && st.mode == 0x22 && st.open[st.world * 12 + s]) {
				static const WriteRange ok[] = { { 0x7E1112, 1, "the map's cursor (YI-15)" } };
				Write w[1] = { { 0x7E1112, (uint8_t) s } };
				emu_apply(&emu, "YI-15 the map's cursor", w, 1, ok, 1);
			}
			pageHash = 0;
			return 1;
		}
	}
	return 1;
}
