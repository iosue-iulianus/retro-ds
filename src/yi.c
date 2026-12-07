/* Super Mario World 2: Yoshi's Island's second screen
 * (docs/games/yoshis-island.md). Addresses and routines are the
 * brunovalads/yoshisisland-disassembly's names (no code copied). Every
 * picture is the game's own: taken on a hidden core copy (YI-7), the
 * places below measured in the harness, Dec 6, 2026, and checked again
 * each time a sheet is made (glyphs_check). */
#include "yi.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

bool yi_is(const char* gameCode) {
	return gameCode && (!strcmp(gameCode, "D138F224") || !strcmp(gameCode, "CF98DDAA"));
}

bool yi_rev1(const char* gameCode) {
	return gameCode && !strcmp(gameCode, "CF98DDAA");
}

/* ------------------------------------------------------------ reading */

static int rd16(const uint8_t* p) {
	return p[0] | p[1] << 8;
}

void yi_state(const uint8_t* w, size_t n, YiState* o) {
	memset(o, 0, sizeof *o);
	if (!w || n < 0x2000) return;
	o->mode = rd16(w + 0x0118) & 0xFF;
	/* (the map and its own steps: prepare, fade in, the map, a level's
	 * progress shown, the score flip; YI-1) */
	o->map = o->mode >= 0x20 && o->mode <= 0x28; /* (and $08 after it: game_yi.c) */
	/* (a level: its name and fade in, played, lost, left (its fade out,
	 * $1E and $1F); the boss rooms and the middle ring's restart. Not its end: the score screen, mode $10 after
	 * the goal and $31 after a boss, is the game's own count: the logo, YI-1) */
	o->level = (o->mode >= 0x0B && o->mode <= 0x15 && o->mode != 0x10) || o->mode == 0x30 || (o->mode >= 0x32 && o->mode <= 0x36) ||
	           o->mode == 0x3A || o->mode == 0x3B || o->mode == 0x1E || o->mode == 0x1F;
	/* (one byte each: the byte after the cursor is the game's own, changing
	 * while the hand plays its animation as a level is chosen) */
	o->world = (w[0x0218] / 2) % 6;
	o->stage = w[0x021A] % YI_STAGES;
	o->cursor = w[0x1112] % 12;
	o->file = (w[0x030E] / 2) % 3;
	o->stars = rd16(w + 0x03B6) / 10;
	o->red = rd16(w + 0x03B4);
	o->flowers = rd16(w + 0x03B8);
	o->lives = rd16(w + 0x0379);
	o->coins = rd16(w + 0x037B);
	memcpy(o->items, w + 0x0357, YI_ITEMS);
	memcpy(o->open, w + 0x0222, YI_STAGES);
	o->pause = w[0x0B0F];
	o->selBox = w[0x0CF4];
	o->page = w[0x0CF5];
	memcpy(o->pageItems, w + 0x0CF6, 3);
	o->itemsOff = w[0x0B48] != 0;
}

int yi_eggs(const uint8_t* sram, size_t n) {
	if (!sram || n < 0x1DF8) return 0;
	int e = rd16(sram + 0x1DF6) / 2; /* (s_cur_egg_inv_size: eggs x 2) */
	return e < 0 ? 0 : e > 6 ? 6 : e;
}

bool yi_pause_screen(const YiState* st) {
	/* (and $14: an item's effect, the pause screen still up, before the way down) */
	return st->level && st->pause >= 0x0B && st->pause <= 0x14;
}

/* each file: 104 bytes (bank10 save_game); its backup; the checksums:
 * $7777 less the sum of its 52 words (bank08 save_file_checksum) */
static const int FILE_AT[3] = { 0x7C00, 0x7C68, 0x7CD0 };
static const int BACKUP_AT[3] = { 0x7D38, 0x7DA0, 0x7E08 };

static int file_sum(const uint8_t* p) {
	unsigned s = 0;
	for (int i = 0; i < 52; ++i) s += (unsigned) rd16(p + 2 * i);
	return (int) ((0x7777 - s) & 0xFFFF);
}

bool yi_file(const uint8_t* sram, size_t n, int f, YiFile* o) {
	memset(o, 0, sizeof *o);
	if (!sram || n < 0x8000 || f < 0 || f > 2) return false;
	const uint8_t* p = sram + FILE_AT[f];
	o->used = file_sum(p) == rd16(sram + 0x7E70 + 2 * f);
	o->lives = rd16(p);
	memcpy(o->score, p + 3, YI_STAGES);
	memcpy(o->items, p + 0x4B, YI_ITEMS);
	return o->used;
}

/* ------------------------------------------------------------ the runs */

static void wait(Emu* e, int n) {
	for (int i = 0; i < n; ++i) emu_frame_blind(e, 0);
}
/* (a press as the harness's tap: 3 frames held, 9 let go) */
static void tap(Emu* e, uint32_t k) {
	for (int i = 0; i < 3; ++i) emu_frame_blind(e, k);
	wait(e, 9);
}
/* n frames, the last one drawn and kept: `lines` of it */
static bool wait_shot(Emu* e, int n, uint32_t* out, int lines) {
	wait(e, n - 1);
	emu_frame(e, 0);
	if (emu_cancelled(e)) return false;
	if (e->w != YI_FW || e->h < lines || !e->fb) {
		fprintf(stderr, "Yoshi's Island: a picture wasn't the game's (%dx%d)\n", e->w, e->h);
		return false;
	}
	for (int y = 0; y < lines; ++y) memcpy(out + y * YI_FW, e->fb + y * e->w, YI_FW * 4);
	return true;
}
static void poke16(Emu* e, uint32_t a, int v) {
	emu_write8(e, a, (uint8_t) v);
	emu_write8(e, a + 1, (uint8_t) (v >> 8));
}
static int mode_of(Emu* e) {
	return emu_read16(e, 0x7E0118) & 0xFF;
}
static int bright_of(Emu* e) {
	uint8_t b = emu_read8(e, 0x7E0200);
	return (b & 0x80) ? 0 : b & 0x0F;
}
/* frames till the game is where cond says, at most max: the runs wait on
 * the game, not the clock (Dec 7, 2026: the fixed waits were most of a
 * 34 s run on the Duo) */
static bool until(Emu* e, bool (*cond)(Emu*), int max) {
	for (int i = 0; i < max; ++i) {
		if (emu_cancelled(e)) return false;
		if (cond(e)) return true;
		emu_frame_blind(e, 0);
	}
	return !emu_cancelled(e) && cond(e);
}
/* a run's step that didn't come (logged: which, and where the game was) */
static bool stopped(Emu* e, const char* what) {
	if (!emu_cancelled(e))
		fprintf(stderr, "Yoshi's Island: the art run stopped waiting for %s (mode %02X, pause %02X, message %02X)\n", what, mode_of(e),
		        emu_read8(e, 0x7E0B0F), emu_read8(e, 0x7E0D0F));
	return false;
}
static bool at_title(Emu* e) { return mode_of(e) == 0x07 && bright_of(e) == 15; }
static bool at_files(Emu* e) { return mode_of(e) == 0x0A && bright_of(e) == 15; }
static bool left_files(Emu* e) { return mode_of(e) != 0x0A; }
static bool on_map(Emu* e) { return mode_of(e) == 0x22; }
static bool in_level(Emu* e) { return mode_of(e) == 0x0F && bright_of(e) == 15; }
/* from power on to the map: past "Nintendo presents", the title (mode
 * $07), the file menu ($0A; file f: the menu starts on the file the save
 * says was played last, $707E7C, so the hidden copy's save is told it's
 * f), each press once the game shows its screen, A again if it isn't taken */
static bool to_map(Emu* e, int f) {
	size_t sn = 0;
	uint8_t* sr = emu_memory(e, EMU_MEM_SRAM, &sn);
	if (!sr || sn < 0x8000) return false;
	sr[0x7E7C] = (uint8_t) f, sr[0x7E7D] = 0;
	if (!until(e, at_title, 900)) return stopped(e, "the title");
	wait(e, 20);
	tap(e, K_START);
	if (!until(e, at_files, 600)) return stopped(e, "the file menu");
	wait(e, 20);
	tap(e, K_START);
	wait(e, 40);
	bool left = false;
	for (int i = 0; i < 4 && !left; ++i) {
		tap(e, K_A);
		left = until(e, left_files, 60);
	}
	if (!left) return stopped(e, "the file chosen");
	if (!until(e, on_map, 900)) return stopped(e, "the map");
	wait(e, 20);
	return !emu_cancelled(e) && (mode_of(e) == 0x22 || stopped(e, "the map, settled"));
}

/* the art run's battery RAM (32 KB) */
static void art_sram(uint8_t* d) {
	memset(d, 0, 0x8000);
	uint8_t f[104] = { 0 };
	f[0] = 3, f[2] = 4; /* (3 lives; the game on 1-5: the cursor's there) */
	for (int w = 0; w < 6; ++w) {
		for (int s = 0; s < 12; ++s) f[3 + w * 12 + s] = s < 10 ? 0x80 | 100 : 0x80; /* (all beaten at 100; the two the game marks itself) */
	}
	for (int i = 0; i < 9; ++i) f[0x4B + i] = (uint8_t) (i + 1);
	memcpy(d + FILE_AT[0], f, 104);
	memcpy(d + BACKUP_AT[0], f, 104);
	int s = file_sum(f);
	d[0x7E70] = d[0x7E76] = (uint8_t) s, d[0x7E71] = d[0x7E77] = (uint8_t) (s >> 8);
}

bool yi_art_save(const char* path) {
	uint8_t* d = malloc(0x8000);
	if (!d) return false;
	art_sram(d);
	FILE* o = fopen(path, "wb");
	bool ok = o && fwrite(d, 1, 0x8000, o) == 0x8000;
	if (o) ok = fclose(o) == 0 && ok;
	free(d);
	return ok;
}

/* YI-13: the title's logo. The title's sky is day from an empty battery
 * RAM and night from one with the game's progress; the logo is the same
 * on both, the sky and clouds behind it aren't: the logo is what the two
 * pictures share (the bits of cloud in front of the letters' feet come
 * back too). From power on, Start past "Nintendo presents", the frame
 * 604 (the title's colours still). Pieces under 20 pixels on their own,
 * where the skies happen to match, are left out. */
#define LOGO_X 30
#define LOGO_Y 15
#define LOGO_W 186
#define LOGO_H 60
static bool title_frame(const char* rom, bool night, uint32_t* out, volatile bool* cancel) {
	Emu e = { 0 };
	if (!emu_open(&e, rom, NULL, false)) return false;
	e.cancel = cancel;
	size_t sn = 0;
	uint8_t* sr = emu_memory(&e, EMU_MEM_SRAM, &sn);
	bool ok = sr && sn >= 0x8000;
	if (ok) {
		memset(sr, 0, sn);
		if (night) {
			/* (a file last played in World 6: its night sky; all at 100 is
			 * day with six stars) */
			uint8_t f[104] = { 0 };
			f[0] = 3, f[2] = 0x46, f[3] = 0x80 | 100;
			for (int w = 0; w < 6; ++w) f[3 + w * 12 + 10] = f[3 + w * 12 + 11] = 0x80;
			memcpy(sr + FILE_AT[0], f, 104);
			memcpy(sr + BACKUP_AT[0], f, 104);
			int sum = file_sum(f);
			sr[0x7E70] = sr[0x7E76] = (uint8_t) sum, sr[0x7E71] = sr[0x7E77] = (uint8_t) (sum >> 8);
		}
		wait(&e, 400);
		for (int i = 0; i < 4; ++i) emu_frame_blind(&e, K_START);
		ok = wait_shot(&e, 200, out, YI_FH);
	}
	emu_close(&e);
	return ok;
}
uint8_t* yi_title_logo(const char* rom, int* w, int* h, volatile bool* cancel) {
	size_t n = (size_t) YI_FW * YI_FH;
	uint32_t* day = malloc(n * 4), *night = malloc(n * 4);
	uint8_t* rgba = calloc((size_t) LOGO_W * LOGO_H, 4);
	bool ok = day && night && rgba && title_frame(rom, false, day, cancel) && title_frame(rom, true, night, cancel);
	for (int y = 0; ok && y < LOGO_H; ++y) {
		for (int x = 0; x < LOGO_W; ++x) {
			uint32_t a = day[(LOGO_Y + y) * YI_FW + LOGO_X + x];
			if (a != night[(LOGO_Y + y) * YI_FW + LOGO_X + x]) continue;
			uint8_t* o = rgba + (y * LOGO_W + x) * 4;
			o[0] = a & 0xFF, o[1] = (a >> 8) & 0xFF, o[2] = (a >> 16) & 0xFF, o[3] = 255;
		}
	}
	/* (specks: pieces under 20 pixels) */
	int* todo = ok ? malloc(sizeof(int) * LOGO_W * LOGO_H) : NULL;
	uint8_t* seen = ok ? calloc(LOGO_W * LOGO_H, 1) : NULL;
	for (int i0 = 0; todo && seen && i0 < LOGO_W * LOGO_H; ++i0) {
		if (!rgba[i0 * 4 + 3] || seen[i0]) continue;
		int k = 0, head = 0;
		todo[k++] = i0, seen[i0] = 1;
		while (head < k) {
			int i = todo[head++], x = i % LOGO_W, y = i / LOGO_W;
			for (int dy = -1; dy <= 1; ++dy)
				for (int dx = -1; dx <= 1; ++dx) {
					int nx = x + dx, ny = y + dy, j = ny * LOGO_W + nx;
					if (nx < 0 || ny < 0 || nx >= LOGO_W || ny >= LOGO_H || seen[j] || !rgba[j * 4 + 3]) continue;
					seen[j] = 1, todo[k++] = j;
				}
		}
		if (k < 20)
			for (int t = 0; t < k; ++t) rgba[todo[t] * 4 + 3] = 0;
	}
	free(todo), free(seen), free(day), free(night);
	if (!ok) {
		free(rgba);
		return NULL;
	}
	*w = LOGO_W, *h = LOGO_H;
	return rgba;
}

/* the pause screens' numbers (stars x 10, red coins, flowers, lives,
 * coins, the first three items): every digit in each place shows somewhere */
static const int PAUSES[7][8] = {
	{ 140, 17, 3, 12, 34, 1, 2, 3 },
	{ 85, 9, 0, 567, 89, 4, 5, 6 },
	{ 300, 20, 5, 10, 0, 7, 8, 9 },
	{ 265, 4, 1, 0, 0, 0, 0, 0 },
	{ 79, 4, 1, 0, 0, 0, 0, 0 },
	{ 59, 4, 1, 0, 0, 0, 0, 0 },
	{ 90, 4, 1, 0, 0, 0, 0, 0 },
};
enum { PL_P1, PL_P2, PL_P3, PL_P4, PL_P5, PL_P6, PL_P7, PL_MSG, PL_SCORE, PL_HAND0, PL_HAND7, PL_MSG2, PL_X1, PL_X2, PL_X3, PL_MSG3 };

/* the pause screen with v's numbers (PAUSES), into out */
static bool pause_plate(Emu* e, const int* v, uint32_t* out) {
	poke16(e, 0x7E03B6, v[0]);
	poke16(e, 0x7E03B4, v[1]);
	poke16(e, 0x7E03B8, v[2]);
	poke16(e, 0x7E0379, v[3]);
	poke16(e, 0x7E037B, v[4]);
	for (int i = 0; i < 3; ++i) emu_write8(e, 0x7E0357 + (uint32_t) i, (uint8_t) v[5 + i]);
	wait(e, 2);
	tap(e, K_START);
	if (!wait_shot(e, 120, out, YI_FH)) return false;
	tap(e, K_START);
	wait(e, 80);
	return !emu_cancelled(e);
}
/* from the map into 1-5 (the cursor on it), every tutorial message marked seen */
static bool into_level(Emu* e) {
	poke16(e, 0x7E1112, 4);
	wait(e, 20);
	tap(e, K_A);
	if (!until(e, in_level, 900)) return stopped(e, "1-5");
	wait(e, 10);
	poke16(e, 0x7E0372, 0xFFFF);
	return !emu_cancelled(e);
}
/* message m on the screen ($704070: its number, in the Super FX's RAM, the
 * save's; the box's state on), shot once the game has written it out */
static bool msg_plate(Emu* e, int m, uint32_t* out) {
	size_t sn = 0;
	uint8_t* sr = emu_memory(e, EMU_MEM_SRAM, &sn);
	if (!sr || sn < 0x8000) return false;
	sr[0x4070] = (uint8_t) m, sr[0x4071] = 0;
	poke16(e, 0x7E0D0F, 1);
	return wait_shot(e, 120, out, YI_FH);
}
/* a message closed, page by page (A once each is written out: 90 frames) */
static bool close_msg(Emu* e) {
	for (int i = 0; i < 8 && emu_read8(e, 0x7E0D0F); ++i) {
		tap(e, K_A);
		wait(e, 90);
	}
	if (emu_read8(e, 0x7E0D0F)) return stopped(e, "a message closed");
	wait(e, 10);
	return !emu_cancelled(e);
}

bool yi_run_glyphs(Emu* e, uint32_t* out, void (*chalk)(const uint32_t* out, void* ctx), void* ctx) {
	const size_t plate = (size_t) YI_FW * YI_FH;
	if (!to_map(e, 0)) return false;
	/* (a state on the map: back there for the hand and the SCORE view at the end) */
	size_t n = emu_state_size(e);
	void* onMap = n ? malloc(n) : NULL;
	bool ok = onMap && emu_state_save(e, onMap);
	if (!ok) fprintf(stderr, "Yoshi's Island: the art run couldn't take a state on the map\n");
	/* first the chalk (YI-24: the second screen's "Loading . . ." while the
	 * rest is made): into 1-5, the tutorial message "If baby Mario falls off
	 * Yoshi's back..." ($25: the chalkboard, its frame, most letters) and
	 * "There are very dangerous Donut Lifts..." ($0A: the L), the first
	 * left as the game leaves it for the next (A, then the next over it) */
	ok = ok && into_level(e) && msg_plate(e, 0x25, out + PL_MSG * plate);
	if (ok) tap(e, K_A), wait(e, 90);
	ok = ok && msg_plate(e, 0x0A, out + PL_MSG3 * plate);
	if (ok && chalk) chalk(out, ctx);
	/* "Grab baby Mario! Jump or even use..." ($2C, its first page: the p and
	 * the ! of YI-22's Tap!), then its pages closed: the game won't pause
	 * with a message up */
	if (ok) tap(e, K_A), wait(e, 90);
	ok = ok && msg_plate(e, 0x2C, out + PL_MSG2 * plate) && close_msg(e);
	for (int k = 0; ok && k < 7; ++k) ok = pause_plate(e, PAUSES[k], out + (size_t) k * plate);
	/* the items crossed out, as the game draws them where it has items off
	 * ($0B48: other pictures of them uploaded as it pauses; YI-23): 1 to 9
	 * in one pause, three at a time, the game's window moved on with RIGHT
	 * (two presses to the third box, then one a step: 1-3, 4-6, 7-9) */
	if (ok) {
		for (int i = 0; i < YI_ITEMS; ++i) emu_write8(e, 0x7E0357 + (uint32_t) i, (uint8_t) (i < 9 ? i + 1 : 0));
		emu_write8(e, 0x7E0B48, 1);
		wait(e, 2);
		tap(e, K_START);
		for (int k = 0; ok && k < 3; ++k) {
			if (k) {
				for (int r = 0; r < (k == 1 ? 5 : 3); ++r) tap(e, K_RIGHT);
				if (emu_read8(e, 0x7E0CF5) != 3 * k) ok = stopped(e, "the items' window");
			}
			ok = ok && wait_shot(e, k ? 30 : 120, out + (size_t) (PL_X1 + k) * plate, YI_FH);
		}
		tap(e, K_START);
		wait(e, 80);
	}
	/* back on the map: the game's hand (YI-3) with the cursor on 1-1, then
	 * on 1-8 (each once the hand has got there: it travels); the SCORE view
	 * (a 100 board): the cursor on SCORE ($1112 = 10), A (once the hand has
	 * got there, and A isn't taken till it has) */
	ok = ok && emu_state_load(e, onMap) && (wait(e, 2), mode_of(e) == 0x22 || stopped(e, "the map, from its state"));
	free(onMap);
	if (!ok) return false;
	poke16(e, 0x7E1112, 0);
	if (!wait_shot(e, 60, out + PL_HAND0 * plate, YI_FH)) return false;
	poke16(e, 0x7E1112, 7);
	if (!wait_shot(e, 60, out + PL_HAND7 * plate, YI_FH)) return false;
	poke16(e, 0x7E1112, 10);
	wait(e, 60);
	tap(e, K_A);
	/* (the 100 boards flash: shot on a frame with 1-1's in the boards' green) */
	if (!wait_shot(e, 200, out + PL_SCORE * plate, YI_FH)) return false;
	for (int i = 0; i < 64 && (out[PL_SCORE * plate + 40 * YI_FW + 36] & 0xFFFFFF) != 0x42A508; ++i)
		if (!wait_shot(e, 1, out + PL_SCORE * plate, YI_FH)) return false;
	return true;
}

/* three pictures with the game's hand in three places: each pixel as two
 * of them have it (the hand's in one at most) */
static void majority(const uint32_t* a, const uint32_t* b, const uint32_t* c, uint32_t* out, size_t n) {
	for (size_t i = 0; i < n; ++i) out[i] = a[i] == b[i] || a[i] == c[i] ? a[i] : b[i];
}

/* the score boards' green ($08A542), counted */
static int green(const uint32_t* px, size_t n) {
	int g = 0;
	for (size_t i = 0; i < n; ++i) g += (px[i] & 0xFFFFFF) == 0x42A508;
	return g;
}

bool yi_run_panels(Emu* e, int file, int first, const void* state, uint32_t* out, int* worlds, void (*done)(int w, void* ctx), void* ctx) {
	*worlds = 0;
	/* (the player's own game, on its map: no boot; else from power on) */
	/* (the state can be from the map's fade in or its panel's animations:
	 * waited for till the map waits on the player) */
	bool there = state && emu_state_load(e, state) && until(e, on_map, 600);
	if (!there && state) {
		fprintf(stderr, "Yoshi's Island: the game's state didn't come to its map (mode %02X): booting\n", mode_of(e));
		emu_reset(e); /* (from power on: the state's game is wherever it was) */
	}
	if (!there && !to_map(e, file)) return false;
	const size_t np = (size_t) YI_FW * YI_PANEL_H;
	uint32_t* tmp = malloc(np * 3 * 4);
	if (!tmp) return false;
	bool ok = true;
	for (int i = 0; i < 6 && ok; ++i) {
		int w = i == 0 ? first % 6 : i <= first % 6 ? i - 1 : i; /* (first, then the others in order) */
		/* (a world the game hasn't opened: its first level not open) */
		if (!emu_read8(e, 0x7E0222 + (uint32_t) (w * 12))) continue;
		/* the map drawn again for world w: the world, mode $20 (prepare the map) */
		poke16(e, 0x7E0218, w * 2);
		poke16(e, 0x7E0118, 0x20);
		/* (till the game's back on its map, then a moment for the panel: not a fixed 300) */
		int f = 0;
		do wait(e, 4), f += 4;
		while (mode_of(e) != 0x22 && f < 400 && !emu_cancelled(e));
		wait(e, 24);
		if (mode_of(e) != 0x22) {
			ok = false;
			break;
		}
		static const int at[3] = { 0, 7, 10 };
		for (int i = 0; i < 3 && ok; ++i) {
			poke16(e, 0x7E1112, at[i]);
			ok = wait_shot(e, 20, tmp + (size_t) i * np, YI_PANEL_H);
		}
		if (!ok) break;
		majority(tmp, tmp + np, tmp + 2 * np, out + (size_t) (w * 2) * np, np);
		/* the scores: SCORE ($1112 = 10), A; back with A */
		poke16(e, 0x7E1112, 10);
		wait(e, 20);
		tap(e, K_A);
		/* (the game flashes its 100 boards red and green: of eight pictures
		 * 6 frames apart, the one with the most green) */
		ok = wait_shot(e, 160, out + (size_t) (w * 2 + 1) * np, YI_PANEL_H); /* (the boards flip over one by one: all over by 160) */
		int best = ok ? green(out + (size_t) (w * 2 + 1) * np, np) : 0;
		for (int i = 0; i < 8 && ok; ++i) {
			ok = wait_shot(e, 6, tmp, YI_PANEL_H);
			int g = green(tmp, np);
			if (ok && g > best) best = g, memcpy(out + (size_t) (w * 2 + 1) * np, tmp, np * 4);
		}
		/* (the SCORE view closed again: left open, the next world's redraw keeps some of it) */
		tap(e, K_A);
		wait(e, 30);
		*worlds |= 1 << w;
		if (ok && done) done(w, ctx);
	}
	free(tmp);
	return ok && *worlds;
}

/* ------------------------------------------------------------ pieces */

typedef struct {
	int w, h;
	uint32_t* px; /* ABGR8888; alpha 0: see-through */
} Pic;

struct Yi {
	uint32_t* plates; /* the glyph run's */
	Pic hand;         /* the game's hand, and where it is from a slot's picture's top left */
	int handDx, handDy;
	uint32_t* panels; /* the player's (12 pictures) */
	int worlds;
	uint32_t chalk, board;
	int msgDx[3], msgDy[3]; /* each message picture's box from where the first run found it (MSG_LEFT, MSG_TOP) */
};

static const uint32_t* plate(const Yi* y, int k) {
	return y->plates + (size_t) k * YI_FW * YI_FH;
}
static uint32_t px_at(const Yi* y, int k, int x, int yy) {
	return plate(y, k)[yy * YI_FW + x];
}
/* The message pictures (PL_MSG, PL_MSG2, PL_MSG3): the game puts its box
 * above or below Yoshi, so where it is depends on where the run found him.
 * Places on them are written where the first runs found it (the chalk's
 * top left at MSG_LEFT, MSG_TOP) and moved to where it is (msg_find) */
#define MSG_LEFT 61
#define MSG_TOP 23
static int msg_slot(int pl) {
	return pl == PL_MSG2 ? 1 : pl == PL_MSG3 ? 2 : 0;
}
static int msg_dx(const Yi* y, int pl) {
	return y->msgDx[msg_slot(pl)];
}
static int msg_dy(const Yi* y, int pl) {
	return y->msgDy[msg_slot(pl)];
}
/* the box's chalk: its top down column 100 (inside the box wherever the
 * game puts it), its left along a row 10 below */
static bool msg_find(Yi* y, int pl) {
	const uint32_t* m = plate(y, pl);
	const uint32_t chalk = 0xFF4A6329u; /* (41, 99, 74) */
	int top = -1, left = -1;
	for (int yy = 0; yy < YI_FH - 10 && top < 0; ++yy)
		if (m[yy * YI_FW + 100] == chalk) top = yy;
	for (int x = 0; top >= 0 && x < YI_FW && left < 0; ++x)
		if (m[(top + 10) * YI_FW + x] == chalk) left = x;
	if (top < 0 || left < 0 || abs(left - MSG_LEFT) > 40 || abs(top - MSG_TOP) > 60) {
		fprintf(stderr, "Yoshi's Island: message picture %d's box not found\n", msg_slot(pl));
		return false;
	}
	y->msgDx[msg_slot(pl)] = left - MSG_LEFT, y->msgDy[msg_slot(pl)] = top - MSG_TOP;
	return true;
}
#define RGB(r, g, b) (0xFF000000u | (uint32_t) (b) << 16 | (uint32_t) (g) << 8 | (uint32_t) (r))
#define BLACK 0xFF000000u

static Pic pic_new(int w, int h) {
	Pic p = { w, h, calloc((size_t) w * (size_t) h, 4) };
	return p;
}
static void pic_free(Pic* p) {
	free(p->px);
	p->px = NULL;
}
static Pic crop(const uint32_t* src, int srcW, int x, int y, int w, int h) {
	Pic p = pic_new(w, h);
	for (int j = 0; p.px && j < h; ++j) memcpy(p.px + j * w, src + (y + j) * srcW + x, (size_t) w * 4);
	return p;
}
/* black reached from the edge through black made see-through, black next
 * to a coloured pixel kept (the piece's own outline: YI-9) */
static void cut_black(Pic* p) {
	int n = p->w * p->h;
	uint8_t* bg = calloc((size_t) n, 1);
	int* todo = malloc(sizeof(int) * (size_t) n);
	if (!bg || !todo) {
		free(bg), free(todo);
		return;
	}
	int k = 0;
#define B(i) ((p->px[i] & 0xFFFFFF) == 0)
#define SEED(i) do { int i_ = (i); if (!bg[i_] && B(i_)) bg[i_] = 1, todo[k++] = i_; } while (0)
	for (int x = 0; x < p->w; ++x) {
		SEED(x);
		SEED((p->h - 1) * p->w + x);
	}
	for (int y = 0; y < p->h; ++y) {
		SEED(y * p->w);
		SEED(y * p->w + p->w - 1);
	}
	while (k) {
		int i = todo[--k], x = i % p->w, y = i / p->w;
		if (x > 0) SEED(i - 1);
		if (x < p->w - 1) SEED(i + 1);
		if (y > 0) SEED(i - p->w);
		if (y < p->h - 1) SEED(i + p->w);
	}
	for (int y = 0; y < p->h; ++y) {
		for (int x = 0; x < p->w; ++x) {
			int i = y * p->w + x;
			if (!bg[i]) continue;
			bool near = false;
			for (int dy = -1; dy <= 1 && !near; ++dy) {
				for (int dx = -1; dx <= 1; ++dx) {
					int nx = x + dx, ny = y + dy;
					if (nx >= 0 && ny >= 0 && nx < p->w && ny < p->h && !B(ny * p->w + nx)) near = true;
				}
			}
			if (!near) p->px[i] = 0;
		}
	}
#undef SEED
#undef B
	free(bg), free(todo);
}

/* a w x h screen to draw on */
typedef struct {
	uint32_t* px;
	int w, h;
} Canvas;
static void putk(Canvas* c, const Pic* p, int x0, int y0, int kx, int ky) {
	if (!p->px) return;
	for (int y = 0; y < p->h; ++y) {
		for (int x = 0; x < p->w; ++x) {
			uint32_t v = p->px[y * p->w + x];
			if (!(v >> 24)) continue;
			for (int j = 0; j < ky; ++j) {
				int yy = y0 + y * ky + j;
				if (yy < 0 || yy >= c->h) continue;
				uint32_t* row = c->px + (size_t) yy * c->w;
				for (int i = 0; i < kx; ++i) {
					int xx = x0 + x * kx + i;
					if (xx >= 0 && xx < c->w) row[xx] = v;
				}
			}
		}
	}
}
/* a piece k times the game's pixels */
static void put(Canvas* c, const Pic* p, int x0, int y0, int k) {
	putk(c, p, x0, y0, k, k);
}
static void paste_px(Pic* dst, const uint32_t* src, int srcW, int sx, int sy, int w, int h, int dx, int dy) {
	for (int j = 0; j < h; ++j) {
		for (int i = 0; i < w; ++i) {
			if (dx + i < 0 || dy + j < 0 || dx + i >= dst->w || dy + j >= dst->h) continue;
			dst->px[(dy + j) * dst->w + dx + i] = src[(sy + j) * srcW + sx + i];
		}
	}
}

/* ---- the background (YI-9): the message box's chalk and frame */
#define FRAME_X 53
#define FRAME_Y 15
static void background(const Yi* y, Canvas* c, bool chalk) {
	if (!chalk) {
		for (int i = 0; i < c->w * c->h; ++i) c->px[i] = BLACK;
		return;
	}
	for (int i = 0; i < c->w * c->h; ++i) c->px[i] = y->chalk;
	int k = c->h >= 720 ? c->h / 360 : 1, t = 8 * k;
	const uint32_t* m = plate(y, PL_MSG);
	int fx0 = FRAME_X + msg_dx(y, PL_MSG), fy0 = FRAME_Y + msg_dy(y, PL_MSG);
	/* the corner, a top piece, a side piece; mirrored for the other sides */
	Pic corner = crop(m, YI_FW, fx0, fy0, 8, 8), top = crop(m, YI_FW, fx0 + 8, fy0, 8, 8), side = crop(m, YI_FW, fx0, fy0 + 8, 8, 8);
	Pic f = pic_new(8, 8);
	for (int pass = 0; pass < 4 && f.px; ++pass) {
		bool fx = pass & 1, fy = pass & 2;
		/* (pass 0: top-left, 1: top-right, 2: bottom-left, 3: bottom-right) */
		for (int j = 0; j < 8; ++j)
			for (int i = 0; i < 8; ++i) f.px[j * 8 + i] = corner.px[(fy ? 7 - j : j) * 8 + (fx ? 7 - i : i)];
		putk(c, &f, fx ? c->w - t : 0, fy ? c->h - t : 0, k, k);
	}
	for (int x = t; x + t <= c->w - t; x += t) {
		for (int pass = 0; pass < 2; ++pass) {
			for (int j = 0; j < 8; ++j)
				for (int i = 0; i < 8; ++i) f.px[j * 8 + i] = top.px[(pass ? 7 - j : j) * 8 + i];
			putk(c, &f, x, pass ? c->h - t : 0, k, k);
		}
	}
	for (int yy = t; yy + t <= c->h - t; yy += t) {
		for (int pass = 0; pass < 2; ++pass) {
			for (int j = 0; j < 8; ++j)
				for (int i = 0; i < 8; ++i) f.px[j * 8 + i] = side.px[j * 8 + (pass ? 7 - i : i)];
			putk(c, &f, pass ? c->w - t : 0, yy, k, k);
		}
	}
	pic_free(&f), pic_free(&corner), pic_free(&top), pic_free(&side);
}

/* ---- the world panel (YI-3) */
#define PAN_X 14
#define PAN_Y 15
#define PAN_W 229
#define PAN_H 91
/* the slots' pictures: the top row's six, the bottom row's level 7, 8,
 * the Extra, the Bonus (in the map's picture) */
static void slot_xy(int s, int* x, int* y) {
	if (s < 6) *x = 32 + 32 * s, *y = 31;
	else *x = 32 + 32 * (s - 6), *y = 71;
}
/* the SCORE button's picture, and where it goes once the white box is out */
#define SCORE_SX 168
#define SCORE_SY 71
#define SCORE_CX 174 /* (SCORE or back, left of START) */
#define SCORE_CY 83
#define START_CX 215 /* YI-15 */

/* the panel of world w as the game draws it, scores or not, the white box
 * and #1 out and SCORE (or back, or nothing) in their place (YI-3) */
enum { BTN_NONE, BTN_SCORE, BTN_BACK };
/* a plate as the score boards' frame (black, white, black) with their
 * green inside, a word of the message's chalk letters on it: letters as
 * x, y, w on the message (its lines' tops: 9 rows from there) */
static void plate_word(const Yi* y, Pic* p, int cx, int cy, int pw, const int (*letters)[3], int n) {
	int ph = 24, x0 = cx - pw / 2, y0 = cy - ph / 2;
	for (int j = 0; j < ph; ++j) {
		for (int i = 0; i < pw; ++i) {
			int e = i < j ? i : j;
			if (pw - 1 - i < e) e = pw - 1 - i;
			if (ph - 1 - j < e) e = ph - 1 - j;
			p->px[(y0 + j) * YI_FW + x0 + i] = e == 0 || e == 2 ? BLACK : e == 1 ? RGB(255, 255, 255) : y->board;
		}
	}
	int tw = -1;
	for (int k = 0; k < n; ++k) tw += letters[k][2] + 1;
	const uint32_t* m = plate(y, PL_MSG);
	int x = x0 + (pw - tw) / 2;
	for (int k = 0; k < n; ++k) {
		for (int j = 0; j < 9; ++j)
			for (int i = 0; i < letters[k][2]; ++i) {
				uint32_t v = m[(letters[k][1] + msg_dy(y, PL_MSG) + j) * YI_FW + letters[k][0] + msg_dx(y, PL_MSG) + i];
				if (v != y->chalk) p->px[(y0 + 7 + j) * YI_FW + x + i] = v;
			}
		x += letters[k][2] + 1;
	}
}
/* "back" (line 2's "back,") and "start" (s from "falls", t from "the", a
 * from "falls", r from "Mario") on message $25 */
static const int BACK_WORD[1][3] = { { 153, 50, 30 } };
static const int START_WORD[5][3] = { { 184, 34, 6 }, { 70, 66, 7 }, { 168, 34, 7 }, { 138, 34, 6 }, { 70, 66, 7 } };

/* the panel of world w as the game draws it, scores or not, the white box
 * and #1 out and SCORE (or back, or nothing) and START in their place (YI-3, YI-15) */
static Pic panel_alone(const Pic* p);
static Pic panel(const Yi* y, int w, bool scores, int btn, bool start) {
	const size_t np = (size_t) YI_FW * YI_PANEL_H;
	const uint32_t* icons = y->panels + (size_t) (w * 2) * np;
	const uint32_t* src = y->panels + (size_t) (w * 2 + (scores ? 1 : 0)) * np;
	Pic p = crop(src, YI_FW, 0, 0, YI_FW, YI_PANEL_H);
	if (!p.px) return p;
	uint32_t fill = p.px[65 * YI_FW + 20];
	/* (the box, from its top to the panel's bottom, in the panel's colour) */
	for (int yy = 61; yy < 104; ++yy)
		for (int x = 156; x < 238; ++x) p.px[yy * YI_FW + x] = fill;
	if (btn == BTN_SCORE) paste_px(&p, icons, YI_FW, SCORE_SX, SCORE_SY, 24, 24, SCORE_CX - 12, SCORE_CY - 12);
	if (btn == BTN_BACK) plate_word(y, &p, SCORE_CX, SCORE_CY, 36, BACK_WORD, 1);
	if (start) plate_word(y, &p, START_CX, SCORE_CY, 43, START_WORD, 5);
	Pic r = panel_alone(&p);
	pic_free(&p);
	return r;
}

/* the panel alone, from a map picture (YI_FW x YI_PANEL_H): black outside
 * it, its bottom edge closed (a map sprite pokes through it in some
 * pictures) */
static Pic panel_alone(const Pic* p) {
	Pic q = crop(p->px, YI_FW, 0, PAN_Y, YI_FW, PAN_H);
	uint32_t f2 = q.px[50 * YI_FW + 20];
	for (int yy = 9; yy < PAN_H; ++yy) {
		int a = -1, b = -1;
		for (int x = 0; x < YI_FW; ++x)
			if (q.px[yy * YI_FW + x] == f2) a = a < 0 ? x : a, b = x;
		if (a < 0) {
			for (int x = 0; x < YI_FW; ++x) q.px[yy * YI_FW + x] = BLACK;
			continue;
		}
		for (int x = 0; x < a; ++x) q.px[yy * YI_FW + x] = BLACK;
		for (int x = b + 1; x < YI_FW; ++x) q.px[yy * YI_FW + x] = BLACK;
	}
	int a = -1, b = -1;
	for (int x = 0; x < YI_FW; ++x)
		if (q.px[(PAN_H - 3) * YI_FW + x] == f2) a = a < 0 ? x : a, b = x;
	for (int x = a + 1; a >= 0 && x < b; ++x) q.px[(PAN_H - 2) * YI_FW + x] = f2, q.px[(PAN_H - 1) * YI_FW + x] = BLACK;
	Pic r = crop(q.px, YI_FW, PAN_X, 0, PAN_W, PAN_H);
	pic_free(&q);
	return r;
}

/* ---- the pause screen's text (YI-4, YI-6): 8-pixel cells, rows 17 lines */
enum { ROW_STARS, ROW_COINS, ROW_FLOWERS, ROW_TOTAL, ROW_HIGH };
static const int ROW_TOP[5] = { 54, 78, 102, 134, 158 };
#define ROW_X 24
#define ROW_W 208
#define ROW_H 17
/* each digit: its plate, row and cell */
static const int DIGIT[10][3] = {
	{ PL_P1, ROW_FLOWERS, 200 }, { PL_P1, ROW_STARS, 136 }, { PL_P4, ROW_STARS, 136 }, { PL_P1, ROW_FLOWERS, 152 },
	{ PL_P1, ROW_STARS, 144 },   { PL_P6, ROW_STARS, 144 }, { PL_P4, ROW_STARS, 144 }, { PL_P5, ROW_STARS, 144 },
	{ PL_P2, ROW_STARS, 144 },   { PL_P7, ROW_STARS, 144 },
};
static void cell(const Yi* y, Pic* row, int pl, int r, int sx, int dx, int cells) {
	paste_px(row, plate(y, pl), YI_FW, sx, ROW_TOP[r], 8 * cells, ROW_H, dx - ROW_X, 0);
}
static void digit(const Yi* y, Pic* row, int d, int dx) {
	cell(y, row, DIGIT[d][0], DIGIT[d][1], DIGIT[d][2], dx, 1);
}
#define DOT(row, dx) cell(y, row, PL_P2, ROW_STARS, 136, dx, 1)
#define SPACE(row, dx) cell(y, row, PL_P2, ROW_STARS, 192, dx, 1)
static void pts(const Yi* y, Pic* row, int v) {
	if (v <= 1) cell(y, row, PL_P2, ROW_FLOWERS, 208, 208, 2); /* Pt. */
	else cell(y, row, PL_P1, ROW_STARS, 208, 208, 2);         /* Pts. */
}
static void points(const Yi* y, Pic* row, int v, bool dotted) {
	if (v >= 100) {
		cell(y, row, PL_P3, ROW_TOTAL, 192, 192, 2);
		return;
	}
	if (v >= 10) digit(y, row, v / 10, 192);
	else if (dotted) DOT(row, 192);
	else SPACE(row, 192);
	digit(y, row, v % 10, 200);
}
/* a counted row: n of its whole; all of them: the game's own yellow row */
static Pic count_row(const Yi* y, int r, int n) {
	static const int whole[3] = { 30, 20, 5 };
	if (n >= whole[r]) return crop(plate(y, PL_P3), YI_FW, ROW_X, ROW_TOP[r], ROW_W, ROW_H);
	Pic row = crop(plate(y, PL_P1), YI_FW, ROW_X, ROW_TOP[r], ROW_W, ROW_H);
	if (!row.px) return row;
	if (n < 0) n = 0;
	if (r == ROW_FLOWERS) {
		digit(y, &row, n % 10, 152);
		points(y, &row, n * 10, false);
		pts(y, &row, n * 10);
	} else {
		if (n >= 10) digit(y, &row, n / 10, 136);
		else DOT(&row, 136);
		digit(y, &row, n % 10, 144);
		points(y, &row, n, false);
		pts(y, &row, n);
	}
	return row;
}
static Pic total_row(const Yi* y, int r, int v) {
	Pic row = crop(plate(y, PL_P1), YI_FW, ROW_X, ROW_TOP[r], ROW_W, ROW_H);
	if (!row.px) return row;
	if (v < 0) v = 0;
	points(y, &row, v, true);
	pts(y, &row, v);
	return row;
}
static Pic divider(const Yi* y) {
	return crop(plate(y, PL_P1), YI_FW, ROW_X, 128, ROW_W, 7);
}

/* ---- the pause bar (YI-5, YI-6) */
#define BAR_Y 184
#define BAR_H 30
static const int BIG[10][2] = { /* the star count's digits, 16 wide */
	{ PL_P2, 104 }, { PL_P1, 104 }, { PL_P4, 104 }, { PL_P3, 104 }, { PL_P1, 120 },
	{ PL_P6, 120 }, { PL_P4, 120 }, { PL_P5, 120 }, { PL_P2, 120 }, { PL_P7, 120 },
};
/* an item box (YI-5): the first box's frame unselected (p1's second), the
 * item from the box it was shown in */
#define BOX_Y 188
static const int BOX_X[3] = { 165, 189, 213 };
static Pic item_box(const Yi* y, int item, bool off) {
	Pic b = crop(plate(y, PL_P1), YI_FW, BOX_X[1], BOX_Y, 22, 22);
	if (!b.px) return b;
	if (item >= 1 && item <= 9) {
		int k = (item - 1) / 3, i = (item - 1) % 3;
		paste_px(&b, plate(y, (off ? PL_X1 : PL_P1) + k), YI_FW, BOX_X[i] + 3, BOX_Y + 3, 16, 16, 3, 3);
	} else {
		paste_px(&b, plate(y, PL_P6), YI_FW, BOX_X[0] + 3, BOX_Y + 3, 16, 16, 3, 3);
	}
	return b;
}

/* ------------------------------------------------------------ set up */

/* the glyph plates are where they should be: the message's chalk, the
 * pause screen's yellow row, a 100 board */
static bool glyphs_check(const Yi* y) {
	uint32_t chalk = px_at(y, PL_MSG, 100, 60);
	if (chalk != RGB(41, 99, 74)) {
		fprintf(stderr, "Yoshi's Island: the message box isn't where it should be (%08X)\n", chalk);
		return false;
	}
	/* (the pause screen: the stars row's yellow S, on p3 only) */
	bool yellow = false, white = false;
	for (int x = 56; x < 96; ++x) {
		for (int j = 0; j < ROW_H; ++j) {
			uint32_t a = px_at(y, PL_P3, x, ROW_TOP[0] + j), b = px_at(y, PL_P1, x, ROW_TOP[0] + j);
			if ((a & 0xFF) > 200 && ((a >> 16) & 0xFF) < 100) yellow = true;
			if ((b & 0xFFFFFF) == 0xFFFFFF) white = true;
		}
	}
	if (!yellow || !white) {
		fprintf(stderr, "Yoshi's Island: the pause screen isn't where it should be\n");
		return false;
	}
	/* (the SCORE view: 1-1's 100 board, in the boards' green; the run slips a step if a press isn't taken) */
	if ((px_at(y, PL_SCORE, 36, 40) & 0xFFFFFF) != 0x42A508) {
		fprintf(stderr, "Yoshi's Island: the SCORE view isn't where it should be\n");
		return false;
	}
	/* (the items crossed out: the X's white through each box's middle) */
	for (int k = 0; k < 3; ++k) {
		for (int i = 0; i < 3; ++i) {
			bool cross = false;
			for (int d = -1; d <= 1; ++d)
				if ((px_at(y, PL_X1 + k, BOX_X[i] + 11 + d, BOX_Y + 11) & 0xFFFFFF) == 0xFFFFFF) cross = true;
			if (!cross) {
				fprintf(stderr, "Yoshi's Island: item %d crossed out isn't where it should be\n", 3 * k + i + 1);
				return false;
			}
		}
	}
	return true;
}

Yi* yi_new(const uint32_t* glyphs) {
	Yi* y = calloc(1, sizeof *y);
	size_t n = (size_t) YI_FW * YI_FH * YI_GLYPH_PLATES;
	if (!y || !(y->plates = malloc(n * 4))) {
		free(y);
		return NULL;
	}
	memcpy(y->plates, glyphs, n * 4);
	if (!msg_find(y, PL_MSG) || !msg_find(y, PL_MSG2) || !msg_find(y, PL_MSG3) || !glyphs_check(y)) {
		yi_free(y);
		return NULL;
	}
	y->chalk = px_at(y, PL_MSG, 100, 60);
	y->board = px_at(y, PL_SCORE, 36, 40); /* (inside 1-1's 100 board) */
	/* the hand: what the cursor on 1-1 adds round it, against the cursor on 1-8 */
	int x0 = YI_FW, y0 = YI_FH, x1 = -1, y1 = -1;
	for (int yy = 24; yy < 76; ++yy) {
		for (int x = 16; x < 76; ++x) {
			if (px_at(y, PL_HAND0, x, yy) == px_at(y, PL_HAND7, x, yy)) continue;
			x0 = x < x0 ? x : x0, x1 = x > x1 ? x : x1, y0 = yy < y0 ? yy : y0, y1 = yy > y1 ? yy : y1;
		}
	}
	if (x1 >= x0) {
		y->hand = pic_new(x1 - x0 + 1, y1 - y0 + 1);
		for (int yy = y0; y->hand.px && yy <= y1; ++yy)
			for (int x = x0; x <= x1; ++x)
				if (px_at(y, PL_HAND0, x, yy) != px_at(y, PL_HAND7, x, yy)) y->hand.px[(yy - y0) * y->hand.w + x - x0] = px_at(y, PL_HAND0, x, yy);
		int sx, sy;
		slot_xy(0, &sx, &sy);
		y->handDx = x0 - sx, y->handDy = y0 - sy;
	}
	if (y->hand.w < 10 || y->hand.h < 10) {
		fprintf(stderr, "Yoshi's Island: the hand isn't where it should be (%dx%d)\n", y->hand.w, y->hand.h);
		yi_free(y);
		return NULL;
	}
	return y;
}

void yi_free(Yi* y) {
	if (!y) return;
	pic_free(&y->hand);
	free(y->plates);
	free(y->panels);
	free(y);
}

void yi_set_panels(Yi* y, const uint32_t* panels, int worlds) {
	size_t n = (size_t) YI_FW * YI_PANEL_H * 12;
	if (!y->panels) y->panels = malloc(n * 4);
	if (!y->panels) return;
	memcpy(y->panels, panels, n * 4);
	y->worlds = worlds;
}

bool yi_has_panels(const Yi* y) {
	return y && y->panels && y->worlds;
}

/* ------------------------------------------------------------ pages */

static void put_cut(Canvas* c, Pic* p, int x, int yy, int k, bool chalk) {
	if (chalk) cut_black(p);
	put(c, p, x, yy, k);
}

static int strip_groups(const Yi* y, const YiState* st, Pic g[5]);
static void blit(Pic* dst, const Pic* src, int dx, int dy);

/* the card's rows (YI-4): w x h in the game's pixels, at k from (x, y) */
#define CARD_H (24 * 3 + 10 + ROW_H)

/* YI-22: "Tap!" in the tutorial messages' chalk letters (T from "Timer"
 * and a from "falls" in $25, p from "Jump" and ! from "Mario!" in $2C),
 * 12 lines (the p's tail), the rest see-through; out NULL: the size only */
void yi_tap_word(const Yi* y, uint32_t* out, int* w, int* h) {
	static const int TAP[4][4] = { { PL_MSG, 70, 82, 7 }, { PL_MSG, 168, 34, 7 }, { PL_MSG2, 94, 50, 7 }, { PL_MSG2, 176, 34, 3 } };
	int tw = -1;
	for (int i = 0; i < 4; ++i) tw += TAP[i][3] + 1;
	*w = tw, *h = 12;
	if (!out || !y) return;
	memset(out, 0, sizeof(uint32_t) * (size_t) tw * 12);
	int x = 0;
	for (int i = 0; i < 4; ++i) {
		const uint32_t* m = plate(y, TAP[i][0]);
		uint32_t bg = m[60 * YI_FW + 100];
		for (int j = 0; j < 12; ++j)
			for (int q = 0; q < TAP[i][3]; ++q) {
				uint32_t c2 = m[(TAP[i][2] + msg_dy(y, TAP[i][0]) + j) * YI_FW + TAP[i][1] + msg_dx(y, TAP[i][0]) + q];
				if (c2 != bg) out[j * tw + x + q] = c2;
			}
		x += TAP[i][3] + 1;
	}
}

/* ---- YI-24: "Loading . . ." in the game's chalk while the rest of the
 * art is made. The L from "Lifts" ($0A), the o, a and d from "Mario" and
 * "Countdown", the i, n, g and the full stop from "begin." ($25); a space
 * is 4 of the font's pixels, the dots spaced as the game spaces its own
 * ". . ." ($23); each 12 rows from its line's top (the g's tail in) */
static const int LOADING[][4] = {
	{ PL_MSG3, 70, 66, 6 }, { PL_MSG, 149, 34, 7 }, { PL_MSG, 168, 34, 7 }, { PL_MSG, 137, 66, 7 }, { PL_MSG, 155, 82, 3 },
	{ PL_MSG, 159, 82, 7 }, { PL_MSG, 147, 82, 7 }, { -1, 0, 0, 3 }, { PL_MSG, 167, 82, 2 }, { -1, 0, 0, 3 },
	{ PL_MSG, 167, 82, 2 }, { -1, 0, 0, 3 }, { PL_MSG, 167, 82, 2 },
};
#define LOADING_N ((int) (sizeof LOADING / sizeof LOADING[0]))

Yi* yi_new_chalk(const uint32_t* glyphs) {
	Yi* y = calloc(1, sizeof *y);
	size_t n = (size_t) YI_FW * YI_FH * YI_GLYPH_PLATES;
	if (!y || !(y->plates = calloc(n, 4))) {
		free(y);
		return NULL;
	}
	size_t np = (size_t) YI_FW * YI_FH;
	memcpy(y->plates + PL_MSG * np, glyphs + PL_MSG * np, np * 4);
	memcpy(y->plates + PL_MSG3 * np, glyphs + PL_MSG3 * np, np * 4);
	if (!msg_find(y, PL_MSG) || !msg_find(y, PL_MSG3)) {
		yi_free(y);
		return NULL;
	}
	y->chalk = px_at(y, PL_MSG, 100, 60);
	return y;
}

int yi_loading_len(void) {
	return LOADING_N;
}

void yi_draw_loading(const Yi* y, bool chalk, int shown, int w, int h, uint32_t* px) {
	Canvas c = { px, w, h };
	background(y, &c, chalk);
	int tw = -1;
	for (int i = 0; i < LOADING_N; ++i) tw += LOADING[i][3] + 1;
	Pic word = pic_new(tw, 12);
	int x = 0;
	for (int i = 0; word.px && i < LOADING_N && i < shown; ++i) {
		int pl = LOADING[i][0];
		if (pl >= 0) {
			const uint32_t* m = plate(y, pl);
			int sx = LOADING[i][1] + msg_dx(y, pl), sy = LOADING[i][2] + msg_dy(y, pl);
			for (int j = 0; j < 12; ++j)
				for (int q = 0; q < LOADING[i][3]; ++q) {
					uint32_t v = m[(sy + j) * YI_FW + sx + q];
					if (v != y->chalk) word.px[j * tw + x + q] = v;
				}
		}
		x += LOADING[i][3] + 1;
	}
	/* (as big as fits in half the screen's width, a whole scale) */
	int k = w / 2 / tw;
	if (k > h / 4 / 12) k = h / 4 / 12;
	if (k < 1) k = 1;
	put(&c, &word, (w - tw * k) / 2, (h - 12 * k) / 2, k);
	pic_free(&word);
}

void yi_draw_map_page(const Yi* y, const YiState* st, const YiFile* f, const YiRun* runs, const YiView* v, int w, int h,
                      uint32_t* px, YiHits* hits) {
	Canvas c = { px, w, h };
	memset(hits, 0, sizeof *hits);
	background(y, &c, v->chalk);
	int world = v->world;
	if (!yi_has_panels(y) || !(y->worlds & (1 << world))) return;
	int frame = v->chalk && h >= 720 ? 8 * (h / 360) : 0;
	int inW = w - 2 * frame - 32, inH = h - 2 * frame;
	/* the panel as big as fits across, in about half the height (6 times on
	 * the Duo's top screen) */
	int kp = 1;
	for (int t = 16; t >= 1; --t)
		if (t * PAN_W <= inW && t * PAN_H <= inH * 55 / 100) {
			kp = t;
			break;
		}
	/* (the panel at the bottom, next to the game screen; the rest above it: the owner, Dec 6, 2026) */
	int px0 = (w - kp * PAN_W) / 2, py0 = h - frame - 2 * kp - PAN_H * kp;
	Pic pan = panel(y, world, v->scores, v->scores ? BTN_BACK : BTN_SCORE, v->start);
	/* the game's hand where the game's cursor is (YI-3: the game screen's panel is covered, YI-14) */
	if (pan.px && y->hand.px && v->hand >= 0 && v->hand <= 10) {
		int hx, hy;
		if (v->hand == 10) hx = SCORE_CX - 12, hy = SCORE_CY - 12;
		else slot_xy(v->hand, &hx, &hy);
		hx += y->handDx - PAN_X, hy += y->handDy - PAN_Y;
		for (int j = 0; j < y->hand.h; ++j)
			for (int i = 0; i < y->hand.w; ++i) {
				uint32_t c2 = y->hand.px[j * y->hand.w + i];
				if ((c2 >> 24) && hx + i >= 0 && hy + j >= 0 && hx + i < pan.w && hy + j < pan.h) pan.px[(hy + j) * pan.w + hx + i] = c2;
			}
	}
	/* YI-20: on a tab, as the game puts it there (the hand's top left 19
	 * right of the tab's left edge, on the panel's line 21) */
	if (pan.px && y->hand.px && v->tab >= 0 && v->tab < 6) {
		int hx = 33 + 32 * v->tab + 19 - PAN_X, hy = 21 - PAN_Y;
		for (int j = 0; j < y->hand.h; ++j)
			for (int i = 0; i < y->hand.w; ++i) {
				uint32_t c2 = y->hand.px[j * y->hand.w + i];
				if ((c2 >> 24) && hx + i >= 0 && hy + j >= 0 && hx + i < pan.w && hy + j < pan.h) pan.px[(hy + j) * pan.w + hx + i] = c2;
			}
	}
	put_cut(&c, &pan, px0, py0, kp, v->chalk);
	pic_free(&pan);
	hits->panel[0] = px0, hits->panel[1] = py0, hits->panel[2] = PAN_W * kp, hits->panel[3] = PAN_H * kp;
	/* taps (in the panel's pixels: the map's less 14 across, 15 down) */
#define HIT(r, X, Y, W, H) (r[0] = px0 + (X) * kp, r[1] = py0 + (Y) * kp, r[2] = (W) * kp, r[3] = (H) * kp)
	for (int t = 0; t < 6; ++t)
		if (y->worlds & (1 << t)) HIT(hits->tab[t], 33 + 32 * t - PAN_X, 0, 30, 10);
	for (int s2 = 0; s2 < 10; ++s2) {
		int x, yy;
		slot_xy(s2, &x, &yy);
		HIT(hits->slot[s2], x - 4 - PAN_X, yy - 4 - PAN_Y, 32, 36);
	}
	HIT(hits->score, SCORE_CX - 18 - PAN_X, SCORE_CY - 12 - PAN_Y, 36, 24);
	if (v->start) HIT(hits->start, START_CX - 22 - PAN_X, SCORE_CY - 12 - PAN_Y, 43, 24);
#undef HIT

	/* YI-22: "Tap!" right of the tabs, five of the panel's pixels above
	 * its top (its picture yi_tap_word, flashing: game_yi.c) */
	int tapW = 0, tapH = 0;
	yi_tap_word(y, NULL, &tapW, &tapH);
	hits->tap[0] = px0 + (PAN_W - 6 - tapW) * kp, hits->tap[1] = py0 - 5 * kp, hits->tap[2] = tapW * kp, hits->tap[3] = tapH * kp;

	/* above it, all at one scale, as big as fits in what's left: a column
	 * with the Extra and Bonus progress and the lives; the card's rows; the
	 * items. In one row, the items as many across as leave them biggest
	 * (the owner, Dec 6, 2026: bigger, more rows); or, where that's
	 * bigger (a 4:3 screen), the column and the card, the items in two
	 * rows under them (the owner, Dec 7, 2026: the 4:3 screen's too small;
	 * the column's slot picture out, the game shows it) */
	int zy = frame, zh = hits->tap[1] - 2 - zy, zx = frame + 16, zw = w - 2 * zx; /* (down to Tap!'s top) */
	const int colW = 56, colH = 24 + 6 + 20, rowsW = ROW_W, gap = 10, gapB = 0;
	int k = 1, cols = 9;
	bool two = false;
	for (int t = 12; t >= 1 && k == 1; --t) {
		for (int cc = 9; cc >= 5; --cc) {
			int rows = (YI_ITEMS + cc - 1) / cc, iw = cc * 24 - 2, ih = rows * 24 - 2;
			int bw = colW + gap + rowsW + 2 * gap + iw, bh = CARD_H > ih ? CARD_H : ih;
			if (bw * t <= zw && bh * t <= zh) {
				k = t, cols = cc, two = false;
				break;
			}
		}
		if (k > 1 || t == 1) break;
		for (int cc = 14; cc >= 9; --cc) {
			int rows = (YI_ITEMS + cc - 1) / cc, iw = cc * 24 - 2, ih = rows * 24 - 2;
			int aw = colW + gap + rowsW, bw = aw > iw ? aw : iw, bh = CARD_H + gapB + ih;
			if (bw * t <= zw && bh * t <= zh) {
				k = t, cols = cc, two = true;
				break;
			}
		}
	}
	int rowsN = (YI_ITEMS + cols - 1) / cols, itemsW = cols * 24 - 2, itemsH = rowsN * 24 - 2;
	int aW = colW + gap + rowsW;
	int blockW = two ? (aW > itemsW ? aW : itemsW) : aW + 2 * gap + itemsW;
	int blockH = two ? CARD_H + gapB + itemsH : (CARD_H > itemsH ? CARD_H : itemsH);
	int bx = zx + (zw - blockW * k) / 2, by = zy + (zh - blockH * k) / 2;
	int ax = two ? zx + (zw - aW * k) / 2 : bx; /* (the column and the card) */
	int s = v->card;
	/* the Extra and Bonus progress (YI-5): the 100 board, n/8, at the column's top */
	int n100 = 0;
	for (int i = 0; f && i < 8; ++i) n100 += (f->score[world * 12 + i] & 0x80) && (f->score[world * 12 + i] & 0x7F) >= 100;
	int cy = two ? by + (CARD_H - colH) / 2 * k : by + (blockH - CARD_H) / 2 * k + (CARD_H - colH) / 2 * k;
	Pic prog = pic_new(54, 24);
	if (prog.px) {
		Pic board = crop(plate(y, PL_SCORE), YI_FW, 32, 31, 24, 24);
		blit(&prog, &board, 0, 0);
		pic_free(&board);
		Pic num = pic_new(26, ROW_H);
		if (num.px) {
			paste_px(&num, plate(y, DIGIT[n100][0]), YI_FW, DIGIT[n100][2], ROW_TOP[DIGIT[n100][1]], 8, ROW_H, 0, 0);
			paste_px(&num, plate(y, PL_P1), YI_FW, 152, ROW_TOP[ROW_STARS], 8, ROW_H, 9, 0); /* (the slash) */
			paste_px(&num, plate(y, DIGIT[8][0]), YI_FW, DIGIT[8][2], ROW_TOP[DIGIT[8][1]], 8, ROW_H, 18, 0);
			if (v->chalk) cut_black(&num);
			blit(&prog, &num, 28, 4);
		}
		pic_free(&num);
		put(&c, &prog, ax + (colW - 54) / 2 * k, cy, k);
	}
	pic_free(&prog);
	/* the lives, as the level page's strip has them (YI-6) */
	Pic g[5];
	int ng = strip_groups(y, st, g);
	put(&c, &g[0], ax + (colW - g[0].w) / 2 * k, cy + (24 + 6) * k, k);
	for (int i = 0; i < ng; ++i) pic_free(&g[i]);
	/* the card's rows (YI-4): its best run, HIGH SCORE */
	int rx = ax + (colW + gap) * k, yr = two ? by : by + (blockH - CARD_H) / 2 * k;
	if (s >= 0 && s < 10) {
		int stage = world * 12 + s;
		int score = f && (f->score[stage] & 0x80) ? f->score[stage] & 0x7F : -1;
		const YiRun* r = runs ? &runs[stage] : NULL;
		bool show = r && r->stars != 0xFF && score >= 0 && (r->stars > 30 ? 30 : r->stars) + r->red + r->flowers * 10 == score;
		if (show) {
			Pic rows[3] = { count_row(y, ROW_STARS, r->stars), count_row(y, ROW_COINS, r->red), count_row(y, ROW_FLOWERS, r->flowers) };
			for (int i = 0; i < 3; ++i) {
				put_cut(&c, &rows[i], rx, yr, k, v->chalk);
				yr += 24 * k;
				pic_free(&rows[i]);
			}
			Pic d = divider(y);
			put_cut(&c, &d, rx, yr, k, v->chalk);
			pic_free(&d);
			yr += 10 * k;
		}
		if (score >= 0) {
			Pic hs = total_row(y, ROW_HIGH, score);
			put_cut(&c, &hs, rx, yr, k, v->chalk);
			pic_free(&hs);
		}
	}
	/* the items: the game's 27, cols across */
	int ix = two ? zx + (zw - itemsW * k) / 2 : rx + (rowsW + 2 * gap) * k;
	int iy = two ? by + (CARD_H + gapB) * k : by + (blockH - itemsH) / 2 * k;
	for (int i = 0; i < YI_ITEMS; ++i) {
		Pic ib = item_box(y, st->items[i], false);
		put(&c, &ib, ix + (i % cols) * 24 * k, iy + (i / cols) * 24 * k, k);
		pic_free(&ib);
	}
}

/* white reached from the edge made see-through (the pause bar's own
 * strip round its icons) */
static void cut_white(Pic* p) {
	int n = p->w * p->h;
	uint8_t* bg = calloc((size_t) n, 1);
	int* todo = malloc(sizeof(int) * (size_t) n);
	if (!bg || !todo) {
		free(bg), free(todo);
		return;
	}
	int k = 0;
#define WH(i) ((p->px[i] & 0xFFFFFF) == 0xFFFFFF)
#define SEED(i) do { int i_ = (i); if (!bg[i_] && WH(i_)) bg[i_] = 1, todo[k++] = i_; } while (0)
	for (int x = 0; x < p->w; ++x) {
		SEED(x);
		SEED((p->h - 1) * p->w + x);
	}
	for (int yy = 0; yy < p->h; ++yy) {
		SEED(yy * p->w);
		SEED(yy * p->w + p->w - 1);
	}
	while (k) {
		int i = todo[--k], x = i % p->w, yy = i / p->w;
		if (x > 0) SEED(i - 1);
		if (x < p->w - 1) SEED(i + 1);
		if (yy > 0) SEED(i - p->w);
		if (yy < p->h - 1) SEED(i + p->w);
	}
	for (int i = 0; i < n; ++i)
		if (bg[i]) p->px[i] = 0;
#undef SEED
#undef WH
	free(bg), free(todo);
}
/* a piece onto another, its see-through pixels left out */
static void blit(Pic* dst, const Pic* src, int dx, int dy) {
	for (int j = 0; src->px && j < src->h; ++j) {
		for (int i = 0; i < src->w; ++i) {
			uint32_t v = src->px[j * src->w + i];
			int x = dx + i, yy = dy + j;
			if ((v >> 24) && x >= 0 && yy >= 0 && x < dst->w && yy < dst->h) dst->px[yy * dst->w + x] = v;
		}
	}
}
/* a count in the pause screen's white digits, on see-through */
static Pic count_pic(const Yi* y, int v) {
	char s[16];
	snprintf(s, sizeof s, "%d", v < 0 ? 0 : v > 999 ? 999 : v);
	int n = (int) strlen(s);
	Pic p = pic_new(8 * n, ROW_H);
	for (int i = 0; p.px && i < n; ++i) {
		int d = s[i] - '0';
		paste_px(&p, plate(y, DIGIT[d][0]), YI_FW, DIGIT[d][2], ROW_TOP[DIGIT[d][1]], 8, ROW_H, 8 * i, 0);
	}
	if (p.px) cut_black(&p);
	return p;
}
/* the pause bar's pieces without its strip (YI-6): the icon cut out of the strip's white */
static Pic bar_icon(const Yi* y, int pl, int x, int yy, int w, int h) {
	Pic p = crop(plate(y, pl), YI_FW, x, yy, w, h);
	if (p.px) cut_white(&p);
	return p;
}
/* an item box, chosen (the game's ring round it) or not */
static Pic box_pic(const Yi* y, int item, bool chosen, bool off) {
	if (!chosen) return item_box(y, item, off);
	Pic b = crop(plate(y, PL_P1), YI_FW, BOX_X[0] - 1, BOX_Y - 1, 24, 24);
	if (!b.px) return b;
	if (item >= 1 && item <= 9) {
		int k = (item - 1) / 3, i = (item - 1) % 3;
		paste_px(&b, plate(y, (off ? PL_X1 : PL_P1) + k), YI_FW, BOX_X[i] + 3, BOX_Y + 3, 16, 16, 4, 4);
	} else {
		paste_px(&b, plate(y, PL_P6), YI_FW, BOX_X[0] + 3, BOX_Y + 3, 16, 16, 4, 4);
	}
	return b;
}
#define STRIP_H 24
/* the strip's four groups (lives, coins, stars, items), each on see-through */
static int strip_groups(const Yi* y, const YiState* st, Pic g[5]) {
	/* Yoshi and his lives */
	Pic ico = bar_icon(y, PL_P1, 8, 189, 16, 19), num = count_pic(y, st->lives);
	g[0] = pic_new(16 + 4 + num.w, STRIP_H);
	blit(&g[0], &ico, 0, 2), blit(&g[0], &num, 20, 5);
	pic_free(&ico), pic_free(&num);
	/* the eggs Yoshi has, of the 6 he can (the owner, Dec 6, 2026): the
	 * game's egg (the Full Eggs item's) and n/6 in the pause screen's digits */
	ico = crop(plate(y, PL_P2), YI_FW, BOX_X[0] + 3, BOX_Y + 3, 16, 16);
	if (ico.px) cut_black(&ico);
	num = pic_new(26, ROW_H);
	if (num.px) {
		int e = st->eggs < 0 ? 0 : st->eggs > 6 ? 6 : st->eggs;
		paste_px(&num, plate(y, DIGIT[e][0]), YI_FW, DIGIT[e][2], ROW_TOP[DIGIT[e][1]], 8, ROW_H, 0, 0);
		paste_px(&num, plate(y, PL_P1), YI_FW, 152, ROW_TOP[ROW_STARS], 8, ROW_H, 9, 0); /* (the slash) */
		paste_px(&num, plate(y, DIGIT[6][0]), YI_FW, DIGIT[6][2], ROW_TOP[DIGIT[6][1]], 8, ROW_H, 18, 0);
		cut_black(&num);
	}
	g[1] = pic_new(16 + 4 + 26, STRIP_H);
	blit(&g[1], &ico, 0, 4), blit(&g[1], &num, 20, 5);
	pic_free(&ico), pic_free(&num);
	/* the coin and the coins */
	ico = bar_icon(y, PL_P1, 49, 192, 14, 15), num = count_pic(y, st->coins);
	g[2] = pic_new(14 + 4 + num.w, STRIP_H);
	blit(&g[2], &ico, 0, 4), blit(&g[2], &num, 18, 5);
	pic_free(&ico), pic_free(&num);
	/* the star and the countdown, in the bar's own big digits */
	int s = st->stars > 99 ? 99 : st->stars < 0 ? 0 : st->stars;
	ico = bar_icon(y, PL_P1, 87, 189, 17, 19);
	g[3] = pic_new(17 + 3 + 32, STRIP_H);
	blit(&g[3], &ico, 0, 2);
	pic_free(&ico);
	for (int i = 0; i < 2; ++i) {
		int d = i ? s % 10 : s / 10;
		Pic dg = bar_icon(y, BIG[d][0], BIG[d][1], 188, 16, 22);
		/* (the strip's white in the 0's and 8's holes too: these digits have no white of their own) */
		for (int k = 0; dg.px && k < dg.w * dg.h; ++k)
			if ((dg.px[k] & 0xFFFFFF) == 0xFFFFFF) dg.px[k] = 0;
		blit(&g[3], &dg, 20 + 16 * i, 1);
		pic_free(&dg);
	}
	/* the items as the game's bar shows them: while paused its page and
	 * the box chosen, else the first three; its arrows where there's more */
	bool paused = st->pause == 0x13 || st->pause == 0x14;
	int first = paused ? st->page : 0;
	g[4] = pic_new(10 + 3 * 24 + 10, STRIP_H);
	for (int i = 0; i < 3; ++i) {
		int it = paused ? st->pageItems[i] : st->items[i];
		bool chosen = paused && st->selBox == i + 1;
		Pic b = box_pic(y, it, chosen, st->itemsOff);
		blit(&g[4], &b, 10 + 24 * i + (chosen ? 0 : 1), chosen ? 0 : 1);
		pic_free(&b);
	}
	Pic ar = bar_icon(y, PL_P1, 240, 194, 8, 13);
	if (first + 3 < YI_ITEMS && st->items[first + 3]) blit(&g[4], &ar, 10 + 72 + 1, 6);
	if (first > 0 && ar.px) {
		Pic l = pic_new(ar.w, ar.h);
		for (int j = 0; l.px && j < ar.h; ++j)
			for (int i = 0; i < ar.w; ++i) l.px[j * ar.w + i] = ar.px[j * ar.w + ar.w - 1 - i];
		blit(&g[4], &l, 1, 6);
		pic_free(&l);
	}
	pic_free(&ar);
	return 5;
}

void yi_draw_level_page(const Yi* y, const YiState* st, const YiFile* f, const YiView* v, int w, int h, uint32_t* px, YiHits* hits) {
	Canvas c = { px, w, h };
	memset(hits, 0, sizeof *hits);
	background(y, &c, v->chalk);
	int frame = v->chalk && h >= 720 ? 8 * (h / 360) : 0;
	/* (paused: the items over the rows, in a space the size the world's
	 * scores had (they're not shown in a level: the owner, Dec 7, 2026);
	 * playing: the rows as big as fit without it) */
	bool paused = v->items;
	/* the rows (the pause screen's, 122 lines) as big as fit, with the
	 * strip under them (YI-6) */
	const int rowsH = ROW_TOP[ROW_HIGH] + ROW_H - ROW_TOP[0];
	int k = 1, kp = 1;
	for (int t = 12; t >= 1; --t) {
		int tp = t / 2 > 0 ? t / 2 : 1;
		int need = (paused ? PAN_H * tp + 6 * t : 0) + rowsH * t + STRIP_H * t + 12 * t;
		if (need <= h - 2 * frame && t * YI_FW <= w - 2 * frame) {
			k = t, kp = tp;
			break;
		}
	}
	int stripY = h - frame - (STRIP_H + 4) * k;
	int yy = paused ? frame + 4 * k + PAN_H * kp + 6 * k : frame;
	/* the rows in the middle of what's left above the strip */
	yy += (stripY - yy - rowsH * k) / 2;
	if (paused) {
		/* YI-6: all the game's item boxes, above the rows, the chosen one in
		 * its ring: 9, 14 or 27 across, whichever leaves them biggest (no
		 * bigger than the rows) */
		int ax = frame + 8 * k, aw = w - 2 * ax, ay = frame + 4 * k, ah = yy - 4 * k - ay;
		static const int COLS[3] = { 14, 9, 27 };
		int cols = 0, s = 0;
		for (int i = 0; i < 3; ++i) {
			int rn = (YI_ITEMS + COLS[i] - 1) / COLS[i], gw = COLS[i] * 24 - 2, gh = rn * 24 - 2;
			int t = aw / gw < ah / gh ? aw / gw : ah / gh;
			if (t > k) t = k;
			if (t > s) s = t, cols = COLS[i];
		}
		if (s > 0) {
			int rn = (YI_ITEMS + cols - 1) / cols, gw = cols * 24 - 2, gh = rn * 24 - 2;
			int gx = (w - gw * s) / 2, gy = ay + (ah - gh * s) / 2;
			int chosen = st->selBox ? st->page + st->selBox - 1 : -1;
			for (int i = 0; i < YI_ITEMS; ++i) {
				int bx = gx + (i % cols) * 24 * s, by = gy + (i / cols) * 24 * s;
				Pic b = box_pic(y, st->items[i], i == chosen, st->itemsOff);
				put(&c, &b, i == chosen ? bx - s : bx, i == chosen ? by - s : by, s);
				pic_free(&b);
				if (st->items[i]) hits->item[i][0] = bx, hits->item[i][1] = by, hits->item[i][2] = 22 * s, hits->item[i][3] = 22 * s;
			}
		}
	}
	int x0 = (w - ROW_W * k) / 2;
	Pic rows[3] = { count_row(y, ROW_STARS, st->stars), count_row(y, ROW_COINS, st->red), count_row(y, ROW_FLOWERS, st->flowers) };
	for (int i = 0; i < 3; ++i) {
		put_cut(&c, &rows[i], x0, yy + (ROW_TOP[i] - ROW_TOP[0]) * k, k, v->chalk);
		pic_free(&rows[i]);
	}
	Pic d = divider(y);
	put_cut(&c, &d, x0, yy + (128 - ROW_TOP[0]) * k, k, v->chalk);
	pic_free(&d);
	int stars = st->stars > 30 ? 30 : st->stars, now = stars + st->red + st->flowers * 10;
	Pic t = total_row(y, ROW_TOTAL, now);
	put_cut(&c, &t, x0, yy + (ROW_TOP[ROW_TOTAL] - ROW_TOP[0]) * k, k, v->chalk);
	pic_free(&t);
	/* (as the game's pause screen: the saved best, or this run once it's more) */
	int score = f && (f->score[st->stage] & 0x80) ? f->score[st->stage] & 0x7F : 0;
	Pic hs = total_row(y, ROW_HIGH, score > now ? score : now);
	put_cut(&c, &hs, x0, yy + (ROW_TOP[ROW_HIGH] - ROW_TOP[0]) * k, k, v->chalk);
	pic_free(&hs);
	/* the strip: lives, coins, stars, items, across the screen, no bar */
	Pic g[5];
	int n = strip_groups(y, st, g), used = 0;
	for (int i = 0; i < n; ++i) used += g[i].w * k;
	int x = frame + 16 * k, room = w - 2 * x - used, gap = n > 1 ? room / (n - 1) : 0;
	for (int i = 0; i < n; ++i) {
		put(&c, &g[i], x, stripY, k);
		if (i == 4) {
			/* YI-23: the bar's three boxes (the game's window while paused, else the first three) */
			int first = paused ? st->page : 0;
			for (int b = 0; b < 3 && first + b < YI_ITEMS; ++b) {
				if (!st->items[first + b]) continue;
				hits->bar[b][0] = x + (10 + 24 * b) * k, hits->bar[b][1] = stripY, hits->bar[b][2] = 24 * k, hits->bar[b][3] = STRIP_H * k;
				hits->barAt[b] = first + b;
			}
		}
		x += g[i].w * k + gap;
		pic_free(&g[i]);
	}
}

/* ---- YI-14: the game screen's map without the panel */
void yi_map_cover(const uint32_t* fb, int fbW, const uint8_t* logo, int lw, int lh, int* top, uint32_t* out) {
	/* (the panel's bottom edge is row 105: the cover takes it too, the map
	 * from 106 is the game's) */
	const int PB = YI_COVER_H - 1;
	for (int i = 0; i < YI_FW * YI_COVER_H; ++i) out[i] = BLACK;
	/* the paper: the rolls' lightest colour, as the map's own paper (white
	 * left out: the game's L arrow is drawn over the left roll) */
	uint32_t paper = fb[150 * fbW + 8];
	int best = 0;
	for (int yy = 120; yy < 190; ++yy) {
		for (int x = 2; x < 16; ++x) {
			uint32_t c = fb[yy * fbW + x];
			int lum = (int) (c & 0xFF) + (int) ((c >> 8) & 0xFF) + (int) ((c >> 16) & 0xFF);
			if (lum > best && lum < 3 * 240) best = lum, paper = c;
		}
	}
	/* the rolls the game shows beside the panel (to x 15 and from 241: the
	 * panel's own edges are 16 and 240); under the panel (16 to 24, 232 to
	 * 240) their own rows from below, from where the roll beside has begun */
	int start[2] = { 0, 0 };
	for (int side = 0; side < 2; ++side) {
		int col = side ? 241 : 15;
		for (int yy = 30; yy < PB && !start[side]; ++yy)
			if (fb[yy * fbW + col] != BLACK) start[side] = yy;
		if (!start[side]) start[side] = 57;
	}
	/* (the paper's top kept as first found: the rolls' tops move a few
	 * lines as they turn while the map scrolls, the logo mustn't) */
	int paperTop = top && *top > 0 ? *top : start[0] > start[1] ? start[0] : start[1];
	if (top) *top = paperTop;
	for (int yy = 30; yy <= PB; ++yy) {
		for (int x = 0; x < YI_FW; ++x) {
			uint32_t c;
			if (x < 16 || x >= 241) c = fb[yy * fbW + x];
			else if (x < 25) c = yy >= start[0] ? fb[(yy + 64) * fbW + x] : BLACK;
			else if (x >= 232) c = yy >= start[1] ? fb[(yy + 64) * fbW + x] : BLACK; /* (the right roll's outline starts at 232) */
			else c = yy >= paperTop ? paper : BLACK; /* (the paper from where both rolls have begun) */
			out[yy * YI_FW + x] = c;
		}
	}
	/* the paper's top torn as its bottom is: the scroll's bottom edge (its
	 * last 17 rows down to the black under it) turned over onto the
	 * paper's top, its black and its shading only (what else is in those
	 * rows, the map's, is paper) */
	int b = YI_FH - 1;
	for (; b > 150; --b) {
		bool any = false;
		for (int x = 25; x < 232 && !any; ++x) any = fb[b * fbW + x] != BLACK;
		if (any) break;
	}
	uint32_t shade[8];
	int ns = 0;
	for (int yy = b - 3; yy <= b && b > 150; ++yy)
		for (int x = 25; x < 232; ++x) {
			uint32_t c = fb[yy * fbW + x];
			int k = 0;
			while (k < ns && shade[k] != c) ++k;
			if (k == ns && ns < 8) shade[ns++] = c;
		}
	for (int k = 0; k < 17 && b > 150 && paperTop + k <= PB; ++k) {
		for (int x = 25; x < 232; ++x) {
			uint32_t c = fb[(b - k) * fbW + x];
			bool edge = c == BLACK;
			for (int j = 0; j < ns && !edge; ++j) edge = shade[j] == c;
			if (edge) out[(paperTop + k) * YI_FW + x] = c;
		}
	}
	if (!logo) return;
	/* the logo without its top line (SUPER MARIO WORLD 2 and the R): cut
	 * at the narrowest row between the lines (YOSHI'S ISLAND's Y and S reach
	 * up beside its bottom), then the bits under 30 pixels left on their
	 * own below the cut (the line's feet, the R's) */
	int n = lw * lh, cut = 0, fewest = lw + 1;
	for (int yy = 8; yy < 26 && yy < lh; ++yy) {
		int c = 0;
		for (int x = 0; x < lw; ++x) c += logo[(yy * lw + x) * 4 + 3] != 0;
		if (c < fewest) fewest = c, cut = yy;
	}
	uint8_t* keep = calloc((size_t) n, 1);
	int* todo = malloc(sizeof(int) * (size_t) n);
	int y0 = lh, y1 = 0;
	for (int i0 = cut * lw; keep && todo && i0 < n; ++i0) {
		if (!logo[i0 * 4 + 3] || keep[i0]) continue;
		int k = 0, head = 0, minY = lh, maxY = 0;
		todo[k++] = i0, keep[i0] = 1;
		while (head < k) {
			int i = todo[head++], x = i % lw, yy = i / lw;
			minY = yy < minY ? yy : minY, maxY = yy > maxY ? yy : maxY;
			for (int dy = -1; dy <= 1; ++dy)
				for (int ddx = -1; ddx <= 1; ++ddx) {
					int nx = x + ddx, ny = yy + dy, j = ny * lw + nx;
					if (nx < 0 || ny < cut || nx >= lw || ny >= lh || keep[j] || !logo[j * 4 + 3]) continue;
					keep[j] = 1, todo[k++] = j;
				}
		}
		if (k < 30)
			for (int t = 0; t < k; ++t) keep[todo[t]] = 2;
		else
			y0 = minY < y0 ? minY : y0, y1 = maxY + 1 > y1 ? maxY + 1 : y1;
	}
	free(todo);
	if (!keep || y1 <= y0) {
		free(keep);
		return;
	}
	/* (in the middle of the paper below the torn top's teeth) */
	const int TEAR = 6;
	int ph = PB - paperTop - TEAR, dx = (YI_FW - lw) / 2, dy = paperTop + TEAR + (ph - (y1 - y0)) / 2;
	for (int yy = y0; yy < y1; ++yy) {
		for (int x = 0; x < lw; ++x) {
			const uint8_t* q = logo + (yy * lw + x) * 4;
			int oy = dy + yy - y0, ox = dx + x;
			if (q[3] && keep[yy * lw + x] == 1 && oy >= 0 && oy < YI_COVER_H && ox >= 0 && ox < YI_FW) out[oy * YI_FW + ox] = 0xFF000000u | (uint32_t) q[2] << 16 | (uint32_t) q[1] << 8 | q[0];
		}
	}
	free(keep);
}

void yi_live_panel(const uint32_t* fb, int fbW, bool chalk, uint32_t* out) {
	Pic p = crop(fb, fbW, 0, 0, YI_FW, YI_PANEL_H);
	if (!p.px) return;
	Pic q = panel_alone(&p);
	pic_free(&p);
	if (q.px && chalk) cut_black(&q);
	if (q.px) memcpy(out, q.px, (size_t) YI_PAN_W * YI_PAN_H * 4);
	pic_free(&q);
}

/* YI-17: the game's wipes: for each of the picture's rows, how far the
 * black reaches in from the left (and, with both, from the right). At a
 * level's start (stepOver) things standing in the black (the level's
 * name, its letters a pixel or two apart; Yoshi) are stepped over: colour
 * with a stretch of 8 black pixels again within 64 is still the black's */
static void median5(uint8_t* raw, int h, uint8_t* out) {
	for (int y = 0; y < h; ++y) {
		uint8_t v[5];
		int n = 0;
		for (int d = -2; d <= 2; ++d)
			if (y + d >= 0 && y + d < h) v[n++] = raw[y + d];
		for (int i = 1; i < n; ++i)
			for (int j = i; j > 0 && v[j] < v[j - 1]; --j) {
				uint8_t t = v[j];
				v[j] = v[j - 1], v[j - 1] = t;
			}
		out[y] = v[n / 2];
	}
}

void yi_wipe_profile(const uint32_t* fb, int fbW, int h, int flags, uint8_t* left, uint8_t* right) {
	uint8_t rawL[YI_FH] = { 0 }, rawR[YI_FH] = { 0 };
	if (h > YI_FH) h = YI_FH;
	for (int y = 0; y < h; ++y) {
		const uint32_t* row = fb + y * fbW;
		int x = 0;
		for (;;) {
			while (x < YI_FW && !(row[x] & 0xFFFFFF)) ++x; /* (black) */
			if (x >= YI_FW || !(flags & YI_WIPE_STEP)) break;
			/* (colour at x: is there 8 black in a row again within 64?) */
			int next = -1;
			for (int j = x, run = 0; j < YI_FW && j < x + 64; ++j) {
				run = (row[j] & 0xFFFFFF) ? 0 : run + 1;
				if (run >= 8) {
					next = j - 7;
					break;
				}
			}
			if (next < 0) break; /* (the level from x) */
			x = next;
		}
		rawL[y] = (uint8_t) (x > 255 ? 255 : x);
		int r = 0;
		if ((flags & YI_WIPE_BOTH) && x < YI_FW)
			while (r < YI_FW - x && !(row[YI_FW - 1 - r] & 0xFFFFFF)) ++r;
		rawR[y] = (uint8_t) (r > 255 ? 255 : r);
	}
	if (flags & YI_WIPE_SMOOTH) {
		/* (each row the middle of itself and two either side: a row the
		 * level's own black lengthens, or a thing in the black shortens,
		 * doesn't streak) */
		median5(rawL, h, left);
		median5(rawR, h, right);
	} else {
		memcpy(left, rawL, (size_t) h);
		memcpy(right, rawR, (size_t) h);
	}
}
