/* Resident Evil Code: Veronica's second screen in a play session (CV-1 on,
 * docs/games/code-veronica.md): the map, the weapon in hand, the items and
 * the VMU on one page. src/recv_page.c makes its pictures from the disc,
 * src/recv.c reads the game and plays a touch through the game's own item
 * screen: nothing is written to the game. The rest of a Dreamcast game's
 * session (its picture, options, screen) is game_dc.c's. */
#include "game_screens.h"
#include "i18n.h"
#include "recv_page.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#define SMALL_W 620        /* the page's least size, in the game's pixels */
#define SMALL_H 480
#define DRAG 12            /* the screen's pixels a finger moves before it's a drag */
#define FADES_IN 18        /* frames until the game's picture is back after its item screen */
#define CLOSEST 4.0f

static RecvArt* art;
static RecvState st;

/* what the player looks at */
static RecvFloor viewed = { -1, 0 };
static int viewedRoom = -1; /* the player's room as the floor was chosen: a new one shows its own floor */
static float zoom = 1, panX, panZ;

/* the page as it was last drawn, and its pictures */
static RecvPage page;
static RecvPlaces at;
static RecvMap map;
static int k, uw, uh, ox, oy; /* the page's pixel, its size in them, its corner on the screen */
static uint32_t *pagePx, *mapPx;
static SDL_Texture *pageTex[2], *mapTex[2], *iconTex[2], *heldTex[2];
static bool pageNew[2], mapNew[2], iconNew[2], heldNew[2];
static int mapW, mapH;
static uint64_t mapSum;       /* of what's in mapPx */
static RecvItem iconOf;
static int iconW;
static uint32_t iconPx[RECV_ICON_W * RECV_ICON_H];
static int beat;              /* the time of what changes by itself, in steps of four frames */

/* the finger */
static enum { NO_FINGER, ON_ITEM, ON_MAP } finger;
static int fromPlace, downX, downY, fingerX, fingerY;
static bool lifted;
static int boxFor;            /* the command box is up for this place, 0 no */
static int boxRow = -1;
static int joining;           /* COMBINE was chosen for this one: the next tapped goes with it */
static RecvTouch touch;

/* the game's picture as it was, over its item screen while a touch is played */
static uint32_t* held;
static int heldW, heldH, heldFor;

static void forget_finger(void) {
	finger = NO_FINGER;
	lifted = false;
	boxFor = joining = 0;
	boxRow = -1;
}

static void let_go(void) {
	forget_finger();
	touch = (RecvTouch) { 0 };
	heldFor = 0;
}

static void rc_textures(void) {
	for (int i = 0; i < 2; ++i) pageNew[i] = mapNew[i] = iconNew[i] = heldNew[i] = true;
	ui_free_image(pageTex);
	ui_free_image(mapTex);
	ui_free_image(iconTex);
	ui_free_image(heldTex);
}

static void rc_close(void) {
	rc_textures();
	recv_art_free(art);
	art = NULL;
	recv_map_free(&map);
	free(pagePx);
	free(mapPx);
	free(held);
	pagePx = mapPx = held = NULL;
	uw = uh = k = mapW = mapH = heldW = heldH = 0;
	mapSum = 0;
	memset(&st, 0, sizeof st);
	memset(&page, 0, sizeof page);
	memset(&iconOf, 0, sizeof iconOf);
	viewed.map = -1, viewedRoom = -1;
	zoom = 1, panX = panZ = 0;
	let_go();
}

/* False: another version, or files that can't be read: its VMU, as every
 * Dreamcast game's */
static bool rc_open(const char* rom, const char* code) {
	(void) code;
	rc_close();
	const uint64_t t0 = SDL_GetPerformanceCounter();
	art = recv_art_open(rom);
	if (!art) {
		fprintf(stderr, "Code: Veronica: the disc isn't the one its page is made for: the VMU only\n");
		return false;
	}
	fprintf(stderr, "second screen: drawn by RetroDS (Code: Veronica's map, items and VMU; read in %.0f ms)\n", (double) (SDL_GetPerformanceCounter() - t0) * 1000 / (double) SDL_GetPerformanceFrequency());
	return true;
}

/* ---- CV-6: a touch, played by the game */
static bool playing_touch(void) { return touch.phase != RECV_CLOSED; }

static void hold_picture(void) {
	if (heldW != emu.w || heldH != emu.h) {
		free(held);
		held = malloc((size_t) emu.w * emu.h * 4);
		heldW = held ? emu.w : 0, heldH = held ? emu.h : 0;
		ui_free_image(heldTex);
	}
	if (held) memcpy(held, emu.fb, (size_t) heldW * heldH * 4);
	heldNew[0] = heldNew[1] = true;
	heldFor = held ? FADES_IN : 0;
}

static uint32_t rc_keys(uint32_t keys) {
	if (!art || !playing_touch()) {
		if (heldFor > 0) --heldFor;
		return keys;
	}
	const RecvPhase was = touch.phase;
	if (was == RECV_OPENING && !heldFor && recv_item_screen(&emu)) hold_picture(); /* (it has just begun to go dark) */
	keys = recv_touch(&emu, &touch, keys);
	if (touch.phase == RECV_SHOWING) heldFor = 0; /* (CHECK: the game shows it) */
	if (was != touch.phase && !playing_touch()) {
		static const char* const ENDS[] = { "done", "not now: the game doesn't open its item screen", "lost: the buttons are the player's" };
		fprintf(stderr, "CV-6: the touch: %s\n", ENDS[touch.end]);
		if (touch.end != RECV_DONE) heldFor = 0;
		forget_finger();
	}
	return keys;
}

static void ask(RecvOp op, int from, int to) {
	static const char* const OPS[] = { "nothing", "equip", "use", "combine", "check" };
	fprintf(stderr, "CV-6: %s %d%s\n", OPS[op], from, op == RECV_COMBINE ? " with another" : "");
	recv_touch_ask(&touch, &st, op, from, to);
	touch.hold = false;
	forget_finger();
}

/* ---- the page now */
static bool fits_page(int s) {
	const SDL_Rect r = screens[s].rect;
	int n = r.w / SMALL_W < r.h / SMALL_H ? r.w / SMALL_W : r.h / SMALL_H;
	if (n < 1) n = 1;
	const int w = r.w / n, h = r.h / n;
	ox = (r.w - w * n) / 2, oy = (r.h - h * n) / 2;
	if (n == k && w == uw && h == uh) return pagePx != NULL;
	k = n, uw = w, uh = h;
	free(pagePx);
	pagePx = malloc((size_t) w * h * 4);
	ui_free_image(pageTex);
	memset(&page, 0xFF, sizeof page); /* (drawn again) */
	return pagePx != NULL;
}

static bool in(RecvRect r, int x, int y) {
	return r.w && x >= r.x && y >= r.y && x < r.x + r.w && y < r.y + r.h;
}
static int place_under(int x, int y) {
	for (int i = RECV_LIGHTER; i < RECV_LIST + RECV_SLOTS; ++i) {
		if (in(at.cell[i], x, y)) return i;
	}
	return 0;
}
static int ux(int x) { return (x - ox) / k; }
static int uy(int y) { return (y - oy) / k; }

/* what letting the lifted item go here does: the word for it, and where to say it */
static int would(int* over, RecvRect* where) {
	const int x = ux(fingerX), y = uy(fingerY), to = place_under(x, y);
	const RecvItem it = st.item[fromPlace];
	*over = 0;
	if (to >= RECV_LIST && to != fromPlace && fromPlace >= RECV_LIST && recv_fits(art, it, st.item[to])) {
		*over = to;
		*where = (RecvRect) { at.cell[to].x + at.cell[to].w / 2, at.cell[to].y + at.cell[to].h + 18, 0, 0 };
		return RECV_WORD_COMBINE;
	}
	if (in(at.vmu, x, y) && !recv_is_weapon(art, it)) {
		*where = (RecvRect) { at.vmu.x + at.vmu.w / 2, at.vmu.y - 30, 0, 0 };
		return RECV_WORD_USE;
	}
	if (in(at.hand, x, y) && recv_is_weapon(art, it) && fromPlace != st.hand) {
		*where = (RecvRect) { at.hand.x + at.hand.w / 2, at.hand.y + at.hand.h + 30, 0, 0 };
		return RECV_WORD_EQUIP;
	}
	return 0;
}

static uint64_t sum(uint64_t h, const void* p, size_t n) {
	const uint8_t* b = p;
	for (size_t i = 0; i < n; ++i) h = (h ^ b[i]) * 1099511628211ull;
	return h;
}

/* the page's state from the game's and the finger's */
static void rc_page(void) {
	static RecvPage now;
	memset(&now, 0, sizeof now);
	memcpy(now.item, st.item, sizeof now.item);
	now.places = st.places, now.hand = st.hand, now.row = -1;
	now.grid = !strcmp(cfg->recvBackdrop, "grid");
	const RecvFloor here = recv_floor_of(art, &st);
	const int room = st.stage * 100 + st.room;
	if (room != viewedRoom || viewed.map < 0) {
		/* (the player went on: their floor again, close up only if they still are on it) */
		if (here.map != viewed.map || here.floor != viewed.floor) zoom = 1, panX = panZ = 0;
		viewed = here, viewedRoom = room;
	}
	now.floor = viewed;
	if (now.floor.map >= 0 && (!recv_map(art, &st, now.floor, &map) || !map.rooms)) now.floor.map = -1;
	for (int i = 0; i < 4 && now.floor.map >= 0; ++i) now.ways[i] = recv_floor_next(art, &st, now.floor, (RecvWay) i).map >= 0;
	now.name = joining ? joining : boxFor ? boxFor : finger == ON_ITEM ? fromPlace : st.hand;
	if (finger == ON_ITEM && lifted) {
		now.picked = fromPlace, now.lifted = true;
		now.word = would(&now.over, &now.wordAt);
		if (now.over) now.name = now.over;
	} else if (finger == ON_ITEM) now.over = fromPlace;
	else if (joining) now.picked = joining;
	else if (boxFor) now.over = now.box = boxFor, now.row = boxRow;
	if (memcmp(&now, &page, sizeof page)) {
		page = now;
		recv_page_places(art, &page, uw, uh, &at);
		recv_page_draw(art, &page, uw, uh, pagePx);
		pageNew[0] = pageNew[1] = true;
	}
}

static void rc_map_picture(void) {
	const int w = at.map.w * k, h = at.map.h * k;
	if (w != mapW || h != mapH) {
		free(mapPx);
		mapPx = malloc((size_t) w * h * 4);
		mapW = mapPx ? w : 0, mapH = mapPx ? h : 0;
		ui_free_image(mapTex);
		mapSum = 0;
	}
	if (!mapPx) return;
	const RecvLook l = recv_look(&map, w, h, zoom, panX, panZ, k);
	uint64_t now = sum(1469598103934665603ull, &l, sizeof l);
	for (int i = 0; i < map.n; ++i) {
		if (map.tri[i].color < RECV_ALIVE) now = sum(now, &map.tri[i], offsetof(RecvTri, color) + 1);
	}
	if (now == mapSum) return;
	recv_map_draw(art, &map, &l, w, h, k, mapPx);
	mapSum = now;
	mapNew[0] = mapNew[1] = true;
}

static void rc_tick(void) {
	if (!art) return;
	recv_read(&emu, &st);
	beat = (int) (frameCount / 4 % 1024);
	if (!st.playing && playing_touch()) let_go();
}

/* a texture w x h with px in it, on every view */
static void send(SDL_Texture* tex[2], bool new_[2], const uint32_t* px, int w, int h, SDL_BlendMode blend, SDL_ScaleMode scale) {
	for (int i = 0; i < nViews; ++i) {
		if (!tex[i]) {
			tex[i] = native_texture(i, w, h, blend);
			if (!tex[i]) continue;
			SDL_SetTextureScaleMode(tex[i], scale);
			new_[i] = true;
		}
		if (new_[i]) ui_update_texture(tex[i], px, w * 4), new_[i] = false;
	}
}

static SDL_Color color_of(uint32_t c) {
	return (SDL_Color) { (Uint8) c, (Uint8) (c >> 8), (Uint8) (c >> 16), 255 };
}

/* what of the map changes with time: the player, the marks, the locked doors */
static void draw_alive(int s, SDL_Rect r) {
	const RecvLook l = recv_look(&map, r.w, r.h, zoom, panX, panZ, k);
	for (int i = 0; i < map.n; ++i) {
		const RecvTri* t = &map.tri[i];
		if (t->color < RECV_ALIVE) continue;
		SDL_FPoint p[4];
		for (int j = 0; j < 3; ++j) p[j] = (SDL_FPoint) { (float) r.x + (float) r.w / 2 + (t->x[j] - l.x) * l.sx, (float) r.y + (float) r.h / 2 + (t->z[j] - l.z) * l.sz };
		p[3] = p[2];
		ui_fill_quad(s, p, color_of(recv_map_color(art, t->color, beat * 4)));
	}
}

static void draw_signs(int s) {
	/* the arrows, which nod, and the needle, which turns (FsprArrowDraw, FsubCompass) */
	const SDL_Color green = { 0, 128, 0, 255 };
	const float nod = 1.9f * sinf((float) (beat * 4 * 910 % 32768) * (float) (M_PI / 32768));
	for (int i = 0; i < 4; ++i) {
		const RecvRect r = at.arrow[i];
		if (!r.w) continue;
		const float cx = (float) (r.x + r.w / 2), cy = (float) (r.y + r.h / 2);
		const float dx = i == RECV_LEFT ? -1 : i == RECV_RIGHT ? 1 : 0, dy = i == RECV_UP ? -1 : i == RECV_DOWN ? 1 : 0;
		const float mx = cx + dx * nod, my = cy + dy * nod;
		SDL_FPoint p[4] = { { mx + dx * 8, my + dy * 8 }, { mx - dx * 7 + dy * 15, my - dy * 7 + dx * 15 }, { mx - dx * 7 - dy * 15, my - dy * 7 - dx * 15 } };
		for (int j = 0; j < 3; ++j) p[j].x = p[j].x * (float) k + (float) ox, p[j].y = p[j].y * (float) k + (float) oy;
		p[3] = p[2];
		ui_fill_quad(s, p, green);
	}
	const float cx = (float) (at.compass.x + at.compass.w / 2), cy = (float) (at.compass.y + at.compass.h / 2), wide = cosf((float) (beat * 4 * 1456 % 65536) * (float) (M_PI / 32768));
	SDL_FPoint n[4] = { { cx, cy + 30 }, { cx - 12 * wide, cy + 22 }, { cx, cy - 30 }, { cx + 12 * wide, cy + 22 } };
	for (int j = 0; j < 4; ++j) n[j].x = n[j].x * (float) k + (float) ox, n[j].y = n[j].y * (float) k + (float) oy;
	ui_fill_quad(s, n, green);
}

static bool page_on(void) { return art && st.playing && nScreens == 2; }

static bool rc_draw(int s) {
	if (!page_on() || !fits_page(s)) return false;
	rc_page();
	const SDL_Rect r = screens[s].rect;
	ui_fill(s, (SDL_Rect) { 0, 0, r.w, r.h }, (SDL_Color) { 0, 0, 0, 255 });
	if (at.map.w) {
		rc_map_picture();
		const SDL_Rect to = { ox + at.map.x * k, oy + at.map.y * k, at.map.w * k, at.map.h * k };
		if (mapPx) {
			send(mapTex, mapNew, mapPx, mapW, mapH, SDL_BLENDMODE_NONE, SDL_ScaleModeNearest);
			ui_image_part(s, mapTex, (SDL_Rect) { 0, 0, mapW, mapH }, to);
			draw_alive(s, to);
		}
	}
	send(pageTex, pageNew, pagePx, uw, uh, SDL_BLENDMODE_BLEND, SDL_ScaleModeNearest);
	ui_image_part(s, pageTex, (SDL_Rect) { 0, 0, uw, uh }, (SDL_Rect) { ox, oy, uw * k, uh * k });
	if (at.map.w && !at.box.w) draw_signs(s);
	draw_vmu_at(s, ox + at.vmu.x * k, oy + at.vmu.y * k, at.vmu.w * k / VMU_W);
	if (page.word && page.word == RECV_WORD_USE) {
		/* (the green frame round the VMU: the game's color, as thick as its frames) */
		const SDL_Rect v = { ox + (at.vmu.x - 4) * k, oy + (at.vmu.y - 4) * k, (at.vmu.w + 8) * k, (at.vmu.h + 8) * k };
		const SDL_Color g = { 0, 160, 0, 255 };
		ui_fill(s, (SDL_Rect) { v.x, v.y, v.w, 2 * k }, g);
		ui_fill(s, (SDL_Rect) { v.x, v.y + v.h - 2 * k, v.w, 2 * k }, g);
		ui_fill(s, (SDL_Rect) { v.x, v.y, 2 * k, v.h }, g);
		ui_fill(s, (SDL_Rect) { v.x + v.w - 2 * k, v.y, 2 * k, v.h }, g);
	}
	if (finger == ON_ITEM && lifted) {
		const RecvItem it = st.item[fromPlace];
		if (memcmp(&it, &iconOf, sizeof it)) iconOf = it, iconW = recv_icon(art, it, iconPx), iconNew[0] = iconNew[1] = true;
		send(iconTex, iconNew, iconPx, RECV_ICON_W, RECV_ICON_H, SDL_BLENDMODE_BLEND, SDL_ScaleModeNearest);
		/* (above the finger, to be seen) */
		ui_image_part(s, iconTex, (SDL_Rect) { 0, 0, iconW, RECV_ICON_H }, (SDL_Rect) { fingerX - iconW * k / 2, fingerY - RECV_ICON_H * k * 3 / 4, iconW * k, RECV_ICON_H * k });
	}
	if (SHADER_ON) ui_shader_over(s, (SDL_Rect) { 0, 0, r.w, r.h }, uh);
	return true;
}

/* CV-7: the game's picture stays as it was while its item screen is behind it */
static void rc_over_game(int s, SDL_Rect img, bool covers) {
	if (!covers || heldFor <= 0 || !held) return;
	send(heldTex, heldNew, held, heldW, heldH, SDL_BLENDMODE_NONE, SDL_ScaleModeLinear);
	ui_image_part(s, heldTex, (SDL_Rect) { 0, 0, heldW, heldH }, img);
}

/* ---- the finger */
static void show_floor(RecvFloor f) {
	viewed = f;
	zoom = 1, panX = panZ = 0;
}

static void keep_near(void) {
	/* (no further than the floor's edge as it's first shown) */
	const RecvLook l = recv_look(&map, at.map.w * k, at.map.h * k, 1, 0, 0, k);
	const float mx = (float) (at.map.w * k) / 2 / l.sx * (1 - 1 / zoom), mz = (float) (at.map.h * k) / 2 / l.sz * (1 - 1 / zoom);
	panX = fmaxf(-mx, fminf(mx, panX)), panZ = fmaxf(-mz, fminf(mz, panZ));
}

static void finger_down(int x, int y) {
	const int place = place_under(x, y);
	if (boxFor) {
		for (int i = 0; i < 3; ++i) {
			if (in(at.row[i], x, y)) boxRow = i;
		}
		if (boxRow < 0) touch.hold = false, forget_finger(); /* (beside it: put away) */
		return;
	}
	if (joining) {
		if (place >= RECV_LIST && place != joining && recv_fits(art, st.item[joining], st.item[place])) ask(RECV_COMBINE, joining, place);
		else touch.hold = false, forget_finger();
		return;
	}
	if (playing_touch()) return; /* (the last one isn't over) */
	if (place && st.item[place].id) {
		if (recv_item_screen(&emu)) return; /* (the player has the game's own open) */
		finger = ON_ITEM, fromPlace = place, lifted = false;
		heldFor = 0;
		recv_touch_begin(&touch);
		return;
	}
	for (int i = 0; i < 4; ++i) {
		if (in(at.arrow[i], x, y)) {
			const RecvFloor f = recv_floor_next(art, &st, page.floor, (RecvWay) i);
			if (f.map >= 0) show_floor(f);
			return;
		}
	}
	if (in(at.map, x, y)) finger = ON_MAP;
}

static void finger_up(int x, int y) {
	if (boxFor) {
		const int row = boxRow, place = boxFor;
		if (row < 0) return;
		boxRow = -1;
		if (!in(at.row[row], x, y)) return;
		if (row == 0) ask(RECV_USE, place, 0);
		else if (row == 1) ask(RECV_CHECK, place, 0);
		else if (place >= RECV_LIST) boxFor = 0, joining = place;
		return;
	}
	if (finger == ON_MAP) finger = NO_FINGER;
	if (finger != ON_ITEM) return;
	const RecvItem it = st.item[fromPlace];
	if (lifted) {
		RecvRect where;
		int over;
		const int w = would(&over, &where);
		if (w == RECV_WORD_COMBINE) ask(RECV_COMBINE, fromPlace, over);
		else if (w == RECV_WORD_USE) ask(RECV_USE, fromPlace, 0);
		else if (w == RECV_WORD_EQUIP) ask(RECV_EQUIP, fromPlace, 0);
		else touch.hold = false, forget_finger();
	} else if (recv_is_weapon(art, it)) {
		ask(RECV_EQUIP, fromPlace, 0);
	} else {
		boxFor = fromPlace;
		finger = NO_FINGER;
	}
}

static int rc_touch(const Pointer* p) {
	static float span0, zoom0;
	if (!page_on() || !k || p->screen != 1 - game_screen()) return 0;
	const int x = ux(p->x), y = uy(p->y);
	if (p->kind == 4 && at.map.w) { /* CV-4: two fingers on the map */
		if (finger == ON_ITEM) return 1;
		const float mx = (float) p->x - (float) (ox + at.map.x * k) - (float) (at.map.w * k) / 2, mz = (float) p->y - (float) (oy + at.map.y * k) - (float) (at.map.h * k) / 2;
		if (span0 <= 0) span0 = p->span, zoom0 = zoom;
		const RecvLook l = recv_look(&map, at.map.w * k, at.map.h * k, zoom, panX, panZ, k);
		const float gx = panX + mx / l.sx, gz = panZ + mz / l.sz; /* (the ground between the fingers stays there) */
		zoom = fmaxf(1, fminf(CLOSEST, zoom0 * p->span / span0));
		const RecvLook l2 = recv_look(&map, at.map.w * k, at.map.h * k, zoom, panX, panZ, k);
		panX = gx - mx / l2.sx, panZ = gz - mz / l2.sz;
		keep_near();
		finger = ON_MAP;
		fingerX = p->x, fingerY = p->y;
		return 2;
	}
	span0 = 0;
	if (p->kind == 1) {
		downX = fingerX = p->x, downY = fingerY = p->y;
		finger_down(x, y);
	} else if (p->kind == 2) {
		fingerX = p->x, fingerY = p->y;
		finger_up(x, y);
	} else if (p->kind == 3) {
		if (finger == ON_MAP && zoom > 1) {
			const RecvLook l = recv_look(&map, at.map.w * k, at.map.h * k, zoom, panX, panZ, k);
			panX -= (float) (p->x - fingerX) / l.sx, panZ -= (float) (p->y - fingerY) / l.sz;
			keep_near();
		}
		fingerX = p->x, fingerY = p->y;
		if (finger == ON_ITEM && !lifted && (abs(p->x - downX) > DRAG || abs(p->y - downY) > DRAG)) lifted = true;
	} else if (p->kind == 5) {
		finger = ON_MAP;
		fingerX = p->x, fingerY = p->y;
	}
	return 2;
}
static bool rc_pinch(void) { return page_on() && finger != ON_ITEM; }

/* a state saved in the middle of a touch has the game's item screen up: the
 * one who loads it gets it closed */
static void rc_state_save(Blob* b) {
	const uint32_t on = playing_touch();
	if (on) blob_section(b, "RCVT", &on, sizeof on);
}
static void rc_state_load(const uint8_t* b, size_t n, bool replay) {
	(void) replay;
	let_go();
	uint32_t size = 0;
	if (blob_find(b, n, "RCVT", &size)) touch = (RecvTouch) { .phase = RECV_READY };
	viewedRoom = -1;
}

/* ---- the module (modules.h) */
static const char* const recvSettings[] = { "recv_backdrop", NULL };
const GameModule recvModule = {
	.sys = SYS_DC,
	.ids = { "T1204N", "T1204N-2" }, /* USA, disc 1 and 2 */
	.name = "Resident Evil Code: Veronica",
	.title = "Resident Evil Code: Veronica",
	.helpTitle = "Resident Evil Code: Veronica",
	.help = N_("The map of where you've been, the weapon in hand with its ammo, your items and the VMU, on one page. Tap a weapon to take it in hand, drag an item onto another to combine them, or onto the VMU to use it. The game does it itself, and is paused meanwhile."),
	.secondScreen = true,
	.logoScreen = true,
	.settings = recvSettings,
	.open = rc_open,
	.close = rc_close,
	.textures = rc_textures,
	.keys = rc_keys,
	.tick = rc_tick,
	.draw = rc_draw,
	.draw_over_game = rc_over_game,
	.touch = rc_touch,
	.pinch = rc_pinch,
	.state_save = rc_state_save,
	.state_load = rc_state_load,
	.restart = let_go,
};
