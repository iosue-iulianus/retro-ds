/* A Link to the Past: Retranslation Redux v10.2.4 (CD1C51F4): what its
 * second screen does its own way (docs/games/a-link-to-the-past-retranslation-redux.md).
 * Redux is ShadowOne333's (https://github.com/ShadowOne333/A-Link-to-the-Past-Redux,
 * GPLv3); its "Retranslation Redux.bps" over the USA ROM makes CD1C51F4 (the
 * patch's own footer: 777AAC2F to CD1C51F4). Only that patch is this: Redux's
 * other patch, and either with its optional patches, is another ROM.
 *
 * Its items screen is its own: one window of 24 slots (each bottle its
 * own), the equipment along its bottom, the selected slot's name in a box
 * under it. Built as its code builds it (ItemMenu_Initialize, $0D:DDAB, as
 * v10.2.4 has it: read from its ROM, its source only a guide), at the
 * game's own places in its $7E1000 buffer (put takes those addresses). Its
 * windows' frame is its own too. The rest (the maps, the markers) is read
 * from its ROM as for the USA ROM (alttp.c). */
#include "alttp_retranslation.h"

#include <stddef.h>

/* its ROM */
#define SLOT_ICONS 0x0DE457u      /* the slots' icon tables (the first 20; the bottles' apart) */
#define SLOTS 0x0DE5F9u           /* the 24 slots' places in the buffer */
#define BOTTLE_ICONS 0x0DF751u
#define CRYSTALS_WINDOW 0x0DE914u /* 10 x 8 words */
#define TIMER_DIGITS 0x07FF29u
#define NAMES 0x0DF1C9u           /* one row of 16 words an item (two halves of 8) */
#define ITEM_ICON_POINTERS 0x0DFA93u /* the HUD's icon tables (as the USA ROM's) */
#define MENU_TO_EQUIP 0x0DFA15u   /* the item Y uses, by Y item (as the USA ROM's) */

/* its work RAM (offsets in its 128 KB) */
#define R_HUD_UPLOAD 0x0016
#define R_CUR_ITEM 0x0202
#define R_DEBUG_1 0x020B
#define R_EQUIP 0x0303
#define R_EQ_DEBUG 0x034B
#define R_DUNGEON 0x040C
#define R_HUD_BOX 0xC778  /* the HUD's item box: $C778, $C77A, $C7B8, $C7BA */
#define R_MINUTES 0xF339  /* the play time, in minutes (16 bits) */
#define R_ITEMS 0xF340    /* the 20 slots' items, bow first */
#define R_FLUTE 0xF34F    /* the flute (the USA ROM's bottle selected) */
#define R_BOTTLES 0xF35C
#define R_COMPASS 0xF364
#define R_BIG_KEY 0xF366
#define R_DUNGEON_MAP 0xF368
#define R_HEART_PIECES 0xF36B
#define R_PENDANTS 0xF374
#define R_CRYSTALS 0xF37A
#define R_PROGRESS 0xF3C5
#define R_BOTTLE 0x15020    /* $7F5020: the bottle selected (1 to 4) */
#define R_BOTTLE_ON 0x15021 /* $7F5021: 1 while a bottle is the Y item ($0202 is 16 then) */

#define BLANK 0x207F

static void put(Alttp* a, uint16_t at, uint16_t w) {
	int i = (at - 0x1000) / 2;
	if (i >= 0 && i < 32 * 32) alttp_menu(a)[i] = w;
}

/* DrawItem ($0D:E372): the 4 words of `table`'s level at `at` */
static void icon(Alttp* a, uint16_t at, uint16_t table, int level) {
	uint32_t t = 0x0D0000u | (uint32_t) (table + level * 8);
	put(a, at, alttp_rom16(a, t)), put(a, (uint16_t) (at + 2), alttp_rom16(a, t + 2));
	put(a, (uint16_t) (at + 0x40), alttp_rom16(a, t + 4)), put(a, (uint16_t) (at + 0x42), alttp_rom16(a, t + 6));
}

/* the dungeon's bit in a 16-bit word of dungeon bits ($7EF364 and on) */
static bool dungeon_bit(const Alttp* a, uint32_t ram) {
	int d = alttp_ram8(a, R_DUNGEON);
	return d != 0xFF && (alttp_ram16(a, ram) & (0x8000 >> ((d >> 1) & 15)));
}

/* a slot (1 to 24) Link has something in (IsItemAvailable, $0D:EDFA) */
static bool slot_has(const Alttp* a, int s) {
	if (s >= 21 && s <= 24) return alttp_ram8(a, R_BOTTLES + s - 21) != 0;
	return s >= 1 && s <= 20 && alttp_ram8(a, R_ITEMS + s - 1) != 0;
}

/* the slot the screen opens on: a bottle as its slot ($0D:ED27), the
 * first slot Link has from there ($0D:E399); 0 with no Y item at all */
static int current(const Alttp* a) {
	int any = 0;
	for (int i = 0; i < 20; ++i) any |= alttp_ram8(a, R_ITEMS + i);
	if (!any) return 0;
	int s = alttp_ram8(a, R_CUR_ITEM);
	if (s == 16 && alttp_ram8(a, R_BOTTLE_ON) == 1) s = alttp_ram8(a, R_BOTTLE) + 20;
	if (s < 1 || s > 24) s = 1;
	for (int n = 0; n < 24 && !slot_has(a, s); ++n) s = s % 24 + 1;
	return s;
}

static void slot_place(const Alttp* a, int s, int* c, int* r) {
	int o = (alttp_rom16(a, SLOTS + (s - 1) * 2) - 0x1000) / 2;
	*c = o % 32, *r = o / 32;
}

/* the selected slot's name (DrawSelectedYButtonItem's, $0D:EB3A) */
static uint32_t name_of(const Alttp* a, int s) {
	int b = alttp_ram8(a, R_BOTTLE);
	if (s >= 21 && b) return 0x0DF449u + (alttp_ram8(a, R_BOTTLES + b - 1) - 1) * 32;
	static const struct {
		int slot;
		uint32_t ram, table;
	} special[] = { { 5, 0xF344, 0x0DF549u }, { 20, 0xF353, 0x0DF5A9u }, { 13, 0xF34C, 0x0DF569u }, { 1, 0xF340, 0x0DF5C9u } };
	for (size_t k = 0; k < sizeof special / sizeof special[0]; ++k) {
		int v = alttp_ram8(a, special[k].ram);
		if (special[k].slot == s && v >= 2) return special[k].table + (v - 2) * 32;
	}
	return NAMES + (s == 16 ? 12 : s - 1) * 32;
}

static void build_items(Alttp* a, bool ringOn) {
	uint16_t* menu = alttp_menu(a);
	for (int i = 0; i < 32 * 32; ++i) menu[i] = BLANK;

	/* the window ($0D:E3D9) and INVENTORY */
	put(a, 0x1182, 0x2CFB), put(a, 0x1682, 0xACFB), put(a, 0x16BC, 0xECFB), put(a, 0x11BC, 0x6CFB);
	for (int r = 0; r < 19; ++r) put(a, (uint16_t) (0x11C2 + r * 0x40), 0x2CFC), put(a, (uint16_t) (0x11FC + r * 0x40), 0x6CFC);
	for (int x = 0; x < 28 * 2; x += 2) {
		put(a, (uint16_t) (0x1184 + x), 0x2C82), put(a, (uint16_t) (0x1684 + x), 0xAC82);
		put(a, (uint16_t) (0x11C4 + x), 0x2C83), put(a, (uint16_t) (0x1204 + x), 0x2C83);
		put(a, (uint16_t) (0x1244 + x), 0x2CF5);
	}
	for (int i = 0; i < 9; ++i) put(a, (uint16_t) (0x11D6 + i * 2), (uint16_t) (0x2C01 + i * 2)), put(a, (uint16_t) (0x1216 + i * 2), (uint16_t) (0x2C02 + i * 2));

	/* the Y items ($0D:E47F): 4 rows of 6, then the bottles over the last
	 * row's last four, then the bombs as one picture */
	for (int r = 0; r < 13; ++r) {
		for (int x = 0; x < 19 * 2; x += 2) put(a, (uint16_t) (0x1284 + r * 0x40 + x), 0x2CF5);
	}
	for (int s = 1; s <= 20; ++s) icon(a, alttp_rom16(a, SLOTS + (s - 1) * 2), alttp_rom16(a, SLOT_ICONS + (s - 1) * 2), alttp_ram8(a, R_ITEMS + s - 1));
	for (int b = 0; b < 4; ++b) icon(a, (uint16_t) (0x1512 + b * 6), (uint16_t) BOTTLE_ICONS, alttp_ram8(a, R_BOTTLES + b));
	icon(a, 0x12D8, 0xF679, alttp_ram8(a, R_ITEMS + 3) ? 1 : 0);

	/* the right column ($0D:E55B): the dungeon's map and compass at its top */
	for (int r = 0; r < 14; ++r) {
		put(a, (uint16_t) (0x126A + r * 0x40), 0x2C1C);
		for (int x = 2; x <= 16; x += 2) put(a, (uint16_t) (0x126A + r * 0x40 + x), 0x2CF5);
	}
	put(a, 0x132A, 0x2C1B);
	for (int i = 0; i < 8; ++i) put(a, (uint16_t) (0x132C + i * 2), 0x2C19);
	if (dungeon_bit(a, R_DUNGEON_MAP)) icon(a, 0x12AE, 0xF8C1, 1);
	if (dungeon_bit(a, R_COMPASS)) icon(a, 0x12B2, 0xF899, 1);

	/* the name box ($0D:E647) */
	for (int x = 0; x < 16 * 2; x += 2) {
		put(a, (uint16_t) (0x1690 + x), 0x2CAF), put(a, (uint16_t) (0x16D0 + x), 0x2CF5), put(a, (uint16_t) (0x1710 + x), 0x2CF2);
	}
	put(a, 0x170E, 0x2CF1), put(a, 0x1730, 0x6CF1), put(a, 0x168E, 0x2CAA), put(a, 0x16B0, 0x6CAA);
	put(a, 0x16CE, 0x2CF0), put(a, 0x16F0, 0x6CF0);

	/* the pendants or crystals ($0D:E9C8) */
	if (alttp_ram8(a, R_PROGRESS) < 3) {
		static const uint16_t title[8] = { 0x255F, 0x2554, 0x255D, 0x2553, 0x2550, 0x255D, 0x2563, 0x2562 }; /* PENDANTS */
		put(a, 0x13AA, 0x2C1B);
		for (int i = 0; i < 8; ++i) put(a, (uint16_t) (0x13AC + i * 2), 0x2C19), put(a, (uint16_t) (0x13EC + i * 2), title[i]);
		int p = alttp_ram8(a, R_PENDANTS);
		icon(a, 0x1472, 0xF8D1, p & 1);
		icon(a, 0x152E, 0xF8E1, (p & 2) != 0);
		icon(a, 0x1536, 0xF8F1, (p & 4) != 0);
	} else {
		for (int r = 0; r < 8; ++r) {
			for (int i = 0; i < 10; ++i) put(a, (uint16_t) (0x13AA + r * 0x40 + i * 2), alttp_rom16(a, CRYSTALS_WINDOW + (r * 10 + i) * 2));
		}
		static const uint16_t at[7] = { 0x1470, 0x1474, 0x14EE, 0x14F2, 0x14F6, 0x1570, 0x1574 };
		int have = alttp_ram8(a, R_CRYSTALS);
		for (int i = 0; i < 7; ++i) {
			if (have & (1 << i)) put(a, at[i], 0x2D44), put(a, (uint16_t) (at[i] + 2), 0x2D45);
		}
	}

	/* the equipment along the bottom ($0D:ECE9, $0D:E7B7): gloves, boots,
	 * flippers, moon pearl, shield, sword, mail, the heart pieces */
	for (int x = 0; x < 28 * 2; x += 2) put(a, (uint16_t) (0x15C4 + x), 0x2C19), put(a, (uint16_t) (0x1604 + x), 0x2CF5), put(a, (uint16_t) (0x1644 + x), 0x2CF5);
	put(a, 0x15EA, 0x2C1A);
	static const struct {
		uint16_t at, table;
		uint32_t ram;
	} equip[] = { { 0x1608, 0xF7E9, 0xF354 }, { 0x160E, 0xF801, 0xF355 }, { 0x1614, 0xF811, 0xF356 }, { 0x161A, 0xF821, 0xF357 },
		          { 0x1626, 0xF839, 0xF359 }, { 0x1620, 0xF861, 0xF35A }, { 0x162C, 0xF881, 0xF35B }, { 0x1632, 0xF911, R_HEART_PIECES } };
	for (size_t i = 0; i < sizeof equip / sizeof equip[0]; ++i) {
		int v = alttp_ram8(a, equip[i].ram);
		if (equip[i].ram == 0xF359 && v == 0xFF) v = 0; /* (the sword given to the smiths) */
		icon(a, equip[i].at, equip[i].table, v);
	}

	/* the dungeon's big key ($0D:EE57), its picture with the dungeon's
	 * treasure once Link has it ($0D:EEB6) */
	if (dungeon_bit(a, R_BIG_KEY)) {
		static const uint32_t treasure[14] = { 0, 0, 0xF340, 0xF354, 0, 0xF342, 0xF34B, 0xF350, 0xF345, 0xF35B, 0xF357, 0xF354, 0xF35A, 0xF35B };
		int d = (alttp_ram8(a, R_DUNGEON) >> 1) & 15, got = 0;
		if (d < 14 && treasure[d]) {
			int v = alttp_ram8(a, treasure[d]);
			if (d == 11) v = (v - 1) & 0xFF; /* the titan's mitt: the second gloves (none counts too, as its 8-bit DEC) */
			if (d == 12) v = v == 3 ? 1 : 0; /* the mirror shield */
			if (d == 13) v = v == 2 ? 1 : 0; /* the red mail */
			got = v != 0;
		}
		icon(a, 0x12B6, 0xF8A9, 1 + got);
	}

	/* nothing more with no Y item (the screen doesn't choose one) */
	int s = current(a);
	if (!s) return;

	/* the play time ($07:FE85, each frame the screen is open with a Y item
	 * to choose): hours and minutes; its colon blinks (shown here) */
	int v = alttp_ram16(a, R_MINUTES), y = 0;
	while (v >= 10) v -= 10, y += 2;
	int bcd = (y << 3) | v, hours = 0;
	while (bcd >= 0x60) bcd -= 0x60, ++hours;
	put(a, 0x1376, alttp_rom16(a, TIMER_DIGITS + (bcd & 0x0F) * 2));
	put(a, 0x1374, alttp_rom16(a, TIMER_DIGITS + ((bcd & 0xF0) >> 3)));
	v = hours, y = 0;
	while (v >= 10) v -= 10, y += 2;
	bcd = (y << 3) | v;
	put(a, 0x1370, alttp_rom16(a, TIMER_DIGITS + (bcd & 0x0F) * 2));
	put(a, 0x136E, alttp_rom16(a, TIMER_DIGITS + ((bcd & 0xF0) >> 3)));
	put(a, 0x1372, 0x241D);

	/* the selected slot: its ring and name */
	int c, r;
	slot_place(a, s, &c, &r);
	if (ringOn) alttp_menu_ring(a, c, r);
	uint32_t name = name_of(a, s);
	for (int i = 0; i < 8; ++i) put(a, (uint16_t) (0x16D0 + i * 2), alttp_rom16(a, name + i * 2)), put(a, (uint16_t) (0x16E0 + i * 2), alttp_rom16(a, name + 16 + i * 2));
}

static uint32_t items_key(const Alttp* a, uint32_t k) {
	k = k * 31u + alttp_ram8(a, R_BOTTLE);
	k = k * 31u + alttp_ram8(a, R_BOTTLE_ON);
	k = k * 31u + alttp_ram16(a, R_MINUTES);
	return k;
}

/* the slot (1 to 24; 21 to 24 the bottles) Link has under a tap, its
 * screen where the game has it */
static int items_hit(const Alttp* a, int x, int y) {
	for (int s = 1; s <= 24; ++s) {
		int c, r;
		slot_place(a, s, &c, &r);
		int x0 = c * 8 - 4, y0 = (r - ALTTP_MENU_ROW0) * 8 - 4;
		if (x >= x0 && x < x0 + 24 && y >= y0 && y < y0 + 24) return slot_has(a, s) ? s : 0;
	}
	return 0;
}

/* What its items screen leaves when it closes on slot s (ItemMenu_Close,
 * $0D:DFA9, and the HUD's box, $0D:FB3C with $0D:EDD4 and $0D:ED93): a
 * bottle as Y item 16 with $7F5020 and $7F5021; any other slot clears
 * $7F5021 */
static int select_slot(const Alttp* a, int s, Write* out, int max) {
	if (s < 1 || s > 24 || max < 16 || !slot_has(a, s)) return 0;
	int n = 0, item = s, level;
	uint16_t table;
	if (s >= 21) {
		item = 16;
		out[n++] = (Write) { 0x7F5020, (uint8_t) (s - 20) };
		out[n++] = (Write) { 0x7F5021, 1 };
		level = alttp_ram8(a, R_BOTTLES + s - 21);
		table = alttp_rom16(a, ITEM_ICON_POINTERS + 15 * 2);
	} else {
		if (alttp_ram8(a, R_BOTTLE_ON)) out[n++] = (Write) { 0x7F5021, 0 };
		/* (as the screen does when it opens: with no bottle chosen yet,
		 * the first Link has, $0D:DE0B) */
		if (!alttp_ram8(a, R_BOTTLE)) {
			int b = 0;
			for (int i = 0; i < 4 && !b; ++i) {
				if (alttp_ram8(a, R_BOTTLES + i)) b = i + 1;
			}
			if (b) out[n++] = (Write) { 0x7F5020, (uint8_t) b };
		}
		level = s == 4 ? 1 : s == 16 ? alttp_ram8(a, R_FLUTE) : alttp_ram8(a, R_ITEMS + s - 1);
		table = alttp_rom16(a, ITEM_ICON_POINTERS + ((s == 16 ? 13 : s) - 1) * 2); /* (16 with no bottle: the flute's, as 13's) */
	}
	uint8_t equip = alttp_rom8(a, MENU_TO_EQUIP + item);
	out[n++] = (Write) { 0x7E0000 | R_CUR_ITEM, (uint8_t) item };
	out[n++] = (Write) { 0x7E0000 | R_EQUIP, equip };
	out[n++] = (Write) { 0x7E0000 | R_EQ_DEBUG, (uint8_t) (equip == 5 || equip == 6 ? 0 : 2) };
	if (equip != 5 && equip != 6) out[n++] = (Write) { 0x7E0000 | R_DEBUG_1, 0 };
	uint32_t t = 0x0D0000u | (uint32_t) (table + level * 8);
	static const uint16_t at[4] = { 0x00, 0x02, 0x40, 0x42 };
	for (int i = 0; i < 4; ++i) {
		uint16_t w = alttp_rom16(a, t + i * 2);
		out[n++] = (Write) { 0x7E0000 | (R_HUD_BOX + at[i]), (uint8_t) w };
		out[n++] = (Write) { 0x7E0000 | (R_HUD_BOX + at[i] + 1), (uint8_t) (w >> 8) };
	}
	out[n++] = (Write) { 0x7E0000 | R_HUD_UPLOAD, 1 };
	return n;
}

/* its one window (columns 1 to 30, rows 6 to 26) and the name box under it
 * (7 to 24, 26 to 28), where the game has them */
static int items_panes(int rects[][4], int max) {
	static const int8_t box[2][4] = { { 1, 6, 30, 26 }, { 7, 26, 24, 28 } };
	int n = 0;
	for (; n < 2 && n < max; ++n) {
		rects[n][0] = box[n][0] * 8, rects[n][1] = (box[n][1] - ALTTP_MENU_ROW0) * 8;
		rects[n][2] = (box[n][2] - box[n][0] + 1) * 8, rects[n][3] = (box[n][3] - box[n][1] + 1) * 8;
	}
	return n;
}

/* what a tap may write: its bottle in $7F5020 and $7F5021 ($7EF34F is its
 * flute), its HUD's item box moved */
static const WriteRange writes[] = {
	{ 0x7E0202, 1, "the Y item" },
	{ 0x7E0303, 1, "the item Y uses" },
	{ 0x7E034B, 1, "the equipment debug flag" },
	{ 0x7E020B, 1, "the first debug flag" },
	{ 0x7E0016, 1, "the HUD's upload" },
	{ 0x7F5020, 1, "the bottle selected" },
	{ 0x7F5021, 1, "a bottle is the Y item" },
	{ 0x7EC778, 4, "the HUD's item box, top" },
	{ 0x7EC7B8, 4, "the HUD's item box, bottom" },
	{ 0x7E012F, 1, "the sound request (ALTTP-16)" },
};

/* its windows' frame: corners $FB, sides $FC, top and bottom $82, blue
 * (palette 3); Redux redrew the USA ROM's $F9 in that style */
const AltKind alttpRetranslationKind = {
	.crc = 0xCD1C51F4u,
	.frameEdge = 0x82,
	.framePal = 3,
	.build_items = build_items,
	.items_key = items_key,
	.items_hit = items_hit,
	.select = select_slot,
	.items_panes = items_panes,
	.writes = writes,
	.nWrites = (int) (sizeof writes / sizeof writes[0]),
};
