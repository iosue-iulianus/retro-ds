/* What RetroAchievements needs from a game, apart from the client (ra.c):
 * the hash that names it on the server and its memory as the
 * achievements address it. No server, no UI: the harness uses these too. */
#ifndef RETRODS_RA_GAME_H
#define RETRODS_RA_GAME_H

#include "emu.h"

#include <stdbool.h>
#include <stdint.h>

/* The game's RetroAchievements hash (rcheevos' rhash, 32 hex digits and a
 * 0): a Super Nintendo game's is the MD5 of its ROM without a copier
 * header; a PlayStation disc's (a .cue, .chd or .pbp) the MD5 of its boot program's name
 * and the program (rc_hash_psx); a Dreamcast disc's (a .gdi or .chd: the
 * same for both) the MD5 of its header and the program it boots
 * (rc_hash_dreamcast), each disc of a set its own. False if the game can't
 * be read. */
bool ra_game_hash(Emu* e, const char* romPath, char out[33]);

/* n bytes of the game's memory from addr as RetroAchievements numbers it
 * (rcheevos' consoleinfo.c): the Super Nintendo's work RAM at 0 to
 * $1FFFF, the cartridge's save RAM from $20000 to $9FFFF; the
 * PlayStation's 2 MB of RAM at 0 to $1FFFFF, its scratchpad at $200000
 * to $2003FF (not given by the core: zeros); the Dreamcast's 16 MB of
 * work RAM at 0 to $FFFFFF. Bytes the game hasn't got
 * (save RAM it doesn't have) read as 0. Returns how many bytes were
 * given: fewer than n past the end of the map. */
uint32_t ra_game_read(Emu* e, uint32_t addr, uint8_t* buf, uint32_t n);

#endif
