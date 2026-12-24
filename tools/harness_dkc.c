/* Donkey Kong Country's part of the harness (tools/retrods-harness.c): the
 * script's commands for it, in a file of its own so that a change here runs
 * its own cases, not every game's (tools/regress_changed.py, #215).
 *
 *   dkc state              what the second screen shows now, as text (src/dkc.c)
 *   dkc page NAME [W H]    the page as the second screen shows it (NAME.png,
 *                          1280 x 960 unless given)
 *   dkc tables             each world's levels with their bonus rooms, from
 *                          the cartridge
 *   dkc art NAME           all the pages' art in one picture (NAME.png), and
 *                          where each piece is in it; magenta: clear
 *   dkc title NAME         the logo: the title screen's picture (NAME.png)
 *   dkc look N             the world the player looks at on a map, from 0; -1
 *                          the Kongs' (DKC-12)
 *   dkc hide on|off        DKC-7: the game's own counters left out of its
 *                          picture from the next frame on, or drawn again */
#include "harness.h"
#include "../src/dkc.h"
#include "png.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static Dkc* dkc;
static bool hiding;
static int look = -1;

static bool opened(const char* romPath) {
	if (dkc) return true;
	size_t n = 0;
	uint8_t* rom = emu_rom_read_played(romPath, &n, NULL, NULL, NULL);
	dkc = rom ? dkc_new(rom, n) : NULL;
	free(rom);
	if (!dkc) fprintf(stderr, "dkc: not a ROM it knows\n");
	return dkc != NULL;
}

static void picture(const char* name, const uint32_t* px, int w, int h) {
	char path[1200];
	out_path(path, sizeof path, name, ".png");
	if (!write_png(path, px, w, h, w)) fprintf(stderr, "can't write %s\n", path);
}

/* the page's pieces put down as the app's renderer does: whole pixels, a
 * clear one leaves what's under it */
static void draw(const DkcState* st, int w, int h, uint32_t* px) {
	static DkcQuad q[DKC_QUADS];
	int aw, ah, slides, n = dkc_layout(dkc, st, w, h, q, &slides);
	const uint32_t* a = dkc_atlas(dkc, &aw, &ah);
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
	printf("dkc piece %s %d at %d,%d %dx%d\n", name, i, x, y, w, h);
}

static void rooms(int found, int n, int which) {
	if (n) printf(" rooms %d/%d", found, n);
	else printf(" no rooms");
	if (found) {
		printf(" (");
		for (int i = 0; i < n; ++i) printf("%c", which >> i & 1 ? '1' + i : '-');
		printf(")");
	}
}

static int script(Emu* e, const char* rom, const HarnessLine* l) {
	if (strcmp(l->cmd, "dkc")) return HARNESS_NOT_MINE;
	if (!opened(rom)) return 0;
	size_t n = 0;
	const uint8_t* w = emu_memory(e, EMU_MEM_WRAM, &n);
	if (!w || n < 0x20000) return 0;
	char name[DKC_NAME];
	DkcState st;
	if (!strcmp(l->s1, "look")) {
		look = atoi(l->s2);
		return 0;
	}
	dkc_state(dkc, w, look, &st);
	if (!strcmp(l->s1, "state")) {
		if (st.page == DKC_NONE) printf("dkc logo\n");
		if (st.page == DKC_LEVEL) {
			dkc_level_name(dkc, st.level, name);
			printf("dkc level %s%s", name, st.boss ? " (boss)" : "");
			rooms(st.found, st.rooms, st.which);
			printf(" letters %c%c%c%c", st.letters & 8 ? 'K' : '-', st.letters & 4 ? 'O' : '-', st.letters & 2 ? 'N' : '-', st.letters & 1 ? 'G' : '-');
			printf(" tokens %d %d %d %d", st.tokens[0], st.tokens[1], st.tokens[2], st.tokens[3]);
		}
		if (st.page == DKC_WORLD) {
			dkc_world_name(dkc, st.world, name);
			printf("dkc world %s", name);
		}
		if (st.page != DKC_NONE) printf(" bananas %d lives %d", st.bananas, st.lives);
		if (st.page == DKC_WORLD) printf(" done %d%% worlds %02X", st.percent, st.worlds);
		if (st.page != DKC_NONE) printf("\ndkc pics banana %d balloon %d head %d sparkle %d off %X flying %d %d %d %d\n", st.bananaPic, st.balloonPic, st.headPic, st.sparkle, (unsigned) st.lettersOff, st.fly[0], st.fly[1], st.fly[2], st.fly[3]);
		for (int i = 0; i < st.nRows; ++i) {
			dkc_level_name(dkc, st.row[i].level, name);
			printf("dkc row %s %s%s", st.row[i].head == DKC_KREMLING ? "Kremling" : st.row[i].head == DKC_DIDDY ? "Diddy" : "Donkey", name, st.row[i].full ? "!" : "");
			rooms(st.row[i].found, st.row[i].rooms, st.row[i].which);
			printf("\n");
		}
	} else if (!strcmp(l->s1, "page")) {
		int W = *l->s3 ? atoi(l->s3) : 1280, H = *l->s4 ? atoi(l->s4) : 960;
		uint32_t* px = malloc((size_t) W * (size_t) H * 4);
		for (int i = 0; i < W * H; ++i) px[i] = 0xFF000000u;
		draw(&st, W, H, px);
		picture(l->s2, px, W, H);
		free(px);
	} else if (!strcmp(l->s1, "tables")) {
		printf("dkc version %s\n", dkc_version(dkc));
		for (int i = 0; i < 6; ++i) {
			DkcRow r[DKC_ROWS];
			int k = dkc_world_levels(dkc, i, r);
			dkc_world_name(dkc, i, name);
			printf("dkc world %d %s\n", i + 1, name);
			for (int j = 0; j < k; ++j) {
				dkc_level_name(dkc, r[j].level, name);
				printf("dkc place %02X %s", r[j].level, name);
				rooms(0, r[j].rooms, 0);
				printf("\n");
			}
		}
	} else if (!strcmp(l->s1, "art")) {
		int aw, ah;
		const uint32_t* a = dkc_atlas(dkc, &aw, &ah);
		uint32_t* seen = malloc((size_t) aw * (size_t) ah * 4); /* (the picture has no clear pixels: magenta) */
		for (int i = 0; i < aw * ah; ++i) seen[i] = a[i] >> 24 ? a[i] : 0xFFFF00FFu;
		picture(l->s2, seen, aw, ah);
		free(seen);
		dkc_pieces(dkc, piece);
	} else if (!strcmp(l->s1, "title")) {
		int tw, th;
		uint32_t* t = dkc_title(dkc, &tw, &th);
		if (t) picture(l->s2, t, tw, th);
		free(t);
	} else if (!strcmp(l->s1, "hide")) {
		int r[DKC_HIDE][7];
		hiding = !strcmp(l->s2, "on");
		bool can = emu_hide_sprites(e, r, hiding ? dkc_hide(dkc, w, r) : 0);
		printf("dkc hide %s%s\n", hiding ? "on" : "off", can ? "" : ": the core can't");
	} else {
		fprintf(stderr, "dkc: state, page NAME [W H], tables, art NAME, title NAME, look N, hide on|off\n");
	}
	return 0;
}

static void after_frame(Emu* e) {
	if (!hiding || e != &inst[0]) return;
	size_t n = 0;
	const uint8_t* w = emu_memory(e, EMU_MEM_WRAM, &n);
	int r[DKC_HIDE][7];
	if (w && n >= 0x20000) emu_hide_sprites(e, r, dkc_hide(dkc, w, r));
}

const HarnessGame harnessDkc = { .script = script, .frame = after_frame };
