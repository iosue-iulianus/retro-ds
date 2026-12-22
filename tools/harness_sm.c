/* Super Metroid's part of the harness (tools/retrods-harness.c): the script's
 * commands for it, in a file of its own so that a change here runs its own
 * cases, not every game's (tools/regress_changed.py, #215).
 *
 *   smmap NAME [VX VY|game|page]  Super Metroid's map as RetroDS draws it
 *                          (src/smmap.c), from A's RAM: NAME.png, 256 x
 *                          178, at the view given, the game's own ($B1,
 *                          $B3: its pause screen, the blinking as on its
 *                          picture) or where RetroDS rests it; or its
 *                          equipment page
 *   smtoggle CAT INDEX     Super Metroid: switch an item on or off as
 *                          the drawn equipment page does (src/smmap.c:
 *                          CAT 1 beams, 2 suit / misc., 3 boots) */
#include "harness.h"
#include "../src/smmap.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* ---- Super Metroid's native map ---- */

static SmMap* sm;
static bool sm_open(const char* romPath) {
	if (!sm) {
		size_t n = 0;
		uint8_t* rom = emu_rom_read_played(romPath, &n, NULL, NULL, NULL);
		sm = smmap_new(rom, n);
		if (!sm) fprintf(stderr, "smmap: not a ROM it knows\n");
	}
	return sm != NULL;
}

static void smtoggle_cmd(Emu* e, const char* romPath, int cat, int index) {
	size_t n;
	const uint8_t* w = emu_memory(e, EMU_MEM_WRAM, &n);
	if (!sm_open(romPath) || !w || n < 0x20000) return;
	Write out[128];
	int k = smmap_toggle(sm, w, cat, index, out, 128), nOk;
	const WriteRange* ok = smmap_write_ranges(&nOk);
	int done = k > 0 ? emu_apply(e, "smtoggle", out, k, ok, nOk) : 0;
	printf("smtoggle %d %d: %d byte(s) written%s\n", cat, index, done < 0 ? 0 : done, done < 0 ? " (REFUSED: off the list)" : "");
}

static void smmap_cmd(Emu* e, const char* romPath, const char* name, const char* a, const char* b) {
	if (!sm) {
		size_t n = 0;
		uint8_t* rom = emu_rom_read_played(romPath, &n, NULL, NULL, NULL);
		sm = smmap_new(rom, n);
		if (!sm) {
			fprintf(stderr, "smmap: not a ROM it knows\n");
			return;
		}
	}
	size_t n;
	const uint8_t* w = emu_memory(e, EMU_MEM_WRAM, &n);
	if (!w || n < 0x20000) return;
	smmap_update(sm, w);
	int vx, vy;
	if (!strcmp(a, "page")) {
		/* the equipment page, its pulsing as on the game's screen */
		smmap_set_blink(sm, -1, w[0x074F]);
		vx = vy = 0;
	} else if (!strcmp(a, "game")) {
		vx = (int16_t) (w[0xB1] | w[0xB2] << 8), vy = (int16_t) (w[0xB3] | w[0xB4] << 8);
		/* the marker as the picture has it: a frame late ($82:B9FC) */
		static const int seq[4] = { 0, 1, 2, 1 }, delay[4] = { 8, 4, 8, 4 };
		int f = (w[0x0776] >> 1) & 3;
		if ((w[0x0778] | w[0x0779] << 8) == delay[f] - 1) f = (f + 3) & 3;
		smmap_set_blink(sm, seq[f], w[0x074F]);
	} else if (*a) {
		vx = atoi(a), vy = atoi(b);
	} else {
		smmap_home(sm, &vx, &vy);
	}
	static uint32_t px[SMMAP_W * SMMAP_H];
	if (!strcmp(a, "page")) memcpy(px, smmap_page(sm), sizeof(px));
	else smmap_compose(sm, vx, vy, px);
	char path[1200];
	out_path(path, sizeof path, name, ".png");
	if (!write_png(path, px, SMMAP_W, SMMAP_H, SMMAP_W)) fprintf(stderr, "can't write %s\n", path);
	else printf("smmap %s (view %d, %d)\n", path, vx, vy);
}

static int script(Emu* e, const char* rom, const HarnessLine* l) {
	if (!strcmp(l->cmd, "smtoggle")) smtoggle_cmd(e, rom, atoi(l->s1), atoi(l->s2));
	else if (!strcmp(l->cmd, "smmap")) smmap_cmd(e, rom, l->s1, l->s2, l->s3);
	else return HARNESS_NOT_MINE;
	return 0;
}

const HarnessGame harnessSm = { .script = script };
