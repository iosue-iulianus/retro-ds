/* RetroAchievements (see ra.h). */
#ifdef RETRODS_RA

#include "ra.h"
#include "secret.h"
#include "http.h"
#include "ra_game.h"
#include "i18n.h"
#include "paths.h"
#include "textfont.h"
#include "ui.h"

#include "rc_client.h"
#include "rc_util.h"

#ifdef __ANDROID__
#include "android.h"
#endif

#include <SDL.h>
#include <errno.h>
#include <fcntl.h>
#include <pthread.h>
#ifndef __ANDROID__
#include <spawn.h>
#endif
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

/* The server adds "Warning: ..." achievements (unknown emulator, outdated
 * client...) with ids from here on: not real ones, so never listed. */
#define WARNING_ID 101000001u

#ifndef __ANDROID__
extern char** environ;
#endif

static rc_client_t* client;
static const Config* cfg;
static char userAgent[160];
static char cacheDir[1100]; /* <state_dir>/ra: login token, badges */

/* ------------------------------------------------------------ HTTP (curl; Android: Java's HttpURLConnection) */

/* One request for the worker thread: a server call for rc_client (its
 * response goes back to the main thread), or a file to download. */
typedef struct Job {
	struct Job* next;
	char* url;
	char* post;  /* NULL: GET */
	char* ctype;
	rc_client_server_callback_t cb;
	void* cbData;
	char* outPath; /* download: the file to write */
	char* body;
	size_t len;
	int status;
} Job;

static pthread_mutex_t qLock = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t qCond = PTHREAD_COND_INITIALIZER;
static Job *calls, *downloads, *done; /* calls go before downloads */
static bool workerUp, workerQuit, workerIdle = true;
static pthread_t worker;

static char* dupstr(const char* s) {
	return s ? strdup(s) : NULL;
}

static void job_free(Job* j) {
	free(j->url);
	free(j->post);
	free(j->ctype);
	free(j->outPath);
	free(j->body);
	free(j);
}

static void push(Job** list, Job* j, bool front) {
	j->next = NULL;
	if (front || !*list) {
		j->next = *list;
		*list = j;
		return;
	}
	Job* t = *list;
	while (t->next) t = t->next;
	t->next = j;
}

#ifdef __ANDROID__
/* Android has no curl: the request goes through Java (android.c, Http.java),
 * from this worker thread. */
static void run_job(Job* j) {
	if (!j->outPath && !http_secure_url(j->url)) {
		/* (every server call carries the password or the token: https only, #90) */
		fprintf(stderr, "ra: not sent: the server isn't https (ra_host)\n");
		j->status = RC_API_SERVER_RESPONSE_CLIENT_ERROR;
		return;
	}
	if (j->outPath) {
		if (android_http(j->url, NULL, NULL, userAgent, NULL, j->outPath, NULL, NULL) / 100 != 2) {
			fprintf(stderr, "ra: download failed: %s\n", j->url);
		}
		return;
	}
	char* body = NULL;
	size_t len = 0;
	const char* ctype = j->post ? (j->ctype ? j->ctype : "application/x-www-form-urlencoded") : NULL;
	int code = android_http(j->url, ctype, j->post, userAgent, NULL, NULL, &body, &len);
	j->status = code > 0 ? code : RC_API_SERVER_RESPONSE_RETRYABLE_CLIENT_ERROR;
	j->body = body;
	j->len = body ? len : 0;
}
#else
/* Runs curl with argv; its output goes to *out (malloc'd), stdin gets
 * `in` (may be NULL). Returns curl's exit status (-1: couldn't run it). */
static int run_curl(char* const* argv, const char* in, char** out, size_t* outLen) {
	int po[2], pi[2] = { -1, -1 };
	if (pipe(po)) return -1;
	if (in && pipe(pi)) {
		close(po[0]), close(po[1]);
		return -1;
	}
	posix_spawn_file_actions_t fa;
	posix_spawn_file_actions_init(&fa);
	posix_spawn_file_actions_adddup2(&fa, po[1], 1);
	posix_spawn_file_actions_addclose(&fa, po[0]);
	posix_spawn_file_actions_addclose(&fa, po[1]);
	if (in) {
		posix_spawn_file_actions_adddup2(&fa, pi[0], 0);
		posix_spawn_file_actions_addclose(&fa, pi[0]);
		posix_spawn_file_actions_addclose(&fa, pi[1]);
	} else {
		posix_spawn_file_actions_addopen(&fa, 0, "/dev/null", O_RDONLY, 0);
	}
	pid_t pid;
	int err = posix_spawnp(&pid, "curl", &fa, NULL, argv, environ);
	posix_spawn_file_actions_destroy(&fa);
	close(po[1]);
	if (in) close(pi[0]);
	if (err) {
		close(po[0]);
		if (in) close(pi[1]);
		fprintf(stderr, "ra: can't run curl: %s\n", strerror(err));
		return -1;
	}
	if (in) {
		/* requests are small (well under a pipe's buffer) */
		size_t n = strlen(in), off = 0;
		while (off < n) {
			ssize_t w = write(pi[1], in + off, n - off);
			if (w <= 0) break;
			off += (size_t) w;
		}
		close(pi[1]);
	}
	size_t cap = 4096, len = 0;
	char* buf = malloc(cap + 1);
	for (;;) {
		if (len == cap) {
			char* nb = realloc(buf, cap * 2 + 1);
			if (!nb) break;
			buf = nb, cap *= 2;
		}
		ssize_t r = read(po[0], buf + len, cap - len);
		if (r < 0 && errno == EINTR) continue;
		if (r <= 0) break;
		len += (size_t) r;
	}
	close(po[0]);
	buf[len] = 0;
	int st = 0;
	while (waitpid(pid, &st, 0) < 0 && errno == EINTR) {}
	if (out) {
		*out = buf;
		*outLen = len;
	} else {
		free(buf);
	}
	return WIFEXITED(st) ? WEXITSTATUS(st) : -1;
}

/* No curl program (BananaOS ships libcurl without it): the library itself,
 * loaded at run time (SDL_LoadObject), so nothing new to link against. The
 * option and info numbers are libcurl's stable ABI. */
typedef void CURL;
struct curl_slist;
static struct {
	bool tried, ok;
	CURL* (*easy_init)(void);
	int (*easy_setopt)(CURL*, int, ...);
	int (*easy_perform)(CURL*);
	int (*easy_getinfo)(CURL*, int, ...);
	void (*easy_cleanup)(CURL*);
	struct curl_slist* (*slist_append)(struct curl_slist*, const char*);
	void (*slist_free_all)(struct curl_slist*);
	const char* (*easy_strerror)(int);
} lc;
enum {
	LC_WRITEDATA = 10001, LC_URL = 10002, LC_TIMEOUT = 13, LC_POSTFIELDS = 10015, LC_USERAGENT = 10018,
	LC_HTTPHEADER = 10023, LC_FAILONERROR = 45, LC_FOLLOWLOCATION = 52, LC_PROTOCOLS = 181, LC_REDIR_PROTOCOLS = 182, LC_PROTO_HTTPS = 2, LC_POSTFIELDSIZE = 60, LC_NOSIGNAL = 99,
	LC_CAINFO = 10065, LC_WRITEFUNCTION = 20011, LC_INFO_RESPONSE_CODE = 0x200002
};

static bool have_curl_program(void) {
	static int found = -1;
	if (found >= 0) return found;
	found = 0;
	const char* path = getenv("PATH");
	char dir[1024];
	while (path && *path && !found) {
		size_t n = strcspn(path, ":");
		snprintf(dir, sizeof(dir), "%.*s/curl", (int) n, path);
		if (access(dir, X_OK) == 0) found = 1;
		path += n + (path[n] == ':');
	}
	return found;
}

static bool libcurl_load(void) {
	if (lc.tried) return lc.ok;
	lc.tried = true;
	void* h = SDL_LoadObject("libcurl.so.4");
	if (!h) h = SDL_LoadObject("libcurl.so");
	if (!h) {
		fprintf(stderr, "ra: no curl program and no libcurl: can't reach the server\n");
		return false;
	}
	*(void**) &lc.easy_init = SDL_LoadFunction(h, "curl_easy_init");
	*(void**) &lc.easy_setopt = SDL_LoadFunction(h, "curl_easy_setopt");
	*(void**) &lc.easy_perform = SDL_LoadFunction(h, "curl_easy_perform");
	*(void**) &lc.easy_getinfo = SDL_LoadFunction(h, "curl_easy_getinfo");
	*(void**) &lc.easy_cleanup = SDL_LoadFunction(h, "curl_easy_cleanup");
	*(void**) &lc.slist_append = SDL_LoadFunction(h, "curl_slist_append");
	*(void**) &lc.slist_free_all = SDL_LoadFunction(h, "curl_slist_free_all");
	*(void**) &lc.easy_strerror = SDL_LoadFunction(h, "curl_easy_strerror");
	void (*global_init)(long) = (void (*)(long)) SDL_LoadFunction(h, "curl_global_init");
	lc.ok = lc.easy_init && lc.easy_setopt && lc.easy_perform && lc.easy_getinfo && lc.easy_cleanup && lc.slist_append &&
	        lc.slist_free_all && lc.easy_strerror && global_init;
	if (lc.ok) global_init(3); /* CURL_GLOBAL_DEFAULT */
	fprintf(stderr, "ra: no curl program: %s\n", lc.ok ? "using libcurl" : "libcurl incomplete, can't reach the server");
	return lc.ok;
}

typedef struct { char* buf; size_t len, cap; FILE* f; } LcSink;

static size_t lc_write(char* p, size_t sz, size_t n, void* ud) {
	LcSink* s = ud;
	size_t k = sz * n;
	if (s->f) return fwrite(p, 1, k, s->f);
	if (s->len + k + 1 > s->cap) {
		size_t cap = (s->len + k + 1) * 2;
		char* nb = realloc(s->buf, cap);
		if (!nb) return 0;
		s->buf = nb, s->cap = cap;
	}
	memcpy(s->buf + s->len, p, k);
	s->len += k;
	s->buf[s->len] = 0;
	return k;
}

static void run_job_libcurl(Job* j) {
	j->status = RC_API_SERVER_RESPONSE_RETRYABLE_CLIENT_ERROR;
	if (!libcurl_load()) return;
	CURL* c = lc.easy_init();
	if (!c) return;
	LcSink sink = { 0 };
	char tmp[1200] = "";
	if (j->outPath) {
		snprintf(tmp, sizeof(tmp), "%s.part", j->outPath);
		sink.f = fopen(tmp, "wb");
		if (!sink.f) {
			lc.easy_cleanup(c);
			return;
		}
		lc.easy_setopt(c, LC_FAILONERROR, 1L);
	}
	lc.easy_setopt(c, LC_URL, j->url);
	lc.easy_setopt(c, LC_FOLLOWLOCATION, 1L);
	if (!strncasecmp(j->url, "https://", 8)) lc.easy_setopt(c, LC_PROTOCOLS, LC_PROTO_HTTPS), lc.easy_setopt(c, LC_REDIR_PROTOCOLS, LC_PROTO_HTTPS);
	lc.easy_setopt(c, LC_TIMEOUT, 30L);
	lc.easy_setopt(c, LC_NOSIGNAL, 1L);
	lc.easy_setopt(c, LC_USERAGENT, userAgent);
	if (access("/etc/ssl/certs/ca-certificates.crt", R_OK) == 0) lc.easy_setopt(c, LC_CAINFO, "/etc/ssl/certs/ca-certificates.crt");
	lc.easy_setopt(c, LC_WRITEFUNCTION, lc_write);
	lc.easy_setopt(c, LC_WRITEDATA, &sink);
	struct curl_slist* hdr = NULL;
	char ctype[300];
	if (j->post && !j->outPath) {
		snprintf(ctype, sizeof(ctype), "Content-Type: %s", j->ctype ? j->ctype : "application/x-www-form-urlencoded");
		hdr = lc.slist_append(NULL, ctype);
		lc.easy_setopt(c, LC_HTTPHEADER, hdr);
		lc.easy_setopt(c, LC_POSTFIELDSIZE, (long) strlen(j->post));
		lc.easy_setopt(c, LC_POSTFIELDS, j->post);
	}
	int rc = lc.easy_perform(c);
	long code = 0;
	lc.easy_getinfo(c, LC_INFO_RESPONSE_CODE, &code);
	if (rc) fprintf(stderr, "ra: %s: %s\n", j->outPath ? "download failed" : "request failed", lc.easy_strerror(rc));
	if (hdr) lc.slist_free_all(hdr);
	lc.easy_cleanup(c);
	if (j->outPath) {
		fclose(sink.f);
		if (rc == 0) rename(tmp, j->outPath);
		else unlink(tmp);
		free(sink.buf);
		return;
	}
	if (rc == 0 && code > 0) j->status = (int) code;
	j->body = sink.buf;
	j->len = rc == 0 ? sink.len : 0;
}

static void run_job(Job* j) {
	if (!j->outPath && !http_secure_url(j->url)) {
		/* (every server call carries the password or the token: https only, #90) */
		fprintf(stderr, "ra: not sent: the server isn't https (ra_host)\n");
		j->status = RC_API_SERVER_RESPONSE_CLIENT_ERROR;
		return;
	}
	if (!have_curl_program()) {
		run_job_libcurl(j);
		return;
	}
	char* argv[24];
	int n = 0;
	argv[n++] = "curl";
	argv[n++] = "-sS";
	argv[n++] = "-L";
	argv[n++] = "--max-time";
	argv[n++] = "30";
	argv[n++] = "-A";
	argv[n++] = userAgent;
	if (!strncasecmp(j->url, "https://", 8)) {
		/* (https only, redirects too: never downgraded to plain http) */
		argv[n++] = "--proto";
		argv[n++] = "=https";
		argv[n++] = "--proto-redir";
		argv[n++] = "=https";
	}
	if (j->outPath) {
		char tmp[1200];
		snprintf(tmp, sizeof(tmp), "%s.part", j->outPath);
		argv[n++] = "-f";
		argv[n++] = "-o";
		argv[n++] = tmp;
		argv[n++] = j->url;
		argv[n] = NULL;
		if (run_curl(argv, NULL, NULL, NULL) == 0) {
			rename(tmp, j->outPath);
		} else {
			unlink(tmp);
			fprintf(stderr, "ra: download failed: %s\n", j->url);
		}
		return;
	}
	char ctype[300];
	argv[n++] = "-w";
	argv[n++] = "\n%{http_code}";
	if (j->post) {
		snprintf(ctype, sizeof(ctype), "Content-Type: %s", j->ctype ? j->ctype : "application/x-www-form-urlencoded");
		argv[n++] = "-H";
		argv[n++] = ctype;
		argv[n++] = "--data-binary";
		argv[n++] = "@-";
	}
	argv[n++] = j->url;
	argv[n] = NULL;
	char* out = NULL;
	size_t len = 0;
	int rc = run_curl(argv, j->post, &out, &len);
	j->status = RC_API_SERVER_RESPONSE_RETRYABLE_CLIENT_ERROR;
	if (rc == 0 && out) {
		/* the body, then "\n" and the HTTP status */
		char* nl = strrchr(out, '\n');
		if (nl) {
			int code = atoi(nl + 1);
			*nl = 0;
			len = (size_t) (nl - out);
			if (code > 0) j->status = code;
		}
	} else if (out) {
		len = 0;
		out[0] = 0;
	}
	j->body = out;
	j->len = len;
}
#endif

static void* worker_main(void* arg) {
	(void) arg;
#ifdef __ANDROID__
	android_pin_worker_thread("RetroAchievements");
#endif
	pthread_mutex_lock(&qLock);
	for (;;) {
		while (!calls && !downloads && !workerQuit) {
			workerIdle = true;
			pthread_cond_broadcast(&qCond);
			pthread_cond_wait(&qCond, &qLock);
		}
		if (!calls && (!downloads || workerQuit)) break; /* quitting: finish the calls, skip the downloads */
		Job* j = calls ? calls : downloads;
		if (j == calls) calls = j->next;
		else downloads = j->next;
		workerIdle = false;
		pthread_mutex_unlock(&qLock);
		run_job(j);
		pthread_mutex_lock(&qLock);
		if (j->outPath) job_free(j);
		else push(&done, j, false);
	}
	workerIdle = true;
	pthread_cond_broadcast(&qCond);
	pthread_mutex_unlock(&qLock);
	return NULL;
}

/* The tests' exact mode (RETRODS_SYNC=1, as logo.c and library.c): the
 * call made now, on this thread, so a set loads (and its notice comes up)
 * on the same frame every run, however busy the machine is; the answer
 * still reaches rc_client through pump(), on the next frame, as the
 * worker's do. Never on a device. */
static bool sync_mode(void) {
	static int sync = -1;
	if (sync < 0) sync = getenv("RETRODS_SYNC") && atoi(getenv("RETRODS_SYNC"));
	return sync;
}

static void submit(Job* j, bool download, bool front) {
	if (sync_mode()) {
		run_job(j);
		if (download) {
			job_free(j);
		} else {
			pthread_mutex_lock(&qLock);
			push(&done, j, false);
			pthread_mutex_unlock(&qLock);
		}
		return;
	}
	pthread_mutex_lock(&qLock);
	if (!workerUp) {
		workerUp = pthread_create(&worker, NULL, worker_main, NULL) == 0;
	}
	push(download ? &downloads : &calls, j, front);
	pthread_cond_broadcast(&qCond);
	pthread_mutex_unlock(&qLock);
}

/* ------------------------------------------------------------ offline, for tests
 *
 * RETRODS_RA_OFFLINE=SET.json: nothing is sent anywhere. A made-up player
 * signs in with a made-up token, the game's set is that file (the server's
 * achievementsets answer: ../test-data/retroachievements/), and the ids in
 * RETRODS_RA_UNLOCKED (comma-separated, most recent first) are unlocked
 * already, a few hours apart back from now. Badges come from
 * RETRODS_RA_BADGES (a folder of the server's badge files, only read);
 * none is downloaded. RETRODS_RA_HOLD=1 keeps a notice up, fully in, for a
 * picture. */
static bool offline, offHold;
static char* offSet;
static char offBadges[1100];

static void offline_server(const rc_api_request_t* req, rc_client_server_callback_t cb, void* cbData, rc_client_t* c) {
	(void) c;
	const char* q = req->post_data ? req->post_data : req->url;
	const char* r = q ? strstr(q, "r=") : NULL;
	static char body[8192];
	snprintf(body, sizeof(body), "{\"Success\":true}");
	const char* out = body;
	if (r && !strncmp(r + 2, "login2", 6) && getenv("RETRODS_RA_SIGNED_OUT")) {
		snprintf(body, sizeof(body), "{\"Success\":false,\"Code\":\"invalid_credentials\",\"Error\":\"Invalid user/token combination.\"}");
	} else if (r && !strncmp(r + 2, "login2", 6)) {
		snprintf(body, sizeof(body), "{\"Success\":true,\"User\":\"Player\",\"Token\":\"offline\",\"Score\":0,\"SoftcoreScore\":0,\"Messages\":0}");
	} else if (r && !strncmp(r + 2, "achievementsets", 15)) {
		out = offSet ? offSet : "{\"Success\":false,\"Error\":\"no set\"}";
	} else if (r && !strncmp(r + 2, "startsession", 12)) {
		const char* ids = getenv("RETRODS_RA_UNLOCKED");
		long now = (long) time(NULL);
		int n = snprintf(body, sizeof(body), "{\"Success\":true,\"Unlocks\":[");
		int k = 0;
		for (const char* p = ids; p && *p && n < (int) sizeof(body) - 80;) {
			unsigned long id = strtoul(p, (char**) &p, 10);
			if (id) n += snprintf(body + n, sizeof(body) - (size_t) n, "%s{\"ID\":%lu,\"When\":%ld}", k ? "," : "", id, now - 3600L * 5 * k - 120), ++k;
			if (*p == ',') ++p;
			else if (*p) break;
		}
		snprintf(body + n, sizeof(body) - (size_t) n, "],\"HardcoreUnlocks\":[],\"ServerNow\":%ld}", now);
	}
	rc_api_server_response_t resp = { out, strlen(out), 200 };
	cb(&resp, cbData);
}

/* rc_client's server calls */
static void server_call(const rc_api_request_t* req, rc_client_server_callback_t cb, void* cbData, rc_client_t* c) {
	(void) c;
	Job* j = calloc(1, sizeof(*j));
	j->url = dupstr(req->url);
	j->post = dupstr(req->post_data);
	j->ctype = dupstr(req->content_type);
	j->cb = cb;
	j->cbData = cbData;
	submit(j, false, false);
}

/* Hands finished server calls back to rc_client (main thread). */
static void pump(void) {
	pthread_mutex_lock(&qLock);
	Job* list = done;
	done = NULL;
	pthread_mutex_unlock(&qLock);
	while (list) {
		Job* j = list;
		list = j->next;
		rc_api_server_response_t resp = { j->body ? j->body : "", j->body ? j->len : 0, j->status };
		j->cb(&resp, j->cbData);
		job_free(j);
	}
}

/* Badges: <state_dir>/ra/badges/<file name in the URL> */
static void badge_path(const char* url, char* out, size_t n) {
	const char* base = url ? strrchr(url, '/') : NULL;
	if (offline) snprintf(out, n, "%s/%s", offBadges, base ? base + 1 : "none.png");
	else snprintf(out, n, "%s/badges/%s", cacheDir, base ? base + 1 : "none.png");
}

static void fetch_badge(const char* url, bool soon) {
	if (!url || !*url || offline) return;
	char path[1200];
	badge_path(url, path, sizeof(path));
	if (file_exists(path)) return;
	Job* j = calloc(1, sizeof(*j));
	j->url = strdup(url);
	j->outPath = strdup(path);
	submit(j, true, soon);
}

/* ------------------------------------------------------------ popups */

enum { POP_UNLOCK, POP_GAME, POP_DONE, POP_NOTE }; /* NOTE: a status message, no badge */

typedef struct {
	int kind;
	char kicker[64], title[160], desc[300];
	int points;
	char badge[1200];
	SDL_Texture* tex[2];
	int texW, texH;
	bool texTried;
	Uint32 shownMs, lastMs;
} Popup;

#define MAX_POPUPS 8
static Popup popups[MAX_POPUPS];
static int nPopups;

static void popup_add(int kind, const char* kicker, const char* title, const char* desc, int points, const char* badgeUrl) {
	if (nPopups == MAX_POPUPS) return;
	Popup* p = &popups[nPopups++];
	memset(p, 0, sizeof(*p));
	p->kind = kind;
	snprintf(p->kicker, sizeof(p->kicker), "%s", kicker);
	snprintf(p->title, sizeof(p->title), "%s", title ? title : "");
	snprintf(p->desc, sizeof(p->desc), "%s", desc ? desc : "");
	p->points = points;
	if (badgeUrl && *badgeUrl) {
		badge_path(badgeUrl, p->badge, sizeof(p->badge));
		fetch_badge(badgeUrl, true);
	}
}

static void popup_pop(void) {
	ui_free_image(popups[0].tex);
	memmove(popups, popups + 1, sizeof(Popup) * (size_t) (nPopups - 1));
	--nPopups;
}

/* why the achievement list is empty, while no game is loaded */
static char listStatus[300];

static void note(const char* title, const char* desc);
static void game_popup(void);
static void done_popup(void);
static void unlock_popup(const rc_client_achievement_t* a);
/* a notice for a test (a script's RA_NOTE line), as the ones this makes
 * itself, in place of any showing */
void ra_test_note(const char* kind) {
	while (nPopups) popup_pop();
	if (!strcmp(kind, "game")) {
		game_popup();
	} else if (!strcmp(kind, "done")) {
		done_popup();
	} else if (!strcmp(kind, "unlock")) {
		/* the most recently unlocked (RETRODS_RA_UNLOCKED's first), or RETRODS_RA_NOTE_ID */
		const char* id = getenv("RETRODS_RA_NOTE_ID");
		if (!id) id = getenv("RETRODS_RA_UNLOCKED");
		const rc_client_achievement_t* a = id && client ? rc_client_get_achievement_info(client, (uint32_t) strtoul(id, NULL, 10)) : NULL;
		if (a) unlock_popup(a);
	} else if (!strcmp(kind, "note")) {
		/* (issue #84's mockups: worded for the sign-in on Settings > Integrations, #90) */
		popup_add(POP_NOTE, "RETROACHIEVEMENTS", tr("Sign-in failed"), tr("Sign in again in Settings > Integrations"), 0, NULL);
	} else {
		popup_add(POP_NOTE, "RETROACHIEVEMENTS", "A notice for a test", "Where RetroAchievements' notices are drawn.", 0, NULL);
	}
}

static void note(const char* title, const char* desc) {
	title = tr(title), desc = tr(desc); /* (the app's own messages; the game's and the server's words stay as they come) */
	popup_add(POP_NOTE, "RETROACHIEVEMENTS", title, desc, 0, NULL);
	snprintf(listStatus, sizeof(listStatus), "%s. %s", title, desc);
}

/* text cut to fit width, with "..." */
static void fit(char* out, size_t n, int font, int cap, const char* s, int maxW) {
	snprintf(out, n, "%s", s);
	if (ui_font_width(font, cap, out) <= maxW) return;
	size_t len = strlen(out);
	while (len > 0) {
		do --len;
		while (len > 0 && ((unsigned char) out[len] & 0xC0) == 0x80); /* whole UTF-8 characters */
		while (len > 0 && out[len - 1] == ' ') --len;
		if (len + 4 > n) continue;
		memcpy(out + len, "...", 4);
		if (ui_font_width(font, cap, out) <= maxW) return;
	}
}

static const SDL_Color P_BG = { 30, 26, 52, 245 }, P_EDGE = { 150, 120, 210, 255 }, P_GOLD = { 232, 200, 120, 255 },
                       P_TEXT = { 236, 236, 244, 255 }, P_DIM = { 176, 176, 204, 255 }, P_NAVY = { 16, 32, 96, 255 },
                       P_SHADOW = { 0, 0, 0, 90 }, P_BLANK = { 52, 46, 84, 255 };

#define POP_IN_MS 250

/* ---- Issue #84's mockups: the notices in RetroDS's own look, three ways
 * (RETRODS_RA_LOOK=a, b or c; unset: as they are). In the player's theme
 * (Light/dark mode, Color): glass, Barlow, the accent colour; no colours of
 * their own. For the owner to pick from: the others go once one is. */
static int ra_look(void) {
	static int look = -1;
	if (look < 0) {
		const char* v = getenv("RETRODS_RA_LOOK");
		look = v && *v >= 'a' && *v <= 'c' ? *v - 'a' + 1 : 0;
	}
	return look;
}

static SDL_Color th_ink(void) {
	return ui_theme_light() ? (SDL_Color) { 28, 30, 44, 255 } : (SDL_Color) { 240, 241, 250, 255 };
}
static SDL_Color th_dim(void) {
	return ui_theme_light() ? (SDL_Color) { 88, 90, 108, 255 } : (SDL_Color) { 168, 170, 188, 255 };
}
static SDL_Color th_track(void) {
	return ui_theme_light() ? (SDL_Color) { 20, 24, 40, 34 } : (SDL_Color) { 255, 255, 255, 34 };
}
/* the accent as text on a panel (the highlight; red's red) */
static SDL_Color th_accent_text(void) {
	return ui_theme_light() ? ui_accent_color(AC_SEL_MID) : ui_value_color(false);
}

static const char* kicker_of(const Popup* p) {
	switch (p->kind) {
	case POP_UNLOCK: return tr("Achievement unlocked");
	case POP_GAME: return tr("RetroAchievements \xC2\xB7 casual");
	case POP_DONE: return tr("Game completed");
	default: return "RetroAchievements";
	}
}

/* the set's progress: unlocked, of, points, of (false: no game) */
static bool set_progress(unsigned* got, unsigned* of, unsigned* pts, unsigned* ptsOf) {
	if (!client || !rc_client_is_game_loaded(client)) return false;
	rc_client_user_game_summary_t sum;
	rc_client_get_user_game_summary(client, &sum);
	*got = sum.num_unlocked_achievements, *of = sum.num_core_achievements;
	*pts = sum.points_unlocked, *ptsOf = sum.points_core;
	return *of > 0;
}

static void progress_bar(int s, SDL_Rect r, float frac) {
	ui_fill_round(s, r, th_track(), r.h / 2);
	SDL_Rect f = r;
	f.w = (int) (r.w * SDL_clamp(frac, 0.f, 1.f));
	if (f.w > 0) ui_fill_round(s, f, ui_accent_color(AC_SEL_MID), r.h / 2);
}

/* the badge (or the game's icon) in a ring of the accent (an unlock) or a faint one */
static void draw_badge(int s, Popup* p, SDL_Rect b, bool ring) {
	int e = SDL_max(2, b.w / 30);
	ui_fill_round(s, (SDL_Rect) { b.x - e, b.y - e, b.w + e * 2, b.h + e * 2 }, ring ? ui_accent_color(AC_SEL_RING) : th_track(), e * 3);
	if (p->tex[0] || p->tex[1]) ui_image(s, p->tex, p->texW, p->texH, "stretch", &b);
	else ui_fill_round(s, b, th_track(), e * 2);
}

/* up to two lines of wrapped text, the second cut with "..." */
static int wrap2(int s, int font, int x, int y, int cap, const char* text, int maxW, SDL_Color c, int lineH) {
	char first[320];
	snprintf(first, sizeof(first), "%s", text);
	if (ui_font_width(font, cap, first) <= maxW) {
		if (s >= 0) ui_font_text(s, font, x, y, cap, first, c, -1);
		return 1;
	}
	/* the most words that fit on the first line */
	size_t cut = 0;
	for (size_t i = 0; first[i]; ++i) {
		if (first[i] != ' ') continue;
		char t = first[i];
		first[i] = 0;
		bool fits = ui_font_width(font, cap, first) <= maxW;
		first[i] = t;
		if (!fits) break;
		cut = i;
	}
	if (!cut) {
		char line[320];
		fit(line, sizeof(line), font, cap, text, maxW);
		if (s >= 0) ui_font_text(s, font, x, y, cap, line, c, -1);
		return 1;
	}
	if (s < 0) return 2; /* (only counting) */
	first[cut] = 0;
	ui_font_text(s, font, x, y, cap, first, c, -1);
	char line[320];
	fit(line, sizeof(line), font, cap, first + cut + 1, maxW);
	ui_font_text(s, font, x, y + lineH, cap, line, c, -1);
	return 2;
}

static float ease_in(Popup* p, Uint32 life) {
	Uint32 k = SDL_min(p->shownMs, life - p->shownMs);
	if (k >= POP_IN_MS) return 1.f;
	float e = (float) k / POP_IN_MS;
	return 1 - (1 - e) * (1 - e);
}

/* A: the card as it is, in the player's theme: glass, the badge ringed in the
 * accent, the points on a key of the accent, the set's progress under a
 * recognized game */
static void look_card(int s, Popup* p, Uint32 life) {
	SDL_Rect r = screens[s].rect;
	float f = SDL_min(r.w / 1024.0f, r.h / 768.0f);
#define F(v) ((int) ((v) * f + 0.5f))
	int cw = F(760), ch = F(116);
	int x = (r.w - cw) / 2, y0 = F(16);
	int y = (int) (-ch - F(30) + (y0 + ch + F(30)) * ease_in(p, life));
	ui_panel(s, (SDL_Rect) { x, y, cw, ch }, F(14));
	int tx = x + F(30);
	if (p->kind != POP_NOTE) {
		int b = F(80);
		draw_badge(s, p, (SDL_Rect) { x + F(18), y + (ch - b) / 2, b, b }, p->kind == POP_UNLOCK || p->kind == POP_DONE);
		tx = x + F(18) + b + F(20);
	}
	int right = x + cw - F(26);
	unsigned got = 0, of = 1, pts = 0, ptsOf = 0;
	bool prog = set_progress(&got, &of, &pts, &ptsOf);
	if (p->kind == POP_DONE) got = of, pts = ptsOf; /* (only ever shown with the set complete) */
	char line[320];
	if (p->kind == POP_UNLOCK) {
		snprintf(line, sizeof(line), p->points == 1 ? tr("%d point") : tr("%d points"), p->points);
		int cap = F(15), kw = ui_font_width(TF_BOLD, cap, line) + F(36), kh = F(44);
		SDL_Rect k = { x + cw - kw - F(20), y + (ch - kh) / 2, kw, kh };
		ui_key(s, k, kh / 2, KEY_SEL);
		ui_font_text(s, TF_BOLD, k.x + kw / 2, k.y + kh / 2, cap, line, (SDL_Color) { 255, 255, 255, 255 }, 0);
		right = k.x - F(18);
	}
	fit(line, sizeof(line), TF_BOLD, F(13), kicker_of(p), right - tx);
	ui_font_text(s, TF_BOLD, tx, y + F(26), F(13), line, th_accent_text(), -1);
	fit(line, sizeof(line), TF_BOLD, F(24), p->title, right - tx);
	ui_font_text(s, TF_BOLD, tx, y + F(57), F(24), line, th_ink(), -1);
	if ((p->kind == POP_GAME || p->kind == POP_DONE) && prog) {
		snprintf(line, sizeof(line), tr("%u of %u unlocked \xC2\xB7 %u of %u points"), got, of, pts, ptsOf);
		int lw = ui_font_width(TF_BODY, F(13), line);
		ui_font_text(s, TF_BODY, right, y + F(90), F(13), line, th_dim(), 1);
		progress_bar(s, (SDL_Rect) { tx, y + F(86), right - tx - lw - F(18), F(8) }, (float) got / of);
	} else {
		int cap = F(15);
		while (cap > F(11) && ui_font_width(TF_BODY, cap, p->desc) > right - tx) --cap;
		fit(line, sizeof(line), TF_BODY, cap, p->desc, right - tx);
		ui_font_text(s, TF_BODY, tx, y + F(90), cap, line, th_dim(), -1);
	}
#undef F
}

/* B: a pill, one line, as the Paused pill and the game list's hints: the
 * badge, the title, the points on a small key of the accent (the
 * description is in the list) */
static void look_pill(int s, Popup* p, Uint32 life) {
	SDL_Rect r = screens[s].rect;
	float f = SDL_min(r.w / 1024.0f, r.h / 768.0f);
#define F(v) ((int) ((v) * f + 0.5f))
	int h = F(64), b = F(44), cap = F(19), gap = F(14);
	unsigned got = 0, of = 1, pts = 0, ptsOf = 0;
	bool prog = set_progress(&got, &of, &pts, &ptsOf);
	if (p->kind == POP_DONE) got = of, pts = ptsOf; /* (only ever shown with the set complete) */
	char title[200], tag[64] = "", sub[120] = "";
	snprintf(title, sizeof(title), "%s", p->title);
	switch (p->kind) {
	case POP_UNLOCK: snprintf(tag, sizeof(tag), "+%d", p->points); break;
	case POP_GAME: if (prog) snprintf(sub, sizeof(sub), tr("%u of %u"), got, of); break;
	case POP_DONE: snprintf(tag, sizeof(tag), "%s", tr("Completed")); break;
	default: snprintf(sub, sizeof(sub), "%s", p->desc); break;
	}
	int maxW = r.w - F(80);
	int tagCap = F(15), tagW = tag[0] ? ui_font_width(TF_BOLD, tagCap, tag) + F(28) : 0;
	int subCap = F(15);
	int lead = p->kind == POP_NOTE ? F(26) : F(10) + b + gap;
	int fixed = lead + F(26) + (tagW ? tagW + gap : 0);
	int subW = sub[0] ? ui_font_width(TF_BODY, subCap, sub) + gap : 0;
	if (fixed + subW + ui_font_width(TF_BOLD, cap, title) > maxW) {
		subW = SDL_min(subW, (maxW - fixed) / 2);
	}
	char line[320];
	fit(line, sizeof(line), TF_BOLD, cap, title, maxW - fixed - subW);
	int tw = ui_font_width(TF_BOLD, cap, line);
	int w = fixed + tw + subW;
	int x = (r.w - w) / 2, y0 = F(18);
	int y = (int) (-h - F(30) + (y0 + h + F(30)) * ease_in(p, life));
	ui_key(s, (SDL_Rect) { x, y, w, h }, h / 2, KEY_PLAIN);
	int cx = x + F(10);
	if (p->kind != POP_NOTE) {
		SDL_Rect br = { cx, y + (h - b) / 2, b, b };
		if (p->tex[0] || p->tex[1]) ui_image(s, p->tex, p->texW, p->texH, "stretch", &br);
		else ui_fill_round(s, br, th_track(), F(6));
		cx += b + gap;
	} else {
		cx = x + F(26);
	}
	SDL_Color ink = ui_theme_light() ? (SDL_Color) { 52, 54, 70, 255 } : (SDL_Color) { 236, 236, 244, 255 };
	ui_font_text(s, TF_BOLD, cx, y + h / 2, cap, line, ink, -1);
	cx += tw + gap;
	if (sub[0]) {
		char sl[200];
		fit(sl, sizeof(sl), TF_BODY, subCap, sub, subW - gap);
		ui_font_text(s, TF_BODY, cx, y + h / 2, subCap, sl, th_dim(), -1);
		cx += subW;
	}
	if (tag[0]) {
		int kh = F(36);
		SDL_Rect k = { cx, y + (h - kh) / 2, tagW, kh };
		ui_key(s, k, kh / 2, KEY_SEL);
		ui_font_text(s, TF_BOLD, k.x + tagW / 2, k.y + kh / 2, tagCap, tag, (SDL_Color) { 255, 255, 255, 255 }, 0);
	}
#undef F
}

/* C: a card in the top right corner, sliding in from the side: the badge
 * large, the title and description on two lines each, the set's progress
 * along the bottom (each unlock moves it on) */
static void look_corner(int s, Popup* p, Uint32 life) {
	SDL_Rect r = screens[s].rect;
	float f = SDL_min(r.w / 1024.0f, r.h / 768.0f);
#define F(v) ((int) ((v) * f + 0.5f))
	int cw = F(440), pad = F(20), b = F(92);
	unsigned got = 0, of = 1, pts = 0, ptsOf = 0;
	bool prog = set_progress(&got, &of, &pts, &ptsOf);
	if (p->kind == POP_DONE) got = of, pts = ptsOf; /* (only ever shown with the set complete) */
	bool foot = prog && p->kind != POP_NOTE;
	int tw0 = cw - pad * 2 - (p->kind != POP_NOTE ? b + F(18) : 0);
	const char* desc = p->desc;
	char d2[200];
	if (p->kind == POP_GAME || p->kind == POP_DONE) {
		snprintf(d2, sizeof(d2), "%s", p->kind == POP_DONE ? tr("Every achievement in the set") : tr("Achievements on, casual mode"));
		desc = d2;
	}
	int nT = wrap2(-1, TF_BOLD, 0, 0, F(19), p->title, tw0, th_ink(), 0), nD = wrap2(-1, TF_BODY, 0, 0, F(13), desc, tw0, th_ink(), 0);
	int textH = F(10) + F(30) + nT * F(30) + nD * F(24) - F(8);
	int ch = pad + SDL_max(p->kind != POP_NOTE ? b : 0, textH) + (foot ? F(40) : 0) + pad;
	int x0 = r.w - cw - F(18), y = F(18);
	int x = (int) (r.w + F(20) - (r.w + F(20) - x0) * ease_in(p, life));
	ui_panel(s, (SDL_Rect) { x, y, cw, ch }, F(12));
	int tx = x + pad;
	if (p->kind != POP_NOTE) {
		draw_badge(s, p, (SDL_Rect) { x + pad, y + pad, b, b }, p->kind == POP_UNLOCK || p->kind == POP_DONE);
		tx += b + F(18);
	}
	int tw = x + cw - pad - tx;
	char line[320];
	int ky = y + pad + F(10);
	fit(line, sizeof(line), TF_BOLD, F(12), kicker_of(p), tw - (p->kind == POP_UNLOCK ? F(80) : 0));
	ui_font_text(s, TF_BOLD, tx, ky, F(12), line, th_accent_text(), -1);
	if (p->kind == POP_UNLOCK) {
		snprintf(line, sizeof(line), p->points == 1 ? tr("%d point") : tr("%d points"), p->points);
		ui_font_text(s, TF_BOLD, x + cw - pad, ky, F(12), line, th_accent_text(), 1);
	}
	int n = wrap2(s, TF_BOLD, tx, ky + F(30), F(19), p->title, tw, th_ink(), F(30));
	wrap2(s, TF_BODY, tx, ky + F(30) + n * F(30) + F(2), F(13), desc, tw, th_dim(), F(24));
	if (foot) {
		int fy = y + ch - pad - F(10);
		snprintf(line, sizeof(line), tr("%u of %u \xC2\xB7 %u of %u points"), got, of, pts, ptsOf);
		ui_font_text(s, TF_BODY, x + cw - pad, fy, F(12), line, th_dim(), 1);
		int lw = ui_font_width(TF_BODY, F(12), line);
		progress_bar(s, (SDL_Rect) { x + pad, fy - F(4), cw - pad * 2 - lw - F(16), F(8) }, (float) got / of);
	}
#undef F
}

static Uint32 popup_life(const Popup* p) {
	return p->kind == POP_UNLOCK ? 5000 : 4500;
}

/* The first notice's clock, on the animations' clock (a frame a tick in the
 * tests' exact mode): it only runs while the notice is on screen (not under
 * the pause menu), so it's moved on each play frame, drawn or not; a notice
 * whose time is up goes */
static void popup_clock(void) {
	if (!nPopups) return;
	Popup* p = &popups[0];
	Uint32 now = ui_clock_ms();
	if (p->lastMs) p->shownMs += SDL_min(now - p->lastMs, 100u);
	p->lastMs = now;
	if (offHold) p->shownMs = SDL_min(SDL_max(p->shownMs, POP_IN_MS), popup_life(p) - POP_IN_MS);
	if (p->shownMs >= popup_life(p)) popup_pop();
}

void ra_undrawn_frame(void) {
	popup_clock();
}

void ra_draw(int s) {
	popup_clock();
	if (!nPopups) return;
	Popup* p = &popups[0];
	Uint32 life = popup_life(p);
	if (!p->texTried && p->badge[0] && file_exists(p->badge)) {
		p->texTried = true;
		ui_load_image(p->badge, p->tex, &p->texW, &p->texH, true);
	}

	switch (ra_look()) {
	case 1: look_card(s, p, life); return;
	case 2: look_pill(s, p, life); return;
	case 3: look_corner(s, p, life); return;
	}
	/* the approved mockup is 1024x768: everything scales from there */
	SDL_Rect r = screens[s].rect;
	float f = SDL_min(r.w / 1024.0f, r.h / 768.0f);
#define F(v) ((int) ((v) * f + 0.5f))
	int cw = F(820), ch = F(116);
	int x = (r.w - cw) / 2, y = F(14);
	/* slide down from above the screen, and back up at the end */
	Uint32 t = p->shownMs, left = life - p->shownMs;
	Uint32 k = SDL_min(t, left);
	if (k < POP_IN_MS) {
		float e = (float) k / POP_IN_MS;
		e = 1 - (1 - e) * (1 - e);
		y = (int) (-ch - F(10) + (y + ch + F(10)) * e);
	}
	ui_fill_round(s, (SDL_Rect) { x, y + F(6), cw, ch }, P_SHADOW, F(22));
	ui_fill_round(s, (SDL_Rect) { x, y, cw, ch }, P_EDGE, F(22));
	ui_fill_round(s, (SDL_Rect) { x + F(3), y + F(3), cw - F(6), ch - F(6) }, P_BG, F(19));

	int tx = x + F(28);
	if (p->kind != POP_NOTE) {
		int b = F(88), bx = x + F(14), by = y + (ch - b) / 2;
		ui_fill_round(s, (SDL_Rect) { bx - F(3), by - F(3), b + F(6), b + F(6) }, P_GOLD, F(9)); /* square badges: corners stay inside */
		if (p->tex[0] || p->tex[1]) {
			SDL_Rect a = { bx, by, b, b };
			ui_image(s, p->tex, p->texW, p->texH, "stretch", &a);
		} else {
			ui_fill_round(s, (SDL_Rect) { bx, by, b, b }, P_BLANK, F(6));
		}
		tx = bx + b + F(20);
	}
	int right = x + cw - F(24);
	if (p->kind == POP_UNLOCK) {
		int pw = F(80), px0 = x + cw - pw - F(18), py0 = y + (ch - pw) / 2;
		ui_fill_round(s, (SDL_Rect) { px0, py0, pw, pw }, P_GOLD, F(18));
		char num[16];
		snprintf(num, sizeof(num), "%d", p->points);
		ui_font_text(s, TF_BOLD, px0 + pw / 2, py0 + F(30), F(30), num, P_NAVY, 0);
		ui_font_text(s, TF_BODY, px0 + pw / 2, py0 + F(61), F(12), p->points == 1 ? "point" : "points", P_NAVY, 0);
		right = px0 - F(16);
	}
	char line[320];
	fit(line, sizeof(line), TF_BOLD, F(13), p->kicker, right - tx);
	ui_font_text(s, TF_BOLD, tx, y + F(27), F(13), line, P_GOLD, -1);
	fit(line, sizeof(line), TF_BOLD, F(24), p->title, right - tx);
	ui_font_text(s, TF_BOLD, tx, y + F(59), F(24), line, P_TEXT, -1);
	/* the description: smaller to fit on one line, then cut */
	int cap = F(15);
	while (cap > F(11) && ui_font_width(TF_BODY, cap, p->desc) > right - tx) --cap;
	fit(line, sizeof(line), TF_BODY, cap, p->desc, right - tx);
	ui_font_text(s, TF_BODY, tx, y + F(94), cap, line, P_DIM, -1);
#undef F
}

/* ------------------------------------------------------------ the client */

static Emu* emu;
static char gameHash[33];
static bool gameWanted; /* a game is running and should be loaded once signed in */
static bool gameLoaded;
static char pendingProgress[1100]; /* a state loaded before the game was */

enum { LOGIN_OFF, LOGIN_BUSY, LOGIN_OK, LOGIN_FAILED };
static int loginState;
static bool loginRejected; /* the server said no to every credential (don't retry) */
static int loginStep;
static bool loginInteractive; /* signing in from the Settings screen: its status shows there, no popups */
static bool raOff;            /* retroachievements = 0 */
static char raUser[128], raPass[256], savedUser[128], savedToken[256], lastError[256];

static void begin_load(void);

/* the game's memory as the achievements address it (ra_game.c) */
static uint32_t read_memory(uint32_t addr, uint8_t* buf, uint32_t n, rc_client_t* c) {
	(void) c;
	return emu ? ra_game_read(emu, addr, buf, n) : 0;
}

static void log_message(const char* msg, const rc_client_t* c) {
	(void) c;
	fprintf(stderr, "ra: %s\n", msg);
}

static void save_token(const char* user, const char* token) {
	if (!token || !*token || !strcmp(token, savedToken) || offline) return;
	char path[1200], text[600];
	snprintf(path, sizeof(path), "%s/login.cfg", cacheDir);
	snprintf(text, sizeof(text), "# RetroAchievements sign-in, kept so the password isn't sent every time\nuser = %s\ntoken = %s\n", user, token);
	bool ok = secret_write("ra-login", path, text);
	memset(text, 0, sizeof(text));
	if (!ok) return;
	snprintf(savedUser, sizeof(savedUser), "%s", user);
	snprintf(savedToken, sizeof(savedToken), "%s", token);
}

static void next_login(void);

static void login_done(int result, const char* error, rc_client_t* c, void* ud) {
	(void) c, (void) ud;
	if (result == RC_OK) {
		const rc_client_user_t* u = rc_client_get_user_info(client);
		loginState = LOGIN_OK;
		loginInteractive = false;
		lastError[0] = 0;
		fprintf(stderr, "ra: signed in as %s\n", u && u->display_name ? u->display_name : raUser);
		if (u) save_token(u->username ? u->username : raUser, u->token);
		memset(raPass, 0, sizeof(raPass)); /* the token does from here on */
		if (cfg->raPasswordFrom[0] && savedToken[0]) {
			/* (signed in with retrods.cfg's password: the token kept, the password taken out of the file, #90) */
			static const char* const keys[] = { "ra_username", "ra_password" };
			config_kv_remove(cfg->raPasswordFrom, 2, keys);
			fprintf(stderr, "ra: ra_password moved out of %s: the sign-in token is kept instead\n", cfg->raPasswordFrom);
			((Config*) cfg)->raPasswordFrom[0] = 0;
			memset(((Config*) cfg)->raPassword, 0, sizeof(cfg->raPassword));
		}
		if (gameWanted) begin_load();
		return;
	}
	snprintf(lastError, sizeof(lastError), "%s", error && *error ? error : rc_error_str(result));
	fprintf(stderr, "ra: sign-in failed (%s)\n", lastError);
	if (result == RC_INVALID_CREDENTIALS || result == RC_EXPIRED_TOKEN || result == RC_ACCESS_DENIED) {
		loginRejected = true;
		next_login(); /* the next credential, if any */
		return;
	}
	loginRejected = false; /* offline or the server is down: try again with the next game */
	loginState = LOGIN_FAILED;
	if (gameWanted) note("Couldn't connect", "Playing without achievements this time");
}

/* The saved token, then the password. */
static void next_login(void) {
	loginState = LOGIN_BUSY;
	while (loginStep < 2) {
		int step = loginStep++;
		if (step == 0 && savedToken[0]) {
			rc_client_begin_login_with_token(client, raUser, savedToken, login_done, NULL);
			return;
		}
		if (step == 1 && raPass[0]) {
			rc_client_begin_login_with_password(client, raUser, raPass, login_done, NULL);
			return;
		}
	}
	loginState = LOGIN_FAILED;
	memset(raPass, 0, sizeof(raPass));
	if (loginInteractive) {
		loginInteractive = false; /* the Settings screen shows lastError */
		return;
	}
	note("Sign-in failed", cfg->raUser[0] ? "Check ra_username and ra_password in retrods.cfg"
	                                     : "Sign in again in the game list's Settings");
}

static void start_login(void) {
	loginStep = 0;
	loginRejected = false;
	next_login();
}

static void apply_progress(const char* statePath) {
	char path[1200];
	snprintf(path, sizeof(path), "%s.ra", statePath);
	FILE* f = fopen(path, "rb");
	uint8_t* buf = NULL;
	long n = 0;
	if (f) {
		fseek(f, 0, SEEK_END);
		n = ftell(f);
		fseek(f, 0, SEEK_SET);
		if (n > 0 && (buf = malloc((size_t) n)) && fread(buf, 1, (size_t) n, f) != (size_t) n) {
			free(buf);
			buf = NULL;
		}
		fclose(f);
	}
	/* no progress file: start the achievements over (as if just loaded) */
	int rc = rc_client_deserialize_progress_sized(client, buf, buf ? (size_t) n : 0);
	if (rc != RC_OK) fprintf(stderr, "ra: progress in %s not used (%s)\n", path, rc_error_str(rc));
	free(buf);
}

/* A ROM the game's set is known not to work with (Final Fantasy III (USA)
 * 1.0, issue #79): the server answers with a stand-in game, "Unsupported
 * Game Version (Final Fantasy VI)", whose only achievements are its
 * warnings, one titled "Unsupported Game Version". */
#define UNSUPPORTED "Unsupported Game Version"
static bool unsupported_version(const rc_client_game_t* g) {
	if (g && g->title && !strncmp(g->title, UNSUPPORTED, strlen(UNSUPPORTED))) return true;
	bool found = false;
	rc_client_achievement_list_t* list =
	    rc_client_create_achievement_list(client, RC_CLIENT_ACHIEVEMENT_CATEGORY_CORE, RC_CLIENT_ACHIEVEMENT_LIST_GROUPING_LOCK_STATE);
	for (uint32_t i = 0; list && i < list->num_buckets && !found; ++i) {
		for (uint32_t j = 0; j < list->buckets[i].num_achievements && !found; ++j) {
			const rc_client_achievement_t* a = list->buckets[i].achievements[j];
			found = a->id >= WARNING_ID && !strncmp(a->title, UNSUPPORTED, strlen(UNSUPPORTED));
		}
	}
	if (list) rc_client_destroy_achievement_list(list);
	return found;
}

static void load_done(int result, const char* error, rc_client_t* c, void* ud) {
	(void) c, (void) ud;
	if (!gameWanted) return; /* ended meanwhile */
	if (result != RC_OK) {
		fprintf(stderr, "ra: game not loaded (%s)\n", error && *error ? error : rc_error_str(result));
		if (result == RC_NO_GAME_LOADED) {
			char desc[120];
			snprintf(desc, sizeof(desc), tr("No achievements for this ROM (MD5 %s)"), gameHash);
			note("Unknown version of this game", desc);
		} else {
			note("Couldn't load the achievements", error && *error ? error : rc_error_str(result));
		}
		return;
	}
	if (unsupported_version(rc_client_get_game_info(client))) {
		/* not "no achievements yet": the game has them, for another version
		 * (the stand-in stays loaded until the game ends; nothing to list) */
		fprintf(stderr, "ra: the set doesn't support this version (MD5 %s)\n", gameHash);
		note("Not supported by RetroAchievements", "Their set for this game needs another version of the ROM");
		return;
	}
	gameLoaded = true;
	if (pendingProgress[0]) {
		apply_progress(pendingProgress);
		pendingProgress[0] = 0;
	}
	const rc_client_game_t* g = rc_client_get_game_info(client);
	rc_client_user_game_summary_t sum;
	rc_client_get_user_game_summary(client, &sum);
	fprintf(stderr, "ra: %s (game %u): %u of %u achievements, %u of %u points\n", g ? g->title : "?", g ? g->id : 0,
	        sum.num_unlocked_achievements, sum.num_core_achievements, sum.points_unlocked, sum.points_core);
	game_popup();
	/* the badges, so popups have them right away */
	rc_client_achievement_list_t* list =
	    rc_client_create_achievement_list(client, RC_CLIENT_ACHIEVEMENT_CATEGORY_CORE, RC_CLIENT_ACHIEVEMENT_LIST_GROUPING_LOCK_STATE);
	if (list) {
		for (uint32_t i = 0; i < list->num_buckets; ++i) {
			for (uint32_t j = 0; j < list->buckets[i].num_achievements; ++j) {
				const rc_client_achievement_t* a = list->buckets[i].achievements[j];
				if (a->id >= WARNING_ID) continue;
				/* the list shows each in its current state; popups need the unlocked one */
				if (!a->unlocked) fetch_badge(a->badge_locked_url, false);
				fetch_badge(a->badge_url, false);
			}
		}
		rc_client_destroy_achievement_list(list);
	}
}

/* the game recognized: its title, badge and how far the player is */
static void game_popup(void) {
	if (!client || !gameLoaded) return;
	const rc_client_game_t* g = rc_client_get_game_info(client);
	rc_client_user_game_summary_t sum;
	rc_client_get_user_game_summary(client, &sum);
	char desc[200];
	if (!sum.num_core_achievements) {
		snprintf(desc, sizeof(desc), tr("This game has no achievements yet"));
	} else if (sum.num_unlocked_achievements == sum.num_core_achievements) {
		snprintf(desc, sizeof(desc), tr("All %u achievements unlocked"), sum.num_core_achievements);
	} else {
		snprintf(desc, sizeof(desc), tr("%u of %u achievements unlocked"), sum.num_unlocked_achievements, sum.num_core_achievements);
	}
	popup_add(POP_GAME, tr("RETROACHIEVEMENTS \xC2\xB7 CASUAL"), g ? g->title : "", desc, 0, g ? g->badge_url : NULL);
}

static void done_popup(void) {
	if (!client || !gameLoaded) return;
	const rc_client_game_t* g = rc_client_get_game_info(client);
	rc_client_user_game_summary_t sum;
	rc_client_get_user_game_summary(client, &sum);
	char desc[120];
	snprintf(desc, sizeof(desc), tr("All %u achievements unlocked"), sum.num_core_achievements);
	popup_add(POP_DONE, N_("GAME COMPLETED"), g ? g->title : "", desc, 0, g ? g->badge_url : NULL);
}

static void unlock_popup(const rc_client_achievement_t* a) {
	popup_add(POP_UNLOCK, tr("ACHIEVEMENT UNLOCKED"), a->title, a->description, (int) a->points, a->badge_url);
}

static void begin_load(void) {
	if (!gameHash[0]) return;
	rc_client_begin_load_game(client, gameHash, load_done, NULL);
}

static void on_event(const rc_client_event_t* ev, rc_client_t* c) {
	(void) c;
	switch (ev->type) {
	case RC_CLIENT_EVENT_ACHIEVEMENT_TRIGGERED: {
		const rc_client_achievement_t* a = ev->achievement;
		if (a->id >= WARNING_ID) {
			fprintf(stderr, "ra: server warning: %s (%s)\n", a->title, a->description ? a->description : "");
			break;
		}
		fprintf(stderr, "ra: unlocked \"%s\" (%u points)\n", a->title, a->points);
		unlock_popup(a);
		break;
	}
	case RC_CLIENT_EVENT_GAME_COMPLETED:
		done_popup();
		break;
	case RC_CLIENT_EVENT_SERVER_ERROR:
		fprintf(stderr, "ra: server error (%s): %s\n", ev->server_error->api ? ev->server_error->api : "?",
		        ev->server_error->error_message ? ev->server_error->error_message : "?");
		break;
	case RC_CLIENT_EVENT_DISCONNECTED:
		note("Offline", "Unlocks will be sent when the connection is back");
		break;
	case RC_CLIENT_EVENT_RECONNECTED:
		note("Back online", "Unlocks sent");
		break;
	default:
		break;
	}
}

/* <state_dir>/ra/login.cfg: the account last signed in, and its token */
static void read_saved_login(void) {
	char path[1200], text[800];
	savedUser[0] = savedToken[0] = 0;
	snprintf(path, sizeof(path), "%s/login.cfg", cacheDir);
	if (secret_read("ra-login", path, text, sizeof(text))) {
		for (char *sp = NULL, *line = strtok_r(text, "\r\n", &sp); line; line = strtok_r(NULL, "\r\n", &sp)) {
			if (!strncmp(line, "user = ", 7)) snprintf(savedUser, sizeof(savedUser), "%s", line + 7);
			if (!strncmp(line, "token = ", 8)) snprintf(savedToken, sizeof(savedToken), "%s", line + 8);
		}
	}
	memset(text, 0, sizeof(text));
}

static bool client_setup(void) {
	if (client) return true;
	char badges[1200];
	snprintf(badges, sizeof(badges), "%s/badges", cacheDir);
	mkdirs(badges);
	client = rc_client_create(read_memory, offline ? offline_server : server_call);
	if (!client) return false;
	rc_client_enable_logging(client, getenv("RETRODS_DEBUG") ? RC_CLIENT_LOG_LEVEL_VERBOSE : RC_CLIENT_LOG_LEVEL_WARN, log_message);
	rc_client_set_event_handler(client, on_event);
	rc_client_set_hardcore_enabled(client, 0); /* casual (softcore) only: hardcore is out of RetroDS's scope */
	if (cfg->raHost[0]) rc_client_set_host(client, cfg->raHost);
	char clause[64] = "";
	rc_client_get_user_agent_clause(client, clause, sizeof(clause));
#ifdef __ANDROID__
	snprintf(userAgent, sizeof(userAgent), "RetroDS/%s (Android) %s", RETRODS_VERSION, clause);
#else
	snprintf(userAgent, sizeof(userAgent), "RetroDS/%s (Linux) %s", RETRODS_VERSION, clause);
#endif
	return true;
}

void ra_init(const Config* c) {
	cfg = c;
	snprintf(cacheDir, sizeof(cacheDir), "%s/ra", cfg->stateDir);
	if (!strcmp(cfg->raMode, "0") || !strcasecmp(cfg->raMode, "off")) {
		raOff = true;
		return;
	}
	const char* set = getenv("RETRODS_RA_OFFLINE");
	if (set && *set) {
		FILE* f = fopen(set, "rb");
		long n = 0;
		if (f && fseek(f, 0, SEEK_END) == 0 && (n = ftell(f)) > 0 && (offSet = malloc((size_t) n + 1))) {
			fseek(f, 0, SEEK_SET);
			offSet[fread(offSet, 1, (size_t) n, f)] = 0;
		}
		if (f) fclose(f);
		offline = true;
		offHold = getenv("RETRODS_RA_HOLD") != NULL;
		snprintf(offBadges, sizeof(offBadges), "%s", getenv("RETRODS_RA_BADGES") ? getenv("RETRODS_RA_BADGES") : "");
		snprintf(raUser, sizeof(raUser), "Player");
		snprintf(savedUser, sizeof(savedUser), "Player");
		snprintf(savedToken, sizeof(savedToken), "offline");
		fprintf(stderr, "ra: offline, for a test (%s%s)\n", set, offSet ? "" : ": can't read it");
		if (!client_setup()) return;
		start_login();
		return;
	}
	read_saved_login();
	if (cfg->raUser[0]) {
		snprintf(raUser, sizeof(raUser), "%s", cfg->raUser);
		snprintf(raPass, sizeof(raPass), "%s", cfg->raPassword);
	} else {
		/* the account signed in in the game list's Settings (ra_sign_in) */
		snprintf(raUser, sizeof(raUser), "%s", savedUser);
	}
	if (!raUser[0]) {
		if (!strcmp(cfg->raMode, "1")) fprintf(stderr, "ra: no account (set ra_username / ra_password)\n");
		return;
	}
	if (strcasecmp(savedUser, raUser)) savedToken[0] = 0; /* another account's */
	if (!client_setup()) return;
	fprintf(stderr, "ra: signing in as %s (casual mode)\n", raUser);
	start_login();
}

int ra_account(char* user, size_t userSize, char* msg, size_t msgSize) {
	snprintf(user, userSize, "%s", raUser);
	snprintf(msg, msgSize, "%s", lastError);
	if (raOff) return RA_ACCOUNT_OFF;
	switch (loginState) {
	case LOGIN_BUSY: return RA_ACCOUNT_BUSY;
	case LOGIN_OK: return RA_ACCOUNT_OK;
	case LOGIN_FAILED: return RA_ACCOUNT_FAILED;
	default: return RA_ACCOUNT_NONE;
	}
}

void ra_sign_in(const char* user, const char* password) {
	if (raOff || !cfg || loginState == LOGIN_BUSY) return;
	lastError[0] = 0;
	if (!client_setup()) {
		snprintf(lastError, sizeof(lastError), tr("RetroAchievements couldn't start"));
		loginState = LOGIN_FAILED;
		return;
	}
	if (loginState == LOGIN_OK) rc_client_logout(client);
	snprintf(raUser, sizeof(raUser), "%s", user);
	snprintf(raPass, sizeof(raPass), "%s", password);
	savedToken[0] = 0;
	loginInteractive = true;
	fprintf(stderr, "ra: signing in as %s (from Settings)\n", raUser);
	loginStep = 1; /* the password */
	loginRejected = false;
	next_login();
}

void ra_sign_out(void) {
	if (!cfg || loginState == LOGIN_BUSY) return;
	if (client && loginState == LOGIN_OK) rc_client_logout(client);
	fprintf(stderr, "ra: signed out\n");
	loginState = LOGIN_OFF;
	raUser[0] = savedUser[0] = savedToken[0] = lastError[0] = 0;
	memset(raPass, 0, sizeof(raPass));
	char path[1200];
	snprintf(path, sizeof(path), "%s/login.cfg", cacheDir);
	secret_write("ra-login", path, "");
}

void ra_shutdown(void) {
	if (!client) return;
	pump();
	rc_client_destroy(client);
	client = NULL;
	if (workerUp) {
		/* let unlocks that are still on their way finish (a few seconds at most) */
		pthread_mutex_lock(&qLock);
		workerQuit = true;
		pthread_cond_broadcast(&qCond);
		struct timespec until;
		clock_gettime(CLOCK_REALTIME, &until);
		until.tv_sec += 5;
		while ((calls || !workerIdle) && pthread_cond_timedwait(&qCond, &qLock, &until) == 0) {}
		pthread_mutex_unlock(&qLock);
		pthread_detach(worker);
	}
}

void ra_game_start(Emu* e, const char* romPath) {
	if (!client) return;
	emu = e;
	gameLoaded = false;
	gameWanted = true;
	pendingProgress[0] = 0;
	nPopups = 0;
	snprintf(listStatus, sizeof(listStatus), tr("Loading the achievements..."));
	if (ra_game_hash(e, romPath, gameHash)) fprintf(stderr, "ra: game hash %s\n", gameHash);
	else fprintf(stderr, "ra: can't read the game for its hash\n");
	if (loginState == LOGIN_OK) begin_load();
	else if (loginState == LOGIN_FAILED && !loginRejected) start_login();
}

void ra_game_patched(void) {
	if (!client) return;
	emu = NULL;
	gameLoaded = gameWanted = false;
	nPopups = 0;
	gameHash[0] = 0;
	note("Off while a patch is on", "RetroAchievements doesn't allow patched games");
	fprintf(stderr, "ra: off, the game is patched\n");
}

void ra_list_close(void);

void ra_game_end(void) {
	if (!client) return;
	ra_list_close();
	pump();
	if (gameLoaded || rc_client_is_game_loaded(client)) rc_client_unload_game(client);
	gameWanted = gameLoaded = false;
	emu = NULL;
	for (int i = 0; i < nPopups; ++i) ui_free_image(popups[i].tex);
	nPopups = 0;
}

void ra_frame(void) {
	if (!client) return;
	pump();
	rc_client_do_frame(client);
}

void ra_idle(void) {
	if (!client) return;
	pump();
	rc_client_idle(client);
}

void ra_reset(void) {
	if (client && gameLoaded) rc_client_reset(client);
}

void ra_state_saved(const char* statePath) {
	if (!client) return;
	if (!gameLoaded) {
		/* nothing to save yet: don't leave an older state's progress beside it */
		char path[1200];
		snprintf(path, sizeof(path), "%s.ra", statePath);
		unlink(path);
		return;
	}
	size_t n = rc_client_progress_size(client);
	uint8_t* buf = n ? malloc(n) : NULL;
	if (!buf) return;
	if (rc_client_serialize_progress_sized(client, buf, n) == RC_OK) {
		char path[1200];
		snprintf(path, sizeof(path), "%s.ra", statePath);
		FILE* f = fopen(path, "wb");
		if (f) {
			fwrite(buf, 1, n, f);
			fclose(f);
		}
	}
	free(buf);
}

void ra_state_loaded(const char* statePath) {
	if (!client) return;
	if (gameLoaded) apply_progress(statePath);
	else if (gameWanted) snprintf(pendingProgress, sizeof(pendingProgress), "%s", statePath);
}

/* ------------------------------------------------------------ achievement list */

/* The pause menu's Achievements page: rc_client's list grouped by progress
 * (recently unlocked, almost there, locked, unlocked...), each with its
 * badge, description and points. Scrolls by D-pad, L/R or dragging. */
typedef struct {
	const char* heading;                /* a bucket label, or NULL for an achievement */
	const rc_client_achievement_t* ach;
	SDL_Texture* tex[2];
	int texW, texH;
	bool texTried;
	char path[1200];
} ListRow;

static rc_client_achievement_list_t* achList;
static ListRow* rows;
static int nRows;
static int listScroll, listViewH = 1;

bool ra_enabled(void) {
	return client != NULL;
}

static void browser_close(void);
void ra_list_close(void) {
	browser_close();
	for (int i = 0; i < nRows; ++i) ui_free_image(rows[i].tex);
	free(rows);
	rows = NULL;
	nRows = 0;
	if (achList) rc_client_destroy_achievement_list(achList);
	achList = NULL;
}

void ra_list_open(void) {
	ra_list_close();
	listScroll = 0;
	if (!client || !gameLoaded) return;
	achList = rc_client_create_achievement_list(client, RC_CLIENT_ACHIEVEMENT_CATEGORY_CORE, RC_CLIENT_ACHIEVEMENT_LIST_GROUPING_PROGRESS);
	if (!achList) return;
	int n = 0;
	for (uint32_t b = 0; b < achList->num_buckets; ++b) n += 1 + (int) achList->buckets[b].num_achievements;
	rows = calloc((size_t) n, sizeof(*rows));
	if (!rows) return;
	for (uint32_t b = 0; b < achList->num_buckets; ++b) {
		const rc_client_achievement_bucket_t* bk = &achList->buckets[b];
		if (!bk->num_achievements) continue;
		int head = nRows;
		rows[nRows++].heading = bk->label ? bk->label : "";
		for (uint32_t j = 0; j < bk->num_achievements; ++j) {
			if (bk->achievements[j]->id >= WARNING_ID) continue;
			ListRow* r = &rows[nRows++];
			r->ach = bk->achievements[j];
			const char* url = r->ach->unlocked ? r->ach->badge_url : r->ach->badge_locked_url;
			if (url && *url) {
				badge_path(url, r->path, sizeof(r->path));
				fetch_badge(url, false);
			}
		}
		if (nRows == head + 1) { /* only warnings: no heading either */
			nRows = head;
			memset(&rows[head], 0, sizeof(*rows));
		}
	}
}

static int row_h(float px, const ListRow* r) {
	return r->heading ? px * 13 : px * 23;
}

static int list_total(float px) {
	int t = 0;
	for (int i = 0; i < nRows; ++i) t += row_h(px, &rows[i]);
	return t;
}

void ra_list_scroll(int scr, int dy) {
	int maxS = SDL_max(0, list_total(ui_px(scr)) - listViewH);
	listScroll = SDL_clamp(listScroll + dy, 0, maxS);
}

int ra_list_step(int scr) {
	return ui_px(scr) * 23;
}

int ra_list_scroll_pos(void) {
	return listScroll;
}

void ra_list_set_scroll(int scr, int y) {
	listScroll = 0;
	ra_list_scroll(scr, y);
}

void ra_list_draw(int s, SDL_Rect a) {
	float px = ui_px(s);
	SDL_Rect sr = screens[s].rect;
	if (!client || !gameLoaded || !achList) {
		const char* msg = !client ? N_("RetroAchievements is off"): listStatus[0] ? listStatus : N_("Loading the achievements...");
		ui_font_wrap(s, TF_BODY, a.x + px * 6, a.y + a.h / 3, a.w - px * 12, px * 5, msg, P_DIM);
		return;
	}
	/* summary */
	rc_client_user_game_summary_t sum;
	rc_client_get_user_game_summary(client, &sum);
	char line[400];
	if (!sum.num_core_achievements) {
		snprintf(line, sizeof(line), tr("This game has no achievements yet"));
	} else {
		snprintf(line, sizeof(line), tr("%u of %u unlocked \xC2\xB7 %u of %u points \xC2\xB7 casual"), sum.num_unlocked_achievements,
		         sum.num_core_achievements, sum.points_unlocked, sum.points_core);
	}
	ui_font_text(s, TF_BODY, a.x + a.w / 2, a.y + px * 5, px * 4, line, P_GOLD, 0);
	int top = a.y + px * 12;
	listViewH = a.y + a.h - top;
	ra_list_scroll(s, 0); /* keep in range */

	SDL_Rect clip = { sr.x + a.x, sr.y + top, a.w, listViewH };
	ui_clip(s, &clip);
	int y = top - listScroll;
	int rightW = px * 26; /* points / state column */
	for (int i = 0; i < nRows; ++i) {
		ListRow* r = &rows[i];
		int h = row_h(px, r);
		if (y + h <= top || y >= top + listViewH) {
			y += h;
			continue;
		}
		if (r->heading) {
			fit(line, sizeof(line), TF_BOLD, px * 4, r->heading, a.w - px * 4);
			ui_font_text(s, TF_BOLD, a.x + px * 2, y + px * 8, px * 4, line, P_GOLD, -1);
			y += h;
			continue;
		}
		const rc_client_achievement_t* ach = r->ach;
		SDL_Rect box = { a.x, y + px, a.w, h - px * 2 };
		ui_fill_round(s, box, (SDL_Color) { 34, 30, 58, 240 }, px * 3);
		/* badge */
		int b = px * 17, bx = box.x + px * 2, by = box.y + (box.h - b) / 2;
		if (ach->unlocked) ui_fill_round(s, (SDL_Rect) { bx - px / 2 - 1, by - px / 2 - 1, b + px + 2, b + px + 2 }, P_GOLD, px * 2);
		if (!r->texTried && r->path[0] && file_exists(r->path)) {
			r->texTried = true;
			ui_load_image(r->path, r->tex, &r->texW, &r->texH, true);
		}
		if (r->tex[0] || r->tex[1]) {
			SDL_Rect ba = { bx, by, b, b };
			ui_image(s, r->tex, r->texW, r->texH, "stretch", &ba);
		} else {
			ui_fill_round(s, (SDL_Rect) { bx, by, b, b }, P_BLANK, px * 2);
		}
		/* title and description */
		int tx = bx + b + px * 5, tw = box.x + box.w - rightW - tx;
		fit(line, sizeof(line), TF_BOLD, px * 5, ach->title, tw);
		ui_font_text(s, TF_BOLD, tx, box.y + px * 13 / 2, px * 5, line, ach->unlocked ? P_TEXT : P_DIM, -1);
		int cap = px * 4;
		while (cap > px * 3 && ui_font_width(TF_BODY, cap, ach->description) > tw) --cap;
		fit(line, sizeof(line), TF_BODY, cap, ach->description, tw);
		ui_font_text(s, TF_BODY, tx, box.y + px * 14, cap, line, P_DIM, -1);
		/* progress bar for measured achievements */
		if (!ach->unlocked && ach->measured_progress[0] && ach->measured_percent > 0) {
			SDL_Rect bar = { tx, box.y + px * 18, tw - px * 4, SDL_max(2, px * 3 / 4) };
			ui_fill_round(s, bar, P_BLANK, bar.h / 2);
			bar.w = (int) (bar.w * SDL_min(ach->measured_percent, 100.0f) / 100.0f);
			if (bar.w > 0) ui_fill_round(s, bar, P_EDGE, bar.h / 2);
		}
		/* points, then unlocked / progress */
		int rx = box.x + box.w - px * 5;
		snprintf(line, sizeof(line), "%u", ach->points);
		ui_font_text(s, TF_BOLD, rx, box.y + px * 13 / 2, px * 6, line, ach->unlocked ? P_GOLD : P_DIM, 1);
		const char* sub = ach->unlocked ? N_("Unlocked"): ach->measured_progress[0] ? ach->measured_progress : ach->points == 1 ? N_("point"): N_("points");
		ui_font_text(s, TF_BODY, rx, box.y + px * 14, px * 3, sub,
		             ach->unlocked ? (SDL_Color) { 120, 210, 150, 255 } : P_DIM, 1);
		y += h;
	}
	ui_clip(s, NULL);
	/* scroll bar */
	int total = list_total(px), maxS = total - listViewH;
	if (maxS > 0) {
		int bh = SDL_max(px * 6, listViewH * listViewH / total);
		int byy = top + (listViewH - bh) * listScroll / maxS;
		ui_fill_round(s, (SDL_Rect) { sr.w - px * 3, byy, px * 2, bh }, P_EDGE, px);
	}
}

/* ------------------------------------------------------------ issue #84's browser mockups
 *
 * RETRODS_ACH_LOOK=a, b or c draws the achievements page one of three ways
 * (unset: the list as it is): a, a list with the selected one's detail on the
 * second screen; b, a grid of badges; c, sections that open in place. For
 * the owner to pick from; the pad and touch for them are described beside
 * the pictures, not built. RETRODS_ACH_SEL (an achievement's id),
 * RETRODS_ACH_FILTER (all, unlocked, locked) and RETRODS_ACH_SORT (set,
 * recent, points) stand in for what the player would have chosen. */
typedef struct {
	const rc_client_achievement_t* a;
	SDL_Texture* tex[2];
	int texW, texH;
	bool texTried;
	char path[1200];
} BItem;

static BItem* bItems;
static int nB, bSel, bFilter, bSort;
static int bAll, bUnlocked;
static rc_client_achievement_list_t* bList;

int ra_browser_look(void) {
	static int look = -1;
	if (look < 0) {
		const char* v = getenv("RETRODS_ACH_LOOK");
		look = v && *v >= 'a' && *v <= 'c' ? *v - 'a' + 1 : 0;
	}
	return look;
}

static int cmp_set(const void* x, const void* y) {
	const BItem *a = x, *b = y;
	return a->a < b->a ? -1 : a->a > b->a; /* (rc_client keeps a set's achievements in one array, in the set's order) */
}
static int cmp_recent(const void* x, const void* y) {
	const BItem *a = x, *b = y;
	if (a->a->unlocked != b->a->unlocked) return a->a->unlocked ? -1 : 1;
	if (a->a->unlock_time != b->a->unlock_time) return a->a->unlock_time > b->a->unlock_time ? -1 : 1;
	return cmp_set(x, y);
}
static int cmp_points(const void* x, const void* y) {
	const BItem *a = x, *b = y;
	if (a->a->points != b->a->points) return a->a->points > b->a->points ? -1 : 1;
	return cmp_set(x, y);
}

/* a bucket of the game's own set (not a bonus set's: that one would want a page of its own, as the summary counts it apart) */
static bool own_set(uint32_t subsetId) {
	const rc_client_game_t* g = rc_client_get_game_info(client);
	const rc_client_subset_t* sub = subsetId ? rc_client_get_subset_info(client, subsetId) : NULL;
	return !g || !sub || !sub->title || !g->title || !strcmp(sub->title, g->title);
}

static void browser_close(void) {
	for (int i = 0; i < nB; ++i) ui_free_image(bItems[i].tex);
	free(bItems);
	bItems = NULL;
	nB = 0;
	if (bList) rc_client_destroy_achievement_list(bList);
	bList = NULL;
}

static void browser_open(void) {
	browser_close();
	if (!client || !gameLoaded) return;
	bList = rc_client_create_achievement_list(client, RC_CLIENT_ACHIEVEMENT_CATEGORY_CORE, RC_CLIENT_ACHIEVEMENT_LIST_GROUPING_LOCK_STATE);
	if (!bList) return;
	const char* f = getenv("RETRODS_ACH_FILTER");
	bFilter = f && !strcmp(f, "unlocked") ? 1 : f && !strcmp(f, "locked") ? 2 : 0;
	const char* so = getenv("RETRODS_ACH_SORT");
	bSort = so && !strcmp(so, "recent") ? 1 : so && !strcmp(so, "points") ? 2 : 0;
	int n = 0;
	for (uint32_t b = 0; b < bList->num_buckets; ++b) n += (int) bList->buckets[b].num_achievements;
	bItems = calloc((size_t) SDL_max(n, 1), sizeof(*bItems));
	bAll = bUnlocked = 0;
	for (uint32_t b = 0; b < bList->num_buckets; ++b) {
		if (!own_set(bList->buckets[b].subset_id)) continue;
		for (uint32_t j = 0; j < bList->buckets[b].num_achievements; ++j) {
			const rc_client_achievement_t* a = bList->buckets[b].achievements[j];
			if (a->id >= WARNING_ID) continue;
			++bAll;
			if (a->unlocked) ++bUnlocked;
			if ((bFilter == 1 && !a->unlocked) || (bFilter == 2 && a->unlocked)) continue;
			BItem* it = &bItems[nB++];
			it->a = a;
			const char* url = a->unlocked ? a->badge_url : a->badge_locked_url;
			if (url && *url) badge_path(url, it->path, sizeof(it->path));
		}
	}
	qsort(bItems, (size_t) nB, sizeof(*bItems), bSort == 1 ? cmp_recent : bSort == 2 ? cmp_points : cmp_set);
	bSel = 0;
	const char* sel = getenv("RETRODS_ACH_SEL");
	for (int i = 0; sel && i < nB; ++i)
		if (bItems[i].a->id == strtoul(sel, NULL, 10)) bSel = i;
}

static void b_tex(BItem* it) {
	if (!it->texTried && it->path[0] && file_exists(it->path)) {
		it->texTried = true;
		ui_load_image(it->path, it->tex, &it->texW, &it->texH, true);
	}
}

static void b_badge(int s, BItem* it, SDL_Rect r, bool dimLocked) {
	b_tex(it);
	if (it->tex[0] || it->tex[1]) {
		if (dimLocked && !it->a->unlocked) ui_image_alpha(s, it->tex, it->texW, it->texH, "stretch", &r, 150);
		else ui_image(s, it->tex, it->texW, it->texH, "stretch", &r);
	} else {
		ui_fill_round(s, r, th_track(), r.w / 10);
	}
}

static void date_of(time_t t, char* out, size_t n) {
	struct tm tm;
	localtime_r(&t, &tm);
	char d[64];
	strftime(d, sizeof(d), "%b %d, %Y", &tm);
	if (d[4] == '0') memmove(d + 4, d + 5, strlen(d + 4)); /* (Dec 9, not Dec 09) */
	snprintf(out, n, tr("Unlocked %s"), d);
}

/* the tabs the game screen's header shows for a and b: All, Unlocked, Locked with their counts */
int ra_browser_tabs(char labels[3][48]) {
	if (!client || !gameLoaded) return -1;
	snprintf(labels[0], 48, tr("All %d"), bAll);
	snprintf(labels[1], 48, tr("Unlocked %d"), bUnlocked);
	snprintf(labels[2], 48, tr("Locked %d"), bAll - bUnlocked);
	return bFilter;
}

/* the set's summary: the game's icon, its title, a bar, n of m and the points */
static void b_summary(int s, SDL_Rect r, int cap, bool icon) {
	unsigned got = 0, of = 1, pts = 0, ptsOf = 0;
	set_progress(&got, &of, &pts, &ptsOf);
	const rc_client_game_t* g = client ? rc_client_get_game_info(client) : NULL;
	int x = r.x;
	static SDL_Texture* gTex[2];
	static int gW, gH;
	static bool gTried;
	if (icon) {
		if (!gTried && g && g->badge_url) {
			char path[1200];
			badge_path(g->badge_url, path, sizeof(path));
			gTried = true;
			if (file_exists(path)) ui_load_image(path, gTex, &gW, &gH, true);
		}
		SDL_Rect b = { r.x, r.y, r.h, r.h };
		if (gTex[0] || gTex[1]) ui_image(s, gTex, gW, gH, "stretch", &b);
		x += r.h + cap * 3 / 2;
	}
	int w = r.x + r.w - x;
	char line[200];
	fit(line, sizeof(line), TF_BOLD, cap, g ? g->title : "", w);
	int barH = SDL_max(4, cap / 2);
	ui_font_text(s, TF_BOLD, x, r.y + cap * 4 / 5, cap, line, th_ink(), -1);
	snprintf(line, sizeof(line), tr("%u of %u unlocked \xC2\xB7 %u of %u points"), got, of, pts, ptsOf);
	ui_font_text(s, TF_BODY, x, (r.y + cap * 8 / 5 + r.y + r.h - barH) / 2, cap * 3 / 4, line, th_dim(), -1);
	progress_bar(s, (SDL_Rect) { x, r.y + r.h - barH, w, barH }, (float) got / of);
}

/* A: the list. Rows as the settings pages': the badge, the title, the
 * description, the points; the selected one a key of the accent. */
static void b_list(int s, SDL_Rect a) {
	float px = ui_px(s);
	int top = a.y;
	/* the summary and the sort */
	int cap = px * 4;
	unsigned got = 0, of = 1, pts = 0, ptsOf = 0;
	set_progress(&got, &of, &pts, &ptsOf);
	char line[300];
	snprintf(line, sizeof(line), tr("%u of %u unlocked \xC2\xB7 %u of %u points"), got, of, pts, ptsOf);
	ui_font_text(s, TF_BODY, a.x + px * 2, top + cap, cap, line, th_dim(), -1);
	const char* sorts[] = { N_("Set order"), N_("Recently unlocked"), N_("Most points") };
	snprintf(line, sizeof(line), tr("Sort: %s"), tr(sorts[bSort]));
	int yk = px * 9, yw = ui_font_width(TF_BOLD, cap, "Y") + px * 4;
	ui_font_text(s, TF_BODY, a.x + a.w - px * 2 - yw - px * 3, top + cap, cap, line, th_dim(), 1);
	ui_key(s, (SDL_Rect) { a.x + a.w - px * 2 - yw, top + cap - yk / 2, yw, yk }, yk / 2, KEY_FLAT);
	ui_font_text(s, TF_BOLD, a.x + a.w - px * 2 - yw / 2, top + cap, cap * 4 / 5, "Y", th_ink(), 0);
	progress_bar(s, (SDL_Rect) { a.x + px * 2, top + cap * 2 + px * 2, a.w - px * 4, SDL_max(3, (int) (px * 1.2f)) }, (float) got / of);
	int y = top + cap * 2 + px * 7;
	int rowH = px * 19, bs = px * 14;
	int vis = (a.y + a.h - y) / rowH;
	int first = SDL_clamp(bSel - vis / 2, 0, SDL_max(0, nB - vis));
	for (int i = first; i < nB && i < first + vis; ++i) {
		BItem* it = &bItems[i];
		SDL_Rect row = { a.x, y, a.w - px * 4, rowH - px };
		bool sel = i == bSel;
		if (sel) ui_key(s, row, row.h / 2, KEY_SEL);
		else if (i > first) ui_group_line(s, row.x + px * 6, y - px / 2, row.w - px * 12);
		int bx = row.x + px * 5, by = row.y + (row.h - bs) / 2;
		b_badge(s, it, (SDL_Rect) { bx, by, bs, bs }, false);
		int tx = bx + bs + px * 4, rw = px * 24, tw = row.x + row.w - rw - tx;
		SDL_Color ink = sel ? (SDL_Color) { 255, 255, 255, 255 } : th_ink();
		SDL_Color dim = sel ? (SDL_Color) { 255, 255, 255, 210 } : th_dim();
		fit(line, sizeof(line), TF_BOLD, px * 4, it->a->title, tw);
		ui_font_text(s, TF_BOLD, tx, row.y + row.h * 36 / 100, px * 4, line, it->a->unlocked || sel ? ink : dim, -1);
		fit(line, sizeof(line), TF_BODY, px * 3, it->a->description, tw);
		ui_font_text(s, TF_BODY, tx, row.y + row.h * 70 / 100, px * 3, line, dim, -1);
		int rx = row.x + row.w - px * 7;
		snprintf(line, sizeof(line), "%u", it->a->points);
		ui_font_text(s, TF_BOLD, rx, row.y + row.h * 36 / 100, px * 5, line, ink, 1);
		const char* sub = it->a->unlocked ? tr("Unlocked") : it->a->points == 1 ? tr("point") : tr("points");
		ui_font_text(s, TF_BODY, rx, row.y + row.h * 72 / 100, px * 3, sub, sel ? dim : it->a->unlocked ? th_accent_text() : dim, 1);
		y += rowH;
	}
	/* where in the list */
	if (nB > vis) {
		int trackY = top + cap * 2 + px * 7, trackH = vis * rowH;
		int bh = SDL_max(px * 6, trackH * vis / nB), byy = trackY + (trackH - bh) * first / SDL_max(1, nB - vis);
		ui_fill_round(s, (SDL_Rect) { a.x + a.w - px * 2, byy, px, bh }, th_dim(), px / 2);
	}
}

/* A's second screen: the selected achievement large */
static void b_detail(int o) {
	if (!nB) return;
	BItem* it = &bItems[bSel];
	SDL_Rect r = screens[o].rect;
	float px = ui_px(o);
	ui_dim(o, 200);
	SDL_Rect p = { px * 8, px * 8, r.w - px * 16, r.h - px * 16 };
	ui_panel(o, p, px * 6);
	int bs = SDL_min(p.h * 46 / 100, p.w / 4);
	SDL_Rect b = { p.x + px * 10, p.y + px * 12, bs, bs };
	int e = SDL_max(2, bs / 40);
	if (it->a->unlocked) ui_fill_round(o, (SDL_Rect) { b.x - e, b.y - e, b.w + e * 2, b.h + e * 2 }, ui_accent_color(AC_SEL_RING), e * 3);
	b_badge(o, it, b, false);
	int tx = b.x + bs + px * 12, tw = p.x + p.w - px * 10 - tx;
	char line[300];
	int y = b.y + px * 4;
	ui_font_text(o, TF_BOLD, tx, y, px * 4, it->a->unlocked ? tr("Unlocked") : tr("Locked"), th_accent_text(), -1);
	y += px * 12;
	y += wrap2(o, TF_BOLD, tx, y, px * 7, it->a->title, tw, th_ink(), px * 13) * px * 13;
	y = ui_font_wrap(o, TF_BODY, tx, y - px * 2, tw, px * 4, it->a->description, th_dim());
	y += px * 6;
	/* points, and when or how far */
	snprintf(line, sizeof(line), it->a->points == 1 ? tr("%u point") : tr("%u points"), it->a->points);
	int kh = px * 11, kw = ui_font_width(TF_BOLD, px * 4, line) + px * 10;
	ui_key(o, (SDL_Rect) { tx, y, kw, kh }, kh / 2, KEY_SEL);
	ui_font_text(o, TF_BOLD, tx + kw / 2, y + kh / 2, px * 4, line, (SDL_Color) { 255, 255, 255, 255 }, 0);
	if (it->a->unlocked) date_of(it->a->unlock_time, line, sizeof(line));
	else if (it->a->measured_progress[0]) snprintf(line, sizeof(line), tr("Progress %s"), it->a->measured_progress);
	else line[0] = 0;
	ui_font_text(o, TF_BODY, tx + kw + px * 6, y + kh / 2, px * 4, line, th_ink(), -1);
	y += kh + px * 8;
	if (it->a->rarity > 0) {
		snprintf(line, sizeof(line), tr("%.1f%% of players have it"), it->a->rarity);
		ui_font_text(o, TF_BODY, tx, y, px * 4, line, th_dim(), -1);
	}
	/* the set along the bottom */
	b_summary(o, (SDL_Rect) { p.x + px * 10, p.y + p.h - px * 26, p.w - px * 20, px * 16 }, px * 4, true);
}

/* B: a grid of badges, the selected one in a ring of the accent, its
 * detail along the bottom */
static void b_grid(int s, SDL_Rect a) {
	float px = ui_px(s);
	int detH = px * 30;
	SDL_Rect g = { a.x + px * 2, a.y + px * 2, a.w - px * 4, a.h - detH - px * 6 };
	int cell = px * 22, gap = px * 3;
	int cols = SDL_max(1, (g.w + gap) / (cell + gap));
	cell = (g.w + gap) / cols - gap;
	int rows = SDL_max(1, (g.h + gap) / (cell + gap));
	int selRow = bSel / cols, totalRows = (nB + cols - 1) / cols;
	int firstRow = SDL_clamp(selRow - rows / 2, 0, SDL_max(0, totalRows - rows));
	int x0 = g.x + (g.w - (cols * (cell + gap) - gap)) / 2;
	for (int i = firstRow * cols; i < nB && i < (firstRow + rows) * cols; ++i) {
		int c = i % cols, rr = i / cols - firstRow;
		SDL_Rect b = { x0 + c * (cell + gap), g.y + rr * (cell + gap), cell, cell };
		if (i == bSel) {
			int e = px * 2;
			ui_key(s, (SDL_Rect) { b.x - e, b.y - e, b.w + e * 2, b.h + e * 2 }, px * 3, KEY_SEL);
		}
		b_badge(s, &bItems[i], b, true);
	}
	if (totalRows > rows) {
		int trackH = rows * (cell + gap) - gap, bh = SDL_max(px * 6, trackH * rows / totalRows);
		int byy = g.y + (trackH - bh) * firstRow / SDL_max(1, totalRows - rows);
		ui_fill_round(s, (SDL_Rect) { a.x + a.w - px * 1, byy, px, bh }, th_dim(), px / 2);
	}
	if (!nB) return;
	BItem* it = &bItems[bSel];
	SDL_Rect d = { a.x, a.y + a.h - detH, a.w, detH };
	ui_key(s, d, px * 4, KEY_FLAT);
	int bs = detH - px * 10;
	b_badge(s, it, (SDL_Rect) { d.x + px * 5, d.y + px * 5, bs, bs }, false);
	int tx = d.x + px * 10 + bs, rw = px * 30, tw = d.x + d.w - rw - tx;
	char line[300];
	fit(line, sizeof(line), TF_BOLD, px * 5, it->a->title, tw);
	ui_font_text(s, TF_BOLD, tx, d.y + px * 8, px * 5, line, th_ink(), -1);
	wrap2(s, TF_BODY, tx, d.y + px * 17, px * 7 / 2, it->a->description, tw, th_dim(), px * 8);
	int rx = d.x + d.w - px * 6;
	snprintf(line, sizeof(line), it->a->points == 1 ? tr("%u point") : tr("%u points"), it->a->points);
	ui_font_text(s, TF_BOLD, rx, d.y + px * 8, px * 4, line, th_accent_text(), 1);
	if (it->a->unlocked) date_of(it->a->unlock_time, line, sizeof(line));
	else snprintf(line, sizeof(line), "%s", it->a->measured_progress[0] ? it->a->measured_progress : tr("Locked"));
	ui_font_text(s, TF_BODY, rx, d.y + px * 17, px * 3, line, th_dim(), 1);
}

/* B's second screen: the set, and the latest unlocks */
static void b_set_page(int o) {
	SDL_Rect r = screens[o].rect;
	float px = ui_px(o);
	ui_dim(o, 200);
	SDL_Rect p = { px * 8, px * 8, r.w - px * 16, r.h - px * 16 };
	ui_panel(o, p, px * 6);
	b_summary(o, (SDL_Rect) { p.x + px * 10, p.y + px * 10, p.w - px * 20, px * 36 }, px * 7, true);
	int y = p.y + px * 62;
	ui_font_text(o, TF_BOLD, p.x + px * 10, y, px * 4, tr("Recently unlocked"), th_accent_text(), -1);
	y += px * 8;
	/* the last five unlocked, newest first (whatever the page's filter) */
	static BItem last[5];
	static int nLast = -1;
	if (nLast < 0) {
		nLast = 0;
		for (int k = 0; k < 5; ++k) {
			const rc_client_achievement_t* best = NULL;
			for (uint32_t b = 0; bList && b < bList->num_buckets; ++b) {
				if (!own_set(bList->buckets[b].subset_id)) continue;
				for (uint32_t j = 0; j < bList->buckets[b].num_achievements; ++j) {
					const rc_client_achievement_t* a = bList->buckets[b].achievements[j];
					bool used = false;
					for (int q = 0; q < nLast; ++q) used |= last[q].a == a;
					if (!a->unlocked || used || a->id >= WARNING_ID) continue;
					if (!best || a->unlock_time > best->unlock_time) best = a;
				}
			}
			if (!best) break;
			memset(&last[nLast], 0, sizeof(last[0]));
			last[nLast].a = best;
			badge_path(best->badge_url, last[nLast].path, sizeof(last[0].path));
			++nLast;
		}
	}
	int cw = (p.w - px * 20) / 5, bs = SDL_min(cw - px * 8, p.y + p.h - y - px * 26);
	for (int k = 0; k < nLast; ++k) {
		BItem* it = &last[k];
		int cx = p.x + px * 10 + k * cw + cw / 2;
		b_badge(o, it, (SDL_Rect) { cx - bs / 2, y, bs, bs }, false);
		char line[200];
		fit(line, sizeof(line), TF_BOLD, px * 3, it->a->title, cw - px * 4);
		ui_font_text(o, TF_BOLD, cx, y + bs + px * 6, px * 3, line, th_ink(), 0);
	}
}

/* C: sections as rc_client groups them (recently unlocked, almost there,
 * locked, unlocked), the set's summary on top; the selected row opens in
 * place with all it has */
static void b_sections(int s, SDL_Rect a) {
	float px = ui_px(s);
	SDL_Rect sum = { a.x, a.y, a.w, px * 20 };
	b_summary(s, (SDL_Rect) { sum.x + px * 2, sum.y + px * 2, sum.w - px * 4, sum.h - px * 4 }, px * 9 / 2, true);
	if (!client || !gameLoaded) return;
	static rc_client_achievement_list_t* groups;
	if (!groups) groups = rc_client_create_achievement_list(client, RC_CLIENT_ACHIEVEMENT_CATEGORY_CORE, RC_CLIENT_ACHIEVEMENT_LIST_GROUPING_PROGRESS);
	if (!groups) return;
	const rc_client_achievement_t* selA = nB ? bItems[bSel].a : NULL;
	/* the rows to show: from the selected one's section, so it's in view */
	int y = sum.y + sum.h + px * 5, bottom = a.y + a.h;
	int rowH = px * 14, bs = px * 10, openH = px * 44;
	bool started = false;
	char line[300];
	for (uint32_t b = 0; b < groups->num_buckets && y < bottom; ++b) {
		const rc_client_achievement_bucket_t* bk = &groups->buckets[b];
		if (!own_set(bk->subset_id)) continue;
		bool has = false;
		for (uint32_t j = 0; j < bk->num_achievements; ++j) has |= bk->achievements[j] == selA;
		if (!started && !has && b + 1 < groups->num_buckets) {
			/* (sections before the selected one's: only the ones that fit above it) */
			if (bk->bucket_type != RC_CLIENT_ACHIEVEMENT_BUCKET_RECENTLY_UNLOCKED) continue;
		}
		started = true;
		int n = 0;
		for (uint32_t j = 0; j < bk->num_achievements; ++j) n += bk->achievements[j]->id < WARNING_ID;
		if (!n) continue;
		const char* label = bk->bucket_type == RC_CLIENT_ACHIEVEMENT_BUCKET_RECENTLY_UNLOCKED ? tr("Recently unlocked")
		                  : bk->bucket_type == RC_CLIENT_ACHIEVEMENT_BUCKET_ALMOST_THERE        ? tr("Almost there")
		                  : bk->bucket_type == RC_CLIENT_ACHIEVEMENT_BUCKET_UNLOCKED            ? tr("Unlocked")
		                  : bk->bucket_type == RC_CLIENT_ACHIEVEMENT_BUCKET_LOCKED              ? tr("Locked")
		                                                                                         : (bk->label ? bk->label : "");
		snprintf(line, sizeof(line), "%s  %d", label, n);
		ui_font_text(s, TF_BOLD, a.x + px * 3, y + px * 4, px * 7 / 2, line, th_accent_text(), -1);
		y += px * 10;
		int firstJ = 0;
		if (has) { /* start a little above the selected one */
			for (uint32_t j = 0; j < bk->num_achievements; ++j) if (bk->achievements[j] == selA) firstJ = SDL_max(0, (int) j - 1);
		}
		for (uint32_t j = (uint32_t) firstJ; j < bk->num_achievements && y < bottom; ++j) {
			const rc_client_achievement_t* ach = bk->achievements[j];
			if (ach->id >= WARNING_ID) continue;
			BItem* it = NULL;
			for (int i = 0; i < nB; ++i) if (bItems[i].a->id == ach->id) it = &bItems[i];
			if (!it) continue;
			bool open = ach == selA;
			if (open) {
				SDL_Rect row = { a.x, y, a.w, openH };
				ui_key(s, row, px * 6, KEY_SEL);
				SDL_Color w = { 255, 255, 255, 255 }, wd = { 255, 255, 255, 215 };
				int obs = openH - px * 10;
				b_badge(s, it, (SDL_Rect) { row.x + px * 5, row.y + px * 5, obs, obs }, false);
				int tx = row.x + px * 12 + obs, tw = row.x + row.w - px * 6 - tx;
				fit(line, sizeof(line), TF_BOLD, px * 5, ach->title, tw - px * 30);
				ui_font_text(s, TF_BOLD, tx, row.y + px * 9, px * 5, line, w, -1);
				snprintf(line, sizeof(line), ach->points == 1 ? tr("%u point") : tr("%u points"), ach->points);
				ui_font_text(s, TF_BOLD, row.x + row.w - px * 6, row.y + px * 9, px * 4, line, w, 1);
				wrap2(s, TF_BODY, tx, row.y + px * 19, px * 7 / 2, ach->description, tw, wd, px * 8);
				if (ach->unlocked) date_of(ach->unlock_time, line, sizeof(line));
				else snprintf(line, sizeof(line), "%s", ach->measured_progress[0] ? ach->measured_progress : tr("Locked"));
				char r2[100] = "";
				if (ach->rarity > 0) snprintf(r2, sizeof(r2), tr(" \xC2\xB7 %.1f%% of players have it"), ach->rarity);
				strncat(line, r2, sizeof(line) - strlen(line) - 1);
				ui_font_text(s, TF_BODY, tx, row.y + openH - px * 7, px * 3, line, wd, -1);
				y += openH + px;
				continue;
			}
			ui_group_line(s, a.x + px * 4, y, a.w - px * 8);
			b_badge(s, it, (SDL_Rect) { a.x + px * 4, y + (rowH - bs) / 2, bs, bs }, false);
			int tx = a.x + px * 8 + bs, tw = a.x + a.w - px * 20 - tx;
			fit(line, sizeof(line), TF_BOLD, px * 4, ach->title, tw);
			ui_font_text(s, TF_BOLD, tx, y + rowH / 2, px * 4, line, ach->unlocked ? th_ink() : th_dim(), -1);
			snprintf(line, sizeof(line), "%u", ach->points);
			ui_font_text(s, TF_BOLD, a.x + a.w - px * 5, y + rowH / 2, px * 4, line, ach->unlocked ? th_accent_text() : th_dim(), 1);
			y += rowH;
		}
		y += px * 3;
	}
}

/* the game screen's page below the header game.c draws */
void ra_browser_draw(int s, SDL_Rect a) {
	if (!bItems && !bList) browser_open();
	float px = ui_px(s);
	if (!client || !gameLoaded) {
		/* (issue #84's mockups: signed out, or the sign-in refused: say so,
		 * and a key to where it's fixed, Settings > Integrations (#53, #90)) */
		ui_panel(s, a, px * 4);
		bool out = loginState != LOGIN_OK;
		int cx = a.x + a.w / 2, y = a.y + a.h * 30 / 100;
		ui_font_text(s, TF_BOLD, cx, y, px * 6, out ? tr("Not signed in") : tr("Loading the achievements..."), th_ink(), 0);
		if (!out) return;
		const char* why = tr("Sign in to RetroAchievements on Settings > Integrations. The game keeps running without achievements.");
		int w = SDL_min(a.w - px * 20, px * 150);
		int yy = ui_font_wrap(s, TF_BODY, cx - w / 2, y + px * 8, w, px * 4, why, th_dim());
		const char* lab = tr("Open Integrations");
		int kh = px * 14, kw = ui_font_width(TF_BOLD, px * 5, lab) + px * 16;
		SDL_Rect k = { cx - kw / 2, yy + px * 8, kw, kh };
		ui_key(s, k, kh / 2, KEY_SEL);
		ui_font_text(s, TF_BOLD, cx, k.y + kh / 2, px * 5, lab, (SDL_Color) { 255, 255, 255, 255 }, 0);
		return;
	}
	ui_panel(s, a, px * 4); /* (as the Game page's cards) */
	a = (SDL_Rect) { a.x + px * 3, a.y + px * 3, a.w - px * 6, a.h - px * 6 };
	switch (ra_browser_look()) {
	case 1: b_list(s, a); break;
	case 2: b_grid(s, a); break;
	default: b_sections(s, a); break;
	}
}

/* the second screen while it's open: false leaves it to the menu (Paused) */
bool ra_browser_draw_other(int o) {
	if (!client || !gameLoaded || !nB) return false;
	switch (ra_browser_look()) {
	case 1: b_detail(o); return true;
	case 2: b_set_page(o); return true;
	default: return false;
	}
}

void ra_browser_close(void) {
	browser_close();
}

#endif
