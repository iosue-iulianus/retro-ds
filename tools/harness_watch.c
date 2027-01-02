/* The harness's part for the mapping kit (tools/ramkit.py, docs/MAPPING.md,
 * issue #213): which code reads and writes what, from a bsnes that says so
 * (scripts/cores/bsnes-watch.patch, built by `scripts/build-cores.sh watch`
 * for the harness only). It listens to instance A and changes nothing.
 *
 *   watch WHERE[,LEN][=rwx] ...  from here on every write (w, the default),
 *                          read (r) or run (x) of these bytes is a line of
 *                          OUTDIR/watch.txt. WHERE: an address as the
 *                          processor sees it (7E0575, or 0575), or
 *                          sram+0016, rom+0123, vram+0500, cgram+0100.
 *                          Again adds to them; `watch off` ends it. After
 *                          1,000,000 lines the rest are only counted
 *   trace on               from here on, every piece of code run, every
 *                          byte it reads and writes, every jump and every
 *                          DMA are kept, once each with how often
 *   trace NAME             OUTDIR/NAME.trace: what's been kept so far
 *   trace off              no more is kept
 *
 * On a disc's console `watch` is tools/harness_watch_disc.c's (#226): the
 * same question, asked of another core.
 */
#include "harness.h"

#include <dlfcn.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* as in the core (the end of bsnes/sfc/cpu/cpu.hpp) */
enum { READ, WRITE, RUN };
enum { OTHER, ROM, SRAM, WRAM, VRAM, CGRAM };
enum { BY_CPU, BY_DMA, BY_HDMA };
typedef struct {
	uint32_t pc, address, offset, source;
	uint16_t a, x, y, s, d, line;
	uint8_t b, p, e, what, space, who, data, old;
} Access;

static const char* const spaceName[] = { "bus", "rom", "sram", "wram", "vram", "cgram" };
static void (*setWatch)(void (*)(const Access*));
static uint8_t* wram;
static unsigned long now; /* frames run since the first `watch` or `trace on` */

/* ---- the bytes watched */

typedef struct {
	int space; /* OTHER: address is the processor's */
	uint32_t from, len;
	bool on[3];
} Range;
static Range ranges[64];
static int nRanges;
static FILE* out;
static unsigned long lines;
enum { MOST_LINES = 1000000, STACK = 32 };

/* an address in work RAM's first 8 KB seen in a bank, as its own in 7E */
static uint32_t home(uint32_t a) {
	return (a & 0x40E000) == 0 && (a & 0xFE0000) != 0x7E0000 ? 0x7E0000 | (a & 0x1FFF) : a;
}

/* the instruction being fetched, not something it reads */
static bool own_byte(const Access* n) {
	return n->what == READ && n->who == BY_CPU && home(n->address) - home(n->pc) < 4;
}

static void watched(const Access* n) {
	for (int i = 0; i < nRanges; ++i) {
		const Range* r = &ranges[i];
		uint32_t at = r->space ? n->offset : n->address;
		if (!r->on[n->what] || (r->space && r->space != n->space) || (!r->space && n->space >= VRAM) || at - r->from >= r->len) continue;
		if (own_byte(n)) continue;
		if (++lines > MOST_LINES) return;
		fprintf(out, "%lu %u %c %c %06X %s %06X %06X %02X %02X %04X %04X %04X %04X %04X %02X %02X %u %06X ", now, n->line, "rwx"[n->what], "cdh"[n->who], n->pc,
		        spaceName[n->space], n->address, n->offset, n->old, n->data, n->a, n->x, n->y, n->s, n->d, n->b, n->p, n->e, n->source);
		for (int k = 1; k <= STACK; ++k) fprintf(out, "%02X", n->s + k < 0x2000 ? wram[n->s + k] : 0);
		fputc('\n', out);
		return;
	}
}

/* ---- everything, once each */

typedef struct {
	uint32_t pc, at, count, first, last; /* at: the byte in its space, or a jump's target; first, last: frames */
	uint8_t what, space, data, lastData; /* a jump: what is RUN and data its opcode */
} Use;
typedef struct {
	uint32_t pc, runs, first, offset;
	uint16_t d;
	uint8_t b, seen; /* seen: 1 A 8 bits, 2 A 16, 4 X 8, 8 X 16, 16 emulation, 32 more than one d, 64 more than one b */
	uint8_t space, op, pad[2];
} Code;
typedef struct {
	uint32_t pc, to, from, len, frame;
	uint8_t space, who, fixed, pad;
} Dma;

static bool tracing;
static Use* uses;
static size_t usesCap, nUses;
static uint32_t* codeAt; /* an address's place in codes, and one */
static Code* codes;
static size_t codesCap, nCodes;
static Dma* dmas;
static size_t dmasCap, nDmas;
static uint32_t lastPc = ~0u;

static bool same_use(const Use* u, uint32_t pc, uint32_t at, uint8_t what, uint8_t space) {
	return u->pc == pc && u->at == at && u->what == what && u->space == space;
}

static size_t use_slot(const Use* table, size_t cap, uint32_t pc, uint32_t at, uint8_t what, uint8_t space) {
	uint64_t h = ((uint64_t) pc << 32 | at << 5 | (uint32_t) space << 2 | what) * 0x9E3779B97F4A7C15ull;
	size_t i = (h ^ h >> 29) & (cap - 1);
	while (table[i].count && !same_use(&table[i], pc, at, what, space)) i = (i + 1) & (cap - 1);
	return i;
}

static void* need(void* p) {
	if (!p) fprintf(stderr, "trace: out of memory\n"), exit(1);
	return p;
}

static void use(uint32_t pc, uint32_t at, uint8_t what, uint8_t space, uint8_t data) {
	if (nUses * 2 >= usesCap) {
		size_t cap = usesCap ? usesCap * 2 : 1 << 18;
		Use* more = need(calloc(cap, sizeof *more));
		for (size_t i = 0; i < usesCap; ++i) {
			if (uses[i].count) more[use_slot(more, cap, uses[i].pc, uses[i].at, uses[i].what, uses[i].space)] = uses[i];
		}
		free(uses);
		uses = more, usesCap = cap;
	}
	Use* u = &uses[use_slot(uses, usesCap, pc, at, what, space)];
	if (!u->count) *u = (Use) { .pc = pc, .at = at, .first = (uint32_t) now, .what = what, .space = space, .data = data }, ++nUses;
	if (u->count < UINT32_MAX) ++u->count;
	u->last = (uint32_t) now;
	u->lastData = data;
}

/* an instruction that goes on somewhere else than after itself, but for the
 * branches (their target is written in them): JSR, JSL, JMP, JML, RTS, RTL, RTI, BRK, COP */
static bool jumps(uint8_t op) {
	return op == 0x20 || op == 0x22 || op == 0xFC || op == 0x4C || op == 0x5C || op == 0x6C || op == 0x7C || op == 0xDC ||
	       op == 0x60 || op == 0x6B || op == 0x40 || op == 0x00 || op == 0x02;
}

static void traced(const Access* n) {
	if (n->what == RUN) {
		if (lastPc != ~0u) {
			uint8_t op = codes[codeAt[lastPc] - 1].op;
			uint32_t past = n->pc - lastPc;
			if (jumps(op)) use(lastPc, n->pc, RUN, 0, op);
			else if (past > 4 && (op & 0x1F) != 0x10 && op != 0x80 && op != 0x82 && op != 0x44 && op != 0x54) use(lastPc, n->pc, RUN, 1, op); /* (an interrupt) */
		}
		lastPc = n->pc & 0xFFFFFF;
		if (!codeAt[lastPc]) {
			if (nCodes == codesCap) codesCap = codesCap ? codesCap * 2 : 1 << 14, codes = need(realloc(codes, codesCap * sizeof *codes));
			codes[nCodes++] = (Code) { .pc = lastPc, .first = (uint32_t) now, .offset = n->offset, .d = n->d, .b = n->b, .space = n->space };
			codeAt[lastPc] = (uint32_t) nCodes;
		}
		Code* c = &codes[codeAt[lastPc] - 1];
		if (c->runs < UINT32_MAX) ++c->runs;
		c->seen |= (n->p & 0x20 ? 1 : 2) | (n->p & 0x10 ? 4 : 8) | (n->e ? 16 : 0) | (c->d != n->d ? 32 : 0) | (c->b != n->b ? 64 : 0);
	} else if (n->who == BY_CPU) {
		if (own_byte(n)) {
			if (home(n->address) == home(n->pc) && n->pc == lastPc) codes[codeAt[lastPc] - 1].op = n->data;
			return;
		}
		use(n->pc, n->space ? n->offset : n->address, n->what, n->space, n->data);
	} else if (n->what == WRITE) {
		uint32_t to = n->space ? n->offset : n->address;
		Dma* last = nDmas ? &dmas[nDmas - 1] : NULL;
		if (last && last->space == n->space && last->who == n->who && last->frame == now && last->to + last->len == to) {
			bool fixed = n->source == last->from, next = n->source == last->from + last->len;
			if ((next && !last->fixed) || (fixed && (last->len == 1 || last->fixed))) {
				last->fixed = fixed;
				++last->len;
				return;
			}
		}
		if (nDmas == dmasCap) dmasCap = dmasCap ? dmasCap * 2 : 1 << 12, dmas = need(realloc(dmas, dmasCap * sizeof *dmas));
		dmas[nDmas++] = (Dma) { .pc = n->pc, .to = to, .from = n->source, .len = 1, .frame = (uint32_t) now, .space = n->space, .who = n->who };
	}
}

static void write_trace(const char* name) {
	char path[1200];
	out_path(path, sizeof path, name, ".trace");
	FILE* f = fopen(path, "wb");
	if (!f) {
		printf("trace %s: FAILED\n", path);
		return;
	}
	uint32_t head[4] = { 0x31525452 /* "RTR1" */, (uint32_t) nCodes, (uint32_t) nUses, (uint32_t) nDmas };
	fwrite(head, sizeof head, 1, f);
	fwrite(codes, sizeof *codes, nCodes, f);
	for (size_t i = 0; i < usesCap; ++i) {
		if (uses[i].count) fwrite(&uses[i], sizeof *uses, 1, f);
	}
	fwrite(dmas, sizeof *dmas, nDmas, f);
	fclose(f);
	printf("trace %s: %zu instructions, %zu reads, writes and jumps, %zu DMA\n", path, nCodes, nUses, nDmas);
}

/* ---- the script's commands */

static void seen(const Access* n) {
	if (nRanges) watched(n);
	if (tracing) traced(n);
}

static bool begin(Emu* e) {
	char path[1200];
	out_path(path, sizeof path, "core-a", ".so");
	void* core = dlopen(path, RTLD_NOW | RTLD_NOLOAD);
	if (core) {
		*(void**) &setWatch = dlsym(core, "retrods_watch");
		dlclose(core); /* (emu.c still has it open) */
	}
	size_t n = 0;
	wram = emu_memory(e, EMU_MEM_WRAM, &n);
	if (setWatch && wram && e == &inst[0]) return true;
	printf("watch: this core doesn't say who writes: FAILED (scripts/build-cores.sh watch)\n");
	return false;
}

static bool read_range(char* s, Range* r) {
	*r = (Range) { .len = 1 };
	char* how = strchr(s, '=');
	if (how) *how++ = 0;
	for (const char* c = how ? how : "w"; *c; ++c) {
		const char* k = strchr("rwx", *c);
		if (!k) return false;
		r->on[k - "rwx"] = true;
	}
	char* len = strchr(s, ',');
	if (len) *len++ = 0, r->len = (uint32_t) strtoul(len, NULL, 0);
	char* plus = strchr(s, '+');
	if (plus) {
		*plus++ = 0;
		for (int k = ROM; k <= CGRAM; ++k) {
			if (!strcmp(s, spaceName[k])) r->space = k;
		}
		if (!r->space) return false;
		s = plus;
	}
	char* end;
	r->from = (uint32_t) strtoul(s, &end, 16);
	if (!r->space && r->from < 0x2000) r->from += 0x7E0000;
	return end != s && !*end && r->len;
}

extern const HarnessGame harnessWatchDisc;

static int script(Emu* e, const char* rom, const HarnessLine* l) {
	if (e->sys->id != SYS_SNES) return harnessWatchDisc.script(e, rom, l);
	bool isWatch = !strcmp(l->cmd, "watch");
	if (!isWatch && strcmp(l->cmd, "trace")) return HARNESS_NOT_MINE;
	if (!setWatch && !begin(e)) return 1;
	if (isWatch && !strcmp(l->s1, "off")) {
		nRanges = 0;
	} else if (isWatch) {
		char words[1024];
		snprintf(words, sizeof words, "%s", l->p + strlen("watch"));
		char* save = NULL;
		for (char* w = strtok_r(words, " \t", &save); w; w = strtok_r(NULL, " \t", &save)) {
			if (nRanges == (int) (sizeof ranges / sizeof *ranges) || !read_range(w, &ranges[nRanges])) {
				printf("watch: can't take %s: FAILED\n", w);
				return 1;
			}
			++nRanges;
		}
		if (!out) {
			char path[1200];
			out_path(path, sizeof path, "watch", ".txt");
			out = fopen(path, "w");
			if (!out) {
				printf("watch: can't write %s: FAILED\n", path);
				return 1;
			}
			fprintf(out, "# frame line what who pc space address offset old data a x y s d b p e source stack\n");
		}
	} else if (!strcmp(l->s1, "on")) {
		if (!codeAt) codeAt = need(calloc(1 << 24, sizeof *codeAt));
		tracing = true, lastPc = ~0u;
	} else if (!strcmp(l->s1, "off")) {
		tracing = false;
	} else {
		write_trace(l->s1);
	}
	setWatch(nRanges || tracing ? seen : NULL);
	return 0;
}

static uint32_t before_frame(Emu* e, uint32_t keys) {
	return harnessWatchDisc.keys(e, keys);
}

static void after_frame(Emu* e) {
	harnessWatchDisc.frame(e);
	if (e == &inst[0] && setWatch) ++now;
}

static void after_load(Emu* e) {
	lastPc = ~0u; /* (what ran before it doesn't lead there) */
}

static int closed(void) {
	if (out) {
		printf("watch: %lu lines%s\n", lines < MOST_LINES ? lines : MOST_LINES, lines > MOST_LINES ? " (too many: the rest left out)" : "");
		fclose(out);
	}
	free(uses), free(codes), free(codeAt), free(dmas);
	return harnessWatchDisc.closed();
}

const HarnessGame harnessWatch = { .script = script, .keys = before_frame, .frame = after_frame, .loaded = after_load, .closed = closed };
