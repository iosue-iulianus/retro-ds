/* Symphony of the Night's part of the harness (tools/retrods-harness.c): the script's
 * commands for it, in a file of its own so that a change here runs its own
 * cases, not every game's (tools/regress_changed.py, #215).
 *
 *   disc [NAME]            a PlayStation disc as RetroDS reads it itself
 *                          (src/disc.c, any of .cue, .chd, .pbp): its code,
 *                          its boot program (name, size, CRC32) and
 *                          Symphony of the Night's logo (size, CRC32 of its
 *                          RGBA; NAME.png when NAME is given) */
#include "harness.h"
#include "../src/disc.h"
#include "../src/sotn.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void disc_cmd(const char* discPath, const char* name) {
	char code[32] = "", boot[64] = "";
	size_t n = 0;
	printf("disc code %s\n", disc_code(discPath, code, sizeof code) ? code : "(none)");
	uint8_t* exe = disc_boot_program(discPath, boot, sizeof boot, &n);
	printf("disc boot %s %zu %08X\n", exe ? boot : "(none)", n, exe ? emu_crc32(0, exe, n) : 0);
	free(exe);
	int w = 0, h = 0;
	uint8_t* logo = sotn_disc_logo(discPath, &w, &h);
	printf("disc logo %dx%d %08X\n", w, h, logo ? emu_crc32(0, logo, (size_t) w * h * 4) : 0);
	if (logo && name && *name) {
		char path[1200];
		out_path(path, sizeof path, name, ".png");
		if (!write_png(path, (const uint32_t*) logo, w, h, w)) fprintf(stderr, "can't write %s\n", path);
	}
	free(logo);
}

/* ---- Symphony of the Night (src/sotn.c): the second screen as composed,
 * W x H of the game's pixels (384 x 216: the Duo's top screen at 5), with
 * the map cursor at its frame 40; the logo's place outlined */
static void sotn_cmd(Emu* e, const char* name, int w, int h) {
	static SotnView v;
	static uint32_t map[SOTN_PIC_W * SOTN_PIC_H];
	if (w <= 0) w = 384;
	if (h <= 0) h = 216;
	if (!sotn_read(e, &v)) {
		printf("sotn: no video RAM\n");
		return;
	}
	uint32_t* px = calloc((size_t) w * h, 4);
	SotnLayout l;
	sotn_compose(&v, px, w, h, &l);
	/* the map at rest, inside the window */
	sotn_map_pixels(&v, map);
	for (int y = 0; y < SOTN_PIC_H; ++y) {
		for (int x = 0; x < SOTN_PIC_W; ++x) {
			int X = l.mapX + x, Y = l.mapY + y;
			if (map[y * SOTN_PIC_W + x] && X >= l.winX && Y >= l.winY && X < l.winX + l.winW && Y < l.winY + l.winH) px[Y * w + X] = map[y * SOTN_PIC_W + x];
		}
	}
	/* the cursor, half and half as the game's */
	uint32_t cur[32 * 32];
	sotn_cursor_pixels(&v, cur);
	int cx, cy, cs;
	sotn_cursor_rect(&v, 40, &cx, &cy, &cs);
	for (int y = 0; y < cs; ++y) {
		for (int x = 0; x < cs; ++x) {
			int X = l.mapX + cx + x, Y = l.mapY + cy + y;
			uint32_t c = cur[(y * 32 / cs) * 32 + x * 32 / cs];
			if (!c || X < 0 || Y < 0 || X >= w || Y >= h) continue;
			uint32_t d = px[Y * w + X], o = 0xFF000000u;
			for (int k = 0; k < 24; k += 8) o |= ((((c >> k) & 255) + ((d >> k) & 255)) / 2) << k;
			px[Y * w + X] = o;
		}
	}
	/* the pane over it, the logo's place outlined */
	if (l.paneW) {
		uint32_t* pane = calloc((size_t) l.paneW * l.paneH, 4);
		sotn_pane_pixels(&v, &l, pane);
		for (int y = 0; y < l.paneH; ++y) memcpy(px + (size_t) (l.paneY + y) * w + l.paneX, pane + (size_t) y * l.paneW, (size_t) l.paneW * 4);
		free(pane);
	}
	for (int x = (int) l.logoX; x < (int) (l.logoX + l.logoW); ++x) px[(int) l.logoY * w + x] = px[(int) (l.logoY + l.logoH) * w + x] = 0xFF00FFFFu;
	char path[1200];
	out_path(path, sizeof path, name, ".png");
	write_png(path, px, w, h, w);
	printf("sotn %s: state %d, rooms %d, %s castle, square %d,%d, window %d,%d,%d, logo %.0fx%.0f at %.0f,%.0f\n", path, v.state, v.rooms,
	       v.inverted ? "inverted" : "first", v.sqX, v.sqY, v.window[0], v.window[1], v.window[2], l.logoW, l.logoH, l.logoX, l.logoY);
	free(px);
}

static int script(Emu* e, const char* rom, const HarnessLine* l) {
	const char *s1 = l->s1, *s2 = l->s2, *s3 = l->s3;
	if (!strcmp(l->cmd, "sotnwide")) {
		/* SOTN-7: the picture widened to 16:9 */
		int ow = *s3 ? atoi(s3) : e->w * 4 / 3;
		uint32_t* out = calloc((size_t) ow * e->h, 4);
		int pox = 0;
		bool ok = sotn_widen(e->fb, e->w, e->h, out, ow, &pox);
		char path[1200];
		out_path(path, sizeof path, s1, ".png");
		if (ok) write_png(path, out, ow, e->h, ow);
		printf("sotnwide %s: %s, %dx%d -> %d wide, engine %d, menu step %X\n", path, ok ? "widened" : "no window", e->w, e->h, ow, sotn_engine(e), sotn_menu_step(e));
		free(out);
	} else if (!strcmp(l->cmd, "sotn")) {
		sotn_cmd(e, s1, atoi(s2), atoi(s3));
	} else if (!strcmp(l->cmd, "disc")) {
		disc_cmd(rom, s1);
	} else {
		return HARNESS_NOT_MINE;
	}
	return 0;
}

const HarnessGame harnessSotn = { .script = script };
