/* The harness's part for the mapping kit on a disc's console (docs/MAPPING.md,
 * issue #226): which code reads and writes an address, from a core that says
 * so (scripts/cores/swanstation-watch.patch and flycast-watch.patch, built by
 * `scripts/build-cores.sh watch swanstation` and `watch flycast` for the
 * harness only). It listens and changes nothing.
 * tools/harness_watch.c hands a disc's `watch` lines here.
 *
 *   watch ADDR[,LEN][=rw] ...  from here on every write (w, the default) and
 *                          read (r) of these bytes of work RAM is a line of
 *                          OUTDIR/watch.txt; `watch off` ends it
 *   watch quiet            the core in the mode that tells, and nobody
 *                          listening: what a watched run is compared with
 *   watch fast             a test of the check below: listening, with the
 *                          core left in its usual mode, which tells nothing
 *                          (SwanStation; the watched Flycast has no other)
 *
 * "Nobody wrote it" has to be true when it's said. So:
 * - a core in its usual, fast mode tells nothing, and doesn't say so: each
 *   frame it runs in the mode that tells is told too, and a frame without
 *   that stops the script (FAILED);
 * - what the watched bytes held is kept here, and looked at after every
 *   frame: a change no line accounts for is a line of its own (u). */
#include "harness.h"

#include <dlfcn.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* as in the cores (src/core/cpu_core.h; core/hw/sh4/retrods_watch.h) */
enum { READ, WRITE, FRAME };
enum { BY_CPU, BY_DMA, BY_STORE_QUEUE };
typedef struct {
	uint32_t pc, address, size, value, ra, sp, source;
	uint8_t what, who, channel, pad;
} Access;

static void (*setWatch)(void (*)(const Access*), bool);
static uint8_t* ram;
static uint32_t base, mask;
static bool isSh4;
static unsigned long now;            /* frames run since the first `watch` */
static bool listening, told, failed; /* told: the core said this frame was told */
static unsigned long long reads, writes;

typedef struct {
	uint32_t from, len; /* in work RAM */
	bool on[2];
	uint8_t* was; /* what it held, as far as the lines say */
} Range;
static Range ranges[64];
static int nRanges;
static FILE* out;
static unsigned long lines;
enum { MOST_LINES = 1000000, MOST_CALLERS = 8, NEAR = 64, AROUND = 1024 };

static uint32_t word(uint32_t at) {
	uint32_t v;
	memcpy(&v, ram + (at & mask & ~3u), 4);
	return v;
}

/* a place in work RAM (or seen again after itself)? */
static bool in_ram(uint32_t a) {
	return (a & 0x1FFFFFFF) - (base & 0x1FFFFFFF) < 4 * ((uint64_t) mask + 1);
}

/* (the same memory is seen at other addresses too, and code can run there: a game's start often does) */
static uint32_t usual(uint32_t a) {
	return in_ram(a) ? base + (a & mask) : a;
}

/* ---- who called, on the PlayStation: the stack read as the compiler lays
 * it. A routine that calls begins by making its frame (addiu sp,sp,-N) and
 * keeping ra in it (sw ra,M(sp)). Each step has to fit: just before the
 * place returned to there is a call, and one written out (jal) goes to the
 * start of the routine we're in. Where that fails it stops: no guesses */

static bool called_to(uint32_t ret, uint32_t start) {
	if (!in_ram(ret) || ret & 3 || (ret & mask) < 8) return false;
	uint32_t call = word(ret - 8);
	if ((call & 0xFC00003F) == 9) return true; /* jalr: through a pointer */
	return call >> 26 == 3 && (call & 0x03FFFFFF) << 2 == (start & 0x0FFFFFFC);
}

static int mips_callers(uint32_t pc, uint32_t ra, uint32_t sp, uint32_t* to) {
	int n = 0;
	while (n < MOST_CALLERS && in_ram(pc) && !(pc & 3)) {
		uint32_t ret = 0, frame = 0;
		for (uint32_t at = pc; at > pc - 0x8000 && (at & mask) > 8; at -= 4) {
			uint32_t w = word(at);
			bool makes = w >> 16 == 0x27BD && w & 0x8000 && at != pc;
			frame = makes ? 0x10000 - (w & 0xFFFF) : 0;
			/* (ra still in its register: a routine that calls nothing, called by its address, or just after another's end) */
			if (n == 0 && ((word(ra - 8) >> 26 == 3 && called_to(ra, at)) || (at < pc - 4 && w == 0x03E00008 && called_to(ra, at + 8)))) {
				ret = ra;
				break;
			}
			if (!makes) continue;
			uint32_t kept = 0;
			for (uint32_t k = at + 4; k < at + 0x80 && k < pc; k += 4) {
				if (word(k) >> 16 == 0xAFBF) {
					kept = k;
					break;
				}
			}
			uint32_t r = kept ? word(sp + (word(kept) & 0xFFFF)) : ra;
			/* (the compiler may put a few instructions before the frame) */
			for (uint32_t s = at; s > at - 0x40 && !ret; s -= 4) {
				if (called_to(r, s)) ret = r;
			}
			if (ret || n) break;
		}
		if (!ret) break;
		to[n++] = ret;
		pc = ret - 8;
		sp += frame;
	}
	return n;
}

/* ---- and on the Dreamcast: read forward instead, from where we are to the
 * routine's own end, adding up what each instruction does to the stack. Its
 * end takes pr back from there (lds.l @r15+,pr) and returns, so that says
 * where it is, whatever was put on the stack on the way. A routine that calls
 * nothing never puts pr there: it's still in its register. Where a routine
 * did put it there and its end isn't found (one that goes round for ever),
 * the register is an old one, and it stops; and what's returned to has to
 * come just after a call (jsr, bsr, bsrf). No guesses */

static uint32_t half(uint32_t at) {
	uint16_t v;
	memcpy(&v, ram + (at & mask & ~1u), 2);
	return v;
}

/* what an instruction adds to r15 (a number too big to be written in it is in
 * a register, loaded from after the code just before) */
static int32_t sh4_stack(uint32_t at) {
	uint32_t w = half(at);
	if (w >> 8 == 0x7F) return (int8_t) w;                                      /* add #n,r15 */
	if ((w & 0xFF0F) == 0x2F06) return -4;                                      /* mov.l Rm,@-r15 */
	if ((w & 0xF0FF) == 0x60F6) return 4;                                       /* mov.l @r15+,Rn */
	if ((w & 0xFF0F) == 0xFF0B) return -4;                                      /* fmov.s FRm,@-r15 */
	if ((w & 0xF0FF) == 0xF0F9) return 4;                                       /* fmov.s @r15+,FRn */
	if ((w & 0xFF0F) == 0x4F02 || (w & 0xFF0F) == 0x4F03) return -4;            /* sts.l, stc.l ...,@-r15 */
	if ((w & 0xFF0F) == 0x4F06 || (w & 0xFF0F) == 0x4F07) return 4;             /* lds.l, ldc.l @r15+,... */
	if ((w & 0xFF0F) == 0x3F0C || (w & 0xFF0F) == 0x3F08) {                     /* add, sub Rm,r15 */
		uint32_t m = w >> 4 & 15;
		for (uint32_t k = at - 2; k > at - 24; k -= 2) {
			uint32_t v = half(k);
			if ((v >> 8 & 15) != m) continue;
			int32_t by;
			if (v >> 12 == 9) by = (int16_t) half(k + 4 + (v & 0xFF) * 2);
			else if (v >> 12 == 13) by = (int32_t) word((k & ~3u) + 4 + (v & 0xFF) * 4);
			else if (v >> 12 == 14) by = (int8_t) v;
			else continue;
			return w & 4 ? by : -by;
		}
	}
	return 0;
}

static bool after_call(uint32_t ret) {
	if (!in_ram(ret) || ret & 1 || (ret & mask) < 4) return false;
	uint32_t call = half(ret - 4);
	return (call & 0xF0FF) == 0x400B || call >> 12 == 11 || (call & 0xF0FF) == 0x0003;
}

/* has the routine we're in put pr on the stack? (looked for back to another's end) */
static bool pr_put(uint32_t pc) {
	for (uint32_t at = pc - 2; at > pc - 0x4000 && (at & mask) > 2; at -= 2) {
		if (half(at) == 0x000B) return false;
		if (half(at) == 0x4F22) return true;
	}
	return false;
}

static int sh4_callers(uint32_t pc, uint32_t pr, uint32_t sp, uint32_t* to) {
	int n = 0;
	while (n < MOST_CALLERS && in_ram(pc)) {
		uint32_t ret = 0;
		bool taken = false, put = false, done = false;
		/* (the instruction at pc itself has run: the registers are as it left them; one returned to hasn't) */
		for (uint32_t at = n ? pc : pc + 2; at < pc + 0x8000 && (at & mask) + 4 < mask; at += 2) {
			uint32_t w = half(at);
			if (w == 0x4F22) put = true; /* sts.l pr,@-r15: not there yet */
			if (w == 0x4F26) ret = put ? pr : word(sp), taken = true;
			bool away = w == 0x000B || (taken && ((w & 0xF0FF) == 0x402B || w >> 12 == 10)); /* rts; or on to another routine: jmp, bra */
			if (away) {
				sp += sh4_stack(at + 2); /* (the instruction after it runs first) */
				if (half(at + 2) == 0x4F26) ret = word(sp - 4), taken = true;
				done = true;
				break;
			}
			sp += sh4_stack(at);
		}
		if (!done) break;
		if (!taken || put) {
			if (n || (!taken && pr_put(pc))) break;
			ret = pr;
		}
		ret = usual(ret);
		if (!after_call(ret)) break;
		to[n++] = ret;
		pc = ret;
	}
	return n;
}

/* ---- a line */

/* the code round an instruction, once for each way it was seen: programs on
 * a disc are loaded over each other, and the same address is then another
 * routine. tools/ramkit_watch.py looks for it among the disc's files; the
 * nearest bytes say whether it's been seen, and much more is kept, as files
 * can share a routine and differ only further on */
static void code_line(uint32_t pc) {
	static struct {
		uint32_t pc, sum;
	} seen[4096];
	uint32_t at = pc & mask & ~3u;
	if (!in_ram(pc) || at < NEAR || at + NEAR > mask) return;
	uint32_t sum = 2166136261u;
	for (uint32_t i = at - NEAR; i < at + NEAR; ++i) sum = (sum ^ ram[i]) * 16777619u;
	for (uint32_t k = 0, i = (pc >> 1) * 2654435761u >> 20; k < 4096; ++k, i = (i + 1) & 4095) {
		if (seen[i].pc == pc && seen[i].sum == sum) return;
		if (seen[i].pc && seen[i].pc != pc) continue;
		seen[i].pc = pc, seen[i].sum = sum;
		break;
	}
	uint32_t from = at < AROUND ? 0 : at - AROUND, to = at + AROUND > mask ? mask + 1 : at + AROUND;
	fprintf(out, "code %08X %08X ", pc, base + from);
	for (uint32_t i = from; i < to; ++i) fprintf(out, "%02X", ram[i]);
	fputc('\n', out);
}

static void number(const uint8_t* b, uint32_t n) {
	if (n > 8) fputs(" -", out);
	else {
		fputc(' ', out);
		while (n--) fprintf(out, "%02X", b[n]);
	}
}

static void line(const Access* n, char who, Range* r, uint32_t at, uint32_t len) {
	if (++lines > MOST_LINES) return;
	if (n) code_line(n->pc);
	fprintf(out, "%lu %c %c %08X %08X %u", now, n && n->what == READ ? 'r' : 'w', who, n ? n->pc : 0, base + at, len);
	number(r->was + (at - r->from), len);
	number(ram + at, len);
	fprintf(out, " %u %08X ", n ? n->channel : 0, n ? n->source : 0);
	uint32_t to[MOST_CALLERS];
	int k = n && n->who != BY_DMA ? (isSh4 ? sh4_callers : mips_callers)(n->pc, n->ra, n->sp, to) : 0;
	for (int i = 0; i < k; ++i) fprintf(out, "%s%08X", i ? "," : "", to[i]);
	fputs(k ? "\n" : "-\n", out);
}

static void hear(const Access* heard) {
	Access here = *heard, *n = &here;
	if (n->what == FRAME) {
		told = true;
		return;
	}
	++*(n->what == WRITE ? &writes : &reads);
	if (!in_ram(n->address)) return;
	n->pc = usual(n->pc), n->ra = usual(n->ra), n->sp = usual(n->sp);
	uint32_t at = n->address & mask;
	for (int i = 0; i < nRanges; ++i) {
		Range* r = &ranges[i];
		if (at >= r->from + r->len || at + n->size <= r->from) continue;
		uint32_t a = at > r->from ? at : r->from, z = at + n->size < r->from + r->len ? at + n->size : r->from + r->len;
		if (r->on[n->what]) line(n, "cds"[n->who], r, a, z - a);
		if (n->what == WRITE) memcpy(r->was + (a - r->from), ram + a, z - a);
	}
}

/* what changed and no write told of */
static void unaccounted(bool say) {
	for (int i = 0; i < nRanges; ++i) {
		Range* r = &ranges[i];
		if (!memcmp(r->was, ram + r->from, r->len)) continue;
		if (say && r->on[WRITE]) line(NULL, 'u', r, r->from, r->len);
		memcpy(r->was, ram + r->from, r->len);
	}
}

/* ---- the script's commands */

static bool begin(Emu* e) {
	char copy[64], path[1200];
	snprintf(copy, sizeof copy, "core-%s-a", e->sys->key); /* (as src/emu.c names it) */
	out_path(path, sizeof path, copy, ".so");
	void* core = dlopen(path, RTLD_NOW | RTLD_NOLOAD);
	if (core) {
		*(void**) &setWatch = dlsym(core, "retrods_watch");
		dlclose(core); /* (emu.c still has it open) */
	}
	size_t n = 0;
	ram = emu_memory(e, EMU_MEM_WRAM, &n);
	base = e->sys->ramBase, mask = e->sys->ramMask, isSh4 = e->sys->id == SYS_DC;
	if (setWatch && ram && n == (size_t) mask + 1 && e == &inst[0]) return true;
	setWatch = NULL;
	printf("watch: this core doesn't say who writes: FAILED (scripts/build-cores.sh watch %s)\n", e->sys->id == SYS_PSX ? "swanstation" : "flycast");
	return false;
}

static bool read_range(char* s, Range* r) {
	*r = (Range) { .len = 1 };
	char* how = strchr(s, '=');
	if (how) *how++ = 0;
	for (const char* c = how ? how : "w"; *c; ++c) {
		if (*c != 'r' && *c != 'w') return false;
		r->on[*c == 'w' ? WRITE : READ] = true;
	}
	char* len = strchr(s, ',');
	if (len) *len++ = 0, r->len = (uint32_t) strtoul(len, NULL, 0);
	char* end;
	uint32_t a = (uint32_t) strtoul(s, &end, 16);
	if (a <= mask) a += base;
	r->from = a & mask;
	return end != s && !*end && r->len && ((a ^ base) & 0x1FFFFFFF & ~mask) == 0 && r->from + r->len <= mask + 1;
}

static int script(Emu* e, const char* rom, const HarnessLine* l) {
	bool isWatch = !strcmp(l->cmd, "watch");
	if (!isWatch && strcmp(l->cmd, "trace")) return failed ? 1 : HARNESS_NOT_MINE;
	if (!isWatch) {
		printf("trace: a disc's core keeps no list of what ran: FAILED (watch; Ghidra reads the program)\n");
		return 1;
	}
	if (!setWatch && !begin(e)) return 1;
	if (!strcmp(l->s1, "off") || !strcmp(l->s1, "quiet")) {
		listening = false;
		setWatch(NULL, l->s1[0] == 'q');
		return 0;
	}
	bool fast = !strcmp(l->s1, "fast");
	char words[1024];
	snprintf(words, sizeof words, "%s", fast ? "" : l->p + strlen("watch"));
	char* save = NULL;
	for (char* w = strtok_r(words, " \t", &save); w; w = strtok_r(NULL, " \t", &save)) {
		Range* r = &ranges[nRanges];
		char asked[64];
		snprintf(asked, sizeof asked, "%s", w);
		if (nRanges == (int) (sizeof ranges / sizeof *ranges) || !read_range(w, r)) {
			printf("watch: can't take %s: FAILED (bytes of work RAM only, %08X to %08X)\n", asked, base, base + mask);
			return 1;
		}
		r->was = malloc(r->len);
		if (!r->was) return 1;
		memcpy(r->was, ram + r->from, r->len);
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
		fprintf(out, "# frame what who pc address size old new channel source callers; code PC FROM BYTES\n");
	}
	listening = true;
	setWatch(hear, !fast);
	return 0;
}

/* (between frames it's the script that changes memory: poke, load) */
static uint32_t before_frame(Emu* e, uint32_t keys) {
	if (listening && e == &inst[0]) {
		unaccounted(false);
		told = false;
		++now;
	}
	return keys;
}

static void after_frame(Emu* e) {
	if (!listening || e != &inst[0]) return;
	unaccounted(true);
	if (!told && !failed) {
		printf("watch: frame %lu ran in the core's fast mode, where it tells nothing: FAILED\n", e->frames);
		failed = true;
	}
}

static int closed(void) {
	if (out) {
		printf("watch: %lu frames, %llu writes and %llu reads told in all; %lu lines%s\n", now, writes, reads, lines < MOST_LINES ? lines : MOST_LINES,
		       lines > MOST_LINES ? " (too many: the rest left out)" : "");
		fclose(out);
	}
	for (int i = 0; i < nRanges; ++i) free(ranges[i].was);
	return failed;
}

const HarnessGame harnessWatchDisc = { .script = script, .keys = before_frame, .frame = after_frame, .closed = closed };
