/* The VMU Pro sync's page (issue #175): the Dreamcast games' cards on the
 * Duo and on a VMU Pro, their saves as the Dreamcast's own file manager
 * shows them (each save's icon from its header, its blocks under it), which
 * way each card will go (src/vmusync.c's rule), the player's choice where
 * both changed, and the sync itself. In RetroDS's own look (the owner, Dec
 * 19, 2026: the VMU's look is for the app on the VMU Pro).
 *
 * The organizer (#174, folded in) is the same page: the Duo's card for a
 * game as a grid on the left, the VMU Pro's on the right (the owner, Dec
 * 19, 2026), its saves as the Dreamcast's file manager shows them.
 *
 * While the owner picks from the mockups, these are a test's variables:
 * RETRODS_VMUSYNC opens it at start with the VMU Pro's cards read from a
 * folder standing for its SD card ("duo=DIR;pro=DIR;records=FILE;
 * address=TEXT": the mockups' staged link, no network; pro=none: no VMU
 * Pro answers; data=DIR: where vmu-sync/ is; slow=MS: the VMU Pro's side
 * takes that long, on its thread as the network's does; network=1: no
 * folder, the network as a player has it (tools/vmupro_mock.py); fail=pro or duo: a
 * card written there breaks off halfway; wait=1: not opened
 * at start);
 * RETRODS_VMUSYNC_SWITCH=pick gives each side its own game picker (else
 * one for both); _GAME the game shown first (its VMU Pro id), _SIDE and
 * _SAVE the save chosen first, _MENU=1 a save's menu open, _ASK=1 the
 * question open on a card changed on both sides. */
#ifndef RETRODS_VMUSYNC_PAGE_H
#define RETRODS_VMUSYNC_PAGE_H

#include "config.h"
#include "discset.h"

#include <stdbool.h>
#include <stddef.h>

/* a Dreamcast game the list has: its product number (the list's code,
 * "MK-51117"), its name as the list shows it, and where its card is on the
 * Duo (<its save folder>/<product>.A1.bin) */
typedef struct {
	char product[24];
	char date[9];   /* its disc's release date (IP.BIN), "" if unknown: openMenu's id goes by it (vmucard_pro_id) */
	char name[160];
	char duo[1100];
	/* A game on more than one disc (#259, DC-17; set NULL: no other card):
	 * the card another disc's folder has, with saves, that the game doesn't
	 * use ("": none), the discs the two are beside, and whether the player
	 * has yet to say which one it uses (it's left out of the sync till then) */
	const DiscSet* set;
	char other[1100];
	int disc[2];
	bool unsure;
} VmuSyncGame;

/* the test's staged page is asked for (RETRODS_VMUSYNC); its folder for
 * the Duo's cards, or NULL */
bool vmusync_page_test(void);
const char* vmusync_page_test_duo(void);

/* a game's name without its file's tags and version (name: 160 bytes) */
void vmusync_tidy_name(char* name);

/* first: the game shown first (its product number or VMU Pro id; NULL: the first) */
void vmusync_page_open(const Config* cfg, const VmuSyncGame* games, int n, const char* first);
bool vmusync_page_is_open(void);
void vmusync_page_close(void);
/* this turn's buttons and touches; false once it's closed */
bool vmusync_page_input(int ls);
/* both screens; ls is the list's (the touch screen) */
void vmusync_page_draw(int ls);

/* The VMU Pro's address, typed in Settings > Integrations ("": found on
 * the network each time it's looked for), kept in <state_dir>/vmu-sync/vmupro.txt */
void vmusync_address(const Config* cfg, char* out, size_t n);
bool vmusync_set_address(const Config* cfg, const char* address);

#endif
