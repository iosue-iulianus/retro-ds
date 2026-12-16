/* Final Fantasy VI (see ff6.h, docs/games/final-fantasy-vi.md). */
#include "ff6.h"

#include <stdlib.h>
#include <string.h>

bool ff6_is(const char* gameCode) {
	/* (1.1, Rev 1: only banks C1 and C2's battle code differ; every table
	 * RetroDS reads, the RAM and the handlers it tells the game's parts by
	 * are the same) */
	return gameCode && (!strcmp(gameCode, FF6_CODE) || !strcmp(gameCode, FF6_CODE_REV1));
}

/* The NMI handlers the game's programs install (measured, Nov 26, 2026) */
Ff6Part ff6_part(Emu* e) {
	if (emu_read8(e, 0x7E1500) != 0x5C) return FF6_OTHER; /* (JML) */
	uint32_t nmi = emu_read24(e, 0x7E1501);
	if (nmi == 0xC00182) return FF6_FIELD;
	if (nmi == 0xC10BA7) return FF6_BATTLE;
	if (nmi == 0xC31387) return FF6_MENU;
	if ((nmi >> 16) == 0xEE) return FF6_WORLD; /* (the world map's programs, bank $EE) */
	return FF6_OTHER;
}

const char* ff6_part_name(Ff6Part p) {
	static const char* const names[] = { "other", "field", "world map", "battle", "menu" };
	return p >= 0 && p <= FF6_MENU ? names[p] : "?";
}

static int list_scroll(Emu* e, int menu, int slot); /* (below, with the lists) */

void ff6_battle(Emu* e, Ff6Battle* b) {
	memset(b, 0, sizeof(*b));
	b->open = emu_read8(e, 0x7E7BCA) != 0;
	b->menu = emu_read8(e, 0x7E7BC2);
	b->next = emu_read8(e, 0x7E7BC3);
	b->closing = emu_read8(e, 0x7E7BCB) != 0;
	b->shown = ff6_menu_shown(b->menu, b->next);
	b->slot = emu_read8(e, 0x7E62CA) & 3;
	b->cursor = emu_read8(e, 0x7E890F + (uint32_t) b->slot) & 3;
	/* each slot's four commands: number, flags (bit 7: greyed), targeting;
	 * Relm controlling a monster ($62CC + slot): its attacks instead
	 * ($205E, the same shape, attack numbers) */
	b->control = emu_read8(e, 0x7E62CC + (uint32_t) b->slot) != 0;
	for (int i = 0; i < 4; ++i) {
		uint32_t a = (b->control ? 0x7E205E : 0x7E202E) + (uint32_t) (b->slot * 12 + i * 3);
		uint8_t n = emu_read8(e, a), f = emu_read8(e, a + 1);
		b->cmd[i] = n == 0xFF ? -1 : n;
		b->disabled[i] = n == 0xFF || (f & 0x80);
	}
	/* Config's Command set, as the battle took it when it began ($2F2E:
	 * not 0 is short; the save's $1D4D bit 7 isn't read again) */
	b->shortSet = emu_read8(e, 0x7E2F2E) != 0;
	b->partyTarget = emu_read8(e, 0x7E7B7D) & 0x0F;
	b->monTarget = emu_read8(e, 0x7E7B7E) & 0x3F;
	b->slotStopped = emu_read8(e, 0x7E7B94) != 0;
	b->monAlive = 0;
	for (int i = 0; i < 6; ++i) {
		/* alive, by the game's own rule for its name window
		 * (UpdateMonsterGfxBuf): here ($3AA8 + 2n bit 0), not died or
		 * escaped ($3A3A's bit), on the field ($3409's: not waiting to
		 * enter), and not dead, petrified or a zombie ($3EEC + 2n) */
		bool here = emu_read8(e, 0x7E3AA8 + 2 * (uint32_t) i) & 1, dead = emu_read8(e, 0x7E3EEC + 2 * (uint32_t) i) & 0xC2;
		bool gone = emu_read8(e, 0x7E3A3A) >> i & 1, in = emu_read8(e, 0x7E3409) >> i & 1;
		if (here && !dead && !gone && in) b->monAlive |= 1 << i;
		uint16_t id = emu_read16(e, 0x7E2001 + 2 * (uint32_t) i);
		b->monType[i] = id == 0xFFFF ? -1 : id & 0x1FF;
		/* (MONSTER_FLAG::HIDE_NAME: the game leaves it out of its name window) */
		if (emu_read8(e, 0x7E3C9D + 2 * (uint32_t) i) & 0x04) b->monHide |= 1 << i;
		b->monX[i] = emu_read16(e, 0x7E80C3 + 2 * (uint32_t) i);
		b->monY[i] = emu_read16(e, 0x7E80CF + 2 * (uint32_t) i);
	}
	/* (an open list's scroll, as the game keeps it for this character) */
	b->listScroll = b->open ? list_scroll(e, b->shown, b->slot) : 0;
	b->targetFlags = emu_read8(e, 0x7E7A84);
	b->validParty = emu_read8(e, 0x7E201D) & emu_read8(e, 0x7E61AC) & emu_read8(e, 0x7E61AD) & emu_read8(e, 0x7E6193) & 0x0F;
	b->validMons = emu_read8(e, 0x7E0092) & 0x3F;
	b->attack = emu_read8(e, 0x7E7A85);
	/* the action being chosen: the game's buffer of four ($2BAE, 8 bytes
	 * each: the character's slot, the command, the attack...), the one
	 * its menu is filling ($7B80 & 3; the others hold what was chosen
	 * before) */
	uint32_t act = 0x7E2BAE + 8 * (uint32_t) (emu_read8(e, 0x7E7B80) & 3);
	b->actionCmd = emu_read8(e, act + 1) == 0xFF ? -1 : emu_read8(e, act + 1);
	b->itemHeld = emu_read8(e, 0x7E7B02) != 0;
	b->itemHeldAt = emu_read16(e, 0x7E7B03) / 5;
}

/* ---- FF6-3: touch, written as the game's menu does it */

static const WriteRange ff6Writes[] = {
	{ 0x7E890F, 4, "the command lists' cursors (FF6-3)" },
	{ 0x7E8913, 0x58, "the battle lists' cursors: Magic, Lore, Rage, Dance, Magitek, Item, Throw, Tools (FF6-3)" },
	{ 0x7E7B7D, 3, "the target cursor: the party, the monsters, on all of a side (FF6-3; FF6-2, the D-pad on the target page)" },
	{ 0x7E7ACE, 2, "the target cursor's group and its place in it (FF6-2: the D-pad on the target page)" },
};

const WriteRange* ff6_write_ranges(int* n) {
	*n = (int) (sizeof ff6Writes / sizeof ff6Writes[0]);
	return ff6Writes;
}

int ff6_command_writes(const Ff6Battle* b, int row, Write* out) {
	if (!b->open || b->menu != FF6_MENU_COMMANDS || row < 0 || row > 3 || b->disabled[row]) return -1;
	out[0] = (Write) { 0x7E890F + (uint32_t) b->slot, (uint8_t) row };
	return 1;
}

/* the targeting flags ($7A84) */
#define T_MANUAL 0x01   /* the cursor can be moved */
#define T_ONE_SIDE 0x02 /* not to the other side */
#define T_AUTO 0x10     /* no A needed */
#define T_MULTI 0x20    /* L or R puts it on everyone of a side */
#define T_ROULETTE 0x80

/* the target page has its All button: the game lets this action be put on
 * everyone of a side (its L or R on the target select) */
static bool target_all(const Ff6Battle* b) {
	int f = b->targetFlags;
	return (f & T_MANUAL) && (f & T_MULTI) && !(f & (T_ROULETTE | T_AUTO));
}
/* ... and the cursor is on more than one now */
static bool target_spread(const Ff6Battle* b) {
	int n = 0;
	for (int i = 0; i < 6; ++i) n += b->monTarget >> i & 1;
	for (int s = 0; s < 4; ++s) n += b->partyTarget >> s & 1;
	return n > 1;
}

int ff6_target_writes(const Ff6Battle* b, int want, Write* out) {
	if (!b->open || b->menu != FF6_MENU_TARGET || want < 0 || want > 9) return -1;
	bool party = want < 4;
	int bit = 1 << (party ? want : want - 4);
	/* covered already (a spell on all of them, or the one the cursor's on) */
	if ((party ? b->partyTarget : b->monTarget) & bit) return 0;
	int f = b->targetFlags;
	/* a roulette (the Lore of that name, the only one in the ROM): the
	 * game's cursor goes round by itself and A stops it, so a tap on any
	 * target is A alone */
	if (f & T_ROULETTE) return 0;
	/* a target that can't be moved (Morph, Rage, Dance, Runic: the hand on
	 * the character themselves), or an automatic one: a tap on any target
	 * is A alone, which confirms it where it is (the owner, Dec 8, 2026) */
	if ((f & T_AUTO) || !(f & T_MANUAL)) return 0;
	/* only to the side the cursor's on, for an action kept to one */
	if ((f & T_ONE_SIDE) && (party ? !b->partyTarget : !b->monTarget)) return -1;
	/* a target the game would take: present and targetable */
	if (!((party ? b->validParty : b->validMons) & bit)) return -1;
	out[0] = (Write) { 0x7E7B7D, (uint8_t) (party ? bit : 0) };
	out[1] = (Write) { 0x7E7B7E, (uint8_t) (party ? 0 : bit) };
	return 2;
}

/* ---- FF6-2: the D-pad on the target page (see ff6.h). The page's
 * layout, as ff6_battle_draw lays it: the enemies two across (the i-th at
 * column i % 2, row i / 2), the party's row under them, a button a slot,
 * 8 tiles wide; the two slots on the left lie under the left column, the
 * two on the right under the right. */

static bool target_ok(const Ff6BattleView* v, int t) {
	if (t < 0 || t > 9) return false;
	if (t < 4) return v->f[t].here && (v->menu.validParty >> t & 1);
	return v->menu.validMons >> (t - 4) & 1;
}

/* the lowest enemy of a column the game could take; -1 none */
static int column_foot(const Ff6BattleView* v, int col) {
	for (int i = v->nEnemies - 1; i >= 0; --i) {
		if (i % 2 == col && target_ok(v, 4 + v->enemy[i])) return 4 + v->enemy[i];
	}
	return -1;
}

int ff6_target_step(const Ff6BattleView* v, int from, uint32_t dir) {
	bool oneSide = v->menu.targetFlags & T_ONE_SIDE;
	if (from < 0 || from > 9) return -1;
	if (from < 4) {
		/* the party's row: along it, a slot that can't be taken stepped over */
		if (dir == K_LEFT || dir == K_RIGHT) {
			for (int s = from + (dir == K_LEFT ? -1 : 1); s >= 0 && s < 4; s += dir == K_LEFT ? -1 : 1) {
				if (target_ok(v, s)) return s;
			}
			return -1;
		}
		/* Up: the lowest enemy above (the other column's when this one has none) */
		if (dir != K_UP || oneSide) return -1;
		int col = from < 2 ? 0 : 1, t = column_foot(v, col);
		return t >= 0 ? t : column_foot(v, 1 - col);
	}
	int at = -1;
	for (int i = 0; i < v->nEnemies; ++i) {
		if (v->enemy[i] == from - 4) at = i;
	}
	if (at < 0) return -1;
	if (dir == K_LEFT || dir == K_RIGHT) {
		int to = dir == K_LEFT ? at - 1 : at + 1;
		if (to / 2 != at / 2 || to < 0 || to >= v->nEnemies || !target_ok(v, 4 + v->enemy[to])) return -1;
		return 4 + v->enemy[to];
	}
	for (int to = at + (dir == K_UP ? -2 : 2); to >= 0 && to < v->nEnemies; to += dir == K_UP ? -2 : 2) {
		if (target_ok(v, 4 + v->enemy[to])) return 4 + v->enemy[to];
	}
	if (dir != K_DOWN || oneSide) return -1;
	/* Down past the last enemy of a column: the party's button nearest
	 * under it (the buttons' middles, in tiles: a column's 10 and 30, a
	 * slot's 4 + 8 s) */
	int best = -1, bestD = 1 << 30, cx = 10 + 20 * (at % 2);
	for (int s = 0; s < 4; ++s) {
		int d = abs(4 + 8 * s - cx);
		if (target_ok(v, s) && d < bestD) best = s, bestD = d;
	}
	return best;
}

/* the game's target groups ($7ACE: 0 and 2 monsters, 1 and 3 characters;
 * two of each only in a pincer or a side attack): each a list of up to six
 * numbers at $7A86 + 6 g (FF: none) and a mask of who is in it at $7B79 +
 * g; $7ACF the cursor's place in its group's list */
int ff6_target_place(Emu* e, const Ff6Battle* b, int want, Write* out) {
	if (!b->open || b->menu != FF6_MENU_TARGET || want < 0 || want > 9) return -1;
	bool party = want < 4;
	int num = party ? want : want - 4;
	if (!((party ? b->validParty : b->validMons) >> num & 1)) return -1;
	for (int g = party ? 1 : 0; g < 4; g += 2) {
		if (!(emu_read8(e, 0x7E7B79 + (uint32_t) g) >> num & 1)) continue;
		for (int i = 0; i < (party ? 4 : 6); ++i) {
			if (emu_read8(e, 0x7E7A86 + (uint32_t) (6 * g + i)) != num) continue;
			out[0] = (Write) { 0x7E7ACE, (uint8_t) g };
			out[1] = (Write) { 0x7E7ACF, (uint8_t) i };
			out[2] = (Write) { 0x7E7B7D, (uint8_t) (party ? 1 << num : 0) };
			out[3] = (Write) { 0x7E7B7E, (uint8_t) (party ? 0 : 1 << num) };
			out[4] = (Write) { 0x7E7B7F, 0 };
			return 5;
		}
	}
	return -1;
}

int ff6_target_at(Emu* e, const Ff6BattleView* v) {
	const Ff6Battle* b = &v->menu;
	int g = emu_read8(e, 0x7E7ACE) & 3, i = emu_read8(e, 0x7E7ACF);
	int num = i < 6 ? emu_read8(e, 0x7E7A86 + (uint32_t) (6 * g + i)) : 0xFF, at = -1;
	/* (where the game's own moves start from: its group and place, if its
	 * hand is there; else the one target its hand is on) */
	if ((g & 1) && num < 4 && (b->partyTarget >> num & 1)) at = num;
	else if (!(g & 1) && num < 6 && (b->monTarget >> num & 1)) at = 4 + num;
	else {
		int n = 0;
		for (int t = 0; t < 10; ++t) {
			if ((t < 4 ? b->partyTarget >> t : b->monTarget >> (t - 4)) & 1) at = t, ++n;
		}
		if (n != 1) return -1;
	}
	/* (a button of the page: a character on a line of the party's window,
	 * an enemy with a button) */
	if (at < 4) return v->f[at].here ? at : -1;
	for (int k = 0; k < v->nEnemies; ++k) {
		if (v->enemy[k] == at - 4) return at;
	}
	return -1;
}

/* the lists (cursor.asm's states): their cursor bytes (+ slot; scroll 0:
 * none), how many across, the most they scroll, how many rows */
typedef struct {
	int menu;
	uint32_t scroll, x, y;
	int cols, maxScroll, rows;
} ListDef;
static const ListDef listDefs[] = {
	{ FF6_MENU_MAGIC, 0x7E8913, 0x7E8917, 0x7E891B, 2, 23, 54 },
	{ FF6_MENU_ITEM, 0x7E8947, 0x7E894B, 0x7E894F, 1, 251, 256 },
	{ FF6_MENU_LORE, 0x7E891F, 0x7E8923, 0x7E8927, 1, 20, 24 },
	{ FF6_MENU_RAGE, 0x7E892B, 0x7E892F, 0x7E8933, 2, 124, 256 },
	{ FF6_MENU_DANCE, 0, 0x7E8937, 0x7E893B, 2, 0, 8 },
	{ FF6_MENU_MAGITEK, 0, 0x7E893F, 0x7E8943, 2, 0, 8 },
	{ FF6_MENU_THROW, 0x7E8953, 0x7E8957, 0x7E895B, 1, 251, 256 },
	{ FF6_MENU_TOOLS, 0x7E895F, 0x7E8963, 0x7E8967, 2, 0, 8 },
};

static const ListDef* list_def(int menu) {
	if (menu == FF6_MENU_ESPER) menu = FF6_MENU_MAGIC; /* (its esper window: the Magic list's page) */
	for (size_t i = 0; i < sizeof listDefs / sizeof listDefs[0]; ++i) {
		if (listDefs[i].menu == menu) return &listDefs[i];
	}
	return NULL;
}

int ff6_menu_shown(int menu, int next) {
	/* (states that only pass, the one to come behind them: 01 waiting for
	 * a window, 02 the next state, 17 / 18 a list scrolling a line, 31 the
	 * Item list drawn again) */
	if (menu == 0x01 || menu == 0x02 || menu == 0x17 || menu == 0x18 || menu == 0x31) menu = next;
	switch (menu) {
	case FF6_MENU_COMMANDS: case FF6_MENU_ROW: case FF6_MENU_DEF: case FF6_MENU_TARGET:
	case FF6_MENU_MAGIC: case FF6_MENU_ESPER: case FF6_MENU_ITEM: case FF6_MENU_LORE: case FF6_MENU_RAGE:
	case FF6_MENU_DANCE: case FF6_MENU_MAGITEK: case FF6_MENU_THROW: case FF6_MENU_TOOLS:
	case FF6_MENU_BLITZ: case FF6_MENU_BUSHIDO: case FF6_MENU_EQUIP:
		return menu;
	case 0x41: /* (the status window for choosing a character: it starts the target select) */
		return FF6_MENU_TARGET;
	case FF6_MENU_SLOT: case 0x32: case 0x39: case 0x07: case 0x3A: case 0x34: /* (Slot's fades in and out) */
		return FF6_MENU_SLOT;
	default: /* (a window opening or closing, the menu closing: 0F, 10) */
		return FF6_SHOWN_HOLD;
	}
}

bool ff6_list_menu(int menu) {
	return list_def(menu) != NULL;
}

/* a list's scroll for a character: the first row the game's window shows (0 for a list that doesn't scroll, or no list) */
static int list_scroll(Emu* e, int menu, int slot) {
	const ListDef* d = list_def(menu);
	return d && d->scroll ? emu_read8(e, d->scroll + (uint32_t) slot) : 0;
}

int ff6_list_writes(const Ff6Battle* b, int index, Write* out) {
	const ListDef* d = list_def(b->shown);
	uint32_t c = (uint32_t) b->slot;
	if (!b->open || !d) return -1;
	if (index == FF6_ESPER && d->menu == FF6_MENU_MAGIC) index = 0; /* (the top row: Up opens the esper) */
	else if (index < 0 || index >= d->rows) return -1;
	/* (a row the game's own window shows, its four from the scroll: the
	 * scroll is left as it is, so the game's window still shows what its
	 * cursor is on. A row outside it: the scroll goes to it; the game
	 * takes its cursor from there but draws its window again only when it
	 * scrolls itself) */
	int row = index / d->cols, scroll = row < d->maxScroll ? row : d->maxScroll, n = 0;
	if (d->scroll && row >= b->listScroll && row <= b->listScroll + 3) scroll = b->listScroll;
	if (d->scroll) out[n++] = (Write) { d->scroll + c, (uint8_t) scroll };
	else scroll = 0;
	out[n++] = (Write) { d->y + c, (uint8_t) (row - scroll) };
	out[n++] = (Write) { d->x + c, (uint8_t) (index % d->cols) };
	return n;
}

int ff6_list_keys(const Ff6Battle* b, int index, uint32_t keys[3]) {
	/* the esper's window open: A summons; a spell: Down closes it (the
	 * cursor as written), a pause, A */
	if (b->shown == FF6_MENU_ESPER) return index == FF6_ESPER ? (keys[0] = K_A, 1) : (keys[0] = K_DOWN, keys[1] = 0, keys[2] = K_A, 3);
	if (index == FF6_ESPER) return keys[0] = K_UP, keys[1] = 0, keys[2] = K_A, 3;
	if (b->shown != FF6_MENU_ITEM) return keys[0] = K_A, 1;
	if (b->itemHeld && b->itemHeldAt == index) return keys[0] = K_A, 1;
	int n = 0;
	if (b->itemHeld) keys[n++] = K_B;
	keys[n++] = K_A, keys[n++] = K_A;
	return n;
}

static const uint8_t* at(const Ff6Rom* r, uint32_t a); /* (the ROM at an address: below) */

/* the Blitz codes' buttons (the disassembly's BlitzButtonMaskTbl, by
 * BLITZ_CODE: none, A, B, X, Y, L, R, down-left, down, down-right, right,
 * up-right, up, up-left, left) */
static const uint32_t blitzKeys[15] = {
	0, K_A, K_B, K_X, K_Y, K_L, K_R, K_DOWN | K_LEFT, K_DOWN, K_DOWN | K_RIGHT, K_RIGHT, K_UP | K_RIGHT, K_UP, K_UP | K_LEFT, K_LEFT,
};

/* a Blitz's code from the ROM (C4/7A40: 12 bytes each, 11 buttons, A
 * last, then the count x 2) */
static int blitz_code(const Ff6Rom* rom, int k, uint8_t code[11]) {
	const uint8_t* b = at(rom, 0xC47A40 + 12 * (uint32_t) (k & 7));
	int n = b[11] / 2;
	if (n > 11) n = 11;
	for (int i = 0; i < n; ++i) code[i] = b[i] < 15 ? b[i] : 0;
	return n;
}

int ff6_blitz_keys(const Ff6Rom* rom, int k, uint32_t keys[11]) {
	if (!rom || k < 0 || k > 7) return 0;
	uint8_t code[11];
	int n = blitz_code(rom, k, code);
	for (int i = 0; i < n; ++i) keys[i] = blitzKeys[code[i]];
	return n;
}

/* a list's row: what it holds (FF: nothing), its MP cost or how many,
 * greyed */
static bool list_row(Emu* e, const Ff6Battle* m, int menu, int i, uint8_t* id, uint8_t* val, bool* off) {
	uint32_t slot = (uint32_t) m->slot, a;
	*val = 0, *off = false;
	switch (menu) {
	case FF6_MENU_MAGIC:
	case FF6_MENU_LORE:
		/* the spell lists: $208E + 316 x slot, 4 bytes a row (spell, greyed,
		 * targeting, MP): the esper, 54 spells, 24 lores */
		a = 0x7E208E + 316 * slot + 4 * (uint32_t) (i + (menu == FF6_MENU_MAGIC ? 1 : 55));
		*id = emu_read8(e, a), *off = emu_read8(e, a + 1) & 0x80, *val = emu_read8(e, a + 3);
		break;
	case FF6_MENU_ITEM:
		/* the inventory: $2686, 5 bytes (item, use flags: bit 7 not in
		 * battle, targeting, how many, equip) */
		a = 0x7E2686 + 5 * (uint32_t) i;
		*id = emu_read8(e, a), *off = emu_read8(e, a + 1) & 0x80, *val = emu_read8(e, a + 3);
		break;
	case FF6_MENU_RAGE:
		*id = emu_read8(e, 0x7E257E + (uint32_t) i); /* (the rages known: monsters) */
		break;
	case FF6_MENU_DANCE:
		*id = emu_read8(e, 0x7E267E + (uint32_t) i); /* (bit 7: not known) */
		if (*id & 0x80) *id = 0xFF;
		break;
	case FF6_MENU_MAGITEK: {
		/* the ROM's tables (C1/910C Terra's, C1/9114 the others': FF none),
		 * Terra by her battle graphic ($2EAE + 32 x slot, 0) */
		static const uint8_t terraTek[8] = { 0, 1, 2, 3, 4, 5, 6, 7 }, otherTek[8] = { 0, 1, 2, 0xFF, 4, 0xFF, 0xFF, 0xFF };
		bool terra = emu_read8(e, 0x7E2EAE + 32 * slot) == 0;
		*id = i < 8 ? (terra ? terraTek : otherTek)[i] : 0xFF;
		break;
	}
	case FF6_MENU_THROW:
	case FF6_MENU_TOOLS:
		/* the list the game filters for them: $4005, 3 bytes (item, how
		 * many, targeting) */
		a = 0x7E4005 + 3 * (uint32_t) i;
		*id = emu_read8(e, a), *val = emu_read8(e, a + 1);
		break;
	default:
		return false;
	}
	return *id != 0xFF;
}

/* ---- FF6-5: the party screen (see ff6.h) */

#include <stdio.h>
#include <stdlib.h>

struct Ff6Rom {
	uint8_t* d;
	size_t n;
};

Ff6Rom* ff6_rom_load(const char* path) {
	FILE* f = path ? fopen(path, "rb") : NULL;
	if (!f) return NULL;
	fseek(f, 0, SEEK_END);
	long n = ftell(f);
	fseek(f, 0, SEEK_SET);
	Ff6Rom* r = calloc(1, sizeof(*r));
	r->d = n > 0 ? malloc((size_t) n) : NULL;
	if (!r->d || fread(r->d, 1, (size_t) n, f) != (size_t) n) {
		fclose(f);
		ff6_rom_free(r);
		return NULL;
	}
	fclose(f);
	r->n = (size_t) n;
	if (r->n % 1024 == 512) { /* (a copier header) */
		memmove(r->d, r->d + 512, r->n - 512);
		r->n -= 512;
	}
	if (r->n < 0x300000) {
		ff6_rom_free(r);
		return NULL;
	}
	return r;
}

void ff6_rom_free(Ff6Rom* r) {
	if (!r) return;
	free(r->d);
	free(r);
}

/* a HiROM address ($C0-$FF banks) in the file */
static const uint8_t* at(const Ff6Rom* r, uint32_t addr) {
	uint32_t o = addr & 0x3FFFFF;
	return o < r->n ? r->d + o : r->d;
}

static uint16_t rd16(const uint8_t* p) {
	return (uint16_t) (p[0] | p[1] << 8);
}

#define CHAR_GOGO 12

bool ff6_control(Emu* e, Ff6Part part) {
	/* the field: its own test before it opens the menu (field/menu.asm):
	 * no event script running, the pointer at EventScript::NoEvent */
	if (part == FF6_FIELD) return emu_read16(e, 0x7E00E5) == 0x0000 && emu_read8(e, 0x7E00E7) == 0xCA;
	/* the world map's (world/move.asm: "branch if an event is running",
	 * $E7 bit 0, on foot and in a vehicle; the pad is read only when it's
	 * clear, the script's commands run when it's set)
	 * (and its picture up, $23: it starts black and sets the flag for a
	 * script waiting to run before its first picture, two frames after
	 * its program takes over; a scene that moves to the world map goes on) */
	if (part == FF6_WORLD) return !(emu_read8(e, 0x7E00E7) & 0x01) && (emu_read8(e, 0x7E0023) & 0x0F);
	return false;
}

bool ff6_menu_closing(Emu* e) {
	return emu_read8(e, 0x7E0027) == 0xFF;
}

int ff6_bright(Emu* e, Ff6Part part, const uint32_t* fb, int w, int h) {
	if (part == FF6_FIELD) return emu_read8(e, 0x7E004C) >> 4;
	if (part == FF6_WORLD) return emu_read8(e, 0x7E0023) & 0x0F;
	/* a battle paused (START): the game halves its picture's brightness and
	 * draws no word (its flag, btlgfx's wBattleIsPaused) */
	if (part == FF6_BATTLE) return emu_read8(e, 0x7E62AB) ? 7 : 15;
	if (part != FF6_MENU || !fb) return 15;
	int most = 0;
	for (int y = 0; y < h; y += 2) {
		const uint32_t* row = fb + (size_t) y * (size_t) w;
		for (int x = 0; x < w; x += 2) {
			uint32_t c = row[x];
			int r = (int) (c & 0xFF), g = (int) (c >> 8 & 0xFF), b = (int) (c >> 16 & 0xFF);
			int m = r > g ? r : g;
			if (b > m) m = b;
			if (m > most) most = m;
		}
	}
	return most >= 240 ? 15 : most * 15 / 248;
}

bool ff6_ending(Emu* e, const Ff6Rom* rom) {
	/* (the field's event pointer as the field saved it before handing over:
	 * the menu program uses the direct page for itself, the field's copy
	 * is at $1200, PushDP. Found running the real ending in the harness:
	 * the live $E5 is the menu program's own by then) */
	uint32_t pc = emu_read16(e, 0x7E12E5) | (uint32_t) emu_read8(e, 0x7E12E7) << 16;
	/* (the event scripts are in banks CA to CC) */
	if (!rom || pc < 0xCA0000 || pc > 0xCCFFFF) return false;
	return *at(rom, pc) == 0xBA;
}

/* FF6-1: the game's start-up script (measured from power-on in the harness,
 * Dec 14, 2026; the same bytes in 1.0 and Rev 1): the field's event script
 * starts at CA/0003, a call to CA/5E33, whose first command is $A9 (the
 * title: the cutscene program, the field's direct page saved at $1200
 * meanwhile, so its event pointer reads at $12E5); then a new game's party
 * is made, the narration is called from CA/5E8E (the return address CA/5E92
 * on the event stack, $0594 + 9, while it runs: the stack pointer $E8 past
 * 9), and $AA at CA/5E92 is the march. With a save the script jumps back
 * to its load screen at CA/5E23 instead, below this range. */
#define EV_START 0xCA0003
#define EV_TITLE 0xCA5E33
#define EV_MARCH 0xCA5E92

bool ff6_dark(Emu* e, const Ff6Rom* rom) {
	if (!rom || *at(rom, EV_TITLE) != 0xA9 || *at(rom, EV_MARCH) != 0xAA) return false;
	/* power-on: no program has put its interrupt handler in yet */
	if (emu_read8(e, 0x7E1500) != 0x5C) return true;
	uint32_t nmi = emu_read24(e, 0x7E1501);
	if (nmi == 0x7E7233) {
		/* the cutscene program: the title; the march before its first state */
		uint32_t pc = emu_read24(e, 0x7E12E5);
		if (pc == EV_TITLE) return true;
		return pc == EV_MARCH && emu_read8(e, 0x7E0019) == 0;
	}
	if (nmi != 0xC00182) return false;
	/* the field: the script not started yet (its first frames), at its
	 * call, between the title and the march, or in the narration */
	uint32_t pc = emu_read24(e, 0x7E00E5);
	if (pc == 0 || pc == EV_START || (pc >= EV_TITLE && pc <= EV_MARCH)) return true;
	return emu_read8(e, 0x7E00E8) > 9 && emu_read24(e, 0x7E0594 + 9) == EV_MARCH;
}

bool ff6_march_starting(Emu* e, const Ff6Rom* rom) {
	if (!rom || *at(rom, EV_MARCH) != 0xAA) return false;
	if (emu_read8(e, 0x7E1500) != 0x5C || emu_read24(e, 0x7E1501) != 0x7E7233) return false;
	return emu_read24(e, 0x7E12E5) == EV_MARCH && emu_read8(e, 0x7E0019) == 1;
}

bool ff6_walk_tick(Ff6Walk* w, Emu* e, Ff6Part part) {
	if (part != FF6_FIELD && part != FF6_WORLD) {
		/* (a battle, the menu: neither a scene nor control; the title and
		 * the scenes in programs of their own: nothing to show) */
		if (part == FF6_OTHER) w->scene = FF6_SCENE_FRAMES;
		return false;
	}
	if (ff6_control(e, part)) w->had = true, w->scene = 0;
	else if (w->scene < FF6_SCENE_FRAMES) ++w->scene;
	return w->had && w->scene < FF6_SCENE_FRAMES;
}

static uint32_t abgr(uint16_t c);

/* FF6-7: the march's table rule, as the game's routine works it out
 * (world/rotate.asm, UpdateMode7Vars: the 16 bits at $8B, $4000, divided
 * by the high byte of a count that goes up $124 a line). Past the game's
 * own 224 lines the count is carried on (the game's stops at 8 bits). */
static int march_scale(int i) {
	int d = (i * 292) >> 8;
	return d > 0 ? 0x4000 / d : 0x7FFF;
}

bool ff6_march(Emu* e) {
	/* the cutscene program (its interrupt handler, in work RAM) */
	if (emu_read8(e, 0x7E1500) != 0x5C || emu_read24(e, 0x7E1501) != 0x7E7233) return false;
	/* the march's states with the ground up: 1 and 2; 3 and FF its fade out */
	uint8_t st = emu_read8(e, 0x7E0019);
	if (st != 1 && st != 2 && st != 3 && st != 0xFF) return false; /* (3 lasts a frame, on the way to FF) */
	/* its own marks: HDMA channels 2 to 7 on, the Mode 7 scroll, the centre's X */
	if ((emu_read8(e, 0x7E0031) & 0xFC) != 0xFC) return false;
	if (emu_read16(e, 0x7E0025) != 0x0080 || emu_read16(e, 0x7E003F) != 0x0100) return false;
	/* the table as the rule gives it, no rotation (A, B at $3D00 + 4 i; C, D at $4080 + 4 i) */
	static const int at[] = { 60, 130, 199, 223 };
	for (size_t k = 0; k < sizeof at / sizeof *at; ++k) {
		uint32_t i = (uint32_t) at[k];
		int want = march_scale(at[k]);
		if (emu_read16(e, 0x7E3D00 + 4 * i) != want || emu_read16(e, 0x7E3D02 + 4 * i) != 0) return false;
		if (emu_read16(e, 0x7E4080 + 4 * i) != 0 || emu_read16(e, 0x7E4082 + 4 * i) != want) return false;
	}
	return true;
}

int ff6_march_rise(const Ff6MarchView* v) {
	if (v->n <= FF6_MARCH_LAG || v->read[FF6_MARCH_LAG].state != 1) return 255;
	/* (the ground's palettes, colours 16 to 63: from black to a brightest of
	 * 21 over about ninety frames, measured; the credits' and the snow's
	 * are at full from the start) */
	int most = 0;
	for (int i = 16; i < 64; ++i) {
		uint16_t c = v->shown.pal[i];
		for (int k = 0; k < 3; ++k, c >>= 5) most = (c & 31) > most ? (c & 31) : most;
	}
	return most >= 21 ? 255 : most * 255 / 21;
}

/* (the PPU's own: a 13-bit signed register; the difference of two, clipped) */
static int m7_s13(int v) {
	v &= 0x1FFF;
	return v & 0x1000 ? v - 0x2000 : v;
}

static int m7_clip(int n) {
	return n & 0x2000 ? (n | ~1023) : (n & 1023);
}

static void march_read(Emu* e, Ff6March* m) {
	m->state = emu_read8(e, 0x7E0019);
	m->hofs = (int16_t) emu_read16(e, 0x7E0025), m->vofs = (int16_t) emu_read16(e, 0x7E0027);
	m->cx = (int16_t) emu_read16(e, 0x7E003F), m->cy = (int16_t) emu_read16(e, 0x7E0041);
	m->ini = emu_read8(e, 0x7E0032);
	size_t wn = 0;
	const uint8_t* ram = emu_memory(e, EMU_MEM_WRAM, &wn);
	for (int i = 0; i < 256; ++i) m->pal[i] = ram && wn >= 0x3200 ? rd16(ram + 0x3000 + 2 * i) : 0;
}

bool ff6_march_tick(Ff6MarchView* v, Emu* e) {
	if (!ff6_march(e)) {
		v->n = 0, v->shown.state = 0;
		return false;
	}
	for (int k = FF6_MARCH_LAG; k > 0; --k) v->read[k] = v->read[k - 1];
	march_read(e, &v->read[0]);
	if (v->n <= FF6_MARCH_LAG) ++v->n;
	if (v->n <= FF6_MARCH_LAG) return false;
	/* the picture just made: the scroll and palette of two frames ago, the
	 * brightness of one, the centre of two if the game sent it (its states
	 * 1 and 2 do, each frame; the fade out doesn't: the last one stays) */
	const Ff6March* two = &v->read[FF6_MARCH_LAG];
	const Ff6March* one = &v->read[1];
	int16_t cx = v->shown.cx, cy = v->shown.cy;
	bool sent = one->state == 1 || one->state == 2;
	bool first = v->n == FF6_MARCH_LAG + 1 && v->shown.state == 0;
	v->shown = *two;
	if (!sent && !first) v->shown.cx = cx, v->shown.cy = cy;
	v->shown.ini = one->ini;
	v->shown.state = 1; /* (a centre has been taken) */
	return true;
}

/* the palette at the game's brightness (the screen off, or 0 to 15) */
static void shown_pal(const Ff6March* m, uint32_t pal[256]) {
	int bright = m->ini & 0x80 ? 0 : m->ini & 0x0F;
	for (int i = 0; i < 256; ++i) {
		uint16_t c = m->pal[i];
		/* (as the core's own table of brightness: to the nearest) */
		int r = ((c & 31) * bright * 2 + 15) / 30, g = ((c >> 5 & 31) * bright * 2 + 15) / 30, b = ((c >> 10 & 31) * bright * 2 + 15) / 30;
		pal[i] = abgr((uint16_t) (r | g << 5 | b << 10));
	}
}

void ff6_march_draw(Emu* e, const Ff6March* m, int col0, int line0, int w, int h, uint32_t* out) {
	size_t vn = 0;
	const uint8_t* v = emu_memory(e, EMU_MEM_VRAM, &vn);
	if (!v || vn < 0x10000) {
		for (int i = 0; i < w * h; ++i) out[i] = 0xFF000000u;
		return;
	}
	uint32_t pal[256];
	shown_pal(m, pal);
	/* Mode 7 as the PPU works it (B and C zero: no rotation): the map's
	 * low bytes at video memory's first 16384 words (128 x 128 tiles), a
	 * tile's 64 pixels in the high bytes; the map repeats (M7SEL 0). Video
	 * memory as it is now: the armors' tracks are written into the map */
	int hof = m7_s13(m->hofs), vof = m7_s13(m->vofs), hc = m7_s13(m->cx), vc = m7_s13(m->cy);
	for (int y = 0; y < h; ++y) {
		int row = line0 + y, a = march_scale(row - 24);
		int psx = ((a * m7_clip(hof - hc)) & ~63) + (hc << 8);
		int psy = ((a * (row + 1)) & ~63) + ((a * m7_clip(vof - vc)) & ~63) + (vc << 8);
		int py = psy >> 8;
		const uint8_t* line = v + 2 * (((py >> 3) & 127) * 128);
		int sub = (py & 7) * 8;
		uint32_t* o = out + (size_t) y * (size_t) w;
		for (int x = 0; x < w; ++x) {
			int px = (psx + a * (col0 + x)) >> 8;
			int tile = line[2 * ((px >> 3) & 127)];
			o[x] = pal[v[2 * (tile * 64 + sub + (px & 7)) + 1]];
		}
	}
}

/* FF6-8: the title's picture. Its map as the game keeps it whole (work RAM,
 * 7F:1BC0: 96 rows of 32 tiles, decompressed there by LoadTitleGfx); the
 * picture's row r is that copy's row r (0 to 31), r + 32 (32 to 63: the
 * background's lower half, sent to video memory at the start) or r - 32
 * (64 to 94: sent a row at a time over the upper half as the scroll
 * passes it, cutscene/title.asm's task at 7E/5539). Its tiles: 4 bits a
 * pixel at video memory's word $3000. */
#define TITLE_MAP 0x11BC0 /* (work RAM's offset of 7F:1BC0) */
#define TITLE_GFX 0x6000  /* (video memory's byte of word $3000) */
#define TITLE_SCROLL_END 518
#define FF6_TITLE_LAG 1

static int pix(const uint8_t* t, int bpp, int x, int y);

static int title_row(int r) {
	return r < 32 ? r : r < 64 ? r + 32 : r - 32;
}

bool ff6_title(Emu* e, const Ff6Rom* rom) {
	if (!rom || *at(rom, EV_TITLE) != 0xA9) return false;
	/* the cutscene program (its interrupt handler, in work RAM), run by the start-up script's $A9 */
	if (emu_read8(e, 0x7E1500) != 0x5C || emu_read24(e, 0x7E1501) != 0x7E7233) return false;
	if (emu_read24(e, 0x7E12E5) != EV_TITLE) return false;
	/* the title's states with its picture up (1 to $0B; $FF: its fade out),
	 * not the splash before it, whose picture is the background's right
	 * half (its scroll $25 at $0100; the title's stays 0) */
	uint8_t st = emu_read8(e, 0x7E0019);
	if ((st < 1 || st > 0x0B) && st != 0xFF) return false;
	if (emu_read16(e, 0x7E0025) != 0 || emu_read16(e, 0x7E0027) > TITLE_SCROLL_END) return false;
	/* its own marks: the background's lower half in video memory is the
	 * game's copy's rows 64 to 95 (the half the title never sends again) */
	size_t vn = 0, wn = 0;
	const uint8_t* v = emu_memory(e, EMU_MEM_VRAM, &vn);
	const uint8_t* ram = emu_memory(e, EMU_MEM_WRAM, &wn);
	if (!v || vn < 0x10000 || !ram || wn < 0x20000) return false;
	return !memcmp(v + 2 * 0x800, ram + TITLE_MAP + 64 * 64, 32 * 64);
}

bool ff6_title_tick(Ff6MarchView* v, Emu* e, const Ff6Rom* rom) {
	if (!ff6_title(e, rom)) {
		v->n = 0, v->shown.state = 0;
		return false;
	}
	for (int k = FF6_MARCH_LAG; k > 0; --k) v->read[k] = v->read[k - 1];
	march_read(e, &v->read[0]);
	if (v->n <= FF6_TITLE_LAG) ++v->n;
	if (v->n <= FF6_TITLE_LAG) return false;
	/* the picture just made: the scroll, the palette and the brightness of
	 * the frame before (measured against the game's picture frame by frame,
	 * through the sink, the lightning and the pan: the title's loop sends
	 * what it worked out a frame sooner than the march's does) */
	v->shown = v->read[FF6_TITLE_LAG];
	return true;
}

void ff6_title_draw(Emu* e, const Ff6March* m, int col0, int line0, int w, int h, uint32_t* out) {
	for (int i = 0; i < w * h; ++i) out[i] = 0xFF000000u;
	size_t vn = 0, wn = 0;
	const uint8_t* v = emu_memory(e, EMU_MEM_VRAM, &vn);
	const uint8_t* ram = emu_memory(e, EMU_MEM_WRAM, &wn);
	if (!v || vn < 0x10000 || !ram || wn < 0x20000) return;
	uint32_t pal[256];
	shown_pal(m, pal);
	/* Where the picture has nothing (before its first row, after its last,
	 * and its four empty rows under the cliffs): the sky's own flat colour,
	 * as the picture's top 64 lines are painted (one tile of one colour, in
	 * the cloud bank's palette: it comes up with the picture's fade in).
	 * The PPU itself would show its backdrop colour there, which the game
	 * leaves black till the logo starts and makes the sky's colour from
	 * then on: the same colour whenever the game's own lines show it (the
	 * harness checks, `ff6 title`). The owner's pick, Dec 15, 2026 */
	uint16_t en0 = rd16(ram + TITLE_MAP);
	uint32_t sky = pal[(en0 >> 10 & 7) * 16 + pix(v + TITLE_GFX + 32 * (en0 & 0x3FF), 4, 0, 0)];
	for (int y = 0; y < h; ++y) {
		/* (the PPU's: the picture's line r shows the background's line scroll + r + 1) */
		int t = m->vofs + line0 + y + 1;
		const uint8_t* row = t >= 0 && t < FF6_TITLE_LINES ? ram + TITLE_MAP + 64 * title_row(t >> 3) : NULL;
		uint32_t* o = out + (size_t) y * (size_t) w;
		for (int x = 0; x < w; ++x) {
			int px = col0 + x;
			if (px < 0 || px > 255) continue;
			o[x] = sky;
			if (!row) continue;
			uint16_t en = rd16(row + 2 * (px >> 3));
			int c = pix(v + TITLE_GFX + 32 * (en & 0x3FF), 4, en & 0x4000 ? 7 - (px & 7) : px & 7, en & 0x8000 ? 7 - (t & 7) : t & 7);
			if (c) o[x] = pal[(en >> 10 & 7) * 16 + c];
		}
	}
}

/* FF6-8: the lightning's bolts on the second screen too (the owner's
 * exception to "only the sky", Dec 15, 2026). The game's own: each of its
 * three flash tasks (cutscene/title.asm, 7E/55C8) starts a bolt a frame
 * before its clouds light, three times in four (one in four mirrored), at
 * a random column and 16 to 143 lines down its screen; the bolt is four
 * pictures of 16 x 16 sprites on alternate frames (its script at 7E/574E,
 * mirrored 7E/5766: a picture's address and a count, eight steps), in the
 * sprites' palette 2. Here: the same script, pictures and odds, read
 * from the game's memory, with RetroDS's own dice, for the second
 * screen's lines; its place by the game's rule, kept to the clouds. */
#define BOLT_FLASH 0x563E  /* (work RAM: the flash's script, its second step the brightest palette) */
#define BOLT_SCRIPT 0x574E
#define BOLT_SCRIPT_MIRROR 0x5766
#define BOLT_OBJ 0xC000    /* (video memory's byte of the sprites' tiles, word $6000) */
static const int kFlashPal[FF6_BOLTS] = { 2, 3, 6 };

static uint32_t bolt_dice(Ff6Bolts* s) {
	s->rng = s->rng * 1103515245u + 12345u;
	return s->rng >> 16 & 0xFF;
}

/* A bolt strikes only in the clouds (the owner, Dec 15, 2026): all 48 of
 * its lines within the part of the picture that has them, under the flat
 * sky at its top and over Narshe's cliffs (the picture's lines 64 to 647).
 * Its line down the screen by the game's rule (16 to 143) where the clouds
 * are there, else anywhere they are on this screen; -1: no clouds on it. */
#define TITLE_CLOUDS_TOP 64
#define TITLE_CLOUDS_END 648
#define BOLT_LINES 48

static int bolt_line(Ff6Bolts* s, int scroll, int line0, int lines) {
	/* (the screen's row y is the picture's line scroll + line0 + y + 1) */
	/* (the picture goes on scrolling under a bolt: at most a line every 4 frames, 3 in its 8) */
	int lo = TITLE_CLOUDS_TOP - (scroll + line0 + 1), hi = TITLE_CLOUDS_END - BOLT_LINES - 3 - (scroll + line0 + 1);
	if (lo < 0) lo = 0;
	if (hi > lines - BOLT_LINES) hi = lines - BOLT_LINES;
	uint32_t d = bolt_dice(s);
	if (hi < lo) return -1;
	int glo = lo > 0x10 ? lo : 0x10, ghi = hi < 0x8F ? hi : 0x8F;
	if (ghi >= glo) lo = glo, hi = ghi;
	return lo + (int) (d % (uint32_t) (hi - lo + 1));
}

void ff6_bolts_tick(Ff6Bolts* s, const Ff6MarchView* v, Emu* e, int line0, int lines) {
	size_t wn = 0;
	const uint8_t* ram = emu_memory(e, EMU_MEM_WRAM, &wn);
	if (!ram || wn < 0x10000 || v->n < 1) {
		memset(s, 0, sizeof *s);
		return;
	}
	/* (the flash's first colour: the brightest palette's colour 1) */
	uint16_t lit = rd16(ram + rd16(ram + BOLT_FLASH + 3) + 2);
	for (int k = 0; k < FF6_BOLTS; ++k) {
		Ff6Bolt* b = &s->b[k];
		if (b->on && ++b->age >= 8) b->on = false;
		/* what work RAM holds now is the next picture's palette: a flash
		 * that starts there (after a dark spell: a flash blinks twice)
		 * has its bolt in the picture just made, as the game's own */
		bool now = v->read[0].pal[kFlashPal[k] * 16 + 1] == lit;
		if (now && s->dark[k] >= 8) {
			uint32_t r = bolt_dice(s) & 3;
			uint32_t x = bolt_dice(s);
			int y = bolt_line(s, v->read[0].vofs, line0, lines);
			if (r && y >= 0) b->on = true, b->age = 0, b->mirror = r == 2, b->x = (int) x, b->y = y, ++s->started;
			++s->flashes;
		}
		s->dark[k] = now ? 0 : s->dark[k] + 1;
	}
}

void ff6_bolts_draw(Emu* e, const Ff6Bolts* s, const Ff6March* m, int col0, int w, int h, uint32_t* out) {
	size_t vn = 0, wn = 0;
	const uint8_t* v = emu_memory(e, EMU_MEM_VRAM, &vn);
	const uint8_t* ram = emu_memory(e, EMU_MEM_WRAM, &wn);
	if (!v || vn < 0x10000 || !ram || wn < 0x10000) return;
	uint32_t pal[256];
	shown_pal(m, pal);
	for (int k = 0; k < FF6_BOLTS; ++k) {
		const Ff6Bolt* b = &s->b[k];
		if (!b->on || b->age < 0 || b->age > 7) continue;
		const uint8_t* pic = ram + rd16(ram + (b->mirror ? BOLT_SCRIPT_MIRROR : BOLT_SCRIPT) + 3 * b->age);
		for (int i = 0; i < pic[0] && i < 8; ++i) {
			const uint8_t* sp = pic + 1 + 4 * i;
			/* (the game adds in 8 bits, as its own bolts near the right edge show) */
			int sx = (b->x + (sp[0] & 0x7F)) & 0xFF, sy = b->y + sp[1];
			int tile = sp[2] | (sp[3] & 1) << 8, base = 128 + (sp[3] >> 1 & 7) * 16;
			bool hf = sp[3] & 0x40, vf = sp[3] & 0x80;
			for (int y = 0; y < 16; ++y) {
				int oy = sy + y;
				if (oy < 0 || oy >= h) continue;
				for (int x = 0; x < 16; ++x) {
					int ox = sx + x - col0;
					if (sx + x > 255 || ox < 0 || ox >= w) continue;
					int tx = hf ? 15 - x : x, ty = vf ? 15 - y : y;
					int t = (tile + (tx >> 3) + 16 * (ty >> 3)) & 0x1FF;
					int c = pix(v + BOLT_OBJ + 32 * t, 4, tx & 7, ty & 7);
					if (c) out[(size_t) oy * (size_t) w + ox] = pal[base + c];
				}
			}
		}
	}
}

/* FF6-9: the field's picture (ff6.h). The disassembly's field/map.asm
 * (the maps and their tiles), hdma.asm (what each line sends the PPU),
 * obj.asm (DrawObjSprites: where an object's two sprites go). */
#define EV_NARRATION 0xCC985B     /* the narration's script, to its return */
#define EV_NARRATION_END 0xCC9A4E
#define EV_NARRATION_CALL 0xCA5E8E /* where the start-up script calls it: after the title, with New Game or left alone */
#define FIELD_MAX_W 640
#define FIELD_BTM_FLIP 0xC0CDBA   /* BtmSpriteHFlip: a pose's lower sprite mirrored (the upper: poses 64 on) */
#define FIELD_ARMOR 0xC05EB6      /* MagitekTopLeftTiles and the three tables after it: 16 words each, tile and attributes */
#define FIELD_ART_LO 0xC0D0F2     /* MapSpriteGfxPtrsLo, Hi: each character's art on the cartridge (the high table's top byte: bytes a tile) */
#define FIELD_ART_HI 0xC0D23C
#define FIELD_ART_AT 0xC0CE3A     /* MapSpriteTileOffsets: a pose's six tiles */

bool ff6_narration(Emu* e, const Ff6Rom* rom) {
	/* (the start-up script's call of it, $B2 and its address; the script's first command, a switch set, and its last, a return) */
	if (!rom || memcmp(at(rom, EV_NARRATION_CALL), "\xB2\x5B\x98\x02", 4) || *at(rom, EV_NARRATION) != 0xD2 || *at(rom, EV_NARRATION_END) != 0xFE) return false;
	if (emu_read8(e, 0x7E1500) != 0x5C || emu_read24(e, 0x7E1501) != 0xC00182) return false;
	/* The script is running while its call's return address, CA/5E92, is
	 * on the event stack ($0594, three bytes a level, up to $E8): at
	 * whatever level (New Game's call comes from one deeper than the
	 * title left alone), and while a dialogue of the talk on the cliff
	 * has the event pointer itself elsewhere (CA/0001) */
	int sp = emu_read8(e, 0x7E00E8);
	for (int k = 0; k + 3 <= sp && k < 0x60; k += 3) {
		if (emu_read24(e, 0x7E0594 + (uint32_t) k) == EV_MARCH) return true;
	}
	return false;
}

static void field_read(Emu* e, Ff6Field* f) {
	memset(f, 0, sizeof *f);
	size_t wn = 0;
	const uint8_t* ram = emu_memory(e, EMU_MEM_WRAM, &wn);
	if (!ram || wn < 0x20000) return;
	f->map = rd16(ram + 0x82) & 0x1FF;
	for (int k = 0; k < 3; ++k) {
		/* (the shake's offsets, $074C on: added to each background's line, hdma.asm's UpdateScrollHDMA) */
		f->x[k] = (int16_t) rd16(ram + 0x5C + 8 * k);
		f->y[k] = (int16_t) rd16(ram + 0x60 + 8 * k), f->yoff[k] = (int16_t) rd16(ram + 0x074C + 2 * k);
		f->mw[k] = ram[0x86 + 2 * k], f->mh[k] = ram[0x87 + 2 * k];
	}
	f->bright = ram[0x4C];
	f->tm = ram[0x8163], f->ts = ram[0x8164], f->mathsel = ram[0x8C63], f->math = ram[0x8C64];
	/* (the fixed colour: two writes to $2132 a line, each a value for the channels its top bits name) */
	for (int k = 0; k < 2; ++k) {
		uint8_t b = ram[0x8753 + k];
		for (int c = 0; c < 3; ++c) {
			if (b & (0x20 << c)) f->fixed = (uint16_t) ((f->fixed & ~(31 << 5 * c)) | (b & 31) << 5 * c);
		}
	}
	f->flags = ram[0x0521], f->bg3hi = ram[0x0522] & 0x80;
	f->shake = (int16_t) rd16(ram + 0x7F);
	f->pc = ram[0xE5] | ram[0xE6] << 8 | (uint32_t) ram[0xE7] << 16, f->pause = rd16(ram + 0xE3);
	for (int i = 0; i < 256; ++i) f->pal[i] = rd16(ram + 0x7400 + 2 * i);
	memcpy(f->obj, ram + 0x0867, sizeof f->obj);
	memcpy(f->active, ram + 0x0803, sizeof f->active);
	f->nActive = ram[0xDD];
}

static void field_stage(Ff6FieldView* v, Emu* e, const Ff6Rom* rom);

/* The game's own decompression (field/reset.asm's Decompress): a length,
 * then bytes and copies from the last 2,048 written, eight to a byte of
 * flags. Returns the bytes made (max at most) */
static size_t field_lz(const Ff6Rom* rom, uint32_t addr, uint8_t* out, size_t max) {
	static uint8_t ring[0x800];
	size_t size = rd16(at(rom, addr)), y = 2, n = 0;
	unsigned x = 0x7DE, flags = 0;
	int left = 1;
	memset(ring, 0, sizeof ring);
	while (y < size && n < max) {
		if (!--left) left = 8, flags = *at(rom, addr + (uint32_t) y++);
		if (flags & 1) {
			out[n++] = ring[x] = *at(rom, addr + (uint32_t) y), x = (x + 1) & 0x7FF;
		} else {
			unsigned b0 = *at(rom, addr + (uint32_t) y), b1 = *at(rom, addr + (uint32_t) ++y), from = b0 | (b1 & 7) << 8;
			for (unsigned run = (b1 >> 3) + 3; run && n < max; --run) out[n++] = ring[x] = ring[from], x = (x + 1) & 0x7FF, from = (from + 1) & 0x7FF;
		}
		flags >>= 1, ++y;
	}
	return n;
}

/* a map's first background as the cartridge has it (its properties at
 * ED/8F00, 33 bytes a map: the layout's number; the layouts' pointers at
 * D9/CD90, the layouts from D9/D1B0): 32 x 32 tiles. False: not such a map */
#define FIELD_MAPS 0xED8F00
#define FIELD_LAYOUT_AT 0xD9CD90
#define FIELD_LAYOUTS 0xD9D1B0
static bool field_layout(const Ff6Rom* rom, int map, uint8_t* out, int side) {
	const uint8_t* p = at(rom, FIELD_MAPS + 33 * (uint32_t) map);
	/* (the first background's size, its two top bits each way: 16 tiles, 32, 64 or 128) */
	if ((p[0x17] & 0xF0) != (side == 64 ? 0xA0 : 0x50)) return false;
	const uint8_t* at3 = at(rom, FIELD_LAYOUT_AT + 3 * (uint32_t) (rd16(p + 13) & 0x3FF));
	size_t n = (size_t) side * (size_t) side;
	return field_lz(rom, FIELD_LAYOUTS + (at3[0] | at3[1] << 8 | (uint32_t) at3[2] << 16), out, n) == n;
}

/* FF6_FIELD_GROUND (ff6.h): the castle's foot, by places alone */
#define FIELD_CASTLE 244
static bool field_castle(Ff6FieldView* v, const uint8_t* ram, const Ff6Rom* rom) {
	static uint8_t map[4096];
	const Ff6Field* f = &v->shown;
	enum { ROW0 = 34, ROWS = 8, W = 64 };
	if (f->mw[0] != 63 || (f->mh[0] & 63) != 63 || !field_layout(rom, FIELD_CASTLE, map, 64)) return false;
	/* the map in memory is the cartridge's, with nothing under its last wall */
	for (int r = 0; r < ROW0 + ROWS; ++r) {
		if (memcmp(ram + 0x10000 + 256 * r, map + 64 * r, 64)) return false;
		for (int c = 0; r >= ROW0 && c < 64; ++c) {
			if (map[64 * r + c]) return false;
		}
	}
	memset(v->ground, 0, sizeof v->ground);
#define PUT(col, row, t) (v->ground[W * ((row) - ROW0) + (col)] = (t))
#define MAP(col, row) map[64 * (row) + (col)]
	/* the last wall's lower two rows, as the wall above has them (its rows
	 * 28 and 29: its left end, its two tiles in turn, its right end), and
	 * the buttress's slab beside it, its own rows again */
	for (int r = 34; r < 36; ++r) {
		for (int c = 0; c < 5; ++c) PUT(c, r, MAP(c, r - 4));
		PUT(5, r, MAP(9, r - 6)), PUT(6, r, MAP(10, r - 6));
		for (int c = 7; c < 30; ++c) PUT(c, r, MAP(11 + ((c - 7) & 1), r - 6));
		PUT(30, r, MAP(26, r - 6)), PUT(31, r, MAP(27, r - 6));
	}
	/* one more tier across the picture: the railing (rows 30 and 31), a wall's four rows (32, 33, 28, 29) */
	static const uint8_t from[6] = { 30, 31, 32, 33, 28, 29 }, first[6] = { 10, 10, 7, 7, 11, 11 };
	for (int k = 0; k < 6; ++k) {
		for (int c = 0; c < 34; ++c) PUT(c, 36 + k, MAP(first[k] + (k < 2 ? 0 : c & 1), from[k]));
	}
#undef MAP
#undef PUT
	v->groundRow0 = ROW0, v->groundRows = ROWS, v->groundW = W, v->groundPast = -1;
	v->groundFade0 = 592, v->groundFade = 80;
	return true;
}

/* FF6_FIELD_GROUND (ff6.h): the mountaintop's descent, by places alone */
#define FIELD_MOUNTAINTOP 18
#define FIELD_CLIFFS 23
static bool field_ground(Ff6FieldView* v, const uint8_t* ram, const Ff6Rom* rom) {
	static uint8_t top[1024], cliffs[1024];
	const Ff6Field* f = &v->shown;
	if (f->map == FIELD_CASTLE) return field_castle(v, ram, rom);
	if (f->map != FIELD_MOUNTAINTOP || f->mw[0] != 31 || f->mh[0] != 31) return false;
	if (!field_layout(rom, FIELD_MOUNTAINTOP, top, 32) || !field_layout(rom, FIELD_CLIFFS, cliffs, 32)) return false;
	/* the map in memory is the cartridge's, and the cliffs' map has the same tiles: its art and its tiles' pieces (the properties' bits 0 to 27 and 34 to 40 from byte 7) */
	for (int r = 0; r < 32; ++r) {
		if (memcmp(ram + 0x10000 + 256 * r, top + 32 * r, 32)) return false;
	}
	const uint8_t *a = at(rom, FIELD_MAPS + 33 * FIELD_MOUNTAINTOP + 7), *b = at(rom, FIELD_MAPS + 33 * FIELD_CLIFFS + 7);
	if (memcmp(a, b, 3) || (a[3] & 0x0F) != (b[3] & 0x0F) || (a[4] & 0xFC) != (b[4] & 0xFC) || (a[5] & 1) != (b[5] & 1)) return false;
#define PUT(col, row, t) do { int c_ = (col), r_ = (row) - FF6_GROUND_ROW0; if (c_ >= 0 && c_ < 32 && r_ >= 0 && r_ < FF6_GROUND_ROWS) v->ground[32 * r_ + c_] = (t); } while (0)
	/* plain snow, as the map's own row 23 is */
	memset(v->ground, top[32 * 23 + 10], sizeof v->ground);
	/* the mountaintop's left edge again (its rows 13 to 21, to each row's
	 * last tile of the edge, with the dark left of it): three tiles out
	 * and nine down, three times */
	static const uint8_t edgeEnd[9] = { 9, 8, 8, 8, 7, 7, 7, 7, 6 };
	for (int k = 1; k <= 3; ++k) {
		for (int r = 13; r <= 21; ++r) {
			for (int col = 0; col <= edgeEnd[r - 13]; ++col) PUT(col - 3 * k, r + 9 * k, top[32 * r + col]);
		}
	}
	/* whole pieces: { the map (0 the mountaintop, 1 the cliffs), its first and last column, its row, how far right, how far down } */
	static const int8_t piece[][6] = {
		/* a rock mass with its left side in snow (the cliffs' rows 13 to 18), at the right, twice */
		{ 1, 10, 13, 13, 6, 11 }, { 1, 10, 13, 14, 6, 11 }, { 1, 10, 13, 15, 6, 11 }, { 1, 10, 13, 16, 6, 11 }, { 1, 10, 13, 17, 6, 11 }, { 1, 10, 13, 18, 6, 11 },
		{ 1, 10, 13, 13, 6, 26 }, { 1, 10, 13, 14, 6, 26 }, { 1, 10, 13, 15, 6, 26 }, { 1, 10, 13, 16, 6, 26 }, { 1, 10, 13, 17, 6, 26 }, { 1, 10, 13, 18, 6, 26 },
		/* a wider one between them (the cliffs' rows 26 to 30; not the snow tile with a sliver of rock at its top left, nor its last row, cut by that map's end) */
		{ 1, 13, 14, 26, 5, 5 }, { 1, 11, 15, 27, 5, 5 }, { 1, 10, 15, 28, 5, 5 }, { 1, 10, 15, 29, 5, 5 }, { 1, 10, 15, 30, 5, 5 },
		/* the mountaintop's own free rock (its rows 16 to 18) and its two twigs */
		{ 0, 15, 16, 16, -10, 16 }, { 0, 14, 16, 17, -10, 16 }, { 0, 14, 16, 18, -10, 16 },
		{ 0, 9, 10, 16, -3, 12 }, { 0, 15, 16, 19, -7, 17 },
	};
	for (size_t i = 0; i < sizeof piece / sizeof *piece; ++i) {
		const int8_t* q = piece[i];
		for (int col = q[1]; col <= q[2]; ++col) PUT(col + q[4], q[3] + q[5], (q[0] ? cliffs : top)[32 * q[3] + col]);
	}
	/* the dark right of the masses (their rims' side: past the 240 columns shown) */
	for (int r = 24; r < 45; ++r) {
		int from = r < 30 ? 20 : r == 31 ? 20 : r >= 32 && r < 36 ? 21 : r >= 39 ? 20 : 32;
		for (int col = from; col < 32; ++col) PUT(col, r, 0);
	}
#undef PUT
	v->groundRow0 = FF6_GROUND_ROW0, v->groundRows = FF6_GROUND_ROWS, v->groundW = 32;
	v->groundPast = 32 + 10; /* (past the arrangement's last row, never in view: plain snow, as its second row is) */
	v->groundFade0 = v->groundFade = 0;
	return true;
}

/* the first background's tile at a place, RetroDS's own arrangement from its row on */
static uint8_t field_tile(const Ff6FieldView* v, const uint8_t* ram, int tx, int ty) {
	const Ff6Field* f = &v->shown;
	if (v->groundOn && ty >= v->groundRow0 && ty < v->groundRow0 + v->groundRows) return v->ground[v->groundW * (ty - v->groundRow0) + (tx & (v->groundW - 1))];
	if (v->groundOn && ty >= v->groundRow0 + v->groundRows && v->groundPast >= 0) return v->ground[v->groundPast];
	return ram[0x10000 + 256 * (ty & f->mh[0] & 63) + (tx & f->mw[0])];
}

/* any tile under these pixels of the map that nobody can stand on (the game's tile properties: $F7) */
static bool field_barred(const Ff6FieldView* v, const uint8_t* ram, int x, int y, int w, int h) {
	for (int ty = y >> 4; ty <= (y + h - 1) >> 4; ++ty) {
		for (int tx = x >> 4; tx <= (x + w - 1) >> 4; ++tx) {
			if (ram[0x7600 + field_tile(v, ram, tx, ty)] == 0xF7) return true;
		}
	}
	return false;
}

bool ff6_field_tick(Ff6FieldView* v, Emu* e, const Ff6Rom* rom, int line0) {
	size_t vn = 0;
	v->line0 = line0;
	const uint8_t* vram = emu_memory(e, EMU_MEM_VRAM, &vn);
	if (emu_read8(e, 0x7E1500) != 0x5C || emu_read24(e, 0x7E1501) != 0xC00182 || !vram || vn < 0x10000) {
		v->n = 0;
		return false;
	}
	for (int k = FF6_FIELD_LAG; k > 0; --k) {
		v->read[k] = v->read[k - 1];
		memcpy(v->vram[k], v->vram[k - 1], sizeof v->vram[k]);
	}
	field_read(e, &v->read[0]);
	memcpy(v->vram[0], vram, sizeof v->vram[0]);
	/* (a new map: its tiles and palette load with the screen dark; nothing older is of it) */
	if (v->n > 0 && v->read[0].map != v->read[FF6_FIELD_LAG > v->n ? v->n : FF6_FIELD_LAG].map) v->n = 0;
	if (v->n <= FF6_FIELD_LAG) ++v->n;
	if (v->n <= FF6_FIELD_LAG) return false;
	v->shown = v->read[FF6_FIELD_LAG];
	/* (the brightness: this frame's, which the game steps and sends in its
	 * interrupt (screen.asm's UpdateBrightness); but a fade in is begun
	 * after the interrupt, from black: that frame's picture was still black) */
	v->shown.bright = v->read[1].bright ? v->read[0].bright : 0;
	field_stage(v, e, rom);
	return true;
}

/* FF6_FIELD_STAGED (ff6.h): where each object is drawn past the game's own
 * screen when that isn't where the object table has it */
/* a pose's six tiles from the cartridge (the art's place: FIELD_ART_LO, HI; the pose's tiles: FIELD_ART_AT); false: not such art */
static bool field_art(const Ff6Rom* rom, int gfx, int pose, uint8_t out[6 * 32]) {
	if (gfx >= 165 || *at(rom, FIELD_ART_HI + 2 * (uint32_t) gfx + 1) != 0x20) return false;
	uint32_t art = rd16(at(rom, FIELD_ART_LO + 2 * (uint32_t) gfx)) | (uint32_t) *at(rom, FIELD_ART_HI + 2 * (uint32_t) gfx) << 16;
	for (int k = 0; k < 6; ++k) memcpy(out + 32 * k, at(rom, art + rd16(at(rom, FIELD_ART_AT + 12 * (uint32_t) (pose & 0x3F) + 2 * (uint32_t) k))), 32);
	return true;
}

/* The castle's figure, once stopped at the guardrail (the owner's, Dec 16,
 * 2026: FF6-9): he stands there looking out for a second, in the game's
 * standing pose for the way he faces; then goes back the way he came, two
 * tiles at his own pace and in the game's own steps (ObjMoveTileTbl, by his
 * place along the way), into the dark foot of the staircase, fading over
 * the second tile; and is gone, before the game's camera comes back down
 * to that terrace. g: his object as drawn this frame */
#define FIELD_WALK_POSE 0xC0581D  /* ObjMoveTileTbl: up, right, down, left, four steps each */
#define FIELD_STAND_POSE 0xC0582D /* ObjStopTileTbl */
#define FIELD_LOOKS 60
#define FIELD_BACK 32
#define FIELD_BACK_FADE 16
static void field_back(const Ff6Rom* rom, Ff6FieldStage* st, uint8_t* g) {
	static const uint8_t walk[16] = { 4, 5, 4, 3, 0x47, 0x48, 0x47, 0x46, 1, 2, 1, 0, 7, 8, 7, 6 }, stand[4] = { 4, 0x47, 1, 7 };
	if (memcmp(at(rom, FIELD_WALK_POSE), walk, 16) || memcmp(at(rom, FIELD_STAND_POSE), stand, 4)) return; /* (not these tables: he stays as he stopped) */
	if (st->heldFor < 0xFFFF) ++st->heldFor;
	int facing = st->at[0x18] & 3, k = st->heldFor - FIELD_LOOKS;
	st->faded = 0;
	if (k <= 0) {
		g[0x0F] = stand[facing];
	} else if (k >= FIELD_BACK) {
		g[0] &= 0x7F;
		return;
	} else {
		int back = facing ^ 2, x = (int16_t) rd16(st->at + 3), y = (int16_t) rd16(st->at + 6);
		if (back & 1) x += back == 1 ? k : -k;
		else y += back == 2 ? k : -k;
		g[3] = (uint8_t) x, g[4] = (uint8_t) (x >> 8), g[6] = (uint8_t) y, g[7] = (uint8_t) (y >> 8);
		g[0x18] = (uint8_t) ((g[0x18] & ~3) | back);
		g[0x0F] = walk[4 * back + (((back & 1 ? x : y) >> 3) & 3)];
		if (k > FIELD_BACK - FIELD_BACK_FADE) st->faded = (uint8_t) (k - (FIELD_BACK - FIELD_BACK_FADE));
	}
	field_art(rom, g[0x12], g[0x0F], st->art);
}

/* an object on the list of those to draw, if it isn't yet */
static void field_listed(Ff6FieldView* v, int n) {
	for (int k = 0; 2 * k < v->stagedN; ++k) {
		if (rd16(v->stagedActive + 2 * k) == 41 * n) return;
	}
	if (v->stagedN + 2 > 48) return;
	v->stagedActive[v->stagedN] = (uint8_t) (41 * n), v->stagedActive[v->stagedN + 1] = (uint8_t) (41 * n >> 8), v->stagedN += 2;
}

/* An armor as staged: rec (its object, as the game last had it) at gx, gy,
 * its rider in the pose the game's own table gives that place (C0/580D:
 * ObjVehicleTileTbl, by the way it faces and where it is along its way),
 * the pose's art from the cartridge */
#define FIELD_RIDE_POSE 0xC0580D
static void field_armor(Ff6FieldView* v, const Ff6Rom* rom, int n, const uint8_t* from, int gx, int gy, bool sideways) {
	Ff6FieldStage* st = &v->stage[n];
	uint8_t* rec = v->staged + 41 * n;
	memcpy(rec, from, 41);
	rec[0] |= 0xC0, rec[1] = (uint8_t) ((rec[1] & 0x1F) | 0xC0), rec[0x25] &= 0x1F;
	rec[3] = (uint8_t) gx, rec[4] = (uint8_t) (gx >> 8), rec[6] = (uint8_t) gy, rec[7] = (uint8_t) (gy >> 8);
	rec[0x0A] = sideways, rec[0x0B] = rec[0x0C] = rec[0x0D] = 0;
	rec[0x0F] = *at(rom, FIELD_RIDE_POSE + (uint32_t) ((rec[0x18] & 3) * 4 + (((sideways ? gx : gy) >> 3) & 3)));
	st->own = field_art(rom, rec[0x12], rec[0x0F], st->art);
	field_listed(v, n);
}

/* FF6_FIELD_STAGED (ff6.h): where each object is drawn past the game's own
 * screen when that isn't where the object table has it */
#define FIELD_ARMORS_WAIT 0xCC990E /* the event pointer through the four seconds before the armors come (the wait itself: the two bytes before) */
#define FIELD_ARMORS_STEP 58       /* frames from that wait's end to the armors' first step: measured */
static const struct { uint8_t obj; uint32_t place; } kArmors[3] = { { 0, 0xCC9928 }, { 14, 0xCC9917 }, { 15, 0xCC9922 } }; /* Terra, Wedge, Vicks: the script's commands that put them in place ($D5, x, y) */

static void field_stage(Ff6FieldView* v, Emu* e, const Ff6Rom* rom) {
	const Ff6Field* f = &v->shown;
	size_t wn = 0;
	const uint8_t* ram = emu_memory(e, EMU_MEM_WRAM, &wn);
	/* (a new map, and the dark its people are put in place in: nothing staged) */
	if (f->map != v->stageMap || !(f->bright >> 4)) memset(v->stage, 0, sizeof v->stage);
	if (f->map != v->stageMap) v->groundOn = false, v->barred = 0, v->arrive = 0;
	v->stageMap = f->map;
	if (!v->groundOn && rom && ram && wn >= 0x20000) v->groundOn = field_ground(v, ram, rom);
	memcpy(v->staged, f->obj, sizeof v->staged);
	memcpy(v->stagedActive, f->active, sizeof f->active), v->stagedN = f->nActive > 48 ? 48 : f->nActive;
	v->held = v->gone = 0;
	if (!rom || !ram || wn < 0x20000) return;
	/* The armors are drawn this many lines further down than they are (the
	 * second screen below the game): the rows hidden between the two
	 * pictures for something as tall as an armor (from its head leaving
	 * the game's row 214 to its feet reaching the second screen's first
	 * row), less FF6_GAP_BEAT */
	bool below = v->line0 > 0; /* (with no gap at all too: then nothing is hidden, and the shift is none) */
	int shift = below ? v->line0 - 251 - FF6_GAP_BEAT : 0, cam = f->y[0];
	if (shift < 0) shift = 0;
	/* the mountaintop's armors coming: the frames left till their first step, from the script's wait before it makes them */
	bool script = below && f->map == FIELD_MOUNTAINTOP && rd16(at(rom, FIELD_ARMORS_WAIT - 2)) == 0x10B5 && *at(rom, FIELD_RIDE_POSE) == 4;
	for (int i = 0; i < 3; ++i) script = script && *at(rom, kArmors[i].place) == 0xD5;
	if (script && f->pc == FIELD_ARMORS_WAIT) v->arrive = f->pause + FIELD_ARMORS_STEP;
	else if (v->arrive > 0) --v->arrive;
	if (!script) v->arrive = 0;
	for (int n = 0; n < 50; ++n) {
		const uint8_t* o = f->obj + 41 * n;
		Ff6FieldStage* st = &v->stage[n];
		int x = (int16_t) rd16(o + 3), y = (int16_t) rd16(o + 6);
		/* (its rows and columns of the game's picture, as its sprites would have them: off it when none is within its lines 7 to 214, columns 8 to 247) */
		int px = x - f->x[0] + 8, py = y - cam - 17;
		bool off = px + 32 <= 8 || px - 16 >= 248 || py + 32 <= 7 || py - 16 > 214;
		bool vehicle = !(o[0x25] & 0x20) && (o[1] & 0x60), armor = vehicle && (o[1] & 0x60) == 0x40, special = (o[1] & 0xE0) == 0x80;
		bool under = y - cam - 31 > 214; /* (an armor wholly under the game's picture: its rider's head past row 214) */
		if (o[0] & 0x80 && armor) {
			/* an armor the game shows: its last step kept; drawn further down by the shift */
			bool moved = st->armor && (rd16(o + 3) != rd16(st->at + 3) || rd16(o + 6) != rd16(st->at + 6));
			if (moved) st->vx = (int8_t) (x - (int16_t) rd16(st->at + 3)), st->vy = (int8_t) (y - (int16_t) rd16(st->at + 6)), st->still = 0;
			else if (st->still < 255) ++st->still;
			memcpy(st->at, o, 41), st->armor = true;
			if (!st->gone) st->gx = (int16_t) x, st->gy = (int16_t) (y + shift);
		} else if (st->armor && !st->gone && !(o[0] & 0x80) && under && st->vy > 0) {
			/* hidden by the game under its picture: it walks on from where it was */
			st->gone = true;
		} else if (!st->gone) {
			st->armor = false;
			if (!st->held) st->own = false; /* (stopped: its art stays its own, the game's goes on stepping in video memory) */
		}
		if (st->armor || vehicle || special || !(o[0] & 0x80)) {
			st->clear = st->held = false;
			continue;
		}
		if (st->held) {
			memcpy(v->staged + 41 * n, st->at, 41);
			if (f->map == FIELD_CASTLE) field_back(rom, st, v->staged + 41 * n);
			++v->held;
			continue;
		}
		/* A walk goes tile to tile. Where it last stood square on a tile it
		 * can stand on is kept; a step from there toward a tile nobody can
		 * stand on (the game's tile properties: $F7), taken out of the
		 * game's sight, isn't followed: it stays there, in the pose the game
		 * had worked out for that place ($0877: standing), still */
		int ax = (int16_t) rd16(st->at + 3), ay = (int16_t) rd16(st->at + 6);
		if (!(x & 15) && !(y & 15)) {
			uint8_t tile = ram[0x10000 + 256 * ((y >> 4) & f->mh[0] & 63) + ((x >> 4) & f->mw[0])];
			st->clear = ram[0x7600 + tile] != 0xF7;
			if (st->clear) memcpy(st->at, o, 41);
		} else if (st->clear && abs(x - ax) < 16 && abs(y - ay) < 16) {
			int tx = (ax >> 4) + (x > ax) - (x < ax), ty = (ay >> 4) + (y > ay) - (y < ay);
			uint8_t tile = ram[0x10000 + 256 * (ty & f->mh[0] & 63) + (tx & f->mw[0])];
			if (ram[0x7600 + tile] == 0xF7 && off && field_art(rom, o[0x12], st->at[0x10], st->art)) {
				st->held = st->own = true;
				st->heldFor = 0, st->faded = 0;
				st->at[0x0F] = st->at[0x10];
				st->at[0x0A] = st->at[0x0B] = st->at[0x0C] = st->at[0x0D] = 0;
				memcpy(v->staged + 41 * n, st->at, 41);
				++v->held;
			}
		} else {
			st->clear = false; /* (put somewhere else: not a walk) */
		}
	}
	/* An armor that stops under the game's picture on its way down walks on
	 * at once, each for itself: the game stops the first two there till
	 * the last has passed them, and started together from there they came
	 * onto the second screen in another order than they left the game's
	 * (the owner, from a clip of the Duo: "like a cinema gaff"). (Two
	 * frames without a step: a slow walk steps every other frame. The two
	 * are made up) */
	for (int n = 0; n < 50; ++n) {
		Ff6FieldStage* st = &v->stage[n];
		if (!st->armor) continue;
		if (below && !st->gone && st->vy > 0 && st->still >= 2 && (int16_t) rd16(st->at + 6) - cam - 31 > 214) {
			st->gone = true;
			st->gx = (int16_t) (st->gx + st->vx * (st->still - 1)), st->gy = (int16_t) (st->gy + st->vy * (st->still - 1));
		}
		if (st->gone) {
			int gx = st->gx + st->vx, gy = st->gy + st->vy;
			/* (never onto a tile nobody can stand on: under its feet, the 32 x 16 its lower sprites cover) */
			if (field_barred(v, ram, gx - 8, gy - 8, 32, 16)) {
				gx = st->gx, gy = st->gy, st->vx = st->vy = 0;
				if (field_barred(v, ram, gx - 8, gy - 8, 32, 16)) ++v->barred;
			}
			st->gx = (int16_t) gx, st->gy = (int16_t) gy;
			++v->gone;
		}
		field_armor(v, rom, n, st->at, st->gx, st->gy, st->gone ? st->vx != 0 : (st->at[0x0A] | st->at[0x0B]) != 0);
	}
	/* the mountaintop's armors coming up the second screen before the game makes them: each straight under its place, as far under as it has frames left to walk, and the shift */
	for (int i = 0; i < 3 && v->arrive > 0; ++i) {
		int n = kArmors[i].obj;
		uint8_t rec[41];
		memcpy(rec, f->obj + 41 * n, 41);
		rec[0x18] = 0; /* (facing up) */
		v->stage[n].gx = (int16_t) (16 * *at(rom, kArmors[i].place + 1)), v->stage[n].gy = (int16_t) (16 * *at(rom, kArmors[i].place + 2) + shift + v->arrive);
		field_armor(v, rom, n, rec, v->stage[n].gx, v->stage[n].gy, false);
	}
}

/* an object's sprites in the game's table: obj.asm's ObjSpriteVRAMTbl (the
 * tile of each of the 24 places in the animation queue) */
int ff6_field_sprites(const Ff6Rom* rom, const Ff6Field* f, const uint8_t* objs, const uint8_t* active, int nActive, Ff6FieldSprite* out, int* skipped) {
	int n = 0, normal = 0xA0, high = 0x20, low = 0x20;
	if (skipped) *skipped = 0;
	for (int k = 0; k < 24 && 2 * k < nActive; ++k) {
		unsigned at0 = rd16(active + 2 * k);
		if (at0 + 41 > sizeof f->obj) continue;
		const uint8_t* o = objs + at0;
		int8_t who = (int8_t) (at0 / 41);
		if (!(o[0] & 0x80)) continue; /* (not visible) */
		bool vehicle = !(o[0x25] & 0x20) && (o[1] & 0x60);
		/* (special graphics, a chocobo and a raft: not drawn here) */
		if ((o[1] & 0xE0) == 0x80 || (vehicle && (o[1] & 0x60) != 0x40)) {
			if (skipped) ++*skipped;
			continue;
		}
		int tile = (o[0x28] >> 1 & 3) * 4 + (o[0x28] >> 3) * 0x20;
		if (vehicle) {
			/* A Magitek armor (obj.asm's DrawMagitek): its rider's upper
			 * sprite and four of the armor's, 32 x 32, its step from its
			 * place along its way; always among the sprites of normal
			 * priority, three places of the table */
			int x = (int16_t) (rd16(o + 3) - f->x[0]), y = (int16_t) (rd16(o + 6) - f->y[0] - 1 - f->shake - 8);
			int along = o[0x0A] | o[0x0B] ? o[3] : o[6], step = (o[0x18] & 3) * 8 + (along >> 2 & 6);
			normal -= 12;
			if (n + 5 > 64 || normal < 0) break;
			int it = 16 + normal / 4, ib = 64 + normal / 4;
			if (o[1] & 0x80) {
				out[n++] = (Ff6FieldSprite) { .x = x + 8, .y = y - 22 + (along >> 3 & 1), .index = it, .tile = (uint8_t) tile,
				                              .attr = (uint8_t) ((o[0x1A] & 0x0E) | ((o[0x18] & 3) == 1 ? 0x60 : 0x20)), .obj = who, .part = 0 };
			}
			for (int q = 0; q < 4; ++q) {
				uint16_t w = rd16(at(rom, FIELD_ARMOR + 32 * (uint32_t) q + (uint32_t) step));
				out[n++] = (Ff6FieldSprite) { .x = x + (q & 1 ? 16 : 0), .y = q < 2 ? y - 16 : y, .index = (q < 2 ? it + 1 : ib) + (q & 1),
				                              .tile = (uint8_t) w, .attr = (uint8_t) (w >> 8), .obj = who, .part = (int8_t) (2 + q) };
			}
			continue;
		}
		int bg = o[0x15] & 0x80 ? 1 : 0; /* (it moves with the second background) */
		/* (the game's own sum: its carry is clear at the first subtraction) */
		int y = (int16_t) (rd16(o + 6) - f->y[bg] - 1 - f->shake - rd16(o + 8));
		int x = (int16_t) (rd16(o + 3) - f->x[bg] + 8);
		int pose = o[0x0F] & 0x7F;
		uint8_t top = (uint8_t) ((pose & 0x40) | o[0x19]), btm = (uint8_t) (*at(rom, FIELD_BTM_FLIP + (uint32_t) pose) | o[0x1A]);
		int it, ib;
		switch (o[0x25] & 0xC0) {
		case 0x00: normal -= 4, it = 16 + normal / 4, ib = 64 + normal / 4; break;
		case 0x40: high -= 4, it = high / 4, ib = 8 + high / 4; break;
		default: low -= 4, it = 112 + low / 4, ib = 120 + low / 4; break;
		}
		if (n + 2 > 64 || normal < 0 || high < 0 || low < 0) break;
		out[n++] = (Ff6FieldSprite) { .x = x, .y = y - 16, .index = it, .tile = (uint8_t) tile, .attr = top, .obj = who, .part = 0 };
		out[n++] = (Ff6FieldSprite) { .x = x, .y = y, .index = ib, .tile = (uint8_t) (tile + 2), .attr = btm, .obj = who, .part = 1 };
	}
	return n;
}

typedef struct {
	const uint8_t* ram;  /* work RAM now: the maps, their tiles' pieces */
	const uint8_t* vram; /* video memory as the picture's backgrounds had it: the frame before's (the game sends its animated tiles after the picture's last line) */
	const uint8_t* objs; /* and as its sprites had it: this frame's (their art is sent at the interrupt, before the picture) */
	const Ff6Field* f;
	Ff6FieldSprite spr[64]; /* back to front */
	int nSpr;
	int back[2];         /* the second background's flat colour past its first line and its last (-1: not worked out yet) */
	const Ff6FieldStage* stage; /* FF6_FIELD_STAGED: a stopped object's art is its own, from the cartridge */
	const uint8_t* ground;      /* FF6_FIELD_GROUND: the first background's rows of tiles from groundRow0 on */
	int groundRow0, groundRows, groundW;
} FieldSrc;

/* a row of the first or second background: each pixel's colour number (0:
 * clear) and its tile's priority. mx, my: the background's own column of
 * the row's first pixel, and its line */
static void field_row12(const FieldSrc* s, int which, int mx, int my, int w, uint8_t* idx, uint8_t* pr) {
	const uint8_t* map = s->ram + 0x10000 + 0x4000 * which + 256 * ((my >> 4) & s->f->mh[which] & 63);
	const uint8_t* set = s->ram + 0x1C000 + 0x800 * which + 0x400 * ((my >> 3) & 1);
	int mw = s->f->mw[which];
	if (!which && s->ground && (my >> 4) >= s->groundRow0 && (my >> 4) < s->groundRow0 + s->groundRows) map = s->ground + s->groundW * ((my >> 4) - s->groundRow0), mw = s->groundW - 1;
	for (int x = 0; x < w;) {
		int px = mx + x, sub = px & 7, n = 8 - sub < w - x ? 8 - sub : w - x;
		uint16_t en = rd16(set + 0x200 * ((px >> 3) & 1) + 2 * map[(px >> 4) & mw]);
		const uint8_t* t = s->vram + 32 * (en & 0x3FF);
		int ty = en & 0x8000 ? 7 - (my & 7) : my & 7, base = en >> 6 & 0x70;
		uint8_t b0 = t[2 * ty], b1 = t[2 * ty + 1], b2 = t[16 + 2 * ty], b3 = t[17 + 2 * ty], p = en >> 13 & 1;
		for (int k = 0; k < n; ++k) {
			int sh = en & 0x4000 ? sub + k : 7 - sub - k;
			int c = (b0 >> sh & 1) | (b1 >> sh & 1) << 1 | (b2 >> sh & 1) << 2 | (b3 >> sh & 1) << 3;
			idx[x + k] = (uint8_t) (c ? base | c : 0), pr[x + k] = p;
		}
		x += n;
	}
}

/* a row of the third background (map.asm's bg3 rows: a map byte is a tile
 * of four 2-bit pieces and its two flips, its palette at 7F:D000) */
static void field_row3(const FieldSrc* s, int mx, int my, int w, uint8_t* idx) {
	const uint8_t* map = s->ram + 0x18000 + 256 * ((my >> 4) & s->f->mh[2] & 63);
	int mw = s->f->mw[2];
	for (int x = 0; x < w;) {
		int px = mx + x, sub = px & 7, n = 8 - sub < w - x ? 8 - sub : w - x;
		uint8_t m = map[(px >> 4) & mw];
		int qx = (px >> 3) & 1, qy = (my >> 3) & 1, ty = my & 7;
		if (m & 0x40) qx ^= 1;
		if (m & 0x80) qy ^= 1, ty = 7 - ty;
		const uint8_t* t = s->vram + 0x6000 + 16 * ((m & 0x3F) * 4 + qy * 2 + qx);
		int base = s->ram[0x1D000 + (m & 0x3F)] & 0x1C;
		uint8_t b0 = t[2 * ty], b1 = t[2 * ty + 1];
		for (int k = 0; k < n; ++k) {
			int sh = m & 0x40 ? sub + k : 7 - sub - k;
			int c = (b0 >> sh & 1) | (b1 >> sh & 1) << 1;
			idx[x + k] = (uint8_t) (c ? base | c : 0);
		}
		x += n;
	}
}

/* the sprites on a picture row: each pixel's colour number (0: none), its
 * priority, and how far its object has faded (0 not at all, to 16: gone).
 * True: someone on the row has */
static bool field_row_objs(const FieldSrc* s, int r, int col0, int w, uint8_t* idx, uint8_t* pr, uint8_t* faded) {
	bool any = false;
	memset(idx, 0, (size_t) w);
	for (int i = 0; i < s->nSpr; ++i) {
		const Ff6FieldSprite* sp = &s->spr[i];
		if (r < sp->y || r >= sp->y + 16 || sp->x + 16 <= col0 || sp->x >= col0 + w) continue;
		int ty = sp->attr & 0x80 ? 15 - (r - sp->y) : r - sp->y;
		for (int k = 0; k < 16; ++k) {
			int ox = sp->x + k - col0;
			if (ox < 0 || ox >= w) continue;
			int tx = sp->attr & 0x40 ? 15 - k : k;
			int t = ((sp->tile + (tx >> 3)) & 0x0F) | ((sp->tile + 16 * (ty >> 3)) & 0xF0) | (sp->attr & 1) << 8;
			const uint8_t* art = s->objs + 0xC000 + 32 * t;
			if (s->stage && sp->part < 2 && s->stage[sp->obj].own) {
				/* (a pose's six tiles: the upper sprite's four, then the lower's upper two; under those nothing) */
				static const uint8_t none[32];
				int q = sp->part ? 4 + (tx >> 3) : 2 * (ty >> 3) + (tx >> 3);
				art = sp->part && ty >= 8 ? none : s->stage[sp->obj].art + 32 * q;
			}
			int c = pix(art, 4, tx & 7, ty & 7);
			if (!c) continue;
			idx[ox] = (uint8_t) (0x80 | (sp->attr & 0x0E) << 3 | c), pr[ox] = sp->attr >> 4 & 3;
			faded[ox] = s->stage && sp->part < 2 ? s->stage[sp->obj].faded : 0;
			any = any || faded[ox];
		}
	}
	return any;
}

/* A picture row as the PPU puts it together in mode 1 with the third
 * background's priority bit (the field's $2105 is 9): 15-bit colours, the
 * brightness not yet applied. The front pixel of the main screen's layers;
 * where its layer takes colour math, the front pixel of the sub screen's
 * (or the fixed colour, never halved) added or subtracted */
static uint8_t rowI1[FIELD_MAX_W], rowP1[FIELD_MAX_W], rowI2[FIELD_MAX_W], rowP2[FIELD_MAX_W], rowI3[FIELD_MAX_W], rowIo[FIELD_MAX_W], rowPo[FIELD_MAX_W], rowFo[FIELD_MAX_W];
/* a pixel of the row made ready in those, with the sprites or without */
static uint16_t field_pixel(const Ff6Field* f, int x, int back, bool objs) {
	const uint8_t *i1 = rowI1, *p1 = rowP1, *i2 = rowI2, *p2 = rowP2, *i3 = rowI3, *io = rowIo, *po = rowPo;
	int front[2] = { 0, 0 }, src[2] = { 5, 5 }; /* (5: nothing, the backdrop) */
	for (int k = 0; k < 2; ++k) {
		int on = k ? f->ts : f->tm, c = 0, from = 5;
		bool obj = objs && (on & 0x10) && io[x], b1 = (on & 1) && i1[x], b2 = (on & 2) && i2[x], b3 = (on & 4) && i3[x];
		if (b3 && f->bg3hi) c = i3[x], from = 2;
		else if (obj && po[x] == 3) c = io[x], from = 4;
		else if (b1 && p1[x]) c = i1[x], from = 0;
		else if (b2 && p2[x]) c = i2[x], from = 1;
		else if (obj && po[x] == 2) c = io[x], from = 4;
		else if (b1) c = i1[x], from = 0;
		else if (b2) c = i2[x], from = 1;
		else if (obj) c = io[x], from = 4;
		else if (b3) c = i3[x], from = 2;
		front[k] = c, src[k] = from;
		/* (the sub screen is asked for only where the main screen's pixel takes colour math) */
		if (!k && !(f->math >> from & 1)) break;
		if (!k && from == 4 && c < 0xC0) break; /* (sprites: only their palettes 4 to 7) */
	}
	uint16_t c = back >= 0 && src[0] == 5 ? (uint16_t) back : f->pal[front[0]];
	bool math = f->math >> src[0] & 1 && !(src[0] == 4 && front[0] < 0xC0);
	if (math) {
		bool sub = f->mathsel & 2, nothing = sub && src[1] == 5;
		uint16_t d = !sub || nothing ? f->fixed : f->pal[front[1]];
		bool half = f->math & 0x40 && !nothing;
		int ch[3];
		for (int q = 0; q < 3; ++q) {
			int a = c >> 5 * q & 31, b = d >> 5 * q & 31;
			int v = f->math & 0x80 ? a - b : a + b;
			if (half) v >>= 1;
			ch[q] = v < 0 ? 0 : v > 31 ? 31 : v;
		}
		c = (uint16_t) (ch[0] | ch[1] << 5 | ch[2] << 10);
	}
	return c;
}

static void field_row(const FieldSrc* s, int r, int col0, int w, int what, int back, uint16_t* o) {
	const Ff6Field* f = s->f;
	/* (the PPU's: the picture's row r shows a background's line scroll + r + 1) */
	field_row12(s, 0, f->x[0] - 8 + col0, f->y[0] + f->yoff[0] + r + 1, w, rowI1, rowP1);
	if (back < 0) field_row12(s, 1, f->x[1] - 8 + col0, f->y[1] + f->yoff[1] + r + 1, w, rowI2, rowP2);
	else memset(rowI2, 0, (size_t) w); /* (past the second background's own map: its flat colour behind the rest) */
	field_row3(s, f->x[2] - 8 + col0, f->y[2] + f->yoff[2] + r + 1, w, rowI3);
	bool fading = false;
	if (what & FF6_FIELD_OBJS) fading = field_row_objs(s, r, col0, w, rowIo, rowPo, rowFo);
	else memset(rowIo, 0, (size_t) w);
	for (int x = 0; x < w; ++x) {
		uint16_t c = field_pixel(f, x, back, true);
		if (fading && rowIo[x] && rowFo[x]) {
			/* (someone RetroDS has fading, FF6_FIELD_STAGED: mixed with the picture without them) */
			uint16_t under = field_pixel(f, x, back, false);
			int k = rowFo[x] > 16 ? 16 : rowFo[x], mix = 0;
			for (int q = 0; q < 15; q += 5) mix |= (((c >> q & 31) * (16 - k) + (under >> q & 31) * k + 8) / 16) << q;
			c = (uint16_t) mix;
		}
		o[x] = c;
	}
}

/* the two commonest of the colours counted, mixed by how many pixels have
 * each: a ground woven of two colours, as the snow is, comes out as it looks */
static int field_mix(const uint16_t* count) {
	int top[2] = { 0, 0 }, mix = 0;
	for (int i = 1; i < 0x8000; ++i) {
		if (count[i] > count[top[0]]) top[1] = top[0], top[0] = i;
		else if (count[i] > count[top[1]] || top[1] == top[0]) top[1] = i;
	}
	int n0 = count[top[0]], n1 = count[top[1]];
	for (int q = 0; q < 3 && n0 + n1 > 0; ++q) {
		int a = top[0] >> 5 * q & 31, b = top[1] >> 5 * q & 31;
		mix |= ((a * n0 + b * n1 + (n0 + n1) / 2) / (n0 + n1)) << 5 * q;
	}
	return mix;
}

/* A picture row, the second background past its own map too: there (above
 * its first line, below its last: with a far background that moves slower
 * than the first, sooner than the first's map ends) the PPU would show the
 * map again from its other end; here, the flat colour of its edge row of
 * tiles, as the sky's top is */
static void field_line(FieldSrc* s, int r, int col0, int w, int what, uint16_t* o) {
	static uint16_t count[0x8000];
	static uint8_t idx[FIELD_MAX_W], pr[FIELD_MAX_W];
	const Ff6Field* f = s->f;
	int h2 = ((f->mh[1] & 63) + 1) * 16, line = f->y[1] + f->yoff[1] + r + 1, edge = line < 0 ? 0 : line >= h2 ? 1 : -1;
	if (edge >= 0 && s->back[edge] < 0) {
		memset(count, 0, sizeof count);
		for (int k = 0; k < 16; ++k) {
			field_row12(s, 1, f->x[1] - 8 + col0, edge ? h2 - 1 - k : k, w, idx, pr);
			for (int i = 0; i < w; ++i) ++count[f->pal[idx[i]] & 0x7FFF];
		}
		s->back[edge] = field_mix(count);
	}
	field_row(s, r, col0, w, what, edge < 0 ? -1 : s->back[edge], o);
}

void ff6_field_draw(Emu* e, const Ff6Rom* rom, const Ff6FieldView* v, int col0, int line0, int w, int h, int what, uint32_t* out) {
	for (int i = 0; i < w * h; ++i) out[i] = 0xFF000000u;
	size_t wn = 0;
	FieldSrc s = { .ram = emu_memory(e, EMU_MEM_WRAM, &wn), .vram = v->vram[FF6_FIELD_LAG], .objs = v->vram[0], .f = &v->shown, .back = { -1, -1 } };
	if (!s.ram || wn < 0x20000 || v->n <= FF6_FIELD_LAG || w > FIELD_MAX_W) return;
	const Ff6Field* f = s.f;
	if (rom && (what & FF6_FIELD_OBJS)) {
		/* (the game's table, front first: drawn from its far end) */
		Ff6FieldSprite list[64];
		bool staged = what & FF6_FIELD_STAGED;
		int n = ff6_field_sprites(rom, f, staged ? v->staged : f->obj, staged ? v->stagedActive : f->active, staged ? v->stagedN : f->nActive, list, NULL);
		if (staged) s.stage = v->stage;
		for (int index = 127; index >= 0; --index) {
			for (int i = 0; i < n; ++i) {
				if (list[i].index == index) s.spr[s.nSpr++] = list[i];
			}
		}
	}
	/* the brightness, as the core's own table: to the nearest */
	int bright = f->bright >> 4;
	uint8_t lit[32];
	for (int i = 0; i < 32; ++i) {
		int c = (i * bright * 2 + 15) / 30;
		lit[i] = (uint8_t) (c << 3 | c >> 2);
	}
	/* The game shows its columns 8 to 247 (its window masks the rest:
	 * black); of those, the ones the first background's map has. Past the
	 * map, one flat colour: the commonest of the map's edge line there */
	int mapW = (f->mw[0] + 1) * 16, mapH = ((f->mh[0] & 63) + 1) * 16;
	if ((what & FF6_FIELD_GROUND) && (what & FF6_FIELD_STAGED) && v->groundOn) {
		s.ground = v->ground, s.groundRow0 = v->groundRow0, s.groundRows = v->groundRows, s.groundW = v->groundW;
		if (mapH < (v->groundRow0 + v->groundRows) * 16) mapH = (v->groundRow0 + v->groundRows) * 16;
	}
	int fade0 = s.ground ? v->groundFade0 : 0, fade = s.ground ? v->groundFade : 0;
	int c0 = col0 < 8 ? 8 : col0, c1 = col0 + w > 248 ? 248 : col0 + w;
	if (c0 < 8 - f->x[0]) c0 = 8 - f->x[0];
	if (c1 > mapW + 8 - f->x[0]) c1 = mapW + 8 - f->x[0];
	if (c1 <= c0) return;
	static uint16_t row[FIELD_MAX_W];
	int fill[2] = { -1, -1 };
	for (int y = 0; y < h; ++y) {
		int r = line0 + y, line = f->y[0] + f->yoff[0] + r + 1, edge = line < 0 ? 0 : line >= mapH ? 1 : -1;
		uint32_t* o = out + (size_t) y * (size_t) w + (c0 - col0);
		if (edge < 0) {
			field_line(&s, r, c0, c1 - c0, what, row);
			if (fade > 0 && line >= fade0 && line < (s.groundRow0 + s.groundRows) * 16) {
				/* (the castle's foot: the arrangement fading, line by line, into what the map itself shows there) */
				static uint16_t under[FIELD_MAX_W];
				int k = line - fade0 < fade ? line - fade0 : fade;
				const uint8_t* ground = s.ground;
				s.ground = NULL;
				field_line(&s, r, c0, c1 - c0, what, under);
				s.ground = ground;
				for (int i = 0; i < c1 - c0; ++i) {
					int mix = 0;
					for (int q = 0; q < 15; q += 5) mix |= (((row[i] >> q & 31) * (fade - k) + (under[i] >> q & 31) * k + fade / 2) / fade) << q;
					row[i] = (uint16_t) mix;
				}
			}
		} else {
			if (fill[edge] < 0) {
				/* (the map's first or last row of tiles, as it would be drawn
				 * there, without the people: its two commonest colours, mixed
				 * by how many pixels have each, so a ground woven of two
				 * colours, as the snow is, comes out as it looks) */
				static uint16_t count[0x8000];
				memset(count, 0, sizeof count);
				for (int k = 0; k < 16; ++k) {
					field_line(&s, (edge ? mapH - 1 - k : k) - f->y[0] - f->yoff[0] - 1, c0, c1 - c0, FF6_FIELD_BG, row);
					for (int i = 0; i < c1 - c0; ++i) ++count[row[i] & 0x7FFF];
				}
				fill[edge] = field_mix(count);
			}
			for (int i = 0; i < c1 - c0; ++i) row[i] = (uint16_t) fill[edge];
		}
		for (int i = 0; i < c1 - c0; ++i) o[i] = 0xFF000000u | (uint32_t) lit[row[i] >> 10 & 31] << 16 | (uint32_t) lit[row[i] >> 5 & 31] << 8 | lit[row[i] & 31];
	}
}

void ff6_party_read(Emu* e, Ff6Party* p) {
	memset(p, 0, sizeof(*p));
	bool field = ff6_part(e) == FF6_FIELD;
	int party = emu_read8(e, 0x7E1A6D) & 7;
	bool espers = emu_read8(e, 0x7E1A69) | emu_read8(e, 0x7E1A6A) | emu_read8(e, 0x7E1A6B) | emu_read8(e, 0x7E1A6C);
	for (int i = 0; i < 16; ++i) {
		/* (the field keeps the party's flags in its objects, $0867 + 41 x n,
		 * and writes them back to $1850 as the menu opens) */
		uint8_t f = field ? emu_read8(e, 0x7E0867 + 41 * (uint32_t) i) : emu_read8(e, 0x7E1850 + (uint32_t) i);
		if (!(f & 0x40) || (f & 7) != party) continue;
		Ff6Member* m = &p->m[f >> 3 & 3];
		uint32_t c = 0x7E1600 + 37 * (uint32_t) i;
		m->here = true, m->id = i, m->backRow = f & 0x20;
		for (int k = 0; k < 6; ++k) m->name[k] = (char) emu_read8(e, c + 2 + (uint32_t) k);
		m->level = emu_read8(e, c + 8);
		/* CalcMaxHPMP: the base plus a boost (the top 2 bits: 1 25%, 2 50%,
		 * 3 12.5%), at most 9999 HP and 999 MP; the current at most that */
		for (int k = 0; k < 2; ++k) {
			uint16_t raw = emu_read16(e, c + (k ? 0xF : 0xB));
			int base = raw & 0x3FFF, b = raw >> 14;
			int max = base + (b == 1 ? base >> 2 : b == 2 ? base >> 1 : b == 3 ? base >> 3 : 0);
			int cap = k ? 999 : 9999;
			if (max > cap) max = cap;
			int cur = emu_read16(e, c + (k ? 0xD : 0x9));
			if (cur > max) cur = max;
			if (k) m->mp = cur, m->mpMax = max;
			else m->hp = cur, m->hpMax = max;
		}
		/* CheckMPVisible: any esper in the party, Gogo, or a spell known */
		int actor = emu_read8(e, c);
		m->showMp = espers || actor == CHAR_GOGO;
		if (!m->showMp && actor < CHAR_GOGO) {
			for (int s = 0; s < 54 && !m->showMp; ++s) m->showMp = emu_read8(e, 0x7E1A6E + 54 * (uint32_t) actor + (uint32_t) s) == 0xFF;
		}
		/* the portrait: an imp's, Locke's for Locke, else the character's graphic */
		m->portrait = (emu_read8(e, c + 0x14) & 0x20) ? 15 : actor == 1 ? 1 : emu_read8(e, c + 1);
	}
	p->style = emu_read8(e, 0x7E1D4E) & 7;
	for (int k = 0; k < 7; ++k) p->winPal[k] = emu_read16(e, 0x7E1D57 + 14 * (uint32_t) p->style + 2 * (uint32_t) k);
	p->fontColour = emu_read16(e, 0x7E1D55);
	if (emu_read8(e, 0x7E1188) & 0x10) {
		/* (a countdown instead, its minutes and seconds where the hours and
		 * minutes go: the menu's DrawTime divides the frames left by 60
		 * twice and shows the quotient and the remainder) */
		int s = emu_read16(e, 0x7E1189) / 60;
		p->hours = s / 60, p->minutes = s % 60;
	} else {
		p->hours = emu_read8(e, 0x7E021B), p->minutes = emu_read8(e, 0x7E021C);
	}
	p->gp = emu_read24(e, 0x7E1860), p->steps = emu_read24(e, 0x7E1866);
	if (p->gp > 9999999) p->gp = 9999999;
	if (p->steps > 9999999) p->steps = 9999999;
}

/* ---- drawing: the SNES's way (8 x 8 tiles, BGR555 palettes) */

static uint32_t abgr(uint16_t c) {
	unsigned r = c & 31, g = c >> 5 & 31, b = c >> 10 & 31;
	r = r << 3 | r >> 2, g = g << 3 | g >> 2, b = b << 3 | b >> 2;
	return 0xFF000000u | b << 16 | g << 8 | r;
}

/* a 4bpp (32 bytes) or 2bpp (16 bytes) tile's pixel */
static int pix(const uint8_t* t, int bpp, int x, int y) {
	int s = 7 - x, v = (t[2 * y] >> s & 1) | (t[2 * y + 1] >> s & 1) << 1;
	if (bpp == 4) v |= (t[16 + 2 * y] >> s & 1) << 2 | (t[16 + 2 * y + 1] >> s & 1) << 3;
	return v;
}

/* The main menu's colour math on its windows (InitGradientHDMA): every
 * channel of a window's pixel, 11 down to 0 added on the top 112 lines (a
 * step every 10), then 1 up subtracted */
static uint16_t gradient(uint16_t c, int y) {
	int band = y / 10, n = band <= 11 ? 11 - band : band - 11;
	int ch[3] = { c & 31, c >> 5 & 31, c >> 10 & 31 };
	for (int i = 0; i < 3; ++i) {
		ch[i] += y < 112 ? n : -n;
		ch[i] = ch[i] < 0 ? 0 : ch[i] > 31 ? 31 : ch[i];
	}
	return (uint16_t) (ch[0] | ch[1] << 5 | ch[2] << 10);
}

/* A window as DrawWindow lays it (window_pos: its inside's top left and
 * size in tiles; the border round it): the style's 28 tiles, the inside a
 * 4 x 4 pattern, the side borders alternating by row, top and bottom by
 * column (WindowTileTbl) */
static int canvasW = FF6_PIC_W, canvasH = FF6_PIC_H, winUp = 1; /* (the picture being drawn; the windows' scroll) */
static int clipX = 1 << 20, clipY = 1 << 20; /* text isn't drawn right of and below both (the Back window) */

static void window(uint16_t* bg, bool* on, const uint8_t* gfx, int tx, int ty, int w, int h) {
	for (int r = 0; r < h + 2; ++r) {
		for (int c = 0; c < w + 2; ++c) {
			int t;
			if (r == 0) t = c == 0 ? 16 : c == w + 1 ? 19 : (c - 1) % 2 ? 18 : 17;
			else if (r == h + 1) t = c == 0 ? 24 : c == w + 1 ? 27 : (c - 1) % 2 ? 26 : 25;
			else if (c == 0) t = (r - 1) % 2 ? 22 : 20;
			else if (c == w + 1) t = (r - 1) % 2 ? 23 : 21;
			else t = (r - 1) % 4 * 4 + (c - 1) % 4;
			for (int y = 0; y < 8; ++y) {
				for (int x = 0; x < 8; ++x) {
					int px = (tx + c) * 8 + x, py = (ty + r) * 8 + y - winUp; /* (the menu's BG2 scrolled 1 up) */
					if (px < 0 || py < 0 || px >= canvasW || py >= canvasH) continue;
					int v = pix(gfx + t * 32, 4, x, y);
					bg[py * canvasW + px] = (uint16_t) v;
					on[py * canvasW + px] = true; /* (the window's own tile, clear pixels too) */
				}
			}
		}
	}
}

/* the text codes the game uses (its menu font) */
#define CH_0 0xB4
#define CH_SLASH 0xC0
#define CH_COLON 0xC1
#define CH_BLANK 0xFF

/* The main menu's text layers' scroll: BG1 (the party's text) 3 lines up,
 * BG3 (Time, Steps, Gp) 1 up, as its windows */
static int textUp = 3;

/* one character of the fixed-width font (C4/7FC0, 2bpp) at a tile, in a
 * 4-colour text palette (0 clear) */
static void glyph(uint32_t* out, const Ff6Rom* r, int code, int tx, int ty, const uint32_t pal[4]) {
	if (code == CH_BLANK || code < 0) return;
	const uint8_t* t = at(r, 0xC47FC0 + (uint32_t) code * 16);
	for (int y = 0; y < 8; ++y) {
		for (int x = 0; x < 8; ++x) {
			int v = pix(t, 2, x, y), px = tx * 8 + x, py = ty * 8 + y - textUp;
			if (v && px < canvasW && py >= 0 && py < canvasH && !(px >= clipX && py >= clipY)) out[py * canvasW + px] = pal[v];
		}
	}
}

/* a glyph mirrored (h) and / or upside down (v): the font has an up
 * arrow, a right one and a down-left one, not the others */
static void glyph_flip(uint32_t* out, const Ff6Rom* r, int code, int tx, int ty, const uint32_t pal[4], bool h, bool v) {
	const uint8_t* t = at(r, 0xC47FC0 + (uint32_t) code * 16);
	for (int y = 0; y < 8; ++y) {
		for (int x = 0; x < 8; ++x) {
			int c = pix(t, 2, h ? 7 - x : x, v ? 7 - y : y), px = tx * 8 + x, py = ty * 8 + y - textUp;
			if (c && px < canvasW && py >= 0 && py < canvasH && !(px >= clipX && py >= clipY)) out[py * canvasW + px] = pal[c];
		}
	}
}

static void glyph_flipped(uint32_t* out, const Ff6Rom* r, int code, int tx, int ty, const uint32_t pal[4]) {
	glyph_flip(out, r, code, tx, ty, pal, false, true);
}

static void text(uint32_t* out, const Ff6Rom* r, const char* s, int tx, int ty, const uint32_t pal[4]) {
	for (; *s; ++s, ++tx) glyph(out, r, (uint8_t) *s, tx, ty, pal);
}

/* a number in `digits` places, leading zeros blank (all but the last) or
 * kept (zeros) */
static void number(uint32_t* out, const Ff6Rom* r, unsigned v, int digits, bool zeros, int tx, int ty, const uint32_t pal[4]) {
	for (int i = digits - 1; i >= 0; --i) {
		unsigned d = v % 10;
		bool blank = !zeros && v == 0 && i != digits - 1;
		glyph(out, r, blank ? CH_BLANK : (int) (CH_0 + d), tx + i, ty, pal);
		v /= 10;
	}
}

/* a menu text palette (D8/E800: 40 of 4 colours), its main colour the
 * player's font colour for the white ones */
static void text_pal(const Ff6Rom* r, int i, uint32_t pal[4], int fontColour) {
	const uint8_t* p = at(r, 0xD8E800 + (uint32_t) i * 8);
	for (int k = 0; k < 4; ++k) pal[k] = abgr(rd16(p + 2 * k));
	if (fontColour >= 0) pal[3] = abgr((uint16_t) fontColour);
}

/* the menu's letters for its labels (the game's text codes) */
static const char kLV[] = { (char) 0x8B, (char) 0x95, 0 };  /* LV */
static const char kHP[] = { (char) 0x87, (char) 0x8F, 0 };  /* HP */
static const char kMP[] = { (char) 0x8C, (char) 0x8F, 0 };  /* MP */
static const char kSlash[] = { (char) CH_SLASH, 0 };
static const char kBack[] = { (char) 0x81, (char) 0x9A, (char) 0x9C, (char) 0xA4, 0 }; /* Back */
static const char kTime[] = { (char) 0x93, (char) 0xA2, (char) 0xA6, (char) 0x9E, 0 };  /* Time */
static const char kSteps[] = { (char) 0x92, (char) 0xAD, (char) 0x9E, (char) 0xA9, (char) 0xAC, 0 };  /* Steps */
static const char kGp[] = { (char) 0x86, (char) 0xA9, 0 };  /* Gp */
static const char kColon[] = { (char) CH_COLON, 0 };

void ff6_party_draw(const Ff6Rom* rom, const Ff6Party* p, uint32_t* out) {
	canvasW = FF6_PIC_W, canvasH = FF6_PIC_H, winUp = 1;
	for (int i = 0; i < FF6_PIC_W * FF6_PIC_H; ++i) out[i] = 0xFF000000u;
	if (!rom) return;
	/* BG2: the windows (DrawMainMenu, its command list left out), in the
	 * style's tiles (ED/0000) and the player's colours */
	static uint16_t bg[FF6_PIC_W * FF6_PIC_H];
	static bool on[FF6_PIC_W * FF6_PIC_H];
	memset(bg, 0, sizeof(bg));
	memset(on, 0, sizeof(on));
	const uint8_t* gfx = at(rom, 0xED0000 + 0x380 * (uint32_t) p->style);
	window(bg, on, gfx, 1, 1, 28, 24);  /* MainMenuCharWindow */
	window(bg, on, gfx, 23, 16, 6, 2);  /* MainMenuTimeWindow */
	window(bg, on, gfx, 22, 20, 7, 5);  /* MainMenuStepsWindow */
	const uint8_t* defPal = at(rom, 0xED1C00 + 32 * (uint32_t) p->style);
	for (int y = 0; y < FF6_PIC_H; ++y) {
		for (int x = 0; x < FF6_PIC_W; ++x) {
			int v = bg[y * FF6_PIC_W + x];
			if (!v) continue;
			uint16_t c = v <= 7 ? p->winPal[v - 1] : rd16(defPal + 2 * v);
			out[y * FF6_PIC_W + x] = abgr(gradient(c, y));
		}
	}
	/* the portraits (sprites, 5 x 5 tiles: ED/1D00, palettes ED/5860, the
	 * menu's tables at C3/6F00 and C3/6F1B), the back row's further right */
	for (int s = 0; s < 4; ++s) {
		const Ff6Member* m = &p->m[s];
		if (!m->here || m->portrait < 0 || m->portrait > 26) continue;
		int palNo = *at(rom, 0xC36F00 + (uint32_t) m->portrait);
		uint16_t off = rd16(at(rom, 0xC36F1B + 2 * (uint32_t) m->portrait));
		const uint8_t* g = at(rom, 0xED1D00 + off);
		const uint8_t* pp = at(rom, 0xED5860 + 32 * (uint32_t) palNo);
		int ox = m->backRow ? 26 : 14, oy = 21 + 48 * s;
		/* the menu's sprites for it (C3/0B8F: a count, then x (bit 7: 16 x
		 * 16), y, tile, attributes); its 25 tiles in video RAM from $60,
		 * 16 to a row */
		const uint8_t* sp = at(rom, 0xC30B8F);
		for (int k = 0; k < sp[0] && k < 16; ++k) {
			const uint8_t* e4 = sp + 1 + 4 * k;
			bool big = e4[0] & 0x80;
			int sx = e4[0] & 0x7F, sy = e4[1], tile = e4[2] - 0x60;
			for (int q = 0; q < (big ? 4 : 1); ++q) {
				int tt = tile + (q & 1) + (q >> 1) * 16; /* (a 16 x 16 sprite's four tiles) */
				int gi = tt < 16 ? tt : 16 + (tt - 16);
				if (gi < 0 || gi >= 25) continue;
				int bx = ox + sx + (q & 1) * 8, by = oy + sy + (q >> 1) * 8;
				for (int y = 0; y < 8; ++y) {
					for (int x = 0; x < 8; ++x) {
						int v = pix(g + gi * 32, 4, x, y), px = bx + x, py = by + y;
						if (v && px < FF6_PIC_W && py < FF6_PIC_H) out[py * FF6_PIC_W + px] = abgr(rd16(pp + 2 * v));
					}
				}
			}
		}
	}
	/* the text: BG1's (palette n: D8/E800's 4 n) and BG3's (palette n: its n) */
	textUp = 3; /* (BG1) */
	uint32_t white[4], teal1[4], teal3[4];
	text_pal(rom, 0, white, p->fontColour);
	text_pal(rom, 4, teal1, -1);
	text_pal(rom, 3, teal3, -1);
	for (int s = 0; s < 4; ++s) {
		const Ff6Member* m = &p->m[s];
		if (!m->here) continue;
		int dy = 6 * s;
		text(out, rom, m->name, 8, 3 + dy, white);
		text(out, rom, kLV, 10, 5 + dy, teal1);
		text(out, rom, kHP, 10, 6 + dy, teal1);
		number(out, rom, (unsigned) m->level, 2, false, 15, 5 + dy, white);
		number(out, rom, (unsigned) m->hp, 4, false, 13, 6 + dy, white);
		text(out, rom, kSlash, 17, 6 + dy, white);
		number(out, rom, (unsigned) m->hpMax, 4, false, 18, 6 + dy, white);
		if (m->showMp) {
			text(out, rom, kMP, 10, 7 + dy, teal1);
			number(out, rom, (unsigned) m->mp, 4, false, 13, 7 + dy, white);
			text(out, rom, kSlash, 17, 7 + dy, white);
			number(out, rom, (unsigned) m->mpMax, 4, false, 18, 7 + dy, white);
		}
	}
	textUp = 1; /* (BG3) */
	text(out, rom, kTime, 25, 17, teal3);
	number(out, rom, (unsigned) p->hours, 2, false, 25, 18, white);
	text(out, rom, kColon, 27, 18, white);
	number(out, rom, (unsigned) p->minutes, 2, true, 28, 18, white);
	text(out, rom, kSteps, 23, 21, teal3);
	number(out, rom, p->steps, 7, false, 23, 22, white);
	text(out, rom, kGp, 23, 24, teal3);
	number(out, rom, p->gp, 7, false, 23, 25, white);
}

/* ---- FF6-2: the battle screen, drawn */

void ff6_battle_view(Emu* e, Ff6BattleView* v) {
	memset(v, 0, sizeof(*v));
	ff6_battle(e, &v->menu);
	int shown = emu_read8(e, 0x7E201D); /* (the characters shown: bits 0-3) */
	/* (as a battle starts, for about a second, its copies aren't made yet:
	 * $201D is FF and every HP FFFF) */
	v->ready = shown && !(shown & 0xF0);
	v->formation = emu_read16(e, 0x7E11E0);
	/* the game's party window: the party slot on each of its lines (a
	 * script may have taken a character out; the game plays some battles'
	 * characters itself and names none; a lone character in the second
	 * place is on the first line) */
	for (int r = 0; r < 4; ++r) {
		int s = emu_read8(e, 0x7E64D6 + (uint32_t) r);
		v->line[r] = s < 4 && (shown >> s & 1) ? s : -1;
		if (v->line[r] >= 0) v->f[v->line[r]].here = true;
	}
	for (int s = 0; s < 4; ++s) {
		Ff6Fighter* f = &v->f[s];
		/* the battle's own copy for its windows ($2EAE + 32 x slot) */
		uint32_t b = 0x7E2EAE + 32 * (uint32_t) s;
		if (!f->here) continue;
		/* the portrait, by the main menu's rule (LoadPortraitGfx): an imp's
		 * for an imp, Locke's for Locke whatever he's dressed as, else the
		 * one for the character's graphic. Graphics the game has no
		 * portrait for (21 on: its table gives Terra's): none */
		int gfx = emu_read8(e, b), actor = emu_read8(e, 0x7E3ED8 + 2 * (uint32_t) s);
		f->portrait = (emu_read8(e, b + 15) & 0x20) ? 15 : actor == 1 ? 1 : gfx > 20 ? -1 : gfx;
		for (int k = 0; k < 6; ++k) f->name[k] = (char) emu_read8(e, b + 1 + (uint32_t) k);
		f->hp = emu_read16(e, b + 7), f->hpMax = emu_read16(e, b + 9);
		if (f->hp == 0xFFFF || f->hpMax == 0xFFFF) v->ready = false;
		f->mp = emu_read16(e, b + 11), f->mpMax = emu_read16(e, b + 13);
		f->atb = emu_read8(e, 0x7E619E + (uint32_t) s);
		/* the first status, as the game's status window names it
		 * (GetFirstStatus: status 1's bit 7 first... then status 3 and 4's) */
		uint16_t st12 = (uint16_t) (emu_read8(e, b + 15) << 8 | emu_read8(e, b + 16));
		uint16_t st34 = (uint16_t) (emu_read8(e, b + 17) << 8 | emu_read8(e, b + 18));
		f->status = -1;
		for (int k = 0; k < 32 && f->status < 0; ++k) {
			if ((k < 16 ? st12 : st34) >> (15 - (k & 15)) & 1) f->status = k;
		}
	}
	/* every enemy alive, a row each (the game lists each kind once), top
	 * to bottom as they stand */
	for (int i = 0; i < 6; ++i) {
		if (!(v->menu.monAlive >> i & 1) || v->menu.monType[i] < 0) continue;
		int k = v->nEnemies++;
		while (k > 0 && v->menu.monY[v->enemy[k - 1]] > v->menu.monY[i]) v->enemy[k] = v->enemy[k - 1], --k;
		v->enemy[k] = i;
	}
	/* Blitz: the ones Sabin knows ($1D28); SwdTech: how many Cyan knows
	 * ($2020 + 1), the bar ($7B82: 32 a level, 4 frames a step) */
	v->blitzWant = v->bushidoWant = -1;
	v->blitzKnown = emu_read8(e, 0x7E1D28);
	v->bushidoKnown = (emu_read8(e, 0x7E2020) & 7) + 1;
	v->bushidoBar = emu_read8(e, 0x7E7B82);
	/* an open list, as the game lays it out: every place from the top (the
	 * game's cursor stops on empty ones too), as far as the last that holds
	 * something or the cursor; the esper's line above Magic's */
	v->listCursor = v->listCursorLine = -1;
	const Ff6Battle* m = &v->menu;
	const ListDef* d = m->open ? list_def(m->shown) : NULL;
	if (d) {
		uint32_t c = (uint32_t) m->slot;
		v->listGameTop = m->listScroll;
		int at = (v->listGameTop + emu_read8(e, d->y + c)) * d->cols + emu_read8(e, d->x + c);
		v->listCols = d->cols;
		v->listShowVal = d->menu == FF6_MENU_MAGIC || d->menu == FF6_MENU_ITEM || d->menu == FF6_MENU_LORE || d->menu == FF6_MENU_THROW;
		if (d->menu == FF6_MENU_MAGIC && !emu_read8(e, 0x7E7AE8)) {
			/* the esper (the game's: Up from the top row; not for X-Magic's
			 * spells, $7AE8, where Up doesn't open it) */
			uint32_t a = 0x7E208E + 316 * c;
			uint8_t id = emu_read8(e, a);
			if (id != 0xFF) {
				v->listEsper = true, v->esperId = id;
				v->esperOff = emu_read8(e, a + 1) & 0x80, v->esperVal = emu_read8(e, a + 3);
			}
		}
		int last = -1;
		for (int i = 0; i < d->rows && i < 256; ++i) {
			uint8_t id, val;
			bool off;
			if (!list_row(e, m, d->menu, i, &id, &val, &off)) id = 0xFF, val = 0, off = false;
			else last = i;
			v->listId[i] = id, v->listVal[i] = val, v->listOff[i] = off;
		}
		if (m->shown == FF6_MENU_ESPER && v->listEsper) v->listCursor = FF6_ESPER, v->listCursorLine = 0;
		else if (m->shown != FF6_MENU_ESPER && at < d->rows) v->listCursor = at, v->listCursorLine = (v->listEsper ? 1 : 0) + at / d->cols;
		v->listLast = last;
		if (v->listCursor >= 0 && v->listCursor != FF6_ESPER && v->listCursor > last) last = v->listCursor;
		int rows = last < 0 ? 1 : last / d->cols + 1; /* (whole rows, at least one) */
		v->nList = rows * d->cols;
		if (v->nList > d->rows) v->nList = d->rows;
		v->nLines = (v->listEsper ? 1 : 0) + rows;
	}
	v->dialogue = emu_read8(e, 0x7E64D5) != 0;
	v->gauge = emu_read8(e, 0x7E2021) & 1;
	/* a countdown shown in battle (btlgfx's DrawTimer: its copy of timer 0's
	 * flags, bit 6; the frames left at $1189) */
	v->timer = (emu_read8(e, 0x7EECEF) & 0x40) ? emu_read16(e, 0x7E1189) / 60 : -1;
	v->style = emu_read8(e, 0x7E1D4E) & 7;
	for (int k = 0; k < 7; ++k) v->winPal[k] = emu_read16(e, 0x7E1D57 + 14 * (uint32_t) v->style + 2 * (uint32_t) k);
	v->fontColour = emu_read16(e, 0x7E1D55);
}

/* a portrait at a pixel, as the menu's sprites lay it (see ff6_party_draw) */
static void portrait(const Ff6Rom* rom, uint32_t* out, int which, int ox, int oy) {
	if (which < 0 || which > 26) return;
	int palNo = *at(rom, 0xC36F00 + (uint32_t) which);
	uint16_t off = rd16(at(rom, 0xC36F1B + 2 * (uint32_t) which));
	const uint8_t* g = at(rom, 0xED1D00 + off);
	const uint8_t* pp = at(rom, 0xED5860 + 32 * (uint32_t) palNo);
	const uint8_t* sp = at(rom, 0xC30B8F);
	for (int k = 0; k < sp[0] && k < 16; ++k) {
		const uint8_t* e4 = sp + 1 + 4 * k;
		bool big = e4[0] & 0x80;
		int sx = e4[0] & 0x7F, sy = e4[1], tile = e4[2] - 0x60;
		for (int q = 0; q < (big ? 4 : 1); ++q) {
			int gi = tile + (q & 1) + (q >> 1) * 16;
			if (gi < 0 || gi >= 25) continue;
			int bx = ox + sx + (q & 1) * 8, by = oy + sy + (q >> 1) * 8;
			for (int y = 0; y < 8; ++y) {
				for (int x = 0; x < 8; ++x) {
					int c = pix(g + gi * 32, 4, x, y), px = bx + x, py = by + y;
					if (c && px >= 0 && py >= 0 && px < canvasW && py < canvasH) out[py * canvasW + px] = abgr(rd16(pp + 2 * c));
				}
			}
		}
	}
}

/* the battle's font palettes (ED/62C0: 8 of 4 colours) */
static void battle_pal(const Ff6Rom* r, int i, uint32_t pal[4]) {
	const uint8_t* p = at(r, 0xED62C0 + (uint32_t) i * 8);
	for (int k = 0; k < 4; ++k) pal[k] = abgr(rd16(p + 2 * k));
}

/* the game's hand cursor (ED/5AC0, 4bpp, tiles 0, 1, 16, 17; palette
 * D8/E8B8), its top left at x, y */
static int handXY[16], nHands;
int ff6_battle_hands(int* xy, int max) {
	int n = nHands < max ? nHands : max;
	memcpy(xy, handXY, sizeof(int) * 2 * (size_t) n);
	return n;
}

static void hand(uint32_t* out, const Ff6Rom* rom, int hx, int hy) {
	if (nHands < 8) handXY[2 * nHands] = hx, handXY[2 * nHands + 1] = hy, ++nHands;
	const uint8_t* cg = at(rom, 0xED5AC0);
	const uint8_t* cp = at(rom, 0xD8E8B8);
	for (int q = 0; q < 4; ++q) {
		int t = (q & 1) + (q >> 1) * 16;
		for (int y = 0; y < 8; ++y) {
			for (int x = 0; x < 8; ++x) {
				int c = pix(cg + t * 32, 4, x, y), px = hx + (q & 1) * 8 + x, py = hy + (q >> 1) * 8 + y;
				if (c && px >= 0 && px < canvasW && py >= 0 && py < canvasH) out[py * canvasW + px] = abgr(rd16(cp + 2 * (c & 3)));
			}
		}
	}
}

/* ---- FF6-2, FF6-3: the battle's screens, laid out as the DS's Chrono
 * Trigger lays its own (pages of big buttons), in the game's windows, font
 * and art. In tiles of 8 pixels on a 40 x 30 screen. */

/* windows: drawn into bg in order (a later one over an earlier), each
 * with the menu's gradient down its own height */
typedef struct { int tx, ty, w, h; } Win;
static Win wins[24];
static int nWins;

static void add_win(int tx, int ty, int w, int h) {
	if (nWins < 24) wins[nWins++] = (Win) { tx, ty, w, h };
}

static void draw_wins(const Ff6Rom* rom, int style, const uint16_t winPal[7], uint32_t* out) {
	static uint16_t bg[FF6_BATTLE_W * FF6_BATTLE_H];
	static bool on[FF6_BATTLE_W * FF6_BATTLE_H];
	const uint8_t* gfx = at(rom, 0xED0000 + 0x380 * (uint32_t) style);
	const uint8_t* defPal = at(rom, 0xED1C00 + 32 * (uint32_t) style);
	for (int k = 0; k < nWins; ++k) {
		const Win* w = &wins[k];
		memset(bg, 0, sizeof(bg[0]) * (size_t) (canvasW * canvasH));
		memset(on, 0, sizeof(on[0]) * (size_t) (canvasW * canvasH));
		window(bg, on, gfx, w->tx, w->ty, w->w, w->h);
		int y0 = w->ty * 8, hh = (w->h + 2) * 8;
		for (int y = y0; y < y0 + hh && y < canvasH; ++y) {
			for (int x = w->tx * 8; x < (w->tx + w->w + 2) * 8 && x < canvasW; ++x) {
				int c = bg[y * canvasW + x];
				if (!c) continue;
				uint16_t col = c <= 7 ? winPal[c - 1] : rd16(defPal + 2 * c);
				out[y * canvasW + x] = abgr(gradient(col, (y - y0) * 224 / hh));
			}
		}
	}
	nWins = 0;
}

typedef struct { uint32_t white[4], teal[4], yellow[4], grey[4], gFill[4], gFull[4]; } Pals;

static void battle_pals(const Ff6Rom* rom, const Ff6BattleView* v, Pals* p) {
	text_pal(rom, 0, p->white, v->fontColour);
	text_pal(rom, 4, p->teal, -1);
	text_pal(rom, 2, p->yellow, -1);
	text_pal(rom, 1, p->grey, -1);
	battle_pal(rom, 5, p->gFill);
	battle_pal(rom, 2, p->gFull);
}

/* the time gauge (DrawGaugeText: a left end, 4 pieces of GaugeTextTbl's
 * 32 steps, a right end), 6 tiles from tx */
static void gauge(uint32_t* out, const Ff6Rom* rom, const Pals* p, int atb, int tx, int ty) {
	const uint32_t* gp = atb == 0xFF ? p->gFull : p->gFill;
	int i = atb >> 3;
	glyph(out, rom, 0xF9, tx, ty, gp);
	for (int k = 0; k < 4; ++k) {
		int n = i + 1 - 8 * k;
		glyph(out, rom, 0xF0 + (n < 0 ? 0 : n > 8 ? 8 : n), tx + 1 + k, ty, gp);
	}
	glyph(out, rom, 0xFA, tx + 5, ty, gp);
}

/* a longer gauge of the game's pieces: `pieces` of 8 steps between its
 * ends, filled to `fill` of 128 */
static void long_gauge(uint32_t* out, const Ff6Rom* rom, const Pals* p, int fill, int tx, int ty, int pieces) {
	int steps = fill * pieces * 8 / 128;
	glyph(out, rom, 0xF9, tx, ty, p->gFill);
	for (int k = 0; k < pieces; ++k) {
		int n = steps - 8 * k;
		glyph(out, rom, 0xF0 + (n < 0 ? 0 : n > 8 ? 8 : n), tx + 1 + k, ty, p->gFill);
	}
	glyph(out, rom, 0xFA, tx + 1 + pieces, ty, p->gFill);
}

/* a character as the party window shows them: portrait, name (yellow:
 * whose turn), HP, MP, the time gauge; bx, by the block's top left */
static void fighter(uint32_t* out, const Ff6Rom* rom, const Ff6BattleView* v, const Pals* p, int s, int bx, int by) {
	const Ff6Fighter* f = &v->f[s];
	portrait(rom, out, f->portrait, bx * 8 + 2, by * 8 + 4);
	bool turn = v->menu.open && v->menu.slot == s;
	text(out, rom, f->name, bx + 6, by + 1, turn ? p->yellow : p->white);
	/* (a space after HP and MP: 4 digits ran into them, as in the game's
	 * menu, and the battle's windows have the room) */
	text(out, rom, kHP, bx + 6, by + 2, p->teal);
	number(out, rom, (unsigned) f->hp, 4, false, bx + 9, by + 2, p->white);
	text(out, rom, kSlash, bx + 13, by + 2, p->white);
	number(out, rom, (unsigned) f->hpMax, 4, false, bx + 14, by + 2, p->white);
	if (f->mpMax > 0) {
		text(out, rom, kMP, bx + 6, by + 3, p->teal);
		number(out, rom, (unsigned) f->mp, 4, false, bx + 9, by + 3, p->white);
		text(out, rom, kSlash, bx + 13, by + 3, p->white);
		number(out, rom, (unsigned) f->mpMax, 4, false, bx + 14, by + 3, p->white);
	}
	if (v->gauge) gauge(out, rom, p, f->atb, bx + 6, by + 4);
}

/* a name from one of the ROM's tables (how many each holds: a number past
 * its table's end is counted, ff6_range_errors, and its name left blank) */
int ff6_range_errors;
static void name_of(const Ff6Rom* rom, uint32_t table, int len, int i, char* out) {
	static const struct { uint32_t table; int count; } tables[] = {
		{ 0xD8CEA0, 32 },  /* battle commands */
		{ 0xCFC050, 384 }, /* monsters */
		{ 0xE6F567, 54 },  /* spells */
		{ 0xE6F6E1, 27 },  /* espers */
		{ 0xD2B300, 256 }, /* items */
		{ 0xE6F7B9, 175 }, /* attacks, from 51 */
		{ 0xE6FE8F, 27 },  /* the espers' attacks */
		{ 0xE6FF9D, 8 },   /* dances */
		{ 0xCF3C40, 8 },   /* SwdTechs */
		{ 0xC2ADE1, 32 },  /* statuses */
	};
	int count = 0;
	for (size_t k = 0; k < sizeof tables / sizeof tables[0]; ++k)
		if (tables[k].table == table) count = tables[k].count;
	if (i < 0 || i >= count) {
		++ff6_range_errors;
		memset(out, (char) CH_BLANK, (size_t) len);
		out[len] = 0;
		return;
	}
	const uint8_t* nm = at(rom, table + (uint32_t) (len * i));
	for (int c = 0; c < len; ++c) out[c] = (char) nm[c];
	out[len] = 0;
}

/* an attack's name: spells E6/F567 (7), esper attacks E6/FE8F (10, from
 * 36), the rest E6/F7B9 (10, from 51) */
static void attack_name(const Ff6Rom* rom, int id, char* out) {
	if (id < 0x36) name_of(rom, 0xE6F567, 7, id, out);
	else if (id < 0x51) name_of(rom, 0xE6FE8F, 10, id - 0x36, out);
	else name_of(rom, 0xE6F7B9, 10, id - 0x51 < 175 ? id - 0x51 : 0, out);
}

/* a list row's name, from the ROM: spells E6/F567 (7: an icon, 6
 * letters), espers E6/F6E1 (8; their attacks 36 on), items D2/B300 (13:
 * an icon, 12), attacks E6/F7B9 (10, from attack 51: lores from 8B, by
 * the lore's number; Magitek's from 83), monsters CF/C050 (10: rages), dances E6/FF9D (12) */
static void list_name(const Ff6Rom* rom, int menu, bool esper, int id, char* out) {
	if (esper) name_of(rom, 0xE6F6E1, 8, id < 27 ? id : 0, out);
	else if (menu == FF6_MENU_MAGIC) name_of(rom, 0xE6F567, 7, id < 54 ? id : 0, out);
	else if (menu == FF6_MENU_ITEM || menu == FF6_MENU_THROW || menu == FF6_MENU_TOOLS) name_of(rom, 0xD2B300, 13, id, out);
	else if (menu == FF6_MENU_LORE) name_of(rom, 0xE6F7B9, 10, 0x8B - 0x51 + (id < 24 ? id : 0), out);
	else if (menu == FF6_MENU_MAGITEK) name_of(rom, 0xE6F7B9, 10, 0x83 + id - 0x51, out);
	else if (menu == FF6_MENU_RAGE) name_of(rom, 0xCFC050, 10, id, out);
	else if (menu == FF6_MENU_DANCE) name_of(rom, 0xE6FF9D, 12, id & 7, out);
	else out[0] = 0;
}

void ff6_monster_name(const Ff6Rom* rom, int type, char out[16]) {
	name_of(rom, 0xCFC050, 10, type, out);
}

void ff6_enemy_name(const Ff6Rom* rom, const Ff6Battle* m, int n, char out[16]) {
	out[0] = 0;
	if (n < 0 || n > 5 || m->monType[n] < 0 || (m->monHide >> n & 1)) return;
	name_of(rom, 0xCFC050, 10, m->monType[n], out);
}

void ff6_command_name(const Ff6Rom* rom, const Ff6Battle* m, int k, char out[16]) {
	out[0] = 0;
	if (m->cmd[k & 3] < 0) return;
	if (m->control) attack_name(rom, m->cmd[k & 3], out);
	else name_of(rom, 0xD8CEA0, 7, m->cmd[k & 3], out);
}

void ff6_list_row_name(const Ff6Rom* rom, const Ff6BattleView* v, int i, char out[16]) {
	out[0] = 0;
	if (i < 0 || i >= v->nList || v->listId[i] == 0xFF) return;
	list_name(rom, v->menu.shown == FF6_MENU_ESPER ? FF6_MENU_MAGIC : v->menu.shown, false, v->listId[i], out);
}

void ff6_action_name(const Ff6Rom* rom, const Ff6Battle* m, char name[14]) {
	/* (Magic and Item: the spell or item chosen, $7A85) */
	int cmd = m->actionCmd >= 0 ? m->actionCmd : m->cmd[m->cursor & 3], a = m->attack;
	if (m->control && m->cmd[m->cursor & 3] >= 0) {
		/* (a monster Relm controls: its attack she chose, not "Control") */
		char an[16];
		attack_name(rom, m->cmd[m->cursor & 3], an);
		snprintf(name, 14, "%s", an);
		return;
	}
	if ((cmd == 0x02 || cmd == 0x17) && a < 54) list_name(rom, FF6_MENU_MAGIC, false, a, name); /* (Magic, X-Magic) */
	else if (cmd == 0x19 && a < 27) list_name(rom, FF6_MENU_MAGIC, true, a, name); /* (Summon: the esper) */
	else if ((cmd == 0x01 || cmd == 0x08 || cmd == 0x09) && a < 0xFF) list_name(rom, FF6_MENU_ITEM, false, a, name); /* (Item, Throw, Tools) */
	else if (cmd == 0x0C && a < 24) list_name(rom, FF6_MENU_LORE, false, a, name);
	else if (cmd == 0x1D && a < 8) list_name(rom, FF6_MENU_MAGITEK, false, a, name);
	else if (cmd == 0x10) list_name(rom, FF6_MENU_RAGE, false, a, name);
	else if (cmd == 0x13 && a < 8) list_name(rom, FF6_MENU_DANCE, false, a, name);
	else name_of(rom, 0xD8CEA0, 7, cmd, name);
}

int ff6_battle_page(const Ff6BattleView* v) {
	int s = v->menu.shown;
	if (!v->menu.open) return FF6_PAGE_WAIT;
	if (ff6_list_menu(s)) return FF6_PAGE_LIST;
	if (s == FF6_MENU_BLITZ) return FF6_PAGE_BLITZ;
	if (s == FF6_MENU_BUSHIDO) return FF6_PAGE_BUSHIDO;
	if (s == FF6_MENU_TARGET) return FF6_PAGE_TARGET;
	if (s == FF6_MENU_SLOT || s == FF6_MENU_EQUIP) return FF6_PAGE_GAME;
	if (s == FF6_MENU_COMMANDS || s == FF6_MENU_ROW || s == FF6_MENU_DEF) return FF6_PAGE_COMMANDS;
	return FF6_PAGE_WAIT; /* (FF6_SHOWN_HOLD with no page before it to keep) */
}

/* the pages' places (tiles): the enemies' grid (two across, three down),
 * the party's row with Back at its end */
#define GRID_TX(i) (20 * ((i) % 2))
#define GRID_TY(i) (8 + 5 * ((i) / 2))
#define ROW_TX(j) (8 * (j))
#define ROW_TY 23
/* the lists' lines, 3 tiles high (a window one line inside) */
#define LIST_TY(l) (8 + 3 * (l))
/* Blitz's buttons: two across, four down, two lines each (the name, the
 * code); SwdTech's, two across, a line each; Back alone under them */
#define LIST_TX(i) (20 * ((i) % 2))
#define LIST2_TY(i) LIST_TY((i) / 2)
#define BLITZ_TX(i) (20 * ((i) % 2))
#define BLITZ_TY(i) (8 + 4 * ((i) / 2))
#define BACK_TX 32
#define BACK_TY 24

/* the command page's buttons, as the game's cursor moves (Win: a window's
 * top left and inside size, in tiles): the Window set (and Relm's
 * Control) a column, Row left of it and Def. right (the pad's Left and
 * Right open them); the Short set the game's cross (Up, Left, Right,
 * Down choose its four), Row and Def. at the sides (L, R) */
static Win command_box(const Ff6Battle* m, int k) {
	static const Win cross[4] = { { 14, 8, 10, 4 }, { 8, 14, 10, 4 }, { 20, 14, 10, 4 }, { 14, 20, 10, 4 } };
	if (m->shortSet && !m->control) return cross[k & 3];
	return (Win) { 8, 8 + 5 * k, 22, 3 };
}
#define ROWDEF_TX(j) ((j) ? 32 : 0)
#define ROWDEF_TY 8
#define ROWDEF_H 18
static bool in_win(Win b, int tx, int ty) {
	return tx >= b.tx && tx < b.tx + b.w + 2 && ty >= b.ty && ty < b.ty + b.h + 2;
}
/* a list's place on its page: the line (from the page's top) and the
 * column, a window one line high; the esper's line full width */
static Win list_box(const Ff6BattleView* v, int line, int col) {
	if (v->listCols == 1) return (Win) { 0, LIST_TY(line), 38, 1 };
	return (Win) { 20 * col, LIST_TY(line), 18, 1 };
}
/* the place (or FF6_ESPER) on a line of the page and column; -1 none */
static int list_at(const Ff6BattleView* v, int line, int col) {
	int l = v->listTop + line;
	if (l < 0 || l >= v->nLines) return -1;
	if (v->listEsper && l == 0) return FF6_ESPER;
	int i = (l - (v->listEsper ? 1 : 0)) * v->listCols + col;
	return col < v->listCols && i < v->nList ? i : -1;
}

void ff6_list_follow(Ff6BattleView* v, int* top, int* seenLine, int* seenMenu) {
	int lm = ff6_battle_page(v) == FF6_PAGE_LIST ? (v->menu.shown == FF6_MENU_ESPER ? FF6_MENU_MAGIC : v->menu.shown) : 0;
	if (lm != *seenMenu) *seenMenu = lm, *seenLine = -2, *top = 0;
	if (lm && v->listCursorLine != *seenLine) {
		*seenLine = v->listCursorLine;
		if (*seenLine >= 0 && *seenLine < *top) *top = *seenLine;
		else if (*seenLine >= *top + FF6_LIST_LINES) *top = *seenLine - FF6_LIST_LINES + 1;
	}
	if (*top > v->nLines - FF6_LIST_LINES) *top = v->nLines - FF6_LIST_LINES;
	if (*top < 0) *top = 0;
	v->listTop = *top;
}

int ff6_battle_hit(const Ff6BattleView* v, int x, int y, int* arg) {
	int tx = x / 8, ty = y / 8, page = ff6_battle_page(v);
	*arg = -1;
	if (page == FF6_PAGE_COMMANDS) {
		if (tx < 20 && ty < 8) return FF6_HIT_STATUS;
		for (int j = 0; j < 2 && !v->menu.control; ++j) {
			if (in_win((Win) { ROWDEF_TX(j), ROWDEF_TY, 6, ROWDEF_H }, tx, ty)) return j ? FF6_HIT_DEF : FF6_HIT_ROWCMD;
		}
		for (int k = 0; k < 4; ++k) {
			if (in_win(command_box(&v->menu, k), tx, ty)) return *arg = k, FF6_HIT_COMMAND;
		}
	} else if (page == FF6_PAGE_LIST) {
		for (int l = 0; l < FF6_LIST_LINES; ++l) {
			for (int c = 0; c < v->listCols; ++c) {
				int i = list_at(v, l, c);
				Win b = i == FF6_ESPER ? (Win) { 0, LIST_TY(l), 38, 1 } : list_box(v, l, c);
				if (i >= 0 && (i == FF6_ESPER || v->listId[i] != 0xFF) && in_win(b, tx, ty)) return *arg = i, FF6_HIT_ROW;
				if (i == FF6_ESPER) break;
			}
		}
		if (ty >= ROW_TY) {
			int j = tx / 8;
			if (j == 0 && v->listTop > 0) return FF6_HIT_UP;
			if (j == 1 && v->listTop + FF6_LIST_LINES < v->nLines) return FF6_HIT_DOWN;
			if (j == 4) return FF6_HIT_BACK;
		}
	} else if (page == FF6_PAGE_BLITZ) {
		for (int i = 0, k = 0; k < 8; ++k) {
			if (!(v->blitzKnown >> k & 1)) continue;
			if (tx >= BLITZ_TX(i) && tx < BLITZ_TX(i) + 20 && ty >= BLITZ_TY(i) && ty < BLITZ_TY(i) + 4) return *arg = k, FF6_HIT_ROW;
			++i;
		}
		if (tx >= BACK_TX && ty >= BACK_TY) return FF6_HIT_BACK;
	} else if (page == FF6_PAGE_BUSHIDO) {
		for (int k = 0; k < v->bushidoKnown; ++k) {
			if (tx >= LIST_TX(k) && tx < LIST_TX(k) + 20 && ty >= LIST2_TY(k) && ty < LIST2_TY(k) + 3) return *arg = k, FF6_HIT_ROW;
		}
		if (tx >= BACK_TX && ty >= BACK_TY) return FF6_HIT_BACK;
	} else if (page == FF6_PAGE_TARGET) {
		for (int i = 0; i < v->nEnemies; ++i) {
			if (tx >= GRID_TX(i) && tx < GRID_TX(i) + 20 && ty >= GRID_TY(i) && ty < GRID_TY(i) + 5) return *arg = v->enemy[i], FF6_HIT_ENEMY;
		}
		if (ty >= ROW_TY) {
			int j = tx / 8;
			if (j == 4) return target_all(&v->menu) && ty < ROW_TY + 3 ? FF6_HIT_ALL : FF6_HIT_BACK;
			if (j < 4 && v->f[j].here) return *arg = j, FF6_HIT_PARTY;
		}
	}
	return FF6_HIT_NONE;
}

static const char kAll[] = { (char) 0x80, (char) 0xA5, (char) 0xA5, 0 }; /* All */

/* FF6-2: the countdown as the game writes it on its enemy window's last
 * line (minutes with no leading zero, a colon, seconds), five places
 * ending at tx + 4 */
static void countdown(uint32_t* out, const Ff6Rom* rom, const Ff6BattleView* v, const Pals* p, int tx, int ty) {
	if (v->timer < 0) return;
	number(out, rom, (unsigned) (v->timer / 60), 2, false, tx, ty, p->white);
	text(out, rom, kColon, tx + 2, ty, p->white);
	number(out, rom, (unsigned) (v->timer % 60), 2, true, tx + 3, ty, p->white);
}

void ff6_battle_draw(const Ff6Rom* rom, const Ff6BattleView* v, uint32_t* out) {
	nHands = 0;
	canvasW = FF6_BATTLE_W, canvasH = FF6_BATTLE_H, winUp = 0, textUp = 0;
	for (int i = 0; i < canvasW * canvasH; ++i) out[i] = 0xFF000000u;
	if (!rom) return;
	Pals p;
	battle_pals(rom, v, &p);
	int page = ff6_battle_page(v);
	const Ff6Battle* m = &v->menu;
	if (page == FF6_PAGE_GAME) return; /* (the game's own windows are shown instead) */
	if (page == FF6_PAGE_WAIT) {
		/* the party, two by two; the enemies below, two across */
		add_win(0, 0, 38, 13);
		add_win(0, 15, 38, 13);
		draw_wins(rom, v->style, v->winPal, out);
		for (int s = 0; s < 4; ++s) {
			if (v->f[s].here) fighter(out, rom, v, &p, s, 1 + 19 * (s % 2), 1 + 6 * (s / 2));
		}
		for (int i = 0; i < v->nEnemies; ++i) {
			char name[11];
			ff6_enemy_name(rom, m, v->enemy[i], name);
			text(out, rom, name, 3 + 19 * (i % 2), 17 + 3 * (i / 2), p.white);
		}
		countdown(out, rom, v, &p, 32, 26);
		return;
	}
	/* whose turn it is, top left */
	add_win(0, 0, 18, 6);
	if (page == FF6_PAGE_COMMANDS) {
		add_win(20, 0, 18, 6); /* the enemies, to read */
		for (int k = 0; k < 4; ++k) {
			Win b = command_box(m, k);
			add_win(b.tx, b.ty, b.w, b.h);
		}
		if (!m->control) {
			add_win(ROWDEF_TX(0), ROWDEF_TY, 6, ROWDEF_H); /* Row, Def. (the pad's Left and Right; L, R) */
			add_win(ROWDEF_TX(1), ROWDEF_TY, 6, ROWDEF_H);
		}
	} else if (page == FF6_PAGE_BLITZ || page == FF6_PAGE_BUSHIDO) {
		add_win(20, 0, 18, 6);
		for (int i = 0; i < 8; ++i) {
			if (page == FF6_PAGE_BLITZ) add_win(BLITZ_TX(i), BLITZ_TY(i), 18, 2);
			else add_win(LIST_TX(i), LIST2_TY(i), 18, 1);
		}
		add_win(BACK_TX, BACK_TY, 6, 4);
	} else if (page == FF6_PAGE_LIST) {
		add_win(20, 0, 18, 6);
		/* a window for each place that holds something (the gaps empty) */
		for (int l = 0; l < FF6_LIST_LINES; ++l) {
			for (int c = 0; c < v->listCols; ++c) {
				int i = list_at(v, l, c);
				if (i == FF6_ESPER) {
					add_win(0, LIST_TY(l), 38, 1);
					break;
				}
				Win b = list_box(v, l, c);
				if (i >= 0 && v->listId[i] != 0xFF) add_win(b.tx, b.ty, b.w, b.h);
			}
		}
		add_win(ROW_TX(0), ROW_TY, 6, 5);
		add_win(ROW_TX(1), ROW_TY, 6, 5);
		add_win(ROW_TX(2), ROW_TY, 14, 5);
		add_win(ROW_TX(4), ROW_TY, 6, 5);
	} else {
		add_win(20, 0, 18, 6);
		for (int i = 0; i < 6; ++i) add_win(GRID_TX(i), GRID_TY(i), 18, 3);
		for (int j = 0; j < 4; ++j) add_win(ROW_TX(j), ROW_TY, 6, 5);
		/* Back; above it All, for an action the game lets be put on everyone */
		if (target_all(m)) add_win(ROW_TX(4), ROW_TY, 6, 1), add_win(ROW_TX(4), ROW_TY + 3, 6, 2);
		else add_win(ROW_TX(4), ROW_TY, 6, 5);
	}
	draw_wins(rom, v->style, v->winPal, out);
	if (v->f[m->slot].here) fighter(out, rom, v, &p, m->slot, 1, 1);
	countdown(out, rom, v, &p, 32, 4); /* (the top right window's last line, on every page) */
	if (page == FF6_PAGE_COMMANDS) {
		/* the commands (ROM D8/CEA0: 7 letters each), a button each, greyed
		 * ones grey; the game's hand on the one its cursor is on */
		for (int k = 0; k < 4; ++k) {
			Win b = command_box(m, k);
			int ty = b.ty + 1 + (b.h - 1) / 2; /* (the middle line) */
			if (m->cmd[k] >= 0) {
				char name[11];
				if (m->control) attack_name(rom, m->cmd[k], name); /* (a controlled monster's attacks) */
				else name_of(rom, 0xD8CEA0, 7, m->cmd[k], name);
				text(out, rom, name, b.tx + 3, ty, m->disabled[k] ? p.grey : p.white);
			}
			if (m->shown == FF6_MENU_COMMANDS && m->cursor == k) hand(out, rom, (b.tx + 1) * 8, ty * 8 - 4);
		}
		if (!m->control) {
			/* Row and Def. (the command names 14, 15); the hand on the one
			 * the pad has opened (the game's states 24, 27) */
			for (int j = 0; j < 2; ++j) {
				char name[8];
				int ty = ROWDEF_TY + 1 + (ROWDEF_H - 1) / 2;
				name_of(rom, 0xD8CEA0, 7, 0x14 + j, name);
				text(out, rom, name, ROWDEF_TX(j) + 3, ty, p.white);
				if (m->shown == (j ? FF6_MENU_DEF : FF6_MENU_ROW)) hand(out, rom, (ROWDEF_TX(j) + 1) * 8, ty * 8 - 4);
			}
		}
		for (int i = 0; i < v->nEnemies; ++i) {
			char name[11];
			ff6_enemy_name(rom, m, v->enemy[i], name);
			text(out, rom, name, 22, 1 + i, p.white);
		}
		return;
	}
	if (page == FF6_PAGE_BLITZ || page == FF6_PAGE_BUSHIDO) {
		if (m->cmd[m->cursor & 3] >= 0) {
			char name[8];
			name_of(rom, 0xD8CEA0, 7, m->cmd[m->cursor & 3], name);
			text(out, rom, name, 22, page == FF6_PAGE_BUSHIDO ? 1 : 2, p.white); /* (SwdTech: room for its numbers) */
		}
		if (page == FF6_PAGE_BLITZ) {
			/* the Blitzes Sabin knows: the name (attacks from 5D), the code in
			 * the font's letters and arrows (up D4, right D5, down-left D6,
			 * turned for the others) */
			for (int i = 0, k = 0; k < 8; ++k) {
				if (!(v->blitzKnown >> k & 1)) continue;
				char name[11];
				name_of(rom, 0xE6F7B9, 10, 0x5D - 0x51 + k, name);
				text(out, rom, name, BLITZ_TX(i) + 2, BLITZ_TY(i) + 1, k == v->blitzWant ? p.yellow : p.white);
				uint8_t code[11];
				int n = blitz_code(rom, k, code);
				for (int j = 0; j < n - 1 && j < 10; ++j) { /* (the last, A, left out) */
					int c = code[j], x = BLITZ_TX(i) + 3 + j, y = BLITZ_TY(i) + 2;
					static const char letters[7] = { 0, 'A', 'B', 'X', 'Y', 'L', 'R' };
					if (c >= 1 && c <= 6) glyph(out, rom, 0x80 + letters[c] - 'A', x, y, p.teal);
					else if (c == 8 || c == 12) glyph_flip(out, rom, 0xD4, x, y, p.teal, false, c == 8);
					else if (c == 10 || c == 14) glyph_flip(out, rom, 0xD5, x, y, p.teal, c == 14, false);
					else if (c == 7 || c == 9 || c == 11 || c == 13) glyph_flip(out, rom, 0xD6, x, y, p.teal, c == 9 || c == 11, c == 11 || c == 13);
				}
				++i;
			}
		} else {
			/* the game's own line of numbers (1 to as many as Cyan knows, the
			 * one the bar has reached yellow, as the game's window) over the
			 * bar as the game's gauge (its pieces, two tiles a level), the
			 * techniques (CF/3C40: 12 letters) numbered; the hand on the one
			 * tapped, yellow till the bar comes to it. Nothing moves over the
			 * buttons (the owner, Dec 9, 2026: a hand stepping along them with
			 * the bar read as a cursor) */
			int full = v->bushidoKnown * 32, level = v->bushidoBar >> 5;
			for (int k = 0; k < v->bushidoKnown; ++k) glyph(out, rom, CH_0 + 1 + k, 21 + 2 * k, 3, k == level ? p.yellow : p.white);
			long_gauge(out, rom, &p, full ? (v->bushidoBar & 0xFF) * 128 / full : 0, 21, 4, 2 * v->bushidoKnown);
			for (int k = 0; k < v->bushidoKnown; ++k) {
				char name[13];
				const uint32_t* pal = k == v->bushidoWant ? p.yellow : p.white;
				name_of(rom, 0xCF3C40, 12, k, name);
				glyph(out, rom, CH_0 + 1 + k, LIST_TX(k) + 2, LIST2_TY(k) + 1, pal);
				text(out, rom, name, LIST_TX(k) + 4, LIST2_TY(k) + 1, pal);
				if (k == v->bushidoWant) hand(out, rom, LIST_TX(k) * 8, (LIST2_TY(k) + 1) * 8 - 4);
			}
		}
		text(out, rom, kBack, BACK_TX + 2, BACK_TY + 3, p.white);
		return;
	}
	if (page == FF6_PAGE_LIST) {
		/* the list: the command, the row the game's cursor is on; a button
		 * a row (the game's icon and name, the MP cost or how many; greyed
		 * ones grey), the game's hand on its cursor's; the page's arrows,
		 * which page, Back */
		if (m->cmd[m->cursor & 3] >= 0) {
			char name[8];
			name_of(rom, 0xD8CEA0, 7, m->cmd[m->cursor & 3], name);
			text(out, rom, name, 22, 2, p.white);
		}
		int lm = m->shown == FF6_MENU_ESPER ? FF6_MENU_MAGIC : m->shown;
		char name[14];
		if (v->listCursor == FF6_ESPER) list_name(rom, lm, true, v->esperId, name), text(out, rom, name, 22, 4, p.yellow);
		else if (v->listCursor >= 0 && v->listId[v->listCursor] != 0xFF) list_name(rom, lm, false, v->listId[v->listCursor], name), text(out, rom, name, 22, 4, p.yellow);
		for (int l = 0; l < FF6_LIST_LINES; ++l) {
			for (int c = 0; c < v->listCols; ++c) {
				int i = list_at(v, l, c);
				if (i < 0) continue;
				bool esper = i == FF6_ESPER;
				Win b = esper ? (Win) { 0, LIST_TY(l), 38, 1 } : list_box(v, l, c);
				if (!esper && v->listId[i] != 0xFF) {
					bool off = esper ? v->esperOff : v->listOff[i];
					const uint32_t* pal = off ? p.grey : p.white;
					list_name(rom, lm, false, v->listId[i], name);
					text(out, rom, name, b.tx + 2, b.ty + 1, pal);
					if (v->listShowVal) number(out, rom, v->listVal[i], 2, false, b.tx + b.w - 2, b.ty + 1, pal);
				} else if (esper) {
					const uint32_t* pal = v->esperOff ? p.grey : p.white;
					list_name(rom, lm, true, v->esperId, name);
					text(out, rom, name, b.tx + 2, b.ty + 1, pal);
					number(out, rom, v->esperVal, 2, false, b.tx + b.w - 2, b.ty + 1, pal);
				}
				/* (the hand on an empty place too: the game's cursor stops there) */
				if (i == v->listCursor) hand(out, rom, b.tx * 8, (b.ty + 1) * 8 - 4);
				/* an item picked up to be moved (the pad's A on it: a second A on
				 * it uses it, on another swaps the two): the game's second hand
				 * stays on it, 3 pixels to the right of where the cursor's would be */
				if (lm == FF6_MENU_ITEM && m->itemHeld && i == m->itemHeldAt && i != v->listCursor) hand(out, rom, b.tx * 8 + 3, (b.ty + 1) * 8 - 4);
				if (esper) break;
			}
		}
		/* the arrows: the font's up arrow (D4), drawn upside down for down;
		 * which page (the one most of the lines shown are on) */
		glyph(out, rom, v->listTop > 0 ? 0xD4 : CH_BLANK, ROW_TX(0) + 3, ROW_TY + 4, p.white);
		if (v->listTop + FF6_LIST_LINES < v->nLines) glyph_flipped(out, rom, 0xD4, ROW_TX(1) + 3, ROW_TY + 4, p.white);
		int pages = (v->nLines + FF6_LIST_LINES - 1) / FF6_LIST_LINES;
		if (pages > 1) {
			int dg = pages > 9 ? 2 : 1, page = (v->listTop + FF6_LIST_LINES / 2) / FF6_LIST_LINES + 1;
			if (v->listTop + FF6_LIST_LINES >= v->nLines) page = pages;
			number(out, rom, (unsigned) page, dg, false, ROW_TX(2) + 7 - dg, ROW_TY + 4, p.white);
			text(out, rom, kSlash, ROW_TX(2) + 7, ROW_TY + 4, p.white);
			number(out, rom, (unsigned) pages, dg, false, ROW_TX(2) + 8, ROW_TY + 4, p.white);
		}
		text(out, rom, kBack, ROW_TX(4) + 2, ROW_TY + 4, p.white);
		return;
	}
	/* choosing a target: the command and the target the cursor is on, the
	 * enemies' buttons (every one alive, top to bottom as they stand; the
	 * hand on those the cursor covers), the party's, Back */
	if (m->cursor >= 0 && m->cmd[m->cursor & 3] >= 0) {
		char name[14];
		ff6_action_name(rom, m, name);
		text(out, rom, name, 22, 2, p.white);
	}
	int covered = 0, at = -1;
	for (int i = 0; i < 6; ++i) covered += m->monTarget >> i & 1, at = m->monTarget >> i & 1 ? i : at;
	for (int s = 0; s < 4; ++s) covered += m->partyTarget >> s & 1, at = m->partyTarget >> s & 1 ? 8 + s : at;
	if (covered == 1 && at < 8) {
		char name[11];
		ff6_enemy_name(rom, m, at, name);
		text(out, rom, name, 22, 4, p.yellow);
	} else if (covered == 1 && v->f[at - 8].here) {
		text(out, rom, v->f[at - 8].name, 22, 4, p.yellow);
		/* their first status, as the game's own status window shows it
		 * (C2/ADE1: 10 letters a status) */
		if (v->f[at - 8].status >= 0) {
			char st[11];
			name_of(rom, 0xC2ADE1, 10, v->f[at - 8].status, st);
			text(out, rom, st, 22, 5, p.teal);
		}
	}
	/* All (yellow while the cursor is on more than one) */
	if (target_all(m)) text(out, rom, kAll, ROW_TX(4) + 2, ROW_TY + 1, target_spread(m) ? p.yellow : p.white);
	for (int i = 0; i < v->nEnemies; ++i) {
		char name[11];
		ff6_enemy_name(rom, m, v->enemy[i], name);
		text(out, rom, name, GRID_TX(i) + 5, GRID_TY(i) + 2, p.white);
		if (m->monTarget >> v->enemy[i] & 1) hand(out, rom, (GRID_TX(i) + 2) * 8, (GRID_TY(i) + 2) * 8 - 4);
	}
	for (int s = 0; s < 4; ++s) {
		if (!v->f[s].here) continue;
		text(out, rom, v->f[s].name, ROW_TX(s) + 1, ROW_TY + 4, s == m->slot ? p.yellow : p.white);
		if (m->partyTarget >> s & 1) hand(out, rom, ROW_TX(s) * 8 + 24, (ROW_TY + 2) * 8 - 4);
	}
	text(out, rom, kBack, ROW_TX(4) + 2, ROW_TY + 4, p.white);
}

/* FF6-2: the party on the game screen, in the strip where the game's
 * battle windows were: a line each, name, HP, MP, the time gauge */
void ff6_strip_draw(const Ff6Rom* rom, const Ff6BattleView* v, uint32_t* out) {
	canvasW = FF6_STRIP_W, canvasH = FF6_STRIP_H, winUp = 0, textUp = 0;
	for (int i = 0; i < canvasW * canvasH; ++i) out[i] = 0xFF000000u;
	if (!rom) return;
	Pals p;
	battle_pals(rom, v, &p);
	add_win(0, 0, 30, 6);
	draw_wins(rom, v->style, v->winPal, out);
	for (int r = 0; r < 4; ++r) {
		/* (the game's own lines, in its order) */
		int s = v->line[r];
		if (s < 0) continue;
		const Ff6Fighter* f = &v->f[s];
		/* (rows 12 pixels apart: tile row 1 and a shift up) */
		int y = 8 + 12 * r, ty = (y + 7) / 8;
		textUp = ty * 8 - y;
		bool turn = v->menu.open && v->menu.slot == s;
		text(out, rom, f->name, 1, ty, turn ? p.yellow : p.white);
		number(out, rom, (unsigned) f->hp, 4, false, 8, ty, p.white);
		text(out, rom, kSlash, 12, ty, p.white);
		number(out, rom, (unsigned) f->hpMax, 4, false, 13, ty, p.white);
		if (f->mpMax > 0) {
			number(out, rom, (unsigned) f->mp, 3, false, 18, ty, p.teal);
			text(out, rom, kSlash, 21, ty, p.teal);
			number(out, rom, (unsigned) f->mpMax, 3, false, 22, ty, p.teal);
		}
		if (v->gauge) gauge(out, rom, &p, f->atb, 25, ty);
	}
	textUp = 0;
}

/* ---- FF6-2, FF6-3: a battle's page through a play session (see ff6.h) */

void ff6_play_reset(Ff6Play* p) {
	memset(p, 0, sizeof(*p));
	p->listSeen = -2;
	p->blitzWant = p->bushidoWant = -1;
	p->look.x = p->look.y = p->look.lx = p->look.ly = -1;
	for (int k = 0; k < 4; ++k) p->look.cx[k] = p->look.cy[k] = -1;
}

void ff6_play_idle(Ff6Play* p) {
	p->valid = false;
	p->view.menu.open = false;
	p->offFrames = p->heldFrames = p->pastSaid = 0;
	p->waitKey = p->keySeen = false, p->keyFrames = 0;
	p->look.covered = p->look.seen = false, p->look.seenRun = p->look.unseenRun = 0;
}

bool ff6_play_busy(const Ff6Play* p) {
	return p->stepAt < p->nSteps || p->keyFrames > 0;
}

bool ff6_play_tick(Ff6Play* p, Emu* e, const Ff6Rom* rom, uint32_t* px) {
	ff6_battle_view(e, &p->view);
	const Ff6Battle* bat = &p->view.menu;
	/* FF6-3: the game waiting for a button on its words: its large text's
	 * wait mark (DlgTextCmd_07) counts $E9F5 up a frame at a time till A */
	int kc = emu_read8(e, 0x7EE9F5);
	p->waitKey = p->keySeen && kc != p->keyCount;
	p->keyCount = kc, p->keySeen = true;
	if (!bat->open || bat->menu != FF6_MENU_BUSHIDO) p->bushidoWant = -1;
	/* the list page's first line (ff6_list_follow) */
	ff6_list_follow(&p->view, &p->listTop, &p->listSeen, &p->listMenu);
	p->view.blitzWant = ff6_play_busy(p) && bat->shown == FF6_MENU_BLITZ ? p->blitzWant : -1;
	p->view.bushidoWant = p->bushidoWant;
	if (!rom || !px || !p->view.ready) {
		p->valid = false;
		return false;
	}
	/* for the log (a tester's report): a menu state past the game's table,
	 * or one the page only waits through held for three seconds */
	if (bat->open && bat->menu > 0x41 && p->pastSaid != bat->menu) {
		fprintf(stderr, "ff6: the battle menu is in a state past the game's table: %02X %02X (formation %04X, slot %d)\n", bat->menu, bat->next, p->view.formation, bat->slot);
		p->pastSaid = bat->menu;
	}
	if (bat->open && !bat->closing && bat->shown == FF6_SHOWN_HOLD) {
		if (++p->heldFrames == 180)
			fprintf(stderr, "ff6: the battle menu has stood at %02X %02X for three seconds, a state the page only waits through (formation %04X, slot %d)\n", bat->menu, bat->next,
			        p->view.formation, bat->slot);
	} else {
		p->heldFrames = 0;
	}
	/* the page stays as it is while the game's menu only passes through
	 * states (a window opening or closing) and while it closes (an action
	 * chosen: the game goes back through its windows on the way out) */
	bool hold = p->valid && bat->open && (bat->closing || bat->shown == FF6_SHOWN_HOLD);
	/* the waiting page only once nobody's turn has been up for 20 frames
	 * (between turns the menu closes for a few), the last page kept till
	 * then */
	p->waitFrames = !bat->open ? p->waitFrames + 1 : 0;
	if (p->waitFrames && p->waitFrames < 20 && p->valid && ff6_battle_page(&p->drawn) != FF6_PAGE_WAIT) hold = true;
	if (!hold && (!p->valid || memcmp(&p->view, &p->drawn, sizeof(p->view)))) {
		ff6_battle_draw(rom, &p->view, px);
		p->drawn = p->view, p->valid = true;
		return true;
	}
	return false;
}

/* ---- FF6-2: the cover, by recognition (see ff6.h's Ff6Look) */

/* the luminance of the picture's pixel (x, y), 0 to 255 */
static int lum_at(const uint32_t* fb, int w, int kx, int ky, int x, int y) {
	uint32_t c = fb[(size_t) (y * ky) * (size_t) w + (size_t) (x * kx)];
	return (int) ((c & 255) * 2 + (c >> 8 & 255) * 5 + (c >> 16 & 255)) >> 3;
}

/* is this glyph (a text code of the fixed-width font) drawn with its top
 * left at (x, y)? Its lit pixels (the font's colour 3) all brighter, by a
 * margin, than every other one of its cell (clear, or its shadow, which
 * the game draws dark: a W has only three clear pixels). Glyphs with too
 * few of either can't say: `weak` */
#define LOOK_MARGIN 12
/* (each glyph's lit and other pixels as bits, row by row, made once a ROM) */
static uint64_t litBits[256], restBits[256];
static const Ff6Rom* bitsRom;
static void glyph_bits(const Ff6Rom* rom) {
	for (int code = 0; code < 256; ++code) {
		const uint8_t* t = at(rom, 0xC47FC0 + (uint32_t) code * 16);
		uint64_t lit = 0, rest = 0;
		for (int i = 0; i < 64; ++i) {
			if (pix(t, 2, i & 7, i >> 3) == 3) lit |= 1ull << i;
			else rest |= 1ull << i;
		}
		litBits[code] = lit, restBits[code] = rest;
	}
	bitsRom = rom;
}

static bool glyph_seen(const Ff6Rom* rom, const uint32_t* fb, int w, int kx, int ky, int code, int x, int y, bool* weak) {
	if (bitsRom != rom) glyph_bits(rom);
	uint64_t lit = litBits[code & 255], rest = restBits[code & 255];
	*weak = __builtin_popcountll(lit) < 6 || __builtin_popcountll(rest) < 6;
	if (*weak) return true;
	/* (the first lit pixel against the first other one: most places end here) */
	int l0 = __builtin_ctzll(lit), r0 = __builtin_ctzll(rest);
	if (lum_at(fb, w, kx, ky, x + (l0 & 7), y + (l0 >> 3)) <= lum_at(fb, w, kx, ky, x + (r0 & 7), y + (r0 >> 3)) + LOOK_MARGIN) return false;
	int min = 255;
	for (uint64_t m = lit; m; m &= m - 1) {
		int i = __builtin_ctzll(m), l = lum_at(fb, w, kx, ky, x + (i & 7), y + (i >> 3));
		if (l < min) min = l;
	}
	for (uint64_t m = rest; m; m &= m - 1) {
		int i = __builtin_ctzll(m);
		if (lum_at(fb, w, kx, ky, x + (i & 7), y + (i >> 3)) + LOOK_MARGIN >= min) return false;
	}
	return true;
}

/* a text (the game's codes, n of them) at (x, y): every glyph that can say
 * is there; how many could say (0: the text says nothing) */
static int text_seen(const Ff6Rom* rom, const uint32_t* fb, int w, int kx, int ky, const char* s, int n, int x, int y) {
	int strong = 0;
	if (x < 0 || y < 0 || x + 8 * n > 256) return 0;
	for (int k = 0; k < n; ++k) {
		int code = (uint8_t) s[k];
		if (code == CH_BLANK || code < 0x80) continue; /* (blank; icons aren't the font's) */
		bool weak;
		if (!glyph_seen(rom, fb, w, kx, ky, code, x + 8 * k, y, &weak)) return 0;
		if (!weak) ++strong;
	}
	return strong;
}

/* the rows of the game's picture where its battle windows' text can be */
#define LOOK_Y0 FF6_STRIP_Y0
#define LOOK_Y1 (FF6_STRIP_Y1 + 2)

/* a text looked for all over the strip: first where it was (*x, *y), then
 * everywhere; where it is, in *x, *y; min: the glyphs that must say so */
static bool text_find(const Ff6Rom* rom, const uint32_t* fb, int w, int kx, int ky, const char* s, int n, int min, int* x, int* y, long* searches) {
	if (*x >= 0 && text_seen(rom, fb, w, kx, ky, s, n, *x, *y) >= min) return true;
	++*searches;
	for (int yy = LOOK_Y0; yy + 8 <= LOOK_Y1; ++yy) {
		for (int xx = 0; xx + 8 * n <= 256; ++xx) {
			if (text_seen(rom, fb, w, kx, ky, s, n, xx, yy) >= min) {
				*x = xx, *y = yy;
				return true;
			}
		}
	}
	return false;
}

/* how many glyphs of a text can be looked for at all (letters, digits) */
static int text_weight(const char* s, int n) {
	int k = 0;
	for (int i = 0; i < n; ++i) k += (uint8_t) s[i] != CH_BLANK && (uint8_t) s[i] >= 0x80;
	return k;
}

bool ff6_look(const Ff6Rom* rom, const Ff6BattleView* v, const uint32_t* fb, int w, int h, Ff6Look* look) {
	look->seen = look->blank = false, look->what = FF6_SEEN_NONE;
	++look->looks;
	if (!rom || !fb || w < 256 || h < 224 || !v->ready) return false;
	int kx = w / 256, ky = h >= 448 ? 2 : 1;
	/* the party window: the first of its lines whose name can be looked
	 * for, anywhere in the strip; the other lines' names under it, 12
	 * apart (the game's own lines: its $64D6) */
	int first = -1, total = 0;
	for (int r = 0; r < 4; ++r) {
		if (v->line[r] < 0) continue;
		int wgt = text_weight(v->f[v->line[r]].name, 6);
		total += wgt;
		if (first < 0 && wgt >= 2) first = r;
	}
	if (first >= 0 && total >= 3 && text_find(rom, fb, w, kx, ky, v->f[v->line[first]].name, 6, 2, &look->x, &look->y, &look->searches)) {
		bool all = true;
		for (int r = 0; r < 4 && all; ++r) {
			if (v->line[r] < 0 || r == first || !text_weight(v->f[v->line[r]].name, 6)) continue;
			int y = look->y + 12 * (r - first);
			if (y + 8 > h / ky) y = -1;
			all = y >= 0 && text_seen(rom, fb, w, kx, ky, v->f[v->line[r]].name, 6, look->x, y) >= 1;
		}
		if (all) {
			look->seen = true, look->what = FF6_SEEN_PARTY;
			return true;
		}
	}
	/* the command window of whose turn it is: every command's name (with
	 * the Short command set the game's cross of commands lies over the
	 * party's names, and stays up while a target is chosen and the menu
	 * closes) */
	int page = ff6_battle_page(v);
	if (v->menu.open) {
		const Ff6Battle* m = &v->menu;
		int strong = 0;
		bool all = true;
		for (int k = 0; k < 4 && all; ++k) {
			if (m->cmd[k] < 0) continue;
			char name[16];
			if (m->control) attack_name(rom, m->cmd[k], name);
			else name_of(rom, 0xD8CEA0, 7, m->cmd[k], name);
			int n = (int) strlen(name), wgt = text_weight(name, n);
			if (!wgt) continue;
			int min = wgt < 3 ? wgt : 3;
			all = text_find(rom, fb, w, kx, ky, name, n, min > 2 ? 2 : min, &look->cx[k], &look->cy[k], &look->searches);
			if (all) strong += text_seen(rom, fb, w, kx, ky, name, n, look->cx[k], look->cy[k]);
		}
		if (all && strong >= 3) {
			look->seen = true, look->what = FF6_SEEN_COMMANDS;
			return true;
		}
	}
	/* choosing a target for what a list gave: the game may leave the list
	 * up (a spell for an enemy): the row found there last, still in place */
	if (!v->menu.open || v->menu.slot != look->rowSlot || (page != FF6_PAGE_LIST && page != FF6_PAGE_TARGET)) look->row[0] = 0;
	if (page == FF6_PAGE_TARGET && look->row[0] && text_seen(rom, fb, w, kx, ky, look->row, (int) strlen(look->row), look->lx, look->ly) >= 3) {
		look->seen = true, look->what = FF6_SEEN_LIST;
		return true;
	}
	/* (nobody on the party window's lines, and no list: nothing to look for.
	 * The battles the game plays the characters in name none) */
	if (first < 0 && total == 0 && page != FF6_PAGE_LIST) look->blank = true;
	/* a list the page shows: a row's name near the game's cursor (its
	 * window holds four lines), or the esper's with its window open */
	if (page != FF6_PAGE_LIST) return false;
	char name[16];
	int menu = v->menu.shown, tried = 0;
	if (v->listCursor == FF6_ESPER) {
		++tried;
		list_name(rom, menu, true, v->esperId, name);
		int x = -1, y = -1;
		if (text_weight(name, 8) >= 3 && text_find(rom, fb, w, kx, ky, name, 8, 3, &x, &y, &look->searches)) look->seen = true, look->lx = x, look->ly = y;
	} else {
		int line = v->listCursorLine < 0 ? 0 : v->listCursorLine - (v->listEsper ? 1 : 0), cols = v->listCols > 0 ? v->listCols : 1;
		for (int d = 0; d < 7 && !look->seen; ++d) {
			int l = line + (d + 1) / 2 * (d % 2 ? 1 : -1); /* (the cursor's line first, then those round it) */
			for (int c = 0; c < cols && !look->seen; ++c) {
				int i = l * cols + c;
				if (l < 0 || i >= v->nList || v->listId[i] == 0xFF) continue;
				list_name(rom, menu, false, v->listId[i], name);
				int n = (int) strlen(name), x = -1, y = -1;
				if (text_weight(name, n) < 3) continue;
				++tried;
				if (text_find(rom, fb, w, kx, ky, name, n, 3, &x, &y, &look->searches)) look->seen = true, look->lx = x, look->ly = y;
			}
		}
	}
	/* Magic's and Lore's lists with no name to find (an esper and no spell
	 * yet: every place empty): their MP window's "Needed" */
	if (!look->seen && (menu == FF6_MENU_MAGIC || menu == FF6_MENU_ESPER || menu == FF6_MENU_LORE)) {
		static const char kNeeded[] = { (char) 0x8D, (char) 0x9E, (char) 0x9E, (char) 0x9D, (char) 0x9E, (char) 0x9D, 0 };
		int x = -1, y = -1;
		++tried;
		snprintf(name, sizeof name, "%s", kNeeded);
		if (text_find(rom, fb, w, kx, ky, name, 6, 3, &x, &y, &look->searches)) look->seen = true, look->lx = x, look->ly = y;
	}
	/* the row found last, still where it was: after a tap that went to a
	 * row outside the game's window (FF6-3 writes the list's scroll) the
	 * game's window shows the rows from before till it scrolls itself; it
	 * is still the game's list under the cover */
	if (!look->seen && look->row[0] && text_seen(rom, fb, w, kx, ky, look->row, (int) strlen(look->row), look->lx, look->ly) >= 3) {
		look->seen = true, look->what = FF6_SEEN_LIST;
		return true;
	}
	look->blank = !tried;
	if (look->seen) {
		look->what = FF6_SEEN_LIST;
		snprintf(look->row, sizeof look->row, "%s", name);
		look->rowSlot = v->menu.slot;
	}
	return look->seen;
}

static void play_look(Ff6Play* p, const Ff6Rom* rom, const uint32_t* fb, int w, int h);
static void cover_log(Ff6Play* p);
void ff6_play_look(Ff6Play* p, const Ff6Rom* rom, const uint32_t* fb, int w, int h) {
	play_look(p, rom, fb, w, h);
	cover_log(p);
}

static void play_look(Ff6Play* p, const Ff6Rom* rom, const uint32_t* fb, int w, int h) {
	Ff6Look* l = &p->look;
	if (!p->valid) {
		/* (as a battle starts: nothing covered, and nothing known yet) */
		long looks = l->looks, searches = l->searches;
		memset(l, 0, sizeof(*l));
		l->x = l->y = l->lx = l->ly = -1, l->looks = looks, l->searches = searches;
		for (int k = 0; k < 4; ++k) l->cx[k] = l->cy[k] = -1;
		return;
	}
	if (!ff6_play_drawn(p)) {
		/* (the page is the strip of the game's picture, moved over: nothing
		 * to recognize and nothing hidden; the cover stays, and is still on
		 * when a drawn page is back) */
		l->seen = l->blank = false, l->what = FF6_SEEN_NONE, l->covered = true, l->seenRun = l->unseenRun = 0;
		return;
	}
	/* (nothing looked for while the dialogue window is up, the cover off
	 * whatever is seen; once the cover is off, the whole strip is searched
	 * every fourth frame only: what's found is then looked at every frame) */
	bool skip = p->view.dialogue || (!l->covered && l->unseenRun >= FF6_COVER_OFF && !l->seenRun && l->unseenRun % 4);
	if (skip) l->seen = false, l->what = FF6_SEEN_NONE; /* (blank as the last look said) */
	if (!skip && ff6_look(rom, &p->view, fb, w, h, l)) {
		l->unseenRun = 0;
		if (++l->seenRun >= FF6_COVER_ON) l->covered = true;
	} else {
		l->seenRun = 0;
		if (++l->unseenRun >= FF6_COVER_OFF) l->covered = false;
	}
}

bool ff6_play_cover(const Ff6Play* p) {
	if (!p->valid || p->view.dialogue) return false;
	return p->look.covered || !ff6_play_drawn(p);
}

/* the log's line (FF6-2): the list off the game screen for a second in a
 * battle that's under way (once each time) */
static void cover_log(Ff6Play* p) {
	if (!p->valid || ff6_play_cover(p)) {
		p->offFrames = 0;
		return;
	}
	if (++p->offFrames != 60) return;
	const Ff6Battle* m = &p->view.menu;
	fprintf(stderr, "ff6: the party's list has been off the game screen for a second: formation %04X, menu %02X %02X open %d closing %d, dialogue %d, the party window's lines %d %d %d %d\n",
	        p->view.formation, m->menu, m->next, m->open, m->closing, p->view.dialogue, p->view.line[0], p->view.line[1], p->view.line[2], p->view.line[3]);
}

bool ff6_play_slot_waits(const Ff6Play* p) {
	const Ff6Battle* m = &p->view.menu;
	return p->valid && m->open && !m->closing && m->menu == FF6_MENU_SLOT && m->slotStopped && !ff6_play_busy(p);
}

void ff6_slot_hint_draw(const Ff6Rom* rom, const Ff6BattleView* v, uint32_t* out) {
	/* (the game's text codes: "Tap or", "press A") */
	static const char k1[] = { (char) 0x93, (char) 0x9A, (char) 0xA9, (char) CH_BLANK, (char) 0xA8, (char) 0xAB, 0 };
	static const char k2[] = { (char) 0xA9, (char) 0xAB, (char) 0x9E, (char) 0xAC, (char) 0xAC, (char) CH_BLANK, (char) 0x80, 0 };
	canvasW = FF6_HINT_W, canvasH = FF6_HINT_H, winUp = 0, textUp = 0;
	memset(out, 0, sizeof(uint32_t) * FF6_HINT_W * FF6_HINT_H);
	if (!rom) return;
	Pals p;
	battle_pals(rom, v, &p);
	text(out, rom, k1, 0, 0, p.white);
	textUp = 4; /* (the second line 12 pixels down, as the party's lines are apart) */
	text(out, rom, k2, 0, 2, p.white);
	textUp = 0;
}

bool ff6_play_drawn(const Ff6Play* p) {
	return p->valid && ff6_battle_page(&p->drawn) != FF6_PAGE_GAME;
}

/* a tap's presses, added one at a time */
static Ff6Step* add_step(Ff6Play* p, uint32_t keys, int need) {
	if (p->nSteps >= FF6_STEPS) return &p->steps[FF6_STEPS - 1];
	Ff6Step* s = &p->steps[p->nSteps++];
	memset(s, 0, sizeof(*s));
	s->keys = keys, s->need = need, s->target = -1;
	return s;
}

static void drop_steps(Ff6Play* p, const char* why) {
	if (why && ff6_play_busy(p)) fprintf(stderr, "ff6: %s: dropped at press %d of %d, %s\n", p->stepWhat, p->stepAt + 1, p->nSteps, why), ++p->dropped;
	p->nSteps = p->stepAt = p->stepFrame = p->stepWaited = 0;
}

int ff6_play_tap(Ff6Play* p, Emu* e, const Ff6Rom* rom, int x, int y, int* argOut) {
	(void) e;
	const Ff6Battle* now = &p->view.menu;
	const Ff6BattleView* d = &p->drawn;
	int arg = -1;
	if (argOut) *argOut = -1;
	if (ff6_play_busy(p)) return FF6_HIT_NONE; /* (the last tap's presses still playing) */
	if (p->waitKey) {
		/* the game waits for a button on its words: the tap is A, wherever it is */
		p->nSteps = p->stepAt = p->stepFrame = p->stepWaited = 0;
		p->keyFrames = FF6_KEY_FRAMES;
		fprintf(stderr, "ff6: the game waits for a button on its words: A\n");
		return FF6_HIT_KEY;
	}
	if (!p->valid) return FF6_HIT_NONE;
	/* the game must be in, or coming to, the menu the page shows, and it
	 * the same character's: not closing, not between two menus */
	int S = d->menu.shown;
	bool live = now->open && !now->closing && now->slot == d->menu.slot && now->shown == S;
	int hit = ff6_play_drawn(p) ? ff6_battle_hit(d, x, y, &arg) : FF6_HIT_NONE; /* (what's on the screen) */
	if (argOut) *argOut = arg;
	if (!live) return hit;
	p->nSteps = p->stepAt = p->stepFrame = p->stepWaited = 0;
	p->stepSlot = now->slot;
	uint32_t c = (uint32_t) now->slot;
	char* what = p->stepWhat;
	size_t wn = sizeof p->stepWhat;
	what[0] = 0;
	if (!ff6_play_drawn(p)) {
		/* the moved windows: Slot's reels, a tap stops one (A) */
		if (S == FF6_MENU_SLOT) add_step(p, K_A, FF6_MENU_SLOT), snprintf(what, wn, "Slot: A");
	} else if (hit == FF6_HIT_COMMAND && !d->menu.disabled[arg & 3]) {
		/* a command: the command list's cursor, A (Row's or Def.'s window
		 * closed first, if the pad has one open) */
		snprintf(what, wn, "command %d (%d)", arg, d->menu.cmd[arg & 3]);
		if (S != FF6_MENU_COMMANDS) add_step(p, K_B, S);
		Ff6Step* st = add_step(p, K_A, FF6_MENU_COMMANDS);
		st->writes[st->nWrites++] = (Write) { 0x7E890F + c, (uint8_t) (arg & 3) };
	} else if (hit == FF6_HIT_ROWCMD || hit == FF6_HIT_DEF) {
		/* Row / Def.: the pad's Left / Right opens its window, A takes it.
		 * With the Short command set L / R open it and it stays open only
		 * while they're held: held through the A. The other's window, if
		 * open, closed first */
		bool row = hit == FF6_HIT_ROWCMD;
		int own = row ? FF6_MENU_ROW : FF6_MENU_DEF;
		uint32_t open = row ? (now->shortSet ? K_L : K_LEFT) : (now->shortSet ? K_R : K_RIGHT), held = now->shortSet ? open : 0;
		snprintf(what, wn, "%s", row ? "Row" : "Def.");
		if (S != own && S != FF6_MENU_COMMANDS) add_step(p, K_B, S);
		if (S != own) add_step(p, open, FF6_MENU_COMMANDS)->hold = held;
		add_step(p, K_A, own)->hold = held;
	} else if (hit == FF6_HIT_STATUS) {
		snprintf(what, wn, "whose turn it is: X (the next character ready)");
		if (S != FF6_MENU_COMMANDS) add_step(p, K_B, S);
		add_step(p, K_X, FF6_MENU_COMMANDS);
	} else if (hit == FF6_HIT_BACK) {
		/* Back is B (the esper's window has no B: Down closes it first) */
		snprintf(what, wn, "Back: B");
		if (S == FF6_MENU_ESPER) add_step(p, K_DOWN, FF6_MENU_ESPER), add_step(p, K_B, FF6_MENU_MAGIC);
		else add_step(p, K_B, S);
	} else if (hit == FF6_HIT_ALL && S == FF6_MENU_TARGET) {
		/* All: the game's L, which puts the cursor on everyone of the side
		 * it's on; a tap on a marked target then confirms them all */
		snprintf(what, wn, "All: L");
		add_step(p, K_L, FF6_MENU_TARGET);
	} else if ((hit == FF6_HIT_ENEMY || hit == FF6_HIT_PARTY) && S == FF6_MENU_TARGET) {
		/* a target: the target cursor (made when the game is choosing one:
		 * the character's status window may still be opening), A */
		int want = hit == FF6_HIT_ENEMY ? 4 + arg : arg;
		Write w[2];
		snprintf(what, wn, "target %d", want);
		if (now->menu != FF6_MENU_TARGET || ff6_target_writes(now, want, w) >= 0) add_step(p, K_A, FF6_MENU_TARGET)->target = want;
	} else if (hit == FF6_HIT_ROW && S == FF6_MENU_BLITZ) {
		/* the Blitz's code, pressed as the player would, A last */
		uint32_t keys[11];
		int nk = ff6_blitz_keys(rom, arg, keys);
		snprintf(what, wn, "Blitz %d", arg);
		for (int i = 0; i < nk; ++i) add_step(p, keys[i], FF6_MENU_BLITZ);
		if (nk > 0) p->blitzWant = arg;
	} else if (hit == FF6_HIT_ROW && S == FF6_MENU_BUSHIDO) {
		/* A when the bar comes to its level (ff6_play_keys) */
		p->bushidoWant = arg;
		fprintf(stderr, "ff6: SwdTech %d: waiting for the bar\n", arg);
	} else if (hit == FF6_HIT_ROW && ff6_list_menu(S) && (arg == FF6_ESPER || arg < d->nList)) {
		/* a place in the list (or the esper): its cursor, then the keys */
		bool esper = arg == FF6_ESPER, off = esper ? d->esperOff : d->listOff[arg];
		int lm = S == FF6_MENU_ESPER ? FF6_MENU_MAGIC : S;
		Write w[3];
		int n = ff6_list_writes(&d->menu, arg, w);
		snprintf(what, wn, "list row %d (%d)", arg, esper ? d->esperId : d->listId[arg]);
		if (!off && n >= 0) {
			Ff6Step* st;
			if (esper && S == FF6_MENU_ESPER) {
				add_step(p, K_A, FF6_MENU_ESPER); /* (its window open: A summons) */
			} else if (esper) {
				/* the Magic list's top row, Up (the game opens the esper's window), A */
				st = add_step(p, K_UP, lm);
				memcpy(st->writes, w, sizeof(Write) * (size_t) n), st->nWrites = n;
				add_step(p, K_A, FF6_MENU_ESPER);
			} else {
				/* (the esper's window open: Down closes it first; an item
				 * held at another place in the Item list: B puts it down,
				 * else the two would swap) */
				if (S == FF6_MENU_ESPER) add_step(p, K_DOWN, FF6_MENU_ESPER);
				bool heldHere = d->menu.itemHeld && d->menu.itemHeldAt == arg;
				if (lm == FF6_MENU_ITEM && d->menu.itemHeld && !heldHere) add_step(p, K_B, lm);
				st = add_step(p, K_A, lm);
				memcpy(st->writes, w, sizeof(Write) * (size_t) n), st->nWrites = n;
				/* (the Item list's first A picks an item up to move it, a second on it uses it) */
				if (lm == FF6_MENU_ITEM && !heldHere) add_step(p, K_A, lm);
			}
		}
	} else if (hit == FF6_HIT_UP || hit == FF6_HIT_DOWN) {
		p->listTop += hit == FF6_HIT_UP ? -FF6_LIST_LINES : FF6_LIST_LINES;
		if (p->listTop > d->nLines - FF6_LIST_LINES) p->listTop = d->nLines - FF6_LIST_LINES;
		if (p->listTop < 0) p->listTop = 0;
	}
	if (p->nSteps) fprintf(stderr, "ff6: %s: %d presses\n", what, p->nSteps);
	return hit;
}

bool ff6_play_hold(Ff6Play* p, Emu* e, const Ff6Rom* rom, int x, int y, int frames) {
	int arg;
	if (frames < FF6_HOLD_FIRST || (frames - FF6_HOLD_FIRST) % FF6_HOLD_EVERY || !ff6_play_drawn(p)) return false;
	int hit = ff6_battle_hit(&p->drawn, x, y, &arg);
	if (hit != FF6_HIT_UP && hit != FF6_HIT_DOWN) return false;
	int top = p->listTop;
	ff6_play_tap(p, e, rom, x, y, NULL); /* (as a tap on it: only while the page is the game's menu) */
	return p->listTop != top;
}

/* ---- FF6-2: the D-pad on the target page follows the page. The game takes
 * a direction on its target select only when it is the one direction down
 * (its buttons as its menu takes them, $04: a first press, then its own
 * repeat while held): with two down it plays its cursor sound and moves
 * nothing, as on a Super Nintendo. So while the page is the pad's, the
 * player's direction goes to the game as two (a diagonal, the same two
 * for as long as a direction is held, so the game never sees one arrive
 * alone), and each time the game counts a press RetroDS puts its target
 * cursor where the page's layout says (ff6_target_step, ff6_target_place):
 * the game's sound and its repeat, the page's order. */
#define K_DIRS (K_UP | K_DOWN | K_LEFT | K_RIGHT)

/* the page is the pad's now: the target page on show, the game choosing a
 * target the player can move, its cursor on a target with a button */
static bool target_pad_on(const Ff6Play* p, Emu* e) {
	const Ff6Battle* b = &p->view.menu;
	if (p->padOff || !p->valid || !ff6_play_drawn(p) || ff6_battle_page(&p->drawn) != FF6_PAGE_TARGET) return false;
	if (!b->open || b->closing || b->menu != FF6_MENU_TARGET) return false;
	if (!(b->targetFlags & T_MANUAL) || (b->targetFlags & (T_ROULETTE | T_AUTO))) return false;
	return ff6_target_at(e, &p->view) >= 0;
}

/* before a frame: the game counted a press of the two directions passed in
 * the frame before (it acts on it in the frame to come: the sound) */
static void target_pad_move(Ff6Play* p, Emu* e) {
	uint32_t m = p->padMask;
	int joy = (m & K_UP ? 8 : 0) | (m & K_DOWN ? 4 : 0) | (m & K_LEFT ? 2 : 0) | (m & K_RIGHT ? 1 : 0);
	if (!joy || (emu_read8(e, 0x7E0005) & 0x0F) != joy || !target_pad_on(p, e)) return;
	int from = ff6_target_at(e, &p->view), want = ff6_target_step(&p->view, from, p->padDir);
	Write w[5];
	int n = want < 0 ? -1 : ff6_target_place(e, &p->view.menu, want, w), nOk;
	if (n <= 0) return;
	const WriteRange* ok = ff6_write_ranges(&nOk);
	char label[96];
	snprintf(label, sizeof label, "(frame %lu) the D-pad on the target page: %s, target %d to %d", (unsigned long) e->frames,
	         p->padDir == K_UP ? "Up" : p->padDir == K_DOWN ? "Down" : p->padDir == K_LEFT ? "Left" : "Right", from, want);
	if (emu_apply(e, label, w, n, ok, nOk) != n) ++p->refused;
	else ++p->padMoves;
}

static uint32_t play_keys(Ff6Play* p, Emu* e, uint32_t keys);

uint32_t ff6_play_keys(Ff6Play* p, Emu* e, uint32_t keys) {
	if (p->padDir) target_pad_move(p, e);
	p->padDir = 0;
	uint32_t mask = p->padMask;
	p->padMask = 0;
	keys = play_keys(p, e, keys);
	uint32_t dirs = keys & K_DIRS;
	if (dirs && !ff6_play_busy(p) && target_pad_on(p, e)) {
		/* (the two passed: the same as last frame's while a direction stays
		 * down; else two the game didn't have down, so both are new to it) */
		if (!mask || p->padSent != mask) mask = (p->padSent & K_UP ? K_DOWN : K_UP) | (p->padSent & K_LEFT ? K_RIGHT : K_LEFT);
		if (dirs == K_UP || dirs == K_DOWN || dirs == K_LEFT || dirs == K_RIGHT) p->padDir = dirs;
		p->padMask = mask;
		keys = (keys & ~(uint32_t) K_DIRS) | mask;
	}
	p->padSent = keys & K_DIRS;
	return keys;
}

static uint32_t play_keys(Ff6Play* p, Emu* e, uint32_t keys) {
	const Ff6Battle* bat = &p->view.menu;
	if (p->keyFrames > 0) {
		/* a tap's A for the game's wait (the player's own buttons wait meanwhile) */
		--p->keyFrames;
		return p->keyFrames >= FF6_KEY_FRAMES - 3 ? K_A : 0;
	}
	if (!ff6_play_busy(p) && p->bushidoWant >= 0 && bat->open && bat->menu == FF6_MENU_BUSHIDO) {
		/* FF6-3: SwdTech: A on the bar's level (32 a level; not in its last
		 * steps, so the press's frames stay on it) */
		int bar = emu_read8(e, 0x7E7B82);
		if ((bar >> 5) == p->bushidoWant && (bar & 31) < 28) {
			fprintf(stderr, "ff6: SwdTech %d: the bar's there: A\n", p->bushidoWant);
			p->nSteps = p->stepAt = p->stepFrame = p->stepWaited = 0;
			p->stepSlot = bat->slot;
			snprintf(p->stepWhat, sizeof p->stepWhat, "SwdTech %d", p->bushidoWant);
			add_step(p, K_A, FF6_MENU_BUSHIDO);
			p->bushidoWant = -1;
		}
		return 0; /* (the player's own buttons wait meanwhile) */
	}
	if (!ff6_play_busy(p)) {
		/* FF6-2's exception (the owner, Dec 9, 2026): the Item list, and
		 * Throw's, end at their last item for the D-pad too. The game's own
		 * list has 255 places and its cursor runs on through the empty ones;
		 * Down isn't passed on once its cursor is on the last line that
		 * holds something (in the list's own state and in the game's
		 * scrolling state, where a held Down keeps it going) */
		const Ff6BattleView* v = &p->view;
		if ((keys & K_DOWN) && bat->open && !bat->closing && (bat->shown == FF6_MENU_ITEM || bat->shown == FF6_MENU_THROW) && v->listCols > 0 && v->listCursor >= 0 &&
		    v->listCursor != FF6_ESPER && v->listCursor / v->listCols >= (v->listLast < 0 ? 0 : v->listLast / v->listCols))
			keys &= ~(uint32_t) K_DOWN;
		return keys;
	}
	/* the menu the tap was for has gone (closing, closed, or another
	 * character's now): what's left of it isn't pressed */
	if (!bat->open || bat->closing || bat->slot != p->stepSlot) {
		/* (said only if a press wasn't made: the last one's own choice closes the menu) */
		bool last = p->stepAt == p->nSteps - 1 && p->stepFrame > 0;
		drop_steps(p, last ? NULL : !bat->open ? "the menu closed" : bat->closing ? "the menu is closing" : "another character's menu");
		return 0;
	}
	const Ff6Step* s = &p->steps[p->stepAt];
	if (p->stepFrame == 0) {
		/* wait for the game to be where this press belongs */
		if (bat->menu != s->need) {
			if (++p->stepWaited > FF6_STEP_WAIT) drop_steps(p, "the game's menu didn't come to it");
			return s->hold;
		}
		Write w[3];
		int n = s->nWrites;
		memcpy(w, s->writes, sizeof w);
		if (s->target >= 0 && (n = ff6_target_writes(bat, s->target, w)) < 0) {
			drop_steps(p, "not a target the game takes now");
			return 0;
		}
		if (n > 0) {
			int nOk;
			const WriteRange* ok = ff6_write_ranges(&nOk);
			char label[96];
			snprintf(label, sizeof label, "(frame %lu) %s", (unsigned long) e->frames, p->stepWhat);
			if (emu_apply(e, label, w, n, ok, nOk) != n) {
				++p->refused;
				drop_steps(p, "its write was refused");
				return 0;
			}
		}
	}
	uint32_t k = s->hold | (p->stepFrame < 3 ? s->keys : 0);
	if (++p->stepFrame >= 12) p->stepFrame = 0, p->stepWaited = 0, ++p->stepAt;
	return k;
}

/* ---- FF6-6: a tap outside battle (see ff6.h) */

void ff6_out_reset(Ff6Out* o) {
	memset(o, 0, sizeof(*o));
}

bool ff6_out_busy(const Ff6Out* o) {
	return o->keyFrames > 0 || o->keyWait > 0;
}

bool ff6_dialogue_waits(Emu* e, Ff6Part part) {
	if (part != FF6_FIELD) return false;
	/* the field's dialogue (text.asm): text up ($0568), a page of it shown
	 * and a button waited for ($D3: 2 till A is let go, then 1 till it's
	 * pressed), and no choice in the window ($056F: how many it offers) */
	int d3 = emu_read8(e, 0x7E00D3);
	return emu_read8(e, 0x7E0568) != 0 && (d3 == 1 || d3 == 2) && emu_read8(e, 0x7E056F) < 2;
}

bool ff6_out_tap(Ff6Out* o, Emu* e, Ff6Part part) {
	if (ff6_out_busy(o) || !ff6_dialogue_waits(e, part)) return false;
	/* the tap is A, wherever it is (once the game asks for it: straight
	 * after a page it first waits for A to be let go) */
	if (emu_read8(e, 0x7E00D3) == 1) o->keyFrames = FF6_KEY_FRAMES;
	else o->keyWait = 30;
	++o->taken;
	fprintf(stderr, "ff6: the dialogue waits for a button: A\n");
	return true;
}

uint32_t ff6_out_keys(Ff6Out* o, Emu* e, Ff6Part part, uint32_t keys) {
	if (o->keyFrames > 0) {
		/* a tap's A for the dialogue (the player's own buttons wait meanwhile) */
		--o->keyFrames;
		return o->keyFrames >= FF6_KEY_FRAMES - 3 ? K_A : 0;
	}
	if (o->keyWait > 0) {
		if (!ff6_dialogue_waits(e, part)) o->keyWait = 0;
		else if (emu_read8(e, 0x7E00D3) == 1) o->keyWait = 0, o->keyFrames = FF6_KEY_FRAMES - 1;
		else --o->keyWait;
		return o->keyFrames > 0 ? K_A : keys;
	}
	return keys;
}

/* ---- the page as text */

const char* ff6_page_name(int page) {
	static const char* const names[] = { "wait", "commands", "target", "list", "blitz", "swdtech" };
	return page >= 0 && page <= FF6_PAGE_BUSHIDO ? names[page] : "?";
}

const char* ff6_hit_name(int hit) {
	static const char* const names[] = { "none", "command", "enemy", "party", "back", "status", "row", "up", "down", "rowcmd", "def", "key", "all" };
	return hit >= 0 && hit <= FF6_HIT_ALL ? names[hit] : "?";
}

void ff6_ascii(const char* in, char* out, int max) {
	int n = 0;
	for (; *in && n < max - 1; ++in) {
		uint8_t c = (uint8_t) *in;
		char o;
		if (c >= 0x80 && c <= 0x99) o = (char) ('A' + c - 0x80);
		else if (c >= 0x9A && c <= 0xB3) o = (char) ('a' + c - 0x9A);
		else if (c >= 0xB4 && c <= 0xBD) o = (char) ('0' + c - 0xB4);
		else if (c == 0xBE) o = '!';
		else if (c == 0xBF) o = '?';
		else if (c == 0xC0) o = '/';
		else if (c == 0xC1) o = ':';
		else if (c == 0xC3) o = '\'';
		else if (c == 0xC4) o = '-';
		else if (c == 0xC5) o = '.';
		else if (c == 0xC6) o = ',';
		else if (c == 0xFF || c == 0xFE) o = ' ';
		else o = '*'; /* (an icon, or a letter this table hasn't) */
		if (o == ' ' && n == 0) continue; /* (a name with no icon starts with a blank) */
		out[n++] = o;
	}
	while (n > 0 && out[n - 1] == ' ') --n; /* (the names are padded) */
	out[n] = 0;
}

static Ff6Button* button(Ff6Button* out, int* n, int max, int hit, int arg, int tx, int ty, int tw, int th, const char* gameText, const char* plain) {
	if (*n >= max) return NULL;
	Ff6Button* b = &out[(*n)++];
	memset(b, 0, sizeof(*b));
	b->hit = hit, b->arg = arg;
	b->x = tx * 8, b->y = ty * 8, b->w = tw * 8, b->h = th * 8;
	if (gameText) ff6_ascii(gameText, b->label, sizeof b->label);
	else if (plain) snprintf(b->label, sizeof b->label, "%s", plain);
	return b;
}

int ff6_page_buttons(const Ff6Rom* rom, const Ff6BattleView* v, Ff6Button* out, int max) {
	int n = 0, page = ff6_battle_page(v);
	const Ff6Battle* m = &v->menu;
	char name[16];
	Ff6Button* b;
	if (!rom) return 0;
	if (page == FF6_PAGE_COMMANDS) {
		button(out, &n, max, FF6_HIT_STATUS, -1, 0, 0, 20, 8, v->f[m->slot].name, NULL);
		for (int k = 0; k < 4; ++k) {
			Win w = command_box(m, k);
			if (m->cmd[k] < 0) continue; /* (an empty place: its window is there, a tap does nothing) */
			if (m->control) attack_name(rom, m->cmd[k], name);
			else name_of(rom, 0xD8CEA0, 7, m->cmd[k], name);
			if ((b = button(out, &n, max, FF6_HIT_COMMAND, k, w.tx, w.ty, w.w + 2, w.h + 2, name, NULL))) b->grey = m->disabled[k];
		}
		for (int j = 0; j < 2 && !m->control; ++j) {
			name_of(rom, 0xD8CEA0, 7, 0x14 + j, name);
			button(out, &n, max, j ? FF6_HIT_DEF : FF6_HIT_ROWCMD, -1, ROWDEF_TX(j), ROWDEF_TY, 8, ROWDEF_H + 2, name, NULL);
		}
	} else if (page == FF6_PAGE_LIST) {
		int lm = m->shown == FF6_MENU_ESPER ? FF6_MENU_MAGIC : m->shown;
		for (int l = 0; l < FF6_LIST_LINES; ++l) {
			for (int c = 0; c < v->listCols; ++c) {
				int i = list_at(v, l, c);
				if (i < 0) continue;
				bool esper = i == FF6_ESPER;
				Win w = esper ? (Win) { 0, LIST_TY(l), 38, 1 } : list_box(v, l, c);
				if (esper || v->listId[i] != 0xFF) {
					list_name(rom, lm, esper, esper ? v->esperId : v->listId[i], name);
					if ((b = button(out, &n, max, FF6_HIT_ROW, i, w.tx, w.ty, w.w + 2, w.h + 2, name, NULL))) b->grey = esper ? v->esperOff : v->listOff[i];
				}
				if (esper) break;
			}
		}
		if (v->listTop > 0) button(out, &n, max, FF6_HIT_UP, -1, ROW_TX(0), ROW_TY, 8, 7, NULL, "(up)");
		if (v->listTop + FF6_LIST_LINES < v->nLines) button(out, &n, max, FF6_HIT_DOWN, -1, ROW_TX(1), ROW_TY, 8, 7, NULL, "(down)");
		button(out, &n, max, FF6_HIT_BACK, -1, ROW_TX(4), ROW_TY, 8, 7, kBack, NULL);
	} else if (page == FF6_PAGE_BLITZ) {
		for (int i = 0, k = 0; k < 8; ++k) {
			if (!(v->blitzKnown >> k & 1)) continue;
			name_of(rom, 0xE6F7B9, 10, 0x5D - 0x51 + k, name);
			button(out, &n, max, FF6_HIT_ROW, k, BLITZ_TX(i), BLITZ_TY(i), 20, 4, name, NULL);
			++i;
		}
		button(out, &n, max, FF6_HIT_BACK, -1, BACK_TX, BACK_TY, 8, 6, kBack, NULL);
	} else if (page == FF6_PAGE_BUSHIDO) {
		for (int k = 0; k < v->bushidoKnown; ++k) {
			name_of(rom, 0xCF3C40, 12, k, name);
			button(out, &n, max, FF6_HIT_ROW, k, LIST_TX(k), LIST2_TY(k), 20, 3, name, NULL);
		}
		button(out, &n, max, FF6_HIT_BACK, -1, BACK_TX, BACK_TY, 8, 6, kBack, NULL);
	} else if (page == FF6_PAGE_TARGET) {
		for (int i = 0; i < v->nEnemies; ++i) {
			ff6_enemy_name(rom, m, v->enemy[i], name);
			button(out, &n, max, FF6_HIT_ENEMY, v->enemy[i], GRID_TX(i), GRID_TY(i), 20, 5, name, NULL);
		}
		for (int s = 0; s < 4; ++s) {
			if (v->f[s].here) button(out, &n, max, FF6_HIT_PARTY, s, ROW_TX(s), ROW_TY, 8, 7, v->f[s].name, NULL);
		}
		if (target_all(m)) {
			button(out, &n, max, FF6_HIT_ALL, -1, ROW_TX(4), ROW_TY, 8, 3, kAll, NULL);
			button(out, &n, max, FF6_HIT_BACK, -1, ROW_TX(4), ROW_TY + 3, 8, 4, kBack, NULL);
		} else {
			button(out, &n, max, FF6_HIT_BACK, -1, ROW_TX(4), ROW_TY, 8, 7, kBack, NULL);
		}
	}
	/* the game's hand: on the buttons the page's hands point at (as drawn) */
	static uint32_t scratch[FF6_BATTLE_W * FF6_BATTLE_H];
	ff6_battle_draw(rom, v, scratch);
	int xy[16], nh = ff6_battle_hands(xy, 8);
	for (int k = 0; k < nh; ++k) {
		for (int i = 0; i < n; ++i) {
			int hx = xy[2 * k] + 24, hy = xy[2 * k + 1] + 4;
			if (hx >= out[i].x && hx < out[i].x + out[i].w && hy >= out[i].y && hy < out[i].y + out[i].h) out[i].hand = true;
		}
	}
	return n;
}
