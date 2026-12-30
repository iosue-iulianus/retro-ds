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
	if (!e->sys) return false;
	md5_state_t st;
	md5_init(&st);
	size_t size = 0;
	uint8_t* data = NULL;
	/* (a system not named here isn't supported: never taken for another) */
	switch (e->sys->id) {
	case SYS_SNES:
		/* the whole ROM as played, without a copier header (emu_rom_read_all
		 * strips it, and takes it out of a .zip) */
		data = emu_rom_read_all(romPath, &size);
		break;
	case SYS_PSX: {
		/* the boot program's name as SYSTEM.CNF gives it, then the program */
		char name[64];
		data = disc_boot_program(romPath, name, sizeof(name), &size);
		md5_append(&st, (const md5_byte_t*) name, (int) strlen(name));
		break;
	}
	case SYS_DC: {
		/* the disc's header (IP.BIN's first 256 bytes), then the program it names */
		uint8_t head[256];
		data = disc_dc_boot_program(romPath, head, &size);
		if (data) md5_append(&st, head, sizeof(head));
		break;
	}
	case SYS_COUNT: break;
	}
	if (!data) return false;
	for (size_t off = 0; off < size; off += 1 << 20) {
		size_t k = size - off < (1u << 20) ? size - off : (1u << 20);
		md5_append(&st, data + off, (int) k);
	}
	free(data);
	md5_hex(&st, out);
	return true;
}

/* each system's memory as rcheevos lays it out (consoleinfo.c): one part
 * after another from address 0, each up to its end */
#define NOT_GIVEN -1 /* (the core has no way to it: zeros) */
typedef struct {
	uint32_t end;
	int region;
} RaPart;
static const RaPart raMap[SYS_COUNT][2] = {
	[SYS_SNES] = { { 0x20000, EMU_MEM_WRAM }, { 0xA0000, EMU_MEM_SRAM } },
	[SYS_PSX] = { { 0x200000, EMU_MEM_WRAM }, { 0x200400, NOT_GIVEN /* the scratchpad */ } },
	[SYS_DC] = { { 0x1000000, EMU_MEM_WRAM } },
};

uint32_t ra_game_read(Emu* e, uint32_t addr, uint8_t* buf, uint32_t n) {
	if (!e->sys) return 0;
	uint32_t got = 0, start = 0;
	for (int i = 0; i < 2 && got < n; ++i) {
		const RaPart* p = &raMap[e->sys->id][i];
		uint32_t a = addr + got;
		if (a >= start && a < p->end) {
			size_t size = 0;
			uint8_t* mem = p->region != NOT_GIVEN ? emu_memory(e, p->region, &size) : NULL;
			uint32_t off = a - start, chunk = n - got < p->end - a ? n - got : p->end - a;
			uint32_t avail = !mem || off >= size ? 0 : size - off < chunk ? (uint32_t) (size - off) : chunk;
			if (avail) memcpy(buf + got, mem + off, avail);
			memset(buf + got + avail, 0, chunk - avail);
			got += chunk;
		}
		start = p->end;
	}
	return got;
}
