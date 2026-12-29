/* Menu haptics (#109): a light tick under the thumb as the selection moves
 * through RetroDS's menus, as Android's frontends give. Android's own
 * built-in tick (RetroDsActivity.menuTicks), so each device plays the one
 * tuned for it; nothing while a game plays (a game's own rumble would be
 * the core's). Look and Feel's Haptics switches it off.
 *
 * A menu doesn't tick where its selection changes: once a frame it tells
 * what's selected (haptics_menu), and a change since the frame before is
 * the tick. A value stepped under the selection asks for one itself
 * (haptics_tick). */
#ifndef RETRODS_HAPTICS_H
#define RETRODS_HAPTICS_H

#include "config.h"

#include <stdbool.h>

/* Where the selection is: a menu, and with HP(menu, part) a page, tab or
 * pane of it. Moving to another is one tick; into one marked HP_ROLL, which
 * opens on the row it was left on, one for each row down to it. */
enum {
	HP_LIST = 1, HP_DOCK, HP_HELP, HP_SETTINGS, HP_PAGE, HP_PANE, HP_SYSTEM, HP_FOLDERS, HP_UPDATES, HP_ART,
	HP_HOTKEYS, HP_FOLDER_PICKER,
	HP_PAUSE, HP_CHEATS, HP_PATCHES, HP_OVERLAYS, HP_COLOR, HP_KEYPAD, HP_NOTE, HP_CARD, HP_ACHIEVEMENTS,
	HP_SETUP, /* (the setup, #81: HP(HP_SETUP, its step)) */
	HP_GAMEPAGE, HP_GALLERY, /* (a game's page and its gallery, #170) */
	HP_CONSOLES, /* (the console menu, #269) */
};
#define HP(menu, part) ((menu) | ((part) + 1) << 8)
#define HP_ROLL 0x40000000

/* the settings (their haptics), kept for the calls below */
void haptics_init(const Config* cfg);
/* The device can vibrate: where it can't, Look and Feel has no Haptics row.
 * On the desktop only a scripted run "can" (its ticks are lines in the
 * log, for the tests); RETRODS_HAPTICS=0 or 1 says so either way. */
bool haptics_available(void);
/* What's selected in the menu that's open, told once a frame: where, and
 * the item's row and column there. A change is one tick; with L1 or R1
 * pressed (a page's jump), one for each row and column passed, 45 ms apart
 * and eight at most; never two less than 40 ms apart (a held D-pad). */
void haptics_menu(int where, int row, int col);
/* One tick with this frame's: the selected setting's value stepped, or a
 * menu opened from the game. */
void haptics_tick(void);
/* No menu is open (a game plays, a game is starting): ticks still to play
 * are dropped, and the next menu told is taken as it is, without a tick. */
void haptics_none(void);

#endif
