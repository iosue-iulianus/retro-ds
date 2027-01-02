/* ChuChu Rocket!'s own pictures, from the disc (chuchu_art.h). Each language
 * has a folder of the same files: archives of named textures (PVMH), packed
 * with Sega's PRS. */
#include "chuchu_art.h"
#include "disc.h"

#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct { uint8_t* p; size_t n; } Bytes;
typedef struct { int w, h; uint32_t* px; } Pic;

static uint32_t le32(const uint8_t* p) { return p[0] | p[1] << 8 | p[2] << 16 | (uint32_t) p[3] << 24; }
static uint32_t le16(const uint8_t* p) { return p[0] | (uint32_t) p[1] << 8; }

/* ---- PRS: bits, lowest first, each say what comes next: 1 a byte as it is;
 * 0 1 a copy from up to 8 KB back; 0 0 a short one from up to 256 bytes back */
typedef struct { const uint8_t* p; size_t n, at; uint32_t bits; int left; bool end; } Prs;
static uint32_t prs_byte(Prs* s) {
	if (s->at < s->n) return s->p[s->at++];
	s->end = true;
	return 0;
}
static uint32_t prs_bit(Prs* s) {
	if (!s->left) s->bits = prs_byte(s), s->left = 8;
	const uint32_t b = s->bits & 1;
	s->bits >>= 1, --s->left;
	return b;
}
static Bytes unpack(const uint8_t* p, size_t n) {
	const size_t most = 8u << 20;
	Prs s = { .p = p, .n = n };
	Bytes out = { 0 };
	size_t room = 0;
	while (!s.end) {
		size_t back, count;
		if (prs_bit(&s)) {
			back = 0, count = 1;
		} else if (prs_bit(&s)) {
			const uint32_t lo = prs_byte(&s), v = lo | prs_byte(&s) << 8;
			if (!v) break; /* (its end) */
			back = 0x2000 - (v >> 3);
			count = v & 7 ? (v & 7) + 2 : prs_byte(&s) + 1;
		} else {
			count = prs_bit(&s) << 1;
			count += prs_bit(&s) + 2;
			back = 256 - prs_byte(&s);
		}
		if (s.end || back > out.n || out.n + count > most) {
			s.end = true;
			break;
		}
		if (out.n + count > room) {
			uint8_t* more = realloc(out.p, room = (out.n + count) * 2);
			if (!more) {
				s.end = true;
				break;
			}
			out.p = more;
		}
		if (!back) out.p[out.n++] = (uint8_t) prs_byte(&s);
		else for (; count; --count, ++out.n) out.p[out.n] = out.p[out.n - back];
	}
	if (s.end) free(out.p), out = (Bytes) { 0 };
	return out;
}

/* ---- an archive */
static Bytes archive(const char* disc, int language, const char* name) {
	static const char* const FOLDER[] = { "JAPANIESE", "ENGLISH", "GERMAN", "FRENCH", "SPANISH" };
	char path[64];
	snprintf(path, sizeof path, "%s/%s.PRS", FOLDER[language], name);
	size_t n = 0;
	uint8_t* packed = disc_read_file(disc, path, &n);
	Bytes b = packed ? unpack(packed, n) : (Bytes) { 0 };
	free(packed);
	if (b.n < 12 || memcmp(b.p, "PVMH", 4)) free(b.p), b = (Bytes) { 0 };
	if (!b.p) fprintf(stderr, "ChuChu Rocket!: %s can't be read\n", path);
	return b;
}

/* a pixel's place in a square texture: the bits of x and y, one of each in turn */
static size_t twiddled(uint32_t x, uint32_t y) {
	size_t at = 0;
	for (int b = 0; b < 11; ++b) at |= (size_t) (y >> b & 1) << (2 * b) | (size_t) (x >> b & 1) << (2 * b + 1);
	return at;
}
static uint32_t color(uint32_t v, int format) {
	uint32_t a = 255, r, g, b;
	if (format == 0) a = v >> 15 ? 255 : 0, r = (v >> 10 & 31) * 255 / 31, g = (v >> 5 & 31) * 255 / 31, b = (v & 31) * 255 / 31;
	else if (format == 1) r = (v >> 11) * 255 / 31, g = (v >> 5 & 63) * 255 / 63, b = (v & 31) * 255 / 31;
	else a = (v >> 12) * 17, r = (v >> 8 & 15) * 17, g = (v >> 4 & 15) * 17, b = (v & 15) * 17;
	return a << 24 | b << 16 | g << 8 | r;
}

/* a picture of an archive by its name; px NULL: not there, or not of the kinds used here */
static Pic picture(const Bytes* b, const char* name) {
	Pic out = { 0 };
	if (!b->p) return out;
	const uint32_t flags = le16(b->p + 8), count = le16(b->p + 10);
	const size_t entry = 2 + (flags & 8 ? 28 : 0) + (flags & 4 ? 2 : 0) + (flags & 2 ? 2 : 0) + (flags & 1 ? 4 : 0);
	if (!(flags & 8) || 12 + entry * count > b->n) return out;
	size_t at = 8 + (size_t) le32(b->p + 4);
	for (uint32_t i = 0; i < count; ++i) {
		while (at + 16 <= b->n && memcmp(b->p + at, "PVRT", 4)) at += 4;
		if (at + 16 > b->n) return out;
		const size_t size = le32(b->p + at + 4);
		if (strncmp((const char*) b->p + 12 + entry * i + 2, name, 28)) {
			at += 8 + size;
			continue;
		}
		const int format = b->p[at + 8], kind = b->p[at + 9];
		const uint32_t w = le16(b->p + at + 12), h = le16(b->p + at + 14);
		size_t from = at + 16;
		if (kind == 2) {
			from += 6; /* (smaller copies first, from one pixel up) */
			for (size_t k = 1; k < w; k *= 2) from += k * k * 2;
		}
		if (format > 2 || (kind != 1 && kind != 2 && kind != 9) || (kind != 9 && w != h) || w > 1024 || h > 1024 || size > b->n || from < at || from + (size_t) w * h * 2 > b->n) return out;
		if (!(out.px = malloc((size_t) w * h * 4))) return out;
		out.w = (int) w, out.h = (int) h;
		for (uint32_t y = 0; y < h; ++y) {
			for (uint32_t x = 0; x < w; ++x) out.px[y * w + x] = color(le16(b->p + from + 2 * (kind == 9 ? (size_t) y * w + x : twiddled(x, y))), format);
		}
		return out;
	}
	return out;
}

/* ---- the one picture: pieces beside each other, rows under each other */
#define ATLAS 1024 /* its width */
#define ATLAS_H 2176
#define GAP 2 /* (clear between two: one never shows at another's edge) */
typedef struct {
	ChuArt* a;
	int x, y, tall;
	bool ok;
} Shelf;

static uint32_t* place(Shelf* s, ChuPiece id, int w, int h) {
	if (s->x + w + GAP > ATLAS) s->x = 0, s->y += s->tall + GAP, s->tall = 0;
	if (w + GAP > ATLAS || s->y + h > ATLAS_H) {
		fprintf(stderr, "ChuChu Rocket!: no room for its pictures\n");
		s->ok = false;
		return NULL;
	}
	s->a->at[id].x = (short) s->x, s->a->at[id].y = (short) s->y, s->a->at[id].w = (short) w, s->a->at[id].h = (short) h;
	uint32_t* to = s->a->px + s->y * ATLAS + s->x;
	s->x += w + GAP;
	if (h > s->tall) s->tall = h;
	return to;
}
static void copy(uint32_t* to, const Pic* p, int x, int y, int w, int h) {
	for (int i = 0; i < h; ++i) memcpy(to + i * ATLAS, p->px + (y + i) * p->w + x, (size_t) w * 4);
}
/* a part of a named picture as a piece (w 0: all of it) */
static void piece(Shelf* s, ChuPiece id, const Bytes* from, const char* name, int x, int y, int w, int h) {
	Pic p = picture(from, name);
	if (!w) w = p.w, h = p.h;
	if (!p.px || x + w > p.w || y + h > p.h) {
		if (from->p) fprintf(stderr, "ChuChu Rocket!: no picture %s\n", name);
		s->ok = false;
	} else {
		uint32_t* to = place(s, id, w, h);
		if (to) copy(to, &p, x, y, w, h);
	}
	free(p.px);
}

/* ... turned to face the other way */
static void mirrored(Shelf* s, ChuPiece id, const Bytes* from, const char* name) {
	Pic p = picture(from, name);
	uint32_t* to = p.px ? place(s, id, p.w, p.h) : NULL;
	if (!to) s->ok = false;
	for (int y = 0; to && y < p.h; ++y) {
		for (int x = 0; x < p.w; ++x) to[y * ATLAS + x] = p.px[y * p.w + p.w - 1 - x];
	}
	free(p.px);
}
/* A rocket, clear all round. Its two nozzles end flat at the picture's edge,
 * which shows once it's drawn large: they're rounded off, two pixels further */
static void rocket(Shelf* s, ChuPiece id, const Bytes* from, const char* name, int w, bool back) {
	enum { LEFT = CA_ROCKET_LEFT, H = 36 };
	static const float NOZZLE[] = { 10.9f, 23.3f }, HALF[] = { 1.4f, 2.5f }, FULL[] = { 110, 255 }; /* (their middles; half as high as each new column is, and how solid) */
	Pic p = picture(from, name);
	uint32_t* to = p.px && p.w >= w && p.h >= H ? place(s, id, LEFT + w + 1, H + 2) : NULL;
	if (to) {
		const uint32_t color = p.px[H / 2 * p.w + w / 2] & 0xFFFFFF;
		for (int y = 0; y < H + 2; ++y) {
			for (int x = 0; x < LEFT + w + 1; ++x) to[y * ATLAS + x] = color;
		}
		copy(to + ATLAS + LEFT, &p, 0, 0, w, H);
		for (int i = 0; i < 2; ++i) {
			for (int n = 0; n < 2; ++n) {
				for (int y = 0; y < H; ++y) {
					const float in = HALF[i] + 0.5f - (y > NOZZLE[n] ? y - NOZZLE[n] : NOZZLE[n] - y);
					if (in > 0) to[(y + 1) * ATLAS + 1 + i] = (uint32_t) (in < 1 ? in * FULL[i] : FULL[i]) << 24 | color;
				}
			}
		}
		for (int y = 0; back && y < H + 2; ++y) {
			uint32_t* row = to + y * ATLAS;
			for (int x = 0, r = LEFT + w; x < r; ++x, --r) {
				const uint32_t c = row[x];
				row[x] = row[r], row[r] = c;
			}
		}
	} else {
		s->ok = false;
	}
	free(p.px);
}
/* a picture the disc has in two, made one again: drawn as two, a line showed where they meet */
typedef struct { const char* name; int x, y, w, h; } Part;
static void joined(Shelf* s, ChuPiece id, const Bytes* from, Part left, Part right) {
	Pic a = picture(from, left.name), b = picture(from, right.name);
	const bool there = a.px && b.px && left.x + left.w <= a.w && left.y + left.h <= a.h && right.x + right.w <= b.w && right.y + right.h <= b.h;
	uint32_t* to = there ? place(s, id, left.w + right.w, left.h > right.h ? left.h : right.h) : NULL;
	if (to) copy(to, &a, left.x, left.y, left.w, left.h), copy(to + left.w, &b, right.x, right.y, right.w, right.h);
	else s->ok = false;
	free(a.px), free(b.px);
}

/* ---- CCR-18: words the game hasn't got, set from letters it has. A letter is
 * the dark in some columns of a picture, on paper of a color */
typedef struct { const Pic* from; int paper, x0, x1, y0; } Letter; /* (y0: from that line down) */
static int ink_at(const Pic* p, int x, int y, int paper) {
	const uint32_t c = p->px[y * p->w + x];
	const int red = (int) (c & 255);
	return c >> 24 < 128 || red >= paper ? 0 : 255 - red * 255 / paper;
}
static void ink(uint8_t* to, int w, int h, Letter l, int x) {
	for (int y = l.y0; y < h && y < l.from->h; ++y) {
		for (int i = l.x0; i < l.x1; ++i) {
			const int at = x + i - l.x0, v = ink_at(l.from, i, y, l.paper);
			if (at >= 0 && at < w && v > to[y * w + at]) to[y * w + at] = (uint8_t) v;
		}
	}
}

/* the title's line, its white edge drawn again round all of it */
static void tap_start(Shelf* s, const Bytes* from) {
	enum { W = 366, H = 32, EDGE = 3 };
	Pic p = picture(from, "pressstart");
	uint8_t* dark = calloc(W * H, 1);
	uint32_t* to = p.px && p.w >= 262 && p.h == H && dark ? place(s, CA_TAP_START, W, H) : NULL;
	if (to) {
		const Letter T = { &p, 255, 142, 156, 0 }, P = { &p, 255, 4, 18, 0 }, O = { &p, 255, 223, 238, 0 }, R = { &p, 255, 127, 142, 0 };
		/* (the A of START begins under its T's arm) */
		const Letter A = { &p, 255, 113, 126, 0 }, foot = { &p, 255, 110, 113, 12 }, all = { &p, 255, 3, 262, 0 };
		ink(dark, W, H, T, 4), ink(dark, W, H, A, 19), ink(dark, W, H, foot, 16), ink(dark, W, H, P, 34);
		ink(dark, W, H, O, 57), ink(dark, W, H, R, 74), ink(dark, W, H, all, 99);
		for (int y = 0; y < H; ++y) {
			for (int x = 0; x < W; ++x) {
				int edge = 0;
				for (int v = -EDGE; v <= EDGE; ++v) {
					for (int u = -EDGE; u <= EDGE; ++u) {
						if (u * u + v * v > EDGE * EDGE + 1 || y + v < 0 || y + v >= H || x + u < 0 || x + u >= W) continue;
						if (dark[(y + v) * W + x + u] > edge) edge = dark[(y + v) * W + x + u];
					}
				}
				const uint32_t light = 255u - dark[y * W + x];
				to[y * ATLAS + x] = (uint32_t) edge << 24 | light << 16 | light << 8 | light;
			}
		}
	} else {
		s->ok = false;
	}
	free(dark), free(p.px);
}

/* the hint under a list of stages: "Tap or L/R Changes the Mode", "... number" */
static void tap_hint(Shelf* s, ChuPiece id, const Bytes* from, const char* name, int from0, int to0, int from1, int to1, int x, const Pic* mode, const Pic* point, const Pic* once) {
	enum { W = 328, H = 30, ORANGE = 246 };
	Pic p = picture(from, name);
	uint8_t* dark = calloc(W * H, 1);
	uint32_t* to = p.px && p.w >= W && p.h >= H && dark && mode->px && point->px && once->px ? place(s, id, W, H) : NULL;
	if (to) {
		const uint32_t paper = p.px[14 * p.w + 8];
		copy(to, &p, 0, 0, W, H);
		for (int y = 4; y < H - 4; ++y) {
			for (int i = 8; i < W - 8; ++i) to[y * ATLAS + i] = paper;
		}
		ink(dark, W, H, (Letter) { once, 255, 27, 39, 0 }, x), ink(dark, W, H, (Letter) { mode, ORANGE, 104, 115, 0 }, x + 10), ink(dark, W, H, (Letter) { point, ORANGE, 195, 206, 0 }, x + 22);
		ink(dark, W, H, (Letter) { once, 255, 60, 71, 0 }, x + 39), ink(dark, W, H, (Letter) { point, ORANGE, 303, 312, 0 }, x + 50);
		const int icon = x + 64, words = icon + 64;
		for (int y = 3; y < H - 3; ++y) memcpy(to + y * ATLAS + icon, p.px + y * p.w + 16, 60 * 4);
		ink(dark, W, H, (Letter) { &p, ORANGE, from0, to0, 0 }, words), ink(dark, W, H, (Letter) { &p, ORANGE, from1, to1, 0 }, words + to0 - from0 + 7);
		for (int y = 4; y < H - 3; ++y) {
			for (int i = 8; i < W - 6; ++i) {
				const uint32_t v = 255u - dark[y * W + i];
				uint32_t* c = &to[y * ATLAS + i];
				if (v < 255) *c = 0xFF000000u | (*c >> 16 & 255) * v / 255 << 16 | (*c >> 8 & 255) * v / 255 << 8 | (*c & 255) * v / 255;
			}
		}
	} else {
		s->ok = false;
	}
	free(dark), free(p.px);
}
static void tap_hints(Shelf* s, const char* disc, int language) {
	if (!language) return; /* (Japanese has its own words for it all) */
	Bytes a = archive(disc, language, "PUZZLE"), b = archive(disc, language, "BATTLEPOINT"), c = archive(disc, language, "NETBATTLE2");
	Pic mode = picture(&a, "selectsetumei2"), point = picture(&b, "selectsetumei3"), once = picture(&c, "Rocketsetumei0");
	tap_hint(s, CA_TAP_SET, &a, "selectsetumei2", 80, 194, 263, 311, 17, &mode, &point, &once);
	tap_hint(s, CA_TAP_POINTS, &b, "selectsetumei3", 81, 189, 244, 312, 9, &mode, &point, &once);
	free(mode.px), free(point.px), free(once.px);
	free(a.p), free(b.p), free(c.p);
}

/* ---- CCR-19: the words of the game's bars and buttons, in white. A part of a
 * picture, from x, y; where it goes in the word, if that's in two */
typedef struct { const char* name; int paper, x, y, w, h, toX, toY; } Say;
static void say(Shelf* s, ChuPiece id, const Bytes* from, int w, int h, int n, const Say* part) {
	uint32_t* to = NULL;
	for (int i = 0; i < n; ++i) {
		const Say* a = &part[i];
		Pic p = picture(from, a->name);
		if (!p.px || a->x + a->w > p.w || a->y + a->h > p.h || (!to && !(to = place(s, id, w, h)))) {
			s->ok = false;
			free(p.px);
			return;
		}
		for (int y = 0; y < a->h; ++y) {
			for (int x = 0; x < a->w; ++x) {
				/* (the paper isn't all of one color; the navy's ink isn't all black) */
				const int v = ink_at(&p, a->x + x, a->y + y, a->paper), full = v < 45 ? 0 : v > 225 ? 255 : v;
				to[(a->toY + y) * ATLAS + a->toX + x] = (uint32_t) full << 24 | 0xFFFFFFu;
			}
		}
		free(p.px);
	}
}
/* The game's Cancel button with "Pause" on it: a, s and e are its letters, u is
 * its n turned round, P the upper part of its D on the D's own stem */
static void pause_button(Shelf* s, const Bytes* from) {
	enum { X = 20, Y = 33, W = 95, H = 28, TOP = 7 }; /* (TOP: the capitals') */
	Pic dash = picture(from, "pzleft01"), stop = picture(from, "pzleft02");
	uint32_t* to = dash.px && stop.px && dash.w >= 96 && dash.h >= 100 && stop.w >= X + W && stop.h >= Y + H ? place(s, CA_PAUSE, W, H) : NULL;
	if (to) {
		copy(to, &stop, X, Y, W, H);
		for (int y = 6; y < 23; ++y) {
			for (int x = 6; x < W - 6; ++x) to[y * ATLAS + x] = 0xFFFFFFFFu;
		}
		/* (x and y: the letter's place on the button; round: both ways) */
		static const struct { bool dash; short x0, x1, y0, y1, x, y; bool round; } L[] = {
			{ false, 43, 57, 43, 56, 27, 10, false }, { false, 59, 72, 43, 55, 41, 11, true },
			{ true, 69, 82, 87, 100, 55, 10, false }, { false, 85, 99, 43, 56, 68, 10, false },
		};
		for (size_t i = 0; i < sizeof L / sizeof *L; ++i) {
			const Pic* p = L[i].dash ? &dash : &stop;
			const int w = L[i].x1 - L[i].x0, h = L[i].y1 - L[i].y0;
			for (int y = 0; y < h; ++y) {
				for (int x = 0; x < w; ++x) {
					const int u = L[i].round ? w - 1 - x : x, v = L[i].round ? h - 1 - y : y;
					to[(L[i].y + y) * ATLAS + L[i].x + x] = p->px[(L[i].y0 + v) * p->w + L[i].x0 + u];
				}
			}
		}
		static const uint8_t BOWL[] = { 84, 85, 86, 87, 88, 94, 95, 96, 97, 98 };
		for (int y = 0; y < 15; ++y) {
			const bool bowl = y < (int) sizeof BOWL;
			for (int x = 0; x < (bowl ? 13 : 5); ++x) to[(TOP + y) * ATLAS + 15 + x] = dash.px[(bowl ? BOWL[y] : 91) * dash.w + 39 + (x < 6 ? x : x + 3)];
		}
	} else {
		s->ok = false;
	}
	free(dash.px), free(stop.px);
}
/* Puzzle Edit's side panel, which the disc has in two columns, and its bar */
static void editor(Shelf* s, const char* disc, int language) {
	Bytes b = archive(disc, language, "EDITOR1");
	static const struct { short x, y, h; } TOOL[] = { { 27, 184, 28 }, { 27, 218, 28 }, { 155, 0, 19 }, { 155, 28, 28 }, { 155, 62, 28 }, { 155, 95, 28 }, { 155, 129, 28 }, { 155, 162, 28 } };
	for (int i = 0; i < 8; ++i) piece(s, CA_TOOL + i, &b, "pzedit02", TOOL[i].x, TOOL[i].y, 75, TOOL[i].h);
	piece(s, CA_EXIT, &b, "pzedit02", 27, 47, 75, 29);
	piece(s, CA_SAVE_OK, &b, "saveok", 1, 16, 61, 32);
	static const struct { const char* name; short x, y, w, h; } DO[] = {
		{ "pzedit01a", 54, 39, 75, 49 }, { "pzedit01a", 179, 41, 74, 46 }, { "pzedit01a", 47, 169, 70, 46 }, { "pzedit01a", 171, 169, 70, 46 },
		{ "pzedit01b", 54, 41, 75, 46 }, { "pzedit01b", 180, 41, 73, 46 }, { "pzedit01b", 47, 169, 62, 46 },
	};
	for (int i = 0; i < 7; ++i) piece(s, CA_DO_FILE + i, &b, DO[i].name, DO[i].x, DO[i].y, DO[i].w, DO[i].h);
	free(b.p);
}
static void buttons(Shelf* s, const char* disc, int language) {
	if (!language) return; /* (Japanese keeps the game's own) */
	Bytes b = archive(disc, language, "PUZZLEMENU");
	pause_button(s, &b);
	free(b.p);
	b = archive(disc, language, "EDITOR1");
	say(s, CA_SAY_YES, &b, 43, 22, 1, (const Say[]) { { "pzinfo02", 246, 57, 6, 43, 22, 0, 0 } });
	say(s, CA_SAY_NO, &b, 33, 22, 1, (const Say[]) { { "pzinfo02", 246, 63, 35, 33, 22, 0, 0 } });
	say(s, CA_SAY_DONE, &b, 48, 16, 1, (const Say[]) { { "pzinfo03", 246, 57, 48, 48, 16, 0, 0 } });
	say(s, CA_SAY_SYMBOLS, &b, 80, 31, 1, (const Say[]) { { "pzinfo03", 246, 42, 93, 80, 31, 0, 0 } });
	free(b.p);
	b = archive(disc, language, "BATTLE");
	say(s, CA_SAY_PREVIOUS, &b, 86, 24, 1, (const Say[]) { { "playerselect7", 246, 5, 34, 86, 24, 0, 0 } });
	say(s, CA_SAY_START, &b, 51, 24, 1, (const Say[]) { { "playerselect3", 246, 89, 161, 51, 24, 0, 0 } });
	say(s, CA_SAY_START_GAME, &b, 115, 24, 1, (const Say[]) { { "playerselect3", 246, 89, 161, 115, 24, 0, 0 } });
	free(b.p);
	b = archive(disc, language, "OPTION");
	say(s, CA_SAY_ENTER, &b, 50, 24, 1, (const Say[]) { { "newsousa2", 246, 217, 8, 50, 24, 0, 0 } });
	free(b.p);
	b = archive(disc, language, "EDITOR2");
	say(s, CA_SAY_CANCEL, &b, 67, 20, 1, (const Say[]) { { "netsetumei1", 246, 45, 6, 67, 20, 0, 0 } });
	free(b.p);
	b = archive(disc, language, "HELP2");
	say(s, CA_SAY_NEXT, &b, 55, 22, 1, (const Say[]) { { "info", 246, 72, 5, 55, 22, 0, 0 } });
	say(s, CA_SAY_HELP, &b, 123, 22, 1, (const Say[]) { { "info", 246, 332, 5, 123, 22, 0, 0 } });
	free(b.p);
}

/* the arrow, which points up, turned to each way */
static void arrows(Shelf* s, const Bytes* from) {
	Pic p = picture(from, "yp01");
	if (!p.px || p.w != p.h) s->ok = false;
	for (int way = 0; s->ok && way < 4; ++way) {
		uint32_t* to = place(s, CA_ARROW + way, p.w, p.h);
		const int m = p.w - 1;
		for (int y = 0; to && y <= m; ++y) {
			for (int x = 0; x <= m; ++x) {
				/* (down, left, up, right) */
				const int u = way == 0 ? m - x : way == 1 ? m - y : way == 2 ? x : y, v = way == 0 ? m - y : way == 1 ? x : way == 2 ? y : m - x;
				to[y * ATLAS + x] = p.px[v * p.w + u];
			}
		}
	}
	free(p.px);
}

/* the stars: the picture the game wraps round its board, side by side, each
 * turned over another way so that none repeats beside itself */
static void sky(Shelf* s, const Bytes* from) {
	Pic p = picture(from, "sphere_tx");
	enum { W = 480, H = 270 };
	uint32_t* to = p.px ? place(s, CA_SKY, W, H) : NULL;
	if (!to) s->ok = false;
	for (int y = 0; to && y < H; ++y) {
		for (int x = 0; x < W; ++x) {
			const int turn = (x / p.w * 5 + y / p.h * 3) & 7;
			int u = x % p.w, v = y % p.h;
			if (turn & 1) u = p.w - 1 - u;
			if (turn & 2) v = p.h - 1 - v;
			to[y * ATLAS + x] = (turn & 4 && p.w == p.h ? p.px[u * p.w + v] : p.px[v * p.w + u]) | 0xFF000000u;
		}
	}
	free(p.px);
}

ChuArt* chu_art_load(const char* disc, int language) {
	ChuArt* a = calloc(1, sizeof *a);
	if (!a || !(a->px = calloc(ATLAS * ATLAS_H, 4))) {
		free(a);
		return NULL;
	}
	a->w = ATLAS, a->h = ATLAS_H;
	Shelf s = { .a = a, .ok = true };
	char name[16];
	Bytes b = archive(disc, language, "BATTLEMODELS");
	sky(&s, &b);
	free(b.p);
	b = archive(disc, language, "CHALLENGEPAUSE");
	for (int i = 0; i < 5; ++i) snprintf(name, sizeof name, "c%c", 'a' + i), piece(&s, CA_CARD + i, &b, name, 4, 4, 386, 195);
	for (int i = 0; i < 5; ++i) snprintf(name, sizeof name, "odainum%02d", i + 1), piece(&s, CA_CARD_NUMBER + i, &b, name, 0, 0, 0, 0);
	joined(&s, CA_PAUSED, &b, (Part) { "pauseboard0", 0, 0, 256, 192 }, (Part) { "pauseboard1", 0, 0, 128, 192 });
	piece(&s, CA_RESUME, &b, "tudukeru", 0, 0, 0, 0);
	piece(&s, CA_QUIT, &b, "yameru", 0, 0, 0, 0);
	static const char* const SAYS[] = { "fukidasi11", "fukidasi9" }, *const TAIL[] = { "fukidasi12", "fukidasi10" };
	for (int i = 0; i < 2; ++i) piece(&s, CA_SAYS + i, &b, SAYS[i], 0, 0, 0, 0), piece(&s, CA_TAIL_R + i, &b, TAIL[i], 0, 0, 0, 0), mirrored(&s, CA_TAIL_L + i, &b, TAIL[i]);
	piece(&s, CA_CAT, &b, "yellowneko", 0, 0, 0, 0);
	free(b.p);
	b = archive(disc, language, "CHALLENGECLEAR");
	joined(&s, CA_BAND, &b, (Part) { "titleline0", 0, 0, 512, 98 }, (Part) { "titleline1", 0, 0, 128, 98 });
	piece(&s, CA_CHALLENGE_WORD, &b, "challengeclear", 0, 0, 230, 64);
	joined(&s, CA_CHALLENGE_CLEARED, &b, (Part) { "challengeclear", 332, 0, 180, 64 }, (Part) { "fukidasi7", 0, 0, 20, 64 });
	piece(&s, CA_CHALLENGE_FAILED, &b, "challengemiss", 332, 0, 158, 64);
	rocket(&s, CA_ROCKET, &b, "bluerocket", 180, false);
	rocket(&s, CA_ROCKET + 1, &b, "yellowrocket", 176, false);
	rocket(&s, CA_ROCKET + 2, &b, "bluerocket", 180, true);
	piece(&s, CA_TRY_AGAIN, &b, "rocketmoji24", 6, 0, 102, 26);
	piece(&s, CA_STAGE_SELECT, &b, "rocketmoji26", 7, 0, 133, 26);
	static const char* const TIMES[] = { "challengepanel0", "challengepanel2", "challengepanel1" };
	for (int i = 0; i < 3; ++i) piece(&s, CA_TIMES + i, &b, TIMES[i], 0, 0, i == 2 ? 334 : 438, 46);
	free(b.p);
	b = archive(disc, language, "GAMEMENU");
	for (int i = 0; i < 4; ++i) piece(&s, CA_BOX + i, &b, "disp01", i & 1 ? 128 : 0, i & 2 ? 80 : 0, 114, 72);
	piece(&s, CA_TEAM, &b, "disp01", 0, 160, 231, 70);
	piece(&s, CA_TEAM + 1, &b, "disp02", 0, 0, 231, 71);
	free(b.p);
	b = archive(disc, language, "CHALLENGEMENU");
	piece(&s, CA_PLAYER_BOX, &b, "scef", 0, 4, 232, 72);
	piece(&s, CA_COMPUTER_BOX, &b, "scef", 0, 100, 232, 73);
	joined(&s, CA_MICE, &b, (Part) { "scd", 0, 0, 256, 78 }, (Part) { "scd", 0, 96, 64, 78 });
	free(b.p);
	b = archive(disc, language, "PUZZLEMENU");
	piece(&s, CA_STAGE, &b, "stage", 0, 0, 126, 48);
	joined(&s, CA_PANEL, &b, (Part) { "pzright", 0, 0, 256, 74 }, (Part) { "pzright", 0, 96, 208, 74 });
	piece(&s, CA_DASH, &b, "pzleft01", 20, 41, 94, 66);
	piece(&s, CA_CANCEL, &b, "pzleft02", 20, 33, 95, 28);
	free(b.p);
	b = archive(disc, language, "PUZZLECLEAR");
	for (int i = 0; i < 10; ++i) snprintf(name, sizeof name, "new%d", i), piece(&s, CA_DIGIT + i, &b, name, 0, 0, 42, 46);
	static const char* const SET[] = { "normal", "hard", "special", "mania", "original" };
	for (int i = 0; i < 5; ++i) piece(&s, CA_SET + i, &b, SET[i], 0, 0, 144, 28);
	piece(&s, CA_NEXT, &b, "puzzlesetumei0", 0, 0, 168, 64);
	piece(&s, CA_STAGE_WORD, &b, "puzzleclear", 46, 0, 136, 64);
	piece(&s, CA_STAGE_CLEARED, &b, "puzzleclear", 284, 0, 202, 64);
	piece(&s, CA_EXCELLENT, &b, "excellent", 0, 0, 454, 108);
	for (int i = 0; i < 5; ++i) snprintf(name, sizeof name, "new%c", 'a' + i), piece(&s, CA_LETTER + i, &b, name, 0, 0, 44, 46);
	free(b.p);
	b = archive(disc, language, "PLAYERCLEAR");
	for (int i = 0; i < 10; ++i) snprintf(name, sizeof name, "winno%d", i), piece(&s, CA_SCORE + i, &b, name, 0, 0, 26, 32);
	for (int i = 0; i < 4; ++i) snprintf(name, sizeof name, "ranking%02d", i + 1), piece(&s, CA_CROWN + i, &b, name, 0, 7, 64, 54);
	free(b.p);
	b = archive(disc, language, "BATTLE");
	piece(&s, CA_COMPUTER, &b, "cpu", 0, 0, 92, 22);
	free(b.p);
	b = archive(disc, language, "YAJIRUSI");
	arrows(&s, &b);
	tap_start(&s, &b);
	free(b.p);
	tap_hints(&s, disc, language);
	editor(&s, disc, language);
	buttons(&s, disc, language);
	if (s.ok) return a;
	chu_art_free(a);
	return NULL;
}

void chu_art_free(ChuArt* a) {
	if (a) free(a->px);
	free(a);
}
