#include "scroll.h"
#include "ui.h"

#include <math.h>
#include <stdio.h>

enum { AT_REST, FLING, SPRING, GLIDE };

/* How it feels: how long it carries on (its speed falls to 1/e in this many
 * milliseconds: 500 is 0.998 of it each millisecond), how far past an end it
 * can go (of the list's height shown), how quick the spring is (1/s), and how
 * much of the finger's way a drag past an end keeps at first */
typedef struct {
	const char* name;
	float slow, past, spring, keep;
} Feel;
static const Feel feels[] = {
	{ "Scrolling 1 of 3: short", 285, 0.05f, 17, 0.40f },
	{ "Scrolling 2 of 3: usual", 500, 0.08f, 13, 0.55f },
	{ "Scrolling 3 of 3: long", 830, 0.12f, 10, 0.70f },
};
static int feelNow = 1;
#define F (&feels[feelNow])

#define SLOP_MM 1.3f     /* a finger this far from where it came down drags, less is a tap */
#define FLICK_MM 8       /* slower than this (mm a second) when it lifts: it stays where it is */
#define FASTEST_MM 1300  /* no flick is taken for faster */
#define CATCH_MM 15      /* slower than this, a touch isn't a catch: it taps what's there */
#define FAST_MM 180      /* faster than this, nothing can be read */
#define END_MM 4         /* slow enough to stop */
#define LAST_MS 100      /* the finger's speed is that of its last moves, this long before it lifts */
#define STILL_MS 60      /* no move for this long before it lifts: it had stopped */
#define AGAIN_MS 350     /* a flick this soon after catching the list adds to the speed it had */
#define GLIDE_MS 120     /* the D-pad's glide */
#define ROW_SPRING 20    /* settling on a row */

static float end_near(const Scroll* s, float x) {
	return x < 0 ? 0 : x > s->max ? s->max : x;
}

static void rest(Scroll* s, float at) {
	s->mode = AT_REST, s->at = at, s->v0 = 0;
}

/* to `to` from x0 at speed v, no swinging about it */
static void spring(Scroll* s, Uint32 t, float x0, float v, float to) {
	s->mode = SPRING, s->t0 = t, s->x0 = x0, s->v0 = v, s->to = to;
}
static float spring_quick(const Scroll* s) {
	return s->x0 == end_near(s, s->x0) && s->to > 0 && s->to < s->max ? ROW_SPRING : F->spring;
}

/* the place at time t, and the speed there */
static float place(const Scroll* s, Uint32 t, float* v) {
	float dt = (float) (Sint32) (t - s->t0);
	if (dt < 0) dt = 0;
	if (s->mode == FLING) {
		float d = s->to - s->x0, k = expf(-dt / F->slow);
		*v = d * k * 1000 / F->slow;
		return s->x0 + d * (1 - k);
	}
	if (s->mode == SPRING) {
		float w = spring_quick(s), a = s->x0 - s->to, b = s->v0 + w * a, sec = dt / 1000, k = expf(-w * sec);
		*v = (b - w * (a + b * sec)) * k;
		return s->to + (a + b * sec) * k;
	}
	if (s->mode == GLIDE) {
		float left = 1 - SDL_min(dt / GLIDE_MS, 1.f);
		*v = 0;
		return s->to + (s->x0 - s->to) * left * left * left;
	}
	*v = 0;
	return s->at;
}

/* `at` brought to now; the speed */
static float advance(Scroll* s) {
	if (s->down || s->mode == AT_REST) return 0;
	Uint32 now = ui_clock_ms();
	float v, x = place(s, now, &v);
	if (s->mode == FLING && x != end_near(s, x)) {
		/* it reached an end: past it on the spring, from the moment it did, and no further than
		 * F->past (a spring let go at speed v goes v / (e w) out) */
		float end = end_near(s, x), all = s->to - s->x0, left = all ? 1 - (end - s->x0) / all : 0;
		left = SDL_clamp(left, 0.0001f, 1.f);
		float speed = all * left * 1000 / F->slow, most = F->past * s->view * F->spring * (float) M_E;
		spring(s, s->t0 + (Uint32) (-F->slow * logf(left)), end, SDL_clamp(speed, -most, most), end);
		x = place(s, now, &v);
	}
	s->at = x;
	if (s->mode == FLING && fabsf(s->to - x) < 1.5f * s->mm && s->row) spring(s, now, x, v, s->to);
	else if (s->mode == FLING && fabsf(v) < END_MM * s->mm) rest(s, roundf(x));
	else if (s->mode == SPRING && fabsf(x - s->to) < 0.5f && fabsf(v) < END_MM * s->mm) rest(s, s->to);
	else if (s->mode == GLIDE && now - s->t0 >= GLIDE_MS) rest(s, s->to);
	if (s->mode == AT_REST) v = 0;
	return v;
}

#ifdef RETRODS_LOCAL_BUILD
static uint64_t usedTick, noteTick; /* (a list was on the screen; the note went up) */
static bool noted;
void scroll_try_next(void) {
	if (ui_ticks() > usedTick + 3) return;
	feelNow = (feelNow + 1) % (int) SDL_arraysize(feels);
	noted = true, noteTick = ui_ticks();
	fprintf(stderr, "scroll: %s\n", F->name);
}
const char* scroll_try_note(void) {
	return noted && ui_ticks() < noteTick + 120 ? F->name : NULL;
}
#endif

void scroll_bounds(Scroll* s, int scr, float all, float view, float row) {
	float ppi = ui_screen_ppi(scr);
	s->max = SDL_max(0.f, all - view), s->view = view, s->row = row;
	s->mm = ppi > 0 ? ppi / 25.4f : ui_px(scr) * 2.8f; /* (not known: as if the Duo's bottom screen) */
	if (s->mode == AT_REST && !s->down) s->at = end_near(s, s->at); /* (the list got shorter) */
#ifdef RETRODS_LOCAL_BUILD
	usedTick = ui_ticks();
#endif
}

int scroll_at(Scroll* s) {
	if (s->tick != ui_ticks()) s->tick = ui_ticks(), advance(s);
	return (int) lroundf(s->at);
}

bool scroll_moving(Scroll* s) {
	scroll_at(s);
	return s->mode != AT_REST || (s->down && s->drag);
}

bool scroll_fast(Scroll* s) {
	float v = 0;
	if (s->down || s->mode != FLING) return false;
	place(s, ui_clock_ms(), &v);
	return fabsf(v) > FAST_MM * s->mm;
}

void scroll_set(Scroll* s, float at) {
	s->down = s->drag = false;
	rest(s, at);
}

float scroll_target(Scroll* s) {
	scroll_at(s);
	return s->mode == GLIDE ? s->to : end_near(s, s->at);
}

void scroll_to(Scroll* s, float to) {
	advance(s);
	to = end_near(s, to);
	s->down = s->drag = false;
	if (fabsf(to - s->at) < 0.5f) {
		rest(s, to);
		return;
	}
	s->mode = GLIDE, s->t0 = ui_clock_ms(), s->x0 = s->at, s->to = to;
}

void scroll_show(Scroll* s, float top, float bottom) {
	float was = scroll_target(s), to = was;
	if (bottom > to + s->view) to = bottom - s->view;
	if (top < to) to = top;
	/* (moving by itself or part of a row off, even with the row in sight: it comes to rest there) */
	if (to != was || s->mode == FLING || s->mode == SPRING) scroll_to(s, s->row ? roundf(to / s->row) * s->row : to);
}

/* past an end: what shows of the way the finger has gone, and back */
static float held_back(const Scroll* s, float x) {
	float end = end_near(s, x), over = fabsf(x - end);
	if (over == 0 || s->view <= 0) return x;
	float shown = (1 - 1 / (over * F->keep / s->view + 1)) * s->view;
	return x < end ? end - shown : end + shown;
}
static float not_held_back(const Scroll* s, float x) {
	float end = end_near(s, x), shown = SDL_min(fabsf(x - end), s->view * 0.95f);
	if (shown == 0 || s->view <= 0) return x;
	float over = s->view / F->keep * (1 / (1 - shown / s->view) - 1);
	return x < end ? end - over : end + over;
}

static void finger_at(Scroll* s, int y) {
	const int n = (int) SDL_arraysize(s->last);
	if (s->nLast == n) SDL_memmove(s->last, s->last + 1, sizeof(s->last[0]) * (size_t) --s->nLast);
	s->last[s->nLast].t = ui_clock_ms(), s->last[s->nLast++].y = y;
}

void scroll_down(Scroll* s, int y) {
	if (s->mode == GLIDE) rest(s, s->to);
	float v = advance(s);
	bool out = fabsf(s->at - end_near(s, s->at)) > 1;
	bool caught = s->mode != AT_REST && (out || fabsf(v) > CATCH_MM * s->mm);
	if (caught) fprintf(stderr, "scroll: %s caught at %d of %d\n", s->name, (int) lroundf(s->at), (int) s->max);
	s->mode = AT_REST;
	s->down = true, s->drag = caught, s->carry = caught && !out ? v : 0;
	s->downY = y, s->downT = ui_clock_ms();
	s->downAt = not_held_back(s, s->at);
	s->nLast = 0;
	finger_at(s, y);
}

void scroll_move(Scroll* s, int y) {
	if (!s->down) return;
	finger_at(s, y);
	if (!s->drag && fabsf((float) (y - s->downY)) > SLOP_MM * s->mm) s->drag = true, s->downY = y; /* (from here on: no jump) */
	if (s->drag && s->max > 0) s->at = held_back(s, s->downAt + (float) (s->downY - y)), s->tick = ui_ticks();
}

bool scroll_dragged(const Scroll* s) {
	return s->down && s->drag;
}

/* the list's speed under the finger, by its last moves */
static float finger_speed(const Scroll* s, Uint32 now, int* moves, int* ms) {
	int i = s->nLast - 1, k = i;
	*moves = *ms = 0;
	if (i < 1) return 0;
	while (k > 0 && s->last[k - 1].y == s->last[i].y) --k; /* (the last time it moved) */
	if (now - s->last[k].t > STILL_MS) return 0;
	int j = i;
	while (j > 0 && now - s->last[j - 1].t <= LAST_MS) --j;
	*moves = i - j, *ms = (int) (s->last[i].t - s->last[j].t);
	return *ms > 0 ? (float) (s->last[j].y - s->last[i].y) * 1000 / (float) *ms : 0;
}

void scroll_drop(Scroll* s) {
	if (!s->down) return;
	s->nLast = 0, s->carry = 0;
	finger_at(s, s->downY);
	scroll_up(s, s->downY);
}

bool scroll_up(Scroll* s, int y) {
	if (!s->down) return false;
	Uint32 now = ui_clock_ms();
	if (s->last[s->nLast - 1].y != y) scroll_move(s, y);
	s->down = false;
	bool mine = s->drag;
	s->drag = false;
	int moves, ms;
	float v = mine ? finger_speed(s, now, &moves, &ms) : 0, most = FASTEST_MM * s->mm;
	if (fabsf(v) < FLICK_MM * s->mm) v = 0;
	if (v * s->carry > 0 && now - s->downT < AGAIN_MS) v += s->carry;
	v = SDL_clamp(v, -most, most);
	float end = end_near(s, s->at), to = s->at + v * F->slow / 1000;
	if (s->max <= 0) rest(s, 0);
	else if (s->at != end) spring(s, now, s->at, (s->at < end) == (v > 0) ? v : 0, end);
	else {
		float row = s->row > 0 ? end_near(s, roundf(to / s->row) * s->row) : 0;
		bool out = to != end_near(s, to);
		if (s->row > 0 && (!out || row == s->at)) {
			/* on to a whole row: flung there, or if it's near, or behind, eased onto it */
			if (fabsf(to - s->at) > s->row && (row - s->at) * v > 0) s->mode = FLING, s->t0 = now, s->x0 = s->at, s->to = row;
			else if (fabsf(row - s->at) < 0.5f) rest(s, row);
			else spring(s, now, s->at, v, row);
		} else if (v != 0) s->mode = FLING, s->t0 = now, s->x0 = s->at, s->to = to;
		else rest(s, s->at);
	}
	s->tick = ui_ticks();
	if (mine) fprintf(stderr, "scroll: %s let go at %d of %d, %d mm/s (%d moves in %d ms), to %d\n", s->name, (int) lroundf(s->at), (int) s->max, (int) (v / s->mm), moves, ms,
	                  (int) lroundf(s->mode == AT_REST ? s->at : end_near(s, s->to)));
	return mine;
}

SDL_Rect scroll_thumb(Scroll* s, SDL_Rect track, int minH) {
	if (s->max <= 0) return (SDL_Rect) { track.x, track.y, track.w, 0 };
	float at = (float) scroll_at(s), in = end_near(s, at), over = fabsf(at - in);
	int h = SDL_max(minH, (int) ((float) track.h * s->view / (s->view + s->max)));
	int y = track.y + (int) ((float) (track.h - h) * in / s->max);
	/* (past an end: held against it, shorter by as much of it as the list has gone) */
	int less = SDL_min((int) (over * (float) track.h / s->view), h * 2 / 3);
	return (SDL_Rect) { track.x, at > in ? y + less : y, track.w, h - less };
}

/* ---------------------------------------------------------------- rows */

static int rows_h(const ScrollRows* r, int n) {
	return n * r->pitch - (r->pitch - r->first.h);
}

void scroll_rows(Scroll* s, const ScrollRows* r) {
	scroll_bounds(s, r->scr, (float) rows_h(r, r->n), (float) rows_h(r, r->shown), (float) r->pitch);
}

SDL_Rect scroll_row(Scroll* s, const ScrollRows* r, int i) {
	SDL_Rect a = r->first;
	a.y += i * r->pitch - scroll_at(s);
	return a;
}

bool scroll_row_seen(Scroll* s, const ScrollRows* r, int i) {
	SDL_Rect a = scroll_row(s, r, i);
	return i >= 0 && i < r->n && a.y + a.h > r->first.y && a.y < r->first.y + rows_h(r, r->shown);
}

int scroll_row_hit(Scroll* s, const ScrollRows* r, int x, int y) {
	SDL_Point p = { x, y };
	if (y < r->first.y || y >= r->first.y + rows_h(r, r->shown)) return -1;
	for (int i = 0; i < r->n; ++i) {
		SDL_Rect a = scroll_row(s, r, i);
		if (SDL_PointInRect(&p, &a)) return i;
	}
	return -1;
}

void scroll_row_show(Scroll* s, const ScrollRows* r, int i) {
	if (i >= 0 && i < r->n) scroll_show(s, (float) (i * r->pitch), (float) (i * r->pitch + r->first.h));
}

void scroll_row_follow(Scroll* s, const ScrollRows* r, int i, int* seen) {
	if (i == *seen) return;
	bool first = *seen < 0;
	*seen = i;
	scroll_row_show(s, r, i);
	if (first) scroll_set(s, scroll_target(s));
}

void scroll_rows_clip(Scroll* s, const ScrollRows* r, bool on) {
	/* (at rest nothing is cut, and the chosen row's glow is whole) */
	if (scroll_at(s) % r->pitch == 0 && scroll_at(s) == (int) end_near(s, s->at)) return;
	SDL_Rect w = screens[r->scr].rect;
	int over = r->pitch - r->first.h;
	SDL_Rect c = { w.x, w.y + r->first.y - over, w.w, rows_h(r, r->shown) + over * 2 };
	ui_clip(r->scr, on ? &c : NULL);
}

void scroll_rows_bar(Scroll* s, const ScrollRows* r, int x, int w) {
	if (r->n <= r->shown) return;
	SDL_Rect track = { x, r->first.y, w, rows_h(r, r->shown) };
	ui_fill_round(r->scr, track, (SDL_Color) { 60, 56, 84, 255 }, w / 2);
	ui_fill_round(r->scr, scroll_thumb(s, track, w * 3), ui_value_color(false), w / 2);
}
