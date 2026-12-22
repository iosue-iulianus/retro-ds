/* Yoshi's Island's part of the harness (tools/retrods-harness.c): the script's
 * commands for it, in a file of its own so that a change here runs its own
 * cases, not every game's (tools/regress_changed.py, #215). */
#include "harness.h"
#include "../src/yi.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* ---- Yoshi's Island (src/yi.c, YI-1 and on) ----
 *   yi art                the hidden copy's runs (YI-7) on a third copy:
 *                         OUTDIR/yi-glyphs.png, then A's battery save's file
 *                         being played: OUTDIR/yi-panels.png (timed)
 *   yi map NAME [WORLD [SCORES [CARD [black]]]]  the overworld page from A
 *   yi level NAME [black] the level page from A (1920 x 1080)
 *   yi save               A's battery save's three files as yi_file reads them
 *   yi state              A's state as yi_state reads it
 *   yi cover NAME         YI-14's cover from A's picture (no logo) */
static Yi* yiArt;
static uint32_t* yiPanels;
static int yiWorlds;
static void yi_cmd(Emu* a, const char* romPath, const char* sub, const char* s2, const char* s3, const char* s4, const char* s5) {
	char path[1200];
	if (!strcmp(sub, "art")) {
		size_t gn = (size_t) YI_FW * YI_FH * YI_GLYPH_PLATES;
		uint32_t* g = malloc(gn * 4);
		Emu e = { 0 };
		out_path(path, sizeof path, "yi-art", ".srm");
		double t0 = now_ms();
		bool ok = g && yi_art_save(path) && emu_open(&e, romPath, path, false) && yi_run_glyphs(&e, g, NULL, NULL);
		emu_close(&e);
		printf("yi art: glyphs %s in %.0f ms\n", ok ? "made" : "NOT made", now_ms() - t0);
		if (!ok) return;
		out_path(path, sizeof path, "yi-glyphs", ".png");
		write_png(path, g, YI_FW, YI_FH * YI_GLYPH_PLATES, YI_FW);
		yi_free(yiArt);
		yiArt = yi_new(g);
		free(g);
		printf("yi art: glyphs %s\n", yiArt ? "check out" : "DON'T check out");
		size_t sn = 0;
		uint8_t* sr = emu_memory(a, EMU_MEM_SRAM, &sn);
		out_path(path, sizeof path, "yi-player", ".srm");
		FILE* f = sr ? fopen(path, "wb") : NULL;
		if (f) fwrite(sr, 1, sn, f), fclose(f);
		/* (A's state, as the app hands the hidden copy the game's: yi art boot boots instead) */
		void* yiState = NULL;
		if (strcmp(s2, "boot")) {
			yiState = malloc(emu_state_size(a));
			if (yiState && !emu_state_save_live(a, 0, yiState)) free(yiState), yiState = NULL;
		}
		size_t pn = (size_t) YI_FW * YI_PANEL_H * 12;
		free(yiPanels);
		yiPanels = calloc(pn, 4);
		Emu p = { 0 };
		YiState st;
		size_t wn = 0;
		const uint8_t* wr = emu_memory(a, EMU_MEM_WRAM, &wn);
		yi_state(wr, wn, &st);
		t0 = now_ms();
		ok = emu_open(&p, romPath, path, false) && yi_run_panels(&p, st.file, st.world, yiState, yiPanels, &yiWorlds, NULL, NULL);
		emu_close(&p);
		printf("yi art: panels %s (worlds %02X, file %d) in %.0f ms\n", ok ? "made" : "NOT made", yiWorlds, st.file + 1, now_ms() - t0);
		free(yiState);
		if (!ok) return;
		out_path(path, sizeof path, "yi-panels", ".png");
		write_png(path, yiPanels, YI_FW, YI_PANEL_H * 12, YI_FW);
		if (yiArt) yi_set_panels(yiArt, yiPanels, yiWorlds);
		return;
	}
	if (!strcmp(sub, "save")) {
		/* yi save: each file of A's battery save as yi_file reads it */
		size_t sn = 0;
		uint8_t* sr = emu_memory(a, EMU_MEM_SRAM, &sn);
		for (int f = 0; f < 3; ++f) {
			YiFile yf;
			yi_file(sr, sn, f, &yf);
			printf("yi save %d used %d lives %d scores", f, yf.used, yf.lives);
			for (int i = 0; i < YI_STAGES; ++i) printf(" %02X", yf.score[i]);
			printf(" items");
			for (int i = 0; i < YI_ITEMS; ++i) printf(" %02X", yf.items[i]);
			printf("\n");
		}
		return;
	}
	if (!strcmp(sub, "state")) {
		/* yi state: A's state as yi_state reads it */
		size_t wn = 0, sn = 0;
		const uint8_t* wr = emu_memory(a, EMU_MEM_WRAM, &wn);
		const uint8_t* sr = emu_memory(a, EMU_MEM_SRAM, &sn);
		YiState st;
		yi_state(wr, wn, &st);
		st.eggs = yi_eggs(sr, sn);
		printf("yi state mode %02X map %d level %d world %d stage %d cursor %d file %d stars %d red %d flowers %d lives %d coins %d eggs %d pause %d items",
		       st.mode, st.map, st.level, st.world, st.stage, st.cursor, st.file, st.stars, st.red, st.flowers, st.lives, st.coins, st.eggs, st.pause);
		for (int i = 0; i < YI_ITEMS; ++i) printf(" %02X", st.items[i]);
		printf("\n");
		return;
	}
	if (!strcmp(sub, "cover")) {
		/* YI-14's cover from A's picture, without the logo: yi cover NAME */
		uint32_t* out = calloc((size_t) YI_FW * YI_COVER_H, 4);
		int lw = 0, lh = 0;
		yi_map_cover(a->fb, a->w, NULL, 0, 0, NULL, out);
		out_path(path, sizeof path, s2, ".png");
		write_png(path, out, YI_FW, YI_COVER_H, YI_FW);
		printf("yi cover %s (logo %dx%d)\n", path, lw, lh);
		free(out);
		return;
	}
	if (!yiArt) {
		printf("yi: run 'yi art' first\n");
		return;
	}
	size_t wn = 0, sn = 0;
	const uint8_t* w = emu_memory(a, EMU_MEM_WRAM, &wn);
	const uint8_t* sr = emu_memory(a, EMU_MEM_SRAM, &sn);
	YiState st;
	YiFile f;
	yi_state(w, wn, &st);
	st.eggs = yi_eggs(sr, sn);
	yi_file(sr, sn, st.file, &f);
	const int W = 1920, H = 1080;
	uint32_t* px = calloc((size_t) W * H, 4);
	YiView v = { .chalk = true, .world = st.world, .scores = false, .card = st.cursor < 10 ? st.cursor : -1, .hand = st.cursor, .tab = -1, .start = true };
	if (!strcmp(sub, "map")) {
		if (*s3) v.world = atoi(s3);
		if (*s4) v.scores = atoi(s4);
		if (*s5) v.card = atoi(s5);
		YiRun runs[YI_STAGES];
		memset(runs, 0xFF, sizeof runs);
		/* (a made-up run for the card's level, adding up to its score, to see the rows) */
		int stage = v.world * 12 + (v.card >= 0 ? v.card : 0), sc = f.score[stage] & 0x7F;
		if (f.score[stage] & 0x80) {
			int fl = sc >= 50 ? 5 : sc / 10, rest = sc - fl * 10, s = rest > 30 ? 30 : rest;
			runs[stage] = (YiRun) { (uint8_t) s, (uint8_t) (rest - s), (uint8_t) fl };
		}
		YiHits hits;
		yi_draw_map_page(yiArt, &st, &f, runs, &v, W, H, px, &hits);
	} else if (!strcmp(sub, "level")) {
		if (!strcmp(s3, "black")) v.chalk = false;
		YiHits hits;
		v.items = st.pause >= 0x0C;
		yi_draw_level_page(yiArt, &st, &f, &v, W, H, px, &hits);
	}
	out_path(path, sizeof path, s2, ".png");
	write_png(path, px, W, H, W);
	printf("yi %s %s: mode %02X world %d stage %d cursor %d file %d stars %d red %d flowers %d\n", sub, path, st.mode, st.world + 1, st.stage,
	       st.cursor, st.file + 1, st.stars, st.red, st.flowers);
	free(px);
}

static int script(Emu* e, const char* rom, const HarnessLine* l) {
	if (strcmp(l->cmd, "yi")) return HARNESS_NOT_MINE;
	yi_cmd(e, rom, l->s1, l->s2, l->s3, l->s4, l->s5);
	return 0;
}

const HarnessGame harnessYi = { .script = script };
