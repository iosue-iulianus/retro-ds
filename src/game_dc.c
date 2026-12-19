/* A Dreamcast game's second screen: its VMU's screen, as the game draws it
 * (issue #171). The console had this second screen: 48 x 32 pixels in the
 * memory card in the pad, where games put a health line, a play call, a
 * logo. Each of its pixels is drawn whole, in the VMU's own colours (dark
 * pixels on its grey-green glass: the owner, Dec 19, 2026); nothing is
 * added to the picture.
 *
 * Its size goes by the real thing: the VMU's screen is 37 mm across, and
 * at 1x it is that on the handheld's screen (by the screen's pixels per
 * inch), each VMU pixel still a whole number of screen pixels.
 *
 * What isn't chosen yet is a test's variables, not settings (the mockups
 * decide, the owner picks):
 *   RETRODS_VMU_SCALE  1, 2, 3: times the real VMU's size (never more than
 *                      fits); fit: as large as fits
 *   RETRODS_VMU_FRAME  controller: the pad's window drawn round it, from
 *                      shapes (no picture is shipped), a black pad in the
 *                      dark theme and a white one in the light
 *   RETRODS_VMU_LOOK   lit: the two colours the other way round
 *   RETRODS_VMU_GRID   1: a hairline between the pixels */
#include "game_screens.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

/* the VMU's two colours: its glass and a dark pixel on it */
static const SDL_Color GLASS = { 170, 204, 170, 255 };
static const SDL_Color INK = { 8, 16, 74, 255 };
/* a VMU pixel on the real thing, in mm: its screen is 37 mm for 48 of them */
#define VMU_DOT_MM (37.0 / VMU_W)

bool dc_vmu_shown(void) {
	uint64_t writes = 0;
	return emu.sys && emu.sys->id == SYS_DC && emu_vmu_screen(&emu, &writes) && writes > 0;
}

/* screen pixels to a VMU pixel: `times` the real VMU's size on this screen
 * (0: as large as fits), a whole number, never more than fits */
static int vmu_pixel(int s, SDL_Rect r, double times, int margin) {
	int most = (r.w - margin * 2) / VMU_W < (r.h - margin * 2) / VMU_H ? (r.w - margin * 2) / VMU_W : (r.h - margin * 2) / VMU_H;
	if (most < 1) most = 1;
	float ppi = ui_screen_ppi(s);
	if (times <= 0 || ppi <= 0) return most;
	int k = (int) lround(ppi / 25.4 * VMU_DOT_MM * times);
	return k < 1 ? 1 : k > most ? most : k;
}

void draw_dc_vmu(int s) {
	uint64_t writes = 0;
	const uint8_t* lcd = emu_vmu_screen(&emu, &writes);
	SDL_Rect r = screens[s].rect;
	const char* look = getenv("RETRODS_VMU_LOOK");
	const char* frame = getenv("RETRODS_VMU_FRAME");
	const char* scale = getenv("RETRODS_VMU_SCALE");
	const bool lit = look && !strcmp(look, "lit");
	const bool grid = getenv("RETRODS_VMU_GRID") && atoi(getenv("RETRODS_VMU_GRID"));
	const bool pad = frame && !strcmp(frame, "controller");
	const bool light = ui_theme_light();
	const double times = scale && !strcmp(scale, "fit") ? 0 : scale && atof(scale) > 0 ? atof(scale) : 1;
	const SDL_Color black = { 0, 0, 0, 255 };
	/* (the pad's window takes room round the screen: 9 VMU pixels a side at most) */
	int k = vmu_pixel(s, r, times, 0);
	if (pad && (VMU_W + 18) * k > r.w) k = r.w / (VMU_W + 18);
	if (pad && (VMU_H + 18) * k > r.h) k = r.h / (VMU_H + 18);
	if (k < 1) k = 1;
	const int w = VMU_W * k, h = VMU_H * k;
	const int x0 = (r.w - w) / 2, y0 = (r.h - h) / 2;
	if (pad) {
		/* the pad's face, the window cut in it (its edge in shadow), the
		 * VMU's own face inside, a dark line round its glass */
		const SDL_Color shell = light ? (SDL_Color) { 232, 232, 228, 255 } : (SDL_Color) { 12, 12, 14, 255 };
		const SDL_Color edge = light ? (SDL_Color) { 186, 186, 180, 255 } : (SDL_Color) { 44, 45, 50, 255 };
		const SDL_Color body = light ? (SDL_Color) { 246, 246, 242, 255 } : (SDL_Color) { 26, 27, 31, 255 };
		const SDL_Color rim = light ? (SDL_Color) { 70, 74, 82, 255 } : (SDL_Color) { 0, 0, 0, 255 };
		ui_fill(s, (SDL_Rect) { 0, 0, r.w, r.h }, shell);
		SDL_Rect win = { x0 - 8 * k, y0 - 7 * k, w + 16 * k, h + 15 * k };
		ui_fill_round(s, win, edge, 5 * k);
		ui_fill_round(s, (SDL_Rect) { win.x + k, win.y + k, win.w - 2 * k, win.h - 2 * k }, body, 4 * k);
		ui_fill(s, (SDL_Rect) { x0 - k, y0 - k, w + 2 * k, h + 2 * k }, rim);
		if (!writes) ui_fill(s, (SDL_Rect) { x0, y0, w, h }, light ? (SDL_Color) { 150, 176, 150, 255 } : (SDL_Color) { 20, 26, 22, 255 }); /* (its glass, nothing on it) */
	} else {
		ui_fill(s, (SDL_Rect) { 0, 0, r.w, r.h }, black);
	}
	if (!lcd || !writes) return; /* (nothing drawn yet: black, or the pad's window with the VMU's face dark) */
	const int gap = grid && k >= 4 ? (k >= 16 ? k / 12 : 1) : 0;
	const SDL_Color on = lit ? GLASS : INK;
	ui_fill(s, (SDL_Rect) { x0, y0, w, h }, lit ? black : GLASS);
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
