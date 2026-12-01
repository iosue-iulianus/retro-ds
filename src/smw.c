/* Super Mario World's collection page (docs/games/super-mario-world.md):
 * the levels, their names, exits and order from the ROM, their records
 * from the game's memory, and the page drawn from the game's own tiles.
 * tools/smw_records.py is the reference this follows, table for table.
 * Nothing is a hand-written list of the game's levels, and every ROM
 * address is here at the top, so a later hack's tables can be pointed at
 * (the rules' "For hacks later"). */
#include "smw.h"

#include <stdlib.h>
#include <string.h>

/* the USA ROM: "Super Mario World (USA)", CRC32 of the ROM as played */
#define SMW_CODE "B19ED489"

/* ---- where the game keeps it (SMWDisX's names) */
#define L1_TILES 0x0CF7DF     /* OWL1TileData: 2 x $400 layer 1 tiles */
#define EVENTS 0x05D608       /* translevel -> its normal exit's event */
#define N_EVENTS 0x5D
#define LEVEL_NAMES 0x04A0FC  /* 2 bytes a translevel: three picks */
#define NAME_STRINGS 0x049AC5
static const uint32_t NAME_PARTS[3] = { 0x049C91, 0x049CCF, 0x049CED };
#define SUBMAP_VIEWS 0x049A0C /* the six submaps' layer 1 scroll (x, y) */
#define LAYER1_PTRS 0x05E000  /* 3 bytes a room */
#define SPRITE_PTRS 0x05EC00  /* 2 bytes a room, bank 7 */
#define SEC_EXIT_LOW 0x05F800 /* a secondary exit's room, low byte */
#define VERTICAL_TABLE 0x058417 /* by level mode: bit 0 vertical */
#define WALK_FROM 0x049964    /* 14 x (y, x, map): the maps' edges */
#define WALK_TO 0x0499AA
#define WARP_FROM_X 0x048431  /* 27 pipes and stars */
#define WARP_FROM_Y 0x048467
#define WARP_TO_X 0x04849D
#define WARP_TO_Y 0x0484D3
#define HARD_PATHS 0x049078   /* 5 pairs of translevels walked without path tiles */
#define BORDER_STRIPE 0x04A400 /* OWBorderStripe */
#define OW_L3_COLOURS 0x00B5EC /* the overworld's colours $08-$0F, then $18-$1F */
#define SPRITE_COLOURS 0x00B280 /* sprite palettes 0 to 5, colours 2 to 7 each */
#define TITLE_CURSOR_COLOURS 0x00B636 /* the title menu's cursor: its outline, its fill */
#define ITEM_BOX_TILES 0x008DFA /* the reserve box's item: its sprite tile (mushroom, flower, star, feather) */
#define ITEM_BOX_PROPS 0x008E02 /* and its palette bits */
#define GFX_LOW 0x00B992      /* the graphics files' addresses */
#define GFX_HIGH 0x00B9C4
#define GFX_BANK 0x00B9F6
#define GFX_SPRITES 0x01      /* the keyhole and the key */
#define GFX_ITEMS 0x00        /* the power-up star */
#define GFX_BLOCKS 0x14       /* the ! blocks, as the switch palace's message draws them */
#define TOTAL_EXITS 96

/* ---- the game's memory */
#define RAM_MODE 0x0100
#define RAM_FILE 0x010A
#define RAM_PLAYER 0x0DB3
#define RAM_LIVES_SAVED 0x0DB4  /* a byte a player, as on the overworld */
#define RAM_LIVES 0x0DBE
#define RAM_TRANSLEVEL 0x13BF
#define RAM_RESERVE 0x0DC2
#define RAM_PAUSED 0x13D4
#define RAM_MESSAGE 0x1426
#define RAM_LEVELS 0x1EA2       /* + translevel: 80 beaten, 40 midway */
#define RAM_EVENTS 0x1F02
#define RAM_SUBMAP 0x1F11       /* a byte a player */
#define RAM_OW_TILE_X 0x1F1F    /* 4 bytes a player: x, y in tiles */
#define RAM_SWITCHES 0x1F27
#define RAM_EXITS 0x1F2E
#define RAM_OW_TRANSLEVELS 0xD000
#define RAM_PALETTE 0x0703
#define RAM_PLAYER_COLOURS 0x0D82 /* where in bank 0 the player's ten colours are */

/* layer 3 tiles (the border's stripe and the font) */
#define T_PLAIN 0xFE
#define T_FRAME_CORNER 0x92
#define T_FRAME_EDGE 0x93
#define T_FRAME_SIDE 0x94
#define T_SHADOW_END 0xD4
#define T_SHADOW_BOTTOM 0xD5
#define T_SHADOW_SIDE 0xD6
#define T_TIMES 0x8F
#define T_DIGIT 0x122  /* 0 to 9, the font's page */
#define T_LETTER 0x100 /* A to Z, the font's page */
#define T_SPACE 0x11F
#define T_CURSOR 0x12E /* the title menu's triangle */
#define T_STAR_L 0x87  /* the file select's star at 96 exits */
#define T_STAR_R 0x88

typedef struct {
	int screens;
	bool vertical, secondary, ends;
	int nExits;
	uint8_t exits[32];
} Room;

struct Smw {
	uint8_t* rom;
	size_t size;
	SmwLevel levels[SMW_TILES];
	int n;
	int byOrder[SMW_TILES], nListable; /* levels with an exit, in the list's order */
	uint16_t where[256];  /* a translevel's tile index on the overworld */
	/* art */
	bool art;
	uint8_t l3[512][64];      /* layer 3 tiles from video memory, 0 to 3 */
	uint32_t l3col[8][4];     /* the overworld's layer 3 palettes */
	uint32_t backdrop;
	uint32_t inner;           /* the inside of the frame: the pattern's beige, a little brighter */
	uint8_t spr[128][64], blk[128][64]; /* graphics files 01 and 14, 0 to 7 */
	uint8_t items[128][64];   /* graphics file 00 */
	uint32_t sprcol[6][8];    /* sprite palettes 0 to 5 */
	uint16_t stripe[32 * 32]; /* the border as the game lays it out (0: nothing) */
};

/* ---- ROM access (LoROM) */
static size_t off(uint32_t a) {
	return (size_t) ((a >> 16) & 0x7F) * 0x8000 + (a & 0x7FFF);
}
static uint8_t rb(const Smw* s, uint32_t a) {
	size_t o = off(a);
	return o < s->size ? s->rom[o] : 0xFF;
}
static uint16_t rw(const Smw* s, uint32_t a) {
	return (uint16_t) (rb(s, a) | rb(s, a + 1) << 8);
}
static uint32_t colour(uint16_t c) {
	uint32_t r = c & 31, g = (c >> 5) & 31, b = (c >> 10) & 31;
	r = r << 3 | r >> 2, g = g << 3 | g >> 2, b = b << 3 | b >> 2;
	return 0xFF000000u | b << 16 | g << 8 | r;
}

bool smw_is(const char* gameCode) {
	return gameCode && !strcmp(gameCode, SMW_CODE);
}

/* ---- the levels */

static int tile_index(int half, int x, int y) {
	return half * 0x400 + (x & 15) + ((y & 15) << 4) + ((x >> 4) << 8) + ((y >> 4) << 9);
}

static int name_tiles(const Smw* s, int translevel, uint8_t* out) {
	uint16_t v = rw(s, LEVEL_NAMES + (uint32_t) translevel * 2);
	int picks[3] = { (v >> 8) & 0x1F, (v >> 4) & 0x0F, v & 0x0F };
	int n = 0;
	for (int p = 0; p < 3; ++p) {
		uint32_t o = rw(s, NAME_PARTS[p] + (uint32_t) picks[p] * 2);
		for (int guard = 0; guard < 32; ++guard, ++o) {
			uint8_t c = rb(s, NAME_STRINGS + o);
			if (n < SMW_NAME) out[n++] = c & 0x7F;
			if (c & 0x80) break;
		}
	}
	while (n && out[n - 1] == 0x1F) --n;
	return n;
}

/* which map a tile of the submaps' half is on: the submap whose view (the
 * layer 1 scroll the game sets for it) has the tile nearest its middle */
static int submap_of(const Smw* s, int x, int y) {
	int best = 1, bestD = -1;
	for (int n = 0; n < 6; ++n) {
		int vx = (int16_t) rw(s, SUBMAP_VIEWS + (uint32_t) n * 4), vy = (int16_t) rw(s, SUBMAP_VIEWS + (uint32_t) n * 4 + 2);
		int d = abs(x * 16 + 8 - (vx + 128)) + abs(y * 16 + 8 - (vy + 112));
		if (bestD < 0 || d < bestD) best = n + 1, bestD = d;
	}
	return best;
}

/* one room: where it leads, and whether something in it ends a level (a
 * goal tape, a keyhole, a goal sphere, a Koopaling, Reznor, a switch
 * palace's switch) */
static void parse_room(const Smw* s, int room, Room* r) {
	memset(r, 0, sizeof *r);
	uint32_t ptr = rb(s, LAYER1_PTRS + (uint32_t) room * 3) | (uint32_t) rb(s, LAYER1_PTRS + (uint32_t) room * 3 + 1) << 8 |
	               (uint32_t) rb(s, LAYER1_PTRS + (uint32_t) room * 3 + 2) << 16;
	r->screens = (rb(s, ptr) & 0x1F) + 1;
	r->vertical = rb(s, VERTICAL_TABLE + (rb(s, ptr + 1) & 0x1F)) & 1;
	uint32_t a = ptr + 5;
	for (int guard = 0; guard < 4096 && rb(s, a) != 0xFF; ++guard) {
		uint8_t b1 = rb(s, a), b2 = rb(s, a + 1), b3 = rb(s, a + 2);
		a += 3;
		int obj = (b1 & 0x60) >> 1 | b2 >> 4;
		if (obj) continue;
		if (b3 == 0) { /* a screen exit: a fourth byte, the room (or secondary exit) */
			if (r->nExits < 32) r->exits[r->nExits++] = rb(s, a);
			r->secondary = b2 & 0x02;
			++a;
		} else if (b3 >= 0x8A && b3 <= 0x8D) {
			r->ends = true;
		}
	}
	uint32_t sp = 0x070000u | rw(s, SPRITE_PTRS + (uint32_t) room * 2);
	++sp;
	for (int guard = 0; guard < 512 && rb(s, sp) != 0xFF; ++guard, sp += 3) {
		uint8_t num = rb(s, sp + 2);
		if (num == 0x7B || num == 0x0E || num == 0x4A || num == 0x29 || num == 0xA9) r->ends = true;
	}
}

/* something in the rooms a level reaches ends it */
static bool level_ends(const Smw* s, int first) {
	int todo[64], nTodo = 0, seen[64], nSeen = 0;
	todo[nTodo++] = first;
	for (int i = 0; i < nTodo; ++i) {
		int n = todo[i];
		if (n == 0 || n == 0x100) continue; /* the bonus game's room */
		bool was = false;
		for (int k = 0; k < nSeen; ++k) was |= seen[k] == n;
		if (was || nSeen >= 64) continue;
		seen[nSeen++] = n;
		Room r;
		parse_room(s, n, &r);
		if (r.ends) return true;
		for (int e = 0; e < r.nExits && nTodo < 64; ++e) {
			int dest = r.exits[e];
			if (r.secondary) dest = rb(s, SEC_EXIT_LOW + (uint32_t) (dest | (first & 0x100)));
			todo[nTodo++] = dest | (first & 0x100);
		}
	}
	return false;
}

/* ---- the list's order (SMW-5): along the overworld's own paths. A cost
 * is stars x 65536 + steps: a Star Road warp is the last way anywhere. */
enum { K_PATH = 1, K_WALK = 2, K_PIPE = 4, K_STAR = 8 };
#define FAR 0x7FFFFFFF
typedef struct { uint16_t a, b; uint8_t kind, both, steps; } Link;
typedef struct {
	const uint8_t* tiles;
	Link links[64];
	int nLinks;
} Graph;

static bool node(const Graph* g, int i) {
	return g->tiles[i] > 0 && g->tiles[i] < 0x87;
}
/* the path tile nearest a place (the tables' places are a tile or two off) */
static int near_node(const Graph* g, int half, int x, int y) {
	int best = -1, bestD = 0;
	for (int dy = -2; dy <= 2; ++dy) {
		for (int dx = -2; dx <= 2; ++dx) {
			int X = x + dx, Y = y + dy;
			if (X < 0 || X > 31 || Y < 0 || Y > 31 || !node(g, tile_index(half, X, Y))) continue;
			int d = abs(dx) + abs(dy);
			if (best < 0 || d < bestD) best = tile_index(half, X, Y), bestD = d;
		}
	}
	return best;
}
static void add_link(Graph* g, int a, int b, int kind, bool both, int steps) {
	if (a < 0 || b < 0 || g->nLinks >= 64) return;
	g->links[g->nLinks++] = (Link) { (uint16_t) a, (uint16_t) b, (uint8_t) kind, both, (uint8_t) steps };
}

static void graph_make(const Smw* s, Graph* g) {
	memset(g, 0, sizeof *g);
	g->tiles = s->rom + off(L1_TILES);
	for (int k = 0; k < 14; ++k) {
		uint32_t f = WALK_FROM + (uint32_t) k * 5, t = WALK_TO + (uint32_t) k * 5;
		add_link(g, near_node(g, rb(s, f + 4) ? 1 : 0, rw(s, f + 2) >> 4, rw(s, f) >> 4),
		         near_node(g, rb(s, t + 4) ? 1 : 0, rw(s, t + 2) >> 4, rw(s, t) >> 4), K_WALK, true, 1);
	}
	for (int k = 0; k < 27; ++k) {
		uint16_t sx = rw(s, WARP_FROM_X + (uint32_t) k * 2), sy = rw(s, WARP_FROM_Y + (uint32_t) k * 2);
		uint16_t dx = rw(s, WARP_TO_X + (uint32_t) k * 2), dy = rw(s, WARP_TO_Y + (uint32_t) k * 2);
		int a = near_node(g, sx >> 8 ? 1 : 0, sx & 0xFF, sy), b = near_node(g, dx >> 9 ? 1 : 0, (dx & 0x1FF) >> 4, dy >> 4);
		if (a < 0 || b < 0) continue;
		bool star = g->tiles[a] == 0x5A || g->tiles[a] == 0x5F || g->tiles[b] == 0x5A || g->tiles[b] == 0x5F;
		add_link(g, a, b, star ? K_STAR : K_PIPE, false, 1);
	}
	/* the hard-coded paths (Chocolate Island 3 to its fortress has no path
	 * tiles between them, even with every event done) */
	for (int k = 0; k < 10; k += 2) {
		uint8_t a = rb(s, HARD_PATHS + (uint32_t) k), b = rb(s, HARD_PATHS + (uint32_t) k + 1);
		if (s->where[a] != 0xFFFF && s->where[b] != 0xFFFF) add_link(g, s->where[a], s->where[b], K_PATH, true, 4);
	}
}

/* every tile's cost from start, by the kinds of way allowed */
static void distances(const Graph* g, int start, int kinds, int* dist) {
	static int heapC[8192], heapN[8192]; /* (one thread: the game's) */
	int n = 0;
	for (int i = 0; i < 0x800; ++i) dist[i] = FAR;
#define PUSH(c, v) do { \
		if (n < 8192) { \
			int k_ = n++; \
			while (k_ > 0 && heapC[(k_ - 1) / 2] > (c)) heapC[k_] = heapC[(k_ - 1) / 2], heapN[k_] = heapN[(k_ - 1) / 2], k_ = (k_ - 1) / 2; \
			heapC[k_] = (c), heapN[k_] = (v); \
		} \
	} while (0)
	PUSH(0, start);
	while (n) {
		int c = heapC[0], v = heapN[0];
		--n;
		int lc = heapC[n], lv = heapN[n], k = 0;
		for (;;) {
			int ch = k * 2 + 1;
			if (ch >= n) break;
			if (ch + 1 < n && heapC[ch + 1] < heapC[ch]) ++ch;
			if (heapC[ch] >= lc) break;
			heapC[k] = heapC[ch], heapN[k] = heapN[ch], k = ch;
		}
		heapC[k] = lc, heapN[k] = lv;
		if (dist[v] != FAR) continue;
		dist[v] = c;
		if (kinds & K_PATH) {
			int half = v >> 10, l = v & 0x3FF, q = l >> 8;
			int x = (l & 15) + 16 * (q & 1), y = ((l >> 4) & 15) + 16 * (q >> 1);
			static const int DX[4] = { 1, -1, 0, 0 }, DY[4] = { 0, 0, 1, -1 };
			for (int d = 0; d < 4; ++d) {
				int X = x + DX[d], Y = y + DY[d];
				if (X < 0 || X > 31 || Y < 0 || Y > 31) continue;
				int j = tile_index(half, X, Y);
				if (node(g, j) && dist[j] == FAR) PUSH(c + 1, j);
			}
		}
		for (int i = 0; i < g->nLinks; ++i) {
			const Link* L = &g->links[i];
			if (!(L->kind & kinds)) continue;
			int add = (L->kind == K_STAR ? 65536 : 0) + L->steps;
			if (L->a == v && dist[L->b] == FAR) PUSH(c + add, L->b);
			if (L->both && L->b == v && dist[L->a] == FAR) PUSH(c + add, L->a);
		}
	}
#undef PUSH
}

/* a < b by (cost, y, x) */
static bool before(int ca, const SmwLevel* a, int cb, const SmwLevel* b) {
	if (ca != cb) return ca < cb;
	if (a->y != b->y) return a->y < b->y;
	return a->x < b->x;
}

/* Maps come as the paths from Yoshi's House reach them, not counting a
 * pocket (a level joined to no other on its map by plain paths). On a
 * map, the list starts at the nearest level that isn't a pocket and
 * always goes on to the nearest level not yet listed, along the paths
 * without stars; ties go by the distance from Yoshi's House, then by
 * place on the map. */
static void set_order(Smw* s) {
	Graph g;
	graph_make(s, &g);
	static int home[0x800], d[0x800];
	int homeTile = -1;
	for (int i = 0; i < s->n; ++i) {
		s->levels[i].order = -1;
		if (s->levels[i].event == 0) homeTile = s->where[s->levels[i].translevel];
	}
	if (homeTile < 0) homeTile = s->n ? s->where[s->levels[0].translevel] : 0;
	distances(&g, homeTile, K_PATH | K_WALK | K_PIPE | K_STAR, home);
#define HOME(i) home[s->where[s->levels[i].translevel]]
	int chains[7][SMW_TILES], nChain[7], mapOrder[7], nMaps = 0;
	for (int m = 0; m < 7; ++m) {
		int rows[SMW_TILES], nRows = 0;
		nChain[m] = 0;
		for (int i = 0; i < s->n; ++i) {
			if (s->levels[i].map == m && s->levels[i].hasExit) rows[nRows++] = i;
		}
		if (!nRows) continue;
		/* the levels that aren't pockets */
		bool mainPart[SMW_TILES] = { false }, done[SMW_TILES] = { false };
		bool anyMain = false;
		for (int a = 0; a < nRows; ++a) {
			if (done[a]) continue;
			distances(&g, s->where[s->levels[rows[a]].translevel], K_PATH, d);
			int members = 0;
			for (int b = a; b < nRows; ++b) members += !done[b] && d[s->where[s->levels[rows[b]].translevel]] != FAR;
			for (int b = a; b < nRows; ++b) {
				if (done[b] || d[s->where[s->levels[rows[b]].translevel]] == FAR) continue;
				done[b] = true;
				if (members > 1) mainPart[b] = anyMain = true;
			}
		}
		int first = -1;
		for (int a = 0; a < nRows; ++a) {
			if (anyMain && !mainPart[a]) continue;
			if (first < 0 || before(HOME(rows[a]), &s->levels[rows[a]], HOME(rows[first]), &s->levels[rows[first]])) first = a;
		}
		bool used[SMW_TILES] = { false };
		used[first] = true;
		chains[m][nChain[m]++] = rows[first];
		while (nChain[m] < nRows) {
			distances(&g, s->where[s->levels[chains[m][nChain[m] - 1]].translevel], K_PATH | K_WALK | K_PIPE, d);
			int best = -1;
			for (int a = 0; a < nRows; ++a) {
				if (used[a]) continue;
				if (best < 0) {
					best = a;
					continue;
				}
				int ca = d[s->where[s->levels[rows[a]].translevel]], cb = d[s->where[s->levels[rows[best]].translevel]];
				if (ca != cb ? ca < cb : before(HOME(rows[a]), &s->levels[rows[a]], HOME(rows[best]), &s->levels[rows[best]])) best = a;
			}
			used[best] = true;
			chains[m][nChain[m]++] = rows[best];
		}
		mapOrder[nMaps++] = m;
	}
	/* the maps, by their first level */
	for (int a = 1; a < nMaps; ++a) {
		for (int b = a; b > 0; --b) {
			int ma = mapOrder[b], mb = mapOrder[b - 1];
			if (!before(HOME(chains[ma][0]), &s->levels[chains[ma][0]], HOME(chains[mb][0]), &s->levels[chains[mb][0]])) break;
			mapOrder[b] = mb, mapOrder[b - 1] = ma;
		}
	}
#undef HOME
	s->nListable = 0;
	for (int a = 0; a < nMaps; ++a) {
		int m = mapOrder[a];
		for (int k = 0; k < nChain[m]; ++k) {
			s->levels[chains[m][k]].order = a * 256 + k;
			s->byOrder[s->nListable++] = chains[m][k];
		}
	}
}

/* ---- art from the ROM */

/* the game's own compression (LC_LZ2) */
static size_t lz2(const Smw* s, uint32_t addr, uint8_t* out, size_t cap) {
	size_t o = off(addr), n = 0;
	while (o < s->size) {
		uint8_t c = s->rom[o++];
		if (c == 0xFF) break;
		int cmd = c >> 5, len = c & 0x1F;
		if (cmd == 7) {
			if (o >= s->size) break;
			cmd = (c >> 2) & 7, len = (c & 3) << 8 | s->rom[o++];
		}
		++len;
		if (n + (size_t) len > cap || o + 2 > s->size) break;
		if (cmd == 0) {
			if (o + (size_t) len > s->size) break;
			memcpy(out + n, s->rom + o, (size_t) len), o += (size_t) len, n += (size_t) len;
		} else if (cmd == 1) {
			memset(out + n, s->rom[o++], (size_t) len), n += (size_t) len;
		} else if (cmd == 2) {
			for (int i = 0; i < len; ++i) out[n++] = s->rom[o + (i & 1)];
			o += 2;
		} else if (cmd == 3) {
			uint8_t v = s->rom[o++];
			for (int i = 0; i < len; ++i) out[n++] = (uint8_t) (v + i);
		} else {
			size_t src = (size_t) s->rom[o] << 8 | s->rom[o + 1];
			o += 2;
			for (int i = 0; i < len; ++i, ++src, ++n) out[n] = src < n ? out[src] : 0;
		}
	}
	return n;
}

/* a graphics file's 128 tiles, 3 bits a pixel */
static bool load_gfx(const Smw* s, int file, uint8_t out[128][64]) {
	uint8_t raw[0xC00];
	uint32_t a = rb(s, GFX_LOW + (uint32_t) file) | (uint32_t) rb(s, GFX_HIGH + (uint32_t) file) << 8 | (uint32_t) rb(s, GFX_BANK + (uint32_t) file) << 16;
	if (lz2(s, a, raw, sizeof raw) != sizeof raw) return false;
	for (int t = 0; t < 128; ++t) {
		const uint8_t* p = raw + t * 24;
		for (int y = 0; y < 8; ++y) {
			for (int x = 0; x < 8; ++x) {
				int b = 7 - x;
				out[t][y * 8 + x] = (uint8_t) (((p[y * 2] >> b) & 1) | ((p[y * 2 + 1] >> b) & 1) << 1 | ((p[16 + y] >> b) & 1) << 2);
			}
		}
	}
	return true;
}

/* the border as the game lays it out: its stripe, played into a 32 x 32
 * tilemap (the game's format: where, high byte first; a direction bit, a
 * repeat bit and a length; the tiles) */
static void load_stripe(Smw* s) {
	uint32_t a = BORDER_STRIPE;
	for (int guard = 0; guard < 512 && rb(s, a) != 0xFF; ++guard) {
		int at = (rb(s, a) << 8 | rb(s, a + 1)) - 0x5000;
		uint8_t f = rb(s, a + 2);
		int len = (f & 0x3F) << 8 | rb(s, a + 3);
		bool down = f & 0x80, rle = f & 0x40;
		a += 4;
		int count = rle ? (len + 2) / 2 : (len + 1) / 2;
		for (int i = 0; i < count; ++i) {
			uint16_t w = rw(s, rle ? a : a + (uint32_t) i * 2);
			int cell = at + (down ? i * 32 : i);
			if (cell >= 0 && cell < 32 * 32) s->stripe[cell] = w;
		}
		a += rle ? 2 : (uint32_t) count * 2;
	}
}

Smw* smw_new(const uint8_t* rom, size_t size) {
	if (!rom || size < 0x80000) return NULL;
	Smw* s = calloc(1, sizeof *s);
	if (!s) return NULL;
	s->rom = malloc(size);
	if (!s->rom) {
		free(s);
		return NULL;
	}
	memcpy(s->rom, rom, size);
	s->size = size;
	memset(s->where, 0xFF, sizeof s->where);
	const uint8_t* tiles = s->rom + off(L1_TILES);
	bool used[256] = { false };
	for (int i = 0; i < 0x800 && s->n < SMW_TILES; ++i) {
		uint8_t t = tiles[i];
		if (t < 0x56 || t >= 0x81) continue;
		SmwLevel* l = &s->levels[s->n];
		int tl = s->n + 1, local = i & 0x3FF, q = local >> 8;
		l->translevel = (uint8_t) tl;
		l->tile = t;
		l->x = (uint8_t) ((local & 15) + 16 * (q & 1));
		l->y = (uint8_t) (((local >> 4) & 15) + 16 * (q >> 1));
		l->map = (uint8_t) (i >= 0x400 ? submap_of(s, l->x, l->y) : 0);
		l->event = tl < N_EVENTS ? rb(s, EVENTS + (uint32_t) tl) : 0xFF;
		l->room = (uint16_t) (tl < 0x25 ? tl : tl - 0x24 + 0x100);
		l->warp = t == 0x5A || t == 0x5B || t == 0x5F;
		l->nameLen = name_tiles(s, tl, l->name);
		s->where[tl] = (uint16_t) i;
		if (l->event != 0xFF) used[l->event] = true;
		++s->n;
	}
	for (int i = 0; i < s->n; ++i) {
		SmwLevel* l = &s->levels[i];
		/* the secret exit sets the next event: it has one when that event is no other tile's */
		l->secret = !l->warp && l->event != 0xFF && !used[(uint8_t) (l->event + 1)];
		l->hasExit = !l->warp && l->event != 0xFF && level_ends(s, l->room);
	}
	set_order(s);
	/* art that's always in the ROM */
	for (int i = 0; i < 8; ++i) {
		s->l3col[2 + (i >> 2)][i & 3] = colour(rw(s, OW_L3_COLOURS + (uint32_t) i * 2));
		s->l3col[6 + (i >> 2)][i & 3] = colour(rw(s, OW_L3_COLOURS + 16 + (uint32_t) i * 2));
	}
	s->backdrop = s->l3col[6][1]; /* (the plain tile's colour) */
	/* SMW-2: inside the frame, the beige two fifths of the way to white, as
	 * a colour the console can show (the owner's pick, Dec 1, 2026) */
	s->inner = 0xFF000000u;
	for (int sh = 0; sh < 24; sh += 8) {
		uint32_t c = (s->backdrop >> sh) & 0xFF;
		c = (c + ((255 - c) * 2 + 2) / 5) >> 3;
		s->inner |= (c << 3 | c >> 2) << sh;
	}
	for (int p = 0; p < 6; ++p) {
		s->sprcol[p][0] = 0, s->sprcol[p][1] = colour(0x7FFF);
		for (int c = 2; c < 8; ++c) s->sprcol[p][c] = colour(rw(s, SPRITE_COLOURS + (uint32_t) (p * 12 + (c - 2) * 2)));
	}
	if (!load_gfx(s, GFX_SPRITES, s->spr) || !load_gfx(s, GFX_ITEMS, s->items) || !load_gfx(s, GFX_BLOCKS, s->blk) || !s->nListable) {
		smw_free(s);
		return NULL;
	}
	load_stripe(s);
	return s;
}

void smw_free(Smw* s) {
	if (!s) return;
	free(s->rom);
	free(s);
}

uint32_t smw_backdrop(const Smw* s) {
	return s->backdrop;
}

int smw_levels(const Smw* s, const SmwLevel** out) {
	if (out) *out = s->levels;
	return s->n;
}

/* ---- the game's memory */

static bool event_set(const uint8_t* wram, int n) {
	return n < 0x78 && wram[RAM_EVENTS + (n >> 3)] & (0x80 >> (n & 7));
}

static const SmwLevel* by_translevel(const Smw* s, int tl);

void smw_state(const Smw* s, const uint8_t* wram, SmwState* st) {
	memset(st, 0, sizeof *st);
	st->mode = wram[RAM_MODE];
	st->overworld = st->mode == 0x0E;
	st->player = wram[RAM_PLAYER] & 1;
	st->file = wram[RAM_FILE] % 3;
	st->exits = wram[RAM_EXITS];
	for (int i = 0; i < 4; ++i) st->switches[i] = wram[RAM_SWITCHES + i] != 0;
	if (st->mode == 0x14) {
		st->translevel = wram[RAM_TRANSLEVEL];
		st->level = st->translevel != 0;
		st->lives = wram[RAM_LIVES] + 1;
		st->reserve = wram[RAM_RESERVE];
		st->paused = wram[RAM_PAUSED] != 0;
		st->message = wram[RAM_MESSAGE] != 0;
		const SmwLevel* l = by_translevel(s, st->translevel);
		st->secretFound = l && l->secret && event_set(wram, l->event + 1);
	} else {
		/* the level tile under Mario, from the game's own table */
		int p = st->player, x = wram[RAM_OW_TILE_X + p * 4], y = wram[RAM_OW_TILE_X + p * 4 + 2];
		int idx = (x & 15) | (y & 15) << 4 | (x & 16) << 4 | (y & 16) << 5;
		if (wram[RAM_SUBMAP + p]) idx += 0x400;
		st->translevel = wram[RAM_OW_TRANSLEVELS + idx];
		st->lives = wram[RAM_LIVES_SAVED + p] + 1;
	}
}

static const SmwLevel* by_translevel(const Smw* s, int tl) {
	return tl >= 1 && tl <= s->n ? &s->levels[tl - 1] : NULL;
}

bool smw_game_entered(const Smw* s, const uint8_t* wram, int translevel) {
	const SmwLevel* l = by_translevel(s, translevel);
	if (!l) return false;
	if (wram[RAM_LEVELS + translevel] & 0xC0) return true;
	if (l->event == 0xFF) return false;
	return event_set(wram, l->event) || (l->secret && event_set(wram, l->event + 1));
}

int smw_rows(const Smw* s, const uint8_t* wram, const uint8_t* entered, SmwRow* rows, int max) {
	int n = 0, lastMap = -1;
	for (int k = 0; k < s->nListable; ++k) {
		const SmwLevel* l = &s->levels[s->byOrder[k]];
		int tl = l->translevel;
		bool own = entered && tl < SMW_ENTERED * 8 && entered[tl >> 3] & (0x80 >> (tl & 7));
		if (!own && !smw_game_entered(s, wram, tl)) continue;
		if (lastMap >= 0 && l->map != lastMap && n < max) rows[n++] = (SmwRow) { -1, false, false };
		lastMap = l->map;
		if (n >= max) break;
		rows[n++] = (SmwRow) { s->byOrder[k], event_set(wram, l->event), l->secret && event_set(wram, l->event + 1) };
	}
	return n;
}

/* ---- drawing */

bool smw_art(Smw* s, const uint8_t* vram, const uint8_t* wram) {
	int mode = wram[RAM_MODE];
	if (mode != 0x0E && mode != 0x14) return s->art;
	/* the font's A must be there (the tiles are loaded with the first screen) */
	const uint8_t* a = vram + 0x8000 + T_LETTER * 16;
	bool any = false;
	for (int i = 0; i < 16; ++i) any |= a[i] != 0;
	if (!any) return s->art;
	if (s->art) return true;
	for (int t = 0; t < 512; ++t) {
		const uint8_t* p = vram + 0x8000 + t * 16;
		for (int y = 0; y < 8; ++y) {
			for (int x = 0; x < 8; ++x) s->l3[t][y * 8 + x] = (uint8_t) (((p[y * 2] >> (7 - x)) & 1) | ((p[y * 2 + 1] >> (7 - x)) & 1) << 1);
		}
	}
	s->art = true;
	return true;
}

/* a picture, and the part of it being drawn into */
typedef struct { uint32_t* px; int w, h; int x0, y0, x1, y1; } Pic;
static Pic pic(uint32_t* px, int w, int h) {
	return (Pic) { px, w, h, 0, 0, w, h };
}

/* a layer 3 tile as a tilemap word names it: tile, palette, flips.
 * Colour 0 is see-through. */
static void l3_word(const Smw* s, Pic p, int x0, int y0, uint16_t word) {
	const uint8_t* t = s->l3[word & 0x1FF];
	const uint32_t* col = s->l3col[(word >> 10) & 7];
	bool hf = word & 0x4000, vf = word & 0x8000;
	for (int y = 0; y < 8; ++y) {
		int Y = y0 + y;
		if (Y < p.y0 || Y >= p.y1) continue;
		for (int x = 0; x < 8; ++x) {
			int X = x0 + x, c = t[(vf ? 7 - y : y) * 8 + (hf ? 7 - x : x)];
			if (c && X >= p.x0 && X < p.x1) p.px[Y * p.w + X] = col[c];
		}
	}
}
/* the font inside the frame: its tiles carry the pattern's beige behind
 * each letter (colour 1), left out here so the frame's own colour shows */
static void l3_text(const Smw* s, Pic p, int x0, int y0, int tile) {
	const uint8_t* t = s->l3[tile & 0x1FF];
	const uint32_t* col = s->l3col[6];
	for (int y = 0; y < 8; ++y) {
		int Y = y0 + y;
		if (Y < p.y0 || Y >= p.y1) continue;
		for (int x = 0; x < 8; ++x) {
			int X = x0 + x, c = t[y * 8 + x];
			if (c > 1 && X >= p.x0 && X < p.x1) p.px[Y * p.w + X] = col[c];
		}
	}
}
/* text and the frame use palette 7 or 6 as the game does: these make the words */
#define W6(tile) ((uint16_t) (0x3800 | (tile)))
#define W7(tile) ((uint16_t) (0x3C00 | (tile)))
#define W3(tile) ((uint16_t) (0x2C00 | (tile)))

static uint32_t dark(uint32_t c) {
	return (c & 0xFF000000u) | ((c >> 2) & 0x003F3F3Fu);
}
/* a tile of a graphics file in a sprite palette; dim: not found yet */
static void gfx_tile(Pic p, const uint8_t tile[64], const uint32_t* col, int x0, int y0, bool hf, bool vf, bool dim) {
	for (int y = 0; y < 8; ++y) {
		int Y = y0 + y;
		if (Y < p.y0 || Y >= p.y1) continue;
		for (int x = 0; x < 8; ++x) {
			int X = x0 + x, c = tile[(vf ? 7 - y : y) * 8 + (hf ? 7 - x : x)];
			if (c && X >= p.x0 && X < p.x1) p.px[Y * p.w + X] = dim ? dark(col[c]) : col[c];
		}
	}
}
/* the normal exit's mark (SMW-4): the power-up star, the 16 x 16 at sprite
 * tile 48 of graphics file 00, in the yellow of the palettes it flashes
 * through (sprite palette 2) */
static void draw_star(const Smw* s, Pic p, int x, int y, bool dim) {
	gfx_tile(p, s->items[0x48], s->sprcol[2], x, y, false, false, dim);
	gfx_tile(p, s->items[0x49], s->sprcol[2], x + 8, y, false, false, dim);
	gfx_tile(p, s->items[0x58], s->sprcol[2], x, y + 8, false, false, dim);
	gfx_tile(p, s->items[0x59], s->sprcol[2], x + 8, y + 8, false, false, dim);
}
/* the keyhole (tiles EB over FB) and the key (EC: 16 x 16), sprite palette 0: 24 x 16 */
static void draw_key(const Smw* s, Pic p, int x, int y, bool dim) {
	gfx_tile(p, s->spr[0x6B], s->sprcol[0], x, y, false, false, dim);
	gfx_tile(p, s->spr[0x7B], s->sprcol[0], x, y + 8, false, false, dim);
	gfx_tile(p, s->spr[0x6C], s->sprcol[0], x + 8, y, false, false, dim);
	gfx_tile(p, s->spr[0x6D], s->sprcol[0], x + 16, y, false, false, dim);
	gfx_tile(p, s->spr[0x7C], s->sprcol[0], x + 8, y + 8, false, false, dim);
	gfx_tile(p, s->spr[0x7D], s->sprcol[0], x + 16, y + 8, false, false, dim);
}
/* a switch palace's ! block as its message draws it (sprite tiles A7 / B7
 * of graphics file 14, mirrored; the outline AD or BD four ways), which:
 * 0 green, 1 yellow, 2 blue, 3 red */
static void draw_block(const Smw* s, Pic p, int x, int y, int which, bool pressed) {
	static const int ROW[4] = { 3, 0, 1, 2 }; /* the message's order: yellow, blue, red, green */
	int row = ROW[which];
	const uint32_t* col = s->sprcol[2 + row];
	if (pressed) {
		gfx_tile(p, s->blk[0x27], col, x, y, false, false, false);
		gfx_tile(p, s->blk[0x27], col, x + 8, y, true, false, false);
		gfx_tile(p, s->blk[0x37], col, x, y + 8, false, false, false);
		gfx_tile(p, s->blk[0x37], col, x + 8, y + 8, true, false, false);
	} else {
		const uint8_t* t = s->blk[row & 1 ? 0x3D : 0x2D];
		gfx_tile(p, t, col, x, y, false, false, false);
		gfx_tile(p, t, col, x + 8, y, true, false, false);
		gfx_tile(p, t, col, x, y + 8, false, true, false);
		gfx_tile(p, t, col, x + 8, y + 8, true, true, false);
	}
}

static int draw_number(const Smw* s, Pic p, int x, int y, int v, bool inFrame) {
	char buf[8];
	int n = 0;
	do buf[n++] = (char) (v % 10), v /= 10;
	while (v && n < 8);
	while (n--) {
		if (inFrame) l3_text(s, p, x, y, T_DIGIT + buf[n]);
		else l3_word(s, p, x, y, (uint16_t) (0x3800 | (T_DIGIT + buf[n])));
		x += 8;
	}
	return x;
}

void smw_layout(int w, int h, SmwLayout* l) {
	memset(l, 0, sizeof *l);
	l->w = w, l->h = h;
	int W = w / 8, H = h / 8;
	l->cols = w >= SMW_TWO_COLS_W ? 2 : 1;
	/* the frame starts where the game's does (the game shows layer 3 from
	 * its second line: row 5 is line 39) and leaves under it what the game
	 * leaves: 17 lines */
	int fw = l->cols * (SMW_COL_W / 8) + 2, fh = (h - 39 - 17) / 8;
	if (fh < 6) fh = 6;
	(void) H;
	l->frameW = fw * 8, l->frameH = fh * 8;
	l->frameX = ((W - fw) / 2) * 8, l->frameY = 5 * 8 - 1;
	if (l->frameX + (fw + 1) * 8 > w && l->frameX >= 8) l->frameX -= 8; /* (room for the shadow) */
	/* inside: the totals' row, then the list */
	l->listY = l->frameY + 8 + SMW_ROW_H;
	l->rowsShown = (fh * 8 - 16 - SMW_ROW_H) / SMW_ROW_H;
	if (l->rowsShown < 1) l->rowsShown = 1;
	for (int c = 0; c < 2; ++c) l->listX[c] = l->frameX + 8 + c * SMW_COL_W;
}

/* the pattern over a whole page: the game's own picture of it (256 x 224,
 * layer 3 from its second line), its left and top where ours are, its
 * right and bottom brought out to our edges: each quarter of the page
 * takes the game's quarter */
static void draw_pattern(const Smw* s, Pic p) {
	for (int i = 0; i < p.w * p.h; ++i) p.px[i] = s->backdrop;
	for (int quarter = 0; quarter < 4; ++quarter) {
		Pic q = p;
		int ox = 0, oy = -1;
		if (quarter & 1) q.x0 = p.w / 2, ox = p.w - 256;
		else q.x1 = p.w / 2;
		if (quarter & 2) q.y0 = p.h / 2, oy = p.h - 224 - 1;
		else q.y1 = p.h / 2;
		for (int ty = -32; ty < 64; ++ty) { /* (plain beyond the game's own 32 x 32) */
			for (int tx = -32; tx < 64; ++tx) {
				uint16_t word = tx >= 0 && tx < 32 && ty >= 0 && ty < 32 ? s->stripe[ty * 32 + tx] : 0;
				int t = word & 0x1FF, X = ox + tx * 8, Y = oy + ty * 8;
				/* (a star, flower or mushroom only whole: none cut where two
				 * quarters meet) */
				bool whole = (quarter & 1 ? X >= q.x0 : X + 8 <= q.x1) && (quarter & 2 ? Y >= q.y0 : Y + 8 <= q.y1);
				if ((t != 0x95 && t != 0x96 && t != 0x97) || !whole) word = W6(T_PLAIN);
				l3_word(s, q, X, Y, word);
			}
		}
	}
}

/* a frame from the game's frame tiles, fw x fh tiles with its outside's
 * top left at (fx, fy), its inside the cream, and its shadow */
static void draw_frame(const Smw* s, Pic p, int fx, int fy, int fw, int fh) {
	for (int y = fy; y < fy + fh * 8 && y < p.h; ++y) { /* (up to the frame's line, its tiles' outermost pixels) */
		for (int x = fx; x < fx + fw * 8 && x < p.w; ++x) p.px[y * p.w + x] = s->inner;
	}
	for (int tx = 1; tx < fw - 1; ++tx) {
		l3_word(s, p, fx + tx * 8, fy, W7(T_FRAME_EDGE));
		l3_word(s, p, fx + tx * 8, fy + (fh - 1) * 8, (uint16_t) (W7(T_FRAME_EDGE) | 0x8000));
		l3_word(s, p, fx + (tx + 1) * 8, fy + fh * 8, W3(T_SHADOW_BOTTOM));
	}
	for (int ty = 1; ty < fh - 1; ++ty) {
		l3_word(s, p, fx, fy + ty * 8, (uint16_t) (W7(T_FRAME_SIDE) | 0x4000));
		l3_word(s, p, fx + (fw - 1) * 8, fy + ty * 8, W7(T_FRAME_SIDE));
	}
	l3_word(s, p, fx, fy, W7(T_FRAME_CORNER));
	l3_word(s, p, fx + (fw - 1) * 8, fy, (uint16_t) (W7(T_FRAME_CORNER) | 0x4000));
	l3_word(s, p, fx, fy + (fh - 1) * 8, (uint16_t) (W7(T_FRAME_CORNER) | 0x8000));
	l3_word(s, p, fx + (fw - 1) * 8, fy + (fh - 1) * 8, (uint16_t) (W7(T_FRAME_CORNER) | 0xC000));
	l3_word(s, p, fx + fw * 8, fy + 8, W3(T_SHADOW_END));
	for (int ty = 2; ty < fh; ++ty) l3_word(s, p, fx + fw * 8, fy + ty * 8, W3(T_SHADOW_SIDE));
	l3_word(s, p, fx + 8, fy + fh * 8, (uint16_t) (W3(T_SHADOW_END) | 0xC000));
	l3_word(s, p, fx + fw * 8, fy + fh * 8, (uint16_t) (W3(T_SHADOW_END) | 0x8000));
}

/* the top bar, as the game writes it on the row above its frame (at the
 * game's own columns): x, the lives, the name of the level Mario stands
 * on (or plays) */
static void draw_top_bar(const Smw* s, Pic p, int by, const SmwState* st) {
	int bx = 2 * 8;
	l3_word(s, p, bx + 5 * 8, by, W6(T_TIMES));
	draw_number(s, p, bx + 6 * 8, by, st->lives, false);
	const SmwLevel* cur = by_translevel(s, st->translevel);
	for (int i = 0; cur && i < cur->nameLen; ++i) l3_word(s, p, bx + (9 + i) * 8, by, (uint16_t) (0x3800 | (T_LETTER + cur->name[i])));
}

void smw_draw_page(const Smw* s, const SmwLayout* l, const SmwState* st, uint32_t* px) {
	Pic p = pic(px, l->w, l->h);
	draw_pattern(s, p);
	int fy = l->frameY;
	draw_frame(s, p, l->frameX, fy, l->frameW / 8, l->frameH / 8);
	draw_top_bar(s, p, fy - 8, st);
	/* the totals: the exits' star, exits found of 96 (the file select's
	 * small star before the number at 96), the ! blocks */
	int tx = l->listX[0] + 8, ty = fy + 8;
	draw_star(s, p, tx, ty, false);
	tx += 24;
	if (st->exits >= TOTAL_EXITS) {
		l3_text(s, p, tx, ty + 4, T_STAR_L);
		tx += 8;
	}
	tx = draw_number(s, p, tx, ty + 4, st->exits, true) + 8;
	l3_text(s, p, tx, ty + 4, T_LETTER + 14); /* O */
	l3_text(s, p, tx + 8, ty + 4, T_LETTER + 5); /* F */
	draw_number(s, p, tx + 24, ty + 4, TOTAL_EXITS, true);
	for (int i = 0; i < 4; ++i) draw_block(s, p, l->listX[0] + 116 + i * 20, ty, i, st->switches[i]);
}

/* ---- the level page (SMW-8) */

void smw_level_layout(int w, int h, SmwLevelLayout* l) {
	memset(l, 0, sizeof *l);
	l->w = w, l->h = h;
	int W = w / 8, fh = (h - 39 - 17) / 8;
	if (fh < 6) fh = 6;
	int listW = SMW_COL_W / 8 + 2; /* the list's frame, tiles */
	/* the list beside the status where both fit (the status at least 22
	 * tiles), with the page's two tiles of pattern at its sides where
	 * there's room for them, else one */
	int margin = W >= 2 + 26 + 2 + listW + 2 ? 2 : 1;
	int statusW = W - margin - listW - 1 - (margin == 2 ? 3 : 2);
	l->hasList = statusW >= 22;
	if (!l->hasList) statusW = W - 2 * margin - 1;
	if (statusW > 30) statusW = 30;
	l->statusX = margin * 8, l->statusY = 39, l->statusW = statusW * 8, l->statusH = fh * 8;
	if (l->hasList) {
		l->listFrameX = (W - listW - 1 - (margin == 2 ? 1 : 0)) * 8;
		l->listX = l->listFrameX + 8, l->listY = l->statusY + 8;
		l->rowsShown = (fh * 8 - 16) / SMW_ROW_H;
	}
	/* inside the status: the reserve box in the middle of its band */
	int ix = l->statusX + 8, iw = l->statusW - 16;
	l->boxX = ix + (iw - 32) / 2, l->boxY = l->statusY + 8 + 72;
	l->tapX = ix, l->tapY = l->boxY - 8, l->tapW = iw, l->tapH = 48;
}

/* a piece of the status bar as the game has it on screen now: cols x rows
 * tiles of layer 3's tilemap (video RAM $5000) from (col, row), drawn at
 * (x, y) in the level's own colours (the game's palette copy, colours 0 to
 * 31), see-through where the tiles are */
static void status_piece(const Smw* s, Pic p, const uint8_t* vram, const uint8_t* wram, int col, int row, int cols, int rows, int x, int y) {
	for (int r = 0; r < rows; ++r) {
		for (int c = 0; c < cols; ++c) {
			const uint8_t* cell = vram + 0xA000 + ((row + r) * 32 + col + c) * 2;
			uint16_t word = (uint16_t) (cell[0] | cell[1] << 8);
			const uint8_t* t = s->l3[word & 0x1FF];
			int pal = (word >> 10) & 7;
			bool hf = word & 0x4000, vf = word & 0x8000;
			for (int i = 0; i < 64; ++i) {
				int k = t[(vf ? 7 - i / 8 : i / 8) * 8 + (hf ? 7 - i % 8 : i % 8)];
				int X = x + c * 8 + i % 8, Y = y + r * 8 + i / 8;
				if (!k || X < p.x0 || X >= p.x1 || Y < p.y0 || Y >= p.y1) continue;
				int ci = pal * 4 + k;
				p.px[Y * p.w + X] = colour((uint16_t) (wram[RAM_PALETTE + ci * 2] | wram[RAM_PALETTE + ci * 2 + 1] << 8));
			}
		}
	}
}

/* the keyhole and key at twice their size (48 x 32): SMW-16's mark */
static void draw_key_big(const Smw* s, Pic p, int x, int y, bool dim) {
	uint32_t small[24 * 16] = { 0 };
	Pic q = pic(small, 24, 16);
	draw_key(s, q, 0, 0, dim);
	for (int i = 0; i < 48 * 32; ++i) {
		uint32_t c = small[(i / 48 / 2) * 24 + (i % 48) / 2];
		int X = x + i % 48, Y = y + i / 48;
		if (c && X >= p.x0 && X < p.x1 && Y >= p.y0 && Y < p.y1) p.px[Y * p.w + X] = c;
	}
}

void smw_draw_level(const Smw* s, const SmwLevelLayout* l, const SmwState* st, const uint8_t* vram, const uint8_t* wram, uint32_t* px) {
	Pic p = pic(px, l->w, l->h);
	draw_pattern(s, p);
	draw_frame(s, p, l->statusX, l->statusY, l->statusW / 8, l->statusH / 8);
	if (l->hasList) draw_frame(s, p, l->listFrameX, l->statusY, SMW_COL_W / 8 + 2, l->statusH / 8);
	draw_top_bar(s, p, l->statusY - 8, st);
	/* the status bar's own pieces, from where the game has them (the rows
	 * and columns of its layer 3), spread out: on the left the player's
	 * name and lives, the Dragon Coins, the bonus stars; on the right the
	 * time, the coins, the score */
	int ix = l->statusX + 8, iy = l->statusY + 8, iw = l->statusW - 16, rx = ix + iw - 8;
	status_piece(s, p, vram, wram, 2, 2, 5, 2, ix + 8, iy + 8);       /* MARIO / x lives */
	status_piece(s, p, vram, wram, 19, 2, 3, 2, rx - 24, iy + 8);     /* TIME / the time */
	status_piece(s, p, vram, wram, 8, 2, 4, 1, ix + 8, iy + 32);      /* the Dragon Coins of this visit */
	status_piece(s, p, vram, wram, 25, 2, 5, 1, rx - 40, iy + 32);    /* the coins */
	status_piece(s, p, vram, wram, 9, 3, 2, 1, ix + 8, iy + 52);      /* the star and its x */
	status_piece(s, p, vram, wram, 12, 2, 2, 2, ix + 24, iy + 44);    /* the bonus stars, in the tall digits */
	status_piece(s, p, vram, wram, 23, 3, 7, 1, rx - 56, iy + 52);    /* the score */
	/* the reserve box and its item (a sprite in the game: the 16 x 16 at
	 * the item's tile of graphics file 00, in its palette) */
	status_piece(s, p, vram, wram, 14, 1, 4, 4, l->boxX, l->boxY);
	if (st->reserve >= 1 && st->reserve <= 4) {
		int tile = rb(s, ITEM_BOX_TILES + (uint32_t) st->reserve - 1) & 0x7F;
		int pal = st->reserve == 3 ? 2 : (rb(s, ITEM_BOX_PROPS + (uint32_t) st->reserve - 1) >> 1) & 7;
		if (pal > 5) pal = 0;
		const uint32_t* col = s->sprcol[pal];
		for (int q = 0; q < 4; ++q) gfx_tile(p, s->items[tile + (q & 1) + (q >> 1) * 16], col, l->boxX + 8 + (q & 1) * 8, l->boxY + 7 + (q >> 1) * 8, false, false, false);
	}
	/* SMW-16: the level's secret exit, dark until found; nothing for a level without one */
	const SmwLevel* cur = by_translevel(s, st->translevel);
	if (cur && cur->secret) draw_key_big(s, p, rx - 48, l->boxY, !st->secretFound);
	/* the switch palaces */
	for (int i = 0; i < 4; ++i) draw_block(s, p, ix + (iw - 76) / 2 + i * 20, l->boxY + 48, i, st->switches[i]);
}

bool smw_can_drop(const SmwState* st) {
	return st->level && st->reserve && !st->paused && !st->message;
}

void smw_draw_mario(const Smw* s, const uint8_t* vram, const uint8_t* wram, uint32_t* px, int* x, int* y) {
	/* two 16 x 16 sprites, tiles 00 and 02 of the sprites' first page
	 * (video RAM $6000), the player's own palette (colours $80 on) */
	for (int i = 0; i < 16 * 32; ++i) px[i] = 0;
	for (int part = 0; part < 2; ++part) {
		for (int q = 0; q < 4; ++q) {
			int tile = part * 2 + (q & 1) + (q >> 1) * 16;
			const uint8_t* t = vram + 0xC000 + tile * 32;
			for (int ty = 0; ty < 8; ++ty) {
				for (int tx = 0; tx < 8; ++tx) {
					int b = 7 - tx;
					int c = ((t[ty * 2] >> b) & 1) | ((t[ty * 2 + 1] >> b) & 1) << 1 | ((t[16 + ty * 2] >> b) & 1) << 2 | ((t[17 + ty * 2] >> b) & 1) << 3;
					if (!c) continue;
					/* colours $86 on are the player's own, sent to the screen each
					 * frame from the ROM's table the game points at ($0D82) */
					uint16_t v = c >= 6 ? rw(s, (uint32_t) (wram[RAM_PLAYER_COLOURS] | wram[RAM_PLAYER_COLOURS + 1] << 8) + (uint32_t) (c - 6) * 2)
					                    : (uint16_t) (wram[RAM_PALETTE + (0x80 + c) * 2] | wram[RAM_PALETTE + (0x80 + c) * 2 + 1] << 8);
					px[(part * 16 + (q >> 1) * 8 + ty) * 16 + (q & 1) * 8 + tx] = colour(v);
				}
			}
		}
	}
	*x = 30, *y = 5; /* on the page, as on the game's picture */
}

void smw_draw_rows(const Smw* s, const SmwRow* rows, int n, uint32_t* px) {
	Pic p = pic(px, SMW_COL_W, n * SMW_ROW_H);
	memset(px, 0, (size_t) SMW_COL_W * (size_t) (n * SMW_ROW_H) * 4);
	for (int r = 0; r < n; ++r) {
		int y = r * SMW_ROW_H;
		if (rows[r].level < 0) {
			/* between two maps: a rule of the frame's own edge */
			for (int tx = 1; tx < SMW_COL_W / 8 - 1; ++tx) l3_word(s, p, tx * 8, y + 4, W7(T_FRAME_EDGE));
			continue;
		}
		const SmwLevel* l = &s->levels[rows[r].level];
		for (int i = 0; i < l->nameLen; ++i) l3_text(s, p, 8 + i * 8, y + 4, T_LETTER + l->name[i]);
		draw_star(s, p, 160, y, !rows[r].exit);
		if (l->secret) draw_key(s, p, 176, y, !rows[r].secret);
	}
}

void smw_draw_cursor(const Smw* s, uint32_t* px) {
	/* the title menu's triangle in the title's own colours (black round red) */
	uint32_t col[4] = { 0, colour(rw(s, TITLE_CURSOR_COLOURS)), colour(rw(s, TITLE_CURSOR_COLOURS + 2)), 0 };
	for (int i = 0; i < 64; ++i) px[i] = col[s->l3[T_CURSOR][i] & 3];
}
