/* A Dreamcast game's second screen: its VMU's screen, as the game draws it
 * (issue #171). The console had this second screen: 48 x 32 pixels in the
 * memory card in the pad, where games put a health line, a play call, a
 * logo. Each of its pixels is drawn whole, as many screen pixels a side as
 * fit; nothing is added to it.
 *
 * How it looks is not chosen yet (the mockups decide, the owner picks):
 * until then the variants are a test's variables, not settings:
 *   RETRODS_VMU_LOOK  glass (the VMU's own: dark pixels on its grey-green
 *                     glass), or lit (the same two colours the other way
 *                     round: lit pixels on black, for an OLED)
 *   RETRODS_VMU_GRID  1: a hairline between the pixels, as the LCD has
 *   RETRODS_VMU_SIZE  percent of the largest that fits (100, 66, 50) */
#include "game_screens.h"

#include <stdlib.h>
#include <string.h>

/* the VMU's two colours: its glass and a dark pixel on it */
static const SDL_Color GLASS = { 170, 204, 170, 255 };
static const SDL_Color INK = { 8, 16, 74, 255 };

static int env_int(const char* name, int dflt) {
	const char* v = getenv(name);
	return v && *v ? atoi(v) : dflt;
}

bool dc_vmu_shown(void) {
	uint64_t writes = 0;
	return emu.sys && emu.sys->id == SYS_DC && emu_vmu_screen(&emu, &writes) && writes > 0;
}

void draw_dc_vmu(int s) {
	uint64_t writes = 0;
	const uint8_t* lcd = emu_vmu_screen(&emu, &writes);
	SDL_Rect r = screens[s].rect;
	const SDL_Color black = { 0, 0, 0, 255 };
	ui_fill(s, (SDL_Rect) { 0, 0, r.w, r.h }, black);
	if (!lcd) return;
	const char* look = getenv("RETRODS_VMU_LOOK");
	const bool lit = look && !strcmp(look, "lit");
	const bool grid = env_int("RETRODS_VMU_GRID", 0) != 0;
	int pct = env_int("RETRODS_VMU_SIZE", 100);
	if (pct < 10 || pct > 100) pct = 100;
	int most = r.w / VMU_W < r.h / VMU_H ? r.w / VMU_W : r.h / VMU_H;
	int k = most * pct / 100;
	if (k < 1) k = 1;
	const int gap = grid && k >= 4 ? (k >= 16 ? k / 12 : 1) : 0;
	const int w = VMU_W * k, h = VMU_H * k;
	const int x0 = (r.w - w) / 2, y0 = (r.h - h) / 2;
	const SDL_Color on = lit ? GLASS : INK;
	if (!lit) ui_fill(s, (SDL_Rect) { x0, y0, w, h }, GLASS);
	for (int y = 0; y < VMU_H; ++y) {
		/* (the core keeps the bottom row first) */
		const uint8_t* row = lcd + (VMU_H - 1 - y) * VMU_W;
		for (int x = 0; x < VMU_W;) {
			if (row[x]) { /* (0 is a lit pixel) */
				++x;
				continue;
			}
			int x1 = x;
			while (x1 < VMU_W && !row[x1]) ++x1;
			if (gap) {
				for (int i = x; i < x1; ++i) ui_fill(s, (SDL_Rect) { x0 + i * k, y0 + y * k, k - gap, k - gap }, on);
			} else {
				ui_fill(s, (SDL_Rect) { x0 + x * k, y0 + y * k, (x1 - x) * k, k }, on);
			}
			x = x1;
		}
	}
}
