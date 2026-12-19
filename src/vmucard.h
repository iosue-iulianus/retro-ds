/* A Dreamcast VMU card, read (issue #175, the VMU Pro sync; #174, the
 * VMU organizer, builds on it). Its tests: tools/test_vmu.c, make test-vmu.
 *
 * A card is 128 KB, 256 blocks of 512 bytes, laid out as the console's
 * own file system: the root block at 255 (sixteen 0x55 bytes first), the
 * block table (the FAT) at 254, the directory from 253 down (13 blocks,
 * 32 bytes an entry), 200 blocks for saves. Flycast's card files and the
 * VMU Pro's cards are this same layout, byte for byte (findings.md, Dec 19,
 * 2026: the VMU Pro test on the real device).
 *
 * Reading only: nothing here changes a card. A save's bytes never change
 * (Philosophy 2: it has to load on the console). */
#ifndef RETRODS_VMUCARD_H
#define RETRODS_VMUCARD_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define VMU_CARD_BYTES 131072
#define VMU_BLOCK 512
#define VMU_MAX_FILES 200 /* (13 directory blocks hold 208 entries; 200 blocks hold at most 200 files) */

typedef struct {
	char name[13];        /* the file's name on the card, "SONIC2___S01" */
	char title[17];       /* the save's short description, as the VMU's file manager shows it ("" for none) */
	char desc[33];        /* its long one, as the Dreamcast's file manager shows it ("SONIC ADVENTURE 2 / Main File") */
	bool game;            /* a VMU game (a minigame), not a save */
	bool copy_protected;
	uint16_t first_block;
	uint16_t blocks;      /* its size in blocks, as its directory entry says */
	uint16_t header_block; /* the block its header (title, icon) is in; 0xFFFF: none found */
	/* when it was saved, from its directory entry (the console's or
	 * Flycast's clock): 2026, 12, 19, 22, 15, 0; all 0 when unset */
	int year, month, day, hour, minute, second;
} VmuFile;

typedef struct {
	bool ok;              /* laid out as a real VMU's is; false: nothing else here is set */
	char why[80];         /* when not ok, what's wrong, for the log */
	int count;            /* files on the card */
	VmuFile files[VMU_MAX_FILES];
	int free_blocks;      /* save blocks the FAT marks free */
} VmuCard;

/* Read a card's directory. ok false if it isn't a VMU card or its
 * directory or block table don't hold together (a file's chain running off
 * the card, looping, or not as long as its entry says). */
void vmucard_read(const uint8_t* data, size_t len, VmuCard* out);

/* A card with no saves on it (a blank card, as Flycast makes for a game
 * the first time it runs). Only for a card that read ok. */
bool vmucard_empty(const VmuCard* card);

/* The newest save's date on the card, as one number for comparing
 * (YYYYMMDDhhmmss), 0 for none. */
long long vmucard_newest(const VmuCard* card);

/* A save's icon, as the Dreamcast's file manager shows it: its first
 * picture, 32 x 32, from its header's 16 colours (out: RGBA, 0xRRGGBBAA, a
 * row at a time from the top). False if it has none. */
#define VMU_ICON 32
bool vmucard_icon(const uint8_t* data, size_t len, const VmuFile* f, uint32_t out[VMU_ICON * VMU_ICON]);

/* A Dreamcast product number as the VMU Pro names a game's cards: without
 * its dashes and spaces ("MK-51117" -> "MK51117", "T-1204N" -> "T1204N").
 * out holds at least 16 bytes; false if nothing's left or it's too long. */
bool vmucard_pro_id(const char* product, char* out, size_t size);

#endif
