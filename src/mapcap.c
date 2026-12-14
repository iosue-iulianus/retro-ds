#include "mapcap.h"
#include "profiles.h"
#ifdef __ANDROID__
#include "android.h"
#endif

#include <pthread.h>
#include <sys/resource.h>
#include <sys/syscall.h>
#include <unistd.h>
#include <stdio.h>
#include <stdlib.h>
#include <time.h>
#include <string.h>

struct MapCapture {
	const MapProfile* prof;
	Emu shadow;
	size_t stateSize;
	size_t cropPixels;
	int cx, cy, cw, ch; /* active crop */
	bool tight;
	bool clean; /* map_crop: also erase button-prompt lettering (profile glyphs) */
	int failures; /* consecutive failed captures (guarded by lock) */
	uint32_t tile[16 * 16]; /* empty grid cell used to paint over masks */
	uint32_t pic[SNES_W * SNES_H]; /* the shadow's picture as an SNES screen (snes_pic) */
	bool tileValid;

	/* scratch buffers used by the capture routine (worker thread only) */
	uint32_t* work[MAP_MAX_FRAMES];
	uint32_t* prev;
	int workFrames;
	int workStep;     /* emulated frames between work[] frames */
	volatile bool still; /* "Map Animations: Off": record the whole loop (animCycle) */

	/* async machinery */
	pthread_t thread;
	bool noThread; /* no worker thread (RETRODS_SYNC, or it couldn't start): captures run in mapcap_request */
	pthread_mutex_t lock;
	pthread_cond_t cond;
	bool running;
	bool pending; /* a snapshot is waiting for the worker */
	bool busy;
	volatile bool cancel; /* mapcap_cancel: the capture running is called off */
	void* snapshot;

	uint32_t* published[MAP_MAX_FRAMES];
	int pubFrames;
	int pubStep;
	uint32_t serial;
	const char* lastError;

	/* SM-7's view: asked for (mapcap_set_view), the page the shadow is on
	 * (worker), and what a capture got */
	volatile int wantPage, wantDx, wantDy;
	int curPage;
	int workPage, workDx, workDy, workAskDx, workAskDy;
	int pubPage, pubDx, pubDy, pubAskDx, pubAskDy;
	/* the whole map (touch.bgW): made by stitch(), published with the rest */
	uint32_t *big, *pubBig;
	bool workBigOk, pubBigOk;
	int workBigX, workBigY, pubBigX, pubBigY;
};

static int probe_count(const MapProfile* p) {
	int n = 0;
	while (n < 8 && (p->probes[n].x || p->probes[n].y || p->probes[n].rgb)) {
		++n;
	}
	return n;
}

static bool color_near(uint32_t c, uint32_t rgb, int tol) {
	int r = c & 0xFF, g = (c >> 8) & 0xFF, b = (c >> 16) & 0xFF;
	int er = (rgb >> 16) & 0xFF, eg = (rgb >> 8) & 0xFF, eb = rgb & 0xFF;
	return abs(r - er) <= tol && abs(g - eg) <= tol && abs(b - eb) <= tol;
}

/* The shadow's picture as an SNES screen, SNES_W x SNES_H: a hi-res or
 * interlaced picture halved, a shorter one with black below. Profiles give
 * their probes and crops in these coordinates. */
static const uint32_t* snes_pic(MapCapture* mc, const Emu* s) {
	int sx = s->w > SNES_W ? s->w / SNES_W : 1, sy = s->h > 240 ? 2 : 1;
	for (int y = 0; y < SNES_H; ++y) {
		for (int x = 0; x < SNES_W; ++x) {
			int fx = x * sx, fy = y * sy;
			mc->pic[y * SNES_W + x] = fx < s->w && fy < s->h ? s->fb[fy * s->w + fx] : 0xFF000000u;
		}
	}
	return mc->pic;
}

static bool screen_matches(const MapProfile* p, const uint32_t* fb) {
	int n = probe_count(p);
	int need = p->minProbes ? p->minProbes : n;
	int hit = 0;
	for (int i = 0; i < n; ++i) {
		const Probe* pr = &p->probes[i];
		if (color_near(fb[pr->y * SNES_W + pr->x], pr->rgb, p->tolerance)) {
			++hit;
		}
	}
	if (hit < need) {
		return false;
	}
	if (p->minForeground > 0) {
		int fg = 0;
		for (int y = p->crop_y; y < p->crop_y + p->crop_h && fg < p->minForeground; ++y) {
			for (int x = p->crop_x; x < p->crop_x + p->crop_w; ++x) {
				if (!color_near(fb[y * SNES_W + x], p->bgColor, p->tolerance) && ++fg >= p->minForeground) {
					break;
				}
			}
		}
		if (fg < p->minForeground) {
			return false;
		}
	}
	return true;
}

bool memprobes_match(const MemProbe* list, int n, Emu* e) {
	for (int i = 0; i < n && list[i].addr; ++i) {
		const MemProbe* m = &list[i];
		uint32_t v;
		switch (m->size) {
		case 2: v = emu_read16(e, m->addr); break;
		case 4: v = emu_read32(e, m->addr); break;
		default: v = emu_read8(e, m->addr); break;
		}
		uint32_t mask = m->mask ? m->mask : 0xFFFFFFFF;
		if (m->range ? (v & mask) < m->value || (v & mask) > m->alt
		             : (v & mask) != (m->value & mask) && !(m->hasAlt && (v & mask) == (m->alt & mask))) {
			return false;
		}
	}
	return true;
}

/* The most common grid cell on screen is an empty one. */
static void find_tile(MapCapture* mc, const uint32_t* fb) {
	const MapProfile* p = mc->prof;
	int k = p->gridCell;
	if (k <= 0 || k > 16) return;
	enum { MAXC = 30 * 20 };
	static uint64_t hash[MAXC];
	static int cellX[MAXC], cellY[MAXC];
	int n = 0;
	for (int y = mc->cy + ((p->gridY - mc->cy) % k + k) % k; y + k <= mc->cy + mc->ch && n < MAXC; y += k) {
		for (int x = mc->cx + ((p->gridX - mc->cx) % k + k) % k; x + k <= mc->cx + mc->cw && n < MAXC; x += k) {
			uint64_t h = 1469598103934665603ull;
			for (int j = 0; j < k; ++j) {
				for (int i = 0; i < k; ++i) h = (h ^ fb[(y + j) * SNES_W + x + i]) * 1099511628211ull;
			}
			hash[n] = h;
			cellX[n] = x;
			cellY[n] = y;
			++n;
		}
	}
	int best = -1, bestCount = 0;
	for (int i = 0; i < n; ++i) {
		int c = 0;
		for (int j = 0; j < n; ++j) c += hash[j] == hash[i];
		if (c > bestCount) bestCount = c, best = i;
	}
	if (best < 0 || bestCount < 4) return;
	for (int j = 0; j < k; ++j) {
		for (int i = 0; i < k; ++i) mc->tile[j * k + i] = fb[(cellY[best] + j) * SNES_W + cellX[best] + i];
	}
	mc->tileValid = true;
}

/* Erases button-prompt letters (profile glyphs): pixels of the letter's colours
 * are replaced, outside in, by the most common colour among their already-clean
 * 8 neighbours, so the letter takes on the button face around it. */
#define IMAX(a, b) ((a) > (b) ? (a) : (b))
#define IMIN(a, b) ((a) < (b) ? (a) : (b))

static bool in_grid_glyph(const MapProfile* p, int x, int y) {
	for (int g = 0; g < 10 && p->glyphs[g].w; ++g) {
		if (p->glyphs[g].grid && x >= p->glyphs[g].x && x < p->glyphs[g].x + p->glyphs[g].w &&
		    y >= p->glyphs[g].y && y < p->glyphs[g].y + p->glyphs[g].h) {
			return true;
		}
	}
	return false;
}

/* Rebuilds a patch of the map grid: each pixel becomes the most common value
 * of the same pixel 1-3 cells above and to either side (never below: the
 * prompts sit just above the frame), skipping spots inside any grid rect. */
static void rebuild_grid(MapCapture* mc, uint32_t* out, int x0, int y0, int x1, int y1) {
	const MapProfile* p = mc->prof;
	int k = p->gridCell > 0 ? p->gridCell : 8;
	for (int y = y0; y < y1; ++y) {
		for (int x = x0; x < x1; ++x) {
			uint32_t cands[9];
			int nc = 0;
			static const int dirs[3][2] = { { 0, -1 }, { -1, 0 }, { 1, 0 } };
			for (int d = 0; d < 3; ++d) {
				for (int s = 1; s <= 3; ++s) {
					int u = x + dirs[d][0] * s * k, v = y + dirs[d][1] * s * k;
					if (u < mc->cx || v < mc->cy || u >= mc->cx + mc->cw || v >= mc->cy + mc->ch) continue;
					if (in_grid_glyph(p, u, v)) continue;
					cands[nc++] = out[(v - mc->cy) * mc->cw + (u - mc->cx)];
				}
			}
			if (!nc) continue;
			uint32_t rep = cands[0];
			int bestN = 0;
			for (int i = 0; i < nc; ++i) {
				int n = 0;
				for (int j = 0; j < nc; ++j) n += cands[j] == cands[i];
				if (n > bestN) bestN = n, rep = cands[i];
			}
			out[(y - mc->cy) * mc->cw + (x - mc->cx)] = rep;
		}
	}
}

static bool is_key(const uint32_t* keys, int nk, uint32_t c) {
	for (int i = 0; i < nk; ++i) {
		if ((c & 0xFFFFFF) == keys[i]) return true;
	}
	return false;
}

static void remove_glyphs(MapCapture* mc, uint32_t* out) {
	const MapProfile* p = mc->prof;
	for (int g = 0; g < 10 && p->glyphs[g].w; ++g) {
		/* framebuffer pixels are 0xAABBGGRR */
		uint32_t keys[8];
		int nk = p->glyphs[g].n > 0 ? IMIN(p->glyphs[g].n, 8) : 1;
		for (int i = 0; i < nk; ++i) {
			uint32_t rgb = p->glyphs[g].rgb[i];
			keys[i] = ((rgb >> 16) & 0xFF) | (rgb & 0xFF00) | ((rgb & 0xFF) << 16);
		}
#define IS_KEY(c) is_key(keys, nk, c)
		int x0 = IMAX(p->glyphs[g].x, mc->cx), x1 = IMIN(p->glyphs[g].x + p->glyphs[g].w, mc->cx + mc->cw);
		int y0 = IMAX(p->glyphs[g].y, mc->cy), y1 = IMIN(p->glyphs[g].y + p->glyphs[g].h, mc->cy + mc->ch);
		if (x0 >= x1 || y0 >= y1) continue;
		if (p->glyphs[g].grid) {
			rebuild_grid(mc, out, x0, y0, x1, y1);
			continue;
		}
		if (p->glyphs[g].n < 0) {
			for (int y = y0; y < y1; ++y) {
				for (int x = x0; x < x1; ++x) {
					uint32_t* px = &out[(y - mc->cy) * mc->cw + (x - mc->cx)];
					*px = (*px & 0xFF000000) | keys[0];
				}
			}
			continue;
		}
		if (p->glyphs[g].flat) {
			/* a flat plate: paint the letters in the plate's main colour */
			uint32_t cols[64];
			int counts[64], ncols = 0;
			for (int y = y0; y < y1; ++y) {
				for (int x = x0; x < x1; ++x) {
					uint32_t c = out[(y - mc->cy) * mc->cw + (x - mc->cx)];
					if (IS_KEY(c)) continue;
					int i = 0;
					while (i < ncols && cols[i] != c) ++i;
					if (i == ncols) {
						if (ncols == 64) continue;
						cols[ncols] = c, counts[ncols++] = 0;
					}
					++counts[i];
				}
			}
			if (!ncols) continue;
			int best = 0;
			for (int i = 1; i < ncols; ++i) {
				if (counts[i] > counts[best]) best = i;
			}
			for (int y = y0; y < y1; ++y) {
				for (int x = x0; x < x1; ++x) {
					uint32_t* px = &out[(y - mc->cy) * mc->cw + (x - mc->cx)];
					if (IS_KEY(*px)) *px = cols[best];
				}
			}
			continue;
		}
		bool changed = true;
		for (int pass = 0; pass < 16 && changed; ++pass) {
			changed = false;
			for (int y = y0; y < y1; ++y) {
				for (int x = x0; x < x1; ++x) {
					uint32_t* px = &out[(y - mc->cy) * mc->cw + (x - mc->cx)];
					if (!IS_KEY(*px)) continue;
					uint32_t cands[8];
					int nc = 0;
					for (int dy = -1; dy <= 1; ++dy) {
						for (int dx = -1; dx <= 1; ++dx) {
							int u = x + dx - mc->cx, v = y + dy - mc->cy;
							if ((!dx && !dy) || u < 0 || v < 0 || u >= mc->cw || v >= mc->ch) continue;
							uint32_t c = out[v * mc->cw + u];
							if (!IS_KEY(c)) cands[nc++] = c;
						}
					}
					if (nc < 2) continue; /* deep inside the letter: wait for the next pass */
					uint32_t rep = cands[0];
					int bestN = 0;
					for (int i = 0; i < nc; ++i) {
						int n = 0;
						for (int j = 0; j < nc; ++j) n += cands[j] == cands[i];
						if (n > bestN) bestN = n, rep = cands[i];
					}
					*px = rep;
					changed = true;
				}
			}
		}
	}
}

static uint32_t to_fb(uint32_t rgb) { /* 0xRRGGBB -> framebuffer 0xBBGGRR */
	return ((rgb >> 16) & 0xFF) | (rgb & 0xFF00) | ((rgb & 0xFF) << 16);
}

static void recolor(MapCapture* mc, uint32_t* out) {
	const MapProfile* p = mc->prof;
	for (int r = 0; r < 6 && p->recolor[r].w; ++r) {
		int x0 = IMAX(p->recolor[r].x, mc->cx), x1 = IMIN(p->recolor[r].x + p->recolor[r].w, mc->cx + mc->cw);
		int y0 = IMAX(p->recolor[r].y, mc->cy), y1 = IMIN(p->recolor[r].y + p->recolor[r].h, mc->cy + mc->ch);
		int n = IMIN(p->recolor[r].n, 16);
		for (int y = y0; y < y1; ++y) {
			for (int x = x0; x < x1; ++x) {
				uint32_t* px = &out[(y - mc->cy) * mc->cw + (x - mc->cx)];
				for (int i = 0; i < n; ++i) {
					if ((*px & 0xFFFFFF) == to_fb(p->recolor[r].from[i])) {
						*px = (*px & 0xFF000000) | to_fb(p->recolor[r].to[i]);
						break;
					}
				}
			}
		}
	}
}

/* The profile's paint (SM-7's plates), onto a cropped picture */
static void paint(MapCapture* mc, uint32_t* out) {
	const MapProfile* p = mc->prof;
	for (int i = 0; i < (int) (sizeof p->paint / sizeof p->paint[0]); ++i) {
		const __typeof__(p->paint[0])* pt = &p->paint[i];
		if (pt->page && pt->page != mc->curPage + 1) continue;
		if (pt->fromDx || pt->fromDy) {
			for (int y = pt->y; y < pt->y + pt->h; ++y) {
				for (int x = pt->x; x < pt->x + pt->w; ++x) {
					int sx = x + pt->fromDx, sy = y + pt->fromDy;
					bool in = x >= mc->cx && y >= mc->cy && x < mc->cx + mc->cw && y < mc->cy + mc->ch;
					bool sin = sx >= mc->cx && sy >= mc->cy && sx < mc->cx + mc->cw && sy < mc->cy + mc->ch;
					if (in && sin) out[(y - mc->cy) * mc->cw + (x - mc->cx)] = out[(sy - mc->cy) * mc->cw + (sx - mc->cx)];
				}
			}
			continue;
		}
		if (!pt->filled && !pt->rows[0]) continue;
		for (int y = pt->y; pt->filled && y < pt->y + pt->h; ++y) {
			for (int x = pt->x; x < pt->x + pt->w; ++x) {
				if (x >= mc->cx && y >= mc->cy && x < mc->cx + mc->cw && y < mc->cy + mc->ch) out[(y - mc->cy) * mc->cw + (x - mc->cx)] = to_fb(pt->fill);
			}
		}
		for (int r = 0; r < 8 && pt->rows[r]; ++r) {
			for (int c = 0; pt->rows[r][c]; ++c) {
				int x = pt->x + c, y = pt->y + r;
				char ch = pt->rows[r][c];
				if ((ch != '#' && ch != '.') || x < mc->cx || y < mc->cy || x >= mc->cx + mc->cw || y >= mc->cy + mc->ch) continue;
				out[(y - mc->cy) * mc->cw + (x - mc->cx)] = to_fb(ch == '#' ? pt->ink : pt->fill);
			}
		}
	}
}

static void crop(MapCapture* mc, const uint32_t* fb, uint32_t* out) {
	const MapProfile* p = mc->prof;
	for (int y = 0; y < mc->ch; ++y) {
		memcpy(&out[y * mc->cw], &fb[(mc->cy + y) * SNES_W + mc->cx], mc->cw * sizeof(uint32_t));
	}
	paint(mc, out);
	if (mc->clean && p->glyphs[0].w) remove_glyphs(mc, out);
	if (mc->clean && p->recolor[0].w) recolor(mc, out);
	if (!mc->tight || !p->masks[0].w) return;
	if (!mc->tileValid) find_tile(mc, fb);
	if (!mc->tileValid) return;
	int k = p->gridCell;
	for (int m = 0; m < 8 && p->masks[m].w; ++m) {
		for (int y = p->masks[m].y; y < p->masks[m].y + p->masks[m].h; ++y) {
			for (int x = p->masks[m].x; x < p->masks[m].x + p->masks[m].w; ++x) {
				if (x < mc->cx || y < mc->cy || x >= mc->cx + mc->cw || y >= mc->cy + mc->ch) continue;
				int ty = ((y - p->gridY) % k + k) % k, tx = ((x - p->gridX) % k + k) % k;
				out[(y - mc->cy) * mc->cw + (x - mc->cx)] = mc->tile[ty * k + tx];
			}
		}
	}
}

static int count_diff(const uint32_t* a, const uint32_t* b, size_t n, int limit) {
	int d = 0;
	for (size_t i = 0; i < n; ++i) {
		if (a[i] != b[i] && ++d > limit) {
			break;
		}
	}
	return d;
}

/* the second page (SM-7): the profile's first memory check (the pause
 * screen) with the page's own, and every one of the page's pixels */
static bool page2_up(MapCapture* mc, Emu* s) {
	const MapProfile* p = mc->prof;
	if (!memprobes_match(p->mem, 1, s) || !memprobes_match(p->touch.page2Mem, 2, s)) return false;
	const uint32_t* fb = snes_pic(mc, s);
	for (int i = 0; i < 8 && (p->touch.page2Probes[i].x || p->touch.page2Probes[i].y); ++i) {
		const Probe* pr = &p->touch.page2Probes[i];
		if (!color_near(fb[pr->y * SNES_W + pr->x], pr->rgb, p->tolerance)) return false;
	}
	return true;
}

static bool map_up(MapCapture* mc, Emu* s) {
	if (mc->curPage == 1) return page2_up(mc, s);
	return memprobes_match(mc->prof->mem, 4, s) && screen_matches(mc->prof, snes_pic(mc, s));
}

/* Runs the shadow core from `state`; returns NULL on success or a reason.
 * Fills mc->work[0..workFrames). */

/* Summed brightness of a frame (fast, for comparing fade levels). */
static long frame_luma(const uint32_t* px, size_t n) {
	long sum = 0;
	for (size_t i = 0; i < n; i += 3) sum += (px[i] & 0xFF) + ((px[i] >> 8) & 0xFF) * 2 + ((px[i] >> 16) & 0xFF);
	return sum + 1;
}

/* Waits for the map (or the second page) to hold still again, its last
 * picture in work[0] */
static const char* settle_again(MapCapture* mc, Emu* s) {
	const MapProfile* p = mc->prof;
	size_t n = mc->cropPixels;
	int stable = 0;
	bool havePrev = false;
	for (int f = 0; f < p->settleMax; ++f) {
		emu_frame(s, 0);
		if (!map_up(mc, s)) {
			stable = 0, havePrev = false;
			continue;
		}
		crop(mc, snes_pic(mc, s), mc->work[0]);
		if (havePrev && count_diff(mc->prev, mc->work[0], n, p->maxDiff) <= p->maxDiff) {
			if (++stable >= p->stableFrames) return NULL;
		} else {
			stable = 0;
		}
		memcpy(mc->prev, mc->work[0], n * sizeof(uint32_t));
		havePrev = true;
	}
	return mc->curPage ? "second page never came up" : "scrolled map never settled";
}

static int16_t view_pos(Emu* s, uint32_t addr) {
	return (int16_t) emu_read16(s, addr);
}

/* The whole map (touch.bgW): the hidden copy's view set in turn over its
 * map layer, each view's centre kept (clear of the scroll arrows at the
 * frame's edges), then the view put back where the game had it. Only the
 * hidden copy's RAM is written, never the game being played. */
static void stitch(MapCapture* mc, Emu* s) {
	const MapProfile* p = mc->prof;
	const __typeof__(p->touch)* t = &p->touch;
	int W = t->bgW, H = t->bgH;
	int x0 = view_pos(s, t->scrollX), y0 = view_pos(s, t->scrollY);
	for (int vy = -t->centre.y; vy < H - t->centre.y && !mc->cancel; vy += t->centre.h) {
		for (int vx = -t->centre.x; vx < W - t->centre.x && !mc->cancel; vx += t->centre.w) {
			emu_write16(s, t->scrollX, (uint16_t) vx);
			emu_write16(s, t->scrollY, (uint16_t) vy);
			for (int f = 0; f < 3; ++f) emu_frame(s, 0); /* (the view, then its sprites, drawn) */
			const uint32_t* fb = snes_pic(mc, s);
			for (int y = t->centre.y; y < t->centre.y + t->centre.h; ++y) {
				int by = ((y + vy) % H + H) % H;
				for (int x = t->centre.x; x < t->centre.x + t->centre.w; ++x) {
					mc->big[by * W + ((x + vx) % W + W) % W] = fb[y * SNES_W + x];
				}
			}
		}
	}
	emu_write16(s, t->scrollX, (uint16_t) x0);
	emu_write16(s, t->scrollY, (uint16_t) y0);
	for (int f = 0; f < 3; ++f) emu_frame(s, 0);
	mc->workBigX = ((x0 + t->inner.x) % W + W) % W;
	mc->workBigY = ((y0 + t->inner.y) % H + H) % H;
	mc->workBigOk = !mc->cancel;
}

/* SM-7: with the map up, the view asked for: the second page (its
 * buttons), or the map scrolled (the D-pad held a frame a pixel; the game
 * moves it in steps of 8 and stops at its map's edges) */
static const char* apply_view(MapCapture* mc, Emu* s) {
	const MapProfile* p = mc->prof;
	int page = mc->wantPage, dx = mc->wantDx, dy = mc->wantDy;
	mc->workPage = 0, mc->workDx = mc->workDy = 0, mc->workAskDx = dx, mc->workAskDy = dy;
	if (!p->touch.scrollX) return NULL;
	if (page == 1) {
		for (int i = 0; i < 2 && p->touch.page2[i].frames; ++i) {
			for (int f = 0; f < p->touch.page2[i].frames; ++f) emu_frame(s, p->touch.page2[i].keys);
		}
		mc->curPage = 1;
		mc->workPage = 1;
		return settle_again(mc, s);
	}
	if (p->touch.bgW && mc->big) {
		stitch(mc, s);
		return NULL;
	}
	if (!dx && !dy) return NULL;
	int x0 = view_pos(s, p->touch.scrollX), y0 = view_pos(s, p->touch.scrollY);
	for (int f = 0; f < abs(dx); ++f) emu_frame(s, dx > 0 ? K_RIGHT : K_LEFT);
	if (dx && dy) for (int f = 0; f < 8; ++f) emu_frame(s, 0); /* (the step finished first) */
	for (int f = 0; f < abs(dy); ++f) emu_frame(s, dy > 0 ? K_DOWN : K_UP);
	const char* err = settle_again(mc, s);
	mc->workDx = view_pos(s, p->touch.scrollX) - x0;
	mc->workDy = view_pos(s, p->touch.scrollY) - y0;
	return err;
}

static const char* do_capture_(MapCapture* mc, const void* state);
/* A capture, timed for RETRODS_DEBUG: how long, how many of the shadow
 * core's frames */
static const char* do_capture(MapCapture* mc, const void* state) {
	static int dbg = -1;
	if (dbg < 0) dbg = getenv("RETRODS_DEBUG") != NULL;
	struct timespec t0, t1;
	clock_gettime(CLOCK_MONOTONIC, &t0);
	unsigned long f0 = mc->shadow.frames;
	const char* err = do_capture_(mc, state);
	clock_gettime(CLOCK_MONOTONIC, &t1);
	if (dbg) fprintf(stderr, "capture: %.0f ms, %lu frames%s%s\n", (t1.tv_sec - t0.tv_sec) * 1e3 + (t1.tv_nsec - t0.tv_nsec) / 1e6, mc->shadow.frames - f0,
	                 mc->cancel ? ", called off" : err ? ": " : "", mc->cancel ? "" : err ? err : "");
	return err;
}
static const char* do_capture_(MapCapture* mc, const void* state) {
	const MapProfile* p = mc->prof;
	Emu* s = &mc->shadow;
	size_t n = mc->cropPixels;
	mc->workFrames = 0;
	mc->tileValid = false;
	mc->curPage = 0;
	mc->workBigOk = false;
	if (p->composePages) {
		int n = MAP_MAX_FRAMES, step = 1;
		const char* err = p->composePages(s, state, mc->work, &n, &step, mc->cw, mc->ch);
		mc->workFrames = err ? 0 : n < 1 ? 1 : n > MAP_MAX_FRAMES ? MAP_MAX_FRAMES : n;
		mc->workStep = step < 1 ? 1 : step;
		return err;
	}
	if (p->compose) {
		const char* err = p->compose(s, state, mc->work[0], mc->cw, mc->ch);
		mc->workFrames = err ? 0 : 1;
		mc->workStep = 1;
		return err;
	}
	if (!emu_state_load(s, state)) {
		return "state load failed";
	}
	/* If the screen already passes as "the map" before we press anything,
	 * the probes can't tell it apart from whatever is showing (or the player
	 * has the map open themselves). Either way, don't trust a capture. */
	emu_frame(s, 0);
	if (map_up(mc, s)) {
		return "screen already looks like the map";
	}
	/* (openAlt: the game's other way to the map, from where it's asked for) */
	const MacroStep* open = p->openAlt[0].frames && memprobes_match(p->openAltIf, 2, s) ? p->openAlt : p->open;
	for (int i = 0; i < 8 && open[i].frames; ++i) {
		for (int f = 0; f < open[i].frames; ++f) {
			emu_frame(s, open[i].keys);
		}
	}
	if (p->open2[0].frames) {
		int limit = p->openWithin ? p->openWithin : p->settleMax;
		int g = 0;
		while (g < limit && !memprobes_match(p->mem, 4, s)) emu_frame(s, 0), ++g;
		if (g >= limit) return "map button did nothing";
		if (memprobes_match(p->open2If, 2, s)) {
			for (int f = 0; f < p->open2Delay; ++f) emu_frame(s, 0);
			for (int i = 0; i < 4 && p->open2[i].frames; ++i) {
				for (int f = 0; f < p->open2[i].frames; ++f) emu_frame(s, p->open2[i].keys);
			}
		}
	}
	int stable = 0;
	bool havePrev = false;
	bool everUp = false;
	int f, presses = 1, base = 0;
	for (f = 0; f < p->settleMax; ++f) {
		emu_frame(s, 0);
		if (!everUp && p->openWithin && f - base >= p->openWithin) {
			if (presses < p->openTries) {
				/* ignored for now: press it again */
				for (int i = 0; i < 8 && open[i].frames; ++i) {
					for (int g = 0; g < open[i].frames; ++g) emu_frame(s, open[i].keys);
				}
				++presses, base = f;
				continue;
			}
			return "map button did nothing"; /* quick: no map available here */
		}
		if (!map_up(mc, s)) {
			stable = 0;
			havePrev = false;
			continue;
		}
		everUp = true;
		crop(mc, snes_pic(mc, s), mc->work[0]);
		if (havePrev && count_diff(mc->prev, mc->work[0], n, p->maxDiff) <= p->maxDiff) {
			if (++stable >= p->stableFrames) {
				break;
			}
		} else {
			stable = 0;
		}
		memcpy(mc->prev, mc->work[0], n * sizeof(uint32_t));
		havePrev = true;
	}
	if (f >= p->settleMax) {
		return everUp ? "map screen never settled" : "map screen did not appear";
	}
	const char* verr = apply_view(mc, s);
	if (verr) return verr;
	mc->workFrames = 1;
	int want = p->animFrames > MAP_MAX_FRAMES ? MAP_MAX_FRAMES : p->animFrames;
	int step = p->animStep;
	if (mc->still && p->animCycle > want * step) {
		want = MAP_MAX_FRAMES;
		step = (p->animCycle + want - 1) / want;
	}
	mc->workStep = step;
	bool animated = false;
	for (int i = 1; i < want; ++i) {
		for (int k = 0; k < step; ++k) {
			emu_frame(s, 0);
		}
		if (!map_up(mc, s)) {
			break;
		}
		crop(mc, snes_pic(mc, s), mc->work[i]);
		if (memcmp(mc->work[i], mc->work[0], n * sizeof(uint32_t))) {
			animated = true;
		}
		mc->workFrames = i + 1;
	}
	if (!animated) {
		mc->workFrames = 1;
	}
	/* A fade still in progress isn't animation: drop leading frames whose
	 * brightness differs from the last one by more than 3% of full scale
	 * (a blinking marker changes far less). */
	if (mc->workFrames > 1) {
		long last = frame_luma(mc->work[mc->workFrames - 1], n);
		long full = (long) ((n + 2) / 3) * 1020; /* every sampled pixel white */
		int skip = 0;
		while (skip < mc->workFrames - 1 && labs(frame_luma(mc->work[skip], n) - last) * 100 > full * 3) ++skip;
		if (skip) {
			for (int i = skip; i < mc->workFrames; ++i) memcpy(mc->work[i - skip], mc->work[i], n * sizeof(uint32_t));
			mc->workFrames -= skip;
		}
	}
	return NULL;
}

static void publish(MapCapture* mc, const char* err);

static void* worker(void* arg) {
	MapCapture* mc = arg;
	/* the live game (and its audio) gets the CPU first */
	setpriority(PRIO_PROCESS, (id_t) syscall(SYS_gettid), 10);
#ifdef __ANDROID__
	android_pin_worker_thread("map capture");
#endif
	pthread_mutex_lock(&mc->lock);
	while (mc->running) {
		if (!mc->pending) {
			pthread_cond_wait(&mc->cond, &mc->lock);
			continue;
		}
		mc->pending = false;
		mc->busy = true;
		pthread_mutex_unlock(&mc->lock);

		const char* err = do_capture(mc, mc->snapshot);

		pthread_mutex_lock(&mc->lock);
		/* (called off: a newer one's wanted; neither a result nor a failure) */
		if (!mc->cancel) publish(mc, err);
		mc->cancel = false;
		mc->busy = false;
	}
	pthread_mutex_unlock(&mc->lock);
	return NULL;
}

/* A capture's result, for mapcap_poll (lock held). */
static void publish(MapCapture* mc, const char* err) {
	size_t n = mc->cropPixels;
	mc->lastError = err;
	mc->failures = err ? mc->failures + 1 : 0;
	if (err) return;
	for (int i = 0; i < mc->workFrames; ++i) {
		memcpy(mc->published[i], mc->work[i], n * sizeof(uint32_t));
	}
	mc->pubFrames = mc->workFrames;
	mc->pubStep = mc->workStep;
	mc->pubPage = mc->workPage, mc->pubDx = mc->workDx, mc->pubDy = mc->workDy;
	mc->pubAskDx = mc->workAskDx, mc->pubAskDy = mc->workAskDy;
	mc->pubBigOk = mc->workBigOk;
	if (mc->workBigOk) {
		memcpy(mc->pubBig, mc->big, (size_t) mc->prof->touch.bgW * mc->prof->touch.bgH * sizeof(uint32_t));
		mc->pubBigX = mc->workBigX, mc->pubBigY = mc->workBigY;
	}
	++mc->serial;
}

MapCapture* mapcap_create(const char* romPath, const char* gameCode, bool tight) {
	const MapProfile* p = profile_find(gameCode);
	if (!p || p->logoOnly) {
		return NULL;
	}
	MapCapture* mc = calloc(1, sizeof(*mc));
	mc->prof = p;
	if (!emu_open(&mc->shadow, romPath, NULL, false)) {
		free(mc);
		return NULL;
	}
	mc->shadow.cancel = &mc->cancel;
	mc->stateSize = emu_state_size(&mc->shadow);
	mc->snapshot = malloc(mc->stateSize);
	mc->tight = tight && p->tight_w > 0;
	mc->clean = tight;
	if (mc->tight) {
		mc->cx = p->tight_x, mc->cy = p->tight_y, mc->cw = p->tight_w, mc->ch = p->tight_h;
	} else {
		mc->cx = p->crop_x, mc->cy = p->crop_y, mc->cw = p->crop_w, mc->ch = p->crop_h;
	}
	mc->cropPixels = (size_t) mc->cw * mc->ch;
	for (int i = 0; i < MAP_MAX_FRAMES; ++i) {
		mc->work[i] = calloc(mc->cropPixels, sizeof(uint32_t));
		mc->published[i] = calloc(mc->cropPixels, sizeof(uint32_t));
	}
	mc->prev = calloc(mc->cropPixels, sizeof(uint32_t));
	if (p->touch.bgW > 0 && p->touch.bgH > 0) {
		mc->big = calloc((size_t) p->touch.bgW * p->touch.bgH, sizeof(uint32_t));
		mc->pubBig = calloc((size_t) p->touch.bgW * p->touch.bgH, sizeof(uint32_t));
		if (!mc->big || !mc->pubBig) free(mc->big), free(mc->pubBig), mc->big = mc->pubBig = NULL;
	}
	pthread_mutex_init(&mc->lock, NULL);
	pthread_cond_init(&mc->cond, NULL);
	return mc;
}

/* RETRODS_SYNC=1 (regression tests): captures run in mapcap_request, the
 * game waiting for them, so every run gives the same
 * pictures at the same frames. */
static void start_thread(MapCapture* mc) {
	static int sync = -1;
	if (sync < 0) sync = getenv("RETRODS_SYNC") && atoi(getenv("RETRODS_SYNC"));
	if (sync) mc->noThread = true;
	if (!mc->running && !mc->noThread) {
		mc->running = true;
		if (pthread_create(&mc->thread, NULL, worker, mc) != 0) mc->running = false, mc->noThread = true;
	}
}

void mapcap_destroy(MapCapture* mc) {
	if (!mc) {
		return;
	}
	if (mc->running) {
		pthread_mutex_lock(&mc->lock);
		mc->running = false;
		mc->cancel = true; /* (a capture under way is called off: closing doesn't wait for it) */
		pthread_cond_signal(&mc->cond);
		pthread_mutex_unlock(&mc->lock);
		pthread_join(mc->thread, NULL);
	}
	emu_close(&mc->shadow);
	for (int i = 0; i < MAP_MAX_FRAMES; ++i) {
		free(mc->work[i]);
		free(mc->published[i]);
	}
	free(mc->prev);
	free(mc->big);
	free(mc->pubBig);
	free(mc->snapshot);
	pthread_mutex_destroy(&mc->lock);
	pthread_cond_destroy(&mc->cond);
	free(mc);
}

const char* mapcap_title(MapCapture* mc) {
	return mc->prof->title;
}

void mapcap_size(MapCapture* mc, int* w, int* h) {
	*w = mc->cw;
	*h = mc->ch;
}

MapResult mapcap_capture_sync(MapCapture* mc, Emu* live) {
	MapResult r;
	memset(&r, 0, sizeof(r));
	if (!emu_state_save(live, mc->snapshot)) {
		r.why = "state save failed";
		return r;
	}
	r.why = do_capture(mc, mc->snapshot);
	r.ok = !r.why;
	r.w = mc->cw;
	r.h = mc->ch;
	r.nFrames = mc->workFrames;
	r.frameStep = mc->workStep;
	for (int i = 0; i < MAP_MAX_FRAMES; ++i) {
		r.frames[i] = mc->work[i];
	}
	r.pixels = r.frames[0];
	r.page = mc->workPage, r.dx = mc->workDx, r.dy = mc->workDy, r.askedDx = mc->workAskDx, r.askedDy = mc->workAskDy;
	r.bigOk = mc->workBigOk, r.big = mc->big, r.bigW = mc->prof->touch.bgW, r.bigH = mc->prof->touch.bgH;
	r.bigX = mc->workBigX, r.bigY = mc->workBigY;
	return r;
}

bool mapcap_request(MapCapture* mc, Emu* live, uint32_t nextKeys) {
	start_thread(mc);
	if (mc->noThread) {
		/* no threads: the capture now, the game waiting for it */
		if (!emu_state_save_live(live, nextKeys, mc->snapshot)) return false;
		publish(mc, do_capture(mc, mc->snapshot));
		return true;
	}
	pthread_mutex_lock(&mc->lock);
	if (mc->busy || mc->pending) {
		pthread_mutex_unlock(&mc->lock);
		return false;
	}
	/* The worker only reads the snapshot after `pending` is set. */
	bool ok = emu_state_save_live(live, nextKeys, mc->snapshot);
	if (ok) {
		mc->pending = true;
		pthread_cond_signal(&mc->cond);
	}
	pthread_mutex_unlock(&mc->lock);
	return ok;
}

void mapcap_set_view(MapCapture* mc, int page, int dx, int dy) {
	mc->wantPage = page, mc->wantDx = dx, mc->wantDy = dy;
}

void mapcap_set_still(MapCapture* mc, bool still) {
	mc->still = still;
}

const MapProfile* mapcap_profile(MapCapture* mc) {
	return mc->prof;
}

void mapcap_cancel(MapCapture* mc) {
	pthread_mutex_lock(&mc->lock);
	if (mc->busy) mc->cancel = true;
	pthread_mutex_unlock(&mc->lock);
}

bool mapcap_busy(MapCapture* mc) {
	pthread_mutex_lock(&mc->lock);
	bool b = mc->busy || mc->pending;
	pthread_mutex_unlock(&mc->lock);
	return b;
}

bool mapcap_poll(MapCapture* mc, uint32_t lastSerial, MapResult* out) {
	size_t n = mc->cropPixels;
	pthread_mutex_lock(&mc->lock);
	bool fresh = mc->serial != lastSerial && mc->serial != 0;
	if (fresh) {
		out->ok = true;
		out->why = NULL;
		out->w = mc->cw;
		out->h = mc->ch;
		out->nFrames = mc->pubFrames;
		out->frameStep = mc->pubStep;
		for (int i = 0; i < MAP_MAX_FRAMES; ++i) {
			if (!out->frames[i]) {
				out->frames[i] = malloc(n * sizeof(uint32_t));
			}
			if (i < mc->pubFrames) {
				memcpy(out->frames[i], mc->published[i], n * sizeof(uint32_t));
			}
		}
		out->pixels = out->frames[0];
		out->serial = mc->serial;
		out->page = mc->pubPage, out->dx = mc->pubDx, out->dy = mc->pubDy;
		out->askedDx = mc->pubAskDx, out->askedDy = mc->pubAskDy;
		out->bigOk = mc->pubBigOk;
		if (mc->pubBigOk) {
			size_t bn = (size_t) mc->prof->touch.bgW * mc->prof->touch.bgH;
			if (!out->big) out->big = malloc(bn * sizeof(uint32_t));
			if (out->big) memcpy(out->big, mc->pubBig, bn * sizeof(uint32_t));
			else out->bigOk = false;
			out->bigW = mc->prof->touch.bgW, out->bigH = mc->prof->touch.bgH;
			out->bigX = mc->pubBigX, out->bigY = mc->pubBigY;
		}
	}
	pthread_mutex_unlock(&mc->lock);
	return fresh;
}

int mapcap_failures(MapCapture* mc, const char** why) {
	pthread_mutex_lock(&mc->lock);
	int f = mc->failures;
	if (why) *why = mc->lastError;
	pthread_mutex_unlock(&mc->lock);
	return f;
}

bool mapcap_in_menu(MapCapture* mc, Emu* live) {
	return mc->prof->menu[0].addr && memprobes_match(mc->prof->menu, 2, live);
}

bool mapcap_live_ok(MapCapture* mc, Emu* live) {
	return memprobes_match(mc->prof->live, 4, live);
}

uint32_t mapcap_room_key(MapCapture* mc, Emu* live) {
	uint32_t key = 2166136261u;
	bool any = false;
	for (int i = 0; i < 4 && mc->prof->room[i].addr; ++i) {
		const MemProbe* m = &mc->prof->room[i];
		uint32_t v = m->size == 4 ? emu_read32(live, m->addr) : m->size == 2 ? emu_read16(live, m->addr) : emu_read8(live, m->addr);
		if (m->mask) {
			v &= m->mask;
		}
		key = (key ^ v) * 16777619u;
		any = true;
	}
	return any ? key : 0;
}
