/* RetroAchievements (see ra.h). */
#ifdef RETRODS_RA

#include "sound.h"
#include "ra.h"
#include "scroll.h"
#include "folders.h"
#include "secret.h"
#include "http.h"
#include "netgate.h"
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
static char loginDir[1100]; /* <state_dir>/ra: the login token */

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
		if (net_begin()) run_job(j), net_end(); /* (#268) */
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
		if (net_begin()) run_job(j), net_end(); /* (#268) */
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
 * already, five hours apart back from Dec 10, 2026, 18:00 UTC. Badges come from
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
		long now = (long) time(NULL), when = 1796925600L; /* (Dec 10, 2026, 18:00 UTC: fixed, so the dates in pictures stay the same) */
		int n = snprintf(body, sizeof(body), "{\"Success\":true,\"Unlocks\":[");
		int k = 0;
		for (const char* p = ids; p && *p && n < (int) sizeof(body) - 80;) {
			unsigned long id = strtoul(p, (char**) &p, 10);
			if (id) n += snprintf(body + n, sizeof(body) - (size_t) n, "%s{\"ID\":%lu,\"When\":%ld}", k ? "," : "", id, when - 3600L * 5 * k), ++k;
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

/* Badges: art/retroachievements/<file name in the URL> */
static void badge_path(const char* url, char* out, size_t n) {
	const char* base = url ? strrchr(url, '/') : NULL;
	if (offline) snprintf(out, n, "%s/%s", offBadges, base ? base + 1 : "none.png");
	else art_badge(base ? base + 1 : "none.png", out, n);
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

/* ------------------------------------------------------------ notices
 *
 * RetroAchievements' notices (#84): an unlock, the game recognized, a set
 * completed, a status note. In the player's theme (Light/dark mode, Color:
 * glass, Barlow, the accent; no colours of their own), in the style and at
 * the place Look and Feel's Achievements group says (ra_banner_style,
 * ra_banner_position), on the screen game.c gives (ra_screen: the second
 * screen; Final Fantasy VI's game screen). */

enum { POP_UNLOCK, POP_GAME, POP_DONE, POP_NOTE }; /* NOTE: a status message, no badge */

typedef struct {
	int kind;
	char set[96];   /* a subset's name (an unlock or a completion in it), else "" */
	uint32_t setId; /* its id, 0 the game's own set */
	char title[160], desc[300];
	int points;
	float rarity; /* (an unlock: the share of players who have it, %; 0 not known) */
	char badge[1200];
	SDL_Texture* tex[2];
	int texW, texH;
	bool texTried;
	Uint32 shownMs, lastMs;
} Popup;

#define MAX_POPUPS 8
static Popup popups[MAX_POPUPS];
static int nPopups;

static void popup_add(int kind, const char* set, uint32_t setId, const char* title, const char* desc, int points, const char* badgeUrl) {
	if (nPopups == MAX_POPUPS) return;
	Popup* p = &popups[nPopups++];
	memset(p, 0, sizeof(*p));
	p->kind = kind;
	snprintf(p->set, sizeof(p->set), "%s", set ? set : "");
	p->setId = setId;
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

/* why the achievements page is empty, while no game is loaded */
static char listStatus[300];

static void note(const char* title, const char* desc);
static void game_popup(void);
static void done_popup(uint32_t subsetId);
static void unlock_popup(const rc_client_achievement_t* a);
/* a notice for a test (a script's RA_NOTE line), as the ones this makes
 * itself, in place of any showing */
void ra_test_note(const char* kind) {
	while (nPopups) popup_pop();
	if (!strcmp(kind, "game")) {
		game_popup();
	} else if (!strcmp(kind, "done")) {
		/* RETRODS_RA_NOTE_SET: a subset's (its id) */
		const char* set = getenv("RETRODS_RA_NOTE_SET");
		done_popup(set ? (uint32_t) strtoul(set, NULL, 10) : 0);
	} else if (!strcmp(kind, "unlock")) {
		/* the most recently unlocked (RETRODS_RA_UNLOCKED's first), or RETRODS_RA_NOTE_ID */
		const char* id = getenv("RETRODS_RA_NOTE_ID");
		if (!id) id = getenv("RETRODS_RA_UNLOCKED");
		const rc_client_achievement_t* a = id && client ? rc_client_get_achievement_info(client, (uint32_t) strtoul(id, NULL, 10)) : NULL;
		if (a) unlock_popup(a);
	} else if (!strcmp(kind, "note")) {
		note("Sign-in failed", "Sign in again in Settings > Integrations");
	} else {
		popup_add(POP_NOTE, NULL, 0, "A notice for a test", "Where RetroAchievements' notices are drawn.", 0, NULL);
	}
}

static void note(const char* title, const char* desc) {
	title = tr(title), desc = tr(desc); /* (the app's own messages; the game's and the server's words stay as they come) */
	popup_add(POP_NOTE, NULL, 0, title, desc, 0, NULL);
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

/* the theme's colours for what's drawn here (on its glass panels and keys) */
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
	return ui_value_color(false); /* (ui.c inks it for the light theme) */
}
static const SDL_Color WHITE = { 255, 255, 255, 255 };

static void kicker_of(const Popup* p, char* out, size_t n) {
	switch (p->kind) {
	case POP_UNLOCK:
		if (p->set[0]) snprintf(out, n, tr("Achievement unlocked \xC2\xB7 %s"), p->set);
		else snprintf(out, n, "%s", tr("Achievement unlocked"));
		break;
	case POP_GAME: snprintf(out, n, "%s", tr("RetroAchievements \xC2\xB7 casual")); break;
	case POP_DONE: snprintf(out, n, "%s", p->set[0] ? tr("Set completed") : tr("Game completed")); break;
	default: snprintf(out, n, "RetroAchievements"); break;
	}
}

/* The achievements page on a set kept from the game's last close, with no game loaded (#170: a
 * game's page in the game list): ra_page_open_stored */
static bool pStored;
static bool stored_progress(uint32_t setId, unsigned* got, unsigned* of, unsigned* pts, unsigned* ptsOf);

/* a set's progress (0: the game's own): unlocked, of, points, of; false: no game */
static bool set_progress(uint32_t setId, unsigned* got, unsigned* of, unsigned* pts, unsigned* ptsOf) {
	*got = 0, *of = 1, *pts = 0, *ptsOf = 0;
	if (pStored) return stored_progress(setId, got, of, pts, ptsOf);
	if (!client || !rc_client_is_game_loaded(client)) return false;
	rc_client_user_game_summary_t sum;
	if (setId) rc_client_get_user_subset_summary(client, setId, &sum);
	else rc_client_get_user_game_summary(client, &sum);
	*got = sum.num_unlocked_achievements, *of = sum.num_core_achievements;
	*pts = sum.points_unlocked, *ptsOf = sum.points_core;
	if (!*of) return *of = 1, false;
	return true;
}

static void progress_bar(int s, SDL_Rect r, float frac) {
	ui_fill_round(s, r, th_track(), r.h / 2);
	SDL_Rect f = r;
	f.w = (int) (r.w * SDL_clamp(frac, 0.f, 1.f));
	if (f.w > 0) ui_fill_round(s, f, ui_accent_color(AC_SEL_MID), r.h / 2);
}

/* a badge picture (or a blank) in a ring of the accent (unlocked) or a faint one */
static void badge_in_ring(int s, SDL_Texture* const* tex, int tw, int th, SDL_Rect b, bool ring) {
	int e = SDL_max(2, b.w / 30);
	ui_fill_round(s, (SDL_Rect) { b.x - e, b.y - e, b.w + e * 2, b.h + e * 2 }, ring ? ui_accent_color(AC_SEL_RING) : th_track(), e * 3);
	if (tex[0] || tex[1]) ui_image(s, tex, tw, th, "stretch", &b);
	else ui_fill_round(s, b, th_track(), e * 2);
}

/* up to two lines of wrapped text, the second cut with "..."; s < 0 only counts them */
static int wrap2(int s, int font, int x, int y, int cap, const char* text, int maxW, SDL_Color c, int lineH) {
	char first[320];
	snprintf(first, sizeof(first), "%s", text);
	if (ui_font_width(font, cap, first) <= maxW) {
		if (s >= 0) ui_font_text(s, font, x, y, cap, first, c, -1);
		return 1;
	}
	size_t cut = 0; /* the most words that fit on the first line */
	for (size_t i = 0; first[i]; ++i) {
		if (first[i] != ' ') continue;
		first[i] = 0;
		bool fits = ui_font_width(font, cap, first) <= maxW;
		first[i] = ' ';
		if (!fits) break;
		cut = i;
	}
	char line[320];
	if (!cut) {
		fit(line, sizeof(line), font, cap, text, maxW);
		if (s >= 0) ui_font_text(s, font, x, y, cap, line, c, -1);
		return 1;
	}
	if (s < 0) return 2;
	first[cut] = 0;
	ui_font_text(s, font, x, y, cap, first, c, -1);
	fit(line, sizeof(line), font, cap, first + cut + 1, maxW);
	ui_font_text(s, font, x, y + lineH, cap, line, c, -1);
	return 2;
}

#define POP_IN_MS 250

static float ease_in(const Popup* p, Uint32 life) {
	Uint32 k = SDL_min(p->shownMs, life - p->shownMs);
	if (k >= POP_IN_MS) return 1.f;
	float e = (float) k / POP_IN_MS;
	return 1 - (1 - e) * (1 - e);
}

/* Banner position: its column (0 left, 1 center, 2 right) and whether at the bottom */
static void banner_pos(int* col, bool* bottom) {
	const char* v = cfg ? cfg->raBannerPos : "top_right";
	*bottom = !strncmp(v, "bottom", 6);
	*col = strstr(v, "left") ? 0 : strstr(v, "right") ? 2 : 1;
}

/* where a w x h notice goes on screen s, sliding in: from above or below,
 * or (sideways, at the left or right) from its side */
static int sampleRoom; /* a sample's (ra_draw_sample): what it keeps clear along the screen's bottom */
static SDL_Point banner_at(int s, int w, int h, float f, const Popup* p, Uint32 life, bool sideways) {
	SDL_Rect r = screens[s].rect;
	int col;
	bool bottom;
	banner_pos(&col, &bottom);
	int m = (int) (18 * f + 0.5f);
	int x = col == 0 ? m : col == 2 ? r.w - w - m : (r.w - w) / 2;
	int y = bottom ? r.h - h - SDL_max(m, sampleRoom) : m;
	float e = ease_in(p, life);
	if (sideways && col != 1) {
		int out = col == 0 ? -w - m : r.w + m;
		x = (int) (out + (x - out) * e);
	} else {
		int out = bottom ? r.h + m : -h - m;
		y = (int) (out + (y - out) * e);
	}
	return (SDL_Point) { x, y };
}

/* Card: the badge ringed in the accent, the kind above the title, the
 * description, the points on a key of the accent; a recognized game or a
 * completed set shows the set's progress as a bar */
static void style_card(int s, Popup* p, Uint32 life) {
	SDL_Rect r = screens[s].rect;
	float f = SDL_min(r.w / 1024.0f, r.h / 768.0f);
#define F(v) ((int) ((v) * f + 0.5f))
	int cw = SDL_min(F(760), r.w - F(36)), ch = F(116);
	SDL_Point at = banner_at(s, cw, ch, f, p, life, false);
	int x = at.x, y = at.y;
	ui_panel(s, (SDL_Rect) { x, y, cw, ch }, F(14));
	int tx = x + F(30);
	if (p->kind != POP_NOTE) {
		int b = F(80);
		badge_in_ring(s, p->tex, p->texW, p->texH, (SDL_Rect) { x + F(18), y + (ch - b) / 2, b, b }, p->kind == POP_UNLOCK || p->kind == POP_DONE);
		tx = x + F(18) + b + F(20);
	}
	int right = x + cw - F(26);
	unsigned got, of, pts, ptsOf;
	bool prog = set_progress(p->setId, &got, &of, &pts, &ptsOf);
	if (p->kind == POP_DONE) got = of, pts = ptsOf; /* (only ever shown with the set complete) */
	char line[320];
	if (p->kind == POP_UNLOCK) {
		snprintf(line, sizeof(line), p->points == 1 ? tr("%d point") : tr("%d points"), p->points);
		int cap = F(15), kw = ui_font_width(TF_BOLD, cap, line) + F(36), kh = F(44);
		SDL_Rect k = { x + cw - kw - F(20), y + (ch - kh) / 2, kw, kh };
		ui_key(s, k, kh / 2, KEY_SEL);
		ui_font_text(s, TF_BOLD, k.x + kw / 2, k.y + kh / 2, cap, line, WHITE, 0);
		right = k.x - F(18);
	}
	char kick[160];
	kicker_of(p, kick, sizeof(kick));
	fit(line, sizeof(line), TF_BOLD, F(13), kick, right - tx);
	ui_font_text(s, TF_BOLD, tx, y + F(26), F(13), line, th_accent_text(), -1);
	fit(line, sizeof(line), TF_BOLD, F(24), p->title, right - tx);
	ui_font_text(s, TF_BOLD, tx, y + F(57), F(24), line, th_ink(), -1);
	if ((p->kind == POP_GAME || p->kind == POP_DONE) && prog) {
		snprintf(line, sizeof(line), tr("%u of %u unlocked \xC2\xB7 %u of %u points"), got, of, pts, ptsOf);
		int lw = ui_font_width(TF_BODY, F(13), line);
		ui_font_text(s, TF_BODY, right, y + F(90), F(13), line, th_dim(), 1);
		progress_bar(s, (SDL_Rect) { tx, y + F(86), SDL_max(F(20), right - tx - lw - F(18)), F(8) }, (float) got / of);
	} else {
		int cap = F(15);
		while (cap > F(11) && ui_font_width(TF_BODY, cap, p->desc) > right - tx) --cap;
		fit(line, sizeof(line), TF_BODY, cap, p->desc, right - tx);
		ui_font_text(s, TF_BODY, tx, y + F(90), cap, line, th_dim(), -1);
	}
#undef F
}

/* Pill: one line as the Paused pill: the badge, the title, the points (or
 * how far, or Completed) on a small key of the accent; the description is
 * on the achievements page */
static void style_pill(int s, Popup* p, Uint32 life) {
	SDL_Rect r = screens[s].rect;
	float f = SDL_min(r.w / 1024.0f, r.h / 768.0f);
#define F(v) ((int) ((v) * f + 0.5f))
	int h = F(64), b = F(44), cap = F(19), gap = F(14);
	unsigned got, of, pts, ptsOf;
	bool prog = set_progress(p->setId, &got, &of, &pts, &ptsOf);
	char tag[64] = "", sub[160] = "";
	switch (p->kind) {
	case POP_UNLOCK:
		snprintf(tag, sizeof(tag), "+%d", p->points);
		if (p->set[0]) snprintf(sub, sizeof(sub), "%s", p->set);
		break;
	case POP_GAME:
		if (prog) snprintf(sub, sizeof(sub), tr("%u of %u"), got, of);
		break;
	case POP_DONE: snprintf(tag, sizeof(tag), "%s", tr("Completed")); break;
	default: snprintf(sub, sizeof(sub), "%s", p->desc); break;
	}
	int maxW = r.w - F(60);
	int tagCap = F(15), tagW = tag[0] ? ui_font_width(TF_BOLD, tagCap, tag) + F(28) : 0;
	int subCap = F(15);
	int lead = p->kind == POP_NOTE ? F(26) : F(10) + b + gap;
	int fixed = lead + F(26) + (tagW ? tagW + gap : 0);
	int subW = sub[0] ? ui_font_width(TF_BODY, subCap, sub) + gap : 0;
	if (fixed + subW + ui_font_width(TF_BOLD, cap, p->title) > maxW) subW = SDL_min(subW, (maxW - fixed) / 2);
	char line[320];
	fit(line, sizeof(line), TF_BOLD, cap, p->title, maxW - fixed - subW);
	int tw = ui_font_width(TF_BOLD, cap, line);
	int w = fixed + tw + subW;
	SDL_Point at = banner_at(s, w, h, f, p, life, false);
	int x = at.x, y = at.y;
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
		ui_font_text(s, TF_BOLD, k.x + tagW / 2, k.y + kh / 2, tagCap, tag, WHITE, 0);
	}
#undef F
}

/* Corner card: the badge large, the title and the description on up to two
 * lines each, the set's progress along the bottom (each unlock moves it
 * on); slides in from its side at the left or right */
static void style_corner(int s, Popup* p, Uint32 life) {
	SDL_Rect r = screens[s].rect;
	float f = SDL_min(r.w / 1024.0f, r.h / 768.0f);
#define F(v) ((int) ((v) * f + 0.5f))
	int cw = SDL_min(F(440), r.w - F(36)), pad = F(20), b = F(92);
	unsigned got, of, pts, ptsOf;
	bool prog = set_progress(p->setId, &got, &of, &pts, &ptsOf);
	if (p->kind == POP_DONE) got = of, pts = ptsOf;
	bool foot = prog && p->kind != POP_NOTE;
	int tw = cw - pad * 2 - (p->kind != POP_NOTE ? b + F(18) : 0);
	char d2[200];
	const char* desc = p->desc;
	if (p->kind == POP_GAME) desc = tr("Achievements on, casual mode");
	else if (p->kind == POP_DONE) {
		if (p->set[0]) snprintf(d2, sizeof(d2), tr("Every achievement in %s"), p->set);
		else snprintf(d2, sizeof(d2), "%s", tr("Every achievement in the set"));
		desc = d2;
	}
	int nT = wrap2(-1, TF_BOLD, 0, 0, F(19), p->title, tw, th_ink(), 0), nD = wrap2(-1, TF_BODY, 0, 0, F(13), desc, tw, th_ink(), 0);
	int textH = F(10) + F(30) + nT * F(30) + nD * F(24) - F(8);
	int ch = pad + SDL_max(p->kind != POP_NOTE ? b : 0, textH) + (foot ? F(40) : 0) + pad;
	SDL_Point at = banner_at(s, cw, ch, f, p, life, true);
	int x = at.x, y = at.y;
	ui_panel(s, (SDL_Rect) { x, y, cw, ch }, F(12));
	int tx = x + pad;
	if (p->kind != POP_NOTE) {
		badge_in_ring(s, p->tex, p->texW, p->texH, (SDL_Rect) { x + pad, y + pad, b, b }, p->kind == POP_UNLOCK || p->kind == POP_DONE);
		tx += b + F(18);
	}
	char line[320], kick[160];
	kicker_of(p, kick, sizeof(kick));
	int ky = y + pad + F(10);
	char pl[32] = "";
	if (p->kind == POP_UNLOCK) snprintf(pl, sizeof(pl), p->points == 1 ? tr("%d point") : tr("%d points"), p->points);
	int plW = pl[0] ? ui_font_width(TF_BOLD, F(12), pl) + F(12) : 0;
	fit(line, sizeof(line), TF_BOLD, F(12), kick, tw - plW);
	ui_font_text(s, TF_BOLD, tx, ky, F(12), line, th_accent_text(), -1);
	if (pl[0]) ui_font_text(s, TF_BOLD, x + cw - pad, ky, F(12), pl, th_accent_text(), 1);
	int n = wrap2(s, TF_BOLD, tx, ky + F(30), F(19), p->title, tw, th_ink(), F(30));
	wrap2(s, TF_BODY, tx, ky + F(30) + n * F(30) + F(2), F(13), desc, tw, th_dim(), F(24));
	if (foot) {
		int fy = y + ch - pad - F(10);
		snprintf(line, sizeof(line), tr("%u of %u \xC2\xB7 %u of %u points"), got, of, pts, ptsOf);
		ui_font_text(s, TF_BODY, x + cw - pad, fy, F(12), line, th_dim(), 1);
		int lw = ui_font_width(TF_BODY, F(12), line);
		progress_bar(s, (SDL_Rect) { x + pad, fy - F(4), SDL_max(F(20), cw - pad * 2 - lw - F(16)), F(8) }, (float) got / of);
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
	/* an unlock's sound as it comes on screen (Unlock sound; the rare one
	 * under 10% of players, as consoles have it) */
	if (!p->lastMs && p->kind == POP_UNLOCK && cfg)
	{
		bool rare = p->rarity > 0 && p->rarity < 10.f;
		sound_play(sound_for(rare ? cfg->raSoundRare : cfg->raSoundCommon, rare));
	}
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
		ui_load_image(p->badge, p->tex, &p->texW, &p->texH, false); /* (pixel art: sharp when large) */
	}
	const char* st = cfg ? cfg->raBannerStyle : "corner";
	if (!strcmp(st, "pill")) style_pill(s, p, life);
	else if (!strcmp(st, "corner")) style_corner(s, p, life);
	else style_card(s, p, life);
}

static Uint32 sampleFrom; /* (when the sample began coming in; 0: at rest) */
void ra_sample_replay(void) {
	sampleFrom = ui_clock_ms();
	if (!sampleFrom) sampleFrom = 1;
}

void ra_draw_sample(int s, const Config* c, int bottomRoom) {
	static Popup sample;
	sample.kind = POP_UNLOCK;
	snprintf(sample.title, sizeof(sample.title), "%s", tr("Sample achievement"));
	snprintf(sample.desc, sizeof(sample.desc), "%s", tr("Your notices look like this, here."));
	sample.points = 10;
	/* (at rest, slid in; replayed: coming in as an unlock does, then at rest) */
	sample.shownMs = sampleFrom ? SDL_min(ui_clock_ms() - sampleFrom, 2000u) : 2000;
	if (sample.shownMs >= 2000) sampleFrom = 0;
	const Config* was = cfg;
	cfg = c; /* (the style and position being stepped) */
	Uint32 life = popup_life(&sample);
	const char* st = c->raBannerStyle;
	sampleRoom = bottomRoom;
	if (!strcmp(st, "pill")) style_pill(s, &sample, life);
	else if (!strcmp(st, "corner")) style_corner(s, &sample, life);
	else style_card(s, &sample, life);
	sampleRoom = 0;
	cfg = was;
}

/* ------------------------------------------------------------ the client */

static void page_reset(void); /* (the achievements page's, below) */

static Emu* emu;
static char gameHash[33];
static char discHash[33]; /* the disc in the drive's, of a game on more than one ("": the game's own file) */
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
	snprintf(path, sizeof(path), "%s/login.cfg", loginDir);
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

static void disc_done(int result, const char* error, rc_client_t* c, void* ud) {
	(void) c, (void) ud;
	if (result == RC_OK) fprintf(stderr, "ra: the disc in the drive is %s\n", discHash);
	else fprintf(stderr, "ra: the disc's change not taken (%s)\n", error && *error ? error : rc_error_str(result));
}

/* the client told which disc is in: only with the game loaded (one that's
 * still loading is told as it's done: rcheevos 12.5 reads a game it hasn't
 * got yet when the hash is one it knows) */
static void tell_disc(void) {
	if (gameLoaded && discHash[0]) rc_client_begin_change_media(client, discHash, disc_done, NULL);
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
	tell_disc();
	if (pendingProgress[0]) {
		apply_progress(pendingProgress);
		pendingProgress[0] = 0;
	}
	const rc_client_game_t* g = rc_client_get_game_info(client);
	rc_client_user_game_summary_t sum;
	rc_client_get_user_game_summary(client, &sum);
	fprintf(stderr, "ra: %s (game %u): %u of %u achievements, %u of %u points\n", g ? g->title : "?", g ? g->id : 0,
	        sum.num_unlocked_achievements, sum.num_core_achievements, sum.points_unlocked, sum.points_core);
	rc_client_subset_list_t* subs = rc_client_create_subset_list(client);
	for (uint32_t i = 1; subs && i < subs->num_subsets; ++i)
		fprintf(stderr, "ra: subset %u \"%s\": %u achievements\n", subs->subsets[i]->id, subs->subsets[i]->title ? subs->subsets[i]->title : "", subs->subsets[i]->num_achievements);
	if (subs) rc_client_destroy_subset_list(subs);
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

/* A game's page in the game list (#170, gamepage.c) shows its achievements with no game running:
 * how many of the set, the five latest unlocked and the three locked ones closest to unlocked
 * (those the set counts progress for). They're written here as the game closes, into the game's
 * .played file (key = value lines), from the set as it stands; with no set loaded, or not signed
 * in, the file's lines stay as they were. A badge is named by its file in ra/badges (its whole
 * path in a test's offline set, whose badges are elsewhere). */
static void page_snapshot(const char* file);
static void tabless(char* s) {
	for (; *s; ++s)
		if (*s == '\t' || *s == '\n' || *s == '\r') *s = ' ';
}

void ra_page_record(const char* file, const char* listFile) {
	if (!client || !rc_client_is_game_loaded(client)) return;
	rc_client_user_game_summary_t sum;
	rc_client_get_user_game_summary(client, &sum);
	if (!sum.num_core_achievements) return;
	enum { NR = 5, NC = 3 };
	const rc_client_achievement_t* recent[NR] = { 0 };
	const rc_client_achievement_t* close[NC] = { 0 };
	rc_client_achievement_list_t* list =
	    rc_client_create_achievement_list(client, RC_CLIENT_ACHIEVEMENT_CATEGORY_CORE, RC_CLIENT_ACHIEVEMENT_LIST_GROUPING_LOCK_STATE);
	for (uint32_t i = 0; list && i < list->num_buckets; ++i) {
		for (uint32_t j = 0; j < list->buckets[i].num_achievements; ++j) {
			const rc_client_achievement_t* a = list->buckets[i].achievements[j];
			if (a->id >= WARNING_ID) continue;
			/* (each kept in order: the latest first, the furthest along first) */
			if (a->unlocked) {
				for (int k = 0; k < NR; ++k) {
					if (recent[k] && recent[k]->unlock_time >= a->unlock_time) continue;
					for (int m = NR - 1; m > k; --m) recent[m] = recent[m - 1];
					recent[k] = a;
					break;
				}
			} else if (a->measured_progress[0] && a->measured_percent > 0) {
				for (int k = 0; k < NC; ++k) {
					if (close[k] && close[k]->measured_percent >= a->measured_percent) continue;
					for (int m = NC - 1; m > k; --m) close[m] = close[m - 1];
					close[k] = a;
					break;
				}
			}
		}
	}
	char line[600], key[24], badge[1200];
	const char* header = "# written by RetroDS as the game closes: its play time, and its achievements for its page in the game list";
	snprintf(line, sizeof(line), "%u", sum.num_unlocked_achievements);
	kv_set(file, "achievements", line, header);
	snprintf(line, sizeof(line), "%u", sum.num_core_achievements);
	kv_set(file, "achievements_of", line, header);
	for (int k = 0; k < NR + NC; ++k) {
		bool cl = k >= NR;
		const rc_client_achievement_t* a = cl ? close[k - NR] : recent[k];
		snprintf(key, sizeof(key), "%s%d", cl ? "close" : "recent", (cl ? k - NR : k) + 1);
		line[0] = 0;
		if (a) {
			const char* url = cl ? a->badge_locked_url : a->badge_url;
			const char* base = url ? strrchr(url, '/') : NULL;
			badge_path(url, badge, sizeof(badge));
			if (!offline) snprintf(badge, sizeof(badge), "%s", base ? base + 1 : "none.png");
			if (cl) snprintf(line, sizeof(line), "%s | %d | %s | %s", badge, (int) (a->measured_percent + 0.5f), a->measured_progress, a->title);
			else snprintf(line, sizeof(line), "%s | %s", badge, a->title);
		}
		kv_set(file, key, line, header); /* (none: an empty line, so an older one doesn't stay) */
	}
	page_snapshot(listFile);
	if (list) rc_client_destroy_achievement_list(list);
	fprintf(stderr, "ra: the page's record: %u of %u, latest %s, closest %s\n", sum.num_unlocked_achievements, sum.num_core_achievements,
	        recent[0] ? recent[0]->title : "none", close[0] ? close[0]->title : "none");
}

/* the set an achievement is in: 0 and "" for the game's own, else the
 * subset's id and name (into name) */
static uint32_t ach_subset(uint32_t id, char* name, size_t n) {
	name[0] = 0;
	uint32_t found = 0;
	rc_client_achievement_list_t* list =
	    rc_client_create_achievement_list(client, RC_CLIENT_ACHIEVEMENT_CATEGORY_CORE, RC_CLIENT_ACHIEVEMENT_LIST_GROUPING_LOCK_STATE);
	for (uint32_t b = 0; list && b < list->num_buckets && !found; ++b)
		for (uint32_t j = 0; j < list->buckets[b].num_achievements; ++j)
			if (list->buckets[b].achievements[j]->id == id) found = list->buckets[b].subset_id;
	if (list) rc_client_destroy_achievement_list(list);
	/* (the game's own set is the first subset) */
	rc_client_subset_list_t* subs = rc_client_create_subset_list(client);
	bool core = !subs || !subs->num_subsets || subs->subsets[0]->id == found || !found;
	if (!core) {
		const rc_client_subset_t* sub = rc_client_get_subset_info(client, found);
		snprintf(name, n, "%s", sub && sub->title ? sub->title : "");
	}
	if (subs) rc_client_destroy_subset_list(subs);
	return core ? 0 : found;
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
	popup_add(POP_GAME, NULL, 0, g ? g->title : "", desc, 0, g ? g->badge_url : NULL);
}

/* a set completed: the game's own (subsetId 0), or a subset, by its name */
static void done_popup(uint32_t subsetId) {
	if (!client || !gameLoaded) return;
	const rc_client_game_t* g = rc_client_get_game_info(client);
	rc_client_user_game_summary_t sum;
	const rc_client_subset_t* sub = subsetId ? rc_client_get_subset_info(client, subsetId) : NULL;
	if (sub) rc_client_get_user_subset_summary(client, subsetId, &sum);
	else rc_client_get_user_game_summary(client, &sum);
	char desc[160];
	snprintf(desc, sizeof(desc), tr("All %u achievements unlocked"), sum.num_core_achievements);
	popup_add(POP_DONE, sub ? sub->title : NULL, sub ? subsetId : 0, sub && sub->title ? sub->title : g ? g->title : "", desc, 0, g ? g->badge_url : NULL);
}

static void unlock_popup(const rc_client_achievement_t* a) {
	char set[96];
	uint32_t sid = ach_subset(a->id, set, sizeof(set));
	popup_add(POP_UNLOCK, set, sid, a->title, a->description, (int) a->points, a->badge_url);
	if (nPopups) popups[nPopups - 1].rarity = a->rarity;
}

static void begin_load(void) {
	if (!gameHash[0]) {
		note("Couldn't load the achievements", "RetroDS couldn't read the game's file");
		return;
	}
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
		done_popup(0);
		break;
	case RC_CLIENT_EVENT_SUBSET_COMPLETED:
		done_popup(ev->subset ? ev->subset->id : 0);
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
	snprintf(path, sizeof(path), "%s/login.cfg", loginDir);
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
	art_folder("retroachievements", badges, sizeof(badges));
#ifndef __ANDROID__
	mkdirs(loginDir); /* (login.cfg's; Android keeps it in the app's own storage) */
#endif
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
	snprintf(loginDir, sizeof(loginDir), "%s/ra", cfg->stateDir);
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
	snprintf(path, sizeof(path), "%s/login.cfg", loginDir);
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
	pendingProgress[0] = discHash[0] = 0;
	nPopups = 0;
	page_reset();
	snprintf(listStatus, sizeof(listStatus), tr("Loading the achievements..."));
	if (ra_game_hash(e, romPath, gameHash)) fprintf(stderr, "ra: game hash %s\n", gameHash);
	else fprintf(stderr, "ra: can't read the game for its hash\n");
	if (loginState == LOGIN_OK) begin_load();
	else if (loginState == LOGIN_FAILED && !loginRejected) start_login();
}

void ra_disc_in(const char* path) {
	if (!client || !emu) return;
	if (!ra_game_hash(emu, path, discHash)) fprintf(stderr, "ra: can't read the disc for its hash\n");
	tell_disc();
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

void ra_game_end(void) {
	if (!client) return;
	ra_page_close();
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

/* ------------------------------------------------------------ the achievements page
 *
 * The pause menu's Achievements (#84; docs/MENUS.md). Look and Feel's
 * Achievements page setting (ra_page) picks List (rows; with two screens
 * the selected one large on the second, with the set's latest unlocks) or
 * Grid (the badges; the second screen shows the set). game.c draws the
 * header (Back, then All / Unlocked / Locked between L1 and R1) and passes
 * the buttons and fingers on. A game with subsets has a chip per set (L2 /
 * R2). The set, filter, sort and each set's selection are kept until the
 * game closes. Not signed in: says so, with Open Integrations (which closes
 * the game, asking first: Integrations is the game list's Settings). */
typedef struct {
	const rc_client_achievement_t* a;
	SDL_Texture* tex[2];
	int texW, texH;
	bool texTried;
	char path[1200];
} PItem;

#define MAX_SETS 8
typedef struct {
	uint32_t id; /* the subset's id; the game's own set first */
	char title[96];
	PItem* items;
	int n, unlocked;
} PSet;

static rc_client_achievement_list_t* pList;
static PSet pSets[MAX_SETS];
static int nPSets;
static bool pOpen;
/* kept until the game closes (ra_game_start) */
static int pSet, pFilter, pSort;
static uint32_t pSelId[MAX_SETS];
/* the view: the set's items after the filter and sort */
static int* pView;
static int nView, pSel;
static Scroll pScroll = { .name = "the achievements" };
static bool pFresh;      /* just opened: the selected one shown at once, not glided to */
static bool pEnsure;     /* bring the selected one into view at the next draw */
static bool pCard;       /* the selected one as a card over the page */
static bool pAsk;        /* Open Integrations asked first (amber) */
static int pGridCols = 1; /* the grid's columns as last drawn (the D-pad's Up and Down) */
static bool pDown;
static SDL_Texture* gameTex[2];
static int gameW, gameH;
static bool gameTried;
/* a kept set's achievements, as rc_client's own records, and their words (pStored) */
static rc_client_achievement_t* sAch;
static char** sWords;
static int nSWords;
static char sGame[160], sGameBadge[1200];

static void pitem_free(PItem* it) {
	ui_free_image(it->tex);
}

static void page_free(void) {
	for (int s = 0; s < nPSets; ++s) {
		for (int i = 0; i < pSets[s].n; ++i) pitem_free(&pSets[s].items[i]);
		free(pSets[s].items);
	}
	memset(pSets, 0, sizeof(pSets));
	nPSets = 0;
	free(pView);
	pView = NULL;
	nView = 0;
	if (pList) rc_client_destroy_achievement_list(pList);
	pList = NULL;
	ui_free_image(gameTex);
	gameTried = false;
	for (int i = 0; i < nSWords; ++i) free(sWords[i]);
	free(sWords), free(sAch);
	sWords = NULL, sAch = NULL, nSWords = 0;
	pStored = false;
}

/* the page has a set to show: the loaded game's, or one kept from its last close */
static bool have_set(void) {
	return pStored || (client && gameLoaded);
}

static int cmp_set(const void* x, const void* y) {
	const PItem *a = x, *b = y;
	return a->a < b->a ? -1 : a->a > b->a; /* (rc_client keeps a set's achievements in one array, in the set's order) */
}

static const PSet* cur_set(void) {
	return nPSets ? &pSets[SDL_clamp(pSet, 0, nPSets - 1)] : NULL;
}
static PItem* view_item(int i) {
	const PSet* s = cur_set();
	return s && i >= 0 && i < nView ? &s->items[pView[i]] : NULL;
}

/* the view rebuilt (a set, filter or sort chosen), the selection kept by id */
static void view_build(void) {
	free(pView);
	pView = NULL;
	nView = pSel = 0;
	const PSet* s = cur_set();
	if (!s || !s->n) return;
	pView = malloc(sizeof(int) * (size_t) s->n);
	for (int i = 0; i < s->n; ++i) {
		bool u = s->items[i].a->unlocked;
		if ((pFilter == 1 && !u) || (pFilter == 2 && u)) continue;
		pView[nView++] = i;
	}
	/* (insertion sort: stable, and sets are small) */
	for (int i = 1; i < nView; ++i) {
		int v = pView[i], j = i;
		while (j > 0) {
			const rc_client_achievement_t *a = s->items[v].a, *b = s->items[pView[j - 1]].a;
			bool before = false;
			if (pSort == 1) before = (a->unlocked && !b->unlocked) || (a->unlocked && b->unlocked && a->unlock_time > b->unlock_time);
			else if (pSort == 2) before = a->points > b->points;
			if (!before) break;
			pView[j] = pView[j - 1];
			--j;
		}
		pView[j] = v;
	}
	for (int i = 0; i < nView; ++i)
		if (s->items[pView[i]].a->id == pSelId[pSet]) pSel = i;
	pEnsure = true;
	static const char* const filters[] = { "all", "unlocked", "locked" }, *const sorts[] = { "set", "recent", "points" };
	fprintf(stderr, "ra: page: set %d of %d (%s), %s, sorted by %s: %d shown, %u selected\n", pSet + 1, nPSets, s->title, filters[pFilter],
	        sorts[pSort], nView, nView ? s->items[pView[pSel]].a->id : 0);
}

static void sel_set(int i) {
	if (!nView) return;
	pSel = SDL_clamp(i, 0, nView - 1);
	pSelId[pSet] = view_item(pSel)->a->id;
	fprintf(stderr, "ra: page: %u selected\n", pSelId[pSet]);
	pEnsure = true;
	pAsk = false;
}

/* a bucket of the game's own set, or which subset (its index in pSets) */
static int set_index(uint32_t subsetId) {
	for (int s = 0; s < nPSets; ++s)
		if (pSets[s].id == subsetId) return s;
	return -1;
}

bool ra_enabled(void) {
	return client != NULL;
}

static bool page_build(void);

void ra_page_open(void) {
	page_free();
	pOpen = true;
	pCard = pAsk = pDown = false;
	scroll_set(&pScroll, 0), pFresh = true;
	if (!client || !gameLoaded || !page_build()) return;
	/* (tests: RETRODS_ACH_SET, _FILTER, _SORT and _SEL stand for what the player chose) */
	const char* e;
	if ((e = getenv("RETRODS_ACH_SET"))) pSet = SDL_clamp(atoi(e), 0, nPSets - 1);
	if ((e = getenv("RETRODS_ACH_FILTER"))) pFilter = !strcmp(e, "unlocked") ? 1 : !strcmp(e, "locked") ? 2 : 0;
	if ((e = getenv("RETRODS_ACH_SORT"))) pSort = !strcmp(e, "recent") ? 1 : !strcmp(e, "points") ? 2 : 0;
	if ((e = getenv("RETRODS_ACH_SEL"))) pSelId[pSet] = (uint32_t) strtoul(e, NULL, 10);
	view_build();
}

/* the loaded game's sets and their achievements, in the sets' order (false: none) */
static bool page_build(void) {
	/* the sets, the game's own first */
	rc_client_subset_list_t* subs = rc_client_create_subset_list(client);
	for (uint32_t i = 0; subs && i < subs->num_subsets && nPSets < MAX_SETS; ++i) {
		PSet* s = &pSets[nPSets++];
		s->id = subs->subsets[i]->id;
		snprintf(s->title, sizeof(s->title), "%s", subs->subsets[i]->title ? subs->subsets[i]->title : "");
	}
	if (subs) rc_client_destroy_subset_list(subs);
	pList = rc_client_create_achievement_list(client, RC_CLIENT_ACHIEVEMENT_CATEGORY_CORE, RC_CLIENT_ACHIEVEMENT_LIST_GROUPING_LOCK_STATE);
	if (!pList) return false;
	if (!nPSets) { /* (no subset list: one set) */
		nPSets = 1;
		const rc_client_game_t* g = rc_client_get_game_info(client);
		snprintf(pSets[0].title, sizeof(pSets[0].title), "%s", g && g->title ? g->title : "");
	}
	for (int pass = 0; pass < 2; ++pass) {
		for (uint32_t b = 0; b < pList->num_buckets; ++b) {
			const rc_client_achievement_bucket_t* bk = &pList->buckets[b];
			int si = nPSets == 1 ? 0 : set_index(bk->subset_id);
			if (si < 0) si = 0;
			PSet* s = &pSets[si];
			for (uint32_t j = 0; j < bk->num_achievements; ++j) {
				const rc_client_achievement_t* a = bk->achievements[j];
				if (a->id >= WARNING_ID) continue;
				if (!pass) {
					++s->n; /* (counted first) */
					continue;
				}
				PItem* it = &s->items[s->unlocked++]; /* (unlocked used as the fill count here, recounted below) */
				memset(it, 0, sizeof(*it));
				it->a = a;
				const char* url = a->unlocked ? a->badge_url : a->badge_locked_url;
				if (url && *url) {
					badge_path(url, it->path, sizeof(it->path));
					fetch_badge(url, false);
				}
			}
		}
		if (!pass)
			for (int s = 0; s < nPSets; ++s) pSets[s].items = calloc((size_t) SDL_max(1, pSets[s].n), sizeof(PItem)), pSets[s].unlocked = 0;
	}
	for (int s = 0; s < nPSets; ++s) {
		qsort(pSets[s].items, (size_t) pSets[s].n, sizeof(PItem), cmp_set);
		pSets[s].unlocked = 0;
		for (int i = 0; i < pSets[s].n; ++i) pSets[s].unlocked += pSets[s].items[i].a->unlocked;
	}
	/* (sets with nothing in them left out: a subset of leaderboards only) */
	int k = 0;
	for (int s = 0; s < nPSets; ++s) {
		if (!pSets[s].n && s) {
			free(pSets[s].items);
			continue;
		}
		pSets[k++] = pSets[s];
	}
	nPSets = k;
	pSet = SDL_clamp(pSet, 0, nPSets - 1);
	return true;
}

/* ---- The set kept as a game closes, and the page on it (#170). A game's page in the game list
 * opens this same achievements page with no game running: no server is asked, and none is told
 * the game is being played. The file, tabs between its fields, a line each:
 *   game  title  badge
 *   set   id     title
 *   a     set    id  unlocked  when  percent  progress  points  rarity  badge  title  description
 * the achievements in their sets' order, each with the badge of the state it's in (its file's
 * name in ra/badges, or its whole path in a test's offline set). */
static void page_snapshot(const char* file) {
	if (pOpen || !client || !gameLoaded) return; /* (a page open now keeps its own: the file stays as it was) */
	page_free();
	if (!page_build()) return;
	FILE* f = fopen(file, "w");
	if (f) {
		const rc_client_game_t* g = rc_client_get_game_info(client);
		char words[2][400], badge[1200];
		fprintf(f, "# written by RetroDS as the game closes: its achievements as they stood, for its page in the game list\n");
		badge_path(g ? g->badge_url : NULL, badge, sizeof(badge));
		snprintf(words[0], sizeof(words[0]), "%s", g && g->title ? g->title : "");
		tabless(words[0]);
		fprintf(f, "game\t%s\t%s\n", words[0], offline ? badge : strrchr(badge, '/') ? strrchr(badge, '/') + 1 : badge);
		for (int si = 0; si < nPSets; ++si) {
			snprintf(words[0], sizeof(words[0]), "%s", pSets[si].title);
			tabless(words[0]);
			fprintf(f, "set\t%u\t%s\n", pSets[si].id, words[0]);
		}
		for (int si = 0; si < nPSets; ++si) {
			for (int i = 0; i < pSets[si].n; ++i) {
				const PItem* it = &pSets[si].items[i];
				const rc_client_achievement_t* a = it->a;
				snprintf(words[0], sizeof(words[0]), "%s", a->title ? a->title : "");
				snprintf(words[1], sizeof(words[1]), "%s", a->description ? a->description : "");
				tabless(words[0]), tabless(words[1]);
				const char* b = offline ? it->path : strrchr(it->path, '/') ? strrchr(it->path, '/') + 1 : it->path;
				fprintf(f, "a\t%d\t%u\t%d\t%lld\t%.2f\t%s\t%u\t%.2f\t%s\t%s\t%s\n", si, a->id, a->unlocked ? 1 : 0, (long long) a->unlock_time, a->measured_percent,
				        a->measured_progress, (unsigned) a->points, a->rarity, b, words[0], words[1]);
			}
		}
		fclose(f);
	}
	page_free();
}

static char* word_kept(const char* w) {
	char** grown = realloc(sWords, sizeof(char*) * (size_t) (nSWords + 1));
	char* c = grown ? strdup(w) : NULL;
	if (grown) sWords = grown;
	if (c) sWords[nSWords++] = c;
	return c;
}
static void kept_badge(char* out, size_t n, const char* b) {
	if (b[0] == '/') snprintf(out, n, "%s", b);
	else if (b[0]) art_badge(b, out, n);
	else out[0] = 0;
}

bool ra_page_open_stored(const char* file) {
	page_free();
	page_reset(); /* (another game's set: its own set, filter, sort and selection) */
	pOpen = false;
	pCard = pAsk = pDown = false;
	scroll_set(&pScroll, 0), pFresh = true;
	FILE* f = fopen(file, "r");
	if (!f) return false;
	/* (counted first: the achievements are one array, the sets' items point into it) */
	char line[2400];
	int nA = 0, count[MAX_SETS] = { 0 };
	while (fgets(line, sizeof(line), f)) {
		if (!strncmp(line, "a\t", 2) && atoi(line + 2) >= 0 && atoi(line + 2) < MAX_SETS) ++nA, ++count[atoi(line + 2)];
	}
	rewind(f);
	sAch = calloc((size_t) SDL_max(1, nA), sizeof(*sAch));
	sGame[0] = sGameBadge[0] = 0;
	int at = 0;
	while (sAch && fgets(line, sizeof(line), f)) {
		line[strcspn(line, "\r\n")] = 0;
		char* fld[12];
		int nf = 0;
		for (char* c = line; nf < 12; ++c) {
			fld[nf++] = c;
			c = strchr(c, '\t');
			if (!c) break;
			*c = 0;
		}
		if (!strcmp(fld[0], "game") && nf >= 3) {
			snprintf(sGame, sizeof(sGame), "%s", fld[1]);
			kept_badge(sGameBadge, sizeof(sGameBadge), fld[2]);
		} else if (!strcmp(fld[0], "set") && nf >= 3 && nPSets < MAX_SETS) {
			PSet* st = &pSets[nPSets];
			st->id = (uint32_t) strtoul(fld[1], NULL, 10);
			snprintf(st->title, sizeof(st->title), "%s", fld[2]);
			st->items = calloc((size_t) SDL_max(1, count[nPSets]), sizeof(PItem));
			st->n = st->unlocked = 0;
			++nPSets;
		} else if (!strcmp(fld[0], "a") && nf >= 12 && at < nA) {
			int si = atoi(fld[1]);
			if (si < 0 || si >= nPSets || !pSets[si].items || pSets[si].n >= count[si]) continue;
			rc_client_achievement_t* a = &sAch[at++];
			a->id = (uint32_t) strtoul(fld[2], NULL, 10);
			a->unlocked = atoi(fld[3]) ? RC_CLIENT_ACHIEVEMENT_UNLOCKED_SOFTCORE : RC_CLIENT_ACHIEVEMENT_UNLOCKED_NONE;
			a->unlock_time = (time_t) atoll(fld[4]);
			a->measured_percent = (float) atof(fld[5]);
			snprintf(a->measured_progress, sizeof(a->measured_progress), "%s", fld[6]);
			a->points = (uint32_t) strtoul(fld[7], NULL, 10);
			a->rarity = (float) atof(fld[8]);
			a->title = word_kept(fld[10]), a->description = word_kept(fld[11]);
			if (!a->title) a->title = "";
			if (!a->description) a->description = "";
			PItem* it = &pSets[si].items[pSets[si].n++];
			it->a = a;
			kept_badge(it->path, sizeof(it->path), fld[9]);
			pSets[si].unlocked += a->unlocked ? 1 : 0;
		}
	}
	fclose(f);
	if (!nPSets || !at) {
		page_free();
		return false;
	}
	pStored = pOpen = true;
	fprintf(stderr, "ra: page: the set kept for %s (%d achievement(s), %d set(s)), no game loaded\n", sGame, at, nPSets);
	view_build();
	return true;
}

static bool stored_progress(uint32_t setId, unsigned* got, unsigned* of, unsigned* pts, unsigned* ptsOf) {
	const PSet* st = &pSets[0];
	for (int i = 0; i < nPSets; ++i)
		if (setId && pSets[i].id == setId) st = &pSets[i];
	if (!nPSets || !st->n) return false;
	*got = (unsigned) st->unlocked, *of = (unsigned) st->n, *pts = *ptsOf = 0;
	for (int i = 0; i < st->n; ++i) {
		*ptsOf += st->items[i].a->points;
		if (st->items[i].a->unlocked) *pts += st->items[i].a->points;
	}
	return true;
}

/* ---- The page's header (Back, then All / Unlocked / Locked between the L1 and R1 keys, or the
 * title with no list to filter): the pause menu's, drawn here so a game's page in the game list
 * shows the very same one. g: the pause menu's own numbers (its MenuGeom), or ra_page_head's. */
RaHead ra_page_head(int scr) {
	/* (the pause menu's layout for a menu with a full page of rows: pause_menu.c's menu_geom) */
	SDL_Rect r = screens[scr].rect;
	float px = ui_px(scr);
	RaHead g;
	g.margin = px * 4;
	g.w = r.w - g.margin * 2;
	g.h = (int) ((r.h - g.margin * 2) / (1.0 + 0.4 + 9 + 0.2 * 8 + 0.7));
	g.gap = g.h / 5;
	g.tabY = g.margin;
	g.top = g.tabY + g.h + g.h * 2 / 5;
	g.pad = g.h / 3;
	g.rad = SDL_max(2, g.h / 5);
	g.cap = g.h * 2 / 5;
	g.prompt = g.h * 9 / 10;
	return g;
}
SDL_Rect ra_page_head_area(int scr, const RaHead* g) {
	return (SDL_Rect) { g->margin, g->top, g->w, screens[scr].rect.h - g->top - g->margin };
}
/* its boxes: 0 Back, 1 to 3 the filters (between the L1 / R1 prompts) */
SDL_Rect ra_page_head_box(const RaHead* g, int i) {
	SDL_Rect b = { g->margin, g->tabY, g->w / 5, g->h };
	if (!i) return b;
	int x0 = b.x + b.w + g->gap * 2 + g->prompt, x1 = g->margin + g->w - g->prompt - g->gap;
	int w = (x1 - x0 - g->gap * 2) / 3;
	return (SDL_Rect) { x0 + (i - 1) * (w + g->gap), b.y, w, b.h };
}
void ra_page_head_draw(int scr, const RaHead* g, SDL_Texture* const* l1, SDL_Texture* const* r1, int kw, int kh) {
	static const SDL_Color text = { 236, 236, 244, 255 };
	SDL_Rect b = ra_page_head_box(g, 0);
	ui_key(scr, b, g->rad, KEY_PLAIN);
	ui_label(scr, b.x + b.w / 2, b.y + b.h / 2, g->cap, tr("Back"), text);
	char labels[3][48];
	int cur = ra_page_tabs(labels);
	if (cur < 0) {
		SDL_Rect t = { b.x + b.w + g->gap, b.y, g->margin + g->w - (b.x + b.w + g->gap), b.h };
		ui_key(scr, t, g->rad, KEY_LIT);
		ui_label(scr, t.x + t.w / 2, t.y + t.h / 2, g->cap, tr("Achievements"), ui_ink_on(ui_key_mid(KEY_LIT)));
		return;
	}
	int gw = g->prompt, gh = gw * 16 / 25;
	SDL_Rect t0 = ra_page_head_box(g, 1), t2 = ra_page_head_box(g, 3);
	SDL_Rect g0 = { t0.x - g->gap - gw, b.y + (b.h - gh) / 2, gw, gh }, g1 = { t2.x + t2.w + g->gap, b.y + (b.h - gh) / 2, gw, gh };
	if (l1 && r1 && (l1[0] || l1[1])) {
		ui_image(scr, l1, kw, kh, "stretch", &g0);
		ui_image(scr, r1, kw, kh, "stretch", &g1);
	}
	for (int t = 0; t < 3; ++t) {
		SDL_Rect k = ra_page_head_box(g, t + 1);
		ui_key(scr, k, g->rad, t == cur ? KEY_LIT : KEY_PLAIN);
		int c2 = g->cap * 4 / 5;
		while (c2 > 4 && ui_font_width(TF_BOLD, c2, labels[t]) > k.w - g->pad) --c2;
		ui_font_text(scr, TF_BOLD, k.x + k.w / 2, k.y + k.h / 2, c2, labels[t], t == cur ? ui_ink_on(ui_key_mid(KEY_LIT)) : text, 0);
	}
}

void ra_page_close(void) {
	page_free();
	pOpen = false;
	pCard = pAsk = false;
}

/* the page's state back to its start (a new game) */
static void page_reset(void) {
	pSet = pFilter = pSort = 0;
	memset(pSelId, 0, sizeof(pSelId));
}

static bool grid_view(void) {
	return cfg && !strcmp(cfg->raPage, "grid");
}

int ra_page_tabs(char labels[3][48]) {
	const PSet* s = cur_set();
	if (!have_set() || !s) return -1;
	snprintf(labels[0], 48, tr("All %d"), s->n);
	snprintf(labels[1], 48, tr("Unlocked %d"), s->unlocked);
	snprintf(labels[2], 48, tr("Locked %d"), s->n - s->unlocked);
	return pFilter;
}

void ra_page_filter(int f) {
	if (f == pFilter || f < 0 || f > 2) return;
	pFilter = f;
	pCard = pAsk = false;
	view_build();
}

static void item_tex(PItem* it) {
	if (!it->texTried && it->path[0] && file_exists(it->path)) {
		it->texTried = true;
		ui_load_image(it->path, it->tex, &it->texW, &it->texH, false); /* (pixel art: sharp when large) */
	}
}

static void item_badge(int s, PItem* it, SDL_Rect r, bool dimLocked) {
	item_tex(it);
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

/* the set's id for rc_client's summaries: 0 for the game's own */
static uint32_t cur_set_id(void) {
	return pSet > 0 && nPSets > 1 ? pSets[pSet].id : 0;
}

/* The page's places, from its area: the sets' chips, the summary line,
 * the sort key, then the rows or the badges (and Grid's detail bar). */
typedef struct {
	float px;
	SDL_Rect chips, sum, sort, list, detail;
	int rowH, cell, gap, cols;
} PageGeom;

static PageGeom page_geom(int s, SDL_Rect a) {
	PageGeom g;
	float px = g.px = ui_px(s);
	int y = a.y;
	g.chips = (SDL_Rect) { a.x, y, a.w, nPSets > 1 ? (int) (px * 11) : 0 };
	if (nPSets > 1) y += px * 14;
	g.sum = (SDL_Rect) { a.x, y, a.w, (int) (px * 12) };
	int yw = px * 12;
	g.sort = (SDL_Rect) { a.x + a.w - px * 2 - yw, y + (int) (px * 4) - (int) (px * 9) / 2, yw, (int) (px * 9) };
	y += px * 15;
	g.rowH = px * 19;
	g.gap = px * 3;
	g.detail = (SDL_Rect) { 0, 0, 0, 0 };
	if (grid_view()) {
		int detH = px * 30;
		g.detail = (SDL_Rect) { a.x, a.y + a.h - detH, a.w, detH };
		g.list = (SDL_Rect) { a.x + px * 2, y, a.w - px * 6, g.detail.y - px * 4 - y };
		g.cell = px * 22;
		g.cols = SDL_max(1, (g.list.w + g.gap) / (g.cell + g.gap));
		g.cell = (g.list.w + g.gap) / g.cols - g.gap;
	} else {
		g.list = (SDL_Rect) { a.x, y, a.w - px * 4, a.y + a.h - y };
		g.cell = g.cols = 0;
	}
	return g;
}

/* how tall the rows or badges are in all, and where item i is (list-local y) */
static int content_h(const PageGeom* g) {
	if (g->cols) return ((nView + g->cols - 1) / g->cols) * (g->cell + g->gap);
	return nView * g->rowH;
}
static SDL_Rect item_rect(const PageGeom* g, int i) {
	if (g->cols) {
		int x0 = g->list.x + (g->list.w - (g->cols * (g->cell + g->gap) - g->gap)) / 2;
		return (SDL_Rect) { x0 + (i % g->cols) * (g->cell + g->gap), g->list.y + (i / g->cols) * (g->cell + g->gap) - scroll_at(&pScroll), g->cell, g->cell };
	}
	return (SDL_Rect) { g->list.x, g->list.y + i * g->rowH - scroll_at(&pScroll), g->list.w, g->rowH - (int) g->px };
}
static void scroll_to_sel(const PageGeom* g) {
	int top = g->cols ? pSel / g->cols * (g->cell + g->gap) : pSel * g->rowH, h = g->cols ? g->cell : g->rowH;
	scroll_show(&pScroll, (float) top, (float) (top + h));
	if (pFresh) scroll_set(&pScroll, scroll_target(&pScroll));
}

static void draw_scrollbar(int s, const PageGeom* g) {
	if (content_h(g) <= g->list.h) return;
	SDL_Rect track = { g->list.x + g->list.w + (int) (g->px * 2), g->list.y, SDL_max(2, (int) g->px), g->list.h };
	ui_fill_round(s, scroll_thumb(&pScroll, track, (int) (g->px * 6)), th_dim(), g->px / 2);
}

/* small text keys for buttons the prompts' art doesn't have (L2, R2, Y) */
static void button_key(int s, SDL_Rect k, const char* label) {
	ui_key(s, k, k.h / 2, KEY_FLAT);
	ui_font_text(s, TF_BOLD, k.x + k.w / 2, k.y + k.h / 2, k.h * 45 / 100, label, th_ink(), 0);
}

static SDL_Rect chip_rect(const PageGeom* g, int i) {
	float px = g->px;
	int kw = px * 11, x0 = g->chips.x + kw + px * 3, w = g->chips.w - (kw + px * 3) * 2;
	int cw = (w - (int) (px * 3) * (nPSets - 1)) / nPSets;
	return (SDL_Rect) { x0 + i * (cw + (int) (px * 3)), g->chips.y, cw, g->chips.h };
}

static void draw_chips(int s, const PageGeom* g) {
	if (nPSets < 2) return;
	float px = g->px;
	int kw = px * 11, kh = g->chips.h * 3 / 4;
	button_key(s, (SDL_Rect) { g->chips.x, g->chips.y + (g->chips.h - kh) / 2, kw, kh }, "L2");
	button_key(s, (SDL_Rect) { g->chips.x + g->chips.w - kw, g->chips.y + (g->chips.h - kh) / 2, kw, kh }, "R2");
	for (int i = 0; i < nPSets; ++i) {
		SDL_Rect r = chip_rect(g, i);
		bool on = i == pSet;
		ui_key(s, r, r.h / 2, on ? KEY_LIT : KEY_PLAIN);
		char line[160], lab[160];
		snprintf(lab, sizeof(lab), tr("%s %d of %d"), pSets[i].title, pSets[i].unlocked, pSets[i].n);
		int cap = px * 4;
		fit(line, sizeof(line), TF_BOLD, cap, lab, r.w - px * 6);
		ui_font_text(s, TF_BOLD, r.x + r.w / 2, r.y + r.h / 2, cap, line, on ? ui_ink_on(ui_key_mid(KEY_LIT)) : th_ink(), 0);
	}
}

static const char* const sortNames[] = { N_("Set order"), N_("Recently unlocked"), N_("Most points") };

static void draw_summary(int s, const PageGeom* g) {
	float px = g->px;
	unsigned got, of, pts, ptsOf;
	set_progress(cur_set_id(), &got, &of, &pts, &ptsOf);
	char line[300];
	int cap = px * 4, cy = g->sum.y + px * 4;
	snprintf(line, sizeof(line), tr("%u of %u unlocked \xC2\xB7 %u of %u points"), got, of, pts, ptsOf);
	ui_font_text(s, TF_BODY, g->sum.x + px * 2, cy, cap, line, th_dim(), -1);
	button_key(s, g->sort, "Y");
	snprintf(line, sizeof(line), tr("Sort: %s"), tr(sortNames[pSort]));
	ui_font_text(s, TF_BODY, g->sort.x - px * 3, cy, cap, line, th_dim(), 1);
	progress_bar(s, (SDL_Rect) { g->sum.x + px * 2, g->sum.y + px * 10, g->sum.w - px * 4, SDL_max(3, (int) (px * 1.2f)) }, (float) got / of);
}

/* List: the badge, the title, the description, the points; the selected row a key of the accent */
static void draw_rows(int s, const PageGeom* g) {
	float px = g->px;
	SDL_Rect sr = screens[s].rect;
	SDL_Rect clip = { sr.x + g->list.x, sr.y + g->list.y, g->list.w + (int) (px * 4), g->list.h };
	ui_clip(s, &clip);
	char line[300];
	int bs = px * 14;
	for (int i = 0; i < nView; ++i) {
		SDL_Rect row = item_rect(g, i);
		if (row.y + row.h < g->list.y || row.y > g->list.y + g->list.h) continue;
		PItem* it = view_item(i);
		bool sel = i == pSel;
		if (sel) ui_key(s, row, row.h / 2, KEY_SEL);
		else if (i) ui_group_line(s, row.x + px * 6, row.y - px / 2, row.w - px * 12);
		int bx = row.x + px * 5, by = row.y + (row.h - bs) / 2;
		item_badge(s, it, (SDL_Rect) { bx, by, bs, bs }, false);
		int tx = bx + bs + px * 4, rw = px * 24, tw = row.x + row.w - rw - tx;
		SDL_Color ink = sel ? WHITE : th_ink(), dim = sel ? (SDL_Color) { 255, 255, 255, 215 } : th_dim();
		fit(line, sizeof(line), TF_BOLD, px * 4, it->a->title, tw);
		ui_font_text(s, TF_BOLD, tx, row.y + row.h * 36 / 100, px * 4, line, it->a->unlocked || sel ? ink : dim, -1);
		fit(line, sizeof(line), TF_BODY, px * 3, it->a->description, tw);
		ui_font_text(s, TF_BODY, tx, row.y + row.h * 70 / 100, px * 3, line, dim, -1);
		int rx = row.x + row.w - px * 7;
		snprintf(line, sizeof(line), "%u", it->a->points);
		ui_font_text(s, TF_BOLD, rx, row.y + row.h * 36 / 100, px * 5, line, ink, 1);
		const char* sub = it->a->unlocked ? tr("Unlocked") : it->a->measured_progress[0] ? it->a->measured_progress : it->a->points == 1 ? tr("point") : tr("points");
		ui_font_text(s, TF_BODY, rx, row.y + row.h * 72 / 100, px * 3, sub, sel ? dim : it->a->unlocked ? th_accent_text() : dim, 1);
	}
	ui_clip(s, NULL);
	draw_scrollbar(s, g);
}

/* Grid: the badges, the locked ones in their locked art, the selected one
 * in a key of the accent, its detail in a bar along the bottom */
static void draw_grid(int s, const PageGeom* g) {
	float px = g->px;
	SDL_Rect sr = screens[s].rect;
	int e = px * 2;
	SDL_Rect clip = { sr.x + g->list.x - e, sr.y + g->list.y - e, g->list.w + e * 2 + (int) (px * 4), g->list.h + e * 2 };
	ui_clip(s, &clip);
	for (int i = 0; i < nView; ++i) {
		SDL_Rect b = item_rect(g, i);
		if (b.y + b.h < g->list.y - e || b.y > g->list.y + g->list.h + e) continue;
		if (i == pSel) ui_key(s, (SDL_Rect) { b.x - e, b.y - e, b.w + e * 2, b.h + e * 2 }, px * 3, KEY_SEL);
		item_badge(s, view_item(i), b, true);
	}
	ui_clip(s, NULL);
	draw_scrollbar(s, g);
	PItem* it = view_item(pSel);
	if (!it) return;
	SDL_Rect d = g->detail;
	ui_key(s, d, px * 4, KEY_FLAT);
	int bs = d.h - px * 10;
	item_badge(s, it, (SDL_Rect) { d.x + px * 5, d.y + px * 5, bs, bs }, false);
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

/* the set's five latest unlocks, newest first, under "Recently unlocked" */
static void draw_recent(int o, SDL_Rect r, float px) {
	ui_font_text(o, TF_BOLD, r.x, r.y + px * 2, px * 4, tr("Recently unlocked"), th_accent_text(), -1);
	const PSet* set = cur_set();
	PItem* last[5];
	int n = 0;
	for (int k = 0; set && k < 5; ++k) {
		PItem* best = NULL;
		for (int i = 0; i < set->n; ++i) {
			PItem* it = &set->items[i];
			bool used = false;
			for (int j = 0; j < n; ++j) used |= last[j] == it;
			if (!it->a->unlocked || used) continue;
			if (!best || it->a->unlock_time > best->a->unlock_time) best = it;
		}
		if (!best) break;
		last[n++] = best;
	}
	int y = r.y + px * 8;
	if (!n) {
		ui_font_text(o, TF_BODY, r.x, y + px * 4, px * 4, tr("None yet in this set"), th_dim(), -1);
		return;
	}
	int cw = r.w / 5, bs = SDL_min(cw - px * 8, r.y + r.h - y - px * 10);
	for (int k = 0; k < n; ++k) {
		int cx = r.x + k * cw + cw / 2;
		/* (each its unlocked picture: the set's items have the picture of their state, unlocked here) */
		item_badge(o, last[k], (SDL_Rect) { cx - bs / 2, y, bs, bs }, false);
		char line[200];
		fit(line, sizeof(line), TF_BOLD, px * 3, last[k]->a->title, cw - px * 4);
		ui_font_text(o, TF_BOLD, cx, y + bs + px * 5, px * 3, line, th_ink(), 0);
	}
}

/* the selected one large in r: its badge, whether unlocked, title,
 * description, points, when or how far, how many players have it */
static void draw_detail(int s, SDL_Rect p, PItem* it, float px, int bottomRoom) {
	int bs = SDL_min((p.h - bottomRoom) * 60 / 100, p.w / 4);
	SDL_Rect b = { p.x + px * 10, p.y + px * 12, bs, bs };
	int e = SDL_max(2, bs / 40);
	if (it->a->unlocked) ui_fill_round(s, (SDL_Rect) { b.x - e, b.y - e, b.w + e * 2, b.h + e * 2 }, ui_accent_color(AC_SEL_RING), e * 3);
	item_badge(s, it, b, false);
	int tx = b.x + bs + px * 12, tw = p.x + p.w - px * 10 - tx;
	char line[300];
	int y = b.y + px * 4;
	ui_font_text(s, TF_BOLD, tx, y, px * 4, it->a->unlocked ? tr("Unlocked") : tr("Locked"), th_accent_text(), -1);
	y += px * 12;
	y += wrap2(s, TF_BOLD, tx, y, px * 7, it->a->title, tw, th_ink(), px * 13) * px * 13;
	y = ui_font_wrap(s, TF_BODY, tx, y - px * 2, tw, px * 4, it->a->description, th_dim());
	y += px * 6;
	snprintf(line, sizeof(line), it->a->points == 1 ? tr("%u point") : tr("%u points"), it->a->points);
	int kh = px * 11, kw = ui_font_width(TF_BOLD, px * 4, line) + px * 10;
	ui_key(s, (SDL_Rect) { tx, y, kw, kh }, kh / 2, KEY_SEL);
	ui_font_text(s, TF_BOLD, tx + kw / 2, y + kh / 2, px * 4, line, WHITE, 0);
	if (it->a->unlocked) date_of(it->a->unlock_time, line, sizeof(line));
	else if (it->a->measured_progress[0]) snprintf(line, sizeof(line), tr("Progress %s"), it->a->measured_progress);
	else line[0] = 0;
	ui_font_text(s, TF_BODY, tx + kw + px * 6, y + kh / 2, px * 4, line, th_ink(), -1);
	y += kh + px * 8;
	if (it->a->rarity > 0) {
		snprintf(line, sizeof(line), tr("%.1f%% of players have it"), it->a->rarity);
		ui_font_text(s, TF_BODY, tx, y, px * 4, line, th_dim(), -1);
	}
}

/* the set: the game's badge, the set's name, its progress and points */
static void draw_set_summary(int s, SDL_Rect r, int cap) {
	unsigned got, of, pts, ptsOf;
	set_progress(cur_set_id(), &got, &of, &pts, &ptsOf);
	const rc_client_game_t* g = client && !pStored ? rc_client_get_game_info(client) : NULL;
	const char* gameTitle = pStored ? sGame : g && g->title ? g->title : "";
	if (!gameTried && (pStored ? sGameBadge[0] != 0 : g && g->badge_url)) {
		char path[1200];
		if (pStored) snprintf(path, sizeof(path), "%s", sGameBadge);
		else badge_path(g->badge_url, path, sizeof(path));
		gameTried = true;
		if (file_exists(path)) ui_load_image(path, gameTex, &gameW, &gameH, false); /* (pixel art: sharp when large) */
	}
	SDL_Rect b = { r.x, r.y, r.h, r.h };
	if (gameTex[0] || gameTex[1]) ui_image(s, gameTex, gameW, gameH, "stretch", &b);
	int x = r.x + r.h + cap * 3 / 2, w = r.x + r.w - x;
	char line[200];
	const PSet* set = cur_set();
	if (set && nPSets > 1 && pSet > 0) snprintf(line, sizeof(line), "%s \xC2\xB7 %s", gameTitle, set->title);
	else snprintf(line, sizeof(line), "%s", gameTitle);
	char fitted[200];
	fit(fitted, sizeof(fitted), TF_BOLD, cap, line, w);
	int barH = SDL_max(4, cap / 2);
	ui_font_text(s, TF_BOLD, x, r.y + cap * 4 / 5, cap, fitted, th_ink(), -1);
	snprintf(line, sizeof(line), tr("%u of %u unlocked \xC2\xB7 %u of %u points"), got, of, pts, ptsOf);
	ui_font_text(s, TF_BODY, x, (r.y + cap * 8 / 5 + r.y + r.h - barH) / 2, cap * 3 / 4, line, th_dim(), -1);
	progress_bar(s, (SDL_Rect) { x, r.y + r.h - barH, w, barH }, (float) got / of);
}

/* not signed in: what's wrong, and the key to where it's fixed */
static SDL_Rect signin_key(int s, SDL_Rect a, int* textY) {
	float px = ui_px(s);
	int cx = a.x + a.w / 2, y = a.y + a.h * 30 / 100;
	const char* why = tr("Sign in to RetroAchievements on Settings > Integrations. The game keeps running without achievements.");
	int w = SDL_min(a.w - px * 20, px * 150);
	int yy = y + px * 8 + ui_font_wrap_height(TF_BODY, w, px * 4, why);
	const char* lab = pAsk ? tr("Close game?") : tr("Open Integrations");
	int kh = px * 14, kw = ui_font_width(TF_BOLD, px * 5, lab) + px * 16;
	if (textY) *textY = y;
	return (SDL_Rect) { cx - kw / 2, yy + px * 8, kw, kh };
}

static bool signed_out(void) {
	return client && loginState != LOGIN_OK && loginState != LOGIN_BUSY;
}

static void draw_signed_out(int s, SDL_Rect a) {
	float px = ui_px(s);
	int cx = a.x + a.w / 2, y;
	SDL_Rect k = signin_key(s, a, &y);
	ui_font_text(s, TF_BOLD, cx, y, px * 6, tr("Not signed in"), th_ink(), 0);
	int w = SDL_min(a.w - px * 20, px * 150);
	ui_font_wrap(s, TF_BODY, cx - w / 2, y + px * 8, w, px * 4,
	             tr("Sign in to RetroAchievements on Settings > Integrations. The game keeps running without achievements."), th_dim());
	ui_key(s, k, k.h / 2, pAsk ? KEY_WARN : KEY_SEL);
	ui_font_text(s, TF_BOLD, cx, k.y + k.h / 2, px * 5, pAsk ? tr("Close game?") : tr("Open Integrations"), pAsk ? UI_WARN_INK : WHITE, 0);
	if (pAsk) {
		ui_font_wrap(s, TF_BODY, cx - w / 2, k.y + k.h + px * 6, w, px * 7 / 2,
		             tr("Integrations is in the game list's Settings. Choose it again to close the game and go there."), th_dim());
	}
}

void ra_page_draw(int s, SDL_Rect a) {
	float px = ui_px(s);
	ui_panel(s, a, px * 4); /* (as the Game page's cards) */
	SDL_Rect in = { a.x + px * 3, a.y + px * 3, a.w - px * 6, a.h - px * 6 };
	if (!have_set()) {
		if (signed_out()) {
			draw_signed_out(s, in);
		} else {
			const char* msg = !client ? tr("RetroAchievements is off") : listStatus[0] ? listStatus : tr("Loading the achievements...");
			ui_font_wrap(s, TF_BODY, in.x + px * 6, in.y + in.h / 3, in.w - px * 12, px * 5, msg, th_dim());
		}
		return;
	}
	if (!nView && !nPSets) {
		ui_font_wrap(s, TF_BODY, in.x + px * 6, in.y + in.h / 3, in.w - px * 12, px * 5, tr("This game has no achievements yet"), th_dim());
		return;
	}
	PageGeom g = page_geom(s, in);
	pGridCols = SDL_max(1, g.cols);
	scroll_bounds(&pScroll, s, (float) content_h(&g), (float) g.list.h, 0);
	if (pEnsure && nView) scroll_to_sel(&g), pEnsure = pFresh = false;
	draw_chips(s, &g);
	draw_summary(s, &g);
	if (!nView) {
		const char* msg = pFilter == 1 ? tr("Nothing unlocked in this set yet") : tr("Everything in this set is unlocked");
		ui_font_text(s, TF_BODY, g.list.x + g.list.w / 2, g.list.y + g.list.h / 3, px * 4, msg, th_dim(), 0);
	} else if (g.cols) {
		draw_grid(s, &g);
	} else {
		draw_rows(s, &g);
	}
	if (pCard && view_item(pSel)) {
		/* (the selected one large over the page: one screen's List, or Grid's A; the header stays) */
		SDL_Rect c = { a.x + px * 2, a.y + px * 2, a.w - px * 4, a.h - px * 4 };
		ui_panel(s, c, px * 4);
		draw_detail(s, c, view_item(pSel), px, 0);
	}
}

bool ra_page_draw_other(int o) {
	if (!have_set() || !nPSets) return false;
	SDL_Rect r = screens[o].rect;
	float px = ui_px(o);
	ui_dim(o, 200);
	SDL_Rect p = { px * 8, px * 8, r.w - px * 16, r.h - px * 16 };
	ui_panel(o, p, px * 6);
	int recentH = SDL_min(px * 46, p.h * 42 / 100);
	SDL_Rect rec = { p.x + px * 10, p.y + p.h - recentH - px * 6, p.w - px * 20, recentH };
	if (grid_view()) {
		draw_set_summary(o, (SDL_Rect) { p.x + px * 10, p.y + px * 10, p.w - px * 20, px * 36 }, px * 7);
	} else if (view_item(pSel)) {
		draw_detail(o, p, view_item(pSel), px, recentH + px * 6);
	}
	draw_recent(o, rec, px);
	return true;
}

void ra_page_where(int* part, int* row, int* col) {
	int cols = grid_view() ? SDL_max(1, pGridCols) : 1;
	*part = (pSet * 3 + pFilter) * 2 + (pCard ? 1 : 0);
	*row = pSel / cols, *col = pSel % cols;
}

/* the page's buttons (game.c's): RA_KEY_* */
int ra_page_key(int key, bool twoScreens) {
	if (!have_set()) {
		if (!signed_out()) return key == RA_KEY_B ? RA_PAGE_CLOSE : RA_PAGE_USED;
		if (key == RA_KEY_A) {
			if (pAsk) return pAsk = false, RA_PAGE_INTEGRATIONS;
			pAsk = true;
			return RA_PAGE_USED;
		}
		if (key == RA_KEY_B && pAsk) return pAsk = false, RA_PAGE_USED;
		pAsk = false;
		return key == RA_KEY_B ? RA_PAGE_CLOSE : RA_PAGE_USED;
	}
	if (pCard) {
		if (key == RA_KEY_B || key == RA_KEY_A) pCard = false;
		return RA_PAGE_USED;
	}
	bool grid = grid_view();
	int cols = grid ? pGridCols : 1;
	switch (key) {
	case RA_KEY_UP: sel_set(pSel - cols); break;
	case RA_KEY_DOWN: sel_set(pSel + cols); break;
	case RA_KEY_LEFT: if (grid) sel_set(pSel - 1); break;
	case RA_KEY_RIGHT: if (grid) sel_set(pSel + 1); break;
	case RA_KEY_L1: ra_page_filter((pFilter + 2) % 3); break;
	case RA_KEY_R1: ra_page_filter((pFilter + 1) % 3); break;
	case RA_KEY_L2:
	case RA_KEY_R2:
		if (nPSets > 1) {
			pSet = (pSet + (key == RA_KEY_R2 ? 1 : nPSets - 1)) % nPSets;
			view_build();
		}
		break;
	case RA_KEY_Y:
		pSort = (pSort + 1) % 3;
		view_build();
		break;
	case RA_KEY_A:
		if (nView && (grid || !twoScreens)) pCard = true, fprintf(stderr, "ra: page: %u as a card\n", view_item(pSel)->a->id);
		break;
	case RA_KEY_B: return RA_PAGE_CLOSE;
	}
	return RA_PAGE_USED;
}

/* a finger on the page: kind 1 down, 3 moved, 2 up (game.c's Pointer) */
int ra_page_touch(int s, SDL_Rect a, int kind, int x, int y, bool twoScreens) {
	float px = ui_px(s);
	SDL_Rect in = { a.x + px * 3, a.y + px * 3, a.w - px * 6, a.h - px * 6 };
	SDL_Point q = { x, y };
	if (!have_set()) {
		if (kind != 2 || !signed_out()) return RA_PAGE_USED;
		SDL_Rect k = signin_key(s, in, NULL);
		if (SDL_PointInRect(&q, &k)) return ra_page_key(RA_KEY_A, twoScreens);
		pAsk = false;
		return RA_PAGE_USED;
	}
	if (pCard) {
		if (kind == 2) pCard = false;
		return RA_PAGE_USED;
	}
	PageGeom g = page_geom(s, in);
	if (kind == 1) {
		pDown = true;
		if (SDL_PointInRect(&q, &g.list)) scroll_down(&pScroll, y);
		return RA_PAGE_USED;
	}
	if (kind == 3 && pDown) {
		scroll_move(&pScroll, y);
		return RA_PAGE_USED;
	}
	if (kind != 2 || !pDown) return RA_PAGE_USED;
	pDown = false;
	if (scroll_up(&pScroll, y)) return RA_PAGE_USED;
	for (int i = 0; i < nPSets && nPSets > 1; ++i) {
		SDL_Rect c = chip_rect(&g, i);
		if (SDL_PointInRect(&q, &c) && i != pSet) {
			pSet = i;
			view_build();
			return RA_PAGE_USED;
		}
	}
	SDL_Rect sk = g.sort;
	sk.x -= px * 40, sk.w += px * 40; /* (the words beside it too) */
	if (SDL_PointInRect(&q, &sk)) return ra_page_key(RA_KEY_Y, twoScreens);
	if (!SDL_PointInRect(&q, &g.list)) {
		if (g.cols && SDL_PointInRect(&q, &g.detail) && nView) pCard = true;
		return RA_PAGE_USED;
	}
	for (int i = 0; i < nView; ++i) {
		SDL_Rect r = item_rect(&g, i);
		if (!SDL_PointInRect(&q, &r)) continue;
		/* a tap selects; a tap on the selected one opens it (Grid, or List with one screen) */
		if (i == pSel && (g.cols || !twoScreens)) pCard = true;
		else sel_set(i);
		break;
	}
	return RA_PAGE_USED;
}

#endif
