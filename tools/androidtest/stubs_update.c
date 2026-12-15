/* desktop stand-ins for android.c's update parts: the "installer" copies the
 * APK to $STUB_INSTALLED and answers with $STUB_INSTALL (1 confirm shown,
 * -2 cancelled, -3 another key, -1 failure) after a moment */
#include "android.h"
#include <SDL.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
void android_http_cancel(bool on) { if (on) fprintf(stderr, "stub: http cancel\n"); }
static Uint32 handedAt;
bool android_install_apk(const char* path, char* err, size_t n) {
	char cmd[2400];
	snprintf(cmd, sizeof cmd, "cp '%s' '%s'", path, getenv("STUB_INSTALLED") ? getenv("STUB_INSTALLED") : "/dev/null");
	if (system(cmd) != 0) { snprintf(err, n, "stub copy failed"); return false; }
	fprintf(stderr, "stub: installer got %s\n", path);
	handedAt = SDL_GetTicks();
	return true;
}
int android_take_install_result(char* msg, size_t n) {
	if (!handedAt || SDL_GetTicks() - handedAt < 1500) return 0;
	handedAt = 0;
	snprintf(msg, n, "stub message");
	return getenv("STUB_INSTALL") ? atoi(getenv("STUB_INSTALL")) : 1;
}
float android_display_ppi(int view) { (void) view; return 0; }
/* what brings RetroDS back after an update (#89): $STUB_REOPEN (0 itself, 1 a
 * notification, the default, 2 one once notifications are allowed, 3
 * nothing); once asked, $STUB_REOPEN_ASKED (default 1: the player said yes) */
static bool reopenAsked;
int android_reopen_how(void) {
	const char* e = getenv(reopenAsked ? "STUB_REOPEN_ASKED" : "STUB_REOPEN");
	return e ? atoi(e) : 1;
}
void android_reopen_ask(void) {
	reopenAsked = true;
	fprintf(stderr, "stub: asked about notifications, answered %d\n", android_reopen_how());
}
bool android_install_apk_for(const char* path, const char* pkg, char* err, size_t n) {
	fprintf(stderr, "stub: installer for %s\n", pkg ? pkg : "RetroDS");
	return android_install_apk(path, err, n);
}

/* RetroDX's handoff (#128): RetrodxBridge stood in. STUB_RETRODX: "version
 * installedAt" for info ("0 0" by default: not installed); STUB_RETRODX_SETUP:
 * the setup's answer, fields joined by '|' (default: applied, 3x);
 * STUB_RETRODX_DRIVER: what the file picker answers (none: cancelled). */
static char rdxPending[2048];
static bool rdxHas;
bool android_retrodx(const char* req, char* out, size_t n) {
	out[0] = 0;
	if (!strncmp(req, "info\n", 5)) {
		snprintf(out, n, "%s", getenv("STUB_RETRODX") ? getenv("STUB_RETRODX") : "0 0");
	} else if (!strncmp(req, "dir", 3)) {
		snprintf(out, n, "%s/rdx-files", getenv("RETRODS_HOME") ? getenv("RETRODS_HOME") : "/tmp");
	} else if (!strncmp(req, "setup\n", 6)) {
		const char* e = getenv("STUB_RETRODX_SETUP");
		snprintf(rdxPending, sizeof rdxPending, "setup|%s", e ? e : "ok|applied|||3|1|/roms/xbox|Turnip Duo v5.1||0");
		for (char* c = rdxPending; *c; ++c) if (*c == '|') *c = '\n';
		rdxHas = true;
	} else if (!strncmp(req, "open\n", 5)) {
		if (strstr(req, "\nsettings")) snprintf(out, n, "app");
	} else if (!strncmp(req, "pickdriver", 10)) {
		snprintf(rdxPending, sizeof rdxPending, "picked\n%s", getenv("STUB_RETRODX_DRIVER") ? getenv("STUB_RETRODX_DRIVER") : "");
		rdxHas = true;
	}
	fprintf(stderr, "stub: retrodx %.*s\n", (int) strcspn(req, "\n"), req);
	return true;
}
bool android_take_retrodx_answer(char* out, size_t n) {
	if (!rdxHas) return false;
	rdxHas = false;
	snprintf(out, n, "%s", rdxPending);
	return true;
}
