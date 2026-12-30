/* What differs between the consoles RetroDS plays (docs/SCOPE.md 2.2, kept
 * small): which files are a system's games, how its core takes them, its
 * BIOS, how many core copies it gets, and where its work RAM sits in the
 * CPU's address space. A game's system goes by its file's extension (a
 * .chd's by its contents). */
#ifndef RETRODS_SYSTEM_H
#define RETRODS_SYSTEM_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

typedef enum {
	SYS_SNES,
	SYS_PSX,
	SYS_DC,
	SYS_COUNT,
} SysId;

typedef struct System {
	SysId id;
	const char* key;  /* "snes", "psx", "dreamcast": the ROM folder's name, logs */
	const char* name; /* "Super Nintendo", "PlayStation", "Dreamcast" */
	const char* core; /* the core its games run in: "bsnes", "SwanStation", "Flycast" (its library name: RetroArch's states folder is named by it) */
	/* the game list's files (lowercase, no dot); a .zip holds a game too
	 * when `zip` */
	const char* const* exts;
	bool zip;
	/* the core opens the game itself, from its path (discs), instead of
	 * being handed its bytes: no copier header, no patches, no ROM cache */
	bool fullPath;
	/* core copies: SNES 3 (the game, the map's hidden copy, the logo's);
	 * the others 1 (the game alone: no hidden copy, no logo extracted) */
	int coreCopies;
	/* the BIOS the core wants in its system folder (NULL: none), and the
	 * known good dump's MD5 (lowercase hex) */
	const char* bios;
	const char* biosMd5;
	/* work RAM as the CPU sees it: the address of its byte 0 and the
	 * mirror mask (PSX: 2 MB at 0x00000000, 0x80000000 and 0xA0000000) */
	uint32_t ramBase, ramMask;
	/* rewind and fast forward on L2 / R2 (off for the PlayStation: its
	 * games use L2 and R2; owner, Nov 25, 2026) */
	bool rewindKeys;
	/* its core draws with the GPU (emu_gl.h): no run-ahead, no rewind */
	bool gpu;
	/* its pad has an analog stick: the left stick is the game's, as it is
	 * (never the D-pad while a game plays) */
	bool stick;
} System;

const System* system_get(SysId id);
/* The system whose game this file is, by its extension (a .zip: the
 * SNES), or NULL. A .chd is a PlayStation disc or a Dreamcast one: by
 * what's in it, so give its whole path (a name alone, or a file that
 * can't be opened: the PlayStation's). */
const System* system_for_path(const char* path);
/* Does any system take this file name as a game? */
bool system_is_game_name(const char* name);

/* Which system a .chd is for, learned elsewhere (its code read, or the game
 * list's codes.cache): system_for_path doesn't open it to ask (#192). */
void system_chd_known(const char* path, bool dreamcast);

#endif
