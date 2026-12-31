/* A Dreamcast game's second screen: its VMU's screen, as the game draws it
 * (issue #171). The console had this second screen: 48 x 32 pixels in the
 * memory card in the pad, where games put a health line, a play call, a
 * logo. Each of its pixels is drawn whole, in the VMU's own colours (dark
 * pixels on its grey-green glass); nothing is added to the picture, and
 * until the game first draws on it nothing shows on its glass. (The owner's
 * picks, Dec 19, 2026: docs/DECISIONS.md.)
 *
 * Its size goes by the real thing (VMU size, dc_vmu_size): the VMU's
 * screen is 37 mm across, and at 1x it is that on the handheld's screen,
 * by the screen's pixels per inch, each VMU pixel still a whole number of
 * screen pixels.
 *
 * Round it, the pad it sat in (Controller window, dc_controller, on until
 * the player says): the controller's face over the whole screen, its
 * window with the VMU's own face in it, the long line that curves under
 * the window and the Start button below. Drawn here from plain shapes: no
 * picture is shipped, and it is the idea of the pad, not a likeness. A
 * black pad in the dark theme, a white one in the light. This is the
 * owner's exception to Philosophy 3 (nothing on the second screen is
 * invented), made on Dec 19, 2026.
 *
 * For the mockups only, a test's variables: RETRODS_VMU_LOOK=lit (the two
 * colours the other way round), RETRODS_VMU_GRID=1 (a hairline between the
 * pixels), RETRODS_VMU_PAD=plain (the window alone, as the first drawing). */
#include "game_screens.h"
#include "i18n.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

/* the VMU's two colours: its glass and a dark pixel on it */
static const SDL_Color GLASS = { 170, 204, 170, 255 };
static const SDL_Color INK = { 8, 16, 74, 255 };
/* a VMU pixel on the real thing, in mm: its screen is 37 mm for 48 of them */
#define VMU_DOT_MM (37.0 / VMU_W)

/* screen pixels to a VMU pixel: `times` the real VMU's size on this screen
 * (0: as large as fits), a whole number, never more than fits */
static int vmu_pixel(int s, int w, int h, int times) {
	int most = w / VMU_W < h / VMU_H ? w / VMU_W : h / VMU_H;
	if (most < 1) most = 1;
	float ppi = ui_screen_ppi(s);
	if (times <= 0 || ppi <= 0) return most;
	int k = (int) lround(ppi / 25.4 * VMU_DOT_MM * times);
	return k < 1 ? 1 : k > most ? most : k;
}

/* a line `thick` wide from a to b */
static void stroke(int s, float ax, float ay, float bx, float by, float thick, SDL_Color c) {
	float dx = bx - ax, dy = by - ay, len = sqrtf(dx * dx + dy * dy);
	if (len < 0.01f) return;
	float nx = -dy / len * thick / 2, ny = dx / len * thick / 2;
	ui_fill_quad(s, (SDL_FPoint[4]) { { ax + nx, ay + ny }, { bx + nx, by + ny }, { bx - nx, by - ny }, { ax - nx, ay - ny } }, c);
}

/* The pad's face round the window (win), in a screen w x h: the long line
 * that curves under the window from one side of the pad to the other, and
 * the Start button under its lowest point. Left out where the window
 * leaves them no room (a large VMU). */
static void pad_face(int s, int w, int h, SDL_Rect win, int k, SDL_Color line, SDL_Color shell) {
	const float cx = w / 2.0f;
	const float low = win.y + win.h + 6.0f * k; /* the curve's lowest point, under the window */
	const float startH = 5.0f * k; /* (Start: a triangle pointing down, as the pad's own) */
	if (low + 2.5f * k + startH > h) return;
	/* from one edge of the screen to the other, a little above the window's foot there, dipping under it */
	const float half = w * 0.5f, top = win.y + win.h - 2.0f * k;
	const float thick = k * 0.45f < 3 ? 3 : k * 0.45f;
	const int n = 57; /* (odd: the middle piece lies flat across the lowest point; a joint there left a one-pixel nick) */
	float px = 0, py = 0;
	for (int i = 0; i <= n; ++i) {
		float t = -1 + 2.0f * i / n; /* -1 at the left shoulder, 1 at the right */
		float a = fabsf(t);
		float x = cx + t * half, y = low - (low - top) * a * a;
		if (i) stroke(s, px, py, x, y, thick, line);
		px = x, py = y;
	}
	/* Start: a small triangle under the curve, its point down (the owner,
	 * Dec 19, 2026: the whole triangle, not one with a flat foot), the
	 * line's colour round the shell's */
	const float sy = low + 2.5f * k, a = 3.0f * k;
	const float inR = a * startH / (a + sqrtf(a * a + startH * startH)); /* (the circle that fits inside it) */
	const float f = inR > thick ? (inR - thick) / inR : 0; /* (the inner one: every side in by the line's width) */
	const float my = sy + inR;
	ui_fill_quad(s, (SDL_FPoint[4]) { { cx - a, sy }, { cx + a, sy }, { cx, sy + startH }, { cx, sy + startH } }, line);
	if (f > 0) ui_fill_quad(s, (SDL_FPoint[4]) { { cx - a * f, my - inR * f }, { cx + a * f, my - inR * f }, { cx, my + (startH - inR) * f }, { cx, my + (startH - inR) * f } }, shell);
}

/* the VMU's pixels, each k x k of the screen's, `gap` of them left between two */
static void draw_lcd(int s, const uint8_t* lcd, int x0, int y0, int k, bool lit, int gap) {
	const SDL_Color black = { 0, 0, 0, 255 }, on = lit ? GLASS : INK;
	ui_fill(s, (SDL_Rect) { x0, y0, VMU_W * k, VMU_H * k }, lit ? black : GLASS);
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

void dc_vmu_at(int s, int x, int y, int k) {
	uint64_t writes = 0;
	const uint8_t* lcd = emu_vmu_screen(&emu, &writes);
	if (lcd && writes) draw_lcd(s, lcd, x, y, k, false, 0);
	else ui_fill(s, (SDL_Rect) { x, y, VMU_W * k, VMU_H * k }, (SDL_Color) { 20, 26, 22, 255 }); /* (its glass, nothing on it yet) */
}

static void draw_dc_vmu(int s) {
	uint64_t writes = 0;
	const uint8_t* lcd = emu_vmu_screen(&emu, &writes);
	SDL_Rect r = screens[s].rect;
	const char* look = getenv("RETRODS_VMU_LOOK");
	const char* padLook = getenv("RETRODS_VMU_PAD");
	const bool lit = look && !strcmp(look, "lit");
	const bool grid = getenv("RETRODS_VMU_GRID") && atoi(getenv("RETRODS_VMU_GRID"));
	const bool pad = cfg->dcPad;
	const bool light = ui_theme_light();
	const SDL_Color black = { 0, 0, 0, 255 };
	/* (the pad's window takes room round the screen: 9 VMU pixels a side) */
	int k = vmu_pixel(s, r.w, r.h, cfg->dcVmuSize);
	if (pad && (VMU_W + 18) * k > r.w) k = r.w / (VMU_W + 18);
	if (pad && (VMU_H + 18) * k > r.h) k = r.h / (VMU_H + 18);
	if (k < 1) k = 1;
	const int w = VMU_W * k, h = VMU_H * k;
	const int x0 = (r.w - w) / 2;
	int y0 = (r.h - h) / 2;
	if (pad) {
		/* the pad's face, the window cut in it (its edge in shadow), the
		 * VMU's own face inside, a dark line round its glass */
		const SDL_Color shell = light ? (SDL_Color) { 232, 232, 228, 255 } : (SDL_Color) { 12, 12, 14, 255 };
		const SDL_Color edge = light ? (SDL_Color) { 186, 186, 180, 255 } : (SDL_Color) { 44, 45, 50, 255 };
		const SDL_Color body = light ? (SDL_Color) { 246, 246, 242, 255 } : (SDL_Color) { 26, 27, 31, 255 };
		const SDL_Color rim = light ? (SDL_Color) { 70, 74, 82, 255 } : (SDL_Color) { 0, 0, 0, 255 };
		const bool plain = padLook && !strcmp(padLook, "plain");
		/* (the window a little above the middle when there's room: the curve and Start sit under it) */
		if (!plain && (VMU_H + 15 + 12) * k < r.h) y0 -= 3 * k;
		ui_fill(s, (SDL_Rect) { 0, 0, r.w, r.h }, shell);
		SDL_Rect win = { x0 - 8 * k, y0 - 7 * k, w + 16 * k, h + 15 * k };
		if (!plain) pad_face(s, r.w, r.h, win, k, edge, shell);
		ui_fill_round(s, win, edge, 5 * k);
		ui_fill_round(s, (SDL_Rect) { win.x + k, win.y + k, win.w - 2 * k, win.h - 2 * k }, body, 4 * k);
		ui_fill(s, (SDL_Rect) { x0 - k, y0 - k, w + 2 * k, h + 2 * k }, rim);
		if (!writes) ui_fill(s, (SDL_Rect) { x0, y0, w, h }, light ? (SDL_Color) { 150, 176, 150, 255 } : (SDL_Color) { 20, 26, 22, 255 }); /* (its glass, nothing on it) */
	} else {
		ui_fill(s, (SDL_Rect) { 0, 0, r.w, r.h }, black);
	}
	if (!lcd || !writes) return; /* (nothing drawn yet: black, or the pad with the VMU's glass dark) */
	draw_lcd(s, lcd, x0, y0, k, lit, grid && k >= 4 ? (k >= 16 ? k / 12 : 1) : 0);
}

/* ---- the module (modules.h): the Dreamcast's default, every one of its
 * games (#171: each has the same second screen, its VMU) */

/* (what the game draws on its VMU; black until it has: no name, no logo.
 * The owner, Dec 19, 2026) */
static bool dc_draw(int s) {
	draw_dc_vmu(s);
	return true;
}

/* The player's Dreamcast settings, as Flycast's own options (which it reads
 * as it starts, and at its next frame after one changes). */
static void dc_core_options(void) {
	static const struct {
		int lines;
		const char* value;
	} res[] = { { 480, "640x480" }, { 720, "960x720" }, { 960, "1280x960" }, { 1080, "1440x1080" }, { 1440, "1920x1440" } };
	const char* v = res[0].value;
	for (size_t i = 0; i < sizeof(res) / sizeof(res[0]); ++i) {
		if (res[i].lines == cfg->dcResolution) v = res[i].value;
	}
	emu_option_set("reicast_internal_resolution", v);
	char n[8];
	snprintf(n, sizeof(n), "%d", cfg->dcAniso);
	emu_option_set("reicast_anisotropic_filtering", cfg->dcAniso >= 2 ? n : "off");
	emu_option_set("reicast_cable_type", cfg->dcVga ? "VGA" : "TV (Composite)");
	emu_option_set("reicast_region", cfg->dcRegion == 1 ? "Japan" : cfg->dcRegion == 2 ? "Europe" : "USA");
	/* (Flycast's widescreen hack alone: with its per-game widescreen codes
	 * on as well the picture came out widened twice, 2.37 to 1) */
	emu_option_set("reicast_widescreen_hack", cfg->dcWide ? "enabled" : "disabled");
	emu_option_set("reicast_widescreen_cheats", "disabled");
}

static void dc_setting_changed(const char* k) {
	if (!strcmp(k, "dc_resolution") || !strcmp(k, "dc_anisotropic") || !strcmp(k, "dc_vga") || !strcmp(k, "dc_region") || !strcmp(k, "dc_widescreen")) {
		dc_core_options();
		emu_options_changed(&emu); /* (Flycast takes it at its next frame) */
	}
}

/* (whatever resolution Flycast draws at, the console's picture: 4:3, or as
 * wide as the widescreen hack draws it) */
static void dc_picture(int w, int h, int* picW, int* picH) {
	(void) w, (void) h;
	*picH = 240;
	*picW = emu.aspect > 1.4 ? (int) lround(240.0 * emu.aspect) : 320;
}

/* The game screen's scale as it's drawn: the player's, but a game shown
 * wide (Flycast's widescreen) keeps its own shape where "4:3" would press
 * it back into a television's. */
static const char* dc_scale(void) {
	return emu.aspect > 1.4 && !strcmp(cfg->scale, "4:3") ? "fit" : cfg->scale;
}

/* Flycast's options offered, the VMU's size, the controller window (#171) */
static const char* const dcSettings[] = { "dc_resolution", "dc_anisotropic", "dc_widescreen", "dc_vga", "dc_region", "dc_vmu_size", "dc_controller", NULL };
const GameModule dcModule = {
	.sys = SYS_DC,
	.name = "Dreamcast",
	.helpTitle = "Dreamcast games",
	.help = N_("Every Dreamcast game, with its VMU's screen on the second screen as the game draws it, in a Dreamcast controller's window. Each game's settings have the picture's resolution, widescreen and the VMU's size. A game on more than one disc is one game: when it asks for the next disc, Change disc is in the pause menu."),
	.secondScreen = true,
	.logoScreen = true,
	.screenKey = "dc_game_screen", /* (its screen is a setting of its own: the top one until the player says) */
	.settings = dcSettings,
	.draw = dc_draw,
	.setting_changed = dc_setting_changed,
	.core_options = dc_core_options,
	.picture = dc_picture,
	.scale = dc_scale,
};
