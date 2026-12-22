/* Super Mario World's part of the harness (tools/retrods-harness.c): the script's
 * commands for it, in a file of its own so that a change here runs its own
 * cases, not every game's (tools/regress_changed.py, #215).
 *
 *   smw levels             Super Mario World (src/smw.c): every level with
 *                          an exit to record, in the list's order
 *   smw list NAME [W H]    the collection page as the second screen shows
 *                          it (NAME.png, W x H of the game's pixels,
 *                          480 x 270 unless given) from A's memory, and
 *                          its rows as text
 *   smw enter TRANSLEVEL   RetroDS's own record: this level entered (hex)
 *   smw level NAME [W H]   the level page as the second screen shows it
 *                          (NAME.png), and where its pieces are */
#include "harness.h"
#include "../src/smw.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* ---- Super Mario World's collection page ---- */

static Smw* smw;
static uint8_t smwEntered[SMW_ENTERED];

static void smw_cmd(Emu* e, const char* romPath, const char* sub, const char* a, const char* b, const char* c) {
	if (!smw) {
		size_t n = 0;
		uint8_t* rom = emu_rom_read_played(romPath, &n, NULL, NULL, NULL);
		smw = rom ? smw_new(rom, n) : NULL;
		free(rom);
		if (!smw) {
			fprintf(stderr, "smw: not a ROM it knows\n");
			return;
		}
	}
	const SmwLevel* ls;
	int nl = smw_levels(smw, &ls);
	if (!strcmp(sub, "levels")) {
		int idx[SMW_TILES], n = 0;
		for (int i = 0; i < nl; ++i) {
			if (ls[i].order >= 0) idx[n++] = i;
		}
		for (int i = 1; i < n; ++i) {
			for (int k = i; k > 0 && ls[idx[k]].order < ls[idx[k - 1]].order; --k) {
				int t = idx[k];
				idx[k] = idx[k - 1], idx[k - 1] = t;
			}
		}
		for (int i = 0; i < n; ++i) {
			const SmwLevel* l = &ls[idx[i]];
			printf("smw level %02X map %d secret %d coins %d name", l->translevel, l->map, l->secret, l->coins);
			for (int k = 0; k < l->nameLen; ++k) printf(" %02X", l->name[k]);
			printf("\n");
		}
		return;
	}
	if (!strcmp(sub, "enter")) {
		unsigned tl = (unsigned) strtoul(a, NULL, 16);
		if (tl < SMW_ENTERED * 8) smwEntered[tl >> 3] |= (uint8_t) (0x80 >> (tl & 7));
		return;
	}
	size_t n, vn;
	const uint8_t* w = emu_memory(e, EMU_MEM_WRAM, &n);
	const uint8_t* v = emu_memory(e, EMU_MEM_VRAM, &vn);
	/* SMW-20's choices: RETRODS_SMW_LOOK=backdrop,panels,run (game|sea|pattern|black, black|cream, 1|0) */
	SmwLook look = { SMW_BACK_PATTERN, false, true }; /* (the app's default) */
	const char* lk = getenv("RETRODS_SMW_LOOK");
	if (lk) {
		look.back = !strncmp(lk, "sea", 3) ? SMW_BACK_SEA : !strncmp(lk, "pattern", 7) ? SMW_BACK_PATTERN : !strncmp(lk, "black", 5) ? SMW_BACK_BLACK : SMW_BACK_GAME;
		look.cream = strstr(lk, ",cream") != NULL;
		look.runMeter = !strstr(lk, ",0");
	}
	if (!strcmp(sub, "level")) {
		smw_art(smw, v, w);
		int W = *b ? atoi(b) : 480, H = *c ? atoi(c) : 270;
		SmwState st;
		smw_state(smw, w, &st);
		smw_set_room(smw, w, &st, -1);
		SmwLevelLayout l;
		smw_level_layout(W, H, st.dragonTotal > st.dragon ? st.dragonTotal : st.dragon, &l);
		uint32_t* px = malloc((size_t) W * (size_t) H * 4);
		smw_draw_level(smw, &l, &st, &look, v, w, px);
		if (look.back == SMW_BACK_GAME) {
			/* under the page, the level's own background where the game's camera has it */
			uint32_t* bg = malloc((size_t) SMW_BG * SMW_BG * 4);
			int u, vv;
			smw_draw_background(smw, v, w, bg);
			smw_background_place(w, W, H, &u, &vv);
			for (int y = 0; y < H; ++y) {
				for (int x = 0; x < W; ++x) {
					if (!px[y * W + x]) px[y * W + x] = bg[((vv + y) % SMW_BG) * SMW_BG + (u + x) % SMW_BG];
				}
			}
			free(bg);
		}
		uint32_t* pl = malloc(SMW_PLAYER * SMW_PLAYER * 4);
		int mx, my, low = smw_draw_player(smw, v, w, pl);
		if (low >= 0 && smw_strip_mario(&l, &st, &mx, &my)) {
			my += SMW_PLAYER - 1 - low;
			for (int y = 0; y < SMW_PLAYER; ++y) {
				for (int x = 0; x < SMW_PLAYER; ++x) {
					if (pl[y * SMW_PLAYER + x] && my + y >= 0 && my + y < H && mx + x >= 0 && mx + x < W) px[(my + y) * W + mx + x] = pl[y * SMW_PLAYER + x];
				}
			}
		}
		free(pl);
		printf("smw level %s: translevel %02X lives %d reserve %d secret %d dragon %d coins %d score %d time %d run %d room %X screens %d midway %d goal %d\n", a,
		       st.translevel, st.lives, st.reserve, st.secretFound, st.dragon, st.coins, st.score, st.time, st.run, st.room, st.screens, st.midway, st.goal);
		printf("smw ends %s: keyhole %d sphere %d switch %d doors", a, st.keyhole, st.sphere, st.swAt);
		for (int i = 0; i < st.nDoors; ++i) printf(" %s%d", st.door[i] & SMW_BOSS_DOOR ? "boss:" : "", st.door[i] & 0xFFF);
		printf("\n");
		char path[1200];
		out_path(path, sizeof path, a, ".png");
		if (!write_png(path, px, W, H, W)) fprintf(stderr, "can't write %s\n", path);
		free(px);
		return;
	}
	if (strcmp(sub, "list")) {
		fprintf(stderr, "smw: levels, list NAME [W H], level NAME [W H], enter TRANSLEVEL\n");
		return;
	}
	if (!w || !v || n < 0x20000 || !smw_art(smw, v, w)) {
		printf("smw list %s: not on the overworld or in a level\n", a);
		return;
	}
	int W = *b ? atoi(b) : 480, H = *c ? atoi(c) : 270;
	SmwState st;
	smw_state(smw, w, &st);
	SmwRow rows[SMW_TILES + 8];
	int nr = smw_rows(smw, w, smwEntered, rows, SMW_TILES + 8);
	printf("smw list %s: mode %02X translevel %02X lives %d exits %d switches %d%d%d%d rows %d\n", a, st.mode, st.translevel, st.lives,
	       st.exits, st.switches[0], st.switches[1], st.switches[2], st.switches[3], nr);
	for (int i = 0; i < nr; ++i) {
		if (rows[i].level < 0) printf("smw row --\n");
		else printf("smw row %02X exit %d secret %d coins %d%s\n", ls[rows[i].level].translevel, rows[i].exit, rows[i].secret, rows[i].coins,
			            ls[rows[i].level].translevel == st.translevel ? " <" : "");
	}
	uint32_t* px = malloc((size_t) W * (size_t) H * 4);
	smw_draw_page(smw, W, H, &st, &look, v, w, px);
	SmwMaps m;
	smw_draw_maps(smw, rows, nr, &st, &look, v, w, W, H - SMW_MAPS_Y, NULL, &m);
	uint32_t* strip = malloc((size_t) W * (size_t) m.h * 4);
	smw_draw_maps(smw, rows, nr, &st, &look, v, w, W, H - SMW_MAPS_Y, strip, &m);
	for (int i = 0; i < m.nNodes; ++i) printf("smw node %02X at %d,%d\n", m.node[i].translevel, m.node[i].x, m.node[i].y);
	/* the maps at rest: the map Mario is on in view */
	int view = H - SMW_MAPS_Y, top = 0;
	if (m.curTop >= 0 && m.curTop + m.curH > view) {
		top = m.curTop + m.curH - view;
		for (int i = 0; i < m.nRows; ++i) {
			if (m.rowTop[i] >= top) {
				top = m.rowTop[i] - 4;
				break;
			}
		}
	}
	if (top < 0) top = 0;
	for (int y = 0; y < view && top + y < m.h; ++y) {
		for (int x = 0; x < W; ++x) {
			uint32_t c2 = strip[(top + y) * W + x];
			if (c2) px[(SMW_MAPS_Y + y) * W + x] = c2;
		}
	}
	uint32_t mario[16 * 32];
	smw_draw_mario(smw, v, w, mario);
	if (m.marioX >= 0) {
		int mk = m.marioK > 0 ? m.marioK : 1;
		for (int y = 0; y < 32 * mk; ++y) {
			int Y = SMW_MAPS_Y + m.marioY - top + y;
			for (int x = 0; x < 16 * mk; ++x) {
				uint32_t c2 = mario[(y / mk) * 16 + x / mk];
				if (c2 && Y >= SMW_MAPS_Y && Y < H && m.marioX + x < W) px[Y * W + m.marioX + x] = c2;
			}
		}
	}
	/* SMW-7's arrows where there's more to see */
	for (int d = 0; d < 2; ++d) {
		if (d == 0 ? top + view >= m.h - 8 : top <= 0) continue;
		uint32_t ar[256];
		smw_draw_arrow(smw, ar, d == 0);
		int ay = d == 0 ? H - 18 : SMW_MAPS_Y + 2;
		for (int i = 0; i < 256; ++i)
			if (ar[i]) px[(ay + i / 16) * W + W - 18 + i % 16] = ar[i];
	}
	free(strip);
	char path[1200];
	out_path(path, sizeof path, a, ".png");
	if (!write_png(path, px, W, H, W)) fprintf(stderr, "can't write %s\n", path);
	free(px);
}

static int script(Emu* e, const char* rom, const HarnessLine* l) {
	if (strcmp(l->cmd, "smw")) return HARNESS_NOT_MINE;
	smw_cmd(e, rom, l->s1, l->s2, l->s3, l->s4);
	return 0;
}

const HarnessGame harnessSmw = { .script = script };
