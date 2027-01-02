/* Android glue (android.c, Android builds only): the second screen, which
 * Android gives to a Presentation window in Java instead of to SDL, the log,
 * and the start-up defaults. */
#ifndef RETRODS_ANDROID_H
#define RETRODS_ANDROID_H
#ifdef __ANDROID__

#include "config.h"

#include <SDL.h>
#include <stdbool.h>

/* windowID on the finger events forwarded from the second screen */
#define RETRODS_SECOND_WINDOW_ID 0x6BD50002u
/* touches on the activity's display, from its view (RetroDsActivity.onTouch) */
#define RETRODS_MAIN_WINDOW_ID 0x6BD50001u

/* The event type touches from Java come as (SDL_RegisterEvents'), not
 * SDL's finger events: SDL's renderer rewrites every finger event by its
 * viewport at the moment it's pushed, from whichever thread pushes it, and
 * Java's UI thread pushed them while the game thread had the second
 * screen's viewport set (1280 x 960, 120 lines down): about half the
 * touches came out x 1.5, y 1.125 - 135 on the Duo. user.code: 1 down, 2
 * up, 3 motion; user.windowID: one of the ids above; data1, data2: x, y
 * (0..1) as android_touch_pos gives them back. */
Uint32 android_touch_event(void);
void android_touch_pos(const SDL_Event* ev, float* x, float* y);

/* stderr (where all of RetroDS's logging goes) to logcat (tag RETRODS) and to
 * <RETRODS_HOME>/retrods.log. Call first thing in main. */
void android_init_log(void);
/* The folder Java gave us for config, states, logos (RETRODS_HOME), or NULL. */
const char* android_home(void);
/* RetroDS's folder (issue #34): "RetroDS" on the internal storage, or the one
 * the player chose (Settings > Folders: data_dir in data-folder.cfg in the
 * app's own storage, RETRODS_APP_FILES, which updates keep), moved there
 * first if that's new; RETRODS_HOME is set to it. Before android_init_log. */
void android_data_setup(void);
/* data-folder.cfg (in the app's own storage), or false if there's none */
bool android_data_record(char* out, size_t size);
/* Android defaults: ROM folders, screenshots, cheats, no sway. */
void android_config_defaults(Config* cfg);
/* Opens Android's folder picker (the activity goes to the background while
 * it's up). False if it couldn't. The answer comes later: */
bool android_pick_folder(void);
/* Opens a web page in the browser (an intent; false if none could take it): the setup's steamgriddb.com (#81) */
bool android_open_url(const char* url);
/* All files access (MANAGE_EXTERNAL_STORAGE): granted (always before Android 11), and
 * Android's page for it opened (false if none could be): the setup's first page (#81) */
bool android_files_allowed(void);
bool android_files_ask(void);
/* Not now: remembered (the launcher's reminder at each start); RetroDS closed and started again
 * (the setup, once All files access is allowed: its files move to the RetroDS folder) */
void android_files_not_now(void);
void android_restart(void);
/* 1: a folder was picked (its path in out), -1: cancelled, 0: no answer yet. */
int android_take_picked_folder(char* out, size_t size);

/* An HTTP request through Java (Http.java), from any thread
 * (RetroAchievements, updates, SteamGridDB). post NULL: GET. headers: NULL
 * or "Name: value" lines, each ending in a newline (never logged). outPath:
 * download to that file (body unused). Returns the HTTP status, or -1 if
 * there was no answer; *body is malloc'd and 0-terminated. */
int android_http(const char* url, const char* contentType, const char* post, const char* userAgent, const char* headers,
                 const char* outPath, char** body, size_t* len);
/* The player has allowed this (an android.permission's name); and one of the
 * sound service's properties (false: none) */
bool android_allowed(const char* permission);
bool android_audio_property(const char* name, char* out, size_t size);
/* Updates: stops (true) a download to a file, or lets the next one run. */
void android_http_cancel(bool on);
/* Tells Android's media store about a picture or video just written (any
 * thread), so Photos and the gallery show it. */
void android_media_scan(const char* path, const char* mime);
/* Android's share sheet for a picture or video already written */
void android_share(const char* path, const char* mime);
/* A saved clip played on a display, looping, without sound (#170, a game's gallery: Android's own
 * player in a view over RetroDS's picture). second: on the second display (else the activity's);
 * x, y, w, h: the room for it there, in the display's pixels; crop: the part of the clip's frame
 * shown (shares of it), fitted in that room and centred. Stopped with android_clip_stop, and by
 * the activity when RetroDS leaves the front. */
void android_clip_play(const char* path, bool second, int x, int y, int w, int h, const float crop[4]);
void android_clip_stop(void);
/* Menu haptics (#109, haptics.c): whether the device can vibrate; n of
 * Android's built-in ticks, the first after delayMs, then one every gapMs,
 * those still to play from the call before dropped first (n 0: only that).
 * From the game's thread; they play from a timer on Java's UI thread. */
bool android_has_vibrator(void);
void android_menu_ticks(int n, int delayMs, int gapMs);
/* a swipe in from the sides is the game's, not Android's back gesture: on the
 * activity's window, on the second display's (RetroDsActivity.gameEdges) */
void android_game_edges(bool main, bool second);
/* Where screenshots and clips go: Pictures/RetroDS on the shared storage
 * (made if need be); false if it can't be written */
bool android_media_dir(bool video, char* out, size_t size);
/* Hands a downloaded APK to Android's package installer (from a worker
 * thread). False (and why in err) if it couldn't. The installer answers
 * later: */
bool android_install_apk(const char* path, char* err, size_t errSize);
/* 0 nothing new; 1 asking the player to confirm; 2 installed; -1 failed
 * (msg says why); -2 the player cancelled; -3 signed with another key (a
 * test build installed); -4 not enough storage; -5 an older build than
 * the one installed (a test APK built after the release). */
int android_take_install_result(char* msg, size_t size);
/* The same for another app's APK (pkg: RetroDX's, #128; NULL: RetroDS's own), answered the same way */
bool android_install_apk_for(const char* path, const char* pkg, char* err, size_t errSize);
/* What brings RetroDS back after it installs an update over itself (#89:
 * Android closes it to install, and from Android 10 lets no app open itself
 * afterwards): 0 it opens again by itself (Android 9 and older), 1 a
 * notification, "RetroDS was updated. Tap to open.", 2 that notification
 * once the player allows notifications (Android 13 and later: not allowed
 * yet), 3 nothing (notifications switched off): the player opens it. */
int android_reopen_how(void);
/* Android's own question about notifications (when how is 2; update.c asks
 * once ever): waits for the player's answer. From a worker thread (the
 * update's, before its download). */
void android_reopen_ask(void);
/* RetroDX's handoff (#128, RetrodxBridge.java): a request, lines joined by
 * '\n' ("info", "setup", "launch", "pickdriver"); out: its reply ("" done
 * or started, else why not). False if Java couldn't be reached. What comes
 * later (the setup's answer, a picked driver file) by android_take_retrodx_answer. */
bool android_retrodx(const char* request, char* out, size_t size);
bool android_take_retrodx_answer(char* out, size_t size);
/* The sign-in dialog (username prefilled): false if it couldn't open. Its
 * answer comes later: 1 entered (user, password), -1 cancelled, 0 none yet. */
bool android_ra_dialog(const char* user);
int android_take_ra_credentials(char* user, size_t userSize, char* pass, size_t passSize);
/* A secret (secret.h) in the app's own storage, encrypted with a Keystore
 * key (RetroDsActivity.secretLoad / secretSave, Secrets.java). id: letters,
 * digits and '-'. Load: false if there's none or it can't be read; save: ""
 * deletes it. */
bool android_secret_load(const char* id, char* out, size_t n);
bool android_secret_save(const char* id, const char* text);
/* A dialog for a line of text (SteamGridDB's API key, its search): false
 * if it couldn't open. secret: shown as dots, nothing suggested. The
 * answer for that id comes later: 1 entered (out), -1 cancelled, 0 none
 * yet. */
bool android_text_dialog(int id, const char* title, const char* message, const char* hint, const char* text, bool secret);
/* The same for a note in words (a bug report's): an ordinary text field of a
 * few lines, so the keyboard's suggestions and its voice typing are there
 * as in any message. Its answer by android_take_text. */
bool android_note_dialog(int id, const char* title, const char* message, const char* hint);
int android_take_text(int id, char* out, size_t size);

/* Performance hint (Android 13+): on the game thread, once; then each
 * frame's work time (excluding the wait for the next frame). */
void android_perf_init(int64_t targetNs);
void android_perf_report(int64_t workNs);

/* Cores: the game thread alone on the fastest core (the highest-numbered of
 * equals, away from cpu0's interrupts), the map capture thread on the
 * others. android_set_pinning(false) (pin_cores = 0) turns it off; call it
 * before either thread pins itself. */
void android_set_pinning(bool on);
/* The calling thread to the game thread's priority (nice -10, or what the
 * system allows); returns the nice value, or 0 if refused. */
int android_raise_thread(void);
void android_pin_game_thread(void);
void android_pin_worker_thread(const char* what); /* what: for the log */

/* Pixels hidden by a hinge across the middle of the activity's window of
 * w x h (a Surface Duo spanned over both screens), 0 if none. */
int android_hinge_gap(int w, int h);
/* Settings > Rotation (issue #60), for a phone or a Surface Duo (one
 * display): 0 auto (follow the phone), 1 portrait, 2 landscape. Kept in the
 * app's own storage; set also turns the window to it. */
bool android_one_display(void);
int android_rotation_get(void);
void android_rotation_set(int mode);
/* Size of the second display, if there is one. */
bool android_second_size(int* w, int* h);
/* A display's pixels per inch (view 0: the activity's, 1: the second), as
 * Android reports them; 0 if not known. */
int android_screen_gap_mm(void);
float android_display_ppi(int view);
/* Copies a finished frame (ABGR8888, i.e. R,G,B,A bytes) to the second
 * display's surface, if it has one right now. */
void android_second_present(SDL_Surface* frame);

/* GPU path: draw the second screen with the game activity's OpenGL ES
 * context. _gpu_init on the game thread with the context current (w x h: the
 * activity's screen size); then each redraw between _begin (false: no window
 * yet, or it failed) and _end, after which that surface stays current. */
bool android_second_gpu_init(int w, int h);
bool android_second_begin(void);
void android_second_end(void);
/* the same, without showing what was drawn (a snapshot read back) */
void android_second_end_unshown(void);
/* Back to SDL's own window surface (before drawing the game activity's
 * screen, and before Android pauses the app). */
void android_second_restore(void);
void android_second_log_timing(int frames);
/* Swap interval of the second display's surface (applied at the next
 * _begin): 1 shows every frame posted, in order; 0 only the latest at each
 * refresh, dropping any that came too late. */
void android_second_set_interval(int interval);
/* The next frame presented on SDL's own window surface (the game activity's)
 * is shown no sooner than ns on CLOCK_MONOTONIC (eglPresentationTimeANDROID):
 * frames a steady two refreshes apart where the driver refuses a swap
 * interval of 2 (the Duo's, issue #21). False if it can't be. */
bool android_present_at(int64_t ns);
/* a time the display refreshes (shows a new frame), CLOCK_MONOTONIC ns,
 * recent; 0 if not known (before Android 13). Refreshes come a whole
 * period apart from it. */
int64_t android_refresh_time(void);

#endif
#endif
