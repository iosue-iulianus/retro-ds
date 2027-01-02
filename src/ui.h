/* Windows, physical screens, input and drawing shared by the library and the game. */
#ifndef RETRODS_UI_H
#define RETRODS_UI_H

#include "config.h"
#include "textfont.h"

#include <SDL.h>
#include <stdbool.h>
#include <stdint.h>

typedef struct {
	SDL_Window* win;
	SDL_Renderer* ren;
	/* Android's second screen (win is NULL): drawn at ui_present from
	 * recorded calls (ui.c), with the game screen's renderer into the
	 * second display's window (GPU), or failing that with a software
	 * renderer into surf, which is then copied over. */
	bool offwin;
	SDL_Surface* surf;
	bool retained; /* drawn from recorded calls at ui_present, only when they change (Android) */
} View;

/* A physical screen: a rectangle inside one view's output. */
typedef struct {
	int view;
	SDL_Rect rect;
	/* where the game's pictures go (ui_image_pixels, ui_image_rect): the
	 * whole screen, or with screen_match the part matching the other
	 * screen (local coordinates) */
	SDL_Rect pic;
	/* where in pic a picture that doesn't fill it goes, top to bottom:
	 * 0 centred, 1 against pic's bottom, -1 against its top
	 * (screen_placement = gap: each screen's against the other) */
	int align;
} Screen;

extern View views[2];
extern int nViews;
extern Screen screens[2];
extern int nScreens;

/* Logical buttons (after face-button mapping). */
enum {
	B_A, B_B, B_X, B_Y, B_START, B_SELECT, B_HOME, B_L, B_R, B_L2, B_R2, B_L3,
	B_UP, B_DOWN, B_LEFT, B_RIGHT, B_COUNT
};
extern bool btnNow[B_COUNT], btnPrev[B_COUNT];
static inline bool btn_pressed(int b) {
	return btnNow[b] && !btnPrev[b];
}
static inline bool btn_released(int b) {
	return !btnNow[b] && btnPrev[b];
}

/* Pointer (touch or mouse) event in screen-local pixels. */
typedef struct {
	int kind; /* 0 none, 1 down, 2 up, 3 motion; with ui_set_pinch, 4 two
	           * fingers (at their middle), 5 one of two lifted (at the other) */
	int screen;
	int x, y;
	float span; /* kind 4: the fingers' distance apart, pixels */
} Pointer;
/* Two-finger events (kinds 4 and 5) wanted, while something can pinch;
 * otherwise they're dropped */
void ui_set_pinch(bool on);

bool ui_init(Config* cfg, bool wantDual);
void ui_shutdown(void);
/* a renderer reset since the last call (SDL_RENDER_*_RESET) */
bool ui_render_reset(void);
/* ui.c's own textures let go, to be made again (after a wake) */
void ui_textures_reset(void);
void ui_layout(void);
/* the game being played wants the first (top) screen, until the player
 * chooses (its module's gameFirst; ui_layout applies it) */
extern bool uiGameFirst;
/* Call once per loop iteration: sway fixups, script ticks. */
void ui_tick(void);
uint64_t ui_ticks(void);
/* The clock for animations and timed things (as SDL_GetPerformanceCounter
 * and SDL_GetTicks): SDL's, or with RETRODS_SYNC=1 (tests) exactly a game
 * frame a tick. Not for measuring how long work took. */
Uint64 ui_clock(void);
Uint32 ui_clock_ms(void);

/* The two screens' shapes differ (by more than 2%): screen_match can do
 * something. */
bool ui_screens_differ(void);
/* Works out the screens' picture areas again (screen_match or
 * screen_placement changed). */
void ui_layout_pictures(void);
/* the left stick as the D-pad (issue #57); on in the menus whatever the setting */
void ui_stick_dpad(bool on);
/* The left stick as the pad has it now, each way -32768 to 32767 (right
 * and down positive): for a game whose own pad has a stick (the
 * Dreamcast's). */
void ui_left_stick(int* x, int* y);
/* The pixels per inch of each screen, if known (0 if not). */
float ui_screen_ppi(int screen);
/* The gap between the two screens' pictures, mm, for what crosses from one
 * to the other: the player's setting (screen_gap_mm), else the known
 * device's (the Duo's 25, the Thor's 20), else 0. */
float ui_screen_gap_mm(void);
/* The device's own gap, where known, and its name in a few letters ("Duo",
 * "Thor"): what the setting's Automatic stands for. False: not known. */
bool ui_known_gap(const char** device, int* mm);
int ui_touch_screen(void); /* index into screens[] */
/* Whether the touch screen follows the last screen touched (Android; on by
 * default). The game list turns it off: a tap on its other screen moved the list there. */
void ui_touch_follow(bool on);
int ui_other_screen(void); /* the non-touch screen, or the touch screen if there's only one */

/* Pump SDL events. Returns false when the app should quit. Pointer events are
 * queued for ui_next_pointer(); window changes re-run the layout. */
bool ui_events(void);
/* Called from ui_events when the app is about to be put in the background
 * (Android: Home, the task switcher, the screen turning off...), where it
 * may be killed without notice. NULL: nothing. */
void ui_on_background(void (*fn)(void));
/* Called from ui_events when the app is back in the foreground. NULL: nothing. */
void ui_on_foreground(void (*fn)(void));
bool ui_next_pointer(Pointer* p);
/* The player did something this turn of the loop: a button is down or was
 * just let go, or a touch was handed out (ui_next_pointer). What changes
 * without it (a list arriving, a notice opening) isn't the player's move. */
bool ui_input_now(void);
void ui_read_buttons(void);

/* Input script for automated testing (see config_usage). */
void ui_load_script(const char* path);
/* a script's REPORT line ran: a bug report is wanted now (once) */
bool ui_script_report(void);
/* a test script's RA_NOTE line has run (once): the play loop shows a RetroAchievements notice */
const char* ui_script_ra_note(void); /* NULL, or the kind after RA_NOTE: ("" for none) */
/* a script's SHOT:file.png due now (NULL: none): the play loop takes it
 * with ui_screenshot_stacked once the screens are drawn */
const char* ui_script_shot_png(void);
bool ui_script_shot_pending(void); /* (a SHOT is due this frame, not yet taken) */
/* how a script's UNTIL and PEEK lines read the game's memory (a play
 * session's; NULL: none): n bytes at a CPU address, false if it can't;
 * and a HASH line the game's picture as a number */
void ui_script_reader(bool (*fn)(uint32_t addr, uint8_t* out, int n), uint32_t (*hash)(void));
/* Text typed on a keyboard (desktop; Android uses a dialog): on clears it
 * to initial and starts SDL's text input, the keys no longer acting as
 * buttons; typed is what's there so far; done is 1 after Enter, -1 after
 * Escape (once each), else 0. An input script's TEXT:words_with_underscores
 * types them and Enter. */
void ui_text_entry(bool on, const char* initial);
const char* ui_text_typed(void);
int ui_text_done(void);

void ui_clear(void);
void ui_present(void);
/* Which views the last ui_present drew (bit 0: view 0, bit 1: view 1; on
 * Android a view whose picture didn't change isn't redrawn). */
int ui_last_redraws(void);
/* Time the last ui_present spent drawing / presenting a view (ms). */
double ui_last_present_ms(int view);

/* Android: the view whose presents should follow its display's refresh
 * (the one the game is on: each frame is shown, none dropped when one comes
 * a little late); -1 for none. Elsewhere: nothing. */
void ui_sync_view(int view, int every); /* every: refreshes a frame (2 at 120 Hz) */
/* frames given a time to be shown (the swap interval refused, Android): the loop keeps the game's exact time */
bool ui_present_timed(void);
bool ui_script_quiet(void);
/* an input script is running (tests: frame-exact, so nothing may run frames on its own) */
bool ui_scripted(void);
/* a script is running and its notes are typed in RetroDS's own boxes (its
 * TEXT: lines and buttons reach those): until a SYSTEM_TEXT line, after
 * which the system's text box is used as without a script */
bool ui_script_text_here(void);
/* The refresh rate (Hz) of the display a view is on; 0 if unknown. */
double ui_display_hz(int view);

/* Android: the next ui_present draws `first` (the game's view) first, and
 * puts off redrawing the other view to the next frame (at most a few in a
 * row) if the frame, started at frameStart (performance counter), has
 * already used budgetMs: an animation step a frame late isn't seen, a late
 * game frame is. first < 0: no ordering. Elsewhere: nothing. */
void ui_present_budget(int first, Uint64 frameStart, double budgetMs);

SDL_Renderer* ui_ren(int screen);
/* Draws a texture (one per view, indexed by view) letterboxed into a screen area.
 * For every ui_image* call: texPerView must stay where it is, and its
 * textures alive, until the frame is presented (ui_present). On Android the
 * call is recorded and played back then, and the pair is read again (so a
 * picture freed with ui_free_image in between draws nothing). A pair in a
 * local of the caller's is gone by then: the desktop draws at once and never
 * shows it, the desktop Android build under the sanitizers does (#120). */
void ui_image(int screen, SDL_Texture* const* texPerView, int w, int h, const char* mode, const SDL_Rect* areaLocal);
/* the same, alpha (0-255) over its own (a fade) */
void ui_image_alpha(int screen, SDL_Texture* const* texPerView, int w, int h, const char* mode, const SDL_Rect* areaLocal, Uint8 alpha);
/* the src part of a texture (its pixels) into dst (screen-local), nearest neighbour */
void ui_image_part(int screen, SDL_Texture* const* texPerView, SDL_Rect src, SDL_Rect dstLocal);
/* the same, smoothed: for art made finer than the screen shows it */
void ui_image_part_smooth(int screen, SDL_Texture* const* texPerView, SDL_Rect src, SDL_Rect dstLocal);
/* Pixel-art drawing for the game and map: whole-number prescale (sharp at any
 * size), optional LCD grid, then filtered to the final size on the GPU.
 * lcd: 0 no grid, 1 a cell per pixel, n a cell per n x n pixels (a picture
 * made at n times the GBA's resolution, like Mario Kart's HUD screen). */
void ui_image_pixels(int screen, SDL_Texture* const* texPerView, int w, int h, const char* mode, int lcd);
/* ...moved dy pixels down from there (sliding in: A Link to the Past's items, ALTTP-1) */
void ui_image_pixels_at(int screen, SDL_Texture* const* texPerView, int w, int h, const char* mode, int lcd, int dy);
/* the same drawing into a place of the caller's (screen-local; clipped to
 * the screen): for a picture that carries the game's on, to look as it does */
void ui_image_pixels_to(int screen, SDL_Texture* const* texPerView, int w, int h, SDL_Rect dstLocal, int lcd);
/* the player's shader over what's drawn in r (screen-local), as over a
 * picture `lines` high shown there: how a second screen's page says how many
 * lines it has, if it's put together from pieces of several sizes (one drawn
 * whole by ui_image_pixels has its own, by `lcd`: SHADER_ON). A pattern
 * (Basic scanlines) is laid over it here; a CRT shader takes the lines from
 * here once the page is finished (ui_crt_page_begin). Nothing with the shader off */
void ui_shader_over(int screen, SDL_Rect r, int lines);
/* The game's screen through a CRT shader (crt.h, #229): between the two
 * calls the screen is a picture w x h, in the game's own pixels, and all
 * that's drawn on it (the game's picture, whatever covers part of it) lands
 * there: ui_image_rect gives the whole of it. ui_crt_end runs the shader
 * over the finished picture, into dst (screen-local), or draws it plain
 * where the shader can't run. False: no such picture here, draw as without. */
bool ui_crt_begin(int screen, int w, int h, SDL_Rect dst);
void ui_crt_end(int screen);
/* The same for a second screen's page (#238), at the screen's own size: what's
 * drawn until ui_crt_end is laid out and drawn as without, and keeps its
 * detail; the shader's lines are those the page says (ui_shader_over, or a
 * picture drawn with SHADER_ON). One that says none stays plain. False: no CRT
 * shader is on, or it can't be made: draw as without. */
bool ui_crt_page_begin(int screen);
bool ui_crt_page_on(void); /* between the two, for a page */
/* Where ui_image_pixels puts a w x h image on a screen (screen-local coords). */
SDL_Rect ui_image_rect(int screen, int w, int h, const char* mode);
/* How far ui_image_pixels' smoothing carries a pixel's colour past its
 * edges on that screen, in the image's pixels (0 at whole sizes). */
double ui_image_pixels_spread(int screen, int w, int h, const char* mode, int lcd);
void ui_fill(int screen, SDL_Rect local, SDL_Color c);
/* A filled quadrilateral, its points in screen-local pixels in order round
 * it (they may lie outside the screen: it's clipped to it) */
void ui_fill_quad(int screen, const SDL_FPoint p[4], SDL_Color c);
/* Clip drawing to a rectangle (renderer coordinates), or NULL for none. */
void ui_clip(int screen, const SDL_Rect* clip);
/* SDL_UpdateTexture (whole texture) that ui.c notices: use it for anything
 * drawn on the screens, so the second screen on Android redraws. */
void ui_update_texture(SDL_Texture* t, const void* px, int pitch);
/* Colour correction for everything given to ui_update_texture (the game's
 * pictures, ABGR8888): the GBA's own screen, as mGBA's GBA Color shader
 * (sRGB profile, Darken Screen 0.5) draws it. */
void ui_color_correction(bool on);
/* Display > Shader (config.h SH_*): the subpixel presets brighten every
 * picture given to ui_update_texture (their stripes darken it again); the
 * pattern itself is drawn by ui_image_pixels from cfg->shader, a CRT
 * shader by ui_crt_end. */
void ui_shader(int sh);
/* One colour through it (for tests and the second screen's own grey) */
uint32_t ui_color_correct(uint32_t abgr);
/* Filled box with rounded corners (radius in pixels). */
void ui_fill_round(int screen, SDL_Rect local, SDL_Color c, int radius);
/* the menus' buttons: a raised key (see ui.c), in the dark or light theme */
enum { KEY_PLAIN, KEY_SEL, KEY_LIT, KEY_PANEL /* (ui_panel's) */, KEY_FLAT /* (a plain key on a panel: no rim) */,
       KEY_WARN /* (amber, glowing: a button asking first, "Load Slot 2?") */ };
/* the amber of KEY_WARN, and the dark red for text on it */
#define UI_WARN ((SDL_Color) { 245, 166, 35, 255 })
#define UI_WARN_INK ((SDL_Color) { 150, 10, 10, 255 })
void ui_key(int screen, SDL_Rect local, int radius, int state);
/* the corner radius ui_key draws a key of that size with (it asked for radius) */
int ui_key_radius(SDL_Rect r, int radius);
/* Lists (the owner, Dec 7, 2026: no border round every row): a row is just
 * its text, a faint line between two rows (ui_group_line), the selected
 * one a KEY_SEL key. ui_group: the rows on one glass card (not used now). */
void ui_group(int screen, SDL_Rect r, int radius);
/* A panel (Settings, the picker, a card) as glass: mostly the header's
 * colour, a little of what's behind showing, a light along its top, a
 * bright rim, a soft shadow (the owner, Dec 7, 2026). */
void ui_panel(int screen, SDL_Rect r, int radius);
void ui_group_line(int screen, int x, int y, int w);
/* the same line, upright (between two panes: Settings > Integrations) */
void ui_group_vline(int screen, int x, int y, int h);
/* something dark drawn here (a glass pill): text over it keeps its colour in the light theme */
void ui_dark_layer(int screen, SDL_Rect r);
/* one of the menus' picture icons (icons.h ICON_*) in colour c, filling box */
void ui_icon(int screen, int id, SDL_Rect box, SDL_Color c);
void ui_theme(int light);
/* The menus' accent colour (Settings > Display > Color): what's selected, the
 * edges and glows, the panels' tint and the highlight for chosen values,
 * pills and bars. Each has a dark and a light version (the theme's), made to
 * read on the keys and panels they sit on. */
enum { AC_BG, AC_HEADER, AC_ROW, AC_BTN, AC_BTN_SEL, AC_EDGE, AC_HI, AC_HI_INK, AC_SEL_MID, AC_LIT_MID,
       AC_SEL_HI, AC_SEL_LO, AC_SEL_EDGE, AC_SEL_BORDER, AC_SEL_RING, AC_LIT_BORDER, AC_LIT_HI, AC_LIT_LO, AC_LIT_EDGE, AC_COUNT };
#define ACCENT_COUNT 7
void ui_accent(const char* id);              /* by its name in the config ("red"...); unknown: red */
const char* ui_accent_id(void);              /* the one in use now, by its name */
SDL_Color ui_accent_color(int role);
bool ui_theme_light(void);
/* What's drawn until ui_inactive(false) is a control greyed out because it
 * can't be used now: noted as such for the theme check (issue #86), which
 * measures no contrast since #278. Nothing else changes. */
void ui_inactive(bool on);
SDL_Color ui_key_ink(void);
/* a setting's value on its row: the highlight colour; with red, red (white
 * on the selected row) instead of red's gold (the owner, Dec 7, 2026) */
SDL_Color ui_value_color(bool selected);          /* text and icons on a key */
SDL_Color ui_key_mid(int state);
SDL_Color ui_ink_on(SDL_Color bg); /* text on a coloured key or tab: dark ink on a pale one, white on a deep one */    /* about the key's colour (for cut-outs) */
/* Text in Barlow (textfont.h: TF_BOLD for labels and headings, TF_BODY for
 * longer text), any UTF-8 string, capitals capPx tall and centred on cy.
 * align: -1 starts at x, 0 is centred on x, 1 ends at x. */
void ui_font_text(int screen, int font, int x, int cy, int capPx, const char* text, SDL_Color c, int align);
int ui_font_width(int font, int capPx, const char* text);
/* the language changed (i18n_set): drop the old text's pictures and widths, set the script's fonts */
void ui_language_changed(void);
/* Word-wrapped to width, starting at the top-left x, y; returns the y below. */
int ui_font_wrap(int screen, int font, int x, int y, int width, int capPx, const char* text, SDL_Color c);
/* the same, flowing round a box on the right: the lines from narrowY down are only narrowW wide */
int ui_font_wrap_around(int screen, int font, int x, int y, int width, int capPx, const char* text, SDL_Color c, int narrowY, int narrowW);
/* The height ui_font_wrap would take (lines x twice the cap height), without drawing. */
int ui_font_wrap_height(int font, int width, int capPx, const char* text);
/* A title fitted into area (bold, centred, at most capMax tall, on one line
 * or broken in two at a space): a placeholder for a game's logo. */
void ui_title_block(int screen, SDL_Rect area, const char* text, int capMax, SDL_Color c);
/* Labels: bold, centred on cx, cy. */
void ui_label(int screen, int cx, int cy, int capPx, const char* text, SDL_Color c);
int ui_label_width(int screen, int capPx, const char* text); /* width ui_label draws */
void ui_dim(int screen, Uint8 alpha);
void ui_text(int screen, int x, int y, int px, const char* s, SDL_Color c);
int ui_text_width(const char* s, int px);
void ui_text_center(int screen, int cx, int y, int px, const char* s, SDL_Color c);
/* Pixel size for text so that it is legible on this screen. */
float ui_px(int screen); /* the layout unit: screen height / 192 (4 at 768), at least 2 */

/* Loads a BMP into one texture per view. Returns false if missing. */
bool ui_load_image(const char* path, SDL_Texture* out[2], int* w, int* h, bool smooth);
/* Textures of a picture made in memory (taken over: freed here). */
/* A 3D console (con3d.h) drawn into r of a screen, added to what's there;
 * can: that screen's renderer is able to */
bool ui_con3d_can(int screen);
void ui_con3d(int screen, SDL_Rect r, const void* pose /* a Con3DPose */);
bool ui_load_surface(SDL_Surface* s, SDL_Texture* out[2], int* w, int* h, bool smooth);
/* A picture built into the app (a PNG in memory), smooth-scaled. */
bool ui_load_png(const unsigned char* png, size_t size, SDL_Texture* out[2], int* w, int* h);
/* One of the built-in images (BRAND_* in brand.h), smooth-scaled. */
bool ui_load_brand(int id, SDL_Texture* out[2], int* w, int* h);
/* A button prompt (BRAND_BTN_*) with its disc and its letter in these colours. */
bool ui_load_brand_inked(int id, SDL_Color disc, SDL_Color ink, SDL_Texture* out[2], int* w, int* h);
void ui_free_image(SDL_Texture* tex[2]);
/* A game's title logo: <asset_dir>/logos/<CODE>.png|.bmp|.jpg if the user
 * put one there; else a scraped one in logo_folder named after the ROM file;
 * either sized as the extracted logo is (GEN-11); else the one extracted from the ROM
 * (art/<system>/<CODE>/title.png, folders.h), which is queued for extraction in the
 * background if it doesn't exist yet (watch logo_generation() and call
 * again). pixelArt: one pixel per GBA pixel, drawn with "integer". */
/* A scraped logo not pixelated: LOGO_SUB of its pixels per GBA pixel. */
#define LOGO_SUB 4
/* The game's logo as an RGBA32 surface (caller frees): the user's file, a
 * scraped one, or the one extracted from the title screen; NULL if none
 * exists yet. *sub (may be NULL): the surface's pixels per GBA pixel (1,
 * or LOGO_SUB for a scraped logo at full resolution). */
SDL_Surface* ui_logo_surface(const Config* c, const char* rom, const char* code, bool* pixelArt, int* sub);
bool ui_load_logo(const Config* cfg, const char* rom, const char* code, SDL_Texture* tex[2], int* w, int* h,
                  bool* pixelArt);
/* The last logo loaded is a scraped one sized before the extracted logo
 * existed (load it again once logo_generation() changes). */
bool ui_logo_provisional(void);
/* Where the game's logo comes from (GEN-11); path: its file. */
enum { LOGO_EXTRACTED, LOGO_OWN, LOGO_SCRAPED };
/* The last logo choice in words (which file, or why a custom one wasn't used). */
const char* ui_logo_note(void);
int ui_logo_source(const Config* c, const char* rom, const char* code, char* path, size_t n);
/* The game has an own or scraped logo, used or not (custom_logos off). */
bool ui_logo_custom(const Config* c, const char* rom, const char* code);
/* The extracted logo queued for extraction if it's needed and missing (a
 * scraped logo needs it too: it takes its size from it). */
void ui_logo_queue(const char* rom, const char* code);
/* An RGBA32 picture resampled to w x h (averaged down; nearest pixel up). */
SDL_Surface* ui_resample(const SDL_Surface* s, int w, int h);

void ui_screenshot(const char* path);
/* A screen as now drawn (call before ui_present), as textures (one per
 * view, freed with ui_free_image) of its size */
bool ui_snapshot_screen(int screen, SDL_Texture* out[2], int* w, int* h);
/* An input script's LOAD:file, once (NULL if none is due): the play session
 * loads that state as a quick load would, the second screen kept. */
const char* ui_script_load(void);
/* The screens as currently drawn (call before ui_present), stacked top to
 * bottom in screen order, saved as PNG. */
bool ui_screenshot_stacked(const char* pngPath);
/* ...and, keep not NULL, the picture at half size (RGBA, malloc'd, the
 * caller's) for a preview; pngPath NULL: only that, nothing written */
bool ui_screenshot_stacked_keep(const char* pngPath, unsigned char** keep, int* keepW, int* keepH);
void ui_osd(const char* fmt, ...);
void ui_osd_long(const char* fmt, ...); /* (the same for 5 s: a warning) */
int ui_volume(void); /* RetroDS's own sound volume, 0-100 (100 unless launch.sh asks for one) */
const char* ui_osd_text(void); /* NULL when expired */
float ui_osd_fade(void);        /* 0 .. 1: the message fading in and out */

/* Raw controller input for the button mapper (mapper.c): queued from
 * ui_events while capturing. kind: 'b' button down, 'h' hat (value: the
 * SDL_HAT_* direction), 'a' axis motion (value), 'k' a key (index: its
 * scancode; keys can't be mapped). */
typedef struct {
	int kind;
	SDL_JoystickID which;
	int index, value;
} RawInput;
void ui_raw_capture(bool on);
bool ui_next_raw(RawInput* r);
/* Where the mappings made with the button mapper are kept (loaded at start). */
void ui_mapping_file(char* out, size_t n);
/* Opens controllers that have a mapping now. */
void ui_reopen_pads(void);
/* The controller with this GUID has a mapping made with the button mapper
 * (by position, so Android's label-based A/B swap doesn't apply to it). */
void ui_mapped_by_user(const char* guid);

extern volatile int uiQuit; /* set by signals */

#endif
