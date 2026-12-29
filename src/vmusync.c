#include "vmusync.h"

#include "sha256.h"
#include "vmucard.h"

#include <dirent.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

static bool same(const uint8_t* a, const uint8_t* b) { return !memcmp(a, b, 32); }

VmuSyncAction vmusync_decide(const VmuSide* duo, const VmuSide* pro, const uint8_t* last) {
	if (!duo->present && !pro->present) return VMUSYNC_NOTHING;
	if (duo->present && pro->present && same(duo->hash, pro->hash)) return VMUSYNC_NOTHING;
	if ((duo->present && !duo->readable) || (pro->present && !pro->readable)) return VMUSYNC_UNREADABLE;

	bool duo_saves = duo->present && !duo->empty, pro_saves = pro->present && !pro->empty;
	if (!duo_saves && !pro_saves) return VMUSYNC_NOTHING; /* (blank or missing both sides: nothing worth a copy) */
	if (!pro_saves) {
		/* the Duo's has saves; the VMU Pro's is missing or blank. A blank
		 * card that was a copy of the Duo's at the last sync was emptied
		 * since on the VMU Pro: never wipe the Duo's saves without asking */
		if (pro->present && last && same(duo->hash, last)) return VMUSYNC_ASK;
		return VMUSYNC_TO_VMUPRO;
	}
	if (!duo_saves) {
		if (duo->present && last && same(pro->hash, last)) return VMUSYNC_ASK;
		return VMUSYNC_TO_DUO;
	}
	/* both have saves, and differ */
	if (!last) return VMUSYNC_ASK;
	if (same(duo->hash, last)) return VMUSYNC_TO_DUO;
	if (same(pro->hash, last)) return VMUSYNC_TO_VMUPRO;
	return VMUSYNC_ASK;
}

void vmusync_side(VmuSide* side, const uint8_t* data, size_t len) {
	memset(side, 0, sizeof(*side));
	if (!data) return;
	side->present = true;
	VmuCard* card = malloc(sizeof(*card));
	if (card) {
		vmucard_read(data, len, card);
		side->readable = card->ok;
		side->empty = vmucard_empty(card);
		free(card);
	}
	Sha256 s;
	sha256_init(&s);
	sha256_update(&s, data, len);
	sha256_final(&s, side->hash);
}

/* a card's name: letters, digits, '-' and '_' only (it names a folder) */
static bool card_name_ok(const char* card) {
	size_t n = strlen(card);
	if (n == 0 || n >= sizeof(((VmuSyncRecord*) 0)->card)) return false;
	for (const char* p = card; *p; ++p)
		if (!((*p >= 'A' && *p <= 'Z') || (*p >= 'a' && *p <= 'z') || (*p >= '0' && *p <= '9') || *p == '-' || *p == '_'))
			return false;
	return true;
}

static int hexval(char c) {
	return c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : c >= 'A' && c <= 'F' ? c - 'A' + 10 : -1;
}

bool vmusync_records_load(VmuSyncRecords* recs, const char* path) {
	recs->count = 0;
	FILE* f = fopen(path, "r");
	if (!f) return errno == ENOENT;
	char line[256];
	while (fgets(line, sizeof(line), f) && recs->count < VMUSYNC_MAX_RECORDS) {
		char card[64], hex[80];
		long long when;
		if (sscanf(line, "%63s %79s %lld", card, hex, &when) != 3 || !card_name_ok(card) || strlen(hex) != 64)
			continue; /* (a line it can't read is left out, as if never synced: that only asks more) */
		VmuSyncRecord* r = &recs->r[recs->count];
		bool ok = true;
		for (int i = 0; i < 32 && ok; ++i) {
			int hi = hexval(hex[2 * i]), lo = hexval(hex[2 * i + 1]);
			ok = hi >= 0 && lo >= 0;
			if (ok) r->hash[i] = (uint8_t) (hi << 4 | lo);
		}
		if (!ok) continue;
		memcpy(r->card, card, strlen(card) + 1); /* (card_name_ok: it fits) */
		r->when = when;
		++recs->count;
	}
	fclose(f);
	return true;
}

bool vmusync_records_save(const VmuSyncRecords* recs, const char* path) {
	char tmp[1024];
	if (snprintf(tmp, sizeof(tmp), "%s.new", path) >= (int) sizeof(tmp)) return false;
	FILE* f = fopen(tmp, "w");
	if (!f) return false;
	for (int i = 0; i < recs->count; ++i) {
		fprintf(f, "%s ", recs->r[i].card);
		for (int k = 0; k < 32; ++k) fprintf(f, "%02x", recs->r[i].hash[k]);
		fprintf(f, " %lld\n", recs->r[i].when);
	}
	bool ok = !ferror(f);
	ok = fclose(f) == 0 && ok;
	if (!ok || rename(tmp, path) != 0) {
		remove(tmp);
		return false;
	}
	return true;
}

const uint8_t* vmusync_last(const VmuSyncRecords* recs, const char* card) {
	for (int i = 0; i < recs->count; ++i)
		if (!strcmp(recs->r[i].card, card)) return recs->r[i].hash;
	return NULL;
}

bool vmusync_remember(VmuSyncRecords* recs, const char* card, const uint8_t hash[32], time_t when) {
	if (!card_name_ok(card)) return false;
	VmuSyncRecord* r = NULL;
	for (int i = 0; i < recs->count && !r; ++i)
		if (!strcmp(recs->r[i].card, card)) r = &recs->r[i];
	if (!r) {
		if (recs->count == VMUSYNC_MAX_RECORDS) return false;
		r = &recs->r[recs->count++];
		memcpy(r->card, card, strlen(card) + 1); /* (card_name_ok: it fits) */
	}
	memcpy(r->hash, hash, 32);
	r->when = (long long) when;
	return true;
}

void vmusync_forget(VmuSyncRecords* recs, const char* card) {
	for (int i = 0; i < recs->count; ++i)
		if (!strcmp(recs->r[i].card, card)) {
			recs->r[i] = recs->r[--recs->count];
			return;
		}
}

static bool make_dir(const char* path) {
	return mkdir(path, 0755) == 0 || errno == EEXIST;
}

static int by_name(const void* a, const void* b) {
	return strcmp(*(char* const*) a, *(char* const*) b);
}

/* the backups' names in a card's folder, sorted oldest first (their names
 * start with when they were made) */
static int list_backups(const char* folder, char*** names) {
	*names = NULL;
	DIR* d = opendir(folder);
	if (!d) return 0;
	int n = 0, cap = 0;
	struct dirent* e;
	while ((e = readdir(d))) {
		size_t len = strlen(e->d_name);
		if (len < 5 || strcmp(e->d_name + len - 4, ".vmu")) continue;
		if (n == cap) {
			cap = cap ? cap * 2 : 16;
			char** more = realloc(*names, (size_t) cap * sizeof(char*));
			if (!more) break;
			*names = more;
		}
		(*names)[n++] = strdup(e->d_name);
	}
	closedir(d);
	if (n) qsort(*names, (size_t) n, sizeof(char*), by_name);
	return n;
}

/* one made before a state was loaded, by its name */
static bool before_state(const char* name) {
	size_t n = strlen(name), k = strlen("-" VMUSYNC_STATE ".vmu");
	return n > k && !strcmp(name + n - k, "-" VMUSYNC_STATE ".vmu");
}

bool vmusync_backup(const char* dir, const char* card, const char* kind,
                    const uint8_t* data, size_t len, time_t when, int keep) {
	if (!card_name_ok(card) || !card_name_ok(kind) || keep < 1) return false;
	char folder[1024], path[1100], tmp[1110];
	if (snprintf(folder, sizeof(folder), "%s/%s", dir, card) >= (int) sizeof(folder)) return false;
	if (!make_dir(dir) || !make_dir(folder)) return false;

	/* named by when (UTC); a name already taken (two in one second) moves
	 * on a second, so the names still sort as they were made */
	for (int tries = 0;; ++tries) {
		struct tm t;
		time_t at = when + tries;
		if (!gmtime_r(&at, &t)) return false;
		char stamp[32];
		strftime(stamp, sizeof(stamp), "%Y%m%d-%H%M%S", &t);
		snprintf(path, sizeof(path), "%s/%s-%s.vmu", folder, stamp, kind);
		if (access(path, F_OK) != 0) break;
		if (tries == 60) return false;
	}
	snprintf(tmp, sizeof(tmp), "%s.new", path);
	FILE* f = fopen(tmp, "wb");
	if (!f) return false;
	bool ok = fwrite(data, 1, len, f) == len;
	ok = fclose(f) == 0 && ok;
	if (!ok || rename(tmp, path) != 0) {
		remove(tmp);
		return false;
	}

	/* (never the one just made, whatever its name says: with the clock set back it sorts
	 * before the others, and what it replaces is about to be written over) */
	char** names;
	const char* made = strrchr(path, '/') + 1;
	int n = list_backups(folder, &names), others = 0;
	bool state = !strcmp(kind, VMUSYNC_STATE);
	for (int i = 0; i < n; ++i) others += before_state(names[i]) == state && strcmp(names[i], made);
	for (int i = 0; i < n; ++i) {
		if (before_state(names[i]) == state && strcmp(names[i], made) && others-- > keep - 1) {
			char old[1100];
			snprintf(old, sizeof(old), "%s/%s", folder, names[i]);
			remove(old);
		}
		free(names[i]);
	}
	free(names);
	return true;
}

static int newest_first(const void* a, const void* b) {
	const VmuBackup *x = a, *y = b;
	return x->when != y->when ? (x->when < y->when ? 1 : -1) : strcmp(y->path, x->path);
}

int vmusync_backups(const char* dir, const char* id, VmuBackup* out, int max) {
	int n = 0;
	if (!card_name_ok(id)) return 0;
	for (int ch = 1; ch <= 9; ++ch) {
		char folder[1100];
		if (snprintf(folder, sizeof(folder), "%s/%s-%d", dir, id, ch) >= (int) sizeof(folder)) return n;
		char** names;
		int k = list_backups(folder, &names);
		for (int i = k - 1; i >= 0; --i) { /* (from the newest: the oldest are the ones left out) */
			struct tm t = { 0 };
			char kind[24];
			int end = 0;
			if (n < max && sscanf(names[i], "%4d%2d%2d-%2d%2d%2d-%23[A-Za-z0-9-].vmu%n", &t.tm_year, &t.tm_mon, &t.tm_mday, &t.tm_hour, &t.tm_min, &t.tm_sec, kind, &end) == 7 && end && !names[i][end]) {
				VmuBackup* b = &out[n++];
				t.tm_year -= 1900, --t.tm_mon;
				b->when = timegm(&t), b->channel = ch;
				snprintf(b->kind, sizeof(b->kind), "%s", kind);
				snprintf(b->path, sizeof(b->path), "%s/%s", folder, names[i]);
			}
			free(names[i]);
		}
		free(names);
	}
	qsort(out, (size_t) n, sizeof(*out), newest_first);
	return n;
}
