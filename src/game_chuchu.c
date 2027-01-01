/* ChuChu Rocket!'s two screens in a play session (CCR-1 on,
 * docs/games/chuchu-rocket.md): while a board is up, that board on the second
 * screen, cut from the game's own picture and as large as fits. A finger put on
 * a tile brings player 1's cursor there; slid, it lays an arrow that way: the
 * game's own button, pressed with its cursor held on that tile. The game's
 * screen then has what else the game shows (CCR-9 on), put together from the
 * disc's pictures (chuchu_art.c). Elsewhere the game as it is, and the VMU. */
#include "chuchu.h"
#include "chuchu_art.h"
#include "game_screens.h"
#include "i18n.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#define ARROW_KEYS (K_X | K_B | K_Y | K_A) /* the pad's Y, A, X and B: up, down, left, right */
/* The game looks at the pad and its cursor every other frame: an arrow's
 * button is held for three of ours, and let go for two before the next */
#define PRESS 3
#define APART 2
#define POINT 2
/* how far a finger slides, in tiles, before it says a way; nearly diagonal, it has to go further */
#define SLIDE 0.3f
#define SLIDE_SURE 0.7f
#define CLEAR_WAY 1.25f
/* frames after a board goes that a touch is still taken for one of its last (CCR-6) */
#define AFTER 60

typedef struct {
	int col, row;
	uint32_t key; /* 0: the cursor alone */
} Act;

static ChuState st;
static Act acts[8];      /* to do, the first one now */
static int nActs, held;  /* held: frames the first one has had */
static int apart = APART;/* frames since an arrow's button was down */
static int after;        /* frames left of AFTER */
static struct {
	bool down, used;     /* used: this touch has laid its arrow */
	float x, y;          /* where it came down, in tiles */
	int col, row;
} finger;

/* ---- the game's screen (CCR-9) */
static char disc[1100];
static ChuArt* art;
static int artLanguage = -1; /* the one loaded, or tried */
static SDL_Texture* artTex[2];
/* A piece of the game's picture kept after it has gone from there: a puzzle's
 * name, and the board as a run failed (CCR-10) */
typedef struct {
	uint32_t* px;
	int w, h;
	SDL_Texture* tex[2];
	bool old[2];  /* px is newer than the texture */
} Kept;
static Kept name, lastTry;
static int shownStage = -1;  /* the stage they're of */
static bool tryKept;         /* this failed run's */
#define CIRCLED 45           /* frames after a run fails: the game's red circle has closed in */
static int computer;         /* a bit a player's box that says it's the computer's */

static void kept_drop(Kept* k) {
	free(k->px);
	k->px = NULL;
}
static void kept_textures_drop(Kept* k) {
	ui_free_image(k->tex);
	k->old[0] = k->old[1] = true;
}
/* a rectangle of the game's picture, in its own pixels */
static SDL_Rect in_picture(ChuRect r) {
	const float k = emu.h / 480.0f, kx = k * ((float) emu.w / emu.h) / ((float) picW / picH);
	SDL_Rect p = { (int) lroundf(r.x * kx), (int) lroundf(r.y * k), (int) lroundf(r.w * kx), (int) lroundf(r.h * k) }, all = { 0, 0, emu.w, emu.h }, in;
	return SDL_IntersectRect(&p, &all, &in) ? in : (SDL_Rect) { 0 };
}
static void keep(Kept* k, ChuRect r) {
	const SDL_Rect p = in_picture(r);
	if (!emu.fb || p.w <= 0 || p.h <= 0) return;
	if (!k->px || k->w != p.w || k->h != p.h) {
		kept_drop(k), kept_textures_drop(k);
		if (!(k->px = malloc((size_t) p.w * p.h * 4))) return;
		k->w = p.w, k->h = p.h;
	}
	for (int y = 0; y < p.h; ++y) memcpy(k->px + (size_t) y * p.w, emu.fb + (size_t) (p.y + y) * emu.w + p.x, (size_t) p.w * 4);
	for (size_t i = 0; i < (size_t) p.w * p.h; ++i) k->px[i] |= 0xFF000000u;
	k->old[0] = k->old[1] = true;
}
static bool kept_ready(Kept* k) {
	for (int i = 0; k->px && i < nViews; ++i) {
		if (!k->tex[i]) k->tex[i] = native_texture(i, k->w, k->h, SDL_BLENDMODE_BLEND), k->old[i] = true;
		if (!k->tex[i]) return false;
		if (k->old[i]) ui_update_texture(k->tex[i], k->px, k->w * 4), k->old[i] = false;
	}
	return k->px != NULL;
}

/* how wide the game's picture is in its 480 lines */
static float wide(void) {
	return 480.0f * picW / picH;
}
/* a pixel of it, at a place of its 640 (the middle stays the middle in widescreen) */
static uint32_t pixel(float x, float y) {
	const SDL_Rect p = in_picture((ChuRect) { wide() / 2 - 320 + x, y, 2, 2 });
	return emu.fb && p.w > 0 ? emu.fb[(size_t) p.y * emu.w + p.x] : 0;
}
static bool near_color(uint32_t p, int r, int g, int b) {
	return abs((int) (p & 255) - r) < 40 && abs((int) (p >> 8 & 255) - g) < 40 && abs((int) (p >> 16 & 255) - b) < 40;
}

/* the puzzle's name in its frame, where the game has it while it's played */
static const ChuRect NAME = { 316, 365, 278, 34 };
/* it's there and nothing lies over it: its dark blue frame is whole */
static bool name_clear(void) {
	if (!st.play || !st.planning || st.row > CHU_ROWS - 3) return false;
	for (int i = 0; i < 12; ++i) {
		const float x = NAME.x + 24 + i * 21;
		if (!near_color(pixel(x, NAME.y + 1), 57, 41, 121) || !near_color(pixel(x, NAME.y + 32), 57, 41, 121)) return false;
	}
	return true;
}

/* what's round its rounded frame, the board's fence and the arrows' panel, left out */
static void name_keep(void) {
	keep(&name, (ChuRect) { NAME.x + wide() / 2 - 320, NAME.y, NAME.w, NAME.h });
	for (int y = 0; name.px && y < name.h; ++y) {
		uint32_t* row = name.px + (size_t) y * name.w;
		for (int x = 0; x < name.w / 8 && !near_color(row[x], 57, 41, 121); ++x) row[x] = 0;
		for (int x = name.w - 1; x > name.w - name.w / 8 && !near_color(row[x], 57, 41, 121); --x) row[x] = 0;
	}
}

/* the pieces kept, and what the boxes say, as the game goes on */
static void keep_up(void) {
	const int stage = st.game == CHU_PUZZLE ? st.stage : -1;
	if (stage != shownStage) shownStage = stage, kept_drop(&name), kept_drop(&lastTry);
	if (stage >= 0) {
		if (!name.px && name_clear()) name_keep();
		if (!st.failed) tryKept = false;
		if (st.failed >= CIRCLED && !tryKept) {
			tryKept = true;
			ChuRect tile;
			keep(&lastTry, chu_board(wide(), &tile));
		}
	}
	if (st.game != CHU_BATTLE && st.game != CHU_TEAM) {
		computer = 0;
	} else if (st.play) {
		/* (a light plate under the name; the crowns and cursors over it come and go) */
		static const short AT[2][CHU_PLAYERS][2] = { { { 150, 376 }, { 272, 376 }, { 394, 376 }, { 516, 376 } }, { { 140, 392 }, { 500, 392 }, { 140, 425 }, { 500, 425 } } };
		for (int i = 0; i < CHU_PLAYERS; ++i) {
			int light = 0;
			for (int k = 0; k < 7; ++k) light += near_color(pixel(AT[st.game == CHU_TEAM][i][0] + k * 10, AT[st.game == CHU_TEAM][i][1]), 232, 232, 240);
			if (light >= 4) computer |= 1 << i;
		}
	}
}

/* the art in the game's language; false: it can't be had */
static bool art_ready(void) {
	if (artLanguage != st.language) {
		const Uint64 t0 = SDL_GetPerformanceCounter();
		ui_free_image(artTex);
		chu_art_free(art);
		art = chu_art_load(disc, artLanguage = st.language);
		fprintf(stderr, "ChuChu Rocket!: its pictures %s from the disc (language %d), %.0f ms\n", art ? "read" : "can't be read", artLanguage, (SDL_GetPerformanceCounter() - t0) * 1000.0 / SDL_GetPerformanceFrequency());
	}
	for (int i = 0; art && i < nViews; ++i) {
		if (artTex[i]) continue;
		if (!(artTex[i] = native_texture(i, art->w, art->h, SDL_BLENDMODE_BLEND))) return false;
		ui_update_texture(artTex[i], art->px, art->w * 4);
	}
	return art != NULL;
}

/* A page is laid out on PAGE_W x PAGE_H, in the middle of its screen and as large as fits */
#define PAGE_W 853.0f
#define PAGE_H 480.0f
typedef struct { int s; float x, y, k; } Page;
static SDL_Rect on_page(const Page* p, float x, float y, float w, float h) {
	const int x0 = (int) lroundf(p->x + x * p->k), y0 = (int) lroundf(p->y + y * p->k);
	return (SDL_Rect) { x0, y0, (int) lroundf(p->x + (x + w) * p->k) - x0, (int) lroundf(p->y + (y + h) * p->k) - y0 };
}
static void put(const Page* p, int id, float x, float y, float k) {
	const int w = art->at[id].w, h = art->at[id].h;
	ui_image_part_smooth(p->s, artTex, (SDL_Rect) { art->at[id].x, art->at[id].y, w, h }, on_page(p, x, y, w * k, h * k));
}
/* a part of a piece, x and y from the piece's corner */
static void put_part(const Page* p, int id, SDL_Rect part, float x, float y, float k) {
	ui_image_part_smooth(p->s, artTex, (SDL_Rect) { art->at[id].x + part.x, art->at[id].y + part.y, part.w, part.h }, on_page(p, x, y, part.w * k, part.h * k));
}
/* a white piece on white: without its outermost pixels, which smoothing would mix with what's beside it in the art */
static void put_inside(const Page* p, int id, float x, float y, float k) {
	put_part(p, id, (SDL_Rect) { 1, 1, art->at[id].w - 2, art->at[id].h - 2 }, x + k, y + k, k);
}
static void put_kept(const Page* p, Kept* k, float x, float y, float w, float h) {
	if (kept_ready(k)) ui_image_part_smooth(p->s, k->tex, (SDL_Rect) { 0, 0, k->w, k->h }, on_page(p, x, y, w, h));
}
/* a part of the game's picture as it is now, at a place of its 640 */
static void put_live(const Page* p, ChuRect r, float x, float y, float k) {
	game_picture_lines(p->s, (SDL_FRect) { wide() / 2 - 320 + r.x, r.y, r.w, r.h }, on_page(p, x, y, r.w * k, r.h * k));
}
/* three digits, as the boxes have them */
static void put_score(const Page* p, int n, float x, float y, float k) {
	n = n < 0 ? 0 : n > 999 ? 999 : n;
	for (int i = 2; i >= 0; --i, n /= 10) put(p, CA_SCORE + n % 10, x + i * 31 * k, y, k);
}
/* the clock and the meter: nothing ever lies over them there, so they're the picture's own */
static const ChuRect CLOCK = { 0, 21, 128, 102 }, METER = { 38, 152, 64, 284 };

/* CCR-10: a puzzle */
static void puzzle_page(const Page* p) {
	const float left = 30;
	const int set = st.stage / CHU_SET, number = st.stage % CHU_SET;
	const bool own = set >= CHU_SETS, over = !st.live && !st.failed; /* (not live while a failed run is shown either) */
	put(p, CA_STAGE, left + 2, 46, 1.5f);
	put(p, CA_DIGIT + (number + 1) / 10, left + 200, 48, 1.3f);
	put(p, CA_DIGIT + (number + 1) % 10, left + 254, 48, 1.3f);
	const int pill = own ? 4 : set;
	if (set <= CHU_SETS) {
		const SDL_Rect r = on_page(p, left + 318, 64, 98, 24);
		const int edge = SDL_max(2, (int) lroundf(3 * p->k));
		ui_fill_round(p->s, (SDL_Rect) { r.x - edge, r.y - edge, r.w + 2 * edge, r.h + 2 * edge }, (SDL_Color) { 57, 41, 121, 255 }, edge * 2);
		ui_fill_round(p->s, r, (SDL_Color) { 255, 255, 255, 255 }, edge);
		put_inside(p, CA_SET + pill, left + 318 + (98 - 144 * 0.66f) / 2, 64 + (24 - 28 * 0.66f) / 2, 0.66f);
	}
	/* the arrows left, by their way, as the game lists them */
	const float k = 0.885f, top = 178;
	put(p, CA_PANEL_L, left, top, k);
	put(p, CA_PANEL_R, left + 256 * k, top, k);
	float x = left + 9 * k;
	for (int way = 0; way < 4; ++way) {
		for (int i = 0; i < st.left[way] && i < 13; ++i, x += 34 * k) put(p, CA_ARROW + way, x, top + 31 * k, k * 33 / 64);
	}
	put_kept(p, &name, left + (NAME.x - 131) * k, top + (NAME.y - 371) * k, NAME.w * k, NAME.h * k);
	if (st.solved_now) {
		put(p, CA_NEXT, left + 60, 312, 1.5f);
	} else {
		put(p, CA_DASH, left + 30, 292, 1.3f);
		put(p, CA_CANCEL, left + 220, 319, 1.3f);
	}
	/* the last try, while there's one to learn from; else the set's stages */
	if (lastTry.px && !over) {
		put_kept(p, &lastTry, 462, 96, 373, 280);
	} else if (!own) {
		const float lx = 458, ly = 110, lk = 1.24f;
		put(p, CA_LIST, lx, ly, lk);
		for (int i = 0; i < CHU_SET; ++i) {
			const float cx = lx + (42 + 54 * (i % 5)) * lk, cy = ly + (26 + 34 * (i / 5)) * lk;
			put(p, i == number ? CA_ORANGE : CA_BLUE, cx - 22 * lk, cy - 14 * lk, lk);
			put_part(p, CA_NUMBERS, (SDL_Rect) { i % 5 * 54, i / 5 * 34, i % 5 == 4 ? 40 : 54, 34 }, cx - 27 * lk, cy - 17 * lk, lk);
			if (st.solved[set] >> i & 1) put(p, CA_TICK, cx - 16 * lk, cy - 16 * lk, lk);
		}
	}
}

/* the plate with a computer player's name */
static void computer_plate(const Page* p, float x, float y, float w, float h, float k) {
	ui_fill_round(p->s, on_page(p, x, y, w, h), (SDL_Color) { 232, 232, 240, 255 }, SDL_max(1, (int) lroundf(3 * p->k)));
	put(p, CA_COMPUTER, x + (w - 90 * k) / 2, y + (h - 20 * k) / 2, k);
}

/* CCR-11: a battle */
static void battle_page(const Page* p) {
	put_live(p, CLOCK, 146, 36, 2.3f);
	put_live(p, METER, 592, 36, 0.86f);
	const SDL_Color black = { 0, 0, 0, 255 };
	if (st.game == CHU_TEAM) {
		const float k = 1.62f, y = 318;
		for (int i = 0; i < 2; ++i) {
			const float x = i ? 440 : 40, hole = i ? 7 : 124;
			ui_fill(p->s, on_page(p, x + (hole - 1) * k, y + 10 * k, 102 * k, 55 * k), black);
			put_score(p, st.team[i], x + (hole + 5) * k, y + 23 * k, k);
			put(p, CA_TEAM + i, x, y, k);
			for (int row = 0; row < 2; ++row) {
				if (computer >> (i + 2 * row) & 1) computer_plate(p, x + (i ? 114 : 8) * k, y + (row ? 40 : 7) * k, 108 * k, 23 * k, k);
			}
			if (st.team[0] || st.team[1]) put(p, CA_CROWN + (st.teamRank[i] ? 1 : 0), x + (i ? 84 : 196) * k, y - 28 * k, 0.8f * k);
		}
		return;
	}
	const float k = 1.58f, y = 322;
	const bool begun = st.score[0] || st.score[1] || st.score[2] || st.score[3];
	for (int i = 0; i < CHU_PLAYERS; ++i) {
		const float x = 34 + i * 201;
		ui_fill(p->s, on_page(p, x + 6 * k, y + 27 * k, 102 * k, 40 * k), black);
		put_score(p, st.score[i], x + 13 * k, y + 32 * k, k);
		put(p, CA_BOX + i, x, y, k);
		if (computer >> i & 1) computer_plate(p, x + 14 * k, y + 4 * k, 86 * k, 21 * k, 0.9f * k);
		if (begun && st.rank[i] >= 0 && st.rank[i] < 4) put(p, CA_CROWN + st.rank[i], x + 78 * k, y - 30 * k, 0.72f * k);
	}
}

/* CCR-12: a challenge */
static void challenge_page(const Page* p) {
	const int kind = st.stage % 5, number = st.stage / 5;
	const bool mice = kind == 3, soccer = kind == 4;
	const float y = mice || soccer ? 40 : 112;
	put_live(p, CLOCK, 20, y + 20, 1.9f);
	put_live(p, METER, 280, y + 2, 0.9f);
	put(p, CA_CARD + kind, 356, y, 1.24f);
	put_inside(p, CA_CARD_NUMBER + number, 356 + 254 * 1.24f, y + 35 * 1.24f, 1.24f);
	const SDL_Color black = { 0, 0, 0, 255 };
	const float k = 1.62f, by = 320;
	if (mice) {
		const float x = 168;
		ui_fill(p->s, on_page(p, x + 9 * k, by + 28 * k, 102 * k, 44 * k), black);
		put_score(p, st.score[0], x + 16 * k, by + 34 * k, k);
		put(p, CA_MICE_L, x, by, k);
		put(p, CA_MICE_R, x + 256 * k, by, k);
	} else if (soccer) {
		const float x = 50;
		put(p, CA_PLAYER_BOX, x, by, k);
		put(p, CA_COMPUTER_BOX, x + 232 * k, by, k);
		put_score(p, st.goals[0], x + 130 * k, by + 32 * k, k);
		put_score(p, st.goals[1], x + (232 + 14) * k, by + 32 * k, k);
	}
}

/* a page for what's going on: the last challenge has no page of its own, and
 * once a challenge is over the game says how it went all over its picture */
static bool page_up(void) {
	if (nScreens != 2) return false;
	switch (st.game) {
	case CHU_PUZZLE: return true;
	case CHU_BATTLE:
	case CHU_TEAM: return st.live;
	case CHU_CHALLENGE: return st.live && st.stage < CHU_SET - 1;
	default: return false;
	}
}
static bool cr_draw_game(int s) {
	if (!page_up() || !art_ready()) return false;
	const SDL_Rect full = { 0, 0, screens[s].rect.w, screens[s].rect.h };
	/* (a CRT shader reads a picture of the console's lines, as the game's own) */
	const int lines = 480, across = full.h > 0 ? full.w * lines / full.h : 0;
	const bool crt = SHADER_IS_CRT(cfg->shader) && ui_crt_begin(s, across, lines, full);
	const int w = crt ? across : full.w, h = crt ? lines : full.h;
	Page p = { .s = s, .k = fminf(w / PAGE_W, h / PAGE_H) };
	p.x = (w - PAGE_W * p.k) / 2, p.y = (h - PAGE_H * p.k) / 2;
	const float cover = fmaxf((float) w / art->at[CA_SKY].w, (float) h / art->at[CA_SKY].h);
	ui_image_part_smooth(s, artTex, (SDL_Rect) { art->at[CA_SKY].x, art->at[CA_SKY].y, art->at[CA_SKY].w, art->at[CA_SKY].h },
	                     (SDL_Rect) { 0, 0, (int) ceilf(art->at[CA_SKY].w * cover), (int) ceilf(art->at[CA_SKY].h * cover) });
	if (st.game == CHU_PUZZLE) puzzle_page(&p);
	else if (st.game == CHU_CHALLENGE) challenge_page(&p);
	else battle_page(&p);
	if (crt) ui_crt_end(s);
	else if (SHADER_ON) ui_shader_over(s, full, 240);
	return true;
}

static void forget(void) {
	nActs = held = 0, apart = 0, after = 0;
	memset(&finger, 0, sizeof finger);
}

static bool cr_open(const char* rom, const char* code) {
	(void) code;
	snprintf(disc, sizeof disc, "%s", rom);
	memset(&st, 0, sizeof st);
	forget();
	fprintf(stderr, "second screen: ChuChu Rocket!'s board, played by touch\n");
	return true;
}

static void cr_textures(void) {
	ui_free_image(artTex);
	kept_textures_drop(&name), kept_textures_drop(&lastTry);
}

static void cr_close(void) {
	cr_textures();
	chu_art_free(art);
	art = NULL, artLanguage = -1;
	kept_drop(&name), kept_drop(&lastTry);
	shownStage = -1, computer = 0;
	memset(&st, 0, sizeof st);
	forget();
}

static void act(uint32_t key) {
	if (nActs < (int) (sizeof acts / sizeof *acts)) acts[nActs++] = (Act) { finger.col, finger.row, key };
}

static void act_done(void) {
	memmove(acts, acts + 1, (size_t) --nActs * sizeof *acts);
	held = 0;
}

/* the keys before the game gets them (game.c): CCR-3, CCR-4 */
static uint32_t cr_keys(uint32_t keys) {
	if (!st.play) {
		nActs = held = 0;
	} else if (nActs) {
		const Act a = acts[0];
		if (a.key && !held && apart < APART) {
			keys &= ~(uint32_t) ARROW_KEYS;
		} else {
			Write w[CHU_WRITES];
			int nOk, n = chu_cursor(&emu, a.col, a.row, w);
			const WriteRange* ok = chu_write_ranges(&nOk);
			if (n) emu_apply(&emu, "CCR-3 the cursor to the finger's tile", w, n, ok, nOk);
			if (a.key) keys = (keys & ~(uint32_t) ARROW_KEYS) | a.key;
			if (++held >= (a.key ? PRESS : POINT)) act_done();
		}
	}
	apart = keys & ARROW_KEYS ? 0 : apart + 1;
	return keys;
}

static void cr_tick(void) {
	chu_read(&emu, &st);
	after = st.game ? AFTER : after > 0 ? after - 1 : 0;
	if (st.ours && nScreens == 2) art_ready(), keep_up();
}

static bool board_up(void) {
	return nScreens == 2 && st.game;
}

/* where the game's whole picture goes on screen s for the board to fill it:
 * box, the board's place there; k, screen pixels to one of the picture's lines */
static SDL_Rect place(int s, SDL_Rect* box, ChuRect* tile, float* k) {
	const SDL_Rect r = screens[s].rect;
	const ChuRect b = chu_board(wide(), tile);
	*k = fminf(r.w / b.w, r.h / b.h);
	const float x = (r.w - b.w * *k) / 2, y = (r.h - b.h * *k) / 2;
	*box = (SDL_Rect) { (int) lroundf(x), (int) lroundf(y), (int) lroundf(b.w * *k), (int) lroundf(b.h * *k) };
	return (SDL_Rect) { (int) lroundf(x - b.x * *k), (int) lroundf(y - b.y * *k), (int) lroundf(wide() * *k), (int) lroundf(480 * *k) };
}

/* CCR-2 */
static bool cr_draw(int s) {
	if (!board_up()) return false;
	SDL_Rect box;
	ChuRect tile;
	float k;
	const SDL_Rect whole = place(s, &box, &tile, &k), r = screens[s].rect;
	ui_fill(s, (SDL_Rect) { 0, 0, r.w, r.h }, borderColor);
	box.x += r.x, box.y += r.y; /* (a clip is the window's) */
	ui_clip(s, &box);
	game_picture_whole(s, whole);
	ui_clip(s, NULL);
	return true;
}

/* the way a finger has slid, as the game's button; 0: not far enough to say */
static uint32_t way(float dx, float dy) {
	const float ax = fabsf(dx), ay = fabsf(dy), far = fmaxf(ax, ay);
	if (far < SLIDE || (far < SLIDE_SURE && far < CLEAR_WAY * fminf(ax, ay))) return 0;
	return ax > ay ? dx > 0 ? K_A : K_Y : dy > 0 ? K_B : K_X;
}

static int cr_touch(const Pointer* p) {
	if (nScreens != 2 || p->screen != 1 - game_screen()) return 0;
	if (!st.game) {
		/* (not RetroDS's menu, which a touch on the VMU opens) */
		const bool last = after > 0 || finger.down;
		if (p->kind == 2) finger.down = false;
		return last;
	}
	SDL_Rect box;
	ChuRect tile;
	float k;
	const SDL_Rect whole = place(p->screen, &box, &tile, &k);
	const float x = ((p->x - whole.x) / k - tile.x) / tile.w, y = ((p->y - whole.y) / k - tile.y) / tile.h;
	if (!st.play) {
		finger.down = false; /* CCR-6 */
	} else if (p->kind == 1) {
		finger.down = x >= 0 && y >= 0 && x < CHU_COLS && y < CHU_ROWS;
		finger.used = false;
		finger.x = x, finger.y = y;
		if (finger.down) finger.col = (int) x, finger.row = (int) y, act(0); /* CCR-3 */
	} else if (finger.down && (p->kind == 2 || p->kind == 3)) {
		const uint32_t key = finger.used ? 0 : way(x - finger.x, y - finger.y);
		if (key) {
			finger.used = true;
			act(key); /* CCR-4 */
		} else if (p->kind == 2 && !finger.used && st.game == CHU_PUZZLE && chu_arrow(&emu, finger.col, finger.row)) {
			act(K_X); /* CCR-5 (any arrow's button takes back the one that's there) */
		}
		if (p->kind == 2) finger.down = false;
	}
	return 1;
}

/* another moment of the game: what a finger asked was for the one before */
static void cr_state_load(const uint8_t* b, size_t n, bool replay) {
	(void) b, (void) n, (void) replay;
	forget();
	shownStage = -1; /* (and the last try isn't this moment's) */
}

const GameModule chuchuModule = {
	.sys = SYS_DC,
	.ids = { "MK-51049" }, /* USA */
	.name = "ChuChu Rocket!",
	.title = "ChuChu Rocket!",
	.helpTitle = "ChuChu Rocket!",
	.help = N_("The board, large, and played by touch: put a finger on a tile and slide the way the mice should go. In a puzzle, tap an arrow to take it back. The game's screen has the rest, large: the arrows left and your last failed try, or the clock and the scores. The game's own buttons all still work."),
	.secondScreen = true,
	.logoScreen = true,
	.open = cr_open,
	.close = cr_close,
	.textures = cr_textures,
	.keys = cr_keys,
	.tick = cr_tick,
	.draw = cr_draw,
	.shows_picture = board_up,
	.draw_game = cr_draw_game,
	.touch = cr_touch,
	.state_load = cr_state_load,
	.restart = forget,
};
