/* NFL 2K5 in RetroDX (#128, Beta): RetroDS finds the game in the Xbox games
 * folder, installs RetroDX (the owner's Xbox app, iosue-iulianus/retrodx)
 * from its own GitHub releases when the player wants it, sets it up once
 * (the folder, a graphics driver, the render scale) and starts the game in
 * it, through RetroDX's handoff (hakux-ds ds/docs/handoff.md, version 1):
 * intents, never RetroDX's files. RetroDS doesn't emulate the Xbox.
 *
 * Kept in this one file (the list and the setup's page call it) so #14's
 * game-module table can fold it into a row of its "played by another app"
 * kind after 2.0. */
#ifndef RETRODS_RETRODX_H
#define RETRODS_RETRODX_H

#include "config.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* ---- the game */

/* NFL 2K5's title ID, in its XBE's certificate (RetroDX's list shows it) */
#define RETRODX_NFL2K5_TITLE 0x53450030u
/* its game code in the list (art, logos), from the title ID */
#define RETRODX_NFL2K5_CODE "XBOX-53450030"

/* An Xbox disc image by its name: .xiso or .iso */
bool retrodx_image_name(const char* name);
/* The XBE title ID of the disc image at path (an .xiso, or a full disc's
 * image with its video partition first), and its title as the XBE gives it
 * (UTF-8; title may be NULL). False: not an Xbox disc, or unreadable. */
bool retrodx_disc_title(const char* path, uint32_t* titleId, char* title, size_t titleSize);
/* The games RetroDX plays in the Xbox games folder (cfg->xboxDir, and the
 * folders in it, two deep): add(path, the list's name, the game code). */
void retrodx_scan(const Config* cfg, void (*add)(void* ud, const char* path, const char* name, const char* code), void* ud);
/* A game code from retrodx_scan's */
bool retrodx_code(const char* code);

/* ---- the device's recommended settings (RetroDX's own table: hakux-ds
 * ds/devices/RecommendedSettings.kt and ds/drivers/RecommendedDriver.kt) */

typedef struct {
	const char* name;        /* as the player reads it */
	const char* device;      /* the device it's for */
	const char* releasePage; /* where it comes from: its release's page */
	const char* url;         /* the release's file, pinned (never "latest") */
	const char* fileName;
	long size;
	const char* sha256;      /* lowercase hex */
} RetrodxDriver;

typedef struct {
	const char* name;         /* as the player reads it */
	const char* model;        /* Build.MODEL, compared without case, spaces or punctuation */
	const char* manufacturer; /* Build.MANUFACTURER, when the model alone is too common; NULL: any */
	const char* soc;          /* Build.SOC_MODEL, found when the model says something else; NULL: none */
	const char* onlySocs[3];  /* the chips the row is for, when the model comes with others too; none: any */
	const RetrodxDriver* driver; /* NULL: a driver file or the system driver */
	int renderScale;          /* 1 to 4; 0: none recommended (1x) */
	bool xboxStyle;           /* its controller has an Xbox style RetroDS can tell (the banner) */
} RetrodxDevice;

/* The table's entry for a device, or NULL. By name first, then by chip. */
const RetrodxDevice* retrodx_device_for(const char* manufacturer, const char* model, const char* soc);
/* This device's (Android's properties; elsewhere RETRODS_DEVICE="maker|model|chip"), or NULL */
const RetrodxDevice* retrodx_this_device(void);
/* The table's entry for a device whose Run-ahead is on by default (#188, the owner, Dec 20, 2026),
 * or NULL: the Duo only by its chip (CQ7790S: the Retroid Pocket Duo Lite's model name starts with
 * the Duo's, and its chip is older), the AYN Thor by its model, its maker and the faster of its two
 * chips (#257: the Thor Lite's is older; one whose chip isn't known starts Off). */
const RetrodxDevice* retrodx_runs_ahead(const char* manufacturer, const char* model, const char* soc);
const RetrodxDevice* retrodx_this_device_runs_ahead(void);
/* This device's maker, model and chip as RetroDS reads them (Android's ro.product.manufacturer,
 * ro.product.model and ro.soc.model; elsewhere RETRODS_DEVICE); "" for one not given */
void retrodx_this_device_names(char maker[96], char model[96], char soc[64]);

/* ---- RetroDX's releases */

typedef struct {
	char tag[48];
	char url[512];
	char name[128];
	char digest[80]; /* "sha256:..." as GitHub gives it */
	long size;
} RetrodxRelease;

/* The release to install from GitHub's list of RetroDX's releases (newest
 * first, pre-releases included): the newest that isn't a draft, has a
 * retrodx-*.apk, and is the one this RetroDS was tested with (minTag) or
 * newer. False if there's none. */
bool retrodx_pick_release(const char* json, const char* minTag, RetrodxRelease* out);
/* a's tag against b's: dev-N before any version tag (vX.Y.Z); <0, 0, >0 */
int retrodx_tag_cmp(const char* a, const char* b);

/* ---- the controller style (the Duo's XBox / Retro; findings: #128) */

/* The device is in Xbox controller style: the Duo's gamepad then reports
 * itself as 2022:3002 ("Xbox Wireless Controller"). Elsewhere, and in a
 * scripted run, RETRODS_TEST_XBOX_STYLE=1/0. */
bool retrodx_xbox_style(void);

/* ---- NFL 2K5's status, and its start */

typedef enum {
	RETRODX_NOT_INSTALLED, /* (or too old for the handoff) */
	RETRODX_NEEDS_SETUP,   /* installed; the one-time setup still to run */
	RETRODX_READY,
} RetrodxStatus;
/* What the one-time setup will still ask (the tile and the page say so) */
RetrodxStatus retrodx_status(const Config* cfg);
const char* retrodx_status_text(RetrodxStatus st); /* (N_ words: tr() them) */

/* NFL 2K5 chosen on the list (A): the one-time setup on the list's screen
 * (ls) if there's anything to set or install, then the start animation and
 * the handoff. Every later start: straight to the animation. */
void retrodx_start(Config* cfg, const char* rom, int ls);
/* A start is under way: the list hands its frames and its input to it */
bool retrodx_active(void);
/* Once a frame while active: the answers (the installer's, RetroDX's),
 * the input (the setup's page), then the drawing over the list's frame. */
void retrodx_frame(Config* cfg);
void retrodx_draw(const Config* cfg);
/* Before the launch, the start animation, a game's as any other (#277: its
 * console, its disc, the band): the list plays it (wipe_hand_over), then
 * retrodx_animated (played: it was shown; false: none, Off or a scripted run).
 * retrodx_black: draw black from its end until the player is back, so the list
 * is never seen between the band and RetroDX, nor before the closing. */
bool retrodx_animation_due(void);
void retrodx_animated(Config* cfg, bool played);
bool retrodx_black(void);
/* RetroDS went to the background (RetroDX's window over it), and came back */
void retrodx_left(void);
void retrodx_returned(void);
/* NFL 2K5 was closed and the player is back: true once, the closing is to be
 * played. (RetroDX runs in RetroDS's task: RetroDS is only seen again once
 * RetroDX has closed. Not after a start that was given up in a moment.) */
bool retrodx_closed(void);

/* ---- Settings > Integrations > RetroDX (Beta) (the owner, Dec 14, 2026): its
 * rows, "@rdx_*": RetroDX (its status; A installs it, or opens it), Resolution
 * and Graphics driver (Left / Right step, sent to RetroDX by a setup once the
 * steps settle), Xbox games (the folder), RetroDX's settings (its own, where
 * it answers the action: hakux-ds #88; else RetroDX), Set up again. */
bool retrodx_row(const char* id);
const char* retrodx_row_label(const char* id);               /* (N_ words) */
const char* retrodx_row_value(const Config* cfg, const char* id); /* (translated) */
const char* retrodx_row_off(const Config* cfg, const char* id);   /* why it's greyed out (N_), or NULL */
void retrodx_row_use(Config* cfg, const char* id, int dir);
/* once a frame wherever the list runs: the rows' work (downloads, the installer, RetroDX's answer) */
void retrodx_poll(Config* cfg);
/* what the rows' last action did, once (for the page's note) */
bool retrodx_row_message(char* out, size_t n, bool* ok);

/* A newer RetroDX, looked for as RetroDS looks for its own (the game list
 * opening, at most every ten minutes, only with update checks on and RetroDX
 * installed): offered at NFL 2K5's start (Update, or Not now: that version not
 * offered there again) and on Integrations' RetroDX row. Its installed
 * release: its version code less 100 (hakux-ds #94). */
void retrodx_update_check(const Config* cfg);

/* The test hook: RETRODS_TEST_RETRODX="version installedAt" stands in for
 * RetroDX's package off Android ("0 0": not installed), and
 * RETRODS_TEST_RETRODX_SETUP for its answer to a setup (the fields
 * RetrodxBridge sends, joined by '|'); every request is logged. */

#endif
