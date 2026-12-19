/* RetroDC's start animation (#171): see retrodc_launch.h. The timings and
 * the motions are the approved mockup's (ui-mockups/retrodc-logo/'s
 * dot-trail page; ui-mockups/dreamcast-171/launch.html, the start as
 * picked); the art is baked by tools/make_retrodc_launch.py. */
#include "retrodc_launch.h"

#include "retrodc_launch_data.h"
#include "sound.h"
#include "ui.h"
#include "wipe.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

SDL_Surface* image_load_mem(const unsigned char* data, size_t size); /* image.c */

/* ---- timing (s, from the list's frame kept) */
#define T_FADE0 0.20  /* the list's screens to black */
#define T_FADE1 0.50
#define T_GLIDE0 0.50 /* the logo to the middle */
#define T_GLIDE1 0.90
#define T_APPEAR0 0.30 /* the logo not on the list: it comes in, in its place */
#define T_APPEAR1 0.70
#define T_BEEP 0.55
#define T_LOGO T_GLIDE1 /* the mockup's own clock starts as the logo arrives */
#define T_SPIN0 (T_LOGO + 0.25) /* the boxed DS winds in on itself */
#define T_SPIN1 (T_LOGO + 1.75)
#define T_DOT0 (T_LOGO + 1.70)  /* the dot draws the boxes */
#define T_DOT1 (T_LOGO + 4.00)
#define T_FILL0 (T_LOGO + 2.00) /* RETRO fills with orange */
#define T_FILL1 (T_LOGO + 4.30)
#define T_D (T_LOGO + 3.85)     /* D, then C, each 0.52 s; beta 0.42 */
#define T_C (T_LOGO + 4.11)
#define T_BETA (T_LOGO + 4.75)
#define T_PULSE0 (T_LOGO + 4.70) /* the boxes swell once */
#define T_PULSE1 (T_LOGO + 5.06)
#define T_END (T_LOGO + 5.71)    /* held a moment, then the game */
/* the beep: the VMU's long one at power-on, a tone made here. Measured
 * from a recording of a real VMU (the owner's, Dec 19, 2026): a square
 * wave at 2,731 Hz (its 32,768 Hz clock over 12) for 2.4 seconds. */
#define BEEP_HZ 2731
#define BEEP_MS 2400

#define SOFT 10.f     /* a piece's leading edge: soft over this many px along it */
#define GHOSTS 3
#define TRAIL 18
#define SPIN_MARGIN 70 /* round the boxed DS, for its swing (px on the frame) */

static bool on, snapDue;
static Uint64 t0;
static Config* cfg;
static int top = 0; /* the screen it plays on: the one the game will have */
static SDL_Texture* snap[2][2];
static int snapW[2], snapH[2];
static int fromScr = -1;
static SDL_Rect fromRect; /* where the list drew the logo (fromScr < 0: not drawn) */
static bool beeped, reportedEnd;
static Uint64 fsLast;
static int fsN, fsLate;
static double fsSum, fsWorst;

/* the art, decoded at each start and freed at its end */
static SDL_Texture* retroTex[2];
static SDL_Texture* orangeTex[2];
static SDL_Texture* dsTex[2];
static int retroW, retroH, dsW, dsH;
static SDL_Surface* dsSurf;      /* the boxed DS's pixels, for the spin */
static SDL_Texture* spinTex[2];  /* the spin, drawn here each frame */
static Uint32* spinPx;
static float* spinAcc;           /* the same while it's put together: premultiplied */
static int spinW, spinH;
static SDL_Texture* paintTex[2]; /* the boxes and letters as far as they've got */
static Uint32* paintPx;          /* the finished paint */
static Uint32* paintOut;
static Uint8* segOf;
static Uint16* distOf;
static int pw, ph;
static float paintAt = -1;       /* when its pixels were last worked out */
static SDL_Texture* dotTex[2];
static SDL_Texture* trailTex[2];
static int dotW, dotH, trailW, trailH;

static float clamp01(float t) {
	return t < 0 ? 0 : t > 1 ? 1 : t;
}
static float smoother(float t) {
	t = clamp01(t);
	return t * t * t * (t * (6 * t - 15) + 10);
}
static float prog(double t, double a, double b) {
	return clamp01((float) ((t - a) / (b - a)));
}
static float lerpf(float a, float b, float k) {
	return a + (b - a) * k;
}
/* CSS's ease-in-out (cubic-bezier 0.42, 0, 0.58, 1), as the mockup's fills and strokes */
static float ease_in_out(float x) {
	x = clamp01(x);
	const float cx = 3 * 0.42f, bx = 3 * (0.58f - 0.42f) - cx, ax = 1 - cx - bx;
	float t = x;
	for (int i = 0; i < 8; ++i) {
		float f = ((ax * t + bx) * t + cx) * t - x, d = (3 * ax * t + 2 * bx) * t + cx;
		if (fabsf(f) < 1e-5f || d == 0) break;
		t -= f / d;
	}
	return (-2 * t + 3) * t * t; /* (y's curve: 0, 0, 1, 1) */
}
static double now_s(void) {
	return (double) (ui_clock() - t0) / (double) SDL_GetPerformanceFrequency();
}

/* ---- the art */
/* a disc: orange with a pale rim (the dot), or white and soft (its trail) */
static SDL_Surface* disc(int size, bool dot) {
	SDL_Surface* s = SDL_CreateRGBSurfaceWithFormat(0, size, size, 32, SDL_PIXELFORMAT_RGBA32);
	if (!s) return NULL;
	float c = (size - 1) / 2.f, rad = size / 2.f;
	for (int y = 0; y < size; ++y) {
		Uint8* p = (Uint8*) s->pixels + (size_t) y * s->pitch;
		for (int x = 0; x < size; ++x, p += 4) {
			float r = hypotf(x - c, y - c);
			float a = clamp01(rad - r); /* (a pixel of soft edge) */
			if (dot) {
				float rim = clamp01(r - (rad * 0.80f)); /* the mockup's pale stroke round it */
				p[0] = (Uint8) lerpf(rdcOrange[0], 255, rim), p[1] = (Uint8) lerpf(rdcOrange[1], 210, rim), p[2] = (Uint8) lerpf(rdcOrange[2], 176, rim);
			} else {
				p[0] = p[1] = p[2] = 255;
			}
			p[3] = (Uint8) (a * 255 + 0.5f);
		}
	}
	return s;
}

static void unload(void) {
	ui_free_image(retroTex);
	ui_free_image(orangeTex);
	ui_free_image(dsTex);
	ui_free_image(spinTex);
	ui_free_image(paintTex);
	ui_free_image(dotTex);
	ui_free_image(trailTex);
	for (int s = 0; s < 2; ++s) ui_free_image(snap[s]);
	if (dsSurf) SDL_FreeSurface(dsSurf);
	dsSurf = NULL;
	free(spinPx), free(spinAcc), free(paintPx), free(paintOut), free(segOf), free(distOf);
	spinPx = NULL, spinAcc = NULL, paintPx = NULL, paintOut = NULL, segOf = NULL, distOf = NULL;
}

static SDL_Texture* stream_texture(int v, int w, int h) {
	SDL_Texture* t = SDL_CreateTexture(views[v].ren, SDL_PIXELFORMAT_RGBA32, SDL_TEXTUREACCESS_STREAMING, w, h);
	if (t) SDL_SetTextureBlendMode(t, SDL_BLENDMODE_BLEND), SDL_SetTextureScaleMode(t, SDL_ScaleModeLinear);
	return t;
}

static bool load(void) {
	SDL_Surface* paint = image_load_mem(rdcPaint.png, rdcPaint.size);
	SDL_Surface* map = image_load_mem(rdcMap.png, rdcMap.size);
	SDL_Surface* ds = image_load_mem(rdcDs.png, rdcDs.size);
	bool ok = paint && map && ds && paint->w == rdcPaint.w && paint->h == rdcPaint.h && map->w == paint->w && map->h == paint->h;
	if (ok) {
		pw = paint->w, ph = paint->h;
		paintPx = malloc((size_t) pw * ph * 4);
		paintOut = malloc((size_t) pw * ph * 4);
		segOf = malloc((size_t) pw * ph);
		distOf = malloc((size_t) pw * ph * sizeof(Uint16));
		spinW = ds->w + 2 * SPIN_MARGIN, spinH = ds->h + 2 * SPIN_MARGIN;
		spinPx = malloc((size_t) spinW * spinH * 4);
		spinAcc = malloc((size_t) spinW * spinH * 4 * sizeof(float));
		ok = paintPx && paintOut && segOf && distOf && spinPx && spinAcc;
	}
	if (ok) {
		for (int y = 0; y < ph; ++y) {
			memcpy(paintPx + (size_t) y * pw, (Uint8*) paint->pixels + (size_t) y * paint->pitch, (size_t) pw * 4);
			const Uint8* m = (const Uint8*) map->pixels + (size_t) y * map->pitch;
			for (int x = 0; x < pw; ++x, m += 4) {
				segOf[(size_t) y * pw + x] = (Uint8) (m[0] <= RDC_SEGS ? m[0] : 0);
				distOf[(size_t) y * pw + x] = (Uint16) (m[1] << 8 | m[2]);
			}
		}
		/* (kept as a copy with rows end to end, for the spin's sampling) */
		dsSurf = SDL_ConvertSurfaceFormat(ds, SDL_PIXELFORMAT_RGBA32, 0);
		ok = dsSurf != NULL;
	}
	if (paint) SDL_FreeSurface(paint);
	if (map) SDL_FreeSurface(map);
	if (ok) {
		int v = screens[top].view;
		ui_load_surface(image_load_mem(rdcRetro.png, rdcRetro.size), retroTex, &retroW, &retroH, true);
		ui_load_surface(image_load_mem(rdcRetroOrange.png, rdcRetroOrange.size), orangeTex, &retroW, &retroH, true);
		ui_load_surface(ds, dsTex, &dsW, &dsH, true); /* (takes it) */
		ds = NULL;
		ui_load_surface(disc(48, true), dotTex, &dotW, &dotH, true);
		ui_load_surface(disc(32, false), trailTex, &trailW, &trailH, true);
		spinTex[v] = stream_texture(v, spinW, spinH);
		paintTex[v] = stream_texture(v, pw, ph);
		ok = retroTex[v] && orangeTex[v] && dsTex[v] && dotTex[v] && trailTex[v] && spinTex[v] && paintTex[v];
	}
	if (ds) SDL_FreeSurface(ds);
	if (!ok) {
		fprintf(stderr, "retrodc: the start animation's art didn't load\n");
		unload();
	}
	return ok;
}

bool rdc_launch_start(Config* c) {
	rdc_launch_stop();
	cfg = c;
	if (!strcmp(c->startAnim, "off") || (ui_scripted() && !c->startAnimTest) || nScreens < 1) return false;
	/* always the first (top) screen, wherever the game then plays (the
	 * owner, Dec 19, 2026) */
	top = 0;
	Uint64 l0 = SDL_GetPerformanceCounter();
	if (!load()) return false;
	on = true, snapDue = true;
	beeped = reportedEnd = false;
	paintAt = -1;
	fprintf(stderr, "retrodc: the start animation, %.2f s (the art decoded in %.0f ms)\n", T_END,
	        (double) (SDL_GetPerformanceCounter() - l0) * 1000.0 / SDL_GetPerformanceFrequency());
	return true;
}

bool rdc_launch_brand_hidden(void) {
	return on && snapDue;
}
bool rdc_launch_snapshot_due(void) {
	return on && snapDue;
}

void rdc_launch_snapshot(void) {
	if (!snapDue) return;
	snapDue = false;
	for (int s = 0; s < nScreens && s < 2; ++s) ui_snapshot_screen(s, snap[s], &snapW[s], &snapH[s]);
	fromScr = -1;
	int scr;
	SDL_Rect r;
	if (wipe_brand_where(&scr, &r) && scr == top && r.w > 0) fromScr = scr, fromRect = r;
	t0 = ui_clock();
}

bool rdc_launch_active(void) {
	return on;
}

/* the frame's layout on the screen: the Duo's top screen scaled to fit, centred */
static float S, OX, OY;
static void layout(void) {
	SDL_Rect r = screens[top].rect;
	S = SDL_min(r.w / (float) RDC_FRAME_W, r.h / (float) RDC_FRAME_H);
	OX = (r.w - RDC_FRAME_W * S) / 2, OY = (r.h - RDC_FRAME_H * S) / 2;
}
static SDL_Rect on_screen(float x, float y, float w, float h) {
	int x0 = (int) lroundf(OX + x * S), y0 = (int) lroundf(OY + y * S);
	int x1 = (int) lroundf(OX + (x + w) * S), y1 = (int) lroundf(OY + (y + h) * S);
	return (SDL_Rect) { x0, y0, x1 - x0, y1 - y0 };
}

/* ---- the logo: RETRO and the boxed DS, gliding from the list's place to the middle */
static void logo_rects(double t, SDL_Rect* retro, SDL_Rect* ds, float* show) {
	const float lw = (float) (rdcDs.x + rdcDs.w - rdcRetro.x);
	SDL_Rect end = on_screen((float) rdcRetro.x, (float) rdcRetro.y, lw, (float) rdcRetro.h);
	SDL_Rect r = end;
	*show = 1;
	if (fromScr < 0) {
		*show = smoother(prog(t, T_APPEAR0, T_APPEAR1));
	} else {
		float g = smoother(prog(t, T_GLIDE0, T_GLIDE1));
		r = (SDL_Rect) { (int) lroundf(lerpf((float) fromRect.x, (float) end.x, g)), (int) lroundf(lerpf((float) fromRect.y, (float) end.y, g)),
		                 (int) lroundf(lerpf((float) fromRect.w, (float) end.w, g)), (int) lroundf(lerpf((float) fromRect.h, (float) end.h, g)) };
	}
	const int split = (int) lroundf(r.w * (rdcDs.x - rdcRetro.x) / lw);
	*retro = (SDL_Rect) { r.x, r.y, split, r.h };
	*ds = (SDL_Rect) { r.x + split, r.y, r.w - split, r.h };
}

/* ---- the spin: the boxed DS circling its own middle, closer and faster
 * each turn, turning and shrinking into it; three afterimages a beat behind */
static void spin_layer(float k, float alpha) {
	if (k <= 0 || k >= 1 || alpha <= 0) return;
	const float e = k * k, a = e * 2.5f * 2 * (float) M_PI;
	const float r = (1 - e) * (1 - e) * 14 * sinf((float) M_PI * SDL_min(1.f, k * 1.4f)) / 100;
	const float sc = 1 - e;
	const float op = alpha * (k < 0.9f ? 1 : (1 - k) * 10);
	if (sc <= 0.004f || op <= 0) return;
	const int sw = dsSurf->w, sh = dsSurf->h;
	/* where its middle is now, and the box round what it covers */
	const float cx = spinW / 2.f + cosf(a) * r * sw, cy = spinH / 2.f + sinf(a) * r * 0.6f * sh;
	const float reach = hypotf((float) sw, (float) sh) / 2 * sc + 1;
	const int x0 = SDL_max(0, (int) floorf(cx - reach)), x1 = SDL_min(spinW, (int) ceilf(cx + reach));
	const int y0 = SDL_max(0, (int) floorf(cy - reach)), y1 = SDL_min(spinH, (int) ceilf(cy + reach));
	const float ca = cosf(a) / sc, sa = sinf(a) / sc;
	const Uint8* src = dsSurf->pixels;
	const int pitch = dsSurf->pitch;
	for (int y = y0; y < y1; ++y) {
		float* out = spinAcc + ((size_t) y * spinW + x0) * 4;
		for (int x = x0; x < x1; ++x, out += 4) {
			/* back through the turn and the shrink to the picture's own pixel */
			const float dx = x + 0.5f - cx, dy = y + 0.5f - cy;
			const float u = dx * ca + dy * sa + sw / 2.f - 0.5f, w = -dx * sa + dy * ca + sh / 2.f - 0.5f;
			if (u <= -1 || w <= -1 || u >= sw || w >= sh) continue;
			const int ux = (int) floorf(u), wy = (int) floorf(w);
			const float fx = u - ux, fy = w - wy;
			float px[4] = { 0, 0, 0, 0 };
			for (int j = 0; j < 2; ++j)
				for (int i = 0; i < 2; ++i) {
					const int sx = ux + i, sy = wy + j;
					if (sx < 0 || sy < 0 || sx >= sw || sy >= sh) continue;
					const Uint8* p = src + (size_t) sy * pitch + (size_t) sx * 4;
					const float wgt = (i ? fx : 1 - fx) * (j ? fy : 1 - fy) * p[3] / 255.f;
					px[0] += p[0] * wgt, px[1] += p[1] * wgt, px[2] += p[2] * wgt, px[3] += wgt;
				}
			if (px[3] <= 0) continue;
			const float al = px[3] * op;
			/* (over what's there, premultiplied) */
			out[0] = px[0] * op + out[0] * (1 - al), out[1] = px[1] * op + out[1] * (1 - al), out[2] = px[2] * op + out[2] * (1 - al);
			out[3] = al + out[3] * (1 - al);
		}
	}
}

static void draw_spin(double t, SDL_Rect dsRect) {
	const float dur = (float) (T_SPIN1 - T_SPIN0);
	memset(spinAcc, 0, (size_t) spinW * spinH * 4 * sizeof(float));
	for (int g = GHOSTS; g >= 1; --g) {
		float k = (float) (t - T_SPIN0 - g * 0.07) / dur;
		spin_layer(k, k < 0.05f ? 0 : 0.34f - (g - 1) * 0.09f);
	}
	spin_layer((float) (t - T_SPIN0) / dur, 1);
	for (size_t i = 0, n = (size_t) spinW * spinH; i < n; ++i) {
		const float* a = spinAcc + i * 4;
		Uint8* o = (Uint8*) (spinPx + i);
		if (a[3] <= 0.002f) {
			o[0] = o[1] = o[2] = o[3] = 0;
			continue;
		}
		o[0] = (Uint8) SDL_min(255.f, a[0] / a[3] + 0.5f), o[1] = (Uint8) SDL_min(255.f, a[1] / a[3] + 0.5f), o[2] = (Uint8) SDL_min(255.f, a[2] / a[3] + 0.5f);
		o[3] = (Uint8) SDL_min(255.f, a[3] * 255 + 0.5f);
	}
	int v = screens[top].view;
	ui_update_texture(spinTex[v], spinPx, spinW * 4);
	/* (the canvas is the boxed DS's place and a margin round it, at its full size's scale) */
	const float kx = dsRect.w / (float) dsSurf->w, ky = dsRect.h / (float) dsSurf->h;
	SDL_Rect d = { dsRect.x - (int) lroundf(SPIN_MARGIN * kx), dsRect.y - (int) lroundf(SPIN_MARGIN * ky), (int) lroundf(spinW * kx), (int) lroundf(spinH * ky) };
	ui_image(top, spinTex, spinW, spinH, "stretch", &d);
}

/* ---- the dot along its route, and what it has drawn */
static float dot_s(double t) { /* how far along the route (px) */
	float k = prog(t, T_DOT0, T_DOT1);
	float e = k < 0.5f ? 2 * k * k : 1 - (-2 * k + 2) * (-2 * k + 2) / 2;
	return e * rdcMarks[3];
}
static void route_at(float s, float* x, float* y) {
	int lo = 0, hi = RDC_ROUTE_N - 1;
	if (s <= 0) lo = hi = 0;
	else if (s >= rdcRoute[hi][2]) lo = hi;
	else {
		while (hi - lo > 1) {
			int mid = (lo + hi) / 2;
			if (rdcRoute[mid][2] <= s) lo = mid;
			else hi = mid;
		}
	}
	if (lo == hi) {
		*x = rdcRoute[lo][0], *y = rdcRoute[lo][1];
		return;
	}
	float f = (s - rdcRoute[lo][2]) / SDL_max(0.001f, rdcRoute[hi][2] - rdcRoute[lo][2]);
	*x = lerpf(rdcRoute[lo][0], rdcRoute[hi][0], f), *y = lerpf(rdcRoute[lo][1], rdcRoute[hi][1], f);
}

/* the DC group's swell, about the boxes' middle */
static SDL_Rect pulsed(SDL_Rect r, double t) {
	float k = prog(t, T_PULSE0, T_PULSE1);
	float up = k < 0.5f ? k * 2 : 2 - k * 2;
	float sc = 1 + 0.06f * (1 - (1 - up) * (1 - up));
	if (sc == 1) return r;
	SDL_Rect mid = on_screen((float) rdcDs.x, (float) rdcDs.y, (float) rdcDs.w, (float) rdcDs.h);
	float cx = mid.x + mid.w / 2.f, cy = mid.y + mid.h / 2.f;
	return (SDL_Rect) { (int) lroundf(cx + (r.x - cx) * sc), (int) lroundf(cy + (r.y - cy) * sc), (int) lroundf(r.w * sc), (int) lroundf(r.h * sc) };
}

static void draw_paint(double t) {
	if (t < T_DOT0) return;
	const float s = dot_s(t);
	/* how far each piece has got, in px along it (past its end by the soft edge when it's whole) */
	float reached[RDC_SEGS];
	reached[0] = SDL_clamp(s - rdcMarks[0], 0, rdcLen[0]) / rdcLen[0] * (rdcLen[0] + SOFT);
	reached[1] = SDL_clamp(s - rdcMarks[2], 0, rdcLen[1]) / rdcLen[1] * (rdcLen[1] + SOFT);
	reached[2] = ease_in_out(prog(t, T_D, T_D + 0.52)) * (rdcLen[2] + SOFT);
	reached[3] = ease_in_out(prog(t, T_C, T_C + 0.52)) * (rdcLen[3] + SOFT);
	reached[4] = ease_in_out(prog(t, T_BETA, T_BETA + 0.42)) * (rdcLen[4] + SOFT);
	int v = screens[top].view;
	const bool moving = t < T_BETA + 0.45;
	if (moving || paintAt < T_BETA + 0.45) {
		for (size_t i = 0, n = (size_t) pw * ph; i < n; ++i) {
			Uint32 p = paintPx[i];
			int g = segOf[i];
			float k = g ? clamp01((reached[g - 1] - (distOf[i] * 0.25f - RDC_D_OFF)) / SOFT) : 0;
			Uint8* b = (Uint8*) &p;
			b[3] = (Uint8) (b[3] * k + 0.5f);
			paintOut[i] = p;
		}
		ui_update_texture(paintTex[v], paintOut, pw * 4);
		paintAt = (float) t;
	}
	SDL_Rect d = pulsed(on_screen((float) rdcPaint.x, (float) rdcPaint.y, (float) pw, (float) ph), t);
	ui_image(top, paintTex, pw, ph, "stretch", &d);
	/* the dot's white trail, its dots a fixed way apart, then the dot */
	const bool running = t < T_DOT1;
	const float after = clamp01(1 - (float) (t - T_DOT1) / 0.2f);
	if (!running && after <= 0) return;
	for (int i = TRAIL - 1; i >= 0; --i) {
		float sb = s - (i + 1) * 7 * RDC_UNIT;
		if (sb <= 0) continue;
		float x, y, rad = (9 - i * 0.4f) * RDC_UNIT;
		route_at(sb, &x, &y);
		SDL_Rect r = on_screen(x - rad, y - rad, 2 * rad, 2 * rad);
		ui_image_alpha(top, trailTex, trailW, trailH, "stretch", &r, (Uint8) (255 * 0.95f * (1 - i / (float) TRAIL) * (running ? 1 : after)));
	}
	if (running) {
		float x, y, rad = 14.5f * RDC_UNIT;
		route_at(s, &x, &y);
		SDL_Rect r = on_screen(x - rad, y - rad, 2 * rad, 2 * rad);
		ui_image(top, dotTex, dotW, dotH, "stretch", &r);
	}
}

static void frames_report(void) {
	if (fsN) {
		double hz = ui_display_hz(screens[top].view);
		fprintf(stderr, "frames: retrodc start, %d drawn for a %.0f Hz display, %.1f ms apart on average, worst %.1f ms, %d late\n", fsN + 1, hz >= 30 ? hz : 60,
		        fsSum / fsN, fsWorst, fsLate);
	}
	fsLast = 0, fsN = fsLate = 0, fsSum = fsWorst = 0;
}

void rdc_launch_draw(void) {
	if (!on || snapDue) return;
	double t = now_s();
	if (t <= T_END) {
		Uint64 n = SDL_GetPerformanceCounter();
		if (fsLast) {
			double ms = (double) (n - fsLast) * 1000.0 / SDL_GetPerformanceFrequency();
			double hz = ui_display_hz(screens[top].view);
			fsSum += ms, ++fsN;
			if (ms > fsWorst) fsWorst = ms;
			if (ms > 1500.0 / (hz >= 30 ? hz : 60) && ++fsLate <= 6) fprintf(stderr, "frames: late, %.1f ms, at %.2f s of the start animation\n", ms, t);
		}
		fsLast = n;
	}
	if (t >= T_BEEP && !beeped) {
		beeped = true;
		if (!cfg->dcBeep) {
			fprintf(stderr, "retrodc: no beep (Dreamcast start beep is off)\n");
		} else {
			if (!ui_scripted()) sound_beep(BEEP_HZ, BEEP_MS); /* (a test's run makes no sound) */
			fprintf(stderr, "retrodc: the beep (%d Hz, %d ms) at %.2f s\n", BEEP_HZ, BEEP_MS, t);
		}
	}
	if (t > T_END) t = T_END;
	layout();
	/* the list's screens fade to black: the animation's own, and the other */
	const float fade = 1 - smoother(prog(t, T_FADE0, T_FADE1));
	for (int s = 0; s < nScreens && s < 2; ++s) {
		SDL_Rect whole = { 0, 0, screens[s].rect.w, screens[s].rect.h };
		ui_fill(s, whole, (SDL_Color) { 0, 0, 0, 255 });
		if (fade > 0 && (snap[s][0] || snap[s][1])) ui_image_alpha(s, snap[s], snapW[s], snapH[s], "stretch", &whole, (Uint8) (fade * 255 + 0.5f));
	}
	/* RETRO, red, and over it as much of the orange as has come in from the right */
	SDL_Rect retro, ds;
	float show;
	logo_rects(t, &retro, &ds, &show);
	if (show > 0 && retro.w > 0) {
		const Uint8 al = (Uint8) (show * 255 + 0.5f);
		ui_image_alpha(top, retroTex, retroW, retroH, "stretch", &retro, al);
		const float f = ease_in_out(prog(t, T_FILL0, T_FILL1));
		if (f > 0) {
			const int cut = (int) lroundf(retroW * (1 - f));
			const int dcut = (int) lroundf(retro.w * (1 - f));
			ui_image_part(top, orangeTex, (SDL_Rect) { cut, 0, retroW - cut, retroH }, (SDL_Rect) { retro.x + dcut, retro.y, retro.w - dcut, retro.h });
		}
		/* the boxed DS: as it is, then winding in on itself, then gone */
		if (t < T_SPIN0) ui_image_alpha(top, dsTex, dsW, dsH, "stretch", &ds, al);
		else if (t < T_SPIN1 + GHOSTS * 0.07) draw_spin(t, ds);
	}
	draw_paint(t);
}

bool rdc_launch_done(void) {
	if (!on || snapDue) return false;
	double t = now_s();
	if (t < T_END) return false;
	if (!reportedEnd) reportedEnd = true, fprintf(stderr, "retrodc: the start animation is over (%.2f s)\n", t);
	return true;
}

void rdc_launch_stop(void) {
	if (on) frames_report(), unload();
	on = snapDue = false;
}
