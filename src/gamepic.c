/* The games' own discs and cartridge labels: see gamepic.h. */
#include "gamepic.h"
#include "http.h"
#include "paths.h"
#include "ui.h"

#include <math.h>
#include <pthread.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <unistd.h>

#include "system.h"

SDL_Surface* image_load(const char* path); /* image.c */
int stbi_write_jpg(char const* filename, int w, int h, int comp, const void* data, int quality); /* (logo.c) */

#define UA "RetroDS/" RETRODS_VERSION
#define SERVER "https://images.launchbox-app.com"
#define BETWEEN_MS 400 /* one at a time, no faster than this */

#ifndef LAUNCHBOX_FILE
#define LAUNCHBOX_FILE "assets/launchbox.table"
#endif
extern const unsigned char launchboxTable[], launchboxTableEnd[];
__asm__(".section .rodata\n.balign 16\n.global launchboxTable\n.global launchboxTableEnd\nlaunchboxTable:\n.incbin \"" LAUNCHBOX_FILE
        "\"\nlaunchboxTableEnd:\n.byte 0\n.previous\n");
#define ROW 25

/* ---- which picture: the table (tools/make_launchbox.py says how it's laid out) */
static uint64_t hash(uint64_t h, const char* s) {
	for (; *s; ++s) h = (h ^ (unsigned char) *s) * 0x100000001b3ull;
	return h;
}
static uint64_t u64(const unsigned char* p) {
	uint64_t v = 0;
	for (int i = 7; i >= 0; --i) v = v << 8 | p[i];
	return v;
}

/* a game's name as the table has it (make_launchbox.py's name()): no tags, no
 * version, no articles, only letters and digits */
static void plain_name(const char* s, char* out, size_t n) {
	char t[300];
	size_t len = strcspn(s, "([");
	snprintf(t, sizeof t, "%.*s", (int) SDL_min(len, sizeof t - 1), s);
	/* a version last: " v1.001" */
	len = strlen(t);
	while (len && t[len - 1] == ' ') t[--len] = 0;
	size_t v = len;
	while (v && ((t[v - 1] >= '0' && t[v - 1] <= '9') || t[v - 1] == '.')) --v;
	if (v < len && v >= 2 && t[v] != '.' && t[v - 1] == 'v' && t[v - 2] == ' ') t[v - 1] = 0;
	size_t o = 0, word = 0;
	for (const char* c = t;; ++c) {
		char l = *c >= 'A' && *c <= 'Z' ? (char) (*c + 32) : *c;
		if ((l >= 'a' && l <= 'z') || (l >= '0' && l <= '9')) {
			if (o + 1 < n) out[o++] = l;
		} else if (l != '\'' && !((unsigned char) l & 0x80)) {
			out[o] = 0;
			const char* w = out + word;
			if (!strcmp(w, "the") || !strcmp(w, "a") || !strcmp(w, "an") || !strcmp(w, "and")) o = word;
			word = o;
			if (!l) break;
		}
	}
	out[o] = 0;
}

/* the release a file's name says it is: 0 American (or not said), 1 European, 2 Japanese */
static int release_of(const char* file) {
	static const struct {
		const char* tag;
		int release;
	} tags[] = { { "(USA", 0 }, { "(US)", 0 }, { "(U)", 0 }, { "(World", 0 }, { "(JU)", 0 }, { "(UE)", 0 }, { "(Europe", 1 }, { "(EU)", 1 }, { "(E)", 1 }, { "(PAL)", 1 },
		             { "(UK)", 1 }, { "(Germany", 1 }, { "(France", 1 }, { "(Spain", 1 }, { "(Italy", 1 }, { "(Australia", 1 }, { "(Japan", 2 }, { "(JP)", 2 }, { "(J)", 2 }, { "(Korea", 2 } };
	for (size_t i = 0; i < SDL_arraysize(tags); ++i)
		if (strstr(file, tags[i].tag)) return tags[i].release;
	return 0;
}

static const unsigned char* row_at(uint64_t key, int release) {
	const unsigned char* t = launchboxTable;
	if (launchboxTableEnd - t < 12 || memcmp(t, "RDSLBX1", 8)) return NULL;
	size_t n = t[8] | t[9] << 8 | t[10] << 16 | (size_t) t[11] << 24, lo = 0, hi = n;
	if ((size_t) (launchboxTableEnd - t) < 12 + n * ROW) return NULL;
	while (lo < hi) {
		size_t mid = (lo + hi) / 2;
		if (u64(t + 12 + mid * ROW) < key) lo = mid + 1;
		else hi = mid;
	}
	/* (that release's own, else the first there is) */
	const unsigned char* found = NULL;
	for (; lo < n && u64(t + 12 + lo * ROW) == key; ++lo) {
		const unsigned char* r = t + 12 + lo * ROW;
		if (!found || (r[8] & 3) == release) found = r;
	}
	return found;
}

/* the system a game is for, as the table and the art folder call it; NULL: another */
static const char* system_of(const char* path) {
	const char* dot = strrchr(path, '.');
	if (dot && (!strcasecmp(dot, ".iso") || !strcasecmp(dot, ".xiso"))) return "xbox"; /* (NFL 2K5, played in RetroDX: #277) */
	const System* sys = system_for_path(path);
	return !sys ? NULL : sys->id == SYS_SNES ? "snes" : sys->id == SYS_PSX ? "psx" : sys->id == SYS_DC ? "dreamcast" : NULL;
}

/* the picture's name on the server, by the file's name or its folder's */
bool gamepic_picture(const char* path, char* out, size_t n) {
	const char* id = system_of(path);
	if (!id) return false;
	char p[1100];
	/* (the one Xbox game there is is found by its disc, whatever its file is called) */
	snprintf(p, sizeof p, "%s", strcmp(id, "xbox") ? path : "ESPN NFL 2K5.iso");
	for (int up = 0; up < 2; ++up) {
		char* slash = strrchr(p, '/');
		char* file = slash ? slash + 1 : p;
		char* dot = strrchr(file, '.');
		if (dot && !up) *dot = 0;
		char name[300];
		plain_name(file, name, sizeof name);
		if (strlen(name) >= 2) {
			uint64_t key = hash(hash(hash(0xcbf29ce484222325ull, id), ":"), name);
			const char* d = strstr(file, "(Disc ");
			if (!d) d = strstr(file, "(Disk ");
			const unsigned char* r = NULL;
			if (d && d[6] >= '2' && d[6] <= '9') {
				char disc[3] = { '|', d[6], 0 };
				r = row_at(hash(key, disc), release_of(file));
			}
			if (!r) r = row_at(key, release_of(file));
			if (r) {
				const unsigned char* b = r + 9;
				snprintf(out, n, "%s%02x%02x%02x%02x-%02x%02x-%02x%02x-%02x%02x-%02x%02x%02x%02x%02x%02x.%s", r[8] & 8 ? "r2_" : "", b[0], b[1], b[2], b[3], b[4], b[5], b[6], b[7], b[8], b[9],
				         b[10], b[11], b[12], b[13], b[14], b[15], r[8] & 4 ? "jpg" : "png");
				return true;
			}
		}
		if (!slash) break;
		*slash = 0;
	}
	return false;
}

/* ---- made ready */
#define DISC_PX 1024
#define LABEL_W 1024
#define LABEL_H 470
/* a label's slot in a picture of the whole cartridge, of its width and height */
#define SLOT_L 0.1925f
#define SLOT_R 0.8063f
#define SLOT_B 0.447f

static Uint32 px_at(const SDL_Surface* s, int x, int y) {
	return ((const Uint32*) ((const Uint8*) s->pixels + y * s->pitch))[x];
}
static int apart(Uint32 a, Uint32 b) {
	int d = 0;
	for (int c = 0; c < 24; c += 8) d += abs((int) (a >> c & 255) - (int) (b >> c & 255));
	return d;
}
/* what's in the picture, without the see-through (or one-colored) edge round it */
static SDL_Rect outline(const SDL_Surface* s) {
	Uint32 corner = px_at(s, 0, 0);
	bool clear = corner >> 24 < 128;
	int x0 = s->w, y0 = s->h, x1 = -1, y1 = -1;
	for (int y = 0; y < s->h; ++y) {
		int in = 0;
		for (int x = 0; x < s->w; ++x) {
			Uint32 p = px_at(s, x, y);
			if (clear ? p >> 24 >= 128 : apart(p, corner) > 60) {
				++in;
				x0 = SDL_min(x0, x), x1 = SDL_max(x1, x);
			}
		}
		if (in > s->w / 100) y0 = SDL_min(y0, y), y1 = y;
	}
	if (x1 <= x0 || y1 <= y0) return (SDL_Rect) { 0, 0, s->w, s->h };
	return (SDL_Rect) { x0, y0, x1 - x0 + 1, y1 - y0 + 1 };
}
/* the strongest straight edge near a place, along the label's side: across (x) or
 * down (y); the place itself where there's none */
static int edge_near(const SDL_Surface* s, int at, int reach, int from, int to, bool down) {
	int best = at;
	float most = 0, sum = 0;
	int n = 0;
	for (int i = SDL_max(1, at - reach); i <= SDL_min((down ? s->h : s->w) - 2, at + reach); ++i, ++n) {
		float v = 0;
		for (int k = from; k < to; k += 2) v += (float) (down ? apart(px_at(s, k, i - 1), px_at(s, k, i + 1)) : apart(px_at(s, i - 1, k), px_at(s, i + 1, k)));
		sum += v;
		if (v > most) most = v, best = i;
	}
	return n && most > 2.5f * sum / (float) n ? best : at;
}
static SDL_Surface* cut(const SDL_Surface* s, SDL_Rect from, int w, int h) {
	SDL_Surface* o = SDL_CreateRGBSurfaceWithFormat(0, w, h, 32, SDL_PIXELFORMAT_RGBA32);
	if (!o) return NULL;
	/* (each pixel the mean of what's under it: these are made smaller; never past the picture) */
	for (int y = 0; y < h; ++y) {
		float fy0 = from.y + (float) from.h * y / h, fy1 = from.y + (float) from.h * (y + 1) / h;
		int sy0 = SDL_clamp((int) fy0, 0, s->h - 1), sy1 = SDL_clamp((int) ceilf(fy1) - 1, sy0, s->h - 1);
		for (int x = 0; x < w; ++x) {
			float fx0 = from.x + (float) from.w * x / w, fx1 = from.x + (float) from.w * (x + 1) / w;
			int sx0 = SDL_clamp((int) fx0, 0, s->w - 1), sx1 = SDL_clamp((int) ceilf(fx1) - 1, sx0, s->w - 1);
			unsigned c[4] = { 0 }, n = 0;
			for (int yy = sy0; yy <= sy1; ++yy)
				for (int xx = sx0; xx <= sx1; ++xx) {
					Uint32 p = px_at(s, xx, yy);
					unsigned a = p >> 24;
					c[0] += (p & 255) * a, c[1] += (p >> 8 & 255) * a, c[2] += (p >> 16 & 255) * a, c[3] += a, ++n;
				}
			unsigned a = c[3] / n;
			Uint32 v = a ? c[0] / c[3] | c[1] / c[3] << 8 | c[2] / c[3] << 16 | a << 24 : 0;
			((Uint32*) ((Uint8*) o->pixels + y * o->pitch))[x] = v;
		}
	}
	return o;
}

SDL_Surface* gamepic_prepare(const SDL_Surface* scan, bool cart) {
	SDL_Surface* s = SDL_ConvertSurfaceFormat((SDL_Surface*) scan, SDL_PIXELFORMAT_RGBA32, 0);
	if (!s) return NULL;
	SDL_Rect r = outline(s);
	float shape = (float) r.w / (float) r.h;
	SDL_Surface* o = NULL;
	if (!cart) {
		if (shape > 0.96f && shape < 1.04f && r.w >= 300) o = cut(s, r, DISC_PX, DISC_PX);
	} else if (shape > 1.42f && shape < 1.68f && r.w >= 300) {
		/* (an American cartridge, straight on: the label's edges are where they are on the real one, give or take) */
		int near = r.w / 40, top = r.y + r.h / 12, low = r.y + r.h / 3;
		int x0 = edge_near(s, r.x + (int) (r.w * SLOT_L), near, top, low, false), x1 = edge_near(s, r.x + (int) (r.w * SLOT_R), near, top, low, false);
		int y1 = edge_near(s, r.y + (int) (r.h * SLOT_B), near, x0 + (x1 - x0) / 5, x1 - (x1 - x0) / 5, true);
		int y0 = r.y + r.h / 128; /* (it goes on over the top: past the outline's soft edge) */
		float label = (float) (x1 - x0) / (float) (y1 - y0);
		if (label > 1.95f && label < 2.45f) o = cut(s, (SDL_Rect) { x0 + 1, y0, x1 - x0 - 1, y1 - y0 }, LABEL_W, LABEL_H);
	}
	SDL_FreeSurface(s);
	return o;
}

/* the label's lower corners are round (its slot's are) */
static void round_corners(SDL_Surface* s) {
	float rad = s->w * 0.037f;
	for (int y = s->h - (int) rad - 1; y < s->h; ++y)
		for (int x = 0; x < s->w; ++x) {
			float dx = x + .5f < rad ? rad - x - .5f : x + .5f > s->w - rad ? x + .5f - s->w + rad : 0, dy = y + .5f - (s->h - rad);
			if (dx <= 0 || dy <= 0) continue;
			float a = SDL_clamp(rad - sqrtf(dx * dx + dy * dy) + .5f, 0, 1);
			Uint8* p = (Uint8*) s->pixels + y * s->pitch + x * 4;
			p[3] = (Uint8) (p[3] * a);
		}
}

/* a game with no picture: its logo on a dark label, or on a dark disc above the hole */
static SDL_Surface* of_logo(const char* path, bool cart) {
	SDL_Surface* l = path && path[0] ? image_load(path) : NULL;
	SDL_Surface* o = SDL_CreateRGBSurfaceWithFormat(0, cart ? LABEL_W : DISC_PX, cart ? LABEL_H : DISC_PX, 32, SDL_PIXELFORMAT_RGBA32);
	if (o) SDL_FillRect(o, NULL, SDL_MapRGBA(o->format, 22, 22, 28, 255));
	if (o && l) {
		SDL_Rect all = outline(l), room = cart ? (SDL_Rect) { LABEL_W / 10, LABEL_H / 8, LABEL_W * 8 / 10, LABEL_H * 6 / 8 } : (SDL_Rect) { DISC_PX * 22 / 100, DISC_PX * 9 / 100, DISC_PX * 56 / 100, DISC_PX * 25 / 100 };
		float k = SDL_min((float) room.w / all.w, (float) room.h / all.h);
		SDL_Rect at = { 0, 0, SDL_max(1, (int) (all.w * k)), SDL_max(1, (int) (all.h * k)) };
		at.x = room.x + (room.w - at.w) / 2, at.y = room.y + (room.h - at.h) / 2;
		SDL_Surface* small = cut(l, all, at.w, at.h);
		if (small) SDL_SetSurfaceBlendMode(small, SDL_BLENDMODE_BLEND), SDL_BlitSurface(small, NULL, o, &at);
		SDL_FreeSurface(small);
	}
	SDL_FreeSurface(l);
	return o;
}

/* ---- kept, and fetched */
static pthread_mutex_t L = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t C = PTHREAD_COND_INITIALIZER;
typedef struct Want {
	struct Want* next;
	const char* sys;
	char code[40], picture[64];
} Want;
static Want* wants;
static char dir[1100], server[200];
static bool on, paused, running, noAnswer;

static bool there(const char* path) {
	struct stat st;
	return stat(path, &st) == 0;
}
static bool is_cart(const char* sys) {
	return !strcmp(sys, "snes");
}
/* RetroDS/art/<system>/<CODE>/disc.jpg, or label.jpg for a cartridge */
static void kept_path(const char* sys, const char* code, const char* ext, char* out, size_t n) {
	snprintf(out, n, "%s/%s/%s/%s.%s", dir, sys, code, is_cart(sys) ? "label" : "disc", ext);
}
static void make_folder(const char* sys, const char* code) {
	char p[1200];
	snprintf(p, sizeof p, "%s/%s/%s", dir, sys, code);
	mkdirs(p);
	/* (not among the player's photos in Android's gallery) */
	snprintf(p, sizeof p, "%s/.nomedia", dir);
	FILE* f = there(p) ? NULL : fopen(p, "w");
	if (f) fclose(f);
}
static unsigned table_stamp(void) {
	return (unsigned) hash(0xcbf29ce484222325ull, "") ^ (unsigned) (launchboxTableEnd - launchboxTable) ^ (unsigned) u64(launchboxTable + 12);
}

static void none_kept(const char* sys, const char* code, const char* why) {
	char p[1200];
	kept_path(sys, code, "none", p, sizeof p);
	FILE* f = fopen(p, "w");
	if (f) fprintf(f, "%u\n%s\n", table_stamp(), why), fclose(f);
}
static bool none_known(const char* sys, const char* code) {
	char p[1200];
	unsigned was = 0;
	kept_path(sys, code, "none", p, sizeof p);
	FILE* f = fopen(p, "r");
	if (!f) return false;
	if (fscanf(f, "%u", &was) != 1) was = 0;
	fclose(f);
	return was == table_stamp();
}

static bool keep(const char* sys, const char* code, const SDL_Surface* s) {
	char p[1200], tmp[1210];
	kept_path(sys, code, "jpg", p, sizeof p);
	snprintf(tmp, sizeof tmp, "%s.part", p);
	unsigned char* rgb = malloc((size_t) s->w * s->h * 3);
	if (!rgb) return false;
	/* (see-through, a disc's hole: the dark under it) */
	for (int y = 0; y < s->h; ++y)
		for (int x = 0; x < s->w; ++x) {
			const Uint8* q = (const Uint8*) s->pixels + y * s->pitch + x * 4;
			for (int c = 0; c < 3; ++c) rgb[((size_t) y * s->w + x) * 3 + c] = (unsigned char) ((q[c] * q[3] + 40 * (255 - q[3])) / 255);
		}
	bool ok = stbi_write_jpg(tmp, s->w, s->h, 3, rgb, 92) && rename(tmp, p) == 0;
	if (!ok) remove(tmp);
	free(rgb);
	return ok;
}

static void fetch(const Want* w) {
	char url[300], raw[1200], err[200] = "";
	snprintf(url, sizeof url, "%s/%s", server, w->picture);
	make_folder(w->sys, w->code);
	kept_path(w->sys, w->code, "scan", raw, sizeof raw);
	int code = http_request(url, UA, NULL, 60, raw, NULL, NULL, err, sizeof err, NULL);
	if (code / 100 != 2) {
		remove(raw);
		fprintf(stderr, "disc pictures: %s: %d%s%s\n", w->code, code, err[0] ? ", " : "", err);
		if (code == 404 || code == 410) {
			none_kept(w->sys, w->code, "not there");
		} else {
			/* (no answer, or a no: none of the rest is asked for until RetroDS starts again) */
			pthread_mutex_lock(&L);
			noAnswer = true;
			pthread_mutex_unlock(&L);
		}
		return;
	}
	SDL_Surface* scan = image_load(raw);
	SDL_Surface* s = scan ? gamepic_prepare(scan, is_cart(w->sys)) : NULL;
	bool ok = s && keep(w->sys, w->code, s);
	fprintf(stderr, "disc pictures: %s: %s, %dx%d, %s\n", w->code, w->picture, scan ? scan->w : 0, scan ? scan->h : 0, ok ? "kept" : !scan ? "couldn't be read" : !s ? "not a picture of one straight on" : "couldn't be written");
	if (!s) none_kept(w->sys, w->code, w->picture);
	SDL_FreeSurface(scan), SDL_FreeSurface(s);
	remove(raw);
}

static void* worker(void* arg) {
	(void) arg;
	for (;;) {
		pthread_mutex_lock(&L);
		while (!wants || paused || !on || noAnswer) pthread_cond_wait(&C, &L);
		Want* w = wants;
		wants = w->next;
		pthread_mutex_unlock(&L);
		char p[1200];
		kept_path(w->sys, w->code, "jpg", p, sizeof p);
		if (!there(p) && !none_known(w->sys, w->code)) fetch(w), SDL_Delay(BETWEEN_MS); /* (asked for again while it was fetched) */
		free(w);
	}
	return NULL;
}

void gamepic_init(const Config* c) {
	const char* test = getenv("RETRODS_LAUNCHBOX_URL"); /* (the tests' own server) */
	pthread_mutex_lock(&L);
	snprintf(dir, sizeof dir, "%s/art", c->assetDir);
	snprintf(server, sizeof server, "%s", test ? test : SERVER);
	/* (a scripted run asks nobody for anything) */
	on = c->launchbox && (test || !ui_scripted());
	pthread_cond_signal(&C);
	pthread_mutex_unlock(&L);
}

void gamepic_pause(bool p) {
	pthread_mutex_lock(&L);
	paused = p;
	pthread_cond_signal(&C);
	pthread_mutex_unlock(&L);
}

void gamepic_want(const char* code, const char* path, bool first) {
	const char* sys = on && !noAnswer && code && code[0] ? system_of(path) : NULL;
	if (!sys) return;
	char p[1200], picture[64];
	kept_path(sys, code, "jpg", p, sizeof p);
	if (there(p)) return;
	kept_path(sys, code, "png", p, sizeof p);
	if (there(p) || none_known(sys, code) || !gamepic_picture(path, picture, sizeof picture)) return;
	pthread_mutex_lock(&L);
	/* already asked for: only its turn changes */
	Want** at = &wants;
	Want* w = NULL;
	while (*at && strcmp((*at)->code, code)) at = &(*at)->next;
	if (*at) {
		if (first) w = *at, *at = w->next;
	} else if ((w = calloc(1, sizeof *w))) {
		snprintf(w->code, sizeof w->code, "%s", code);
		snprintf(w->picture, sizeof w->picture, "%s", picture);
		w->sys = sys;
	}
	if (w) {
		if (first) at = &wants;
		w->next = *at, *at = w;
	}
	if (wants && !running) {
		pthread_t t;
		running = pthread_create(&t, NULL, worker, NULL) == 0;
		if (running) pthread_detach(t);
	}
	pthread_cond_signal(&C);
	pthread_mutex_unlock(&L);
}

SDL_Surface* gamepic_load(const char* code, const char* path, const char* logo, bool* own) {
	char p[1200];
	const char* sys = system_of(path);
	bool cart = sys && is_cart(sys);
	SDL_Surface* s = NULL;
	/* (a .png: one the player put there) */
	for (int i = 0; i < 2 && !s && sys && code && code[0]; ++i) {
		kept_path(sys, code, i ? "jpg" : "png", p, sizeof p);
		if (there(p)) s = image_load(p);
	}
	*own = s != NULL;
	if (!s) s = of_logo(logo, cart);
	if (s && cart) round_corners(s);
	return s;
}
