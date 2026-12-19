/* The VMU Pro sync's page (issue #175): the Dreamcast games' cards on the
 * Duo and on a VMU Pro, their saves as the Dreamcast's own file manager
 * shows them (each save's icon from its header, its blocks under it), which
 * way each card will go (src/vmusync.c's rule), the player's choice where
 * both changed, and the sync itself. In RetroDS's own look (the owner, Dec
 * 19, 2026: the VMU's look is for the app on the VMU Pro).
 *
 * While the owner picks from the mockups, its layout is a test's variable
 * (RETRODS_VMUSYNC_LAYOUT: list, one list on the list's screen and the
 * chosen game's saves on the other; screens, the Duo's cards on the list's
 * screen and the VMU Pro's on the other). RETRODS_VMUSYNC opens it at start
 * with the VMU Pro's cards read from a folder standing for its SD card
 * ("duo=DIR;pro=DIR;records=FILE;address=TEXT": the mockups' staged link, no
 * network); RETRODS_VMUSYNC_ASK=1 opens the question on the first card
 * changed on both sides. */
#ifndef RETRODS_VMUSYNC_PAGE_H
#define RETRODS_VMUSYNC_PAGE_H

#include "config.h"

#include <stdbool.h>

/* a Dreamcast game the list has: its product number (the list's code,
 * "MK-51117"), its name as the list shows it, and where its card is on the
 * Duo (<its save folder>/<product>.A1.bin) */
typedef struct {
	char product[24];
	char name[160];
	char duo[1100];
} VmuSyncGame;

/* the test's staged page is asked for (RETRODS_VMUSYNC); its folder for
 * the Duo's cards, or NULL */
bool vmusync_page_test(void);
const char* vmusync_page_test_duo(void);

void vmusync_page_open(const Config* cfg, const VmuSyncGame* games, int n);
bool vmusync_page_is_open(void);
void vmusync_page_close(void);
/* this turn's buttons and touches; false once it's closed */
bool vmusync_page_input(int ls);
/* both screens; ls is the list's (the touch screen) */
void vmusync_page_draw(int ls);

#endif
