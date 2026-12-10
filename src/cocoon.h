/* RetroDS in Cocoon (Cocoon Shell, an Android frontend; issue #53).
 *
 * Cocoon lists the emulators it can start for each platform as "players",
 * from its own platform files (android/<platform>.yaml in its repository).
 * It also imports a platform file as custom players (Cocoon: Settings >
 * Library & Data > Platforms > Custom players, import). cocoon_export writes two such
 * files, snes.yaml and psx.yaml, each holding RetroDS's player alone, into
 * <data folder>/cocoon, for the player to import (Settings > Integrations >
 * Add RetroDS to Cocoon). The player is the one proposed for Cocoon's own
 * lists: LauncherActivity, started with VIEW and the game's content URI. */
#ifndef RETRODS_COCOON_H
#define RETRODS_COCOON_H

#include <stdbool.h>
#include <stddef.h>

/* The file for one platform ("snes" or "psx"), or NULL. */
const char* cocoon_platform_file(const char* platform);

/* Writes snes.yaml and psx.yaml into dataDir/cocoon. folder gets that
 * folder as the player sees it (RetroDS/cocoon on the internal storage). On
 * failure msg says why. */
bool cocoon_export(const char* dataDir, char* folder, size_t folderSize, char* msg, size_t msgSize);

#endif
