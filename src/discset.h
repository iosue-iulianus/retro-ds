/* A Dreamcast game on more than one disc (#259; docs/games/dreamcast.md,
 * DC-15 to DC-20): which files are its discs, which disc was in last, the
 * one VMU card they share, and what a player had for a later disc on its
 * own (states, settings) brought to the game. */
#ifndef RETRODS_DISCSET_H
#define RETRODS_DISCSET_H

#include "config.h"
#include "paths.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <time.h>

#define DISC_SET_MAX 9

typedef struct {
	int of;                        /* how many discs it has, by their headers */
	char path[DISC_SET_MAX][1024]; /* disc k + 1's file, "" when it isn't there */
	char product[16];              /* the product number, the same on each: the game's code */
	char card[32];                 /* its VMU card's file name (disc_dc_card) */
	/* Two games under one number, each disc started by itself, with states
	 * of its own (Resident Evil 2, DC-19): each disc's name; NULL for a set */
	const char* const* names;
	const char* title; /* and what's printed on both; NULL for a set */
} DiscSet;

/* The sets the game list found (its scan begins them again, adds each), and
 * the one a disc is in: NULL for a game on one disc. Kept till the next
 * scan: a copy, for longer. */
void discsets_clear(void);
bool discset_add(const DiscSet* s);
const DiscSet* discset_of(const char* path);
/* The same for a game started without the list (a frontend's): its header
 * says there are more, and they're looked for in its folder and the
 * folders beside it, among the files that start with the same letters.
 * A disc alone is a set too, of which one is there. */
const DiscSet* discset_find(const char* path);

/* which disc of the set a file is, 1 on; 0: none of it */
int discset_disc(const DiscSet* s, const char* path);
/* its first disc that's there: the game goes by this file's name */
const char* discset_lead(const DiscSet* s);
int discset_there(const DiscSet* s);
/* the discs' names for the player: "Disc 2", "Claire" */
const char* discset_name(const DiscSet* s, int disc, char* out, size_t n);
/* what the games under one number are called together: "Resident Evil 2" */
const char* discset_title(const DiscSet* s);
/* a disc's own code ("T1204N", "T1204N-2"): its picture is kept by it (gamepic.h) */
const char* discset_code(const DiscSet* s, int disc, char out[16]);
/* the checksum a state saved with this disc in carries (emu.c's: of its code) */
uint32_t discset_crc(const DiscSet* s, int disc);
/* a name without its "(Disc 1 of 2)" or "Disc 1" */
void discset_strip_name(char* name);

/* <state_dir>/<game>.discs: the disc in the drive when it was last played
 * (its first when none is kept, or that one is gone) */
int discset_in(const Config* cfg, const DiscSet* s);
void discset_set_in(const Config* cfg, const DiscSet* s, int disc);
/* The disc the game starts with: the one the state it goes on from was
 * saved with (cfg's, or Auto-load's), else the one left in */
int discset_start(const Config* cfg, const DiscSet* s);

/* The game's VMU cards (DC-17): one place for the set when saves have a
 * folder of their own; else beside each disc. */
typedef struct {
	char dir[1024];
	int disc;         /* the disc it's beside (the first, when more are) */
	int saves;        /* saves on it; -1: no card there, or not a VMU card */
	long long newest; /* the newest one's date, YYYYMMDDhhmmss */
} DiscCard;
typedef struct {
	DiscCard card[DISC_SET_MAX];
	int n, use;       /* the one the game uses */
	bool ask;         /* two or more have saves, not the same, and none was chosen */
} DiscCards;
void discset_cards(const Config* cfg, const DiscSet* s, DiscCards* out);
/* the player asked which one (cards->use set, and kept): false when it was
 * put off. name: the game's; behind and other: page_ask's */
bool discset_ask_card(const Config* cfg, const DiscSet* s, DiscCards* cards, const char* name, void (*behind)(int scr), void (*other)(int scr));
void discset_use_card(const Config* cfg, const DiscSet* s, const char* dir);

/* What was saved under a later disc's name brought to the game (DC-18): its
 * states into free slots, its settings under the game's own. How many states
 * had no slot free and stay as they are: only the first time, then 0. */
int discset_adopt(const Config* cfg, const DiscSet* s);

/* what starting this file goes on from: the quit save, or with Save on
 * quit off the newest slot; false when there's none. when: its time */
bool discset_continue(const Config* cfg, const char* path, char* state, size_t n, time_t* when);

/* When this file was last played: as kept since 2.0, else its newest state's
 * time; false: never, that RetroDS knows of */
bool discset_played(const Config* cfg, const char* path, time_t* when);

/* A game's VMU card copied to the sync's backups before a state's takes
 * its place (DC-20), unless a copy is there. date: the disc's (disc_dc_date).
 * True: a copy was made */
bool discset_keep_card(const Config* cfg, const char* cardPath, const char* product, const char* date);

#endif
