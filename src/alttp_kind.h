/* A ROM of A Link to the Past other than the USA release, as alttp.c is told
 * about it: what it does its own way. A changed game's file fills one in
 * (alttp_retranslation.c) and its module carries it (GameModule.variant,
 * modules.h); game_alttp.c hands it to alttp_new. Everything not here is
 * read from the ROM as for the USA release. */
#ifndef RETRODS_ALTTP_KIND_H
#define RETRODS_ALTTP_KIND_H

#include "alttp.h"

#define ALTTP_MENU_ROW0 3 /* the items screen's first row shown (alttp_items' picture starts there) */

struct AltKind {
	uint32_t crc;       /* the ROM as played (no copier header) */
	uint16_t frameEdge; /* its windows' frame: the top and bottom tile ($F9 in the USA ROM) */
	int framePal;       /* ... and the frame's palette (7) */
	/* its items screen (ALTTP-10) into alttp_menu: the game's $7E1000 buffer */
	void (*build_items)(Alttp* a, bool ringOn);
	/* what else its items screen depends on, mixed into k */
	uint32_t (*items_key)(const Alttp* a, uint32_t k);
	/* alttp_items_hit, alttp_select (once the game would open its screen),
	 * alttp_items_panes, alttp_write_ranges: its own */
	int (*items_hit)(const Alttp* a, int x, int y);
	int (*select)(const Alttp* a, int item, Write* out, int max);
	int (*items_panes)(int rects[][4], int max);
	const WriteRange* writes;
	int nWrites;
};

/* For a kind's own code: the ROM (SNES addresses), the work RAM of the last
 * update (offsets in its 128 KB), the items screen's 32 x 32 tilemap, and
 * the selection ring at column c, row r of it */
uint8_t alttp_rom8(const Alttp* a, uint32_t addr);
uint16_t alttp_rom16(const Alttp* a, uint32_t addr);
uint8_t alttp_ram8(const Alttp* a, uint32_t off);
uint16_t alttp_ram16(const Alttp* a, uint32_t off);
uint16_t* alttp_menu(Alttp* a);
void alttp_menu_ring(Alttp* a, int c, int r);

#endif
