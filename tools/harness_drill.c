/* Mr. Driller's part of the harness (tools/retrods-harness.c).
 *
 *   drill state          what the second screen reads now, as text
 *   drill own NAME [LAG] NAME.png, 640 x 480: the game's own picture's part of
 *                        the shaft drawn as the second screen draws the rows
 *                        above it, to compare with `shot`: the remembered
 *                        moment the picture shows, or LAG frames ago (0 to 5);
 *                        and which that was
 *   drill above NAME [H] NAME.png, 640 x H (480): the rows above the picture,
 *                        with the frame, straight on
 *   drill title NAME     NAME.png, 640 x 480: the title's backdrop as the
 *                        second screen draws it round the VMU, its balls left
 *                        out, at the size the game's own title has it; and
 *                        what making it took
 *   drill bench N        N drawings, each with the moment looked up,
 *                        and what one took */
#include "harness.h"
#include "../src/drill.h"
#include "png.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static DrillArt* art;
#define KEPT 6
static DrillState ring[KEPT]; /* the newest last */

/* (a frame with nothing pressed, its memory kept) */
static void step(Emu* e) {
	frame(e, 0);
	memmove(ring, ring + 1, sizeof ring - sizeof ring[0]);
	drill_read(e, &ring[KEPT - 1]);
}

static int script(Emu* e, const char* rom, const HarnessLine* l) {
	if (strcmp(l->cmd, "drill")) return HARNESS_NOT_MINE;
	if (!strcmp(l->s1, "state")) {
		DrillState* st = &ring[KEPT - 1];
		if (!drill_read(e, st)) return printf("drill: no run\n"), 0;
		int moving = 0;
		for (int r = 0; r < 14; ++r) for (int c = 1; c < 10; ++c) moving += st->shaft[r][c][0x41] != 0;
		printf("drill: mode %d row %d depth %d look %d slide %d falling above %d\n", st->mode, st->row, st->depth, st->look, st->slide, moving);
		return 0;
	}
	if (!art && !(art = drill_art_open(rom))) return fprintf(stderr, "drill: not the disc it knows\n"), 1;
	const int h = !strcmp(l->s1, "above") && atoi(l->s3) > 0 ? atoi(l->s3) : DRILL_H;
	uint32_t* px = malloc((size_t) DRILL_W * h * 4);
	if (!strcmp(l->s1, "own") || !strcmp(l->s1, "above")) {
		for (int i = 0; i < KEPT; ++i) step(e);
		const DrillState* kept[] = { &ring[KEPT - 1], &ring[KEPT - 2], &ring[KEPT - 3], &ring[KEPT - 4] };
		const int other = drill_moment(art, kept, 4, DRILL_LAG, e->fb, e->w, e->h);
		const int lag = *l->s1 == 'o' && *l->s3 ? atoi(l->s3) : other >= 0 ? other : DRILL_LAG;
		printf("drill: %d frames ago%s\n", lag, other >= 0 ? " by the picture" : "");
		const DrillState* st = &ring[KEPT - 1 - (lag < 0 || lag >= KEPT ? DRILL_LAG : lag)];
		if (!st->on) {
			printf("drill: no run\n");
		} else {
			char path[1200];
			out_path(path, sizeof path, l->s2, ".png");
			drill_draw(art, st, *l->s1 == 'o' ? 0 : -h, h, *l->s1 == 'a', px);
			if (!write_png(path, px, DRILL_W, h, DRILL_W)) fprintf(stderr, "can't write %s\n", path);
		}
	} else if (!strcmp(l->s1, "title")) {
		uint32_t *over = malloc((size_t) DRILL_W * h * 4), *balls = malloc((size_t) DRILL_BALL_W * DRILL_BALLS * DRILL_BALL_H * 4);
		const double t = now_ms();
		const bool ok = drill_title(art, DRILL_W, h, 1, 1, 1.25f, px, over, balls);
		printf("drill: title %s, %.1f ms\n", ok ? "drawn" : "not drawn", now_ms() - t);
		for (int i = 0; ok && i < DRILL_W * h; ++i) {
			const uint32_t al = over[i] >> 24;
			uint32_t v = 0xFF000000u;
			for (int q = 0; q < 24; q += 8) v |= ((over[i] >> q & 255) * al + (px[i] >> q & 255) * (255 - al)) / 255 << q;
			px[i] = v;
		}
		char path[1200];
		out_path(path, sizeof path, l->s2, ".png");
		if (ok && !write_png(path, px, DRILL_W, h, DRILL_W)) fprintf(stderr, "can't write %s\n", path);
		free(over), free(balls);
	} else if (!strcmp(l->s1, "bench")) {
		const int n = atoi(l->s2);
		double all = 0, most = 0;
		for (int i = 0; i < n; ++i) {
			step(e);
			const double t = now_ms();
			const DrillState* kept[] = { &ring[KEPT - 1], &ring[KEPT - 2], &ring[KEPT - 3], &ring[KEPT - 4] };
			drill_moment(art, kept, 4, DRILL_LAG, e->fb, e->w, e->h);
			if (ring[KEPT - 1].on) drill_draw(art, &ring[KEPT - 1], -h, h, true, px);
			const double d = now_ms() - t;
			all += d, most = d > most ? d : most;
		}
		printf("drill bench: %.2f ms a drawing, %.2f at most\n", all / (n ? n : 1), most);
	} else {
		fprintf(stderr, "drill: state, own, above, title or bench\n");
	}
	free(px);
	return 0;
}

const HarnessGame harnessDrill = { .script = script };
