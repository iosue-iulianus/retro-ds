/* Resident Evil Code: Veronica's part of the harness (tools/retrods-harness.c).
 *
 *   recv state                   what the second screen reads now, as text
 *   recv touch OP FROM [TO] [HOLD]  a touch played as in a session until it's
 *                                over (src/recv.c): OP equip, use, combine or
 *                                none; FROM and TO places in the list (1 the
 *                                lighter, 2 the first); HOLD frames the finger
 *                                stays down before the choice. How it ended,
 *                                and the frames each part took */
#include "harness.h"
#include "../src/recv.h"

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

static int script(Emu* e, const char* rom, const HarnessLine* l) {
	(void) rom;
	if (strcmp(l->cmd, "recv")) return HARNESS_NOT_MINE;
	if (!strcmp(l->s1, "state")) return state(e), 0;
	if (strcmp(l->s1, "touch")) return fprintf(stderr, "recv: state or touch\n"), 1;
	static const char* const OPS[] = { "none", "equip", "use", "combine" };
	static const char* const PHASES[] = { "closed", "opening", "ready", "acting", "closing" };
	static const char* const ENDS[] = { "done", "busy", "lost" };
	int op = -1, frames[5] = { 0 };
	for (int i = 0; i < 4; ++i) if (!strcmp(l->s2, OPS[i])) op = i;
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
		frame(e, recv_touch(e, &t));
	}
	printf("recv touch %s: %s after %d frames (", l->s2, t.phase == RECV_CLOSED ? ENDS[t.end] : "never ended", n);
	for (int i = 1; i < 5; ++i) printf("%s%s %d", i > 1 ? ", " : "", PHASES[i], frames[i]);
	printf(")\n");
	state(e);
	return 0;
}

const HarnessGame harnessRecv = { .script = script };
