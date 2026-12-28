/* RetroDX's launch animation (#130): see retrodx_launch.h. The timings and
 * the way each stroke is sprayed are the mockup's (ui-mockups/retrodx-launch/
 * make.py); the strokes, their paths and the paint are baked by
 * tools/make_retrodx_launch.py. */
#include "retrodx_launch.h"

#include "brand.h"
#include "retrodx_launch_data.h"
#include "consoles.h"
#include "ui.h"
#include "wipe.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

SDL_Surface* image_load_mem(const unsigned char* data, size_t size); /* image.c */

/* ---- timing (s, from the list's frame kept) */
#define T_FADE0 0.20  /* the list's top screen to black */
#define T_FADE1 0.50
#define T_GLIDE0 0.50 /* the logo to the middle */
#define T_GLIDE1 0.90
#define T_APPEAR0 0.30 /* the logo Off: it comes in, in its place */
#define T_APPEAR1 0.70
#define T_PAINT 0.96  /* the first stroke */
#define T_BETA_GAP 0.04
#define T_END 3.20
/* each stroke's time and the pause after it, in the order sprayed (rdxSegs) */
static const float strokeTime[RDX_STROKES][2] = {
	{ 0.30f, 0.05f },                     /* the underline, left to right */
	{ 0.14f, 0.03f }, { 0.14f, 0.05f },   /* the X over the boxes: \ then / */
	{ 0.09f, 0.02f }, { 0.16f, 0.04f },   /* DX's D: its stem, its bowl */
	{ 0.10f, 0.02f }, { 0.10f, 0.10f },   /* DX's X: \ then / */
	{ 0.035f, 0 }, { 0.06f, 0 },          /* beta: b's stem and bowl */
	{ 0.06f, 0 },                         /* e */
	{ 0.035f, 0 }, { 0.03f, 0 },          /* t's stem and bar */
	{ 0.055f, 0 }, { 0.03f, 0 },          /* a's bowl and stem */
};
#define SOFT 26.f   /* a stroke's leading edge: soft over this many px along it */
#define DRIP_EDGE 4.f
#define TILE 128

static bool on;       /* from rdx_launch_start to rdx_launch_stop */
static bool snapDue, held;
static Uint64 t0;
static double tPainted; /* the paint's end (the last stroke's or drip's) */
static float segT[RDX_SEGS][2]; /* each segment's start and end */
static Config* cfg;
static int top = 0;   /* the screen it plays on */
static SDL_Texture* snap[2][2];
static int snapW[2], snapH[2];
static int fromScr = -1, fromConsole;
static SDL_Rect fromList; /* (RetroDS's logo's place on the list; RetroDX's there is wider, RetroDS's inside it smaller) */
static SDL_Rect fromRect; /* where the list drew the logo (fromScr < 0: not drawn) */
static bool reportedPaint, reportedEnd;
static double loadMs; /* (the art's decoding, logged: it's at the press) */
/* frame times while it plays (the log's "frames:" line, as the band's: device runs) */
static Uint64 fsLast;
static int fsN, fsLate, fsTiles;
static double fsSum, fsWorst;

/* the art, decoded at each start and freed at its end (about 11 MB) */
static bool loaded;
static int pw, ph;          /* the paint's crop */
static Uint32* paintPx;     /* its colour, alpha (RGBA32) */
static Uint8* segOf;        /* each pixel's segment, 1-based (0 none) */
static Uint16* distOf;      /* how far along it: (value / 4) - RDX_D_OFF px */
static int tilesX, tilesY;
typedef struct {
	SDL_Texture* tex[2];
	Uint64 segs[1];         /* which segments are in it (bit per segment, up to 64) */
	float drawnAt;          /* when its pixels were last worked out (-1 never) */
	bool any;
} Tile;
static Tile* tiles;
static Uint32* tileBuf;
/* the logo at its full size and halves of it (drawn from the one just bigger) */
#define MIPS 5
static SDL_Texture* logoTex[MIPS][2];
static int logoW[MIPS], logoH[MIPS];
static SDL_Texture* hazeTex[2];
static SDL_Texture* fleckTex[2];
static int hazeW, hazeH, fleckW, fleckH;

static float clamp01(float t) {
	return t < 0 ? 0 : t > 1 ? 1 : t;
}
static float smoother(float t) { /* the mockup's ease: smooth in and out */
	t = clamp01(t);
	return t * t * t * (t * (6 * t - 15) + 10);
}
static float ease_out(float t) {
	t = clamp01(t);
	return 1 - (1 - t) * (1 - t) * (1 - t);
}
static float prog(double t, double a, double b) {
	return clamp01((float) ((t - a) / (b - a)));
}
static float lerpf(float a, float b, float k) {
	return a + (b - a) * k;
}
static double now_s(void) {
	return (double) (ui_clock() - t0) / (double) SDL_GetPerformanceFrequency();
}

/* ---- the art */
static SDL_Surface* halve(SDL_Surface* s) {
	int w = SDL_max(1, s->w / 2), h = SDL_max(1, s->h / 2);
	SDL_Surface* d = SDL_CreateRGBSurfaceWithFormat(0, w, h, 32, SDL_PIXELFORMAT_RGBA32);
	if (!d) return NULL;
	for (int y = 0; y < h; ++y) {
		const Uint8* a = (const Uint8*) s->pixels + (size_t) (2 * y) * s->pitch;
		const Uint8* b = a + (2 * y + 1 < s->h ? s->pitch : 0);
		Uint8* o = (Uint8*) d->pixels + (size_t) y * d->pitch;
		for (int x = 0; x < w; ++x) {
			int x1 = 2 * x + 1 < s->w ? 4 : 0;
			const Uint8 *p0 = a + 8 * x, *p1 = p0 + x1, *p2 = b + 8 * x, *p3 = p2 + x1;
			/* (premultiplied while averaging, so clear pixels add no colour) */
			int al = p0[3] + p1[3] + p2[3] + p3[3];
			for (int c = 0; c < 3; ++c)
				o[4 * x + c] = al ? (Uint8) ((p0[c] * p0[3] + p1[c] * p1[3] + p2[c] * p2[3] + p3[c] * p3[3] + al / 2) / al) : 0;
			o[4 * x + 3] = (Uint8) ((al + 2) / 4);
		}
	}
	return d;
}

/* a soft disc (haze) or a small hard one (a fleck of mist), in the paint's green */
static SDL_Surface* disc(int size, float hard) {
	SDL_Surface* s = SDL_CreateRGBSurfaceWithFormat(0, size, size, 32, SDL_PIXELFORMAT_RGBA32);
	if (!s) return NULL;
	float c = (size - 1) / 2.f;
	for (int y = 0; y < size; ++y) {
		Uint8* p = (Uint8*) s->pixels + (size_t) y * s->pitch;
		for (int x = 0; x < size; ++x, p += 4) {
			float r = hypotf(x - c, y - c) / (size / 2.f);
			float a = hard > 0 ? clamp01((1 - r) * hard) : expf(-r * r * 4.5f) * clamp01((1 - r) * 4);
			p[0] = rdxGreen[0], p[1] = rdxGreen[1], p[2] = rdxGreen[2], p[3] = (Uint8) (a * 255 + 0.5f);
		}
	}
	return s;
}

static void unload(void);
static bool load(void) {
	if (loaded) return true;
	SDL_Surface* paint = image_load_mem(rdxPaint.png, rdxPaint.size);
	SDL_Surface* map = image_load_mem(rdxMap.png, rdxMap.size);
	bool ok = paint && map && paint->w == rdxPaint.w && paint->h == rdxPaint.h && map->w == paint->w && map->h == paint->h;
	if (ok) {
		pw = paint->w, ph = paint->h;
		paintPx = malloc((size_t) pw * ph * 4);
		segOf = malloc((size_t) pw * ph);
		distOf = malloc((size_t) pw * ph * sizeof(Uint16));
		ok = paintPx && segOf && distOf;
	}
	if (ok) {
		for (int y = 0; y < ph; ++y) {
			memcpy(paintPx + (size_t) y * pw, (Uint8*) paint->pixels + (size_t) y * paint->pitch, (size_t) pw * 4);
			const Uint8* m = (const Uint8*) map->pixels + (size_t) y * map->pitch;
			for (int x = 0; x < pw; ++x, m += 4) {
				int seg = m[0] <= RDX_SEGS ? m[0] : 0;
				segOf[(size_t) y * pw + x] = (Uint8) seg;
				distOf[(size_t) y * pw + x] = (Uint16) (m[1] << 8 | m[2]);
			}
		}
		tilesX = (pw + TILE - 1) / TILE, tilesY = (ph + TILE - 1) / TILE;
		tiles = calloc((size_t) tilesX * tilesY, sizeof(Tile));
		tileBuf = malloc((size_t) TILE * TILE * 4);
		ok = tiles && tileBuf;
	}
	if (ok) {
		for (int ty = 0; ty < tilesY; ++ty)
			for (int tx = 0; tx < tilesX; ++tx) {
				Tile* t = &tiles[ty * tilesX + tx];
				for (int y = ty * TILE; y < SDL_min(ph, (ty + 1) * TILE); ++y)
					for (int x = tx * TILE; x < SDL_min(pw, (tx + 1) * TILE); ++x) {
						int s = segOf[(size_t) y * pw + x];
						if (s) t->segs[0] |= 1ull << (s - 1), t->any = true;
					}
			}
	}
	if (paint) SDL_FreeSurface(paint);
	if (map) SDL_FreeSurface(map);
	if (!ok) {
		fprintf(stderr, "retrodx: the launch animation's art didn't load\n");
		unload();
		return false;
	}
	/* (RDX_SEGS must fit the tiles' bit sets) */
	SDL_COMPILE_TIME_ASSERT(segs_fit, RDX_SEGS <= 64);
	loaded = true;
	return true;
}

static void free_textures(void) {
	for (int i = 0; i < MIPS; ++i) ui_free_image(logoTex[i]);
	ui_free_image(hazeTex);
	ui_free_image(fleckTex);
	for (int i = 0; tiles && i < tilesX * tilesY; ++i) ui_free_image(tiles[i].tex);
	for (int s = 0; s < 2; ++s) ui_free_image(snap[s]);
}

static bool make_textures(void) {
	SDL_Surface* l = image_load_mem(rdxLogo.png, rdxLogo.size);
	for (int i = 0; i < MIPS && l; ++i) {
		SDL_Surface* next = i + 1 < MIPS ? halve(l) : NULL;
		ui_load_surface(l, logoTex[i], &logoW[i], &logoH[i], true); /* (takes it) */
		l = next;
	}
	if (l) SDL_FreeSurface(l);
	ui_load_surface(disc(64, 0), hazeTex, &hazeW, &hazeH, true);
	ui_load_surface(disc(16, 3), fleckTex, &fleckW, &fleckH, true);
	int v = screens[top].view;
	for (int i = 0; i < tilesX * tilesY; ++i) {
		Tile* t = &tiles[i];
		t->drawnAt = -1;
		if (!t->any) continue;
		int w = SDL_min(TILE, pw - (i % tilesX) * TILE), h = SDL_min(TILE, ph - (i / tilesX) * TILE);
		t->tex[v] = SDL_CreateTexture(views[v].ren, SDL_PIXELFORMAT_RGBA32, SDL_TEXTUREACCESS_STREAMING, w, h);
		if (!t->tex[v]) return false;
		SDL_SetTextureBlendMode(t->tex[v], SDL_BLENDMODE_BLEND);
		SDL_SetTextureScaleMode(t->tex[v], SDL_ScaleModeLinear);
	}
	return logoTex[0][v] != NULL;
}

/* ---- when each stroke and drip runs */
static void plan(void) {
	double t = T_PAINT;
	for (int i = 0; i < RDX_STROKES; ++i) {
		if (i == 7) t += T_BETA_GAP; /* ("beta" after DX) */
		segT[i][0] = (float) t, segT[i][1] = (float) (t + strokeTime[i][0]);
		t += strokeTime[i][0] + strokeTime[i][1];
	}
	tPainted = segT[RDX_STROKES - 1][1];
	for (int i = RDX_STROKES; i < RDX_SEGS; ++i) {
		/* a drip: down from its top once its stroke has ended */
		float a = segT[rdxSegs[i].stroke][1] + 0.03f;
		segT[i][0] = a, segT[i][1] = a + 0.16f + rdxSegs[i].len / 500.f;
		if (segT[i][1] > tPainted) tPainted = segT[i][1];
	}
}
/* how far a stroke's mask has reached (px along it) */
static float reach(int i, double t) {
	float p = prog(t, segT[i][0], segT[i][1]);
	return (0.75f * p + 0.25f * smoother(p)) * (rdxSegs[i].len + SOFT);
}
/* how much of a pixel at distance d of segment i is shown (0 to 1) */
static float shown(int i, float d, const float* reached) {
	if (rdxSegs[i].kind == RDX_STROKE) return clamp01((reached[i] - d) / SOFT);
	return clamp01((reached[i] * (rdxSegs[i].len + DRIP_EDGE) - d) / DRIP_EDGE);
}

/* ---- the mist at the nozzle: flecks that fade in a few frames */
#define FLECKS 160
typedef struct {
	float x, y, r, life, born;
} Fleck;
static Fleck fleck[FLECKS];
static int nFleck;
static double fleckClock;
static Uint32 rng = 3;
static float rnd(void) { /* 0 to 1 (the same each start: look's pictures repeat) */
	rng = rng * 1664525u + 1013904223u;
	return (float) (rng >> 8) / 16777216.f;
}
static float rnd_normal(void) {
	float u = SDL_max(1e-6f, rnd()), v = rnd();
	return sqrtf(-2 * logf(u)) * cosf(2 * (float) M_PI * v);
}
static void nozzle(int i, float d, float* x, float* y) {
	float k = clamp01(d / SDL_max(1.f, rdxSegs[i].len)) * (RDX_PATH_N - 1);
	int a = (int) k, b = SDL_min(RDX_PATH_N - 1, a + 1);
	float f = k - a;
	*x = lerpf(rdxSegs[i].path[a][0], rdxSegs[i].path[b][0], f);
	*y = lerpf(rdxSegs[i].path[a][1], rdxSegs[i].path[b][1], f);
}

bool rdx_launch_test(const Config* c) {
	const char* e = getenv("RETRODS_RETRODX_LAUNCH");
	return e && *e == '1' && c->startAnimTest;
}

bool rdx_launch_start(Config* c) {
	rdx_launch_stop();
	cfg = c;
	if (!strcmp(c->startAnim, "none") || (ui_scripted() && !c->startAnimTest) || nScreens < 1) return false;
	Uint64 l0 = SDL_GetPerformanceCounter();
	if (!load()) return false;
	loadMs = (double) (SDL_GetPerformanceCounter() - l0) * 1000.0 / SDL_GetPerformanceFrequency();
	top = nScreens > 1 ? ui_other_screen() : 0;
	on = true, snapDue = true, held = false;
	reportedPaint = reportedEnd = false;
	plan();
	nFleck = 0, rng = 3, fleckClock = 0;
	if (!make_textures()) {
		fprintf(stderr, "retrodx: the launch animation's textures couldn't be made\n");
		rdx_launch_stop();
		return false;
	}
	return true;
}

bool rdx_launch_brand_hidden(void) {
	return on && snapDue;
}
bool rdx_launch_snapshot_due(void) {
	return on && snapDue;
}

void rdx_launch_snapshot(void) {
	if (!snapDue) return;
	snapDue = false;
	for (int s = 0; s < nScreens && s < 2; ++s) ui_snapshot_screen(s, snap[s], &snapW[s], &snapH[s]);
	fromScr = -1;
	int scr;
	SDL_Rect r;
	if (wipe_brand_where(&scr, &r, &fromConsole) && scr == top && r.w > 0) fromScr = scr, fromList = r, fromRect = console_logo_inner(fromConsole, r);
	t0 = ui_clock();
	static const char* const sizes[] = { "Small", "Medium", "Large" };
	int sz = cfg->sgdbBrandSize;
	const char* name = fromScr < 0 ? "Off" : sz >= 100 ? sizes[2] : sz >= 80 ? sizes[1] : sizes[0];
	if (fromScr >= 0)
		fprintf(stderr, "retrodx: the launch animation, the logo %s (from %d,%d %dx%d), %.2f s, the paint done at %.2f s (the art decoded in %.0f ms)\n", name,
		        fromRect.x, fromRect.y, fromRect.w, fromRect.h, T_END, tPainted, loadMs);
	else
		fprintf(stderr, "retrodx: the launch animation, the logo Off (it comes in, in its place), %.2f s, the paint done at %.2f s (the art decoded in %.0f ms)\n", T_END,
		        tPainted, loadMs);
}

bool rdx_launch_active(void) {
	return on;
}

/* the frame's layout on the screen: the Duo's top screen scaled to fit, centred */
static float S, OX, OY;
static void layout(void) {
	SDL_Rect r = screens[top].rect;
	S = SDL_min(r.w / (float) RDX_FRAME_W, r.h / (float) RDX_FRAME_H);
	OX = (r.w - RDX_FRAME_W * S) / 2, OY = (r.h - RDX_FRAME_H * S) / 2;
}
static SDL_Rect on_screen(float x, float y, float w, float h) {
	int x0 = (int) lroundf(OX + x * S), y0 = (int) lroundf(OY + y * S);
	int x1 = (int) lroundf(OX + (x + w) * S), y1 = (int) lroundf(OY + (y + h) * S);
	return (SDL_Rect) { x0, y0, x1 - x0, y1 - y0 };
}

static void draw_logo(double t) {
	SDL_Rect end = on_screen((float) rdxLogo.x, (float) rdxLogo.y, (float) rdxLogo.w, (float) rdxLogo.h);
	SDL_Rect r = end;
	float show = 1;
	if (fromScr < 0) {
		show = smoother(prog(t, T_APPEAR0, T_APPEAR1));
	} else {
		float g = smoother(prog(t, T_GLIDE0, T_GLIDE1));
		r = (SDL_Rect) { (int) lroundf(lerpf((float) fromRect.x, (float) end.x, g)), (int) lroundf(lerpf((float) fromRect.y, (float) end.y, g)),
		                 (int) lroundf(lerpf((float) fromRect.w, (float) end.w, g)), (int) lroundf(lerpf((float) fromRect.h, (float) end.h, g)) };
	}
	if (show <= 0 || r.w <= 0) return;
	int m = 0;
	while (m + 1 < MIPS && logoW[m + 1] >= r.w) ++m;
	ui_image_alpha(top, logoTex[m], logoW[m], logoH[m], "stretch", &r, (Uint8) (show * 255 + 0.5f));
	/* (the list has RetroDX's own logo there, #194: its paint goes, to be sprayed on again) */
	if (fromScr >= 0 && fromConsole != CONSOLE_SNES) console_logo_draw(top, fromConsole, false, fromList, false, (Uint8) (255 * (1 - smoother(prog(t, 0, T_FADE1)))));
}

static void draw_paint(double t) {
	float reached[RDX_SEGS];
	for (int i = 0; i < RDX_SEGS; ++i)
		reached[i] = rdxSegs[i].kind == RDX_STROKE ? reach(i, t) : ease_out(prog(t, segT[i][0], segT[i][1]));
	int v = screens[top].view;
	for (int ty = 0; ty < tilesY; ++ty)
		for (int tx = 0; tx < tilesX; ++tx) {
			Tile* tl = &tiles[ty * tilesX + tx];
			if (!tl->any || !tl->tex[v]) continue;
			bool started = false, changed = false;
			for (int i = 0; i < RDX_SEGS; ++i) {
				if (!(tl->segs[0] >> i & 1) || t < segT[i][0]) continue;
				started = true;
				if (segT[i][1] > tl->drawnAt) changed = true; /* (moved since it was last worked out) */
			}
			if (!started) continue;
			int x0 = tx * TILE, y0 = ty * TILE, w = SDL_min(TILE, pw - x0), h = SDL_min(TILE, ph - y0);
			if (changed) {
				for (int y = 0; y < h; ++y) {
					size_t row = (size_t) (y0 + y) * pw + x0;
					Uint32* o = tileBuf + (size_t) y * w;
					for (int x = 0; x < w; ++x) {
						int s = segOf[row + x];
						Uint32 p = paintPx[row + x];
						float k = s ? shown(s - 1, distOf[row + x] * 0.25f - RDX_D_OFF, reached) : 0;
						Uint8* b = (Uint8*) &p;
						b[3] = (Uint8) (b[3] * k + 0.5f);
						o[x] = p;
					}
				}
				ui_update_texture(tl->tex[v], tileBuf, w * 4);
				tl->drawnAt = (float) t;
				++fsTiles;
			}
			SDL_Rect d = on_screen((float) (rdxPaint.x + x0), (float) (rdxPaint.y + y0), (float) w, (float) h);
			ui_image(top, tl->tex, w, h, "stretch", &d);
		}
}

static void draw_mist(double t) {
	/* new flecks round each nozzle still moving: about 240 a second each */
	double dt = SDL_clamp(t - fleckClock, 0, 0.1);
	fleckClock = t;
	for (int i = 0; i < RDX_STROKES; ++i) {
		if (t < segT[i][0] || t >= segT[i][1]) continue;
		float x, y, hw = rdxSegs[i].hw;
		nozzle(i, SDL_min(reach(i, t), rdxSegs[i].len), &x, &y);
		/* a faint haze */
		float hs = hw * 3.4f;
		SDL_Rect hr = on_screen(rdxPaint.x + x - hs / 2, rdxPaint.y + y - hs / 2, hs, hs);
		ui_image_alpha(top, hazeTex, hazeW, hazeH, "stretch", &hr, 56);
		int n = (int) lround(dt * 240);
		for (int k = 0; k < n; ++k) {
			Fleck* f = nFleck < FLECKS ? &fleck[nFleck++] : &fleck[rng % FLECKS];
			float ang = rnd() * 2 * (float) M_PI, rr = fabsf(rnd_normal() * hw * 0.9f) + hw * 0.5f;
			f->x = x + rr * cosf(ang), f->y = y + rr * sinf(ang);
			f->r = 1.0f + rnd() * 1.6f, f->life = (5 + rnd() * 5) / 60.f, f->born = (float) t;
		}
	}
	for (int k = 0; k < nFleck; ++k) {
		Fleck* f = &fleck[k];
		float age = (float) t - f->born;
		if (age >= f->life) {
			*f = fleck[--nFleck], --k; /* (gone) */
			continue;
		}
		float r = SDL_max(f->r, 1 / S); /* (at least a pixel on a smaller screen) */
		SDL_Rect fr = on_screen(rdxPaint.x + f->x - r, rdxPaint.y + f->y + age * 24 - r, 2 * r, 2 * r);
		ui_image_alpha(top, fleckTex, fleckW, fleckH, "stretch", &fr, (Uint8) (230 * (1 - age / f->life)));
	}
}

static void frames_report(void) {
	if (fsN) {
		double hz = ui_display_hz(screens[top].view);
		fprintf(stderr, "frames: retrodx launch, %d drawn for a %.0f Hz display, %.1f ms apart on average, worst %.1f ms, %d late; %d tiles worked out\n",
		        fsN + 1, hz >= 30 ? hz : 60, fsSum / fsN, fsWorst, fsLate, fsTiles);
	}
	fsLast = 0, fsN = fsLate = fsTiles = 0, fsSum = fsWorst = 0;
}

void rdx_launch_draw(void) {
	if (!on || snapDue) return;
	double t = now_s();
	if (t <= T_END) {
		Uint64 n = SDL_GetPerformanceCounter();
		if (fsLast) {
			double ms = (double) (n - fsLast) * 1000.0 / SDL_GetPerformanceFrequency();
			double hz = ui_display_hz(screens[top].view);
			fsSum += ms, ++fsN;
			if (ms > fsWorst) fsWorst = ms;
			if (ms > 1500.0 / (hz >= 30 ? hz : 60) && ++fsLate <= 6) fprintf(stderr, "frames: late, %.1f ms, at %.2f s of the launch animation\n", ms, t);
		}
		fsLast = n;
	}
	if (t >= tPainted && !reportedPaint) reportedPaint = true, fprintf(stderr, "retrodx: the paint is done (%.2f s): the handoff may go\n", t);
	if (t > T_END) t = T_END; /* (held, or waiting for RetroDX's window: the finished logo) */
	layout();
	for (int s = 0; s < nScreens && s < 2; ++s) {
		if (s == top) continue;
		SDL_Rect r = { 0, 0, screens[s].rect.w, screens[s].rect.h };
		if (snap[s][0] || snap[s][1]) ui_image(s, snap[s], snapW[s], snapH[s], "stretch", &r);
	}
	/* 1. the list's top screen fading to black */
	float fade = 1 - smoother(prog(t, T_FADE0, T_FADE1));
	SDL_Rect whole = { 0, 0, screens[top].rect.w, screens[top].rect.h };
	ui_fill(top, whole, (SDL_Color) { 0, 0, 0, 255 });
	if (fade > 0 && (snap[top][0] || snap[top][1])) ui_image_alpha(top, snap[top], snapW[top], snapH[top], "stretch", &whole, (Uint8) (fade * 255 + 0.5f));
	/* 2. the logo; 3 to 5. the paint, its drips, beta; the mist */
	draw_logo(t);
	draw_paint(t);
	draw_mist(t);
}

bool rdx_launch_painted(void) {
	return on && !snapDue && now_s() >= tPainted;
}
void rdx_launch_hold(bool h) {
	held = h;
}
bool rdx_launch_done(void) {
	if (!on || snapDue || held) return false;
	double t = now_s();
	if (t < T_END) return false;
	if (!reportedEnd) reportedEnd = true, fprintf(stderr, "retrodx: the launch animation is over (%.2f s)\n", t);
	return true;
}
static void unload(void) {
	free(paintPx), free(segOf), free(distOf), free(tiles), free(tileBuf);
	paintPx = NULL, segOf = NULL, distOf = NULL, tiles = NULL, tileBuf = NULL;
	loaded = false;
}

void rdx_launch_stop(void) {
	if (on) frames_report(), free_textures(), unload();
	on = snapDue = held = false;
	nFleck = 0;
}
