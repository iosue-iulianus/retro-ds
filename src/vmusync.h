/* Syncing Dreamcast VMU cards between RetroDS on the Duo and a VMU Pro
 * (issue #175): which way a card goes, what RetroDS remembers of the last
 * sync, and the backups. Its tests: tools/test_vmu.c, make test-vmu.
 *
 * The VMU Pro gives its apps no file dates, no rename and no delete
 * (findings.md, Dec 19, 2026: the VMU Pro test on the real device), so
 * RetroDS keeps the sync's memory: for each card, a hash of the card as it
 * was on both sides when they were last made the same. A side whose card
 * still has that hash didn't change since.
 *
 * The rule (the owner, Dec 19, 2026: never overwrite quietly):
 * - the same on both sides: nothing to do;
 * - on one side only, or a blank card on the other: copy it over;
 * - one side changed since the last sync, the other not: copy the changed
 *   one over;
 * - both changed, or never synced and both have saves: ask the player;
 * - a card with saves is never replaced by one with none without asking;
 * - a card that isn't a VMU card is never copied, and replacing it asks.
 * Whatever a sync replaces is backed up first, on the Duo: the newest five
 * of each card are kept (the owner, Dec 19, 2026). */
#ifndef RETRODS_VMUSYNC_H
#define RETRODS_VMUSYNC_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <time.h>

#define VMUSYNC_KEEP 5 /* backups kept of each card: of a sync's and the page's, and as many of those before a state */
#define VMUSYNC_STATE "state" /* a backup's kind: the Duo's card, before a state brought an older one back (DC-20) */

/* One side's card, as the rule sees it. */
typedef struct {
	bool present;      /* the file is there */
	bool readable;     /* it's a VMU card (vmucard_read's ok) */
	bool empty;        /* readable, with no saves on it */
	uint8_t hash[32];  /* SHA-256 of its 128 KB */
} VmuSide;

typedef enum {
	VMUSYNC_NOTHING,     /* the same on both sides, or neither has saves */
	VMUSYNC_TO_DUO,      /* copy the VMU Pro's card to the Duo */
	VMUSYNC_TO_VMUPRO,   /* copy the Duo's card to the VMU Pro */
	VMUSYNC_ASK,         /* both changed, or never synced and different: the player picks */
	VMUSYNC_UNREADABLE,  /* a side's card isn't a VMU card: shown, never copied from */
} VmuSyncAction;

/* Which way a card goes. last: the card's hash at the last sync, NULL if
 * it was never synced. */
VmuSyncAction vmusync_decide(const VmuSide* duo, const VmuSide* pro, const uint8_t* last);

/* A side from a card's bytes (NULL: not there). */
void vmusync_side(VmuSide* side, const uint8_t* data, size_t len);

/* The records of the last syncs, one line a card in a text file:
 * "<card> <hash, 64 hex digits> <when, seconds since 1970>", the card
 * named "<VMU Pro id>-<channel>" ("MK51117-1"). */
#define VMUSYNC_MAX_RECORDS 512
typedef struct {
	char card[24];
	uint8_t hash[32];
	long long when;
} VmuSyncRecord;

typedef struct {
	int count;
	VmuSyncRecord r[VMUSYNC_MAX_RECORDS];
} VmuSyncRecords;

/* Read the records (no file: none, true); false if the file can't be read. */
bool vmusync_records_load(VmuSyncRecords* recs, const char* path);
/* Write them whole, through a temporary file renamed over the old. */
bool vmusync_records_save(const VmuSyncRecords* recs, const char* path);
/* A card's hash at its last sync, or NULL. */
const uint8_t* vmusync_last(const VmuSyncRecords* recs, const char* card);
/* After a sync made both sides this card: remember it. */
bool vmusync_remember(VmuSyncRecords* recs, const char* card, const uint8_t hash[32], time_t when);

/* ...or not to, any more: the next sync asks */
void vmusync_forget(VmuSyncRecords* recs, const char* card);

/* Back a card up before it's replaced: into dir/<card>/, named by when
 * (UTC) and its kind, which side it was on and why ("20261219-221500-vmupro.vmu",
 * "...-duo-sync.vmu", "...-state.vmu"), then the oldest dropped past keep,
 * those before a state counted apart from the others (#207). The folders are
 * made as needed. Returns false (and replaces nothing) if the backup couldn't
 * be written whole. */
bool vmusync_backup(const char* dir, const char* card, const char* kind,
                    const uint8_t* data, size_t len, time_t when, int keep);

/* A game's backups (id: its VMU Pro id, all its channels' folders), the
 * newest first; how many, at most max. */
typedef struct {
	char path[1200];
	char kind[24]; /* vmusync_backup's */
	int channel;   /* 1 and on */
	time_t when;
} VmuBackup;
int vmusync_backups(const char* dir, const char* id, VmuBackup* out, int max);

#endif
