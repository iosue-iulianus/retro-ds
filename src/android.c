/* Android glue: see android.h. The Java side is in android/app/src/main/java
 * (RetroDsActivity, SecondScreen). */
#ifdef __ANDROID__
#ifndef _GNU_SOURCE
#define _GNU_SOURCE /* sched_setaffinity, CPU_SET */
#endif

#include "android.h"
#include "i18n.h"
#include "clocks.h"
#include "emu.h"
#include "mic.h"
#include "netgate.h"
#include "paths.h"
#include "profiles.h"

#include <EGL/egl.h>
#include <EGL/eglext.h>
#include <android/choreographer.h>
#include <android/looper.h>
#include <android/log.h>
#include <dlfcn.h>
#include <errno.h>
#include <sys/resource.h>
#include <sys/system_properties.h>
#include <android/native_window.h>
#include <android/native_window_jni.h>
#include <jni.h>
#include <pthread.h>
#include <sched.h>
#include <stdio.h>
#include <stdlib.h>
#include <math.h>
#include <stdint.h>
#include <string.h>
#include <strings.h>
#include <unistd.h>

#define TAG "RETRODS"

/* ------------------------------------------------------------- log */

static FILE* logFile;

static void* log_thread(void* arg) {
	FILE* in = fdopen((int) (intptr_t) arg, "r");
	char line[1024];
	while (in && fgets(line, sizeof(line), in)) {
		size_t n = strlen(line);
		if (logFile) {
			fputs(line, logFile);
			fflush(logFile);
		}
		if (n && line[n - 1] == '\n') line[n - 1] = 0;
		__android_log_write(ANDROID_LOG_INFO, TAG, line);
	}
	return NULL;
}

void android_init_log(void) {
	static bool done;
	if (done) return;
	done = true;
	const char* home = android_home();
	if (home) {
		char path[1100];
		snprintf(path, sizeof(path), "%s/retrods.log", home);
		logFile = fopen(path, "w");
	}
	int fds[2];
	if (pipe(fds) != 0) return;
	setvbuf(stdout, NULL, _IOLBF, 0);
	setvbuf(stderr, NULL, _IOLBF, 0);
	dup2(fds[1], STDOUT_FILENO);
	dup2(fds[1], STDERR_FILENO);
	close(fds[1]);
	pthread_t t;
	if (pthread_create(&t, NULL, log_thread, (void*) (intptr_t) fds[0]) == 0) pthread_detach(t);
}

const char* android_home(void) {
	const char* h = getenv("RETRODS_HOME");
	return h && *h ? h : NULL;
}

bool android_data_record(char* out, size_t size) {
	const char* files = getenv("RETRODS_APP_FILES");
	if (!files || !*files) return false;
	snprintf(out, size, "%s/data-folder.cfg", files);
	return true;
}

void android_data_setup(void) {
	const char* home = android_home();
	char record[1100], want[1024] = "", out[1024];
	if (!home || !android_data_record(record, sizeof(record))) return;
	char def[1024];
	snprintf(def, sizeof(def), "%s", home);
	kv_get(record, "data_dir", want, sizeof(want));
	char was[1024];
	if (!kv_get(record, "data_dir_now", was, sizeof(was))) snprintf(was, sizeof(was), "%s", def);
	data_dir_setup(def, record, want, true, out, sizeof(out));
	setenv("RETRODS_HOME", out, 1);
	/* a ROM folder (either system's) or save folder chosen inside the old
	 * folder (Settings > Folders, library.cfg) moved with it */
	size_t wn = strlen(was);
	if (strcmp(was, out)) {
		char lib[1100], v[1024], fixed[2100];
		snprintf(lib, sizeof(lib), "%s/states/library.cfg", out);
		static const char* const keys[] = { "save_dir", "rom_dir", "rom_dir_psx", "rom_dir_dc" };
		for (size_t i = 0; i < sizeof(keys) / sizeof(keys[0]); ++i) {
			if (!kv_get(lib, keys[i], v, sizeof(v)) || strncmp(v, was, wn) || (v[wn] && v[wn] != '/')) continue;
			snprintf(fixed, sizeof(fixed), "%s%s", out, v + wn);
			kv_set(lib, keys[i], fixed, NULL);
		}
	}
}

/* ------------------------------------------------------------- defaults */

void android_config_defaults(Config* c) {
	/* shared storage ignores case: this is also a folder called SNES */
	snprintf(c->romDir, sizeof(c->romDir), "/storage/emulated/0/ROMs/snes");
	snprintf(c->psxDir, sizeof(c->psxDir), "/storage/emulated/0/ROMs/psx");
	/* RETRODS_HOME is "RetroDS" on the internal storage (or, without All files
	 * access, the app's folder), laid out like the ROCKNIX install folder:
	 * states/ (the default state_dir), logos/ and overlays/ (asset_dir),
	 * cheats/, screenshots/, retrods.log */
	const char* home = android_home();
	if (home) {
		/* (screenshots in Pictures, where the gallery looks: issue #28; before
		 * Dec 2026 in RetroDS/screenshots, which it never showed) */
		snprintf(c->screenshotDir, sizeof(c->screenshotDir), "/storage/emulated/0/Pictures/RetroDS");
		snprintf(c->cheatDir, sizeof(c->cheatDir), "%s/cheats", home);
		snprintf(c->patchDir, sizeof(c->patchDir), "%s/patches", home);
		static const struct {
			const char* dir;
			const char* text;
		} folders[] = {
			{ "cheats", "Put RetroArch cheat files (.cht) here, subfolders are fine.\n"
			            "A file goes with the game of the same name: Super Metroid (USA) (Game Genie).cht\n"
			            "with Super Metroid (USA).sfc. Switch cheats on in RetroDS's menu: Game > Cheats.\n" },
			{ "overlays", "Your own overlay PNGs go in this folder. Make each one the screen's size, transparent where\n"
			              "the picture shows.\n\n"
			              "top.png is drawn on the top screen and bottom.png on the bottom screen, for every game.\n"
			              "<CODE>-top.png and <CODE>-bottom.png are for one game.\n"
			              "To use them, in RetroDS's menu under Look, set Overlays to the screens you want and\n"
			              "Overlay Style to Custom (in /overlays). Swapping screens doesn't move them.\n"
			              "A screen with no file of its own gets RetroDS's generated bezel in its default colors.\n" },
			{ "logos", "Optional: your own logo images (<CODE>.png or .bmp) override the ones extracted from the games.\n" },
			{ "screenshots", NULL },
		};
		for (size_t i = 0; i < sizeof(folders) / sizeof(folders[0]); ++i) {
			char path[1100];
			snprintf(path, sizeof(path), "%s/%s", home, folders[i].dir);
			mkdirs(path);
			if (!folders[i].text) continue;
			snprintf(path, sizeof(path), "%s/%s/README.txt", home, folders[i].dir);
			/* written when it isn't there yet, or is an older RetroDS's (it's
			 * RetroDS's own note, not the player's) */
			char was[2048];
			size_t n = 0;
			FILE* f = fopen(path, "rb");
			if (f) {
				n = fread(was, 1, sizeof(was) - 1, f);
				fclose(f);
			}
			was[n] = 0;
			if (strcmp(was, folders[i].text) && (f = fopen(path, "wb"))) {
				fputs(folders[i].text, f);
				fclose(f);
			}
		}
		/* the save states' pictures aren't photos */
		char nomedia[1100];
		snprintf(nomedia, sizeof(nomedia), "%s/states", home);
		mkdirs(nomedia);
		snprintf(nomedia, sizeof(nomedia), "%s/states/.nomedia", home);
		FILE* f = fopen(nomedia, "a");
		if (f) fclose(f);
	}
	c->esConfigDir[0] = 0;
	c->sway = false;
	/* Android keeps HOME for itself */
	snprintf(c->menuCombo, sizeof(c->menuCombo), "select+start");
}

/* ------------------------------------------------------------- performance hint
 * Android lowers the CPU clock when the load looks moderate; at ~9 ms of
 * work per 16.7 ms frame that made busy scenes miss frames. A performance
 * hint session (Android 13+, looked up at run time) tells the scheduler
 * the frame deadline and each frame's actual work, so it raises the clock
 * before frames run late. */
typedef struct APerformanceHintManager APerformanceHintManager;
typedef struct APerformanceHintSession APerformanceHintSession;
static APerformanceHintSession* hintSession;
static int (*hintReport)(APerformanceHintSession*, int64_t);
static int (*hintUpdate)(APerformanceHintSession*, int64_t);
static int64_t hintBaseNs;   /* the usual target (android_perf_init's) */
static bool perfMax;         /* Settings > Speed and sound > Performance: Set to Max */

/* as high as the system lets an app go, short of audio's: other threads of
 * ours and ordinary system work wait for the game */
int android_raise_thread(void) {
	static const int nices[] = { -10, -8, -4 };
	for (int i = 0; i < 3; ++i) {
		if (setpriority(PRIO_PROCESS, (id_t) gettid(), nices[i]) == 0) return nices[i];
	}
	return 0;
}

void android_perf_init(int64_t targetNs) {
	static bool tried;
	if (tried) return;
	tried = true;
	void* lib = dlopen("libandroid.so", RTLD_NOW);
	APerformanceHintManager* (*getManager)(void) = lib ? dlsym(lib, "APerformanceHint_getManager") : NULL;
	APerformanceHintSession* (*create)(APerformanceHintManager*, const int32_t*, size_t, int64_t) =
		lib ? dlsym(lib, "APerformanceHint_createSession") : NULL;
	hintReport = lib ? dlsym(lib, "APerformanceHint_reportActualWorkDuration") : NULL;
	hintUpdate = lib ? dlsym(lib, "APerformanceHint_updateTargetWorkDuration") : NULL;
	hintBaseNs = targetNs;
	if (!getManager || !create || !hintReport) {
		fprintf(stderr, "performance hint: not available on this Android version\n");
		return;
	}
	/* the game thread ahead of the app's other threads (as for display
	 * threads); refused on some systems, which is fine */
	int32_t tid = gettid();
	int got = android_raise_thread();
	if (got) fprintf(stderr, "game thread priority raised (nice %d)\n", got);
	else fprintf(stderr, "game thread priority: %s\n", strerror(errno));
	APerformanceHintManager* m = getManager();
	hintSession = m ? create(m, &tid, 1, perfMax ? targetNs * 3 / 10 : targetNs) : NULL;
	fprintf(stderr, "performance hint: %s\n", hintSession ? "on (game thread)" : "refused by the system");
	if (hintSession && perfMax) fprintf(stderr, "performance: set to max (the hint's target is %lld us)\n", (long long) (targetNs * 3 / 10 / 1000));
}

/* Settings > Speed and sound > Performance (the same setting as on Linux,
 * where it holds the clock governors; clocks.h). An app can't set Android's
 * clocks, only ask: Max gives the hint session a target about a third of
 * the usual one, so the system, which clocks the CPU so a frame's work
 * takes about the target (docs/ANDROID.md), keeps it near full speed. */
bool clocks_available(void) {
	return true;
}

void clocks_set(bool max) {
	if (max == perfMax) return;
	perfMax = max;
	if (!hintSession || !hintUpdate || hintBaseNs <= 0) {
		fprintf(stderr, "performance: %s (applies when the hint session starts%s)\n", max ? "set to max" : "left to the system",
		        hintSession ? "; this Android can't change its target" : "");
		return;
	}
	int64_t t = max ? hintBaseNs * 3 / 10 : hintBaseNs;
	hintUpdate(hintSession, t);
	fprintf(stderr, "performance: %s (the hint's target is %lld us)\n", max ? "set to max" : "left to the system", (long long) (t / 1000));
}

/* ------------------------------------------------------------- cores */

static bool pinOn; /* pin_cores (off by default); set before the game thread pins */
static int gameCore = -1;
static cpu_set_t workerCores;
static int nWorkerCores;
static pthread_once_t coresOnce = PTHREAD_ONCE_INIT;

static long core_max_khz(int cpu) {
	char path[96];
	snprintf(path, sizeof(path), "/sys/devices/system/cpu/cpu%d/cpufreq/cpuinfo_max_freq", cpu);
	FILE* f = fopen(path, "r");
	long k = 0;
	if (f) {
		if (fscanf(f, "%ld", &k) != 1) k = 0;
		fclose(f);
	}
	return k;
}

static void pick_cores(void) {
	cpu_set_t allowed;
	CPU_ZERO(&allowed);
	if (sched_getaffinity(0, sizeof(allowed), &allowed) != 0) {
		fprintf(stderr, "cores: can't read which ones the app may use (%s)\n", strerror(errno));
		return;
	}
	char list[256] = "";
	size_t len = 0;
	long best = -1;
	int n = 0;
	for (int c = 0; c < CPU_SETSIZE && c < 64; ++c) {
		if (!CPU_ISSET(c, &allowed)) continue;
		++n;
		long k = core_max_khz(c);
		len += (size_t) snprintf(list + len, len < sizeof(list) ? sizeof(list) - len : 0, "%s%d (%ld MHz)", len ? ", " : "", c, k / 1000);
		if (len >= sizeof(list)) len = sizeof(list) - 1;
		if (k >= best) best = k, gameCore = c; /* ties: the higher number */
	}
	CPU_ZERO(&workerCores);
	nWorkerCores = 0;
	for (int c = 0; c < CPU_SETSIZE && c < 64; ++c) {
		if (CPU_ISSET(c, &allowed) && c != gameCore) {
			CPU_SET(c, &workerCores);
			++nWorkerCores;
		}
	}
	if (n < 2) gameCore = -1; /* nothing to separate */
	fprintf(stderr, "cores the app may use: %s\n", list);
}

void android_set_pinning(bool on) {
	pinOn = on;
	static int logged = -1;
	if (on != logged) fprintf(stderr, "cores: %s\n", on ? "pinning threads (pin_cores = 1)" : "not pinning threads");
	logged = on;
}

void android_pin_game_thread(void) {
	if (!pinOn) return;
	pthread_once(&coresOnce, pick_cores);
	if (gameCore < 0) return;
	cpu_set_t one;
	CPU_ZERO(&one);
	CPU_SET(gameCore, &one);
	if (sched_setaffinity(0, sizeof(one), &one) == 0) fprintf(stderr, "cores: game thread on cpu %d\n", gameCore);
	else fprintf(stderr, "cores: couldn't pin the game thread (%s)\n", strerror(errno));
}

void android_pin_worker_thread(const char* what) {
	if (!pinOn) return;
	pthread_once(&coresOnce, pick_cores);
	if (gameCore < 0 || !nWorkerCores) return;
	if (sched_setaffinity(0, sizeof(workerCores), &workerCores) == 0) fprintf(stderr, "cores: %s kept off cpu %d\n", what, gameCore);
	else fprintf(stderr, "cores: couldn't move the %s thread (%s)\n", what, strerror(errno));
}

void android_perf_report(int64_t workNs) {
	if (hintSession && workNs > 0) hintReport(hintSession, workNs);
}

/* ------------------------------------------------------------- HTTP (RetroAchievements, updates, SteamGridDB) */

static jclass httpClass;
static jmethodID httpRequest;
static jfieldID httpCancel;

/* The app's classes are only visible to FindClass from a thread Java
 * started, so Http is looked up here, while Java loads this library. */
JNIEXPORT jint JNICALL JNI_OnLoad(JavaVM* vm, void* reserved) {
	JNIEnv* env;
	if ((*vm)->GetEnv(vm, (void**) &env, JNI_VERSION_1_6) != JNI_OK) return JNI_VERSION_1_6;
	jclass c = (*env)->FindClass(env, "io/github/iosue_iulianus/retrods/Http");
	if (c) {
		httpClass = (*env)->NewGlobalRef(env, c);
		httpRequest = (*env)->GetStaticMethodID(env, c, "request",
		                                        "(Ljava/lang/String;Ljava/lang/String;[BLjava/lang/String;Ljava/lang/String;Ljava/lang/String;[I)[B");
		if (!(*env)->ExceptionCheck(env)) httpCancel = (*env)->GetStaticFieldID(env, c, "cancelDownloads", "Z");
		(*env)->DeleteLocalRef(env, c);
	}
	if ((*env)->ExceptionCheck(env)) (*env)->ExceptionClear(env); /* (whichever lookup failed is NULL) */
	if (!httpRequest) __android_log_write(ANDROID_LOG_ERROR, TAG, "Http.request not found: no RetroAchievements");
	return JNI_VERSION_1_6;
}

int android_http(const char* url, const char* contentType, const char* post, const char* userAgent, const char* headers,
                 const char* outPath, char** body, size_t* len) {
	if (body) *body = NULL;
	if (len) *len = 0;
	JNIEnv* env = (JNIEnv*) SDL_AndroidGetJNIEnv(); /* attaches this thread if needed */
	if (!env || !httpClass || !httpRequest || !net_begin()) return -1;
	if ((*env)->PushLocalFrame(env, 16) < 0) {
		(*env)->ExceptionClear(env);
		net_end();
		return -1;
	}
	jstring jurl = (*env)->NewStringUTF(env, url);
	jstring jtype = contentType ? (*env)->NewStringUTF(env, contentType) : NULL;
	jstring jua = userAgent ? (*env)->NewStringUTF(env, userAgent) : NULL;
	jstring jout = outPath ? (*env)->NewStringUTF(env, outPath) : NULL;
	jstring jhdr = headers ? (*env)->NewStringUTF(env, headers) : NULL;
	jbyteArray jpost = NULL;
	if (post) {
		jsize n = (jsize) strlen(post);
		jpost = (*env)->NewByteArray(env, n);
		if (jpost) (*env)->SetByteArrayRegion(env, jpost, 0, n, (const jbyte*) post);
	}
	jintArray jstatus = (*env)->NewIntArray(env, 1);
	int code = -1;
	if (jurl && jstatus) {
		jbyteArray res = (jbyteArray) (*env)->CallStaticObjectMethod(env, httpClass, httpRequest, jurl, jtype, jpost, jua, jhdr, jout, jstatus);
		if ((*env)->ExceptionCheck(env)) {
			(*env)->ExceptionClear(env);
		} else {
			jint st = -1;
			(*env)->GetIntArrayRegion(env, jstatus, 0, 1, &st);
			code = st;
			if (res && body) {
				jsize n = (*env)->GetArrayLength(env, res);
				*body = malloc((size_t) n + 1);
				if (*body) {
					(*env)->GetByteArrayRegion(env, res, 0, n, (jbyte*) *body);
					(*body)[n] = 0;
					if (len) *len = (size_t) n;
				}
			}
		}
	}
	(*env)->PopLocalFrame(env, NULL);
	net_end();
	return code;
}

void android_http_cancel(bool on) {
	JNIEnv* env = (JNIEnv*) SDL_AndroidGetJNIEnv();
	if (!env || !httpClass || !httpCancel) return;
	(*env)->SetStaticBooleanField(env, httpClass, httpCancel, on ? JNI_TRUE : JNI_FALSE);
}

/* ------------------------------------------------------------- the gallery */

void android_media_scan(const char* path, const char* mime) {
	JNIEnv* env = (JNIEnv*) SDL_AndroidGetJNIEnv(); /* (attaches a worker thread) */
	jobject activity = (jobject) SDL_AndroidGetActivity();
	if (!env || !activity) return;
	jclass cls = (*env)->GetObjectClass(env, activity);
	jmethodID m = (*env)->GetMethodID(env, cls, "scanMedia", "(Ljava/lang/String;Ljava/lang/String;)V");
	jstring jp = (*env)->NewStringUTF(env, path), jm = (*env)->NewStringUTF(env, mime);
	if (m && jp && jm) (*env)->CallVoidMethod(env, activity, m, jp, jm);
	if ((*env)->ExceptionCheck(env)) {
		(*env)->ExceptionClear(env);
		fprintf(stderr, "media scan: failed for %s\n", path);
	}
	if (jp) (*env)->DeleteLocalRef(env, jp);
	if (jm) (*env)->DeleteLocalRef(env, jm);
	(*env)->DeleteLocalRef(env, cls);
	(*env)->DeleteLocalRef(env, activity);
}

/* ------------------------------------------------------------ menu haptics */

bool android_has_vibrator(void) {
	static int has = -1; /* (asked once: a device doesn't grow one) */
	if (has >= 0) return has;
	JNIEnv* env = (JNIEnv*) SDL_AndroidGetJNIEnv();
	jobject activity = (jobject) SDL_AndroidGetActivity();
	if (!env || !activity) return false;
	jclass cls = (*env)->GetObjectClass(env, activity);
	jmethodID m = (*env)->GetMethodID(env, cls, "hasVibrator", "()Z");
	bool r = m && (*env)->CallBooleanMethod(env, activity, m) == JNI_TRUE;
	if ((*env)->ExceptionCheck(env)) {
		(*env)->ExceptionClear(env);
		r = false;
	}
	(*env)->DeleteLocalRef(env, cls);
	(*env)->DeleteLocalRef(env, activity);
	fprintf(stderr, "haptics: %s\n", r ? "the device vibrates" : "no vibrator");
	return (has = r);
}

void android_menu_ticks(int n, int delayMs, int gapMs) {
	JNIEnv* env = (JNIEnv*) SDL_AndroidGetJNIEnv();
	jobject activity = (jobject) SDL_AndroidGetActivity();
	if (!env || !activity) return;
	jclass cls = (*env)->GetObjectClass(env, activity);
	jmethodID m = (*env)->GetMethodID(env, cls, "menuTicks", "(III)V");
	if (m) (*env)->CallVoidMethod(env, activity, m, (jint) n, (jint) delayMs, (jint) gapMs);
	if ((*env)->ExceptionCheck(env)) (*env)->ExceptionClear(env);
	(*env)->DeleteLocalRef(env, cls);
	(*env)->DeleteLocalRef(env, activity);
}

void android_game_edges(bool main, bool second) {
	JNIEnv* env = (JNIEnv*) SDL_AndroidGetJNIEnv();
	jobject activity = (jobject) SDL_AndroidGetActivity();
	if (!env || !activity) return;
	jclass cls = (*env)->GetObjectClass(env, activity);
	jmethodID m = (*env)->GetMethodID(env, cls, "gameEdges", "(ZZ)V");
	if (m) (*env)->CallVoidMethod(env, activity, m, (jboolean) main, (jboolean) second);
	if ((*env)->ExceptionCheck(env)) (*env)->ExceptionClear(env);
	(*env)->DeleteLocalRef(env, cls);
	(*env)->DeleteLocalRef(env, activity);
}

void android_share(const char* path, const char* mime) {
	JNIEnv* env = (JNIEnv*) SDL_AndroidGetJNIEnv();
	jobject activity = (jobject) SDL_AndroidGetActivity();
	if (!env || !activity) return;
	jclass cls = (*env)->GetObjectClass(env, activity);
	jmethodID m = (*env)->GetMethodID(env, cls, "shareMedia", "(Ljava/lang/String;Ljava/lang/String;)V");
	jstring jp = (*env)->NewStringUTF(env, path), jm = (*env)->NewStringUTF(env, mime);
	if (m && jp && jm) (*env)->CallVoidMethod(env, activity, m, jp, jm);
	if ((*env)->ExceptionCheck(env)) {
		(*env)->ExceptionClear(env);
		fprintf(stderr, "share: failed for %s\n", path);
	}
	if (jp) (*env)->DeleteLocalRef(env, jp);
	if (jm) (*env)->DeleteLocalRef(env, jm);
	(*env)->DeleteLocalRef(env, cls);
	(*env)->DeleteLocalRef(env, activity);
}

void android_clip_play(const char* path, bool second, int x, int y, int w, int h, const float crop[4]) {
	JNIEnv* env = (JNIEnv*) SDL_AndroidGetJNIEnv();
	jobject activity = (jobject) SDL_AndroidGetActivity();
	if (!env || !activity) return;
	jclass cls = (*env)->GetObjectClass(env, activity);
	jmethodID m = (*env)->GetMethodID(env, cls, "clipPlay", "(Ljava/lang/String;ZIIIIFFFF)V");
	jstring jp = (*env)->NewStringUTF(env, path);
	if (m && jp) (*env)->CallVoidMethod(env, activity, m, jp, (jboolean) second, x, y, w, h, crop[0], crop[1], crop[2], crop[3]);
	if ((*env)->ExceptionCheck(env)) {
		(*env)->ExceptionClear(env);
		fprintf(stderr, "clip: can't play %s\n", path);
	}
	if (jp) (*env)->DeleteLocalRef(env, jp);
	(*env)->DeleteLocalRef(env, cls);
	(*env)->DeleteLocalRef(env, activity);
}

void android_clip_stop(void) {
	JNIEnv* env = (JNIEnv*) SDL_AndroidGetJNIEnv();
	jobject activity = (jobject) SDL_AndroidGetActivity();
	if (!env || !activity) return;
	jclass cls = (*env)->GetObjectClass(env, activity);
	jmethodID m = (*env)->GetMethodID(env, cls, "clipStop", "()V");
	if (m) (*env)->CallVoidMethod(env, activity, m);
	if ((*env)->ExceptionCheck(env)) (*env)->ExceptionClear(env);
	(*env)->DeleteLocalRef(env, cls);
	(*env)->DeleteLocalRef(env, activity);
}

bool android_media_dir(bool video, char* out, size_t size) {
	/* screenshots and clips together in Pictures/RetroDS (the owner, Dec 3, 2026) */
	(void) video;
	snprintf(out, size, "/storage/emulated/0/Pictures/RetroDS");
	mkdirs(out);
	return access(out, W_OK) == 0;
}

/* ------------------------------------------------------------- updates: the package installer */

static pthread_mutex_t installLock = PTHREAD_MUTEX_INITIALIZER;
static int installState; /* see android_take_install_result */
static char installMsg[200];

bool android_install_apk(const char* path, char* err, size_t errSize) {
	return android_install_apk_for(path, NULL, err, errSize);
}

bool android_install_apk_for(const char* path, const char* pkg, char* err, size_t errSize) {
	if (err && errSize) err[0] = 0;
	JNIEnv* env = (JNIEnv*) SDL_AndroidGetJNIEnv(); /* (a worker thread: attached here) */
	jobject activity = (jobject) SDL_AndroidGetActivity();
	if (!env || !activity) {
		if (err) snprintf(err, errSize, "the app isn't running");
		return false;
	}
	pthread_mutex_lock(&installLock);
	installState = 0;
	pthread_mutex_unlock(&installLock);
	jclass cls = (*env)->GetObjectClass(env, activity);
	jmethodID m = pkg ? (*env)->GetMethodID(env, cls, "installApkFor", "(Ljava/lang/String;Ljava/lang/String;)Ljava/lang/String;")
	                  : (*env)->GetMethodID(env, cls, "installApk", "(Ljava/lang/String;)Ljava/lang/String;");
	bool ok = false;
	if (m) {
		jstring jp = (*env)->NewStringUTF(env, path);
		jstring jk = pkg ? (*env)->NewStringUTF(env, pkg) : NULL;
		jstring res = (jstring) (pkg ? (*env)->CallObjectMethod(env, activity, m, jp, jk) : (*env)->CallObjectMethod(env, activity, m, jp));
		if (jk) (*env)->DeleteLocalRef(env, jk);
		if (!(*env)->ExceptionCheck(env)) {
			const char* r = res ? (*env)->GetStringUTFChars(env, res, NULL) : NULL;
			ok = r && !r[0];
			if (!ok && err) snprintf(err, errSize, "%s", r ? r : "no answer from Android's installer");
			if (r) (*env)->ReleaseStringUTFChars(env, res, r);
		}
		if (res) (*env)->DeleteLocalRef(env, res);
		(*env)->DeleteLocalRef(env, jp);
	}
	if ((*env)->ExceptionCheck(env)) {
		(*env)->ExceptionClear(env);
		ok = false;
		if (err) snprintf(err, errSize, tr("Android's installer couldn't be reached"));
	}
	(*env)->DeleteLocalRef(env, cls);
	(*env)->DeleteLocalRef(env, activity);
	return ok;
}

int android_take_install_result(char* msg, size_t size) {
	pthread_mutex_lock(&installLock);
	int st = installState;
	if (st && msg && size) snprintf(msg, size, "%s", installMsg);
	installState = 0;
	pthread_mutex_unlock(&installLock);
	return st;
}

JNIEXPORT void JNICALL Java_io_github_iosue_1iulianus_retrods_RetroDsActivity_nativeInstallResult(JNIEnv* env, jclass cls, jint state,
                                                                                     jstring msg) {
	const char* m = msg ? (*env)->GetStringUTFChars(env, msg, NULL) : NULL;
	pthread_mutex_lock(&installLock);
	installState = state;
	snprintf(installMsg, sizeof(installMsg), "%s", m ? m : "");
	pthread_mutex_unlock(&installLock);
	fprintf(stderr, "update: installer says %d%s%s\n", (int) state, m && *m ? ": " : "", m ? m : "");
	if (m) (*env)->ReleaseStringUTFChars(env, msg, m);
}

/* ------------------------------------------------------------- updates: RetroDS back afterwards (#89) */

/* (RetroDsActivity's reopenHow: UpdatedReceiver.java) */
int android_reopen_how(void) {
	JNIEnv* env = (JNIEnv*) SDL_AndroidGetJNIEnv(); /* (a worker thread: attached here) */
	jobject activity = (jobject) SDL_AndroidGetActivity();
	if (!env || !activity) return 3;
	jclass cls = (*env)->GetObjectClass(env, activity);
	jmethodID m = (*env)->GetMethodID(env, cls, "reopenHow", "()I");
	int how = m ? (int) (*env)->CallIntMethod(env, activity, m) : 3;
	if ((*env)->ExceptionCheck(env)) {
		(*env)->ExceptionClear(env);
		how = 3;
	}
	(*env)->DeleteLocalRef(env, cls);
	(*env)->DeleteLocalRef(env, activity);
	return how;
}

void android_reopen_ask(void) {
	/* (SDL's: Android's own dialog, and this thread waits for its answer) */
	bool yes = SDL_AndroidRequestPermission("android.permission.POST_NOTIFICATIONS") == SDL_TRUE;
	fprintf(stderr, "update: asked about notifications (for \"RetroDS was updated. Tap to open.\"): %s\n", yes ? "allowed" : "not allowed");
}

/* ------------------------------------------------------------- what the microphone's file asks (mic.c, #268) */

bool android_allowed(const char* permission) {
	JNIEnv* env = (JNIEnv*) SDL_AndroidGetJNIEnv();
	jobject activity = (jobject) SDL_AndroidGetActivity();
	if (!env || !activity) return false;
	jclass cls = (*env)->GetObjectClass(env, activity);
	jmethodID m = (*env)->GetMethodID(env, cls, "checkSelfPermission", "(Ljava/lang/String;)I");
	jstring js = (*env)->NewStringUTF(env, permission);
	bool yes = m && js && (*env)->CallIntMethod(env, activity, m, js) == 0; /* (PERMISSION_GRANTED) */
	if ((*env)->ExceptionCheck(env)) (*env)->ExceptionClear(env), yes = false;
	if (js) (*env)->DeleteLocalRef(env, js);
	(*env)->DeleteLocalRef(env, cls), (*env)->DeleteLocalRef(env, activity);
	return yes;
}

bool android_audio_property(const char* name, char* out, size_t size) {
	out[0] = 0;
	JNIEnv* env = (JNIEnv*) SDL_AndroidGetJNIEnv(); /* (a worker thread: attached here) */
	jobject activity = (jobject) SDL_AndroidGetActivity();
	if (!env || !activity || (*env)->PushLocalFrame(env, 8) < 0) return false;
	jmethodID service = (*env)->GetMethodID(env, (*env)->GetObjectClass(env, activity), "getSystemService", "(Ljava/lang/String;)Ljava/lang/Object;");
	jobject audio = service ? (*env)->CallObjectMethod(env, activity, service, (*env)->NewStringUTF(env, "audio")) : NULL;
	jmethodID get = audio && !(*env)->ExceptionCheck(env) ? (*env)->GetMethodID(env, (*env)->GetObjectClass(env, audio), "getProperty", "(Ljava/lang/String;)Ljava/lang/String;") : NULL;
	jstring v = get ? (jstring) (*env)->CallObjectMethod(env, audio, get, (*env)->NewStringUTF(env, name)) : NULL;
	if ((*env)->ExceptionCheck(env)) (*env)->ExceptionClear(env), v = NULL;
	const char* s = v ? (*env)->GetStringUTFChars(env, v, NULL) : NULL;
	if (s) snprintf(out, size, "%s", s), (*env)->ReleaseStringUTFChars(env, v, s);
	(*env)->PopLocalFrame(env, NULL);
	(*env)->DeleteLocalRef(env, activity);
	return out[0] != 0;
}

/* (RetroDsActivity's onPause and onResume, on Android's thread: no waiting for the game's) */
JNIEXPORT void JNICALL Java_io_github_iosue_1iulianus_retrods_RetroDsActivity_nativeInFront(JNIEnv* env, jclass cls, jboolean front) {
	(void) env, (void) cls;
	mic_front(front);
}

/* ------------------------------------------------------------- RetroDX's handoff (#128) */

static pthread_mutex_t rdxLock = PTHREAD_MUTEX_INITIALIZER;
static char rdxAnswer[2048];
static bool rdxAnswered;

bool android_retrodx(const char* request, char* out, size_t size) {
	if (out && size) out[0] = 0;
	JNIEnv* env = (JNIEnv*) SDL_AndroidGetJNIEnv();
	jobject activity = (jobject) SDL_AndroidGetActivity();
	if (!env || !activity) {
		if (out) snprintf(out, size, "the app isn't running");
		return false;
	}
	jclass cls = (*env)->GetObjectClass(env, activity);
	jmethodID m = (*env)->GetMethodID(env, cls, "retrodx", "(Ljava/lang/String;)Ljava/lang/String;");
	bool ok = false;
	if (m) {
		jstring jr = (*env)->NewStringUTF(env, request);
		jstring res = (jstring) (*env)->CallObjectMethod(env, activity, m, jr);
		if (!(*env)->ExceptionCheck(env) && res) {
			const char* r = (*env)->GetStringUTFChars(env, res, NULL);
			if (out) snprintf(out, size, "%s", r ? r : "");
			ok = true;
			if (r) (*env)->ReleaseStringUTFChars(env, res, r);
		}
		if (res) (*env)->DeleteLocalRef(env, res);
		(*env)->DeleteLocalRef(env, jr);
	}
	if ((*env)->ExceptionCheck(env)) {
		(*env)->ExceptionClear(env);
		ok = false;
		if (out) snprintf(out, size, "Java threw");
	}
	(*env)->DeleteLocalRef(env, cls);
	(*env)->DeleteLocalRef(env, activity);
	return ok;
}

bool android_take_retrodx_answer(char* out, size_t size) {
	pthread_mutex_lock(&rdxLock);
	bool got = rdxAnswered;
	if (got) snprintf(out, size, "%s", rdxAnswer);
	rdxAnswered = false;
	pthread_mutex_unlock(&rdxLock);
	return got;
}

JNIEXPORT void JNICALL Java_io_github_iosue_1iulianus_retrods_RetrodxBridge_nativeAnswer(JNIEnv* env, jclass cls, jstring answer) {
	const char* a = answer ? (*env)->GetStringUTFChars(env, answer, NULL) : NULL;
	pthread_mutex_lock(&rdxLock);
	snprintf(rdxAnswer, sizeof(rdxAnswer), "%s", a ? a : "");
	rdxAnswered = true;
	pthread_mutex_unlock(&rdxLock);
	if (a) (*env)->ReleaseStringUTFChars(env, answer, a);
}

/* ------------------------------------------------------------- RetroAchievements sign-in dialog */

static pthread_mutex_t raLock = PTHREAD_MUTEX_INITIALIZER;
static char raUser[128], raPass[256];
static int raState; /* 0 nothing, 1 entered, -1 cancelled */

/* Calls a method of the activity, (String) -> void, from the game thread. */
static bool call_activity(const char* name, const char* arg) {
	JNIEnv* env = (JNIEnv*) SDL_AndroidGetJNIEnv();
	jobject activity = (jobject) SDL_AndroidGetActivity();
	if (!env || !activity) return false;
	jclass cls = (*env)->GetObjectClass(env, activity);
	jmethodID m = (*env)->GetMethodID(env, cls, name, "(Ljava/lang/String;)V");
	bool ok = m != NULL;
	if (ok) {
		jstring s = (*env)->NewStringUTF(env, arg ? arg : "");
		(*env)->CallVoidMethod(env, activity, m, s);
		(*env)->DeleteLocalRef(env, s);
	}
	if ((*env)->ExceptionCheck(env)) {
		(*env)->ExceptionClear(env);
		ok = false;
	}
	(*env)->DeleteLocalRef(env, cls);
	(*env)->DeleteLocalRef(env, activity);
	return ok;
}

/* ---- Settings > Rotation (issue #60): rotation.cfg in the app's own
 * storage, "auto" | "portrait" | "landscape" on one line; RetroDsActivity
 * reads it before the window exists and applyRotation changes it live. */
static bool rotation_file(char* out, size_t size) {
	const char* files = getenv("RETRODS_APP_FILES");
	if (!files || !*files) return false;
	snprintf(out, size, "%s/rotation.cfg", files);
	return true;
}

bool android_one_display(void) {
	int w, h;
	return !android_second_size(&w, &h);
}

int android_rotation_get(void) {
	char path[1100], line[32] = "";
	if (!rotation_file(path, sizeof(path))) return 0;
	FILE* f = fopen(path, "r");
	if (!f) return 0;
	if (!fgets(line, sizeof(line), f)) line[0] = 0;
	fclose(f);
	return !strncmp(line, "portrait", 8) ? 1 : !strncmp(line, "landscape", 9) ? 2 : 0;
}

void android_rotation_set(int mode) {
	static const char* const names[] = { "auto", "portrait", "landscape" };
	char path[1100];
	if (mode < 0 || mode > 2 || !rotation_file(path, sizeof(path))) return;
	FILE* f = fopen(path, "w");
	if (f) {
		fprintf(f, "%s\n", names[mode]);
		fclose(f);
	}
	call_activity("applyRotation", names[mode]);
}

/* the dialogs' own words in the player's language (RetroDsActivity.dialogWords:
 * one per line, in this order) */
static void dialog_words(void) {
	char w[1200];
	snprintf(w, sizeof(w), "%s\n%s\n%s\n%s\n%s\n%s", tr("OK"), tr("Cancel"), tr("Sign in"), tr("Username"), tr("Password"),
	         tr("Sign in with your retroachievements.org account. RetroDS keeps an encrypted sign-in token on this device."));
	call_activity("dialogWords", w);
}

bool android_ra_dialog(const char* user) {
	dialog_words();
	pthread_mutex_lock(&raLock);
	raState = 0;
	pthread_mutex_unlock(&raLock);
	return call_activity("raSignInDialog", user);
}

int android_take_ra_credentials(char* user, size_t userSize, char* pass, size_t passSize) {
	pthread_mutex_lock(&raLock);
	int st = raState;
	if (st == 1) {
		snprintf(user, userSize, "%s", raUser);
		snprintf(pass, passSize, "%s", raPass);
	}
	memset(raPass, 0, sizeof(raPass));
	raState = 0;
	pthread_mutex_unlock(&raLock);
	return st;
}

JNIEXPORT void JNICALL Java_io_github_iosue_1iulianus_retrods_RetroDsActivity_nativeRaCredentials(JNIEnv* env, jclass cls, jstring user,
                                                                                     jstring pass) {
	const char* u = user ? (*env)->GetStringUTFChars(env, user, NULL) : NULL;
	const char* p = pass ? (*env)->GetStringUTFChars(env, pass, NULL) : NULL;
	pthread_mutex_lock(&raLock);
	if (u && p) {
		snprintf(raUser, sizeof(raUser), "%s", u);
		snprintf(raPass, sizeof(raPass), "%s", p);
		raState = 1;
	} else {
		raState = -1;
	}
	pthread_mutex_unlock(&raLock);
	if (u) (*env)->ReleaseStringUTFChars(env, user, u);
	if (p) (*env)->ReleaseStringUTFChars(env, pass, p);
}

/* ---- secrets (secret.h): RetroDsActivity.secretLoad / secretSave. Called on
 * the main thread or a worker; never logged. */
bool android_secret_load(const char* id, char* out, size_t n) {
	out[0] = 0;
	JNIEnv* env = (JNIEnv*) SDL_AndroidGetJNIEnv();
	jobject activity = (jobject) SDL_AndroidGetActivity();
	if (!env || !activity) return false;
	jclass cls = (*env)->GetObjectClass(env, activity);
	jmethodID m = (*env)->GetMethodID(env, cls, "secretLoad", "(Ljava/lang/String;)Ljava/lang/String;");
	bool ok = false;
	if (m) {
		jstring jid = (*env)->NewStringUTF(env, id);
		jstring r = (jstring) (*env)->CallObjectMethod(env, activity, m, jid);
		if (!(*env)->ExceptionCheck(env) && r) {
			const char* t = (*env)->GetStringUTFChars(env, r, NULL);
			if (t) {
				snprintf(out, n, "%s", t);
				ok = out[0] != 0;
				(*env)->ReleaseStringUTFChars(env, r, t);
			}
		}
		if (r) (*env)->DeleteLocalRef(env, r);
		(*env)->DeleteLocalRef(env, jid);
	}
	if ((*env)->ExceptionCheck(env)) (*env)->ExceptionClear(env), ok = false;
	(*env)->DeleteLocalRef(env, cls);
	(*env)->DeleteLocalRef(env, activity);
	return ok;
}

bool android_secret_save(const char* id, const char* text) {
	JNIEnv* env = (JNIEnv*) SDL_AndroidGetJNIEnv();
	jobject activity = (jobject) SDL_AndroidGetActivity();
	if (!env || !activity) return false;
	jclass cls = (*env)->GetObjectClass(env, activity);
	jmethodID m = (*env)->GetMethodID(env, cls, "secretSave", "(Ljava/lang/String;Ljava/lang/String;)Z");
	bool ok = false;
	if (m) {
		jstring jid = (*env)->NewStringUTF(env, id), jt = (*env)->NewStringUTF(env, text ? text : "");
		ok = (*env)->CallBooleanMethod(env, activity, m, jid, jt) == JNI_TRUE;
		(*env)->DeleteLocalRef(env, jid), (*env)->DeleteLocalRef(env, jt);
	}
	if ((*env)->ExceptionCheck(env)) (*env)->ExceptionClear(env), ok = false;
	(*env)->DeleteLocalRef(env, cls);
	(*env)->DeleteLocalRef(env, activity);
	return ok;
}

/* ---- a line of text (SteamGridDB's API key and search): RetroDsActivity.textDialog */

static pthread_mutex_t textLock = PTHREAD_MUTEX_INITIALIZER;
static char textGot[256];
static int textState, textId; /* 1 entered, -1 cancelled; the dialog's id */

static bool text_dialog(int id, const char* title, const char* message, const char* hint, const char* text, bool secret, bool prose);
bool android_text_dialog(int id, const char* title, const char* message, const char* hint, const char* text, bool secret) {
	return text_dialog(id, title, message, hint, text, secret, false);
}
bool android_note_dialog(int id, const char* title, const char* message, const char* hint) {
	return text_dialog(id, title, message, hint, "", false, true);
}
static bool text_dialog(int id, const char* title, const char* message, const char* hint, const char* text, bool secret, bool prose) {
	dialog_words();
	JNIEnv* env = (JNIEnv*) SDL_AndroidGetJNIEnv();
	jobject activity = (jobject) SDL_AndroidGetActivity();
	if (!env || !activity) return false;
	jclass cls = (*env)->GetObjectClass(env, activity);
	jmethodID m = (*env)->GetMethodID(env, cls, "textDialog", "(ILjava/lang/String;Ljava/lang/String;Ljava/lang/String;Ljava/lang/String;ZZ)V");
	bool ok = m != NULL;
	if (ok) {
		pthread_mutex_lock(&textLock);
		textState = 0, textId = id;
		pthread_mutex_unlock(&textLock);
		jstring a = (*env)->NewStringUTF(env, title ? title : ""), b = (*env)->NewStringUTF(env, message ? message : "");
		jstring c = (*env)->NewStringUTF(env, hint ? hint : ""), d = (*env)->NewStringUTF(env, text ? text : "");
		(*env)->CallVoidMethod(env, activity, m, (jint) id, a, b, c, d, secret ? JNI_TRUE : JNI_FALSE, prose ? JNI_TRUE : JNI_FALSE);
		(*env)->DeleteLocalRef(env, a), (*env)->DeleteLocalRef(env, b);
		(*env)->DeleteLocalRef(env, c), (*env)->DeleteLocalRef(env, d);
	}
	if ((*env)->ExceptionCheck(env)) {
		(*env)->ExceptionClear(env);
		ok = false;
	}
	(*env)->DeleteLocalRef(env, cls);
	(*env)->DeleteLocalRef(env, activity);
	return ok;
}

int android_take_text(int id, char* out, size_t size) {
	pthread_mutex_lock(&textLock);
	int st = textId == id ? textState : 0;
	if (st == 1) snprintf(out, size, "%s", textGot);
	if (st) {
		textState = 0;
		memset(textGot, 0, sizeof(textGot));
	}
	pthread_mutex_unlock(&textLock);
	return st;
}

JNIEXPORT void JNICALL Java_io_github_iosue_1iulianus_retrods_RetroDsActivity_nativeText(JNIEnv* env, jclass cls, jint id, jstring text) {
	const char* t = text ? (*env)->GetStringUTFChars(env, text, NULL) : NULL;
	pthread_mutex_lock(&textLock);
	if (id == textId) {
		if (t) snprintf(textGot, sizeof(textGot), "%s", t);
		textState = t ? 1 : -1;
	}
	pthread_mutex_unlock(&textLock);
	if (t) (*env)->ReleaseStringUTFChars(env, text, t);
}

/* ------------------------------------------------------------- ROM folder picker */

static pthread_mutex_t pickLock = PTHREAD_MUTEX_INITIALIZER;
static char picked[1024];
static int pickState; /* 0 nothing, 1 a folder picked, -1 cancelled */

bool android_open_url(const char* url) {
	JNIEnv* env = (JNIEnv*) SDL_AndroidGetJNIEnv();
	jobject activity = (jobject) SDL_AndroidGetActivity();
	if (!env || !activity) return false;
	jclass cls = (*env)->GetObjectClass(env, activity);
	jmethodID m = (*env)->GetMethodID(env, cls, "openUrl", "(Ljava/lang/String;)V");
	bool ok = m != NULL;
	if (ok) {
		jstring s = (*env)->NewStringUTF(env, url);
		(*env)->CallVoidMethod(env, activity, m, s);
		(*env)->DeleteLocalRef(env, s);
	}
	if ((*env)->ExceptionCheck(env)) {
		(*env)->ExceptionClear(env);
		ok = false;
	}
	(*env)->DeleteLocalRef(env, cls);
	(*env)->DeleteLocalRef(env, activity);
	return ok;
}

/* a no-argument boolean method of the activity's (false if it isn't there) */
static bool activity_bool(const char* name) {
	JNIEnv* env = (JNIEnv*) SDL_AndroidGetJNIEnv();
	jobject activity = (jobject) SDL_AndroidGetActivity();
	if (!env || !activity) return false;
	jclass cls = (*env)->GetObjectClass(env, activity);
	jmethodID m = (*env)->GetMethodID(env, cls, name, "()Z");
	bool ok = m && (*env)->CallBooleanMethod(env, activity, m);
	if ((*env)->ExceptionCheck(env)) {
		(*env)->ExceptionClear(env);
		ok = false;
	}
	(*env)->DeleteLocalRef(env, cls);
	(*env)->DeleteLocalRef(env, activity);
	return ok;
}
bool android_files_allowed(void) {
	return activity_bool("filesAllowed");
}
bool android_files_ask(void) {
	return activity_bool("askForFiles");
}
void android_files_not_now(void) {
	activity_bool("filesNotNow");
}
void android_restart(void) {
	activity_bool("restartApp");
}

bool android_pick_folder(void) {
	JNIEnv* env = (JNIEnv*) SDL_AndroidGetJNIEnv();
	jobject activity = (jobject) SDL_AndroidGetActivity();
	if (!env || !activity) return false;
	/* by the activity's class: FindClass on this thread wouldn't see the app's classes */
	jclass cls = (*env)->GetObjectClass(env, activity);
	jmethodID m = (*env)->GetMethodID(env, cls, "pickRomFolder", "()V");
	bool ok = m != NULL;
	if (ok) {
		pthread_mutex_lock(&pickLock);
		pickState = 0;
		pthread_mutex_unlock(&pickLock);
		(*env)->CallVoidMethod(env, activity, m);
	}
	if ((*env)->ExceptionCheck(env)) {
		(*env)->ExceptionClear(env);
		ok = false;
	}
	(*env)->DeleteLocalRef(env, cls);
	(*env)->DeleteLocalRef(env, activity);
	return ok;
}

int android_take_picked_folder(char* out, size_t size) {
	pthread_mutex_lock(&pickLock);
	int st = pickState;
	if (st == 1) snprintf(out, size, "%s", picked);
	pickState = 0;
	pthread_mutex_unlock(&pickLock);
	return st;
}

JNIEXPORT void JNICALL Java_io_github_iosue_1iulianus_retrods_RetroDsActivity_nativeFolderPicked(JNIEnv* env, jclass cls, jstring path) {
	const char* p = path ? (*env)->GetStringUTFChars(env, path, NULL) : NULL;
	pthread_mutex_lock(&pickLock);
	if (p && *p) {
		snprintf(picked, sizeof(picked), "%s", p);
		pickState = 1;
	} else {
		pickState = -1;
	}
	pthread_mutex_unlock(&pickLock);
	if (p) (*env)->ReleaseStringUTFChars(env, path, p);
}

/* ------------------------------------------------------------- second screen */

/* Frames go to the second display from a thread of their own: handing a
 * buffer to a window (ANativeWindow_lock) waits for that display's refresh,
 * and doing it on the game loop on top of the game screen's own wait capped
 * the game at 30 fps. The loop copies the finished frame into "back" and
 * moves on; the thread takes the newest frame and posts it. */
static pthread_mutex_t winLock = PTHREAD_MUTEX_INITIALIZER;
static ANativeWindow* secondWin;
static int dispW, dispH;
static bool geometrySet;

static pthread_mutex_t bufLock = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t bufCond = PTHREAD_COND_INITIALIZER;
static uint8_t *back, *front;
static int bufW, bufH;
static bool fresh;

/* Surface Duo spanned over both screens is one display with the hinge's
 * pixels in the middle of its long side (Microsoft's figures: 2784 = 1350 +
 * 84 + 1350 on the first Duo, 2754 = 1344 + 66 + 1344 on the Duo 2). Only
 * when the window is exactly that long, i.e. spanned (issue #48). */
int android_hinge_gap(int w, int h) {
	static char model[PROP_VALUE_MAX];
	if (!model[0] && __system_property_get("ro.product.model", model) <= 0) strcpy(model, "?");
	int l = w > h ? w : h;
	if (!strncmp(model, "Surface Duo 2", 13)) return l == 2754 ? 66 : 0;
	if (!strncmp(model, "Surface Duo", 11)) return l == 2784 ? 84 : 0;
	return 0;
}

bool android_second_size(int* w, int* h) {
	pthread_mutex_lock(&winLock);
	*w = dispW;
	*h = dispH;
	pthread_mutex_unlock(&winLock);
	return *w > 0 && *h > 0;
}

static void post_frame(const uint8_t* px, int fw, int fh) {
	pthread_mutex_lock(&winLock);
	if (secondWin) {
		if (!geometrySet) {
			/* the compositor scales our buffer to the surface if they differ */
			ANativeWindow_setBuffersGeometry(secondWin, fw, fh, WINDOW_FORMAT_RGBX_8888);
			geometrySet = true;
		}
		ANativeWindow_Buffer b;
		if (ANativeWindow_lock(secondWin, &b, NULL) == 0) {
			int w = SDL_min(b.width, fw), h = SDL_min(b.height, fh);
			for (int y = 0; y < h; ++y) {
				memcpy((uint8_t*) b.bits + (size_t) y * b.stride * 4, px + (size_t) y * fw * 4, (size_t) w * 4);
			}
			ANativeWindow_unlockAndPost(secondWin);
		}
	}
	pthread_mutex_unlock(&winLock);
}

static void* present_thread(void* arg) {
	android_pin_worker_thread("software second screen");
	for (;;) {
		pthread_mutex_lock(&bufLock);
		while (!fresh) pthread_cond_wait(&bufCond, &bufLock);
		uint8_t* t = front;
		front = back;
		back = t;
		fresh = false;
		int w = bufW, h = bufH;
		pthread_mutex_unlock(&bufLock);
		post_frame(front, w, h);
	}
	return NULL;
}

void android_second_present(SDL_Surface* s) {
	static bool started;
	pthread_mutex_lock(&bufLock);
	if (!back || bufW != s->w || bufH != s->h) {
		free(back);
		free(front);
		back = malloc((size_t) s->w * s->h * 4);
		front = malloc((size_t) s->w * s->h * 4);
		bufW = s->w;
		bufH = s->h;
	}
	if (back && front) {
		for (int y = 0; y < s->h; ++y) {
			memcpy(back + (size_t) y * s->w * 4, (const uint8_t*) s->pixels + (size_t) y * s->pitch, (size_t) s->w * 4);
		}
		fresh = true;
		pthread_cond_signal(&bufCond);
	}
	pthread_mutex_unlock(&bufLock);
	if (!started) {
		started = true;
		pthread_t t;
		if (pthread_create(&t, NULL, present_thread, NULL) == 0) pthread_detach(t);
	}
}

/* --- GPU path: SDL's OpenGL ES context draws into an EGL window surface on
 * the second display's window, between android_second_begin / _end on the
 * game thread. The software path above is the fallback. */
static EGLConfig gpuConfig;
static bool gpuOn;
static int gpuW, gpuH;
static EGLDisplay surf2Dpy = EGL_NO_DISPLAY;
static EGLSurface surf2 = EGL_NO_SURFACE;
static bool surf2Interval;
static int surf2Want; /* swap interval wanted (android_second_set_interval) */

bool android_second_gpu_init(int w, int h) {
	EGLDisplay d = eglGetCurrentDisplay();
	EGLContext c = eglGetCurrentContext();
	if (d == EGL_NO_DISPLAY || c == EGL_NO_CONTEXT) return false;
	EGLint id = 0, n = 0;
	if (!eglQueryContext(d, c, EGL_CONFIG_ID, &id)) return false;
	EGLint attrs[] = { EGL_CONFIG_ID, id, EGL_NONE };
	if (!eglChooseConfig(d, attrs, &gpuConfig, 1, &n) || n != 1) return false;
	gpuW = w;
	gpuH = h;
	gpuOn = true;
	return true;
}

/* The second display's surface stays current after a redraw (onSurf2)
 * until the game activity's screen draws again: while only one screen
 * changes, frames don't pay for switching surfaces twice. */
static bool onSurf2;
static EGLDisplay sdlDpy;
static EGLSurface sdlDraw, sdlRead;
static EGLContext sdlCtx;
static Uint64 tBegin, tSwap, tRestore; /* for the log */
static int nBegin, nRestore;

bool android_second_begin(void) {
	Uint64 t0 = SDL_GetPerformanceCounter();
	pthread_mutex_lock(&winLock);
	EGLDisplay d = eglGetCurrentDisplay();
	EGLContext c = eglGetCurrentContext();
	if (!gpuOn || !secondWin || d == EGL_NO_DISPLAY || c == EGL_NO_CONTEXT) goto fail;
	if (!onSurf2) {
		/* what SDL had current: its window's surface */
		sdlDpy = d, sdlCtx = c;
		sdlDraw = eglGetCurrentSurface(EGL_DRAW);
		sdlRead = eglGetCurrentSurface(EGL_READ);
	}
	bool fresh = false;
	if (surf2 == EGL_NO_SURFACE) {
		EGLint fmt = 0;
		eglGetConfigAttrib(d, gpuConfig, EGL_NATIVE_VISUAL_ID, &fmt);
		/* the second display's own size (ui.c draws it through a viewport of
		 * that size); before Oct 2026 the game screen's, which a display of
		 * another size cut off (Retroid Pocket Duo Lite: 1920x1080 and
		 * 1280x960, issue #8) */
		int bw = dispW > 0 ? dispW : gpuW, bh = dispH > 0 ? dispH : gpuH;
		ANativeWindow_setBuffersGeometry(secondWin, bw, bh, fmt);
		surf2 = eglCreateWindowSurface(d, gpuConfig, secondWin, NULL);
		if (surf2 == EGL_NO_SURFACE) {
			static int logged;
			if (logged++ < 3) fprintf(stderr, "second screen: eglCreateWindowSurface failed (0x%x)\n", eglGetError());
			goto fail;
		}
		surf2Dpy = d;
		surf2Interval = false;
		fresh = true;
		fprintf(stderr, "second screen: drawing with the GPU (%dx%d)\n", bw, bh);
	}
	if (!onSurf2 || fresh) {
		if (!eglMakeCurrent(d, surf2, surf2, c)) {
			static int logged;
			if (logged++ < 3) fprintf(stderr, "second screen: eglMakeCurrent failed (0x%x)\n", eglGetError());
			goto fail;
		}
		onSurf2 = true;
	}
	if (!surf2Interval) {
		eglSwapInterval(d, surf2Want);
		surf2Interval = true;
	}
	tBegin += SDL_GetPerformanceCounter() - t0;
	++nBegin;
	return true; /* winLock stays held until android_second_end */
fail:
	pthread_mutex_unlock(&winLock);
	return false;
}

void android_second_end(void) {
	Uint64 t0 = SDL_GetPerformanceCounter();
	eglSwapBuffers(surf2Dpy, surf2);
	tSwap += SDL_GetPerformanceCounter() - t0;
	pthread_mutex_unlock(&winLock);
}

/* as android_second_end, without showing what was drawn (a snapshot read back: #81) */
void android_second_end_unshown(void) {
	pthread_mutex_unlock(&winLock);
}

void android_second_restore(void) {
	if (!onSurf2) return;
	Uint64 t0 = SDL_GetPerformanceCounter();
	eglMakeCurrent(sdlDpy, sdlDraw, sdlRead, sdlCtx);
	onSurf2 = false;
	tRestore += SDL_GetPerformanceCounter() - t0;
	++nRestore;
}

/* The display's refresh times, from Choreographer's vsync callback (Android
 * 13 on: looked up at run time, minSdk is 26), polled on the calling thread's
 * own looper without waiting. */
typedef struct AChoreographerFrameCallbackData AChoreoData;
static size_t (*cbPreferred)(const AChoreoData*);
static int64_t (*cbExpected)(const AChoreoData*, size_t);
static int64_t refreshAt; /* a refresh's expected present time (CLOCK_MONOTONIC ns), 0: none yet */
static bool refreshPosted;

static void on_vsync(const AChoreoData* d, void* data) {
	(void) data;
	refreshPosted = false;
	refreshAt = cbExpected(d, cbPreferred(d));
}

int64_t android_refresh_time(void) {
	static int state; /* 0: not looked yet, 1: on, -1: not available */
	static AChoreographer* choreo;
	static void (*post)(AChoreographer*, void (*)(const AChoreoData*, void*), void*);
	if (state == 0) {
		void* lib = dlopen("libandroid.so", RTLD_NOW);
		post = lib ? dlsym(lib, "AChoreographer_postVsyncCallback") : NULL;
		cbPreferred = lib ? dlsym(lib, "AChoreographerFrameCallbackData_getPreferredFrameTimelineIndex") : NULL;
		cbExpected = lib ? dlsym(lib, "AChoreographerFrameCallbackData_getFrameTimelineExpectedPresentationTimeNanos") : NULL;
		if (post && cbPreferred && cbExpected) ALooper_prepare(0), choreo = AChoreographer_getInstance();
		state = choreo ? 1 : -1;
		fprintf(stderr, "display refresh times: %s\n", choreo ? "from Choreographer" : "not available (before Android 13)");
	}
	if (state < 0) return 0;
	if (!refreshPosted) post(choreo, on_vsync, NULL), refreshPosted = true;
	ALooper_pollOnce(0, NULL, NULL, NULL);
	return refreshAt;
}

bool android_present_at(int64_t ns) {
	static PFNEGLPRESENTATIONTIMEANDROIDPROC presentTime;
	static bool looked;
	if (!looked) looked = true, presentTime = (PFNEGLPRESENTATIONTIMEANDROIDPROC) eglGetProcAddress("eglPresentationTimeANDROID");
	if (!presentTime || onSurf2) return false; /* (SDL's surface current: android_second_restore first) */
	EGLDisplay d = eglGetCurrentDisplay();
	EGLSurface surf = eglGetCurrentSurface(EGL_DRAW);
	if (d == EGL_NO_DISPLAY || surf == EGL_NO_SURFACE) return false;
	return presentTime(d, surf, (EGLnsecsANDROID) ns) == EGL_TRUE;
}

void android_second_set_interval(int interval) {
	pthread_mutex_lock(&winLock);
	if (interval != surf2Want) {
		surf2Want = interval;
		surf2Interval = false;
	}
	pthread_mutex_unlock(&winLock);
}

void android_second_log_timing(int frames) {
	if (!nBegin && !nRestore) return;
	double ms = 1000.0 / SDL_GetPerformanceFrequency();
	fprintf(stderr, "second display GL: %d redraws, switching to it %.2f ms, swap %.2f ms; %d switches back, %.2f ms each\n", nBegin,
	        nBegin ? tBegin * ms / nBegin : 0.0, nBegin ? tSwap * ms / nBegin : 0.0, nRestore, nRestore ? tRestore * ms / nRestore : 0.0);
	tBegin = tSwap = tRestore = 0;
	nBegin = nRestore = 0;
}

JNIEXPORT void JNICALL Java_io_github_iosue_1iulianus_retrods_SecondScreen_nativeSetDisplay(JNIEnv* env, jclass cls, jint w, jint h) {
	pthread_mutex_lock(&winLock);
	dispW = w;
	dispH = h;
	pthread_mutex_unlock(&winLock);
}

/* the displays' pixels per inch (DisplayMetrics xdpi / ydpi, averaged): the
 * activity's and the second's, for screen_match = size */
static float displayPpi[2];

JNIEXPORT void JNICALL Java_io_github_iosue_1iulianus_retrods_SecondScreen_nativeSetPpi(JNIEnv* env, jclass cls, jfloat app, jfloat second) {
	displayPpi[0] = app;
	displayPpi[1] = second;
	__android_log_print(ANDROID_LOG_INFO, TAG, "display ppi: %.1f (the app's) / %.1f (second)", app, second);
}

/* The gap between the two screens' pictures (mm) by the model's name, for
 * a device ui.c's table didn't tell by its screens' sizes (ui_screen_gap_mm
 * asks that first: the Duo's 25, the AYN Thor's 20): the Retroid Pocket
 * Duo's, 25 (the owner's measure, Nov 22, 2026); 0 otherwise */
int android_screen_gap_mm(void) {
	char model[PROP_VALUE_MAX] = "";
	__system_property_get("ro.product.model", model);
	if (!strncmp(model, "Retroid Pocket Duo", 18)) return 25;
	return 0;
}

float android_display_ppi(int view) {
	return view == 0 || view == 1 ? displayPpi[view] : 0;
}

/* Called on the UI thread; holding the lock means the native side is done
 * with the old surface before Java lets it go. */
JNIEXPORT void JNICALL Java_io_github_iosue_1iulianus_retrods_SecondScreen_nativeSetSurface(JNIEnv* env, jclass cls, jobject surface) {
	pthread_mutex_lock(&winLock);
	/* may still be current on the game thread (until it next switches): EGL
	 * then frees it once it isn't */
	if (surf2 != EGL_NO_SURFACE) eglDestroySurface(surf2Dpy, surf2);
	surf2 = EGL_NO_SURFACE;
	if (secondWin) ANativeWindow_release(secondWin);
	secondWin = surface ? ANativeWindow_fromSurface(env, surface) : NULL;
	geometrySet = false;
	pthread_mutex_unlock(&winLock);
	__android_log_print(ANDROID_LOG_INFO, TAG, "second screen surface %s", surface ? "ready" : "gone");
}

Uint32 android_touch_event(void) {
	static SDL_atomic_t type;
	int t = SDL_AtomicGet(&type);
	if (!t) {
		Uint32 got = SDL_RegisterEvents(1);
		if (got == (Uint32) -1) return 0;
		/* (two threads asking at once: the first one's stays) */
		SDL_AtomicCAS(&type, 0, (int) got);
		t = SDL_AtomicGet(&type);
	}
	return (Uint32) t;
}

/* x, y (0..1, a little past at the edges) as 1/65536ths in data1, data2 */
static void push_touch(Uint32 window, int kind, float x, float y) {
	Uint32 type = android_touch_event();
	if (!type || !SDL_WasInit(SDL_INIT_EVENTS)) return;
	SDL_Event ev;
	memset(&ev, 0, sizeof(ev));
	ev.type = type;
	ev.user.code = kind;
	ev.user.windowID = window;
	ev.user.data1 = (void*) (intptr_t) lroundf(x * 65536.0f);
	ev.user.data2 = (void*) (intptr_t) lroundf(y * 65536.0f);
	SDL_PushEvent(&ev);
}

void android_touch_pos(const SDL_Event* ev, float* x, float* y) {
	*x = (float) (intptr_t) ev->user.data1 / 65536.0f;
	*y = (float) (intptr_t) ev->user.data2 / 65536.0f;
}

/* kind: 1 down, 2 up, 3 motion; x, y: 0..1 across the second display.
 * Goes through SDL's event queue (thread-safe) to ui.c, which treats the
 * window id as the second view. */
JNIEXPORT void JNICALL Java_io_github_iosue_1iulianus_retrods_SecondScreen_nativeTouch(JNIEnv* env, jclass cls, jint kind, jfloat x,
                                                                            jfloat y) {
	push_touch(RETRODS_SECOND_WINDOW_ID, kind, x, y);
}

/* The same for the activity's own display (RetroDsActivity.onTouch: SDL's
 * positions there weren't reliable on the Duo) */
JNIEXPORT void JNICALL Java_io_github_iosue_1iulianus_retrods_RetroDsActivity_nativeMainTouch(JNIEnv* env, jclass cls, jint kind, jfloat x,
                                                                                jfloat y) {
	push_touch(RETRODS_MAIN_WINDOW_ID, kind, x, y);
}

#endif
