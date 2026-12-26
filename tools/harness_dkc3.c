/* Donkey Kong Country 3's part of the harness (tools/retrods-harness.c): the
 * script's commands for it, in a file of its own so that a change here runs
 * its own cases, not every game's (tools/regress_changed.py, #215).
 *
 *   dkc3 state              what the second screen shows now, as text (src/dkc3.c)
 *   dkc3 page NAME [W H]    the page as the second screen shows it (NAME.png,
 *                           1280 x 960 unless given)
 *   dkc3 tables             each world's levels with their bonus rooms, from
 *                           the cartridge
 *   dkc3 art NAME           all the pages' art in one picture (NAME.png), and
 *                           where each piece is in it; magenta: clear
 *   dkc3 title NAME         the logo: the title screen's picture (NAME.png)
 *   dkc3 look N             the page the player looks at outside a level: 0 the
 *                           status page, 1 and on a world, -1 the game's own
 *                           (DKC3-10)
 *   dkc3 backdrop N         what the pages have behind them (DKC3-16): 0 the
 *                           television, 1 the mountains, 2 the file
 *                           select, 3 the world's map
 *   dkc3 watch on|off       each frame whose page isn't the last one's, with
 *                           what the game has up (DKC3-1)
 *   dkc3 hide on|off        DKC3-8: the game's own counters left out of its
 *                           picture from the next frame on, or drawn again */
#include "harness.h"
#include "../src/dkc3.h"
#include "png.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static Dkc3* dkc3;
static bool hiding;
static int look = -1;

static bool opened(const char* romPath) {
	if (dkc3) return true;
	size_t n = 0;
	uint8_t* rom = emu_rom_read_played(romPath, &n, NULL, NULL, NULL);
	dkc3 = rom ? dkc3_new(rom, n) : NULL;
	free(rom);
	if (!dkc3) fprintf(stderr, "dkc3: not a ROM it knows\n");
	return dkc3 != NULL;
}

static void picture(const char* name, const uint32_t* px, int w, int h) {
	char path[1200];
	out_path(path, sizeof path, name, ".png");
	if (!write_png(path, px, w, h, w)) fprintf(stderr, "can't write %s\n", path);
}

/* the page's pieces put down as the app's renderer does: whole pixels, a
 * clear one leaves what's under it */
static void draw(const Dkc3State* st, int w, int h, uint32_t* px) {
	static Dkc3Quad q[DKC3_QUADS];
	int aw, ah, slides, n = dkc3_layout(dkc3, st, w, h, q, &slides);
	const uint32_t* a = dkc3_atlas(dkc3, &aw, &ah);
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
	printf("dkc3 piece %s %d at %d,%d %dx%d\n", name, i, x, y, w, h);
}

static void rooms(int won, int n) {
	if (n) printf(" rooms %d/%d", won, n);
	else printf(" no rooms");
}

static const char* const PAGE[] = { "logo", "level", "list", "status", "as it was" };
static bool watching;
static int frames;

static int script(Emu* e, const char* rom, const HarnessLine* l) {
	if (strcmp(l->cmd, "dkc3")) return HARNESS_NOT_MINE;
	if (!opened(rom)) return 0;
	size_t n = 0;
	const uint8_t* w = emu_memory(e, EMU_MEM_WRAM, &n);
	if (!w || n < 0x20000) return 0;
	static const char* const FLAG[] = { "K", "pink", "blue" };
	char name[DKC3_NAME];
	static Dkc3State st; /* (between two screens the last page stays, as in the app) */
	Dkc3State now;
	if (!strcmp(l->s1, "look")) {
		look = atoi(l->s2);
		return 0;
	}
	if (!strcmp(l->s1, "backdrop")) {
		dkc3_backdrop(dkc3, (Dkc3Backdrop) atoi(l->s2));
		return 0;
	}
	dkc3_state(dkc3, w, look, &now);
	if (now.page != DKC3_SAME) st = now;
	if (!strcmp(l->s1, "state")) {
		if (now.page == DKC3_SAME) printf("dkc3 as it was\n");
		else if (st.page == DKC3_NONE) printf("dkc3 logo\n");
		else {
			if (st.page == DKC3_LEVEL) {
				dkc3_level_name(dkc3, st.level, st.french, name);
				printf("dkc3 level %s%s", name, st.boss ? " (boss)" : "");
				printf(" rooms");
				for (int i = 0; i < st.rooms; ++i) printf(" %c", st.which >> i & 1 ? '1' + i : '-');
				printf(" letters %c%c%c%c dk %d bananas %d lives %d bear %d\n", st.letters & 1 ? 'K' : '-', st.letters & 2 ? 'O' : '-', st.letters & 4 ? 'N' : '-', st.letters & 8 ? 'G' : '-', st.dk, st.bananas, st.lives, st.bearCoins);
			} else if (st.page == DKC3_LIST) {
				dkc3_world_name(dkc3, st.world, st.french, name);
				printf("dkc3 list %s lives %d coins %d %d %d done %d%% worlds %02X\n", name, st.lives, st.bearCoins, st.bonusCoins, st.dkCoins, st.percent, st.worlds);
			} else {
				printf("dkc3 status %s %02d:%02d %d%% coins %d %d %d birds %d cogs %d items ", st.file, st.minutes / 60, st.minutes % 60, st.percent, st.bearCoins, st.bonusCoins, st.dkCoins, st.birds, st.cogs);
				for (int i = 0; i < DKC3_ITEMS; ++i) printf("%c", "?HG2"[st.item[i]]);
				printf(" worlds %02X\n", st.worlds);
			}
			printf("dkc3 pics banana %d coin %d letter %d%s flag %d tvcoin %d bird %d flying %d %d %d %d\n", st.bananaPic, st.coinPic, st.letterPic, st.lettersOff ? " off" : "", st.flagPic, st.tvCoinPic, st.birdPic, st.fly[0], st.fly[1], st.fly[2], st.fly[3]);
			for (int i = 0; i < st.nRows; ++i) {
				dkc3_level_name(dkc3, st.row[i].level, st.french, name);
				printf("dkc3 row %s%s%s %s%s", FLAG[st.row[i].flag], st.row[i].flies ? " flying" : "", st.row[i].pennant ? " pennant" : "", name, st.row[i].flies ? "!" : "");
				rooms(st.row[i].won, st.row[i].rooms);
				printf("\n");
			}
		}
	} else if (!strcmp(l->s1, "watch")) {
		watching = !strcmp(l->s2, "on"), frames = 0;
	} else if (!strcmp(l->s1, "page")) {
		int W = *l->s3 ? atoi(l->s3) : 1280, H = *l->s4 ? atoi(l->s4) : 960;
		uint32_t* px = malloc((size_t) W * (size_t) H * 4);
		for (int i = 0; i < W * H; ++i) px[i] = 0xFF000000u;
		draw(&st, W, H, px);
		picture(l->s2, px, W, H);
		free(px);
	} else if (!strcmp(l->s1, "tables")) {
		for (int i = 0; i < DKC3_WORLDS; ++i) {
			Dkc3Row r[DKC3_ROWS];
			int k = dkc3_world_levels(dkc3, i, r);
			for (int f = 0; f < 2; ++f) dkc3_world_name(dkc3, i, f, name), printf(f ? " / %s\n" : "dkc3 world %s", name);
			for (int j = 0; j < k; ++j) {
				uint8_t in[DKC3_ROOMS];
				int m = dkc3_rooms(dkc3, r[j].level, in);
				for (int f = 0; f < 2; ++f) dkc3_level_name(dkc3, r[j].level, f, name), f ? printf(" / %s", name) : printf("dkc3 place %02X %s", r[j].level, name);
				printf(" |");
				for (int q = 0; q < m; ++q) printf(" %02X", in[q]);
				printf("\n");
			}
		}
	} else if (!strcmp(l->s1, "art")) {
		int aw, ah;
		const uint32_t* a = dkc3_atlas(dkc3, &aw, &ah);
		uint32_t* seen = malloc((size_t) aw * (size_t) ah * 4); /* (the picture has no clear pixels: magenta) */
		for (int i = 0; i < aw * ah; ++i) seen[i] = a[i] >> 24 ? a[i] : 0xFFFF00FFu;
		picture(l->s2, seen, aw, ah);
		free(seen);
		dkc3_pieces(dkc3, piece);
	} else if (!strcmp(l->s1, "title")) {
		int tw, th;
		uint32_t* t = dkc3_title(dkc3, &tw, &th);
		if (t) picture(l->s2, t, tw, th);
		free(t);
	} else if (!strcmp(l->s1, "hide")) {
		int r[DKC3_HIDE][7];
		hiding = !strcmp(l->s2, "on");
		bool can = emu_hide_sprites(e, r, hiding ? dkc3_hide(dkc3, w, r) : 0);
		printf("dkc3 hide %s%s\n", hiding ? "on" : "off", can ? "" : ": the core can't");
	} else {
		fprintf(stderr, "dkc3: state, page NAME [W H], tables, art NAME, title NAME, look N, backdrop N, watch on|off, hide on|off\n");
	}
	return 0;
}

static void after_frame(Emu* e) {
	if ((!hiding && !watching) || e != &inst[0]) return;
	size_t n = 0;
	const uint8_t* w = emu_memory(e, EMU_MEM_WRAM, &n);
	if (!w || n < 0x20000) return;
	if (hiding) {
		int r[DKC3_HIDE][7];
		emu_hide_sprites(e, r, dkc3_hide(dkc3, w, r));
	}
	if (watching) {
		static int was = -1;
		static unsigned modeWas;
		Dkc3State st;
		unsigned mode = w[0x4E] | (unsigned) w[0x4F] << 8 | (unsigned) w[0x50] << 16;
		dkc3_state(dkc3, w, look, &st);
		if (!frames++) was = -1;
		if (st.page != was || mode != modeWas) printf("dkc3 frame %d %s, mode %06X\n", frames, PAGE[st.page], mode);
		was = st.page, modeWas = mode;
	}
}

const HarnessGame harnessDkc3 = { .script = script, .frame = after_frame };
