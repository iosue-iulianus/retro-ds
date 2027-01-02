/* The harness's shared half (tools/retrods-harness.c) as its games' parts
 * see it. Each game's own commands are in tools/harness_<game>.c, one
 * HarnessGame each: a change there runs that game's cases, a change here or
 * in retrods-harness.c every game's (tools/regress_changed.py, #215). */
#pragma once

#include "../src/emu.h"

extern Emu inst[2]; /* A: the live game, B: the hidden copy */

double now_ms(void);
/* OUTDIR/NAME + ext (a NAME with '/' as it is) */
void out_path(char* buf, size_t n, const char* name, const char* ext);
/* "A+LEFT" as K_ bits */
uint32_t parse_keys(const char* s);
/* one frame of A or B, the games' hooks run */
void frame(Emu* e, uint32_t keys);

/* a line of the script: the whole of it (p) and its first words */
typedef struct {
	const char *p, *cmd, *s1, *s2, *s3, *s4, *s5;
} HarnessLine;

#define HARNESS_NOT_MINE (-1)

/* A game's part of the harness; any but script may be NULL */
typedef struct {
	/* a line of the script: HARNESS_NOT_MINE when it's not this game's
	 * command, 0 when it's done, else the script stops: the exit code */
	int (*script)(Emu* e, const char* rom, const HarnessLine* l);
	uint32_t (*keys)(Emu* e, uint32_t keys); /* before each frame: the keys the game gets */
	void (*frame)(Emu* e);                   /* after each frame */
	void (*loaded)(Emu* e);                  /* after `load` */
	int (*closed)(void);                     /* the script has ended: the exit code */
} HarnessGame;

extern const HarnessGame harnessAlttp, harnessDkc, harnessDkc2, harnessDkc3, harnessDrill, harnessFf6, harnessMmx, harnessRa, harnessRecv, harnessSm, harnessSmw, harnessSotn, harnessWatch, harnessYi;
