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
 *   mmx tap N [KEYS]        MMX-5: a tap on weapon N, a frame at a time as in a
 *                           session (KEYS held by the player), until it's done:
 *                           how it ended, how long, the weapons seen after each
 *                           frame, how many bytes were written
 *   mmx can                 does the game switch weapon now?
 *   mmx offlist             a write off the game's list (emu_apply must refuse it) */
#include "harness.h"
#include "../src/mmx.h"
#include "png.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static Mmx* mmx;
static MmxWeak weak;
static int asked = -1; /* the tank `ask` was about, for `page` */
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
	/* (the stage page: the frame, its title, then the portraits, the names and the items) */
	static const int ORDER[MMX_STAGES] = { 0, 7, 3, 6, 1, 5, 4, 2 };
	for (int i = 2, k = 0; st->page == MMX_STAGE_PAGE && i < n && k < MMX_STAGES; ++i) {
		if (q[i].sw == 42 && q[i].sh == 41) printf("mmx face %d at %d,%d %dx%d\n", ORDER[k++], q[i].x, q[i].y, q[i].w, q[i].h);
	}
	for (int i = 0; i < MMX_HITS; ++i) {
		if (hits[i][2]) printf("mmx item %d at %d,%d %dx%d\n", i, hits[i][0], hits[i][1], hits[i][2], hits[i][3]);
	}
}

static uint32_t keys_of(int pad) {
	static const struct { int pad; uint32_t key; } K[] = {
		{ 0x8000, K_B }, { 0x4000, K_Y }, { 0x2000, K_SELECT }, { 0x1000, K_START }, { 0x800, K_UP }, { 0x400, K_DOWN },
		{ 0x200, K_LEFT }, { 0x100, K_RIGHT }, { 0x80, K_A }, { 0x40, K_X }, { 0x20, K_L }, { 0x10, K_R },
	};
	uint32_t keys = 0;
	for (size_t i = 0; i < sizeof K / sizeof *K; ++i) {
		if (pad & K[i].pad) keys |= K[i].key;
	}
	return keys;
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
	if (now.page == MMX_WEAPONS_PAGE) now.mark = mark, now.lit = asked, now.would = asked >= 0 ? mmx_tank_would(w, asked) : 0;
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
	} else if (!strcmp(l->s1, "ask")) {
		int t = atoi(l->s2) - 1;
		asked = mmx_tank_usable(w, t) ? t : -1;
		printf("mmx ask %s: %s, health to %d\n", l->s2, asked < 0 ? "no" : "yes", asked < 0 ? 0 : mmx_tank_would(w, t));
	} else if (!strcmp(l->s1, "use")) {
		MmxTankUse u;
		mmx_tank_start(&u, atoi(l->s2) - 1);
		uint32_t held = *l->s3 ? parse_keys(l->s3) : 0;
		int frames = 0, writes = 0, nOk;
		const WriteRange* ok = mmx_write_ranges(&nOk);
		for (; u.tank >= 0 && frames < 900; ++frames) {
			Write out[MMX_TANK_WRITES];
			int k = mmx_tank_before(&u, w, out);
			if (u.tank < 0) break;
			if (k) writes += emu_apply(e, "capsule", out, k, ok, nOk);
			frame(e, held & ~keys_of(mmx_menu_button(w)));
			if ((k = mmx_tank_after(&u, w, out))) writes += emu_apply(e, "tank", out, k, ok, nOk);
		}
		printf("mmx use %s: %s, %d frames, %d written\n", l->s2, u.tank < 0 ? u.why : "never ended", frames, writes);
	} else if (!strcmp(l->s1, "weak")) {
		printf("mmx weak boss %02X weapon %d\n", (unsigned) weak.boss, mark);
	} else if (!strcmp(l->s1, "tap")) {
		MmxTap t;
		uint32_t held = *l->s3 ? parse_keys(l->s3) : 0;
		mmx_tap_start(&t, atoi(l->s2));
		int frames = 0, writes = 0, nOk, last = w[0xBDB] / 2;
		const WriteRange* ok = mmx_write_ranges(&nOk);
		printf("mmx tap %s: %d", l->s2, last);
		for (; frames < 300; ++frames) {
			Write out[1];
			int k;
			bool noShot;
			uint32_t mine = keys_of(mmx_tap_frame(&t, w, held & keys_of(mmx_shot_button(w)) ? mmx_shot_button(w) : 0, out, &k, &noShot));
			if (t.to < 0) break;
			if (k) writes += emu_apply(e, "tap", out, k, ok, nOk);
			frame(e, (noShot ? held & ~keys_of(mmx_shot_button(w)) : held) | mine);
			if ((k = mmx_tap_after(&t, w, out))) writes += emu_apply(e, "back", out, k, ok, nOk);
			if (w[0xBDB] / 2 != last) printf(" %d", last = w[0xBDB] / 2);
		}
		printf(": %s, %d frames, %d written\n", t.to < 0 ? t.why : "never ended", frames, writes);
	} else if (!strcmp(l->s1, "can")) {
		static const char* const CAN[] = { "no", "wait", "yes" };
		printf("mmx can %s\n", CAN[mmx_can_switch(w)]);
	} else if (!strcmp(l->s1, "offlist")) {
		const Write two[2] = { { 0x7E0BDB, 2 }, { 0x7E0BCF, 1 } }; /* (X's health: never) */
		int nOk;
		const WriteRange* ok = mmx_write_ranges(&nOk);
		printf("mmx offlist %d, weapon %02X\n", emu_apply(e, "offlist", two, 2, ok, nOk), w[0xBDB]);
	} else {
		fprintf(stderr, "mmx: state, page NAME [W H], own NAME, title NAME, ask N, use N [KEYS], weak, tap N [KEYS], can, offlist\n");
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
