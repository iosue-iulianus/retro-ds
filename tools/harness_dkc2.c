/* Donkey Kong Country 2's part of the harness (tools/retrods-harness.c): the
 * script's commands for it, in a file of its own so that a change here runs
 * its own cases, not every game's (tools/regress_changed.py, #215).
 *
 *   dkc2 state              what the second screen shows now, as text (src/dkc2.c)
 *   dkc2 page NAME [W H]    the page as the second screen shows it (NAME.png,
 *                           1280 x 960 unless given)
 *   dkc2 tables             each world's levels with their bonus rooms, from
 *                           the cartridge
 *   dkc2 art NAME           all the pages' art in one picture (NAME.png), and
 *                           where each piece is in it; magenta: clear
 *   dkc2 title NAME         the logo: the title screen's picture (NAME.png)
 *   dkc2 look N             the world the player looks at on a map, from 0; -1
 *                           the Kongs' (DKC2-11)
 *   dkc2 hide on|off        DKC2-7: the game's own counters left out of its
 *                           picture from the next frame on, or drawn again */
#include "harness.h"
#include "../src/dkc2.h"
#include "png.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static Dkc2* dkc2;
static bool hiding;
static int look = -1;

static bool opened(const char* romPath) {
	if (dkc2) return true;
	size_t n = 0;
	uint8_t* rom = emu_rom_read_played(romPath, &n, NULL, NULL, NULL);
	dkc2 = rom ? dkc2_new(rom, n) : NULL;
	free(rom);
	if (!dkc2) fprintf(stderr, "dkc2: not a ROM it knows\n");
	return dkc2 != NULL;
}

static void picture(const char* name, const uint32_t* px, int w, int h) {
	char path[1200];
	out_path(path, sizeof path, name, ".png");
	if (!write_png(path, px, w, h, w)) fprintf(stderr, "can't write %s\n", path);
}

/* the page's pieces put down as the app's renderer does: whole pixels, a
 * clear one leaves what's under it */
static void draw(const Dkc2State* st, int w, int h, uint32_t* px) {
	static Dkc2Quad q[DKC2_QUADS];
	int aw, ah, slides, n = dkc2_layout(dkc2, st, w, h, q, &slides);
	const uint32_t* a = dkc2_atlas(dkc2, &aw, &ah);
	for (int i = 0; i < n; ++i) {
		for (int y = 0; y < q[i].h; ++y) {
			int Y = q[i].y + y;
			if (Y < 0 || Y >= h) continue;
			for (int x = 0; x < q[i].w; ++x) {
				int X = q[i].x + x;
				uint32_t c = a[(q[i].sy + y * q[i].sh / q[i].h) * aw + q[i].sx + x * q[i].sw / q[i].w];
				if (X >= 0 && X < w && c >> 24) px[Y * w + X] = c;
			}
		}
	}
}

static void piece(const char* name, int i, int x, int y, int w, int h) {
	printf("dkc2 piece %s %d at %d,%d %dx%d\n", name, i, x, y, w, h);
}

static void rooms(int won, int n, int which) {
	if (n) printf(" rooms %d/%d", won, n);
	else printf(" no rooms");
	if (won) {
		printf(" (");
		for (int i = 0; i < n; ++i) printf("%c", which >> i & 1 ? '1' + i : '-');
		printf(")");
	}
}

static int script(Emu* e, const char* rom, const HarnessLine* l) {
	if (strcmp(l->cmd, "dkc2")) return HARNESS_NOT_MINE;
	if (!opened(rom)) return 0;
	size_t n = 0;
	const uint8_t* w = emu_memory(e, EMU_MEM_WRAM, &n);
	if (!w || n < 0x20000) return 0;
	static const char* const HEAD[DKC2_HEADS] = { "Diddy", "Dixie", "Kremling", "Boss" };
	char name[DKC2_NAME];
	static Dkc2State st; /* (between two screens the last page stays, as in the app) */
	Dkc2State now;
	if (!strcmp(l->s1, "look")) {
		look = atoi(l->s2);
		return 0;
	}
	dkc2_state(dkc2, w, look, st.page, &now);
	if (now.page != DKC2_SAME) st = now;
	if (!strcmp(l->s1, "state")) {
		if (now.page == DKC2_SAME) printf("dkc2 as it was\n");
		else if (st.page == DKC2_NONE) printf("dkc2 logo\n");
		else {
			if (st.page == DKC2_LEVEL) {
				dkc2_level_name(dkc2, st.level, st.french, name);
				printf("dkc2 level %s%s", name, st.boss ? " (boss)" : "");
				rooms(st.won, st.rooms, st.which);
				printf(" letters %c%c%c%c dk %d", st.letters & 1 ? 'K' : '-', st.letters & 2 ? 'O' : '-', st.letters & 4 ? 'N' : '-', st.letters & 8 ? 'G' : '-', st.dk);
			} else {
				dkc2_world_name(dkc2, st.world, st.french, name);
				printf("dkc2 world %s", name);
			}
			printf(" bananas %d lives %d coins %d %d %d", st.bananas, st.lives, st.bananaCoins, st.kremkoins, st.dkCoins);
			if (st.page == DKC2_WORLD) printf(" done %d%% worlds %02X", st.percent, st.worlds);
			printf("\ndkc2 pics banana %d coin %d kremkoin %d head %d letter %d off %X flying %d %d %d %d\n", st.bananaPic, st.coinPic, st.smallKremPic, st.headPic, st.letterPic, (unsigned) st.lettersOff, st.fly[0], st.fly[1], st.fly[2], st.fly[3]);
			for (int i = 0; i < st.nRows; ++i) {
				dkc2_level_name(dkc2, st.row[i].level, st.french, name);
				printf("dkc2 row %s %s%s%s", HEAD[st.row[i].head], name, st.row[i].full ? "!" : "", st.row[i].dk ? " DK" : "");
				rooms(st.row[i].won, st.row[i].rooms, st.row[i].which);
				printf("\n");
			}
		}
	} else if (!strcmp(l->s1, "page")) {
		int W = *l->s3 ? atoi(l->s3) : 1280, H = *l->s4 ? atoi(l->s4) : 960;
		uint32_t* px = malloc((size_t) W * (size_t) H * 4);
		for (int i = 0; i < W * H; ++i) px[i] = 0xFF000000u;
		draw(&st, W, H, px);
		picture(l->s2, px, W, H);
		free(px);
	} else if (!strcmp(l->s1, "tables")) {
		printf("dkc2 version %s\n", dkc2_version(dkc2));
		for (int i = 0; i < DKC2_WORLDS; ++i) {
			Dkc2Row r[DKC2_ROWS];
			int k = dkc2_world_levels(dkc2, i, r);
			for (int f = 0; f < 2; ++f) dkc2_world_name(dkc2, i, f, name), printf(f ? " / %s\n" : "dkc2 world %s", name);
			for (int j = 0; j < k; ++j) {
				uint8_t in[DKC2_ROOMS];
				int m = dkc2_rooms(dkc2, r[j].level, in);
				for (int f = 0; f < 2; ++f) dkc2_level_name(dkc2, r[j].level, f, name), f ? printf(" / %s", name) : printf("dkc2 place %02X %s", r[j].level, name);
				printf(" |");
				for (int q = 0; q < m; ++q) printf(" %02X", in[q]);
				printf("\n");
			}
		}
	} else if (!strcmp(l->s1, "art")) {
		int aw, ah;
		const uint32_t* a = dkc2_atlas(dkc2, &aw, &ah);
		uint32_t* seen = malloc((size_t) aw * (size_t) ah * 4); /* (the picture has no clear pixels: magenta) */
		for (int i = 0; i < aw * ah; ++i) seen[i] = a[i] >> 24 ? a[i] : 0xFFFF00FFu;
		picture(l->s2, seen, aw, ah);
		free(seen);
		dkc2_pieces(dkc2, piece);
	} else if (!strcmp(l->s1, "title")) {
		int tw, th;
		uint32_t* t = dkc2_title(dkc2, &tw, &th);
		if (t) picture(l->s2, t, tw, th);
		free(t);
	} else if (!strcmp(l->s1, "hide")) {
		int r[DKC2_HIDE][7];
		hiding = !strcmp(l->s2, "on");
		bool can = emu_hide_sprites(e, r, hiding ? dkc2_hide(dkc2, w, r) : 0);
		printf("dkc2 hide %s%s\n", hiding ? "on" : "off", can ? "" : ": the core can't");
	} else {
		fprintf(stderr, "dkc2: state, page NAME [W H], tables, art NAME, title NAME, look N, hide on|off\n");
	}
	return 0;
}

static void after_frame(Emu* e) {
	if (!hiding || e != &inst[0]) return;
	size_t n = 0;
	const uint8_t* w = emu_memory(e, EMU_MEM_WRAM, &n);
	int r[DKC2_HIDE][7];
	if (w && n >= 0x20000) emu_hide_sprites(e, r, dkc2_hide(dkc2, w, r));
}

const HarnessGame harnessDkc2 = { .script = script, .frame = after_frame };
