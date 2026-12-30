#include "vmusync_page.h"

#include "gamepage.h"
#include "i18n.h"
#include "page.h"
#include "textfont.h"
#include "ui.h"
#include "vmucard.h"
#include "vmupro.h"
#include "vmushow.h"
#include "vmusync.h"

#include <errno.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

#define MAX_ROWS 64
#define MAX_SAVES 64
#define MAX_CH 9     /* channels of a game's card looked for on the VMU Pro */
#define COLS 4       /* a grid's columns, as many rows as it needs */
#define ROWS_SHOWN 3 /* a grid's rows on the screen */
enum { DUO, PRO };   /* the two sides */

/* a card on one side: its bytes, what's on it, its saves' icons */
typedef struct {
	uint8_t* data; /* NULL: none there */
	size_t len;
	VmuCard* card;
	SDL_Texture* icon[MAX_SAVES][2];
	bool hasIcon[MAX_SAVES];
} Card;

/* a game: its card on the Duo, its channels' cards on the VMU Pro */
typedef struct {
	VmuSyncGame g;
	char id[16], key[24];       /* its VMU Pro id ("MK51117"), the record of its card's sync ("MK51117-1") */
	Card duo, pro[MAX_CH];
	Card alt;                   /* the other disc's card (g.other, #259) */
	bool viewAlt;               /* that one is shown on the Duo's side */
	int nCh;                    /* channels there on the VMU Pro (1 when none: channel 1, missing) */
	VmuSide side[2];            /* channel 1 and the Duo's card, for the rule */
	VmuSyncAction act;
	int why;                    /* when it asks: WHY_* */
	bool never, chosen;
	bool notNow;                /* "Not now" at the question: left out of this sync */
} Game;
/* why the sync asks about a game: never synced and both have saves; both
 * changed since; or one side's saves deleted since (the other side as
 * synced: the deletion would be carried over, so it asks first) */
enum { WHY_NEVER, WHY_BOTH, WHY_EMPTIED_DUO, WHY_EMPTIED_PRO };

static const Config* cfg; /* (which card a game uses is kept with its settings: discset.c) */
static Game* games;
static int nGames;
static bool shown, asking, menu;
static int askSel, menuSel, confirmSel;
/* what's asked with two or three keys: a save deleted, a backup's card put back, a save on it that the card has already */
static enum { CONFIRM_NONE, CONFIRM_DELETE, CONFIRM_PUT, CONFIRM_REPLACE } confirming;
static int replaceTo; /* CONFIRM_REPLACE: the side it goes to */
/* what's chosen: the game on each side (the same unless each side picks
 * its own), the VMU Pro's channel, the side and the save in its grid, or
 * the bottom strip's Sync */
static int cur[2], ch, selSide, selSave, gridTop[2];
static bool onSync, ownPickers;
static bool onHead; /* the line over selSide's grid: its tabs, or which backup */
static char status[240];
/* the right half (#207): the VMU Pro's card, or a backup of the game's. Until the player says, the VMU
 * Pro's when it's connected (while it's looked for: when there was one before) */
static enum { HALF_AUTO, HALF_PRO, HALF_BACKUPS } half;
static bool proKnown; /* its address is typed, or one was connected before (#290) */
static bool looked;   /* it was looked for since the page opened */
#define MAX_BACKUPS 90 /* (ten a card, nine channels) */
static VmuBackup backups[MAX_BACKUPS];
static Card backupCard[MAX_BACKUPS];
static int nBackups, backupAt, backupsOf = -1; /* (of the game: -1, to be read) */
/* where the last draw put things, for touches */
static SDL_Rect cellRect[2][COLS * ROWS_SHOWN], syncRect, backRect, askRect[3], prevRect[2], nextRect[2], tabRect[MAX_CH], duoTab[2], confirmRect[3], halfRect[2], olderRect, newerRect;
static int cellSave[2][COLS * ROWS_SHOWN];

/* ---------------------------------------------------------------- the test's staging */

static const char* test_value(const char* name, char* out, size_t n) {
	const char* e = getenv("RETRODS_VMUSYNC");
	if (!e) return NULL;
	size_t k = strlen(name);
	for (const char* p = e; *p;) {
		const char* end = strchr(p, ';');
		size_t len = end ? (size_t) (end - p) : strlen(p);
		if (len > k && !strncmp(p, name, k) && p[k] == '=') {
			snprintf(out, n, "%.*s", (int) (len - k - 1), p + k + 1);
			return out;
		}
		p += len + (end ? 1 : 0);
	}
	return NULL;
}

bool vmusync_page_test(void) {
	char v[8];
	return getenv("RETRODS_VMUSYNC") && getenv("RETRODS_VMUSYNC")[0] && !test_value("wait", v, sizeof(v));
}

const char* vmusync_page_test_duo(void) {
	static char d[1024];
	return test_value("duo", d, sizeof(d));
}

/* ---------------------------------------------------------------- where things are kept */

/* <state_dir>/vmu-sync: records.txt (the last syncs), vmupro.txt (the VMU
 * Pro's address), connected.txt (there once a VMU Pro was connected, #290),
 * backups/ (the newest 5 of each card a sync or the
 * organizer replaced). The test's: its own records file and folders. */
static char dataDir[1100], recPath[1200], backupDir[1200], addrPath[1200], knownPath[1200];
static char proRoot[1024]; /* the test's folder standing for the VMU Pro's SD card ("": the network) */
static VmuSyncRecords* recs;

static void make_dirs(const char* path) {
	char p[1200];
	snprintf(p, sizeof(p), "%s", path);
	for (char* s = p + 1; *s; ++s)
		if (*s == '/') {
			*s = 0;
			mkdir(p, 0755);
			*s = '/';
		}
	mkdir(p, 0755);
}

static void paths_set(const Config* cfg) {
	char v[1024];
	snprintf(dataDir, sizeof(dataDir), "%s/vmu-sync", test_value("data", v, sizeof(v)) ? v : cfg->stateDir);
	snprintf(recPath, sizeof(recPath), "%s/records.txt", dataDir);
	if (test_value("records", v, sizeof(v))) snprintf(recPath, sizeof(recPath), "%s", v);
	snprintf(backupDir, sizeof(backupDir), "%s/backups", dataDir);
	snprintf(addrPath, sizeof(addrPath), "%s/vmupro.txt", dataDir);
	snprintf(knownPath, sizeof(knownPath), "%s/connected.txt", dataDir);
	if (!test_value("pro", proRoot, sizeof(proRoot))) proRoot[0] = 0;
}

void vmusync_address(const Config* cfg, char* out, size_t n) {
	paths_set(cfg);
	out[0] = 0;
	FILE* f = fopen(addrPath, "r");
	if (!f) return;
	if (fgets(out, (int) n, f)) out[strcspn(out, "\r\n ")] = 0;
	fclose(f);
}

bool vmusync_set_address(const Config* cfg, const char* address) {
	paths_set(cfg);
	make_dirs(dataDir);
	FILE* f = fopen(addrPath, "w");
	if (!f) return false;
	fprintf(f, "%s\n", address);
	return fclose(f) == 0;
}

static bool test_breaks(const char* side) { /* (a test's: a card written to that side breaks off halfway) */
	char v[8];
	return test_value("fail", v, sizeof(v)) && !strcmp(v, side);
}

static uint8_t* read_card(const char* path, size_t* len);

/* a card's file written whole: through a temporary one, read back, then renamed over it */
static bool write_whole(const char* path, const uint8_t* data, size_t len) {
	char dir[1200], tmp[1300];
	snprintf(dir, sizeof(dir), "%s", path);
	char* slash = strrchr(dir, '/');
	if (slash) *slash = 0, make_dirs(dir);
	snprintf(tmp, sizeof(tmp), "%s.new", path);
	FILE* f = fopen(tmp, "wb");
	if (!f) return false;
	size_t n = test_breaks("duo") ? len / 2 : len, got = 0;
	bool ok = fwrite(data, 1, n, f) == len && fflush(f) == 0 && fsync(fileno(f)) == 0;
	ok = fclose(f) == 0 && ok;
	uint8_t* back = ok ? read_card(tmp, &got) : NULL;
	ok = back && got == len && !memcmp(back, data, len);
	free(back);
	if (!ok || rename(tmp, path) != 0) {
		remove(tmp);
		return false;
	}
	return true;
}

/* ---------------------------------------------------------------- reading the cards */

static void card_load(Card* c, uint8_t* data, size_t len) {
	memset(c, 0, sizeof(*c));
	c->data = data, c->len = len;
	if (!data || !(c->card = malloc(sizeof(VmuCard)))) return;
	vmucard_read(data, len, c->card);
	for (int i = 0; c->card->ok && i < c->card->count && i < MAX_SAVES; ++i) {
		uint32_t px[VMU_ICON * VMU_ICON];
		if (!vmucard_icon(data, len, &c->card->files[i], px)) continue;
		SDL_Surface* sf = SDL_CreateRGBSurfaceWithFormat(0, VMU_ICON, VMU_ICON, 32, SDL_PIXELFORMAT_RGBA8888);
		if (!sf) continue;
		for (int y = 0; y < VMU_ICON; ++y) memcpy((uint8_t*) sf->pixels + y * sf->pitch, px + y * VMU_ICON, VMU_ICON * 4);
		int w, h;
		c->hasIcon[i] = ui_load_surface(sf, c->icon[i], &w, &h, false);
	}
}

static void card_free(Card* c) {
	for (int i = 0; i < MAX_SAVES; ++i)
		if (c->hasIcon[i]) ui_free_image(c->icon[i]);
	free(c->data);
	free(c->card);
	memset(c, 0, sizeof(*c));
}

static uint8_t* read_card(const char* path, size_t* len) {
	FILE* f = fopen(path, "rb");
	if (!f) return NULL;
	uint8_t* b = malloc(VMU_CARD_BYTES + 1);
	*len = b ? fread(b, 1, VMU_CARD_BYTES + 1, f) : 0;
	fclose(f);
	return b;
}

static uint8_t* copy_of(const uint8_t* data, size_t len) {
	uint8_t* b = data ? malloc(len) : NULL;
	if (b) memcpy(b, data, len);
	return b;
}

/* the rule again for a game, from its cards now and its record */
static void decide(Game* g) {
	vmusync_side(&g->side[DUO], g->duo.data, g->duo.len);
	vmusync_side(&g->side[PRO], g->pro[0].data, g->pro[0].len);
	const uint8_t* last = recs ? vmusync_last(recs, g->key) : NULL;
	g->never = !last;
	g->act = vmusync_decide(&g->side[DUO], &g->side[PRO], last);
	g->chosen = g->notNow = false;
	g->why = !last ? WHY_NEVER
	       : g->side[DUO].empty && !memcmp(g->side[PRO].hash, last, 32) ? WHY_EMPTIED_DUO
	       : g->side[PRO].empty && !memcmp(g->side[DUO].hash, last, 32) ? WHY_EMPTIED_PRO
	                                                                    : WHY_BOTH;
	if (g->g.unsure) g->act = VMUSYNC_NOTHING; /* (which card is the game's isn't said yet, #259) */
}

/* a game's name for the page's narrow picker: its file's tags and version
 * left out ("Marvel vs. Capcom 2 v1.001 (2000)(Capcom)" -> "Marvel vs.
 * Capcom 2"), whatever the list's own setting */
void vmusync_tidy_name(char* name) {
	char out[160];
	size_t n = 0;
	int depth = 0;
	for (const char* p = name; *p && n + 1 < sizeof(out); ++p) {
		if (*p == '(' || *p == '[') ++depth;
		else if ((*p == ')' || *p == ']') && depth) --depth;
		else if (!depth) out[n++] = *p;
	}
	out[n] = 0;
	while (n && out[n - 1] == ' ') out[--n] = 0;
	char* v = strrchr(out, ' ');
	if (v && (v[1] == 'v' || v[1] == 'V') && v[2] >= '0' && v[2] <= '9') *v = 0; /* (" v1.001") */
	if (out[0]) snprintf(name, 160, "%s", out);
}

/* ---------------------------------------------------------------- the VMU Pro, in the background */

/* What's asked of the VMU Pro, one job at a time: read every game's cards,
 * or write some. Over the network on a thread of its own (a card is about
 * half a second each way); the test's folder at once, on the caller's. */
enum { JOB_NONE, JOB_READ, JOB_WRITE };
#define MAX_WRITES 64
typedef struct {
	int kind;
	/* read: each game's id in, its channels' cards out */
	int n;
	char id[MAX_ROWS][16];
	uint8_t* got[MAX_ROWS][MAX_CH];
	/* write: these cards */
	int nw;
	int wGame[MAX_WRITES], wCh[MAX_WRITES];
	char wId[MAX_WRITES][16];
	uint8_t* wData[MAX_WRITES];
	bool wOk[MAX_WRITES];
	/* how it went */
	bool ok;
	char error[160], address[64];
	/* The page closed meanwhile: it goes on to its end alone (a card half written would be worse), and
	 * frees itself. It uses nothing of the page's, so nobody waits for it */
	bool finished, dropped;
} Job;

static Job* job; /* the one asked for last, NULL before the first */
static int left[3]; /* the jobs of each kind a closed page left, still going */
static pthread_mutex_t jobLock = PTHREAD_MUTEX_INITIALIZER; /* (finished, dropped, left, linkLine) */
static bool jobRunning;
static char cfgAddress[64];
static char linkLine[200]; /* the page's line under its heading */
static bool linkOk;

static void job_free(Job* j) {
	if (!j) return;
	for (int i = 0; i < j->n; ++i)
		for (int c = 0; c < MAX_CH; ++c) free(j->got[i][c]);
	for (int w = 0; w < j->nw; ++w) free(j->wData[w]);
	free(j);
}

/* a new one in the last one's place, which has ended and was read */
static bool job_new(int kind) {
	free(job);
	job = calloc(1, sizeof(*job));
	if (job) job->kind = kind;
	return job != NULL;
}

static void job_say(const Job* j, const char* fmt, const char* a) {
	pthread_mutex_lock(&jobLock);
	if (!j->dropped) snprintf(linkLine, sizeof(linkLine), fmt, a);
	pthread_mutex_unlock(&jobLock);
}

/* its page was closed: a reading stops where it is (nobody wants its cards, and the VMU Pro answers one
 * connection at a time) */
static bool job_dropped(const Job* j) {
	pthread_mutex_lock(&jobLock);
	bool d = j->dropped;
	pthread_mutex_unlock(&jobLock);
	return d;
}

/* What a closed page left goes on first (#290): the cards read before a sync is through would be the old
 * ones, and the VMU Pro wouldn't answer meanwhile. False: this page was closed too */
static bool wait_for_left(const Job* j) {
	for (bool said = false;; SDL_Delay(20)) {
		pthread_mutex_lock(&jobLock);
		bool writing = left[JOB_WRITE] > 0, any = writing || left[JOB_READ] > 0;
		pthread_mutex_unlock(&jobLock);
		if (job_dropped(j)) return false;
		if (!any) return true;
		if (writing) job_say(j, "%s", tr("The VMU Pro is still taking the last cards copied to it..."));
		if (!said) said = true, fprintf(stderr, "vmusync: waiting for the page's earlier work\n");
	}
}

/* the job itself: on the test's folder, or over the network */
static void job_run(Job* j) {
	if (j->kind == JOB_READ && !wait_for_left(j)) return;
	j->ok = true;
	if (!strcmp(proRoot, "none")) { /* (a test's: no VMU Pro answers) */
		j->ok = false;
		snprintf(j->error, sizeof(j->error), "%s", tr("No VMU Pro found. Open RetroDS Sync on it, on the same Wi-Fi, or type its address in Settings > Integrations."));
		return;
	}
	if (proRoot[0]) {
		char path[1300];
		for (int i = 0; j->kind == JOB_READ && i < j->n; ++i)
			for (int c = 0; c < MAX_CH; ++c) {
				snprintf(path, sizeof(path), "%s/Dreamcast/%s/%s-%d.vmu", proRoot, j->id[i], j->id[i], c + 1);
				size_t len = 0;
				uint8_t* d = read_card(path, &len);
				if (d && len != VMU_CARD_BYTES) free(d), d = NULL;
				j->got[i][c] = d;
			}
		for (int w = 0; j->kind == JOB_WRITE && w < j->nw; ++w) {
			const char* id = j->wId[w];
			snprintf(path, sizeof(path), "%s/Dreamcast/%s/%s-%d.vmu", proRoot, id, id, j->wCh[w] + 1);
			j->wOk[w] = write_whole(path, j->wData[w], test_breaks("pro") ? VMU_CARD_BYTES / 2 : VMU_CARD_BYTES) && !test_breaks("pro");
			j->ok = j->ok && j->wOk[w];
		}
		if (!j->ok) snprintf(j->error, sizeof(j->error), "%s", tr("A card couldn't be written."));
		test_value("address", j->address, sizeof(j->address));
		return;
	}
	char addr[64];
	snprintf(addr, sizeof(addr), "%s", j->address);
	if (!addr[0]) {
		job_say(j, "%s", tr("Looking for the VMU Pro on this Wi-Fi network..."));
		if (!vmupro_find(VMUPRO_PORT, 3000, addr, sizeof(addr))) {
			j->ok = false;
			snprintf(j->error, sizeof(j->error), "%s",
			         tr("No VMU Pro found. Open RetroDS Sync on it, on the same Wi-Fi, or type its address in Settings > Integrations."));
			return;
		}
		snprintf(j->address, sizeof(j->address), "%s", addr);
	}
	VmuPro v;
	job_say(j, tr("Connecting to the VMU Pro at %s..."), addr);
	if (!vmupro_connect(&v, addr, VMUPRO_PORT, 4000)) {
		j->ok = false;
		snprintf(j->error, sizeof(j->error), "%s", v.error);
		return;
	}
	for (int i = 0; j->kind == JOB_READ && i < j->n && j->ok; ++i) {
		job_say(j, tr("Reading the VMU Pro's cards: %s"), j->id[i]);
		for (int c = 0; c < MAX_CH && j->ok && !job_dropped(j); ++c) {
			long size = vmupro_card_size(&v, j->id[i], c + 1);
			if (size < 0) j->ok = false;
			if (size != VMUPRO_CARD_BYTES) continue;
			uint8_t* d = malloc(VMUPRO_CARD_BYTES);
			if (d && vmupro_card_get(&v, j->id[i], c + 1, d)) j->got[i][c] = d;
			else free(d), j->ok = v.error[0] == 0 && j->ok;
		}
	}
	for (int w = 0; j->kind == JOB_WRITE && w < j->nw && j->ok; ++w) {
		job_say(j, tr("Writing to the VMU Pro: %s"), j->wId[w]);
		j->wOk[w] = vmupro_card_put(&v, j->wId[w], j->wCh[w] + 1, j->wData[w]);
		j->ok = j->wOk[w];
	}
	if (!j->ok) snprintf(j->error, sizeof(j->error), "%s", v.error[0] ? v.error : tr("The VMU Pro stopped answering."));
	vmupro_close(&v);
}

static int test_slow(void) { /* (a test's: so many ms before the folder's job, as the network takes) */
	char v[16];
	return test_value("slow", v, sizeof(v)) ? atoi(v) : 0;
}
static void* job_thread(void* arg) {
	Job* j = arg;
	int slow = test_slow();
	if (slow) SDL_Delay((Uint32) slow);
	job_run(j);
	pthread_mutex_lock(&jobLock);
	j->finished = true;
	bool alone = j->dropped;
	if (alone) {
		int wrote = 0;
		for (int w = 0; w < j->nw; ++w) wrote += j->wOk[w];
		if (j->kind == JOB_WRITE) fprintf(stderr, "vmusync: the page was closed; its work is done, %d of %d card(s) written\n", wrote, j->nw);
		else fprintf(stderr, "vmusync: the page was closed; its reading stopped\n");
		--left[j->kind];
	}
	pthread_mutex_unlock(&jobLock);
	if (alone) {
		job_free(j);
	}
	return NULL;
}

static bool job_busy(void) {
	return jobRunning;
}

/* A save being moved: copied first, and deleted from its card only once the other side has the copy. From
 * the Duo, when the VMU Pro has said so (move_done); to it, its deletion on the VMU Pro is what's waited for */
static struct {
	bool on;
	int from, game;
	VmuFile f;
	char path[1100]; /* from the Duo: the card's file, whichever of two it was on */
} moving;
static void move_done(bool ok);

/* start a job (job filled in but for its address): at once for the test's folder */
static void job_start(void) {
	snprintf(job->address, sizeof(job->address), "%s", cfgAddress);
	jobRunning = true;
	if (proRoot[0] && !test_slow()) {
		job_thread(job);
		return;
	}
	pthread_t t;
	if (pthread_create(&t, NULL, job_thread, job) != 0) {
		jobRunning = false;
		job_free(job), job = NULL;
		snprintf(status, sizeof(status), "%s", tr("Couldn't start talking to the VMU Pro."));
		moving.on = false;
		return;
	}
	pthread_detach(t);
}

static void read_all(void) {
	if (job_busy() || !nGames) return;
	if (!job_new(JOB_READ)) return;
	looked = true;
	fprintf(stderr, "vmusync: looking for the VMU Pro\n");
	job->n = nGames;
	for (int i = 0; i < nGames; ++i) snprintf(job->id[i], sizeof(job->id[i]), "%s", games[i].id);
	linkOk = false;
	snprintf(linkLine, sizeof(linkLine), "%s", tr("Looking for the VMU Pro..."));
	job_start();
}

/* one is connected: from now on it's looked for as the page opens */
static void pro_known_now(void) {
	proKnown = true;
	if (access(knownPath, F_OK) == 0) return;
	make_dirs(dataDir);
	FILE* f = fopen(knownPath, "w");
	if (f) fclose(f);
	fprintf(stderr, "vmusync: a VMU Pro connected for the first time: %s\n", f ? "remembered" : "NOT remembered");
}

/* a finished job's results onto the page (the frame's thread: textures) */
static void job_poll(void) {
	pthread_mutex_lock(&jobLock);
	bool finished = jobRunning && job->finished;
	pthread_mutex_unlock(&jobLock);
	if (!finished) return;
	jobRunning = false;
	if (job->address[0] && strcmp(job->address, cfgAddress)) snprintf(cfgAddress, sizeof(cfgAddress), "%s", job->address);
	if (job->kind == JOB_READ) {
		for (int i = 0; i < job->n && i < nGames; ++i) {
			Game* g = &games[i];
			if (job->ok)
				for (int c = 0; c < MAX_CH; ++c) card_free(&g->pro[c]);
			g->nCh = 1;
			for (int c = 0; c < MAX_CH; ++c) {
				if (!job->ok) {
					free(job->got[i][c]);
					continue;
				}
				card_load(&g->pro[c], job->got[i][c], VMU_CARD_BYTES);
				if (job->got[i][c]) g->nCh = c + 1;
			}
			decide(g);
			static const char* const acts[] = { "nothing", "to the Duo", "to the VMU Pro", "ask", "unreadable" };
			fprintf(stderr, "vmusync: %s: the VMU Pro's %d channel(s), at the sync: %s\n", g->id, g->nCh, acts[g->act]);
		}
		linkOk = job->ok;
		/* (found: the right half is the VMU Pro's, unless a backup is being looked at) */
		if (job->ok && half == HALF_AUTO) half = selSide == PRO && !proKnown ? HALF_BACKUPS : HALF_PRO;
		if (job->ok) pro_known_now();
		if (job->ok) snprintf(linkLine, sizeof(linkLine), tr("Connected to the VMU Pro at %s"), job->address);
		else snprintf(linkLine, sizeof(linkLine), "%s", job->error);
		fprintf(stderr, "vmusync: the VMU Pro's cards %s (%s)\n", job->ok ? "read" : "not read", job->ok ? job->address : job->error);
		return;
	}
	/* a write: each card written takes the place of the one shown, its sync remembered */
	int wrote = 0;
	for (int w = 0; w < job->nw; ++w) {
		Game* g = &games[job->wGame[w]];
		if (job->wOk[w]) {
			int c = job->wCh[w];
			card_free(&g->pro[c]);
			card_load(&g->pro[c], job->wData[w], VMU_CARD_BYTES);
			if (c + 1 > g->nCh) g->nCh = c + 1;
			/* (not while a save moves: it's still on both, and remembered as synced the next sync would take it off again) */
			if (!moving.on && c == 0 && g->duo.data && g->duo.len == VMU_CARD_BYTES && !memcmp(g->duo.data, job->wData[w], VMU_CARD_BYTES)) {
				VmuSide s;
				vmusync_side(&s, job->wData[w], VMU_CARD_BYTES);
				vmusync_remember(recs, g->key, s.hash, time(NULL));
			}
			decide(g);
			++wrote;
		} else {
			free(job->wData[w]);
		}
	}
	vmusync_records_save(recs, recPath);
	linkOk = job->ok;
	if (job->ok) snprintf(status, sizeof(status), wrote == 1 ? tr("Written to the VMU Pro: 1 card.") : tr("Written to the VMU Pro: %d cards."), wrote);
	else snprintf(status, sizeof(status), tr("Not all written to the VMU Pro: %s"), job->error), snprintf(linkLine, sizeof(linkLine), "%s", job->error);
	fprintf(stderr, "vmusync: %d card(s) written to the VMU Pro%s%s\n", wrote, job->ok ? "" : ": ", job->ok ? "" : job->error);
	if (moving.on) move_done(job->ok && wrote > 0);
}

/* ---------------------------------------------------------------- the backups (#207, DC-25) */

static bool on_backups(void) {
	if (half == HALF_AUTO) return !(linkOk || (job_busy() && proKnown));
	return half == HALF_BACKUPS;
}
static void backups_free(void) {
	for (int i = 0; i < nBackups; ++i) card_free(&backupCard[i]);
	nBackups = 0, backupsOf = -1;
}
/* the chosen game's, read when they're first shown or one was made; the one chosen stays chosen */
static void backups_read(void) {
	if (!nGames || backupsOf == cur[PRO]) return;
	char was[1200] = "";
	if (backupAt < nBackups && backupsOf == -1) snprintf(was, sizeof(was), "%s", backups[backupAt].path);
	backups_free();
	backupsOf = cur[PRO], backupAt = 0;
	nBackups = vmusync_backups(backupDir, games[cur[PRO]].id, backups, MAX_BACKUPS);
	for (int i = 0; i < nBackups; ++i) {
		size_t len = 0;
		uint8_t* d = read_card(backups[i].path, &len);
		card_load(&backupCard[i], d, len);
		if (!strcmp(was, backups[i].path)) backupAt = i;
	}
	fprintf(stderr, "vmusync: %s: %d backup(s)\n", games[cur[PRO]].id, nBackups);
}
static const Card* backup_card(void) {
	backups_read();
	return backupAt < nBackups ? &backupCard[backupAt] : NULL;
}
static bool can_put_back(void) {
	const Card* c = backup_card();
	return c && c->card && c->card->ok;
}
static const char* backup_why(const VmuBackup* b) {
	if (!strcmp(b->kind, VMUSYNC_STATE)) return tr("Kept before a save state was loaded");
	if (!strncmp(b->kind, "vmupro", 6)) return tr("The VMU Pro's card, kept before it changed");
	if (!strcmp(b->kind, "duo-sync")) return tr("Kept before a sync");
	if (!strcmp(b->kind, "duo-copy")) return tr("Kept before a save was copied here");
	if (!strcmp(b->kind, "duo-delete")) return tr("Kept before a save was deleted or moved");
	if (!strcmp(b->kind, "duo-back")) return tr("Kept before a backup was put back");
	return tr("Kept before the card changed");
}

/* ---------------------------------------------------------------- opening and closing */

void vmusync_page_open(const Config* config, const VmuSyncGame* list, int n, const char* first) {
	vmusync_page_close();
	cfg = config;
	paths_set(cfg);
	vmusync_address(cfg, cfgAddress, sizeof(cfgAddress));
	const char* sw = getenv("RETRODS_VMUSYNC_SWITCH");
	ownPickers = sw && !strcmp(sw, "pick");
	recs = calloc(1, sizeof(*recs));
	if (recs) vmusync_records_load(recs, recPath);

	games = calloc(MAX_ROWS, sizeof(Game));
	nGames = 0;
	for (int i = 0; i < n && games && nGames < MAX_ROWS; ++i) {
		Game* g = &games[nGames];
		memset(g, 0, sizeof(*g));
		g->g = list[i];
		vmusync_tidy_name(g->g.name);
		const char* product = list[i].product; /* (a set's is its number alone, whichever disc is there: #259) */
		if (!vmucard_pro_id(product, list[i].date, g->id, sizeof(g->id))) continue;
		bool dup = false;
		for (int k = 0; k < nGames && !dup; ++k) dup = !strcmp(games[k].id, g->id);
		if (dup) continue;
		snprintf(g->g.product, sizeof(g->g.product), "%s", product);
		snprintf(g->key, sizeof(g->key), "%s-1", g->id);
		size_t len = 0;
		uint8_t* d = read_card(g->g.duo, &len);
		card_load(&g->duo, d, len);
		if (g->g.other[0]) d = read_card(g->g.other, &len), card_load(&g->alt, d, len);
		g->nCh = 1;
		decide(g);
		fprintf(stderr, "vmusync: %s (%s): the Duo's card %s\n", g->g.name, g->id, g->duo.data ? "there" : "none");
		++nGames;
	}
	cur[DUO] = cur[PRO] = ch = selSide = selSave = gridTop[0] = gridTop[1] = 0;
	const char* start = first && first[0] ? first : getenv("RETRODS_VMUSYNC_GAME");
	for (int i = 0; start && i < nGames; ++i)
		if (!strcmp(games[i].id, start) || !strcmp(games[i].g.product, start)) cur[DUO] = cur[PRO] = i;
	onSync = onHead = asking = menu = false, confirming = CONFIRM_NONE;
	half = HALF_AUTO, proKnown = cfgAddress[0] || (recs && recs->count) || access(knownPath, F_OK) == 0;
	status[0] = linkLine[0] = 0;
	linkOk = looked = false;
	shown = true;
	vmushow_rest();
	/* (looking for it asks every address of the Wi-Fi network: only where there may be one, else once the
	 * player goes to its half, show_half: the owner, Dec 29, 2026, #290. A test's folder is one that's there) */
	if (proKnown || (proRoot[0] && strcmp(proRoot, "none"))) read_all();
	job_poll(); /* (the test's folder: read already) */
	if (getenv("RETRODS_VMUSYNC_ASK") && atoi(getenv("RETRODS_VMUSYNC_ASK")) && nGames && games[cur[DUO]].act == VMUSYNC_ASK) asking = true;
	if (getenv("RETRODS_VMUSYNC_MENU") && atoi(getenv("RETRODS_VMUSYNC_MENU"))) menu = true, menuSel = 0;
	if (getenv("RETRODS_VMUSYNC_SIDE")) selSide = atoi(getenv("RETRODS_VMUSYNC_SIDE")) ? PRO : DUO;
	if (getenv("RETRODS_VMUSYNC_SAVE")) selSave = atoi(getenv("RETRODS_VMUSYNC_SAVE"));
	fprintf(stderr, "vmusync: the page, %d game(s)\n", nGames);
}

bool vmusync_page_is_open(void) {
	return shown;
}

void vmusync_page_close(void) {
	if (jobRunning) {
		pthread_mutex_lock(&jobLock);
		bool done = job->finished;
		if (!done) job->dropped = true, ++left[job->kind];
		pthread_mutex_unlock(&jobLock);
		if (done) job_free(job);
	} else {
		free(job); /* (its cards were taken by the page) */
	}
	job = NULL, jobRunning = false;
	moving.on = false; /* (from the Duo: copied, and still there) */
	for (int i = 0; i < nGames; ++i) {
		card_free(&games[i].duo);
		card_free(&games[i].alt);
		for (int c = 0; c < MAX_CH; ++c) card_free(&games[i].pro[c]);
	}
	backups_free();
	free(games);
	games = NULL;
	nGames = 0;
	free(recs);
	recs = NULL;
	if (shown) vmushow_close(), fprintf(stderr, "vmusync: the page closed\n");
	shown = asking = menu = false, confirming = CONFIRM_NONE;
}

/* ---------------------------------------------------------------- what's shown */

static const Card* side_card(int s) {
	if (!nGames) return NULL;
	if (s == PRO && on_backups()) return backup_card();
	const Game* g = &games[cur[s]];
	return s == DUO ? (g->viewAlt ? &g->alt : &g->duo) : &g->pro[SDL_min(ch, g->nCh - 1)];
}

static int saves_of(const Card* c) {
	return c && c->data && c->card && c->card->ok ? SDL_min(c->card->count, MAX_SAVES) : 0;
}

/* how the game's two cards stand, in the player's words (the owner, Dec 29, 2026: not what a sync would do) */
static const char* sides_words(const Game* g) {
	bool duo = saves_of(&g->duo) > 0, pro = saves_of(&g->pro[0]) > 0;
	if (g->g.unsure) return tr("Two cards: choose which one it uses");
	if (g->notNow) return tr("Left out of this sync");
	switch (g->act) {
	case VMUSYNC_TO_DUO: return g->chosen ? tr("Copy to the Duo (your choice)") : duo ? tr("VMU Pro files are newer") : tr("Only the VMU Pro has saves");
	case VMUSYNC_TO_VMUPRO: return g->chosen ? tr("Copy to the VMU Pro (your choice)") : pro ? tr("Duo files are newer") : tr("Only the Duo has saves");
	case VMUSYNC_ASK:
		return g->why == WHY_NEVER         ? tr("The two sides differ: choose")
		       : g->why == WHY_EMPTIED_DUO ? tr("Deleted on the Duo: choose")
		       : g->why == WHY_EMPTIED_PRO ? tr("Deleted on the VMU Pro: choose")
		                                   : tr("Both sides changed: choose");
	case VMUSYNC_UNREADABLE: return tr("Not a VMU card: left as it is");
	default: return duo || pro ? tr("Both sides are the same") : tr("No saves on either side");
	}
}

static bool to_copy_one(const Game* g) {
	return !g->notNow && (g->act == VMUSYNC_TO_DUO || g->act == VMUSYNC_TO_VMUPRO);
}

static int to_copy(void) {
	int n = 0;
	for (int i = 0; i < nGames; ++i) n += to_copy_one(&games[i]);
	return n;
}

static int to_ask(void) {
	int n = 0;
	for (int i = 0; i < nGames; ++i) n += games[i].act == VMUSYNC_ASK && !games[i].notNow;
	return n;
}

/* "Dec 19, 4:11 AM", with the year when it isn't this one's */
static void date_words(int year, int month, int day, int hour, int minute, char* out, size_t n) {
	static const char* const mon[12] = { N_("Jan"), N_("Feb"), N_("Mar"), N_("Apr"), N_("May"), N_("Jun"), N_("Jul"), N_("Aug"), N_("Sep"), N_("Oct"), N_("Nov"), N_("Dec") };
	if (month < 1 || month > 12) {
		snprintf(out, n, "%s", tr("No date"));
		return;
	}
	time_t now = gamepage_now();
	struct tm t;
	localtime_r(&now, &t);
	char clock[24];
	snprintf(clock, sizeof(clock), "%d:%02d %s", (hour + 11) % 12 + 1, minute, hour < 12 ? tr("AM") : tr("PM"));
	if (year == t.tm_year + 1900) snprintf(out, n, "%s %d, %s", tr(mon[month - 1]), day, clock);
	else snprintf(out, n, "%s %d, %d, %s", tr(mon[month - 1]), day, year, clock);
}
static void save_date(const VmuFile* f, char* out, size_t n) {
	date_words(f->year, f->month, f->day, f->hour, f->minute, out, n);
}
static void backup_date(const VmuBackup* b, char* out, size_t n) {
	struct tm t;
	localtime_r(&b->when, &t);
	date_words(t.tm_year + 1900, t.tm_mon + 1, t.tm_mday, t.tm_hour, t.tm_min, out, n);
}
static long long save_time(const VmuFile* f) {
	return ((((f->year * 100LL + f->month) * 100 + f->day) * 100 + f->hour) * 100 + f->minute) * 100 + f->second;
}
/* the other side has this save too, from earlier (#207: its dot) */
static bool save_newer(int s, int i) {
	if (!linkOk || on_backups()) return false;
	const Card *c = side_card(s), *o = side_card(s == DUO ? PRO : DUO);
	for (int k = 0; k < saves_of(o); ++k)
		if (!strcmp(o->card->files[k].name, c->card->files[i].name)) return save_time(&c->card->files[i]) > save_time(&o->card->files[k]);
	return false;
}

/* ---------------------------------------------------------------- the actions */

/* back up what's about to be replaced: false (and nothing replaced) if it couldn't be */
static bool backup(const Game* g, int side, int c, const uint8_t* data, const char* why) {
	if (!data) return true; /* (nothing there: nothing to keep) */
	make_dirs(backupDir);
	char key[40], kind[24];
	snprintf(key, sizeof(key), "%s-%d", g->id, c + 1); /* ("MK51117-1": the card's channel) */
	snprintf(kind, sizeof(kind), "%s-%s", side == DUO ? "duo" : "vmupro", why); /* (backup_why says it) */
	backupsOf = -1;
	if (vmusync_backup(backupDir, key, kind, data, VMU_CARD_BYTES, time(NULL), VMUSYNC_KEEP)) return true;
	snprintf(status, sizeof(status), "%s", tr("The card couldn't be backed up, so it wasn't replaced."));
	return false;
}

/* the Duo's card for a game (alt: the other disc's) replaced by these bytes (backed up first) */
static bool write_duo(Game* g, bool alt, uint8_t* data, const char* why) {
	Card* c = alt ? &g->alt : &g->duo;
	if (!backup(g, DUO, 0, c->data, why)) {
		free(data);
		return false;
	}
	if (!write_whole(alt ? g->g.other : g->g.duo, data, VMU_CARD_BYTES)) {
		snprintf(status, sizeof(status), "%s", tr("The Duo's card couldn't be written."));
		free(data);
		return false;
	}
	card_free(c);
	card_load(c, data, VMU_CARD_BYTES);
	return true;
}

/* a VMU Pro card to write, added to the job being made (backed up first) */
static bool queue_pro(int gi, int c, uint8_t* data, const char* why) {
	Game* g = &games[gi];
	if (job->nw == MAX_WRITES || !backup(g, PRO, c, g->pro[c].data, why)) {
		free(data);
		return false;
	}
	job->wGame[job->nw] = gi, job->wCh[job->nw] = c, job->wData[job->nw] = data;
	snprintf(job->wId[job->nw], sizeof(job->wId[0]), "%s", g->id);
	++job->nw;
	return true;
}

static bool syncAfterAsk; /* Sync pressed with questions waiting: they're asked first, then it syncs */
static bool ask_next(void) {
	for (int i = 0; i < nGames; ++i)
		if (games[i].act == VMUSYNC_ASK && !games[i].notNow) {
			cur[DUO] = cur[PRO] = i, ch = 0, selSave = 0;
			asking = true, askSel = games[i].why == WHY_EMPTIED_DUO ? 1 : 0; /* (a deletion isn't the key chosen first: bringing it back is) */
			return true;
		}
	return false;
}

static void sync_all(void) {
	if (job_busy()) return;
	if (!linkOk) {
		read_all();
		return;
	}
	if (ask_next()) {
		syncAfterAsk = true;
		return;
	}
	syncAfterAsk = false;
	if (!job_new(JOB_WRITE)) return;
	int toDuo = 0;
	for (int i = 0; i < nGames; ++i) {
		Game* g = &games[i];
		if (!to_copy_one(g)) continue;
		if (g->act == VMUSYNC_TO_DUO && g->pro[0].data) {
			if (write_duo(g, false, copy_of(g->pro[0].data, VMU_CARD_BYTES), "sync")) {
				vmusync_remember(recs, g->key, g->side[PRO].hash, time(NULL));
				decide(g);
				++toDuo;
			}
		} else if (g->act == VMUSYNC_TO_VMUPRO && g->duo.data) {
			queue_pro(i, 0, copy_of(g->duo.data, VMU_CARD_BYTES), "sync");
		}
	}
	vmusync_records_save(recs, recPath);
	snprintf(status, sizeof(status), toDuo == 1 ? tr("Copied to the Duo: 1 card.") : tr("Copied to the Duo: %d cards."), toDuo);
	fprintf(stderr, "vmusync: sync: %d card(s) to the Duo, %d to the VMU Pro\n", toDuo, job->nw);
	if (job->nw) job_start(), job_poll();
}

static const char* copy_error(int r) {
	switch (r) {
	case VMUCARD_NO_ROOM: return tr("Not enough free blocks on that card.");
	case VMUCARD_SAME_NAME: return tr("That card has a save of the same name already.");
	case VMUCARD_PROTECTED: return tr("This save is copy-protected: the Dreamcast doesn't copy it either.");
	case VMUCARD_GAME_FILE: return tr("That card has a VMU game already.");
	case VMUCARD_DIR_FULL: return tr("That card has no room for another file.");
	default: return tr("That card can't be changed.");
	}
}

/* the chosen save copied onto the other disc's card, on the Duo both (#259) */
static void copy_across(void) {
	Game* g = &games[cur[DUO]];
	const Card *src = side_card(DUO), *to = g->viewAlt ? &g->duo : &g->alt;
	if (job_busy() || !saves_of(src) || selSave >= saves_of(src) || !to->data) return;
	uint8_t* dst = copy_of(to->data, VMU_CARD_BYTES);
	VmuFile f = src->card->files[selSave];
	int r = dst ? vmucard_copy(src->data, &f, dst) : VMUCARD_BAD;
	if (r != VMUCARD_OK) {
		snprintf(status, sizeof(status), "%s", copy_error(r));
		free(dst);
		return;
	}
	if (write_duo(g, !g->viewAlt, dst, "copy")) snprintf(status, sizeof(status), tr("Copied %s."), f.desc[0] ? f.desc : f.name);
	decide(g);
}

/* the card shown is the one the game uses from now on; both files stay as they are */
static void use_card(void) {
	Game* g = &games[cur[DUO]];
	if (g->viewAlt) {
		Card c = g->duo;
		g->duo = g->alt, g->alt = c;
		char p[1100];
		snprintf(p, sizeof(p), "%s", g->g.duo);
		snprintf(g->g.duo, sizeof(g->g.duo), "%s", g->g.other);
		snprintf(g->g.other, sizeof(g->g.other), "%s", p);
		int d = g->g.disc[0];
		g->g.disc[0] = g->g.disc[1], g->g.disc[1] = d;
		g->viewAlt = false;
	}
	char dir[1100];
	snprintf(dir, sizeof(dir), "%s", g->g.duo);
	char* slash = strrchr(dir, '/');
	if (slash) *slash = 0;
	discset_use_card(cfg, g->g.set, dir);
	g->g.unsure = false;
	decide(g);
	snprintf(status, sizeof(status), tr("The game uses Disc %d's card now. The other one is unchanged."), g->g.disc[0]);
}

static void move_done(bool ok) {
	Game* g = &games[moving.game];
	const char* what = moving.f.desc[0] ? moving.f.desc : moving.f.name;
	moving.on = false;
	if (moving.from == PRO) {
		/* (the Duo has it since before the VMU Pro was asked to delete it) */
		if (ok) snprintf(status, sizeof(status), tr("Moved %s."), what), selSave = 0;
		else snprintf(status, sizeof(status), tr("Copied %s to the Duo, but it couldn't be deleted from the VMU Pro: it's on both."), what);
		fprintf(stderr, "vmusync: moved to the Duo: %s\n", ok ? "deleted from the VMU Pro" : "NOT deleted from the VMU Pro");
		return;
	}
	if (!ok) {
		snprintf(status, sizeof(status), tr("%s couldn't be copied to the VMU Pro, so it's still on the Duo."), what);
		fprintf(stderr, "vmusync: not moved: the VMU Pro hasn't the copy, the Duo keeps the save\n");
		return;
	}
	/* (the card it was on, as it is now) */
	bool alt = strcmp(moving.path, g->g.duo) != 0;
	const Card* c = alt ? &g->alt : &g->duo;
	uint8_t* after = NULL;
	for (int i = 0; i < saves_of(c) && !after; ++i) {
		if (strcmp(c->card->files[i].name, moving.f.name)) continue;
		after = copy_of(c->data, VMU_CARD_BYTES);
		if (after && vmucard_delete(after, &c->card->files[i]) != VMUCARD_OK) free(after), after = NULL;
		break;
	}
	ok = after && write_duo(g, alt, after, "delete");
	decide(g);
	if (ok) snprintf(status, sizeof(status), tr("Moved %s."), what), selSave = 0;
	else snprintf(status, sizeof(status), tr("Copied %s to the VMU Pro, but it couldn't be deleted from the Duo: it's on both."), what);
	fprintf(stderr, "vmusync: moved to the VMU Pro: %s\n", ok ? "deleted from the Duo" : "NOT deleted from the Duo");
}

/* the chosen save copied (and with move, deleted) onto a side's card: a backup's onto either, else the other
 * side's. One the card has already is replaced only from a backup, and only once that was asked (replace) */
static void copy_save(int to, bool move, bool replace) {
	if (job_busy() || !nGames) return;
	Game* g = &games[cur[selSide]];
	bool old = selSide == PRO && on_backups();
	int proCh = SDL_min(ch, g->nCh - 1), toCh = old ? backups[backupAt].channel - 1 : proCh;
	const Card* src = side_card(selSide);
	if (!saves_of(src) || selSave >= saves_of(src)) return;
	if (to == PRO && !linkOk) {
		snprintf(status, sizeof(status), "%s", tr("Not connected to the VMU Pro."));
		return;
	}
	const Card* dstCard = to == DUO ? side_card(DUO) : &g->pro[toCh];
	uint8_t* dst = malloc(VMU_CARD_BYTES);
	if (!dst) return;
	if (dstCard->data && dstCard->card && dstCard->card->ok) memcpy(dst, dstCard->data, VMU_CARD_BYTES);
	else vmucard_blank_like(src->data, dst);
	VmuFile f = src->card->files[selSave];
	for (int i = 0; replace && i < saves_of(dstCard); ++i)
		if (!strcmp(dstCard->card->files[i].name, f.name)) {
			vmucard_delete(dst, &dstCard->card->files[i]);
			break;
		}
	int r = vmucard_copy(src->data, &f, dst);
	if (r != VMUCARD_OK) {
		if (r == VMUCARD_SAME_NAME && old) confirming = CONFIRM_REPLACE, confirmSel = 1, replaceTo = to;
		else snprintf(status, sizeof(status), "%s", copy_error(r));
		free(dst);
		return;
	}
	uint8_t* srcAfter = NULL;
	if (move) {
		srcAfter = copy_of(src->data, VMU_CARD_BYTES);
		if (!srcAfter || vmucard_delete(srcAfter, &f) != VMUCARD_OK) {
			free(srcAfter);
			free(dst);
			return;
		}
	}
	if (!job_new(JOB_WRITE)) {
		free(dst), free(srcAfter);
		return;
	}
	bool ok = to == DUO ? write_duo(g, g->viewAlt, dst, "copy") : queue_pro(cur[selSide], toCh, dst, "copy");
	if (ok && move) {
		moving.from = selSide, moving.game = cur[selSide], moving.f = f;
		snprintf(moving.path, sizeof(moving.path), "%s", g->viewAlt ? g->g.other : g->g.duo);
		if (selSide == DUO) moving.on = true;
		else moving.on = queue_pro(cur[PRO], proCh, srcAfter, "delete"), srcAfter = NULL;
	}
	free(srcAfter);
	decide(g);
	if (ok) snprintf(status, sizeof(status), tr("Copied %s."), f.desc[0] ? f.desc : f.name);
	else if (move && to == DUO) snprintf(status, sizeof(status), tr("%s couldn't be copied to the Duo, so it's still on the VMU Pro."), f.desc[0] ? f.desc : f.name);
	if (job->nw) job_start(), job_poll();
}

/* the backup shown put back whole, on a side: the VMU Pro's onto the channel it came from. The sync then has
 * to ask about that card: were its last sync's this very card, it would take the player's choice back */
static void put_back(int to) {
	if (job_busy() || !can_put_back() || (to == PRO && !linkOk)) return;
	Game* g = &games[cur[PRO]];
	const Card* b = backup_card();
	int c = backups[backupAt].channel - 1;
	const Card* now = to == DUO ? side_card(DUO) : &g->pro[c];
	if (now->data && now->len == b->len && !memcmp(now->data, b->data, b->len)) {
		snprintf(status, sizeof(status), "%s", tr("That card is the same as this backup."));
		return;
	}
	uint8_t* data = copy_of(b->data, VMU_CARD_BYTES);
	if (!data) return;
	if (!job_new(JOB_WRITE)) {
		free(data);
		return;
	}
	bool ok = to == DUO ? write_duo(g, g->viewAlt, data, "back") : queue_pro(cur[PRO], c, data, "back");
	fprintf(stderr, "vmusync: %s: a backup put back on the %s: %s\n", g->id, to == DUO ? "Duo" : "VMU Pro", ok ? "yes" : "NO");
	if (!ok) return;
	if (c == 0 && !(to == DUO && g->viewAlt)) vmusync_forget(recs, g->key), vmusync_records_save(recs, recPath);
	decide(g);
	snprintf(status, sizeof(status), "%s", tr("Put back. The card it replaced is in the backups."));
	if (job->nw) job_start(), job_poll();
}

static void delete_save(void) {
	if (job_busy() || !nGames) return;
	Game* g = &games[cur[selSide]];
	const Card* c = side_card(selSide);
	if (!saves_of(c) || selSave >= saves_of(c)) return;
	if (selSide == PRO && !linkOk) {
		snprintf(status, sizeof(status), "%s", tr("Not connected to the VMU Pro."));
		return;
	}
	VmuFile f = c->card->files[selSave];
	uint8_t* after = copy_of(c->data, VMU_CARD_BYTES);
	if (!after || vmucard_delete(after, &f) != VMUCARD_OK) {
		free(after);
		snprintf(status, sizeof(status), "%s", tr("That save can't be deleted here."));
		return;
	}
	if (!job_new(JOB_WRITE)) return;
	bool ok = selSide == DUO ? write_duo(g, g->viewAlt, after, "delete") : queue_pro(cur[selSide], SDL_min(ch, g->nCh - 1), after, "delete");
	decide(g);
	if (ok) snprintf(status, sizeof(status), tr("Deleted %s. It's kept in the backups."), f.desc[0] ? f.desc : f.name);
	if (job->nw) job_start(), job_poll();
	selSave = SDL_max(0, selSave - 1);
}

/* ---------------------------------------------------------------- drawing */

/* a whole-number size for a 32-pixel icon about want pixels */
static int icon_px(int want) {
	return SDL_max(VMU_ICON, want / VMU_ICON * VMU_ICON);
}

/* an icon at whole pixels (nearest), its blocks at its lower right as the
 * Dreamcast's file manager shows them: light figures with a dark edge */
static void icon_cell(int scr, SDL_Texture* const* tex, bool has, SDL_Rect d, int blocks) {
	if (has) ui_image_part(scr, tex, (SDL_Rect) { 0, 0, VMU_ICON, VMU_ICON }, d);
	else ui_fill(scr, d, (SDL_Color) { 40, 40, 48, 255 });
	if (blocks < 0) return;
	char b[12];
	snprintf(b, sizeof(b), "%d", blocks);
	/* (white figures on a dark tab at its corner: drawn over the game's own
	 * picture, they stay readable on any icon) */
	int size = d.w, cap = size * 18 / 100, pad = SDL_max(1, size / 24);
	int tw = ui_font_width(TF_BOLD, cap, b) + pad * 3, th = cap + pad * 3;
	SDL_Rect tab = { d.x + size - tw, d.y + size - th, tw, th };
	ui_dark_layer(scr, tab); /* (the figures keep their colours in the light theme) */
	ui_fill(scr, tab, (SDL_Color) { 0, 0, 0, 255 });
	ui_font_text(scr, TF_BOLD, tab.x + tab.w - pad * 3 / 2, tab.y + tab.h / 2, cap, b, (SDL_Color) { 255, 255, 255, 255 }, 1);
}

/* an arrow: dir 1 right, -1 left */
static void arrow(int scr, int cx, int cy, int len, int dir, SDL_Color c) {
	int t = SDL_max(2, len / 9), head = len * 4 / 10, hw = len / 4;
	float a = (float) -len / 2 * dir, b = (float) len / 2 * dir, base = b - (float) head * dir;
	SDL_FPoint shaft[4] = { { cx + a, cy - t / 2.f }, { cx + base, cy - t / 2.f }, { cx + base, cy + t / 2.f }, { cx + a, cy + t / 2.f } };
	SDL_FPoint tip[4] = { { cx + b, (float) cy }, { cx + base, (float) cy - hw }, { cx + base, (float) cy }, { cx + base, (float) cy + hw } };
	ui_fill_quad(scr, shaft, c);
	ui_fill_quad(scr, tip, c);
}

static int game_dir(const Game* g) {
	if (g->notNow) return 0;
	return g->act == VMUSYNC_TO_VMUPRO ? 1 : g->act == VMUSYNC_TO_DUO ? -1 : 0;
}

/* how full a card is (#207): a pill filled by the blocks in use, "36/200" over both its parts */
static void draw_full(int scr, SDL_Rect r, int used) {
	char t[24];
	snprintf(t, sizeof(t), "%d/200", used);
	const SDL_Color track = ui_theme_light() ? (SDL_Color) { 206, 208, 218, 255 } : (SDL_Color) { 48, 50, 62, 255 }, fill = ui_accent_color(AC_SEL_MID);
	SDL_Rect at = screens[scr].rect, on = { at.x + r.x, at.y + r.y, used ? SDL_max(r.h * 2 / 3, r.w * used / 200) : 0, r.h }, off = { on.x + on.w, on.y, r.w - on.w, r.h };
	int cx = r.x + r.w / 2, cy = r.y + r.h / 2, cap = r.h * 52 / 100;
	ui_fill_round(scr, r, track, r.h / 2);
	if (off.w > 0) ui_clip(scr, &off), ui_font_text(scr, TF_BOLD, cx, cy, cap, t, PAGE_TEXT, 0);
	if (on.w > 0) ui_clip(scr, &on), ui_fill_round(scr, r, fill, r.h / 2), ui_font_text(scr, TF_BOLD, cx, cy, cap, t, ui_ink_on(fill), 0);
	ui_clip(scr, NULL);
}

/* newer here than on the other side: a dot at the icon's corner */
static void draw_newer(int scr, SDL_Rect d) {
	int r = d.w * 24 / 100, e = SDL_max(2, (int) ui_px(scr) * 3 / 4), x = d.x + d.w - r * 2 / 3, y = d.y - r / 3;
	ui_fill_round(scr, (SDL_Rect) { x - e, y - e, r + 2 * e, r + 2 * e }, ui_theme_light() ? (SDL_Color) { 250, 250, 252, 255 } : (SDL_Color) { 18, 19, 27, 255 }, r / 2 + e);
	ui_fill_round(scr, (SDL_Rect) { x, y, r, r }, ui_accent_color(AC_SEL_MID), r / 2);
}

/* the line over a side's grid is the chosen one */
static bool head_on(int s) {
	return onHead && selSide == s && !asking && !menu && !confirming;
}

/* over the right grid, the backup shown: when it was made, which one of how many, the arrows to the others */
static void draw_backup_line(int scr, SDL_Rect r) {
	int px = (int) ui_px(scr), aw = px * 12;
	olderRect = newerRect = (SDL_Rect) { 0, 0, 0, 0 };
	if (!nBackups) {
		ui_font_text(scr, TF_BOLD, r.x, r.y + r.h / 2, px * 4, tr("No backups yet"), PAGE_DIM, -1);
		return;
	}
	char date[60], line[100];
	backup_date(&backups[backupAt], date, sizeof(date));
	snprintf(line, sizeof(line), tr("%s (%d of %d)"), date, backupAt + 1, nBackups);
	bool many = nBackups > 1;
	if (many) ui_key(scr, r, px * 3, head_on(PRO) ? KEY_SEL : KEY_PLAIN);
	int cap = px * 9 / 2, room = r.w - aw * 2, w = ui_font_width(TF_BOLD, cap, line);
	if (w > room && w > 0) cap = SDL_max(cap * room / w, cap * 55 / 100);
	ui_font_text(scr, TF_BOLD, r.x + r.w / 2, r.y + r.h / 2, cap, line, PAGE_TEXT, 0);
	if (!many) return;
	newerRect = (SDL_Rect) { r.x, r.y, r.w / 3, r.h }, olderRect = (SDL_Rect) { r.x + r.w - r.w / 3, r.y, r.w / 3, r.h };
	for (int k = 0; k < 2; ++k) {
		bool end = k ? backupAt == nBackups - 1 : backupAt == 0;
		SDL_Color c = PAGE_TEXT;
		c.a = end ? 70 : 255;
		ui_font_text(scr, TF_BOLD, k ? r.x + r.w - aw / 2 : r.x + aw / 2, r.y + r.h / 2, px * 6, k ? "\u203A" : "\u2039", c, 0);
	}
}

/* under the right grid's pill: VMU Pro and Backups, L2 and R2 at their ends (the owner, Dec 29, 2026) */
static void draw_halves(int scr, SDL_Rect r) {
	int px = (int) ui_px(scr), gap = px * 2, kw = SDL_min(px * 34, (r.w - gap) / 2 - page_shoulder_w(scr, r.h));
	for (int k = 0; k < 2; ++k) {
		halfRect[k] = (SDL_Rect) { r.x + r.w / 2 + (k ? gap / 2 : -gap / 2 - kw), r.y, kw, r.h };
		page_button(scr, halfRect[k], k ? tr("Backups") : "VMU Pro", false, on_backups() == (k == 1), false);
	}
	page_shoulders2(scr, halfRect[0], halfRect[1]);
}

/* a side's grid, as the Dreamcast's file manager: COLS across, its saves'
 * icons with their blocks, the empty places faint; the chosen save on a key */
static void draw_grid(int scr, int s, SDL_Rect area) {
	int px = (int) ui_px(scr);
	const Card* c = side_card(s);
	bool old = s == PRO && on_backups();
	int n = saves_of(c), gap = px * 2;
	int size = icon_px((area.w - gap * (COLS - 1)) / COLS);
	int gw = COLS * size + (COLS - 1) * gap, x0 = area.x + (area.w - gw) / 2;
	bool chosen = !onSync && !onHead && !asking && !menu && !confirming && selSide == s;
	if (chosen) {
		int row = selSave / COLS;
		if (row < gridTop[s]) gridTop[s] = row;
		if (row >= gridTop[s] + ROWS_SHOWN) gridTop[s] = row - ROWS_SHOWN + 1;
	}
	/* (the chosen one last: its glow and its dot are over the saves beside it. The owner, Dec 29, 2026.
	 * Under a question none is, the question's key is the chosen one) */
	const int shownN = COLS * ROWS_SHOWN, last = (chosen || (menu && selSide == s)) && selSave < n ? selSave - gridTop[s] * COLS : -1;
	for (int j = 0; j <= shownN; ++j) {
		int k = j < shownN ? j : last;
		if (k < 0 || (j < shownN && k == last)) continue;
		int i = gridTop[s] * COLS + k;
		SDL_Rect d = { x0 + (k % COLS) * (size + gap), area.y + (k / COLS) * (size + gap), size, size };
		cellRect[s][k] = d, cellSave[s][k] = i < n ? i : -1;
		if (i >= n) {
			ui_fill_round(scr, d, ui_theme_light() ? (SDL_Color) { 220, 222, 230, 255 } : (SDL_Color) { 34, 36, 46, 255 }, px);
			continue;
		}
		int m = px * 2;
		if (k == last) ui_key(scr, (SDL_Rect) { d.x - m, d.y - m, d.w + 2 * m, d.h + 2 * m }, px * 2, KEY_SEL);
		icon_cell(scr, c->icon[i], c->hasIcon[i], d, c->card->files[i].blocks);
		if (save_newer(s, i)) draw_newer(scr, d);
	}
	/* under it: how full it is, or why there's nothing */
	SDL_Rect full = { x0, area.y + ROWS_SHOWN * (size + gap) + px * 2, gw, px * 9 };
	const char* none = s == PRO && !old && !linkOk ? (job_busy() ? tr("Reading...") : tr("Not connected")) : !c || !c->data ? tr("No card") : !c->card || !c->card->ok ? tr("Not a VMU card") : NULL;
	if (!none) draw_full(scr, full, 200 - c->card->free_blocks);
	else if (!old || nBackups) ui_font_text(scr, TF_BODY, x0 + gw / 2, full.y + full.h / 2, px * 4, none, PAGE_DIM, 0);
	SDL_Rect row = { x0, full.y + full.h + px * 4, gw, px * 12 };
	if (s == PRO) draw_halves(scr, (SDL_Rect) { row.x, row.y, row.w, px * 11 });
	/* (more saves than fit; of two discs' cards, which one is in use) */
	char t[100] = "";
	if (s == PRO) row.y += px * 11;
	if (n > shownN) snprintf(t, sizeof(t), tr("%d saves"), n);
	if (s == DUO && nGames && games[cur[DUO]].g.other[0] && !games[cur[DUO]].g.unsure) {
		size_t l = strlen(t);
		snprintf(t + l, sizeof(t) - l, "%s%s", l ? " \u00B7 " : "", games[cur[DUO]].viewAlt ? tr("not used") : tr("in use"));
	}
	if (t[0]) ui_font_text(scr, TF_BODY, x0 + gw / 2, row.y + px * 3, px * 4, t, PAGE_DIM, 0);
}

/* a game picker: L1 and R1 at its ends, the game's name between, "1 of 4" under it */
static void draw_picker(int scr, int s, SDL_Rect r) {
	int px = (int) ui_px(scr);
	if (!nGames) return;
	const Game* g = &games[cur[s]];
	int cap = px * 5, w = ui_font_width(TF_BOLD, cap, g->g.name);
	if (w > r.w - px * 4 && w > 0) cap = SDL_max(cap * (r.w - px * 4) / w, cap * 55 / 100);
	ui_font_text(scr, TF_BOLD, r.x + r.w / 2, r.y + r.h / 2 - px * 2, cap, g->g.name, PAGE_TEXT, 0);
	char of[40];
	snprintf(of, sizeof(of), tr("%d of %d"), cur[s] + 1, nGames);
	ui_font_text(scr, TF_BODY, r.x + r.w / 2, r.y + r.h / 2 + px * 5, px * 3, of, PAGE_DIM, 0);
	page_shoulders(scr, r, r);
	int sw = page_shoulder_w(scr, r.h);
	prevRect[s] = (SDL_Rect) { r.x - sw, r.y, sw, r.h }, nextRect[s] = (SDL_Rect) { r.x + r.w, r.y, sw, r.h };
}

/* over the right grid: the backup shown; or On the VMU Pro, its channels as tabs, 1, 2... when the game has
 * more than one */
static void draw_tabs(int scr, SDL_Rect r) {
	int px = (int) ui_px(scr);
	for (int k = 0; k < MAX_CH; ++k) tabRect[k] = (SDL_Rect) { 0, 0, 0, 0 };
	if (on_backups()) {
		backups_read();
		draw_backup_line(scr, r);
		return;
	}
	olderRect = newerRect = (SDL_Rect) { 0, 0, 0, 0 };
	ui_font_text(scr, TF_BOLD, r.x, r.y + r.h / 2 + px / 2, px * 4, tr("On the VMU Pro"), PAGE_DIM, -1);
	if (!nGames || games[cur[PRO]].nCh < 2) return;
	int n = games[cur[PRO]].nCh, gap = px, x = r.x + ui_font_width(TF_BOLD, px * 4, tr("On the VMU Pro")) + px * 4, tw = SDL_min(px * 10, (r.x + r.w - x - gap * (n - 1)) / n);
	for (int k = 0; k < n; ++k) {
		tabRect[k] = (SDL_Rect) { x + k * (tw + gap), r.y, tw, r.h };
		char num[4];
		snprintf(num, sizeof(num), "%d", k + 1);
		page_button(scr, tabRect[k], num, head_on(PRO) && k == ch, k == ch, false);
	}
}

/* a game's two cards on the Duo, one a disc, as tabs in the discs' order (#259) */
static void draw_duo_tabs(int scr, SDL_Rect r) {
	int px = (int) ui_px(scr);
	duoTab[0] = duoTab[1] = (SDL_Rect) { 0, 0, 0, 0 };
	if (!nGames || !games[cur[DUO]].g.other[0]) return;
	const Game* g = &games[cur[DUO]];
	int tw = SDL_min(px * 24, (r.w - px * 2) / 2);
	bool turned = g->g.disc[1] < g->g.disc[0]; /* (the one in use is the later disc's) */
	for (int k = 0; k < 2; ++k) { /* (k 0: the one in use) */
		SDL_Rect t = { r.x + (k != turned) * (tw + px * 2), r.y, tw, r.h };
		char name[40];
		duoTab[k] = t;
		page_button(scr, t, discset_name(g->g.set, g->g.disc[k], name, sizeof(name)), head_on(DUO) && k == g->viewAlt, k == g->viewAlt, false);
	}
}

/* the list's screen: the heading, the game, the two grids, which way the card goes, the strip */
static void draw_main(int scr) {
	int px = (int) ui_px(scr);
	page_begin(scr, "", -1); /* (its own heading: the host leaves pages' out where the other screen names them) */
	SDL_Rect p = page_panel(scr);
	ui_label(scr, p.x + p.w / 2, p.y + px * 10, px * 8, tr("VMU Manager"), PAGE_TEXT);
	char line[200];
	pthread_mutex_lock(&jobLock);
	snprintf(line, sizeof(line), "%s", linkLine);
	pthread_mutex_unlock(&jobLock);
	ui_font_text(scr, TF_BODY, p.x + p.w / 2, p.y + px * 18, px * 3, line, linkOk || job_busy() ? PAGE_DIM : UI_WARN, 0);

	int mid = p.x + p.w / 2, gapMid = px * 14;
	SDL_Rect left = { p.x + px * 6, 0, mid - gapMid / 2 - (p.x + px * 6), 0 };
	SDL_Rect right = { mid + gapMid / 2, 0, p.x + p.w - px * 6 - (mid + gapMid / 2), 0 };
	int y = p.y + px * 24, sw = page_shoulder_w(scr, px * 14);
	if (ownPickers) {
		/* (B: each side picks its own game) */
		draw_picker(scr, DUO, (SDL_Rect) { left.x + sw, y, left.w - 2 * sw, px * 14 });
		draw_picker(scr, PRO, (SDL_Rect) { right.x + sw, y, right.w - 2 * sw, px * 14 });
	} else {
		draw_picker(scr, DUO, (SDL_Rect) { mid - px * 50, y, px * 100, px * 14 }); /* (L1 and R1 close to the name) */
	}
	y += px * 20;
	ui_font_text(scr, TF_BOLD, left.x, y, px * 4, tr("On the Duo"), PAGE_DIM, -1);
	int dw = ui_font_width(TF_BOLD, px * 4, tr("On the Duo")) + px * 4;
	draw_duo_tabs(scr, (SDL_Rect) { left.x + dw, y - px * 4, left.w - dw, px * 8 });
	draw_tabs(scr, (SDL_Rect) { right.x, y - px * 5, right.w, px * 9 });
	y += px * 6;
	left.y = right.y = y;
	PageButtons b = page_buttons(scr);
	left.h = right.h = b.back.y - px * 4 - y;
	draw_grid(scr, DUO, left);
	draw_grid(scr, PRO, right);
	/* which way this game's card goes at the sync (channel 1: the Duo's card's) */
	if (nGames && !ownPickers && ch == 0 && linkOk && !on_backups()) {
		const Game* g = &games[cur[DUO]];
		int dir = game_dir(g), size = icon_px((left.w - px * 2 * (COLS - 1)) / COLS);
		SDL_Color ac = g->act == VMUSYNC_ASK ? UI_WARN : ui_value_color(false);
		if (g->g.unsure) ui_font_text(scr, TF_BOLD, mid, y + size / 2, px * 7, "?", UI_WARN, 0);
		else if (dir) arrow(scr, mid, y + size / 2, gapMid - px * 4, dir, ac);
		else if (g->act == VMUSYNC_ASK && !g->notNow) ui_font_text(scr, TF_BOLD, mid, y + size / 2, px * 7, "?", ac, 0);
		else if (g->act == VMUSYNC_NOTHING && (saves_of(&g->duo) || saves_of(&g->pro[0])))
			ui_font_text(scr, TF_BOLD, mid, y + size / 2, px * 7, "=", ac, 0);
	}

	backRect = b.back, syncRect = b.next;
	bool under = asking || confirming; /* (a question over the page: its keys can't be used) */
	page_button(scr, b.back, tr("Back"), false, false, under);
	int n = to_copy(), q = to_ask();
	char t[240];
	if (status[0]) snprintf(t, sizeof(t), "%s", status);
	else if (nGames && games[cur[DUO]].g.unsure) snprintf(t, sizeof(t), "%s", tr("Two of its discs have a card: A on a save, then Use this card, for the one the game should use."));
	else if (on_backups()) snprintf(t, sizeof(t), "%s", nBackups ? tr("Put back the whole card, or A on one of its saves to copy only that.") : tr("A copy is kept here before a card is replaced, and before a save state brings an older one back."));
	else if (!linkOk) snprintf(t, sizeof(t), "%s", tr("The Duo's cards can be sorted without the VMU Pro."));
	else if (n) snprintf(t, sizeof(t), n == 1 ? tr("1 game's card to copy. What a sync replaces is kept: the newest 5 of each card.")
	                                          : tr("%d games' cards to copy. What a sync replaces is kept: the newest 5 of each card."), n);
	else if (q) snprintf(t, sizeof(t), "%s", q == 1 ? tr("1 game needs your choice: Sync asks.") : tr("Some games need your choice: Sync asks."));
	else snprintf(t, sizeof(t), "%s", tr("Nothing to copy."));
	int cap = px * 4, h;
	while ((h = ui_font_wrap_height(TF_BODY, b.middle.w - px * 4, cap, t)) > b.middle.h + px * 4 && cap > px * 2) cap = cap * 9 / 10; /* (smaller till it fits: the Thor's narrower screen) */
	ui_font_wrap(scr, TF_BODY, b.middle.x + px * 2, b.middle.y + b.middle.h / 2 - h / 2, b.middle.w - px * 4, cap, t, PAGE_DIM);
	bool busy = job_busy();
	bool onNext = onSync && !asking && !menu && !confirming, put = on_backups();
	if (put) page_button(scr, b.next, busy ? tr("Working...") : tr("Put back"), onNext, !busy && !under && can_put_back(), under || busy || !can_put_back());
	else page_button(scr, b.next, busy ? tr("Working...") : linkOk ? tr("Sync") : tr("Find VMU Pro"), onNext,
	            !busy && !under && (n > 0 || q > 0 || !linkOk), under || busy || (linkOk && n == 0 && q == 0));
	ui_inactive(under); /* (page_button leaves it off) */
}

/* a line at x, smaller when it's wider than w */
static void fit_line(int scr, int face, int x, int y, int w, int cap, const char* t, SDL_Color c) {
	int tw = ui_font_width(face, cap, t);
	if (tw > w && tw > 0) cap = SDL_max(cap * w / tw, cap * 55 / 100);
	ui_font_text(scr, face, x, y, cap, t, c, -1);
}

/* the other screen (#207, DC-24): black in both themes as the console menu's; the chosen save as the
 * Dreamcast's file manager describes it, large, how the two sides stand under it; and the VMU */
static void draw_detail(int scr) {
	int px = (int) ui_px(scr);
	SDL_Rect r = screens[scr].rect, all = { 0, 0, r.w, r.h };
	const SDL_Color ink = { 244, 244, 250, 255 }, dim = { 150, 150, 178, 255 };
	ui_dark_layer(scr, all);
	ui_fill(scr, all, (SDL_Color) { 0, 0, 0, 255 });
	const Card* c = side_card(selSide);
	const bool old = selSide == PRO && on_backups();
	int n = saves_of(c), x = px * 16, w = r.w * 48 / 100 - x;
	const VmuFile* f = n && selSave < n && !onSync ? &c->card->files[selSave] : NULL;
	uint32_t icon[VMU_ICON * VMU_ICON];
	vmushow_icon(f && vmucard_icon(c->data, c->len, f, icon) ? icon : NULL);
	vmushow_draw(scr);
	/* (what A does: with no save there, nothing) */
	const char* use = onSync ? (on_backups() ? N_("Put back") : linkOk ? N_("Sync") : N_("Find")) : N_("Options");
	bool can = (f && !onHead) || (onSync && (!on_backups() || can_put_back()));
	SDL_Rect pill = !nGames ? page_pill(scr, PH_B, N_("Back"), -1)
	              : asking || menu || confirming ? page_pill(scr, PH_A, N_("Choose"), PH_B, N_("Cancel"), -1)
	              : can ? page_pill(scr, PH_A, use, PH_LR, N_("Game"), PH_B, N_("Back"), -1)
	                    : page_pill(scr, PH_LR, N_("Game"), PH_B, N_("Back"), -1);
	if (!nGames) {
		ui_font_wrap(scr, TF_BOLD, x, r.h / 2 - px * 10, w, px * 9, tr("No Dreamcast games in the list."), ink);
		return;
	}
	const Game* g = &games[cur[selSide]];
	char side[80];
	if (old) snprintf(side, sizeof(side), "%s", tr("In the backup"));
	else if (selSide == PRO && g->nCh > 1) snprintf(side, sizeof(side), tr("On the VMU Pro, card %d"), ch + 1);
	else snprintf(side, sizeof(side), "%s", selSide == PRO ? tr("On the VMU Pro") : tr("On the Duo"));
	if (f) {
		const char* title = f->desc[0] ? f->desc : f->name;
		int size = icon_px(px * 32), cap = px * 10, th;
		while ((th = ui_font_wrap_height(TF_BOLD, w, cap, title)) > px * 32 && cap > px * 5) cap -= SDL_max(1, px / 2);
		int y = (r.h - (size + px * 41 + th)) / 2 - px * 2, gx = x + size + px * 6;
		icon_cell(scr, c->icon[selSave], c->hasIcon[selSave], (SDL_Rect) { x, y, size, size }, -1);
		fit_line(scr, TF_BOLD, gx, y + size / 2 - px * 5, x + w - gx, px * 6, g->g.name, ink);
		fit_line(scr, TF_BODY, gx, y + size / 2 + px * 5, x + w - gx, px * 5, side, dim);
		y = ui_font_wrap(scr, TF_BOLD, x, y + size + px * 9, w, cap, title, ink);
		ui_fill_round(scr, (SDL_Rect) { x, y + px * 3, px * 30, px * 2 }, ui_accent_color(AC_SEL_MID), px);
		char date[40], l1[64], l2[64];
		save_date(f, date, sizeof(date));
		snprintf(l1, sizeof(l1), f->blocks == 1 ? tr("%s   1 block") : tr("%s   %d blocks"), date, f->blocks);
		snprintf(l2, sizeof(l2), "%s   %s", f->name, f->title);
		fit_line(scr, TF_BODY, x, y + px * 14, w, px * 5, l1, ink);
		fit_line(scr, TF_BODY, x, y + px * 23, w, px * 5, l2, dim);
		if (save_newer(selSide, selSave)) fit_line(scr, TF_BOLD, x, y + px * 32, w, px * 5, selSide == DUO ? tr("Newer than the VMU Pro's") : tr("Newer than the Duo's"), ui_value_color(false));
	} else {
		/* (Sync or Put back chosen: what it does) */
		const char *head = g->g.name, *under = NULL;
		if (onSync) under = on_backups() ? tr("Puts the whole card back. The card it replaces is kept in the backups.") : linkOk ? tr("Sync copies each game's card the way shown between its grids.") : NULL;
		else if (old && !nBackups) head = tr("No backups yet"), under = g->g.name;
		else if (selSide == PRO && !old && !linkOk) head = tr("Not connected"), under = g->g.name;
		else if (!c || !c->data) head = tr("No card yet"), under = selSide == DUO ? tr("The game makes its card the first time it saves.") : g->g.name;
		else head = tr("No saves"), under = g->g.name;
		int cap = px * 13, th;
		while ((th = ui_font_wrap_height(TF_BOLD, w, cap, head)) > px * 40 && cap > px * 6) cap -= SDL_max(1, px / 2);
		int y = ui_font_wrap(scr, TF_BOLD, x, r.h / 2 - px * 8 - th / 2, w, cap, head, ink);
		ui_fill_round(scr, (SDL_Rect) { x, y + px * 3, px * 30, px * 2 }, ui_accent_color(AC_SEL_MID), px);
		if (under) ui_font_wrap(scr, TF_BODY, x, y + px * 11, w, px * 5, under, dim);
	}
	/* how the two sides stand, left of the hints: the cards a sync uses, not another channel's or the other disc's */
	const Game* now = &games[cur[DUO]];
	if (on_backups() && nBackups) fit_line(scr, TF_BOLD, x, pill.y + pill.h / 2, pill.x - px * 4 - x, px * 5, backup_why(&backups[backupAt]), dim);
	if (!linkOk || on_backups() || ch != 0 || (now->viewAlt && !now->g.unsure)) return;
	const char* words = sides_words(now);
	static const char* said;
	if (words != said) said = words, fprintf(stderr, "vmusync: %s: says \"%s\"\n", now->id, words);
	fit_line(scr, TF_BOLD, x, pill.y + pill.h / 2, pill.x - px * 4 - x, px * 5, words, now->g.unsure || (now->act == VMUSYNC_ASK && !now->notNow) ? UI_WARN : ui_value_color(false));
}

/* A on a save: what can be done with it (the organizer, #174) */
enum { MI_COPY, MI_MOVE, MI_ACROSS, MI_USE, MI_DELETE, MI_CANCEL, MI_TO_PRO /* (a backup's, MI_COPY to the Duo) */ };
static int menu_items(int out[6]) {
	const Game* g = &games[cur[selSide]];
	bool two = selSide == DUO && g->g.other[0];
	int n = 0;
	if (selSide == PRO && on_backups()) { /* (a backup itself never changes) */
		out[n++] = MI_COPY;
		if (linkOk) out[n++] = MI_TO_PRO;
		out[n++] = MI_CANCEL;
		return n;
	}
	out[n++] = MI_COPY, out[n++] = MI_MOVE;
	if (two) out[n++] = MI_ACROSS;                              /* (onto the other disc's card, #259) */
	if (two && (g->viewAlt || g->g.unsure)) out[n++] = MI_USE;
	out[n++] = MI_DELETE, out[n++] = MI_CANCEL;
	return n;
}

static const char* menu_item(int item, char* buf, size_t n) {
	const Game* g = &games[cur[selSide]];
	switch (item) {
	case MI_COPY: snprintf(buf, n, "%s", selSide == DUO ? tr("Copy to the VMU Pro") : tr("Copy to the Duo")); break;
	case MI_MOVE: snprintf(buf, n, "%s", selSide == DUO ? tr("Move to the VMU Pro") : tr("Move to the Duo")); break;
	case MI_ACROSS: snprintf(buf, n, tr("Copy to Disc %d's card"), g->g.disc[g->viewAlt ? 0 : 1]); break;
	case MI_USE: snprintf(buf, n, "%s", tr("Use this card")); break;
	case MI_DELETE: snprintf(buf, n, "%s", tr("Delete")); break;
	case MI_TO_PRO: snprintf(buf, n, "%s", tr("Copy to the VMU Pro")); break;
	default: snprintf(buf, n, "%s", tr("Cancel")); break;
	}
	return buf;
}

static void draw_menu(int scr) {
	if (!menu || !nGames) return;
	int px = (int) ui_px(scr);
	int k = selSave - gridTop[selSide] * COLS;
	if (k < 0 || k >= COLS * ROWS_SHOWN) return;
	SDL_Rect cell = cellRect[selSide][k], p = page_panel(scr);
	int items[6], n = menu_items(items);
	int w = px * 70, rowH = px * 14, h = rowH * n + px * 6;
	for (int i = 0; i < n; ++i) { /* (as wide as its longest words) */
		char b[64];
		w = SDL_max(w, ui_font_width(TF_BOLD, px * 5, menu_item(items[i], b, sizeof(b))) + px * 16);
	}
	int x = selSide == DUO ? cell.x + cell.w + px * 4 : cell.x - px * 4 - w;
	x = SDL_max(p.x + px * 4, SDL_min(x, p.x + p.w - px * 4 - w));
	int y = SDL_max(p.y + px * 4, SDL_min(cell.y, p.y + p.h - px * 4 - h));
	ui_panel(scr, (SDL_Rect) { x, y, w, h }, px * 3);
	bool noPro = !linkOk && !(selSide == PRO && on_backups());
	for (int i = 0; i < n; ++i) {
		SDL_Rect r = { x + px * 3, y + px * 3 + i * rowH, w - px * 6, rowH - px };
		bool off = noPro && (items[i] == MI_COPY || items[i] == MI_MOVE || (items[i] == MI_DELETE && selSide == PRO)); /* (the VMU Pro's side needs it there) */
		if (i == menuSel) ui_key(scr, r, px * 3, KEY_SEL);
		char b[64];
		ui_inactive(off);
		ui_font_text(scr, TF_BOLD, r.x + px * 5, r.y + r.h / 2, px * 5, menu_item(items[i], b, sizeof(b)), off ? PAGE_DIM : PAGE_TEXT, -1);
		ui_inactive(false);
	}
}

/* the question where both changed: which card both sides keep */
static void draw_ask(int scr) {
	if (!asking || !nGames) return;
	const Game* g = &games[cur[DUO]];
	int px = (int) ui_px(scr), ky;
	const char* why = g->why == WHY_NEVER ? tr("Both have saves, and they haven't been synced before. Which card should both have?")
	                : g->why == WHY_EMPTIED_DUO ? tr("Its saves were deleted on the Duo since the last sync. Delete them on the VMU Pro too, or bring the VMU Pro's back to the Duo?")
	                : g->why == WHY_EMPTIED_PRO ? tr("Its saves were deleted on the VMU Pro since the last sync. Delete them on the Duo too, or send the Duo's back to the VMU Pro?")
	                                            : tr("Both changed since the last sync. Which card should both have?");
	SDL_Rect q = page_question(scr, g->g.name, why, tr("The card replaced is kept in the backups."), &ky);
	/* (the first key makes both the Duo's card, the second the VMU Pro's) */
	const char* keys[3] = { N_("Keep the Duo's"), N_("Keep the VMU Pro's"), N_("Not now") };
	if (g->why == WHY_EMPTIED_DUO) keys[0] = N_("Delete on the VMU Pro"), keys[1] = N_("Bring it back");
	if (g->why == WHY_EMPTIED_PRO) keys[0] = N_("Send it back"), keys[1] = N_("Delete on the Duo");
	int gap = px * 4, kw = (q.w - px * 12 - gap * 2) / 3, kh = px * 16;
	for (int k = 0; k < 3; ++k) {
		SDL_Rect kr = { q.x + px * 6 + k * (kw + gap), ky, kw, kh };
		askRect[k] = kr;
		page_button(scr, kr, tr(keys[k]), askSel == k, false, false);
		if (k < 2) {
			const Card* c = k == 0 ? &g->duo : &g->pro[0];
			int n = saves_of(c);
			char what[80], date[40] = "";
			long long newest = n ? vmucard_newest(c->card) : 0;
			for (int i = 0; i < n; ++i) {
				const VmuFile* f = &c->card->files[i];
				long long t = ((((f->year * 100LL + f->month) * 100 + f->day) * 100 + f->hour) * 100 + f->minute) * 100 + f->second;
				if (t == newest) save_date(f, date, sizeof(date));
			}
			if (n == 0) snprintf(what, sizeof(what), "%s", tr("No saves"));
			else if (n == 1) snprintf(what, sizeof(what), tr("1 save, %s"), date);
			else snprintf(what, sizeof(what), tr("%d saves, the newest %s"), n, date);
			ui_font_text(scr, TF_BODY, kr.x + kr.w / 2, ky + kh + px * 6, px * 3, what, PAGE_DIM, 0);
		}
	}
}

/* What's asked before a save is deleted, or replaced from a backup, or a whole card is put back: its keys, the
 * first (amber for a deletion) does it, the last is Cancel; put back, one for each side it can go to */
static int confirm_keys(void) {
	return confirming == CONFIRM_PUT && linkOk ? 3 : 2;
}
static void draw_confirm(int scr) {
	if (!confirming || !nGames) return;
	const Card* c = side_card(selSide);
	const VmuFile* f = saves_of(c) && selSave < saves_of(c) ? &c->card->files[selSave] : NULL;
	const char *keys[3] = { tr("Delete"), tr("Cancel") }, *note = tr("It's kept in the backups.");
	char why[300], date[60];
	int px = (int) ui_px(scr), ky, n = confirm_keys();
	if (confirming == CONFIRM_PUT) {
		backup_date(&backups[backupAt], date, sizeof(date));
		int k = saves_of(backup_card());
		snprintf(why, sizeof(why), trn("Put the card of %s back, with its %d save? The whole card is replaced.", "Put the card of %s back, with its %d saves? The whole card is replaced.", k), date, k);
		note = tr("The card replaced is kept in the backups.");
		keys[0] = n == 3 ? tr("On the Duo") : tr("Put back"), keys[1] = n == 3 ? tr("On the VMU Pro") : tr("Cancel"), keys[2] = tr("Cancel");
	} else if (!f) {
		return;
	} else if (confirming == CONFIRM_REPLACE) {
		snprintf(why, sizeof(why), replaceTo == DUO ? tr("The Duo's card has %s already. Replace it with the backup's?") : tr("The VMU Pro's card has %s already. Replace it with the backup's?"), f->desc[0] ? f->desc : f->name);
		note = tr("The card as it is now is kept in the backups."), keys[0] = tr("Replace");
	} else {
		snprintf(why, sizeof(why), selSide == DUO ? tr("Delete %s from the Duo's card?") : tr("Delete %s from the VMU Pro's card?"), f->desc[0] ? f->desc : f->name);
	}
	SDL_Rect q = page_question(scr, games[cur[selSide]].g.name, why, note, &ky);
	int gap = px * 4, kw = (q.w - px * 12 - gap * (n - 1)) / n, kh = px * 16;
	for (int k = 0; k < n; ++k) {
		SDL_Rect kr = { q.x + px * 6 + k * (kw + gap), ky, kw, kh };
		confirmRect[k] = kr;
		if (k == 0 && confirmSel == 0 && confirming == CONFIRM_DELETE) ui_key(scr, kr, px * 3, KEY_WARN), ui_label(scr, kr.x + kr.w / 2, kr.y + kr.h / 2, px * 5, keys[k], UI_WARN_INK);
		else page_button(scr, kr, keys[k], confirmSel == k, false, false);
	}
}
static void confirm_use(int k) {
	int what = confirming;
	bool cancel = k == confirm_keys() - 1;
	confirming = CONFIRM_NONE;
	if (cancel) return;
	if (what == CONFIRM_DELETE) delete_save();
	else if (what == CONFIRM_REPLACE) copy_save(replaceTo, false, true);
	else if (what == CONFIRM_PUT) put_back(k == 0 ? DUO : PRO);
}

void vmusync_page_draw(int ls) {
	if (!shown) return;
	/* (under a question the page is dimmed and can't be used: drawn as
	 * inactive, as the theme check reads it) */
	ui_inactive(asking || confirming);
	draw_main(ls);
	ui_inactive(false);
	draw_menu(ls);
	draw_ask(ls);
	draw_confirm(ls);
	if (nScreens > 1) draw_detail(ui_other_screen());
}

/* ---------------------------------------------------------------- input */

static bool hit(SDL_Rect r, int x, int y) {
	return r.w > 0 && x >= r.x && x < r.x + r.w && y >= r.y && y < r.y + r.h;
}

static void pick_game(int s, int to) {
	if (!nGames) return;
	to = (to + nGames) % nGames;
	if (ownPickers) cur[s] = to;
	else cur[DUO] = cur[PRO] = to;
	ch = 0, selSave = 0, gridTop[0] = gridTop[1] = 0, onHead = false;
}

static void choose(int k) {
	Game* g = &games[cur[DUO]];
	if (k == 0) g->act = VMUSYNC_TO_VMUPRO, g->chosen = true;
	else if (k == 1) g->act = VMUSYNC_TO_DUO, g->chosen = true;
	else g->notNow = true;
	asking = false;
	if (syncAfterAsk) sync_all(); /* (the next question, or the sync itself once none is left) */
}

/* the line over a side's grid has something to change */
static bool head_has(int s) {
	if (!nGames) return false;
	return s == DUO ? games[cur[DUO]].g.other[0] != 0 : on_backups() ? nBackups > 1 : games[cur[PRO]].nCh > 1;
}
/* move in the grids: across from one side's last column to the other's first */
static void grid_move(int dx, int dy) {
	int n = saves_of(side_card(selSide)), col = selSave % COLS, row = selSave / COLS;
	if (dx) {
		/* across to the other side where there's no save further this way on
		 * this row (an empty card: at once; the owner, Dec 20, 2026) */
		int next = row * COLS + col + dx;
		if (dx > 0 && selSide == DUO && (col + 1 >= COLS || next >= n)) {
			selSide = PRO;
			int m = saves_of(side_card(PRO));
			selSave = m ? SDL_min(row * COLS, m - 1) : 0;
			return;
		}
		if (dx < 0 && selSide == PRO && col == 0) {
			selSide = DUO;
			int m = saves_of(side_card(DUO));
			selSave = m ? SDL_min(row * COLS + COLS - 1, m - 1) : 0;
			return;
		}
		col = SDL_max(0, SDL_min(COLS - 1, col + dx));
		selSave = SDL_min(row * COLS + col, SDL_max(0, n - 1));
		return;
	}
	if (dy > 0 && (row + 1) * COLS >= n) {
		onSync = true;
		return;
	}
	if (dy < 0 && onSync) {
		onSync = false;
		return;
	}
	if (dy < 0 && row == 0) { /* (up to the line over it; from the Duo's side, which mostly has none, to the right one's) */
		int s = head_has(selSide) ? selSide : PRO;
		if (head_has(s)) onHead = true, selSave = s == selSide ? selSave : 0, selSide = s;
		return;
	}
	row = SDL_max(0, row + dy);
	selSave = SDL_min(row * COLS + col, SDL_max(0, n - 1));
}

static void use_selected(void) {
	status[0] = 0;
	if (onSync && on_backups()) {
		if (!job_busy() && can_put_back()) confirming = CONFIRM_PUT, confirmSel = 0;
		return;
	}
	if (onSync) {
		sync_all();
		return;
	}
	if (nGames && saves_of(side_card(selSide))) menu = true, menuSel = 0;
	else if (nGames && !on_backups() && games[cur[DUO]].act == VMUSYNC_ASK) asking = true, askSel = games[cur[DUO]].why == WHY_EMPTIED_DUO ? 1 : 0;
}

static void menu_use(int k) {
	int items[6], n = menu_items(items);
	menu = false;
	if (k < 0 || k >= n) return;
	if (items[k] == MI_COPY) copy_save(selSide == DUO ? PRO : DUO, false, false);
	else if (items[k] == MI_TO_PRO) copy_save(PRO, false, false);
	else if (items[k] == MI_MOVE) copy_save(selSide == DUO ? PRO : DUO, true, false);
	else if (items[k] == MI_ACROSS) copy_across();
	else if (items[k] == MI_USE) use_card();
	else if (items[k] == MI_DELETE) confirming = CONFIRM_DELETE, confirmSel = 1;
}

/* the right half shows this from now on; the chosen save is its first */
static void show_half(int h) {
	if (on_backups() == (h == HALF_BACKUPS) && half != HALF_AUTO) return;
	half = h, gridTop[PRO] = 0, status[0] = 0, onHead = false;
	if (selSide == PRO) selSave = 0;
	fprintf(stderr, "vmusync: the right half: %s\n", on_backups() ? "backups" : "the VMU Pro");
	if (h == HALF_PRO && !looked) read_all(), job_poll();
}
static void step_backup(int by) {
	int to = backupAt + by;
	if (!by || to < 0 || to >= nBackups) return;
	backupAt = to, gridTop[PRO] = 0, status[0] = 0;
	if (selSide == PRO) selSave = 0;
}

bool vmusync_page_input(int ls) {
	if (!shown) return false;
	job_poll();
	Pointer p;
	int tapped = -1; /* a hint on the other screen: as its button */
#define PRESSED(b) (btn_pressed(b) || tapped == (b))
	while (ui_next_pointer(&p)) {
		if (nScreens > 1 && p.screen == ui_other_screen()) {
			int hint = page_pill_tapped(&p);
			if (hint >= 0) tapped = hint == PH_A ? B_A : hint == PH_B ? B_B : -1;
			else vmushow_touch(&p);
			continue;
		}
		if (p.kind != 1 || p.screen != ls) continue;
		if (asking) {
			for (int k = 0; k < 3; ++k)
				if (hit(askRect[k], p.x, p.y)) askSel = k, choose(k);
			continue;
		}
		if (confirming) {
			for (int k = 0, n = confirm_keys(); k < n && confirming; ++k)
				if (hit(confirmRect[k], p.x, p.y)) confirm_use(k);
			continue;
		}
		if (menu) {
			menu = false;
			continue;
		}
		if (hit(backRect, p.x, p.y)) {
			vmusync_page_close();
			return false;
		}
		if (hit(syncRect, p.x, p.y)) onSync = true, onHead = false, use_selected();
		for (int s = 0; s < 2; ++s) {
			if (hit(prevRect[s], p.x, p.y)) pick_game(s, cur[s] - 1);
			if (hit(nextRect[s], p.x, p.y)) pick_game(s, cur[s] + 1);
			for (int k = 0; k < COLS * ROWS_SHOWN; ++k)
				if (cellSave[s][k] >= 0 && hit(cellRect[s][k], p.x, p.y)) {
					bool again = selSide == s && selSave == cellSave[s][k] && !onSync;
					selSide = s, selSave = cellSave[s][k], onSync = onHead = false;
					if (again) use_selected();
				}
		}
		for (int k = 0; k < 2; ++k)
			if (hit(halfRect[k], p.x, p.y)) show_half(k ? HALF_BACKUPS : HALF_PRO);
		if (on_backups() && hit(newerRect, p.x, p.y)) step_backup(-1);
		if (on_backups() && hit(olderRect, p.x, p.y)) step_backup(1);
		for (int k = 0; k < MAX_CH; ++k)
			if (hit(tabRect[k], p.x, p.y)) ch = k, selSide = PRO, selSave = 0;
		for (int k = 0; k < 2; ++k)
			if (hit(duoTab[k], p.x, p.y)) games[cur[DUO]].viewAlt = k == 1, selSide = DUO, selSave = 0, gridTop[DUO] = 0;
	}
	const bool back = PRESSED(B_B) || btn_released(B_HOME); /* (the device's own Back: as B, as on every page) */
	if (asking) {
		if (btn_pressed(B_LEFT) && askSel > 0) --askSel;
		if (btn_pressed(B_RIGHT) && askSel < 2) ++askSel;
		if (PRESSED(B_A)) choose(askSel);
		if (back) asking = false, syncAfterAsk = false;
		return true;
	}
	if (confirming) {
		if (btn_pressed(B_LEFT) && confirmSel > 0) --confirmSel;
		if (btn_pressed(B_RIGHT) && confirmSel < confirm_keys() - 1) ++confirmSel;
		if (PRESSED(B_A)) confirm_use(confirmSel);
		else if (back) confirming = CONFIRM_NONE;
		return true;
	}
	if (menu) {
		if (btn_pressed(B_UP) && menuSel > 0) --menuSel;
		int items[6];
		if (btn_pressed(B_DOWN) && menuSel < menu_items(items) - 1) ++menuSel;
		if (PRESSED(B_A)) menu_use(menuSel);
		if (back) menu = false;
		return true;
	}
	int ps = ownPickers ? selSide : DUO;
	if (btn_pressed(B_L)) pick_game(ps, cur[ps] - 1);
	if (btn_pressed(B_R)) pick_game(ps, cur[ps] + 1);
	if (btn_pressed(B_L2)) show_half(HALF_PRO);
	if (btn_pressed(B_R2)) show_half(HALF_BACKUPS);
	if (onHead) {
		int by = btn_pressed(B_RIGHT) - btn_pressed(B_LEFT);
		if (by && selSide == DUO) {
			/* (the discs in their order: g.disc[0] is the one in use) */
			Game* g = &games[cur[DUO]];
			g->viewAlt = (by > 0) != (g->g.disc[1] < g->g.disc[0]), selSave = 0, gridTop[DUO] = 0;
		} else if (by && on_backups()) step_backup(by);
		else if (by && ch + by >= 0 && ch + by < games[cur[PRO]].nCh) ch += by, selSave = 0, gridTop[PRO] = 0;
		if (btn_pressed(B_DOWN) || PRESSED(B_A)) {
			onHead = false;
			return true;
		}
		if (!back) return true;
	}
	if (btn_pressed(B_LEFT) && !onSync) grid_move(-1, 0);
	if (btn_pressed(B_RIGHT) && !onSync) grid_move(1, 0);
	if (btn_pressed(B_UP)) grid_move(0, -1);
	if (btn_pressed(B_DOWN) && !onSync) grid_move(0, 1);
	if (PRESSED(B_A)) use_selected();
	if (btn_pressed(B_Y) && nGames && !on_backups() && games[cur[DUO]].act == VMUSYNC_ASK && linkOk) asking = true, askSel = games[cur[DUO]].why == WHY_EMPTIED_DUO ? 1 : 0;
	if (back) {
		vmusync_page_close();
		return false;
	}
	return true;
#undef PRESSED
}
