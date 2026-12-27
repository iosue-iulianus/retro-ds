/* Pictures out of Donkey Kong Country 2's and 3's cartridges (dkcart.h). */
#include "dkcart.h"

#include <stdlib.h>
#include <string.h>

const uint8_t* art_at(const DkcArt* a, uint32_t cpu) {
	return a->rom + (cpu & (ART_ROM_SIZE - 1));
}
int art_u16(const uint8_t* p) {
	return p[0] | p[1] << 8;
}
int art_word(const DkcArt* a, uint32_t cpu) {
	return art_u16(art_at(a, cpu));
}

/* ---- packed data: half-bytes, the high one first, after a header of 39
 * bytes with what's put down most often. Into out, n at most; how many */
typedef struct {
	const uint8_t *p, *end;
	bool low;
} Stream;
static int nibble(Stream* s) {
	if (s->p >= s->end) return 0; /* (0, 0: the end) */
	int v = s->low ? *s->p++ & 15 : *s->p >> 4;
	s->low = !s->low;
	return v;
}
static int byte(Stream* s) {
	int v = nibble(s) << 4;
	return v | nibble(s);
}
size_t art_unpack(const DkcArt* a, uint32_t cpu, uint8_t* out, size_t n) {
	const uint8_t* h = art_at(a, cpu);
	Stream s = { h + 0x27, a->rom + ART_ROM_SIZE, false };
	size_t o = 0;
	while (o < n && s.p < s.end) {
		int op = nibble(&s), len = 1, k;
		size_t back = 0;
		switch (op) {
		case 0:
			if (!(k = nibble(&s))) return o;
			while (k-- && o < n) out[o++] = (uint8_t) byte(&s);
			continue;
		case 1: out[o++] = (uint8_t) byte(&s); continue;
		case 2:
			for (k = 0; k < 2 && o < n; ++k) out[o++] = (uint8_t) byte(&s);
			continue;
		case 3:
		case 4:
		case 5:
			len = nibble(&s) + 3;
			k = op == 3 ? byte(&s) : h[op - 3];
			while (len-- && o < n) out[o++] = (uint8_t) k;
			continue;
		case 6:
		case 15: /* two bytes of the header */
			k = op == 6 ? 5 : 7 + nibble(&s) * 2;
			for (len = 0; len < 2 && o < n; ++len) out[o++] = h[k + len];
			continue;
		case 7: out[o++] = h[3]; continue;
		case 8: out[o++] = h[4]; continue;
		/* what's already out, from `back` bytes ago */
		case 9: back = (size_t) nibble(&s) + 2, len = 2; break;
		case 10: len = nibble(&s) + 3, back = (size_t) (byte(&s) + len); break;
		case 11:
			len = nibble(&s) + 3, k = byte(&s) << 4;
			back = (size_t) ((k | nibble(&s)) + 0x103);
			break;
		case 12:
			len = nibble(&s) + 3, k = byte(&s) << 8;
			back = (size_t) (k | byte(&s));
			break;
		case 13: back = 1; break;
		case 14: back = 2, len = 2; break;
		}
		if (!back || back > o) return 0;
		for (; len-- && o < n; ++o) out[o] = out[o - back];
	}
	return o;
}

/* ---- pictures */
uint32_t art_colour(int c) {
	int r = c & 31, g = c >> 5 & 31, b = c >> 10 & 31;
	r = r << 3 | r >> 2, g = g << 3 | g >> 2, b = b << 3 | b >> 2;
	return 0xFF000000u | (uint32_t) b << 16 | (uint32_t) g << 8 | (uint32_t) r;
}
/* a colour's grey, for what isn't collected (DKC2-2) */
uint32_t art_grey(uint32_t c, int percent) {
	if (!(c >> 24)) return 0;
	int m = ((int) (c & 255) + (int) (c >> 8 & 255) + (int) (c >> 16 & 255)) * percent / 300 + 20;
	return 0xFF000000u | (uint32_t) m << 16 | (uint32_t) m << 8 | (uint32_t) m;
}
/* a colour so much of itself */
uint32_t art_shade(uint32_t c, int percent) {
	uint32_t o = c & 0xFF000000u;
	for (int i = 0; i < 24; i += 8) {
		uint32_t v = (c >> i & 255) * (uint32_t) percent / 100;
		o |= (v > 255 ? 255 : v) << i;
	}
	return o;
}
/* a tile's pixel, four bits, planar as the console has it */
int art_texel(const uint8_t* t, int x, int y) {
	int s = 7 - x;
	return (t[y * 2] >> s & 1) | (t[y * 2 + 1] >> s & 1) << 1 | (t[16 + y * 2] >> s & 1) << 2 | (t[17 + y * 2] >> s & 1) << 3;
}
/* a place for a picture of w x h, a pixel clear round it */
ArtPic art_room(DkcArt* a, int w, int h) {
	if (a->penX + w + 1 > a->w) a->penX = 0, a->penY += a->penH + 1, a->penH = 0;
	ArtPic p = { a->penX, a->penY, w, h, 0, 0 };
	if (p.y + h > a->h) return (ArtPic) { 0 };
	a->penX += w + 1;
	if (h > a->penH) a->penH = h;
	return p;
}
uint32_t* art_px(DkcArt* a, ArtPic p, int x, int y) {
	return &a->atlas[(p.y + y) * a->w + p.x + x];
}
void art_tile(DkcArt* a, ArtPic p, int x, int y, const uint8_t* t, const uint32_t* pal) {
	for (int j = 0; j < 8; ++j)
		for (int i = 0; i < 8; ++i) {
			int v = art_texel(t, i, j);
			if (v && x + i < p.w && y + j < p.h) *art_px(a, p, x + i, y + j) = pal[v];
		}
}
ArtPic art_greyed(DkcArt* a, ArtPic p, int percent) {
	ArtPic q = art_room(a, p.w, p.h);
	q.dx = p.dx, q.dy = p.dy;
	for (int y = 0; y < q.h; ++y)
		for (int x = 0; x < q.w; ++x) *art_px(a, q, x, y) = art_grey(*art_px(a, p, x, y), percent);
	return q;
}
void art_palette(const DkcArt* a, uint32_t cpu, uint32_t pal[16]) { /* 15 colours, from 1 */
	pal[0] = 0;
	for (int i = 1; i < 16; ++i) pal[i] = art_colour(art_word(a, cpu + (uint32_t) (i - 1) * 2));
}
/* w x h tiles whose rows are `row` bytes apart */
ArtPic art_block(DkcArt* a, const uint8_t* t, int w, int h, int row, const uint32_t* pal) {
	ArtPic p = art_room(a, w * 8, h * 8);
	for (int y = 0; y < h; ++y)
		for (int x = 0; x < w; ++x) art_tile(a, p, x * 8, y * 8, t + y * row + x * 32, pal);
	return p;
}
/* only what's drawn of a picture (it keeps its place in the atlas) */
ArtPic art_trimmed(DkcArt* a, ArtPic p) {
	int x0 = p.w, y0 = p.h, x1 = -1, y1 = -1;
	for (int y = 0; y < p.h; ++y)
		for (int x = 0; x < p.w; ++x) {
			if (!(*art_px(a, p, x, y) >> 24)) continue;
			if (x < x0) x0 = x;
			if (x > x1) x1 = x;
			if (y < y0) y0 = y;
			if (y > y1) y1 = y;
		}
	return x1 < 0 ? (ArtPic) { 0 } : (ArtPic) { p.x + x0, p.y + y0, x1 - x0 + 1, y1 - y0 + 1, 0, 0 };
}

/* a pose, cut to its own size. Its
 * header: how many 16 x 16 pieces, how many 8 x 8 and their first tile, how
 * many more and theirs, how many tiles follow, where the rest of them go and
 * how many; then each piece's x and y (from 128, 128), then the tiles. */
ArtPic art_pose(DkcArt* a, int number, const uint32_t* pal) {
	const uint8_t* e = art_at(a, a->poses + (uint32_t) number);
	const uint8_t* p = art_at(a, (uint32_t) (art_u16(e) | e[2] << 16));
	if (p - a->rom > ART_ROM_SIZE - 0x1000) return (ArtPic) { 0 };
	int n[3] = { p[0], p[1], p[3] }, first[3] = { 0, p[2], p[4] }, count = p[5], from = p[6], more = p[7];
	int all = n[0] + n[1] + n[2];
	const uint8_t *xy = p + 8, *tiles = xy + all * 2;
	if (!all || (size_t) (tiles - a->rom) + (size_t) (count + more) * 32 > ART_ROM_SIZE) return (ArtPic) { 0 };
	static uint32_t big[256 * 256];
	memset(big, 0, sizeof big);
	int x0 = 256, y0 = 256, x1 = -1, y1 = -1;
	/* (the console draws the first piece over the rest) */
	for (int i = all - 1; i >= 0; --i) {
		int group = i < n[0] ? 0 : i < n[0] + n[1] ? 1 : 2, k = i - (group ? n[0] : 0) - (group == 2 ? n[1] : 0);
		int size = group ? 1 : 2, t = group ? first[group] + k : k / 8 * 32 + k % 8 * 2;
		for (int j = 0; j < size * size; ++j) {
			int q = t + j % 2 + j / 2 * 16, at_ = q < count ? q : q >= from && q < from + more ? count + q - from : -1;
			if (at_ < 0) continue;
			for (int y = 0; y < 8; ++y)
				for (int x = 0; x < 8; ++x) {
					int v = art_texel(tiles + at_ * 32, x, y), X = xy[i * 2] + j % 2 * 8 + x, Y = xy[i * 2 + 1] + j / 2 * 8 + y;
					if (!v || X > 255 || Y > 255) continue;
					big[Y * 256 + X] = pal[v];
					if (X < x0) x0 = X;
					if (X > x1) x1 = X;
					if (Y < y0) y0 = Y;
					if (Y > y1) y1 = Y;
				}
		}
	}
	if (x1 < x0) return (ArtPic) { 0 };
	ArtPic q = art_room(a, x1 - x0 + 1, y1 - y0 + 1);
	q.dx = x0, q.dy = y0;
	for (int y = 0; y < q.h; ++y) memcpy(art_px(a, q, 0, y), &big[(y0 + y) * 256 + x0], (size_t) q.w * 4);
	return q;
}
/* a coin's eight poses, and the one facing us in grey */
bool art_coin(DkcArt* a, ArtCoin* c, int number, int step, int face, const uint32_t* pal) {
	for (int i = 0; i < 8; ++i) {
		c->turn[i] = art_pose(a, number + i * step, pal);
		if (!c->turn[i].w) return false;
	}
	ArtPic f = c->turn[face];
	c->w = f.w, c->h = f.h;
	for (int i = 0; i < 8; ++i) c->turn[i].dx -= f.dx + f.w / 2, c->turn[i].dy -= f.dy + f.h / 2;
	c->grey = art_greyed(a, c->turn[face], 38);
	return c->grey.w > 0;
}

void art_screen(const uint8_t* tiles, const uint8_t* table, int n, const uint8_t* colours, int percent, bool over, int x, int y, uint32_t* out, int pitch) {
	for (int i = 0; i < n; ++i) {
		int e = art_u16(table + i * 2), pl = (e >> 10 & 7) * 16;
		const uint8_t* one = tiles + (e & 1023) * 32;
		for (int j = 0; j < 8; ++j)
			for (int k = 0; k < 8; ++k) {
				int v = art_texel(one, e & 0x4000 ? 7 - k : k, e & 0x8000 ? 7 - j : j);
				int X = x + i % 32 * 8 + k, Y = y + i / 32 * 8 + j;
				if ((over && !v) || X < 0 || X > 255 || Y < 0 || Y > 223) continue;
				out[Y * pitch + X] = art_shade(art_colour(art_u16(colours + (v ? pl + v : 0) * 2)), percent);
			}
	}
}
