/* PlayStation discs, as .cue sheets with their .bin tracks, .chd (MAME's
 * compressed discs) or .pbp (the PSP's eboots, the first disc of one),
 * and Dreamcast discs as .gdi or .chd: what RetroDS reads itself (the core
 * reads the rest). Each function takes the disc's path and goes by its
 * extension, and a .chd by what's in it. */
#ifndef RETRODS_DISC_H
#define RETRODS_DISC_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* The game's code: the serial in the boot line of the disc's SYSTEM.CNF
 * (BOOT = cdrom:\SLUS_000.67;1 gives "SLUS-00067"); a disc without one
 * (a PSX.EXE boots) gets the CRC32 of its volume descriptor as 8 hex
 * digits. A Dreamcast disc's (.gdi, or a .chd of a GD-ROM): the product
 * number in its header ("T1204N"; "MK-51052-2" for a set's second disc).
 * False if the disc or its data track can't be read. */
bool disc_code(const char* discPath, char* out, size_t n);
/* The same, and whether it's a Dreamcast disc: a .chd is opened once for
 * both (#192). dreamcast is set even when the code can't be read. */
bool disc_code_system(const char* discPath, char* out, size_t n, bool* dreamcast);
/* How many times a .chd has been opened so far (the game list's scan logs its own) */
int disc_chd_opens(void);

/* Is this .chd a Dreamcast disc (a GD-ROM, by the kind of its track list),
 * not a PlayStation one (#195)? Opens the file: system_for_path keeps the
 * answer. False for any other file. */
bool disc_is_gdrom(const char* path);

/* A Dreamcast disc's release date from its header (IP.BIN 0x50,
 * "20010529"): what openMenu's corrections of a few discs' numbers go by
 * (vmucard_pro_id, #175). False if it isn't a Dreamcast disc (.gdi or
 * .chd) or can't be read. */
bool disc_dc_date(const char* discPath, char date[9]);

/* A Dreamcast disc's product number (the same on every disc of a set),
 * which disc it is and of how many ("GD-ROM2/2" in its header; 1 of 1 when
 * it doesn't say), #259. False as disc_dc_date. */
bool disc_dc_set(const char* discPath, char product[16], int* disc, int* of);

/* The name Flycast gives the game's VMU card, by the disc's product number
 * as its header has it: "T1204N.A1.bin" ("T8120D__50.A1.bin": a number with
 * spaces in it), the same for every disc of a set. False if the disc can't
 * be read or has no number. */
bool disc_dc_card(const char* discPath, char* out, size_t n);

/* A file on the disc's data track (a Dreamcast disc's: on any of its game's tracks) by its path ("BIN/F_TITLE0.BIN", any
 * case, no version), malloc'd (*n its size, up to 8 MB); NULL if it
 * isn't there or can't be read. */
uint8_t* disc_read_file(const char* discPath, const char* path, size_t* n);
/* A part of one, for a file too large to take whole (an archive of the
 * game's): `want` bytes (up to 8 MB) from `from`. NULL if they aren't all there. */
uint8_t* disc_read_part(const char* discPath, const char* path, uint32_t from, uint32_t want);

/* The program the disc boots, as RetroAchievements finds it for its hash
 * (rcheevos' rc_hash_psx): SYSTEM.CNF's BOOT line, else PSX.EXE. Its path
 * as the boot line gives it ("SLUS_000.67") goes in name; the data,
 * malloc'd, is the PS-X EXE header's size plus the header's 2048 bytes
 * (the file's size without one). NULL if there's none. */
uint8_t* disc_boot_program(const char* discPath, char* name, size_t nameN, size_t* n);

/* The same for a Dreamcast disc (rcheevos' rc_hash_dreamcast): its header
 * (IP.BIN's first 256 bytes) in head, and the program it names, malloc'd,
 * from whichever track it's on (often the last). NULL if the disc isn't a
 * Dreamcast's or has none. */
uint8_t* disc_dc_boot_program(const char* discPath, uint8_t head[256], size_t* n);

#endif
