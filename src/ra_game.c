/* RetroAchievements' view of a game: its hash and its memory (ra_game.h). */
#include "ra_game.h"
#include "disc.h"

#include "rhash/md5.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void md5_hex(md5_state_t* st, char out[33]) {
	md5_byte_t d[16];
	md5_finish(st, d);
	for (int i = 0; i < 16; ++i) snprintf(out + i * 2, 3, "%02x", d[i]);
}

bool ra_game_hash(Emu* e, const char* romPath, char out[33]) {
	out[0] = 0;
	md5_state_t st;
	md5_init(&st);
	if (e->sys && e->sys->id == SYS_PSX) {
		/* the boot program's name as SYSTEM.CNF gives it, then the program */
		char name[64];
		size_t size = 0;
		uint8_t* exe = disc_boot_program(romPath, name, sizeof(name), &size);
		if (!exe) return false;
		md5_append(&st, (const md5_byte_t*) name, (int) strlen(name));
		md5_append(&st, exe, (int) size);
		free(exe);
	} else {
		/* the whole ROM as played, without a copier header (emu_rom_read_all
		 * strips it, and takes it out of a .zip) */
		size_t size = 0;
		uint8_t* rom = emu_rom_read_all(romPath, &size);
		if (!rom) return false;
		for (size_t off = 0; off < size; off += 1 << 20) {
			size_t k = size - off < (1u << 20) ? size - off : (1u << 20);
			md5_append(&st, rom + off, (int) k);
		}
		free(rom);
	}
	md5_hex(&st, out);
	return true;
}

uint32_t ra_game_read(Emu* e, uint32_t addr, uint8_t* buf, uint32_t n) {
	bool psx = e->sys && e->sys->id == SYS_PSX;
	uint32_t got = 0;
	while (got < n) {
		uint32_t a = addr + got;
		int region;
		uint32_t off, end;
		if (psx) {
			if (a < 0x200000) region = EMU_MEM_WRAM, off = a, end = 0x200000;
			else if (a < 0x200400) region = -1, off = 0, end = 0x200400; /* the scratchpad */
			else break;
		} else {
			if (a < 0x20000) region = EMU_MEM_WRAM, off = a, end = 0x20000;
			else if (a < 0xA0000) region = EMU_MEM_SRAM, off = a - 0x20000, end = 0xA0000;
			else break;
		}
		size_t size = 0;
		uint8_t* mem = region >= 0 ? emu_memory(e, region, &size) : NULL;
		uint32_t chunk = n - got < end - a ? n - got : end - a;
		if (!mem || off >= size) {
			memset(buf + got, 0, chunk);
		} else {
			uint32_t avail = size - off < chunk ? (uint32_t) (size - off) : chunk;
			memcpy(buf + got, mem + off, avail);
			if (avail < chunk) memset(buf + got + avail, 0, chunk - avail);
		}
		got += chunk;
	}
	return got;
}
