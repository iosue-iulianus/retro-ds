/* RetroAchievements, casual (softcore) mode, through rcheevos' rc_client.
 *
 * The account is the one signed in in the game list's Settings (ra_sign_in),
 * kept as a token in <state_dir>/ra/login.cfg, unless retrods.cfg names one
 * (ra_username, ra_password). Hardcore mode is out of RetroDS's scope: the
 * second screens write to games, and rewind and save states stay on. Server requests run in a
 * background thread (the system's curl; Android: Java's HttpURLConnection);
 * their results are handed to rc_client on the main thread. Unlocks and the
 * game's progress show as popups on the second screen.
 *
 * Built where RETRODS_RA is defined; elsewhere these are no-ops. */
#ifndef RETRODS_RA_H
#define RETRODS_RA_H

#include "config.h"
#include "emu.h"

#include <SDL.h>

#include <stdbool.h>

/* ra_account's answer */
enum { RA_ACCOUNT_NONE, RA_ACCOUNT_BUSY, RA_ACCOUNT_OK, RA_ACCOUNT_FAILED, RA_ACCOUNT_OFF };

#ifdef RETRODS_RA
/* At start-up: reads the account and starts signing in. */
void ra_init(const Config* cfg);
void ra_shutdown(void);
/* A game started / ended (the core running it stays valid in between). */
void ra_game_start(Emu* e, const char* romPath);
/* The disc in the drive, of a game on more than one: at the start when it
 * isn't romPath's, and at each change (each disc has a hash of its own). */
void ra_disc_in(const char* path);
/* A game played with a patch (GEN-9): no achievements (RetroAchievements
 * doesn't allow patched games), the banner says so instead */
void ra_game_patched(void);
void ra_game_end(void);
/* After each emulated frame. */
void ra_frame(void);
/* Each loop iteration without emulation (paused, menus). */
void ra_idle(void);
/* The game was restarted. */
void ra_reset(void);
/* Save states: the achievement progress goes in <state>.ra beside them. */
void ra_state_saved(const char* statePath);
void ra_state_loaded(const char* statePath);
/* The notices, on the given screen, in Look and Feel's Banner style and at its Banner position (#84). */
void ra_draw(int screen);
/* A sample notice, at rest (not sliding), on the given screen in c's Banner
 * style and position: Look and Feel's preview of those rows (#105). One
 * along the bottom keeps bottomRoom pixels clear under it (the game list's
 * hint pill, #107; 0: none). */
void ra_draw_sample(int screen, const Config* c, int bottomRoom);
/* the sample comes in again, sliding as an unlock's does (an Unlock sound heard, a banner row stepped) */
void ra_sample_replay(void);
/* a play frame the tests didn't draw (RETRODS_DRAW_SHOTS_ONLY): the
 * notice's time goes on as if it had been */
void ra_undrawn_frame(void);
/* a notice for a test (a script's RA_NOTE line): kind "unlock", "game",
 * "done" or "note" with the loaded set's data (RETRODS_RA_OFFLINE), "" a
 * plain one */
void ra_test_note(const char* kind);
/* The achievements as they stand, for the game's page in the game list (#170): written into the
 * game's .played file as it closes (how many, the latest, the closest), and the whole set a line
 * each into listFile (the page's Achievements list). Nothing with no set loaded. */
void ra_page_record(const char* file, const char* listFile);
/* Signed in (or trying): the pause menu offers the achievements page. */
bool ra_enabled(void);
/* The pause menu's achievements page (#84, docs/MENUS.md): opened, closed;
 * the header's tabs (All, Unlocked, Locked with their counts; the one lit,
 * or -1: no list to filter, signed out or loading); a tab chosen; the page
 * drawn in the game screen's area under the header; the second screen
 * (false: nothing of the page's, the menu's Paused); the buttons and the
 * fingers, each answering RA_PAGE_*. */
enum { RA_KEY_UP, RA_KEY_DOWN, RA_KEY_LEFT, RA_KEY_RIGHT, RA_KEY_L1, RA_KEY_R1, RA_KEY_L2, RA_KEY_R2, RA_KEY_Y, RA_KEY_A, RA_KEY_B };
enum { RA_PAGE_USED, RA_PAGE_CLOSE /* back to the Game page */, RA_PAGE_INTEGRATIONS /* close the game for Settings > Integrations */ };
void ra_page_open(void);
void ra_page_close(void);
int ra_page_tabs(char labels[3][48]);
void ra_page_filter(int filter);
void ra_page_draw(int screen, SDL_Rect area);
bool ra_page_draw_other(int screen);
int ra_page_key(int key, bool twoScreens);
/* The page on the set a game left as it closed (ra_page_record's listFile), with no game loaded
 * (#170: a game's page in the game list opens it): the same page, its tabs, sets, sort and other
 * screen, from the file alone. False: nothing kept there. Closed with ra_page_close. */
bool ra_page_open_stored(const char* file);
/* The page's header, Back and All / Unlocked / Locked between the L1 and R1 keys: the pause menu
 * draws it with its own numbers (g), a game's page with ra_page_head's (the pause menu's for a
 * full menu). Its boxes (0 Back, 1 to 3 the filters), the page's area under it, and the header
 * drawn (l1, r1: the keys' pictures, kw x kh). */
typedef struct {
	int margin, w, h, gap, tabY, top, cap, rad, pad, prompt;
} RaHead;
RaHead ra_page_head(int scr);
SDL_Rect ra_page_head_box(const RaHead* g, int i);
SDL_Rect ra_page_head_area(int scr, const RaHead* g);
void ra_page_head_draw(int scr, const RaHead* g, SDL_Texture* const* l1, SDL_Texture* const* r1, int kw, int kh);
/* what's selected on it, for the menu's haptics (#109): which of its lists
 * (a set under a filter; the selected one's card over it is another), and
 * the row and column there */
void ra_page_where(int* part, int* row, int* col);
int ra_page_touch(int screen, SDL_Rect area, int kind, int x, int y, bool twoScreens);
/* The Settings screen's sign-in (Android): the account's state, its user
 * name and the last error; signing in with a password (in the background:
 * watch ra_account, and call ra_idle meanwhile); signing out (forgets the
 * token). Both do nothing while a sign-in is under way. */
int ra_account(char* user, size_t userSize, char* msg, size_t msgSize);
void ra_sign_in(const char* user, const char* password);
void ra_sign_out(void);
#else
static inline void ra_init(const Config* cfg) { (void) cfg; }
static inline void ra_shutdown(void) {}
static inline void ra_game_start(Emu* e, const char* romPath) { (void) e, (void) romPath; }
static inline void ra_disc_in(const char* path) { (void) path; }
static inline void ra_game_patched(void) {}
static inline void ra_game_end(void) {}
static inline void ra_frame(void) {}
static inline void ra_idle(void) {}
static inline void ra_reset(void) {}
static inline void ra_state_saved(const char* statePath) { (void) statePath; }
static inline void ra_state_loaded(const char* statePath) { (void) statePath; }
static inline void ra_draw(int screen) { (void) screen; }
static inline void ra_draw_sample(int screen, const Config* c, int bottomRoom) { (void) screen, (void) c, (void) bottomRoom; }
static inline void ra_sample_replay(void) {}
static inline void ra_undrawn_frame(void) {}
static inline void ra_test_note(const char* kind) { (void) kind; }
static inline void ra_page_record(const char* file, const char* listFile) { (void) file, (void) listFile; }
static inline bool ra_enabled(void) { return false; }
enum { RA_KEY_UP, RA_KEY_DOWN, RA_KEY_LEFT, RA_KEY_RIGHT, RA_KEY_L1, RA_KEY_R1, RA_KEY_L2, RA_KEY_R2, RA_KEY_Y, RA_KEY_A, RA_KEY_B };
enum { RA_PAGE_USED, RA_PAGE_CLOSE, RA_PAGE_INTEGRATIONS };
static inline void ra_page_open(void) {}
static inline void ra_page_close(void) {}
static inline int ra_page_tabs(char labels[3][48]) { (void) labels; return -1; }
static inline void ra_page_filter(int filter) { (void) filter; }
static inline void ra_page_draw(int screen, SDL_Rect area) { (void) screen, (void) area; }
static inline bool ra_page_draw_other(int screen) { (void) screen; return false; }
static inline int ra_page_key(int key, bool twoScreens) { (void) key, (void) twoScreens; return RA_PAGE_CLOSE; }
static inline void ra_page_where(int* part, int* row, int* col) { *part = *row = *col = 0; }
static inline bool ra_page_open_stored(const char* file) { (void) file; return false; }
typedef struct {
	int margin, w, h, gap, tabY, top, cap, rad, pad, prompt;
} RaHead;
static inline RaHead ra_page_head(int scr) { (void) scr; return (RaHead) { 0 }; }
static inline SDL_Rect ra_page_head_box(const RaHead* g, int i) { (void) g, (void) i; return (SDL_Rect) { 0, 0, 0, 0 }; }
static inline SDL_Rect ra_page_head_area(int scr, const RaHead* g) { (void) scr, (void) g; return (SDL_Rect) { 0, 0, 0, 0 }; }
static inline void ra_page_head_draw(int scr, const RaHead* g, SDL_Texture* const* l1, SDL_Texture* const* r1, int kw, int kh) {
	(void) scr, (void) g, (void) l1, (void) r1, (void) kw, (void) kh;
}
static inline int ra_page_touch(int screen, SDL_Rect area, int kind, int x, int y, bool twoScreens) {
	(void) screen, (void) area, (void) kind, (void) x, (void) y, (void) twoScreens;
	return RA_PAGE_USED;
}
static inline int ra_account(char* user, size_t userSize, char* msg, size_t msgSize) {
	if (userSize) user[0] = 0;
	if (msgSize) msg[0] = 0;
	return RA_ACCOUNT_OFF;
}
static inline void ra_sign_in(const char* user, const char* password) { (void) user, (void) password; }
static inline void ra_sign_out(void) {}
#endif

#endif
