/* Mega Man X's part of the harness (tools/retrods-harness.c): the script's
 * commands for it, in a file of its own so that a change here runs its own
 * cases, not every game's (tools/regress_changed.py, #215).
 *
 *   mmx state               what the second screen shows now, as text (src/mmx.c)
 *   mmx page NAME [W H]     the page as the second screen shows it (NAME.png,
 *                           1920 x 1080 unless given), and where each item is tapped
 *   mmx own NAME            the game's own weapons screen from the same pieces
 *                           (NAME.png, 256 x 224), to compare with the game's
 *   mmx title NAME          the logo (NAME.png)
 *   mmx use N               MMX-13: Sub Tank N (1 to 4) used, a frame at a time as in
 *                           a session, until it's done; how it ended, how long
 *   mmx weak                MMX-14: the boss's number and the weapon marked now
 *                           (looked at after every frame from the first `mmx`)
 *   mmx press N             MMX-5: what a tap on weapon N presses next, as the
 *                           console's pad has it, and whether the game takes it */
#include "harness.h"
#include "../src/mmx.h"
#include "png.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static Mmx* mmx;
static MmxWeak weak;
static int mark;

static bool opened(const char* romPath) {
	if (mmx) return true;
	size_t n = 0;
	uint8_t* rom = emu_rom_read_played(romPath, &n, NULL, NULL, NULL);
	mmx = rom ? mmx_new(rom, n) : NULL;
	free(rom);
	if (!mmx) fprintf(stderr, "mmx: not a ROM it knows\n");
	return mmx != NULL;
}

static void picture(const char* name, const uint32_t* px, int w, int h) {
	char path[1200];
	out_path(path, sizeof path, name, ".png");
	if (!write_png(path, px, w, h, w)) fprintf(stderr, "can't write %s\n", path);
}

/* the page's pieces put down as the app's renderer does: whole pixels, a
 * clear one leaves what's under it */
static void draw(const MmxState* st, int w, int h, uint32_t* px) {
	static MmxQuad q[MMX_QUADS];
	int aw, ah, hits[MMX_HITS][4];
	bool again;
	int n = mmx_layout(mmx, st, w, h, q, hits, &again);
	const uint32_t* a = mmx_atlas(mmx, &aw, &ah);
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
	printf("mmx pieces %d of %d\n", n, MMX_QUADS);
	for (int i = 0; i < MMX_HITS; ++i) {
		if (hits[i][2]) printf("mmx item %d at %d,%d %dx%d\n", i, hits[i][0], hits[i][1], hits[i][2], hits[i][3]);
	}
}

static int script(Emu* e, const char* rom, const HarnessLine* l) {
	if (strcmp(l->cmd, "mmx")) return HARNESS_NOT_MINE;
	if (!opened(rom)) return 0;
	size_t n = 0;
	const uint8_t* w = emu_memory(e, EMU_MEM_WRAM, &n);
	if (!w || n < 0x20000) return 0;
	static MmxState st; /* (while the game loads the last page stays, as in the app) */
	MmxState now;
	mmx_state(mmx, w, &now);
	if (now.page == MMX_WEAPONS_PAGE) now.mark = mark;
	if (now.page != MMX_SAME) st = now;
	if (!strcmp(l->s1, "state")) {
		if (now.page == MMX_SAME) printf("mmx as it was\n");
		else if (st.page == MMX_NONE) printf("mmx logo\n");
		else {
			if (st.page == MMX_STAGE_PAGE) {
				static const char* const NAME[MMX_STAGES] = { "octopus", "chameleon", "armadillo", "mammoth", "eagle", "mandrill", "kuwanger", "penguin" };
				printf("mmx select");
				for (int i = 0; i < MMX_STAGES; ++i) {
					printf(" %s%s:", NAME[i], st.beaten[i] ? "*" : "");
					for (int j = 0; j < 3; ++j) {
						if (st.found[i] >> j & 1) printf("%c", "HSA"[j]);
						if (st.missing[i] >> j & 1) printf("%c", "hsa"[j]);
					}
				}
				printf("\n");
				return 0;
			}
			printf("mmx stage weapon %d energy", st.weapon);
			for (int i = 0; i < MMX_ITEMS; ++i) st.energy[i] < 0 ? printf(" -") : printf(" %d", st.energy[i]);
			printf(" tanks");
			for (int i = 0; i < MMX_TANKS; ++i) st.tank[i] < 0 ? printf(" -") : printf(" %d", st.tank[i]);
			printf(" health %d/%d lives %d armor %X\n", st.health, st.cap, st.lives, (unsigned) st.armor);
		}
	} else if (!strcmp(l->s1, "page")) {
		int W = *l->s3 ? atoi(l->s3) : 1920, H = *l->s4 ? atoi(l->s4) : 1080;
		uint32_t* px = malloc((size_t) W * (size_t) H * 4);
		for (int i = 0; i < W * H; ++i) px[i] = 0xFF000000u;
		draw(&st, W, H, px);
		picture(l->s2, px, W, H);
		free(px);
	} else if (!strcmp(l->s1, "own")) {
		uint32_t* px = malloc(256 * 224 * 4);
		mmx_own_screen(mmx, &st, px);
		picture(l->s2, px, 256, 224);
		free(px);
	} else if (!strcmp(l->s1, "title")) {
		int tw, th;
		uint32_t* t = mmx_title(mmx, &tw, &th);
		if (t) picture(l->s2, t, tw, th);
		free(t);
	} else if (!strcmp(l->s1, "use")) {
		static const struct { int pad; uint32_t key; } K[] = {
			{ 0x8000, K_B }, { 0x4000, K_Y }, { 0x2000, K_SELECT }, { 0x1000, K_START }, { 0x800, K_UP }, { 0x400, K_DOWN },
			{ 0x200, K_LEFT }, { 0x100, K_RIGHT }, { 0x80, K_A }, { 0x40, K_X }, { 0x20, K_L }, { 0x10, K_R },
		};
		MmxTankUse u;
		mmx_tank_start(&u, atoi(l->s2) - 1);
		int frames = 0;
		for (; frames < 900; ++frames) {
			bool alone;
			uint32_t keys = 0;
			int pad = mmx_tank_frame(&u, w, &alone);
			if (u.tank < 0) break;
			for (size_t i = 0; i < sizeof K / sizeof *K; ++i) {
				if (pad & K[i].pad) keys |= K[i].key;
			}
			frame(e, keys);
		}
		printf("mmx use %s: %s, %d frames\n", l->s2, u.tank < 0 ? u.why : "never ended", frames);
	} else if (!strcmp(l->s1, "weak")) {
		printf("mmx weak boss %02X weapon %d\n", (unsigned) weak.boss, mark);
	} else if (!strcmp(l->s1, "press")) {
		static const char* const CAN[] = { "can't", "wait", "now" };
		printf("mmx press %s: %04X %s\n", l->s2, (unsigned) mmx_press(w, atoi(l->s2)), CAN[mmx_can_switch(w)]);
	} else {
		fprintf(stderr, "mmx: state, page NAME [W H], own NAME, title NAME, use N, weak, press N\n");
	}
	return 0;
}

static void after_frame(Emu* e) {
	if (!mmx || e != &inst[0]) return;
	size_t n = 0;
	const uint8_t* w = emu_memory(e, EMU_MEM_WRAM, &n);
	if (w && n >= 0x20000) mark = mmx_weak_tick(mmx, w, &weak);
}

const HarnessGame harnessMmx = { .script = script, .frame = after_frame };
