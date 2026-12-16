/* Updates: asks GitHub for the latest stable release, and on a yes
 * downloads it and checks it. Linux: the zip, installed over the app's
 * folder, then a restart. Android: the APK, handed to Android's package
 * installer, which asks the player to confirm. */
#ifndef RETRODS_UPDATE_H
#define RETRODS_UPDATE_H

#include "config.h"

#include <stdbool.h>
#include <stddef.h>

typedef enum {
	UPD_IDLE,        /* nothing asked yet this run */
	UPD_CHECKING,
	UPD_LATEST,      /* this is the newest release */
	UPD_AVAILABLE,   /* a newer one: version, notes */
	UPD_DOWNLOADING, /* progress */
	UPD_INSTALLING,
	UPD_DONE,        /* installed: restart */
	UPD_ERROR        /* error */
} UpdateState;

typedef struct {
	UpdateState state;
	char version[32];  /* the newer release's, without the v */
	char notes[4096];  /* its "What's new", as plain text (the panel scrolls it) */
	char error[400];
	int percent;       /* download progress */
	long size;         /* the download's, in bytes */
	long lastCheck;    /* time of the last successful check (0: never) */
	bool autoOn;
	int reopen;        /* Android: what brings RetroDS back after the update (android_reopen_how, #89) */
} UpdateInfo;

/* (not in a side build, RETRODS_SIDE: it would replace itself with the release) */
#if !defined(RETRODS_SIDE)
#define RETRODS_UPDATES 1
/* exeDir: the app's folder; argv: for the restart */
void update_init(const Config* cfg, const char* exeDir, int argc, char** argv);
/* The game list opened: check in the background if automatic checks are on
 * and the last one was a day ago or more (once per run at most). */
void update_auto_check(void);
void update_check_now(void);
void update_install(void);  /* from UPD_AVAILABLE */
void update_cancel(void);   /* a download */
void update_skip(void);     /* don't offer this version again */
void update_set_auto(bool on);
void update_info(UpdateInfo* out);
/* An automatic check found a release the player hasn't answered yet: show
 * the notice. update_notice_seen() once it's shown. */
bool update_notice_pending(void);
void update_notice_seen(void);
/* After everything is shut down: start the new version. Under a launch.sh
 * that can start it itself (RETRODS_RELAUNCH_STATUS: its new launch.sh too),
 * returns that exit status for main() to end with; else execs the new
 * binary in place and returns 0 only if it couldn't. 0 when there's no
 * update to start. */
int update_restart_if_installed(void);
#else
static inline void update_init(const Config* cfg, const char* exeDir, int argc, char** argv) { (void) cfg, (void) exeDir, (void) argc, (void) argv; }
static inline void update_auto_check(void) {}
static inline bool update_notice_pending(void) { return false; }
static inline void update_notice_seen(void) {}
static inline int update_restart_if_installed(void) { return 0; }
#endif

#endif
