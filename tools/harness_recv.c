/* Resident Evil Code: Veronica's part of the harness (tools/retrods-harness.c).
 *
 *   recv state                   what the second screen reads now, as text
 *   recv touch OP FROM [TO] [HOLD]  a touch played as in a session until it's
 *                                over (src/recv.c): OP equip, use, combine,
 *                                check or none; FROM and TO places in the list (1 the
 *                                lighter, 2 the first); HOLD frames the finger
 *                                stays down before the choice. How it ended,
 *                                and the frames each part took
 *   recv page NAME [W H] [GRID]  the page as the second screen shows it
 *                                (NAME.png, 640 x 480 unless given: the
 *                                game's own pixels), the map drawn at twice that
 *   recv own NAME                the status screen's boxes from the same
 *                                pieces (NAME.png), to compare with the game's
 *   recv map NAME                the player's floor as the game's own map screen
 *                                would show it (NAME.png, 640 x 480): what of it
 *                                stands still, clear elsewhere
 *   recv floors                  the floor the player is on, and those reached from it */
#include "harness.h"
#include "../src/recv_page.h"
#include "png.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void state(Emu* e) {
	RecvState s;
	recv_read(e, &s);
	printf("recv who %d stage %d room %d health %d hand %d items", s.who, s.stage, s.room, s.health, s.hand);
	for (int i = 1; i < RECV_LIST + RECV_SLOTS; ++i) {
		if (s.item[i].id) printf(" %d:%d x%d", i, s.item[i].id, s.item[i].count);
	}
	printf("%s\n", recv_item_screen(e) ? " (item screen)" : "");
}

static RecvArt* art;
static bool opened(const char* disc) {
	if (!art && !(art = recv_art_open(disc))) fprintf(stderr, "recv: not a disc it knows\n");
	return art != NULL;
}

static void picture(const char* name, const uint32_t* px, int w, int h) {
	char path[1200];
	out_path(path, sizeof path, name, ".png");
	if (!write_png(path, px, w, h, w)) fprintf(stderr, "can't write %s\n", path);
}

static void page(Emu* e, const char* name, int w, int h, bool grid) {
	RecvState st;
	recv_read(e, &st);
	RecvPage p = { .places = st.places, .hand = st.hand, .floor = recv_floor_of(art, &st), .grid = grid, .row = -1, .name = st.hand };
	memcpy(p.item, st.item, sizeof p.item);
	RecvMap m = { 0 };
	if (p.floor.map >= 0 && (!recv_map(art, &st, p.floor, &m) || !m.rooms)) p.floor.map = -1;
	for (int i = 0; i < 4 && p.floor.map >= 0; ++i) p.ways[i] = recv_floor_next(art, &st, p.floor, (RecvWay) i).map >= 0;
	uint32_t *small = malloc((size_t) w * h * 4), *out = calloc((size_t) w * h * 4, 4);
	RecvPlaces at;
	recv_page_places(art, &p, w, h, &at);
	const double t0 = now_ms();
	recv_page_draw(art, &p, w, h, small);
	const double t1 = now_ms();
	if (at.map.w) {
		const int mw = at.map.w * 2, mh = at.map.h * 2;
		uint32_t* map = malloc((size_t) mw * mh * 4);
		const RecvLook l = recv_look(&m, mw, mh, 1, 0, 0, 2);
		recv_map_draw(art, &m, &l, mw, mh, 2, map);
		for (int y = 0; y < mh; ++y) memcpy(out + (size_t) (at.map.y * 2 + y) * w * 2 + at.map.x * 2, map + (size_t) y * mw, (size_t) mw * 4);
		free(map);
	}
	printf("recv page: floor %d,%d, %d triangles, the page %.1f ms, the map %.1f ms\n", p.floor.map, p.floor.floor, m.n, t1 - t0, now_ms() - t1);
	for (int y = 0; y < h * 2; ++y) {
		for (int x = 0; x < w * 2; ++x) {
			const uint32_t c = small[y / 2 * w + x / 2];
			if (c >> 24) out[(size_t) y * w * 2 + x] = c;
		}
	}
	picture(name, out, w * 2, h * 2);
	recv_map_free(&m);
	free(small);
	free(out);
}

static int script(Emu* e, const char* rom, const HarnessLine* l) {
	if (strcmp(l->cmd, "recv")) return HARNESS_NOT_MINE;
	if (!strcmp(l->s1, "page") || !strcmp(l->s1, "own") || !strcmp(l->s1, "map") || !strcmp(l->s1, "floors")) {
		if (!opened(rom)) return 1;
		RecvState st;
		recv_read(e, &st);
		if (!strcmp(l->s1, "page")) {
			page(e, l->s2, atoi(l->s3) ? atoi(l->s3) : 640, atoi(l->s4) ? atoi(l->s4) : 480, *l->s5 != 0);
		} else if (!strcmp(l->s1, "map")) {
			static uint32_t px[640 * 480];
			RecvMap m = { 0 };
			const RecvFloor f = recv_floor_of(art, &st);
			const bool is = recv_map(art, &st, f, &m);
			printf("recv map: floor %d,%d%s, %d triangles\n", f.map, f.floor, is ? "" : " (none)", m.n);
			const RecvLook look = recv_look(&m, 640, 480, 1, 0, 0, 1);
			recv_map_draw(art, &m, &look, 640, 480, 1, px);
			picture(l->s2, px, 640, 480);
			recv_map_free(&m);
		} else if (!strcmp(l->s1, "own")) {
			static uint32_t px[640 * 480];
			recv_own_screen(art, &st, px);
			picture(l->s2, px, 640, 480);
		} else {
			const RecvFloor f = recv_floor_of(art, &st);
			printf("recv floor %d,%d", f.map, f.floor);
			for (int i = 0; i < 4; ++i) {
				const RecvFloor to = recv_floor_next(art, &st, f, (RecvWay) i);
				printf(" %s %d,%d", (const char*[]) { "up", "down", "left", "right" }[i], to.map, to.floor);
			}
			printf("\n");
		}
		return 0;
	}
	if (!strcmp(l->s1, "state")) return state(e), 0;
	if (strcmp(l->s1, "touch")) return fprintf(stderr, "recv: state or touch\n"), 1;
	static const char* const OPS[] = { "none", "equip", "use", "combine", "check" };
	static const char* const PHASES[] = { "closed", "opening", "ready", "acting", "showing", "closing" };
	static const char* const ENDS[] = { "done", "busy", "lost" };
	int op = -1, frames[6] = { 0 };
	for (int i = 0; i < 5; ++i) if (!strcmp(l->s2, OPS[i])) op = i;
	if (op < 0) return fprintf(stderr, "recv touch: %s?\n", l->s2), 1;
	const int hold = atoi(op == RECV_COMBINE ? l->s5 : l->s4);
	RecvTouch t;
	RecvState seen;
	recv_read(e, &seen); /* (what the player sees as the finger lands) */
	if (!recv_can_touch(e)) printf("recv: the game wouldn't open its item screen now\n");
	recv_touch_begin(&t);
	int n = 0;
	for (; t.phase != RECV_CLOSED && n < 3000; ++n) {
		if (n >= hold && t.hold) recv_touch_ask(&t, &seen, (RecvOp) op, atoi(l->s3), atoi(l->s4)), t.hold = false;
		++frames[t.phase];
		frame(e, recv_touch(e, &t, 0));
	}
	printf("recv touch %s: %s after %d frames (", l->s2, t.phase == RECV_CLOSED ? ENDS[t.end] : "never ended", n);
	for (int i = 1; i < 6; ++i) printf("%s%s %d", i > 1 ? ", " : "", PHASES[i], frames[i]);
	printf(")\n");
	state(e);
	return 0;
}

const HarnessGame harnessRecv = { .script = script };
