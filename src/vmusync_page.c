#include "vmusync_page.h"

#include "gamepage.h"
#include "i18n.h"
#include "page.h"
#include "textfont.h"
#include "ui.h"
#include "vmucard.h"
#include "vmupro.h"
#include "vmusync.h"

#include <errno.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>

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
static bool shown, asking, menu, confirming;
static int askSel, menuSel, confirmSel;
/* what's chosen: the game on each side (the same unless each side picks
 * its own), the VMU Pro's channel, the side and the save in its grid, or
 * the bottom strip's Sync */
static int cur[2], ch, selSide, selSave, gridTop[2];
static bool onSync, ownPickers;
static char status[240];
/* where the last draw put things, for touches */
static SDL_Rect cellRect[2][COLS * ROWS_SHOWN], syncRect, backRect, askRect[3], prevRect[2], nextRect[2], tabRect[MAX_CH], duoTab[2], confirmRect[2];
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
	return getenv("RETRODS_VMUSYNC") && getenv("RETRODS_VMUSYNC")[0];
}

const char* vmusync_page_test_duo(void) {
	static char d[1024];
	return test_value("duo", d, sizeof(d));
}

/* ---------------------------------------------------------------- where things are kept */

/* <state_dir>/vmu-sync: records.txt (the last syncs), vmupro.txt (the VMU
 * Pro's address), backups/ (the newest 5 of each card a sync or the
 * organizer replaced). The test's: its own records file and folders. */
static char dataDir[1100], recPath[1200], backupDir[1200], addrPath[1200];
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

/* a file written whole, through a temporary one renamed over it */
static bool write_whole(const char* path, const uint8_t* data, size_t len) {
	char dir[1200], tmp[1300];
	snprintf(dir, sizeof(dir), "%s", path);
	char* slash = strrchr(dir, '/');
	if (slash) *slash = 0, make_dirs(dir);
	snprintf(tmp, sizeof(tmp), "%s.new", path);
	FILE* f = fopen(tmp, "wb");
	if (!f) return false;
	bool ok = fwrite(data, 1, len, f) == len;
	ok = fclose(f) == 0 && ok;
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
	uint8_t* wData[MAX_WRITES];
	bool wOk[MAX_WRITES];
	/* how it went */
	bool ok;
	char error[160], address[64];
	int done, total; /* (for the page's line: so far, of) */
} Job;

static Job job;
static pthread_mutex_t jobLock = PTHREAD_MUTEX_INITIALIZER;
static bool jobRunning, jobFinished;
static char cfgAddress[64];
static char linkLine[200]; /* the page's line under its heading */
static bool linkOk;

static void job_say(const char* fmt, const char* a) {
	pthread_mutex_lock(&jobLock);
	snprintf(linkLine, sizeof(linkLine), fmt, a);
	pthread_mutex_unlock(&jobLock);
}

/* the job itself: on the test's folder, or over the network */
static void job_run(Job* j) {
	j->ok = true;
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
			const char* id = games[j->wGame[w]].id;
			snprintf(path, sizeof(path), "%s/Dreamcast/%s/%s-%d.vmu", proRoot, id, id, j->wCh[w] + 1);
			j->wOk[w] = write_whole(path, j->wData[w], VMU_CARD_BYTES);
			j->ok = j->ok && j->wOk[w];
		}
		if (!j->ok) snprintf(j->error, sizeof(j->error), "%s", tr("A card couldn't be written."));
		test_value("address", j->address, sizeof(j->address));
		return;
	}
	char addr[64];
	snprintf(addr, sizeof(addr), "%s", j->address);
	if (!addr[0]) {
		job_say("%s", tr("Looking for the VMU Pro on this Wi-Fi network..."));
		if (!vmupro_find(VMUPRO_PORT, 3000, addr, sizeof(addr))) {
			j->ok = false;
			snprintf(j->error, sizeof(j->error), "%s",
			         tr("No VMU Pro found. Open RetroDS Sync on it, on the same Wi-Fi, or type its address in Settings > Integrations."));
			return;
		}
		snprintf(j->address, sizeof(j->address), "%s", addr);
	}
	VmuPro v;
	job_say(tr("Connecting to the VMU Pro at %s..."), addr);
	if (!vmupro_connect(&v, addr, VMUPRO_PORT, 4000)) {
		j->ok = false;
		snprintf(j->error, sizeof(j->error), "%s", v.error);
		return;
	}
	for (int i = 0; j->kind == JOB_READ && i < j->n && j->ok; ++i) {
		job_say(tr("Reading the VMU Pro's cards: %s"), j->id[i]);
		for (int c = 0; c < MAX_CH && j->ok; ++c) {
			long size = vmupro_card_size(&v, j->id[i], c + 1);
			if (size < 0) j->ok = false;
			if (size != VMUPRO_CARD_BYTES) continue;
			uint8_t* d = malloc(VMUPRO_CARD_BYTES);
			if (d && vmupro_card_get(&v, j->id[i], c + 1, d)) j->got[i][c] = d;
			else free(d), j->ok = v.error[0] == 0 && j->ok;
		}
		pthread_mutex_lock(&jobLock);
		j->done = i + 1;
		pthread_mutex_unlock(&jobLock);
	}
	for (int w = 0; j->kind == JOB_WRITE && w < j->nw && j->ok; ++w) {
		job_say(tr("Writing to the VMU Pro: %s"), games[j->wGame[w]].id);
		j->wOk[w] = vmupro_card_put(&v, games[j->wGame[w]].id, j->wCh[w] + 1, j->wData[w]);
		j->ok = j->wOk[w];
	}
	if (!j->ok) snprintf(j->error, sizeof(j->error), "%s", v.error[0] ? v.error : tr("The VMU Pro stopped answering."));
	vmupro_close(&v);
}

static void* job_thread(void* arg) {
	(void) arg;
	job_run(&job);
	pthread_mutex_lock(&jobLock);
	jobFinished = true;
	pthread_mutex_unlock(&jobLock);
	return NULL;
}

static bool job_busy(void) {
	return jobRunning;
}

/* start a job (job filled in but for its address): at once for the test's folder */
static void job_start(void) {
	snprintf(job.address, sizeof(job.address), "%s", cfgAddress);
	job.ok = false, job.error[0] = 0, job.done = 0;
	jobRunning = true, jobFinished = false;
	if (proRoot[0]) {
		job_thread(NULL);
		return;
	}
	pthread_t t;
	if (pthread_create(&t, NULL, job_thread, NULL) != 0) {
		jobRunning = false;
		snprintf(status, sizeof(status), "%s", tr("Couldn't start talking to the VMU Pro."));
		return;
	}
	pthread_detach(t);
}

static void read_all(void) {
	if (job_busy() || !nGames) return;
	memset(&job, 0, sizeof(job));
	job.kind = JOB_READ, job.n = nGames, job.total = nGames;
	for (int i = 0; i < nGames; ++i) snprintf(job.id[i], sizeof(job.id[i]), "%s", games[i].id);
	linkOk = false;
	snprintf(linkLine, sizeof(linkLine), "%s", tr("Looking for the VMU Pro..."));
	job_start();
}

/* a finished job's results onto the page (the frame's thread: textures) */
static void job_poll(void) {
	pthread_mutex_lock(&jobLock);
	bool finished = jobFinished;
	pthread_mutex_unlock(&jobLock);
	if (!jobRunning || !finished) return;
	jobRunning = false;
	if (job.address[0] && strcmp(job.address, cfgAddress)) snprintf(cfgAddress, sizeof(cfgAddress), "%s", job.address);
	if (job.kind == JOB_READ) {
		for (int i = 0; i < job.n && i < nGames; ++i) {
			Game* g = &games[i];
			if (job.ok)
				for (int c = 0; c < MAX_CH; ++c) card_free(&g->pro[c]);
			g->nCh = 1;
			for (int c = 0; c < MAX_CH; ++c) {
				if (!job.ok) {
					free(job.got[i][c]);
					continue;
				}
				card_load(&g->pro[c], job.got[i][c], VMU_CARD_BYTES);
				if (job.got[i][c]) g->nCh = c + 1;
			}
			decide(g);
			static const char* const acts[] = { "nothing", "to the Duo", "to the VMU Pro", "ask", "unreadable" };
			fprintf(stderr, "vmusync: %s: the VMU Pro's %d channel(s), at the sync: %s\n", g->id, g->nCh, acts[g->act]);
		}
		linkOk = job.ok;
		if (job.ok) snprintf(linkLine, sizeof(linkLine), tr("Connected to the VMU Pro at %s"), job.address);
		else snprintf(linkLine, sizeof(linkLine), "%s", job.error);
		fprintf(stderr, "vmusync: the VMU Pro's cards %s (%s)\n", job.ok ? "read" : "not read", job.ok ? job.address : job.error);
		return;
	}
	/* a write: each card written takes the place of the one shown, its sync remembered */
	int wrote = 0;
	for (int w = 0; w < job.nw; ++w) {
		Game* g = &games[job.wGame[w]];
		if (job.wOk[w]) {
			int c = job.wCh[w];
			card_free(&g->pro[c]);
			card_load(&g->pro[c], job.wData[w], VMU_CARD_BYTES);
			if (c + 1 > g->nCh) g->nCh = c + 1;
			if (c == 0 && g->duo.data && g->duo.len == VMU_CARD_BYTES && !memcmp(g->duo.data, job.wData[w], VMU_CARD_BYTES)) {
				VmuSide s;
				vmusync_side(&s, job.wData[w], VMU_CARD_BYTES);
				vmusync_remember(recs, g->key, s.hash, time(NULL));
			}
			decide(g);
			++wrote;
		} else {
			free(job.wData[w]);
		}
	}
	vmusync_records_save(recs, recPath);
	linkOk = job.ok;
	if (job.ok) snprintf(status, sizeof(status), wrote == 1 ? tr("Written to the VMU Pro: 1 card.") : tr("Written to the VMU Pro: %d cards."), wrote);
	else snprintf(status, sizeof(status), tr("Not all written to the VMU Pro: %s"), job.error);
	fprintf(stderr, "vmusync: %d card(s) written to the VMU Pro%s%s\n", wrote, job.ok ? "" : ": ", job.ok ? "" : job.error);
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
	onSync = asking = menu = confirming = false;
	status[0] = 0;
	shown = true;
	read_all();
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
	if (jobRunning && !proRoot[0]) {
		/* (a job still running uses the games: it's let finish first) */
		for (int i = 0; i < 400 && jobRunning; ++i) {
			SDL_Delay(25);
			pthread_mutex_lock(&jobLock);
			bool f = jobFinished;
			pthread_mutex_unlock(&jobLock);
			if (f) {
				jobRunning = false;
				for (int k = 0; k < job.n; ++k)
					for (int c = 0; c < MAX_CH; ++c) free(job.got[k][c]);
				for (int w = 0; w < job.nw; ++w) free(job.wData[w]);
			}
		}
	}
	for (int i = 0; i < nGames; ++i) {
		card_free(&games[i].duo);
		card_free(&games[i].alt);
		for (int c = 0; c < MAX_CH; ++c) card_free(&games[i].pro[c]);
	}
	free(games);
	games = NULL;
	nGames = 0;
	free(recs);
	recs = NULL;
	shown = asking = menu = confirming = false;
}

/* ---------------------------------------------------------------- what's shown */

static const Card* side_card(int s) {
	if (!nGames) return NULL;
	const Game* g = &games[cur[s]];
	return s == DUO ? (g->viewAlt ? &g->alt : &g->duo) : &g->pro[SDL_min(ch, g->nCh - 1)];
}

static int saves_of(const Card* c) {
	return c && c->data && c->card && c->card->ok ? SDL_min(c->card->count, MAX_SAVES) : 0;
}

static const char* action_words(const Game* g) {
	if (g->g.unsure) return tr("Two cards: choose which one it uses");
	if (g->notNow) return tr("Left out of this sync");
	switch (g->act) {
	case VMUSYNC_TO_DUO: return g->chosen ? tr("Copy to the Duo (your choice)") : tr("Copy to the Duo");
	case VMUSYNC_TO_VMUPRO: return g->chosen ? tr("Copy to the VMU Pro (your choice)") : tr("Copy to the VMU Pro");
	case VMUSYNC_ASK:
		return g->why == WHY_NEVER         ? tr("Saves on both: choose")
		       : g->why == WHY_EMPTIED_DUO ? tr("Deleted on the Duo: choose")
		       : g->why == WHY_EMPTIED_PRO ? tr("Deleted on the VMU Pro: choose")
		                                   : tr("Changed on both: choose");
	case VMUSYNC_UNREADABLE: return tr("Not a VMU card: left as it is");
	default: return saves_of(&g->duo) || saves_of(&g->pro[0]) ? tr("The same on both") : tr("No saves");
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
static void save_date(const VmuFile* f, char* out, size_t n) {
	static const char* const mon[12] = { N_("Jan"), N_("Feb"), N_("Mar"), N_("Apr"), N_("May"), N_("Jun"), N_("Jul"), N_("Aug"), N_("Sep"), N_("Oct"), N_("Nov"), N_("Dec") };
	if (f->month < 1 || f->month > 12) {
		snprintf(out, n, "%s", tr("No date"));
		return;
	}
	time_t now = gamepage_now();
	struct tm t;
	localtime_r(&now, &t);
	char clock[24];
	snprintf(clock, sizeof(clock), "%d:%02d %s", (f->hour + 11) % 12 + 1, f->minute, f->hour < 12 ? tr("AM") : tr("PM"));
	if (f->year == t.tm_year + 1900) snprintf(out, n, "%s %d, %s", tr(mon[f->month - 1]), f->day, clock);
	else snprintf(out, n, "%s %d, %d, %s", tr(mon[f->month - 1]), f->day, f->year, clock);
}

/* ---------------------------------------------------------------- the actions */

/* back up what's about to be replaced: false (and nothing replaced) if it couldn't be */
static bool backup(const Game* g, int side, int c, const uint8_t* data) {
	if (!data) return true; /* (nothing there: nothing to keep) */
	make_dirs(backupDir);
	char key[40];
	snprintf(key, sizeof(key), "%s-%d", g->id, c + 1); /* ("MK51117-1": the card's channel) */
	if (vmusync_backup(backupDir, key, side == DUO ? "duo" : "vmupro", data, VMU_CARD_BYTES, time(NULL), VMUSYNC_KEEP)) return true;
	snprintf(status, sizeof(status), "%s", tr("The card couldn't be backed up, so it wasn't replaced."));
	return false;
}

/* the Duo's card for a game (alt: the other disc's) replaced by these bytes (backed up first) */
static bool write_duo(Game* g, bool alt, uint8_t* data) {
	Card* c = alt ? &g->alt : &g->duo;
	if (!backup(g, DUO, 0, c->data)) {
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
static bool queue_pro(int gi, int c, uint8_t* data) {
	Game* g = &games[gi];
	if (job.nw == MAX_WRITES || !backup(g, PRO, c, g->pro[c].data)) {
		free(data);
		return false;
	}
	job.wGame[job.nw] = gi, job.wCh[job.nw] = c, job.wData[job.nw] = data;
	++job.nw;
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
	memset(&job, 0, sizeof(job));
	job.kind = JOB_WRITE;
	int toDuo = 0;
	for (int i = 0; i < nGames; ++i) {
		Game* g = &games[i];
		if (!to_copy_one(g)) continue;
		if (g->act == VMUSYNC_TO_DUO && g->pro[0].data) {
			if (write_duo(g, false, copy_of(g->pro[0].data, VMU_CARD_BYTES))) {
				vmusync_remember(recs, g->key, g->side[PRO].hash, time(NULL));
				decide(g);
				++toDuo;
			}
		} else if (g->act == VMUSYNC_TO_VMUPRO && g->duo.data) {
			queue_pro(i, 0, copy_of(g->duo.data, VMU_CARD_BYTES));
		}
	}
	vmusync_records_save(recs, recPath);
	snprintf(status, sizeof(status), toDuo == 1 ? tr("Copied to the Duo: 1 card.") : tr("Copied to the Duo: %d cards."), toDuo);
	fprintf(stderr, "vmusync: sync: %d card(s) to the Duo, %d to the VMU Pro\n", toDuo, job.nw);
	if (job.nw) job_start(), job_poll();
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
	if (write_duo(g, !g->viewAlt, dst)) snprintf(status, sizeof(status), tr("Copied %s."), f.desc[0] ? f.desc : f.name);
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

/* the chosen save copied (and with move, deleted) onto the other side's card */
static void copy_save(bool move) {
	if (job_busy() || !nGames) return;
	Game* g = &games[cur[selSide]];
	int to = selSide == DUO ? PRO : DUO, toCh = to == PRO ? SDL_min(ch, g->nCh - 1) : 0;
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
	int r = vmucard_copy(src->data, &f, dst);
	if (r != VMUCARD_OK) {
		snprintf(status, sizeof(status), "%s", copy_error(r));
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
	memset(&job, 0, sizeof(job));
	job.kind = JOB_WRITE;
	int srcCh = selSide == PRO ? SDL_min(ch, g->nCh - 1) : 0;
	bool ok = to == DUO ? write_duo(g, g->viewAlt, dst) : queue_pro(cur[selSide], toCh, dst);
	if (ok && move) ok = selSide == DUO ? write_duo(g, g->viewAlt, srcAfter) : queue_pro(cur[selSide], srcCh, srcAfter);
	else if (move) free(srcAfter);
	decide(g);
	if (ok) snprintf(status, sizeof(status), move ? tr("Moved %s.") : tr("Copied %s."), f.desc[0] ? f.desc : f.name);
	if (job.nw) job_start(), job_poll();
	if (move) selSave = 0;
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
	memset(&job, 0, sizeof(job));
	job.kind = JOB_WRITE;
	bool ok = selSide == DUO ? write_duo(g, g->viewAlt, after) : queue_pro(cur[selSide], SDL_min(ch, g->nCh - 1), after);
	decide(g);
	if (ok) snprintf(status, sizeof(status), tr("Deleted %s. It's kept in the backups."), f.desc[0] ? f.desc : f.name);
	if (job.nw) job_start(), job_poll();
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

/* a side's grid, as the Dreamcast's file manager: COLS across, its saves'
 * icons with their blocks, the empty places faint; the chosen save on a key */
static void draw_grid(int scr, int s, SDL_Rect area) {
	int px = (int) ui_px(scr);
	const Card* c = side_card(s);
	int n = saves_of(c), gap = px * 2;
	int size = icon_px((area.w - gap * (COLS - 1)) / COLS);
	int gw = COLS * size + (COLS - 1) * gap, x0 = area.x + (area.w - gw) / 2;
	bool chosen = !onSync && !asking && !menu && !confirming && selSide == s;
	if (chosen) {
		int row = selSave / COLS;
		if (row < gridTop[s]) gridTop[s] = row;
		if (row >= gridTop[s] + ROWS_SHOWN) gridTop[s] = row - ROWS_SHOWN + 1;
	}
	for (int k = 0; k < COLS * ROWS_SHOWN; ++k) {
		int i = gridTop[s] * COLS + k;
		SDL_Rect d = { x0 + (k % COLS) * (size + gap), area.y + (k / COLS) * (size + gap), size, size };
		cellRect[s][k] = d, cellSave[s][k] = i < n ? i : -1;
		if (i < n) {
			if ((chosen || (menu && selSide == s)) && i == selSave) { /* (under a question: none, the question's key is the chosen one) */
				int m = px * 2;
				ui_key(scr, (SDL_Rect) { d.x - m, d.y - m, d.w + 2 * m, d.h + 2 * m }, px * 2, KEY_SEL);
			}
			icon_cell(scr, c->icon[i], c->hasIcon[i], d, c->card->files[i].blocks);
		} else {
			ui_fill_round(scr, d, ui_theme_light() ? (SDL_Color) { 220, 222, 230, 255 } : (SDL_Color) { 34, 36, 46, 255 }, px);
		}
	}
	/* under it: its blocks free, or why there's nothing */
	int y = area.y + ROWS_SHOWN * (size + gap) + px * 3;
	char t[80];
	if (s == PRO && !linkOk) snprintf(t, sizeof(t), "%s", job_busy() ? tr("Reading...") : tr("Not connected"));
	else if (!c || !c->data) snprintf(t, sizeof(t), "%s", tr("No card"));
	else if (!c->card->ok) snprintf(t, sizeof(t), "%s", tr("Not a VMU card"));
	else snprintf(t, sizeof(t), tr("%d of 200 blocks free"), c->card->free_blocks);
	if (s == DUO && nGames && games[cur[DUO]].g.other[0] && !games[cur[DUO]].g.unsure) { /* (of two discs' cards: which one is in use) */
		size_t l = strlen(t);
		snprintf(t + l, sizeof(t) - l, " · %s", games[cur[DUO]].viewAlt ? tr("not used") : tr("in use"));
	}
	ui_font_text(scr, TF_BODY, x0, y, px * 4, t, PAGE_DIM, -1);
	if (n > COLS * ROWS_SHOWN) {
		char more[40];
		snprintf(more, sizeof(more), tr("%d saves"), n);
		ui_font_text(scr, TF_BODY, x0 + gw, y, px * 4, more, PAGE_DIM, 1);
	}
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

/* the VMU Pro's channels as tabs: 1, 2... when the game has more than one */
static void draw_tabs(int scr, SDL_Rect r) {
	int px = (int) ui_px(scr);
	for (int k = 0; k < MAX_CH; ++k) tabRect[k] = (SDL_Rect) { 0, 0, 0, 0 };
	if (!nGames || games[cur[PRO]].nCh < 2) return;
	int n = games[cur[PRO]].nCh, tw = px * 10, gap = px * 2, x = r.x;
	for (int k = 0; k < n; ++k) {
		SDL_Rect t = { x + k * (tw + gap), r.y, tw, r.h };
		tabRect[k] = t;
		char num[4];
		snprintf(num, sizeof(num), "%d", k + 1);
		page_button(scr, t, num, false, k == ch, false);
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
		page_button(scr, t, discset_name(g->g.set, g->g.disc[k], name, sizeof(name)), false, k == g->viewAlt, false);
	}
}

/* the list's screen: the heading, the game, the two grids, which way the card goes, the strip */
static void draw_main(int scr) {
	int px = (int) ui_px(scr);
	page_begin(scr, "", -1); /* (its own heading: the host leaves pages' out where the other screen names them) */
	SDL_Rect p = page_panel(scr);
	ui_label(scr, p.x + p.w / 2, p.y + px * 10, px * 8, tr("VMU cards"), PAGE_TEXT);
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
	ui_font_text(scr, TF_BOLD, right.x, y, px * 4, tr("On the VMU Pro"), PAGE_DIM, -1);
	int lw = ui_font_width(TF_BOLD, px * 4, tr("On the VMU Pro")) + px * 4; /* (its cards' tabs after it) */
	int dw = ui_font_width(TF_BOLD, px * 4, tr("On the Duo")) + px * 4;
	draw_duo_tabs(scr, (SDL_Rect) { left.x + dw, y - px * 4, left.w - dw, px * 8 });
	draw_tabs(scr, (SDL_Rect) { right.x + lw, y - px * 4, right.w - lw, px * 8 });
	y += px * 6;
	left.y = right.y = y;
	PageButtons b = page_buttons(scr);
	left.h = right.h = b.back.y - px * 4 - y;
	draw_grid(scr, DUO, left);
	draw_grid(scr, PRO, right);
	/* which way this game's card goes at the sync (channel 1: the Duo's card's) */
	if (nGames && !ownPickers && ch == 0 && linkOk) {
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
	else if (!linkOk) snprintf(t, sizeof(t), "%s", tr("The Duo's cards can be sorted without the VMU Pro."));
	else if (n) snprintf(t, sizeof(t), n == 1 ? tr("1 game's card to copy. What a sync replaces is kept: the newest 5 of each card.")
	                                          : tr("%d games' cards to copy. What a sync replaces is kept: the newest 5 of each card."), n);
	else if (q) snprintf(t, sizeof(t), "%s", q == 1 ? tr("1 game needs your choice: Sync asks.") : tr("Some games need your choice: Sync asks."));
	else snprintf(t, sizeof(t), "%s", tr("Nothing to copy."));
	int cap = px * 4, h;
	while ((h = ui_font_wrap_height(TF_BODY, b.middle.w - px * 4, cap, t)) > b.middle.h + px * 4 && cap > px * 2) cap = cap * 9 / 10; /* (smaller till it fits: the Thor's narrower screen) */
	ui_font_wrap(scr, TF_BODY, b.middle.x + px * 2, b.middle.y + b.middle.h / 2 - h / 2, b.middle.w - px * 4, cap, t, PAGE_DIM);
	bool busy = job_busy();
	page_button(scr, b.next, busy ? tr("Working...") : linkOk ? tr("Sync") : tr("Find VMU Pro"), onSync && !asking && !menu && !confirming,
	            !busy && !under && (n > 0 || q > 0 || !linkOk), under || busy || (linkOk && n == 0 && q == 0));
	ui_inactive(under); /* (page_button leaves it off) */
}

/* the other screen: the chosen save as the Dreamcast's file manager
 * describes it, large; under it this game's card's way at the sync */
static void draw_detail(int scr) {
	int px = (int) ui_px(scr);
	SDL_Rect sr = screens[scr].rect;
	ui_fill(scr, (SDL_Rect) { 0, 0, sr.w, sr.h }, ui_accent_color(AC_BG));
	SDL_Rect p = page_panel(scr);
	ui_panel(scr, p, px * 4);
	if (!nGames) {
		ui_font_text(scr, TF_BODY, p.x + p.w / 2, p.y + p.h / 2, px * 5, tr("No Dreamcast games in the list."), PAGE_DIM, 0);
		return;
	}
	const Card* c = side_card(selSide);
	const Game* g = &games[cur[selSide]];
	char where[200];
	if (selSide == DUO) snprintf(where, sizeof(where), tr("%s, on the Duo"), g->g.name);
	else if (g->nCh > 1) snprintf(where, sizeof(where), tr("%s, on the VMU Pro (card %d)"), g->g.name, ch + 1);
	else snprintf(where, sizeof(where), tr("%s, on the VMU Pro"), g->g.name);
	ui_label(scr, p.x + p.w / 2, p.y + px * 11, px * 6, where, PAGE_DIM);
	int n = saves_of(c);
	if (n && selSave < n && !onSync) {
		const VmuFile* f = &c->card->files[selSave];
		int size = icon_px(px * 44), x = p.x + px * 14, y = p.y + px * 26;
		icon_cell(scr, c->icon[selSave], c->hasIcon[selSave], (SDL_Rect) { x, y, size, size }, -1);
		int tx = x + size + px * 10, tw = p.x + p.w - px * 12 - tx;
		char date[40], l2[64], l3[64];
		save_date(f, date, sizeof(date));
		snprintf(l2, sizeof(l2), "%s   %s", f->name, f->title);
		snprintf(l3, sizeof(l3), f->blocks == 1 ? tr("%s   1 block") : tr("%s   %d blocks"), date, f->blocks);
		const char* lines[3] = { f->desc[0] ? f->desc : f->name, l2, l3 };
		int caps[3] = { px * 7, px * 5, px * 5 };
		for (int k = 0; k < 3; ++k) {
			int cap = caps[k], lw = ui_font_width(k ? TF_BODY : TF_BOLD, cap, lines[k]);
			if (lw > tw && lw > 0) cap = SDL_max(cap * tw / lw, caps[k] * 6 / 10);
			ui_font_text(scr, k ? TF_BODY : TF_BOLD, tx, y + size * (2 * k + 1) / 6, cap, lines[k], k == 2 ? PAGE_DIM : PAGE_TEXT, -1);
		}
	} else {
		const char* t = onSync ? tr("Sync copies each game's card the way shown between its grids.")
		              : selSide == PRO && !linkOk ? tr("Not connected to the VMU Pro.")
		              : !c || !c->data ? tr("No card for this game here yet.") : tr("No saves on this card.");
		ui_font_text(scr, TF_BODY, p.x + p.w / 2, p.y + p.h / 2 - px * 10, px * 5, t, PAGE_DIM, 0);
	}
	if (!linkOk) return;
	/* this game's card at the sync */
	int ay = p.y + p.h - px * 16, mid = p.x + p.w / 2;
	const char* words = action_words(g);
	SDL_Color ac = g->g.unsure || (g->act == VMUSYNC_ASK && !g->notNow) ? UI_WARN : ui_value_color(false);
	int dir = game_dir(g), aw = dir ? px * 14 : 0, gap = dir ? px * 4 : 0, ww = ui_font_width(TF_BOLD, px * 5, words);
	const char* sync = tr("At the sync:");
	int sw = ui_font_width(TF_BODY, px * 5, sync) + px * 4;
	int ax = mid - (sw + aw + gap + ww) / 2;
	ui_font_text(scr, TF_BODY, ax, ay, px * 5, sync, PAGE_DIM, -1);
	if (dir) arrow(scr, ax + sw + aw / 2, ay, aw, dir, ac);
	ui_font_text(scr, TF_BOLD, ax + sw + aw + gap, ay, px * 5, words, ac, -1);
}

/* A on a save: what can be done with it (the organizer, #174) */
enum { MI_COPY, MI_MOVE, MI_ACROSS, MI_USE, MI_DELETE, MI_CANCEL };
static int menu_items(int out[6]) {
	const Game* g = &games[cur[selSide]];
	bool two = selSide == DUO && g->g.other[0];
	int n = 0;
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
	bool noPro = !linkOk;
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

/* Delete asks first */
static void draw_confirm(int scr) {
	if (!confirming || !nGames) return;
	const Card* c = side_card(selSide);
	if (!saves_of(c) || selSave >= saves_of(c)) return;
	const VmuFile* f = &c->card->files[selSave];
	int px = (int) ui_px(scr), ky;
	char why[200];
	snprintf(why, sizeof(why), selSide == DUO ? tr("Delete %s from the Duo's card?") : tr("Delete %s from the VMU Pro's card?"), f->desc[0] ? f->desc : f->name);
	SDL_Rect q = page_question(scr, games[cur[selSide]].g.name, why, tr("It's kept in the backups."), &ky);
	static const char* const keys[2] = { N_("Delete"), N_("Cancel") };
	int gap = px * 4, kw = (q.w - px * 12 - gap) / 2, kh = px * 16;
	for (int k = 0; k < 2; ++k) {
		SDL_Rect kr = { q.x + px * 6 + k * (kw + gap), ky, kw, kh };
		confirmRect[k] = kr;
		if (k == 0 && confirmSel == 0) ui_key(scr, kr, px * 3, KEY_WARN), ui_label(scr, kr.x + kr.w / 2, kr.y + kr.h / 2, px * 5, tr(keys[k]), UI_WARN_INK);
		else page_button(scr, kr, tr(keys[k]), confirmSel == k, false, false);
	}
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
	ch = 0, selSave = 0, gridTop[0] = gridTop[1] = 0;
}

static void choose(int k) {
	Game* g = &games[cur[DUO]];
	if (k == 0) g->act = VMUSYNC_TO_VMUPRO, g->chosen = true;
	else if (k == 1) g->act = VMUSYNC_TO_DUO, g->chosen = true;
	else g->notNow = true;
	asking = false;
	if (syncAfterAsk) sync_all(); /* (the next question, or the sync itself once none is left) */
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
	row = SDL_max(0, row + dy);
	selSave = SDL_min(row * COLS + col, SDL_max(0, n - 1));
}

static void use_selected(void) {
	status[0] = 0;
	if (onSync) {
		sync_all();
		return;
	}
	if (nGames && saves_of(side_card(selSide))) menu = true, menuSel = 0;
	else if (nGames && games[cur[DUO]].act == VMUSYNC_ASK) asking = true, askSel = games[cur[DUO]].why == WHY_EMPTIED_DUO ? 1 : 0;
}

static void menu_use(int k) {
	int items[6], n = menu_items(items);
	menu = false;
	if (k < 0 || k >= n) return;
	if (items[k] == MI_COPY) copy_save(false);
	else if (items[k] == MI_MOVE) copy_save(true);
	else if (items[k] == MI_ACROSS) copy_across();
	else if (items[k] == MI_USE) use_card();
	else if (items[k] == MI_DELETE) confirming = true, confirmSel = 1;
}

bool vmusync_page_input(int ls) {
	if (!shown) return false;
	job_poll();
	Pointer p;
	while (ui_next_pointer(&p)) {
		if (p.kind != 1 || p.screen != ls) continue;
		if (asking) {
			for (int k = 0; k < 3; ++k)
				if (hit(askRect[k], p.x, p.y)) askSel = k, choose(k);
			continue;
		}
		if (confirming) {
			if (hit(confirmRect[0], p.x, p.y)) confirming = false, delete_save();
			else if (hit(confirmRect[1], p.x, p.y)) confirming = false;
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
		if (hit(syncRect, p.x, p.y)) onSync = true, use_selected();
		for (int s = 0; s < 2; ++s) {
			if (hit(prevRect[s], p.x, p.y)) pick_game(s, cur[s] - 1);
			if (hit(nextRect[s], p.x, p.y)) pick_game(s, cur[s] + 1);
			for (int k = 0; k < COLS * ROWS_SHOWN; ++k)
				if (cellSave[s][k] >= 0 && hit(cellRect[s][k], p.x, p.y)) {
					bool again = selSide == s && selSave == cellSave[s][k] && !onSync;
					selSide = s, selSave = cellSave[s][k], onSync = false;
					if (again) use_selected();
				}
		}
		for (int k = 0; k < MAX_CH; ++k)
			if (hit(tabRect[k], p.x, p.y)) ch = k, selSide = PRO, selSave = 0;
		for (int k = 0; k < 2; ++k)
			if (hit(duoTab[k], p.x, p.y)) games[cur[DUO]].viewAlt = k == 1, selSide = DUO, selSave = 0, gridTop[DUO] = 0;
	}
	if (asking) {
		if (btn_pressed(B_LEFT) && askSel > 0) --askSel;
		if (btn_pressed(B_RIGHT) && askSel < 2) ++askSel;
		if (btn_pressed(B_A)) choose(askSel);
		if (btn_pressed(B_B)) asking = false, syncAfterAsk = false;
		return true;
	}
	if (confirming) {
		if (btn_pressed(B_LEFT)) confirmSel = 0;
		if (btn_pressed(B_RIGHT)) confirmSel = 1;
		if (btn_pressed(B_A)) {
			confirming = false;
			if (confirmSel == 0) delete_save();
		}
		if (btn_pressed(B_B)) confirming = false;
		return true;
	}
	if (menu) {
		if (btn_pressed(B_UP) && menuSel > 0) --menuSel;
		int items[6];
		if (btn_pressed(B_DOWN) && menuSel < menu_items(items) - 1) ++menuSel;
		if (btn_pressed(B_A)) menu_use(menuSel);
		if (btn_pressed(B_B)) menu = false;
		return true;
	}
	int ps = ownPickers ? selSide : DUO;
	if (btn_pressed(B_L)) pick_game(ps, cur[ps] - 1);
	if (btn_pressed(B_R)) pick_game(ps, cur[ps] + 1);
	if (selSide == DUO && nGames && games[cur[DUO]].g.other[0]) { /* (two cards on the Duo: L2 the first disc's, R2 the later one's) */
		Game* g = &games[cur[DUO]];
		bool turned = g->g.disc[1] < g->g.disc[0], was = g->viewAlt;
		if (btn_pressed(B_L2)) g->viewAlt = turned;
		if (btn_pressed(B_R2)) g->viewAlt = !turned;
		if (g->viewAlt != was) selSave = 0, gridTop[DUO] = 0;
	} else if (btn_pressed(B_L2) && ch > 0) --ch, selSave = 0;
	else if (btn_pressed(B_R2) && nGames && ch < games[cur[PRO]].nCh - 1) ++ch, selSave = 0;
	if (btn_pressed(B_LEFT) && !onSync) grid_move(-1, 0);
	if (btn_pressed(B_RIGHT) && !onSync) grid_move(1, 0);
	if (btn_pressed(B_UP)) grid_move(0, -1);
	if (btn_pressed(B_DOWN) && !onSync) grid_move(0, 1);
	if (btn_pressed(B_A)) use_selected();
	if (btn_pressed(B_Y) && nGames && games[cur[DUO]].act == VMUSYNC_ASK && linkOk) asking = true, askSel = games[cur[DUO]].why == WHY_EMPTIED_DUO ? 1 : 0;
	if (btn_pressed(B_B)) {
		vmusync_page_close();
		return false;
	}
	return true;
}
