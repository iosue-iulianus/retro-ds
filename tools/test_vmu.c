/* Tests for reading VMU cards (src/vmucard.c) and the VMU Pro sync's rule,
 * records and backups (src/vmusync.c), issue #175.
 *
 *   make test-vmu [VMU_CARDS=...]
 *
 * The cards are made here, as the console lays them out. VMU_CARDS holds
 * real ones, never committed (by default ../test-data/dreamcast beside the
 * repository): Flycast's MK-51117.A1.bin (Sonic Adventure 2, one save) and
 * the same card back from a real Dreamcast through the VMU Pro,
 * vmupro-roundtrip/RDSTEST-1.vmu (a second save beside the first). Without
 * them those checks are skipped (said so).
 *
 * The link (src/vmupro.c) is tested against the VMU Pro app's own code
 * (tools/vmupro-link/main/sync_proto.c), served on this PC's loopback
 * with a scratch folder for the VMU Pro's SD card. */
#include "../src/vmucard.h"
#include "../src/vmupro.h"
#include "../src/vmusync.h"
#include "vmupro-link/main/sync_proto.h"

#include <arpa/inet.h>
#include <netinet/in.h>
#include <pthread.h>
#include <sys/socket.h>

#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

static int fails, passes;
static void check(const char* what, bool ok) {
	if (ok) ++passes;
	else ++fails, printf("FAIL %s\n", what);
}

static void put16(uint8_t* p, unsigned v) { p[0] = v & 255, p[1] = v >> 8; }
static uint8_t to_bcd(int v) { return (uint8_t) ((v / 10) << 4 | v % 10); }

/* a blank card, as the console formats one */
static void format(uint8_t* c) {
	memset(c, 0, VMU_CARD_BYTES);
	uint8_t* root = c + 255 * VMU_BLOCK;
	memset(root, 0x55, 16);
	put16(root + 0x46, 254), put16(root + 0x48, 1);
	put16(root + 0x4A, 253), put16(root + 0x4C, 13);
	put16(root + 0x50, 200);
	uint8_t* fat = c + 254 * VMU_BLOCK;
	for (int b = 0; b < 256; ++b) put16(fat + 2 * b, 0xFFFC);
	for (int b = 253; b > 241; --b) put16(fat + 2 * b, b - 1); /* the directory's chain */
	put16(fat + 2 * 241, 0xFFFA);
	put16(fat + 2 * 254, 0xFFFA), put16(fat + 2 * 255, 0xFFFA);
}

/* a save of n blocks, from the highest free block down as the console
 * writes them, its header (title) in its first block, its bytes a pattern */
static void add_save(uint8_t* c, const char* name, const char* title, int n, int year, int month, int day, uint8_t fill) {
	uint8_t* fat = c + 254 * VMU_BLOCK;
	int blocks[200], k = 0;
	for (int b = 199; b >= 0 && k < n; --b)
		if (fat[2 * b] == 0xFC && fat[2 * b + 1] == 0xFF) blocks[k++] = b;
	for (int i = 0; i < k; ++i) {
		put16(fat + 2 * blocks[i], i + 1 < k ? blocks[i + 1] : 0xFFFA);
		memset(c + blocks[i] * VMU_BLOCK, fill, VMU_BLOCK);
	}
	memset(c + blocks[0] * VMU_BLOCK, 0, 0x80); /* (its header: no icons) */
	memset(c + blocks[0] * VMU_BLOCK, ' ', 16);
	memcpy(c + blocks[0] * VMU_BLOCK, title, strlen(title));
	for (int e = 0; e < 13 * 16; ++e) {
		uint8_t* ent = c + (253 - e / 16) * VMU_BLOCK + (e % 16) * 32;
		if (ent[0]) continue;
		ent[0] = 0x33;
		put16(ent + 2, blocks[0]);
		memset(ent + 4, ' ', 12);
		memcpy(ent + 4, name, strlen(name));
		uint8_t when[8] = { to_bcd(year / 100), to_bcd(year % 100), to_bcd(month), to_bcd(day), to_bcd(22), to_bcd(15), to_bcd(0), 6 };
		memcpy(ent + 0x10, when, 8);
		put16(ent + 0x18, n);
		put16(ent + 0x1A, 0);
		return;
	}
}

static uint8_t* read_file(const char* path, size_t* len) {
	FILE* f = fopen(path, "rb");
	if (!f) return NULL;
	uint8_t* b = malloc(VMU_CARD_BYTES + 1);
	*len = fread(b, 1, VMU_CARD_BYTES + 1, f);
	fclose(f);
	return b;
}

static VmuCard card;

static void test_cards(void) {
	static uint8_t c[VMU_CARD_BYTES];
	format(c);
	vmucard_read(c, sizeof(c), &card);
	check("a blank card reads", card.ok);
	check("a blank card is empty", vmucard_empty(&card));
	check("a blank card has 200 free blocks", card.free_blocks == 200);
	check("a blank card's newest save is none", vmucard_newest(&card) == 0);

	add_save(c, "SONIC2___S01", "SONIC ADVENTURE2", 18, 2026, 12, 19, 0xA5);
	add_save(c, "RE_CV000.SYS", "BIOHAZARD CV", 2, 2025, 3, 7, 0x5A);
	vmucard_read(c, sizeof(c), &card);
	check("a card with two saves reads", card.ok);
	check("it has two files", card.count == 2);
	check("it isn't empty", !vmucard_empty(&card));
	check("180 blocks are left", card.free_blocks == 180);
	check("the first save's name", !strcmp(card.files[0].name, "SONIC2___S01"));
	check("the first save's title, from its header", !strcmp(card.files[0].title, "SONIC ADVENTURE2"));
	check("the first save's blocks", card.files[0].blocks == 18 && card.files[0].first_block == 199);
	check("the first save's date", card.files[0].year == 2026 && card.files[0].month == 12 && card.files[0].day == 19
	                                   && card.files[0].hour == 22 && card.files[0].minute == 15);
	check("the second save's name and title", !strcmp(card.files[1].name, "RE_CV000.SYS") && !strcmp(card.files[1].title, "BIOHAZARD CV"));
	check("a save, not a VMU game", !card.files[0].game && !card.files[0].copy_protected);
	uint32_t icon[VMU_ICON * VMU_ICON];
	check("a save with no icons in its header: none", !vmucard_icon(c, sizeof(c), &card.files[0], icon));
	/* an icon's last 8 rows are in the save's second block, which is the one before on the card, not after
	 * (#207: they were read from the save beside it) */
	static uint8_t pic[VMU_CARD_BYTES];
	memcpy(pic, c, sizeof(pic));
	uint8_t* head = pic + card.files[1].first_block * VMU_BLOCK;
	put16(head + 0x40, 1), put16(head + 0x60 + 2 * 3, 0xFF00), put16(head + 0x60 + 2 * 7, 0xF0F0);
	memset(head + 0x80, 0x33, VMU_BLOCK - 0x80), memset(head - VMU_BLOCK, 0x77, 0x80);
	check("a save's icon: its rows of 24", vmucard_icon(pic, sizeof(pic), &card.files[1], icon) && icon[0] == 0xFF0000FF && icon[24 * VMU_ICON - 1] == 0xFF0000FF);
	check("and its last 8, from the save's next block", icon[24 * VMU_ICON] == 0x00FF00FF && icon[VMU_ICON * VMU_ICON - 1] == 0x00FF00FF);

	/* the organizer on made cards */
	static uint8_t d1[VMU_CARD_BYTES];
	format(d1);
	check("a save copied onto a blank card", vmucard_copy(c, &card.files[1], d1) == VMUCARD_OK);
	VmuCard* dc = malloc(sizeof(VmuCard));
	vmucard_read(d1, sizeof(d1), dc);
	check("it reads there, at the top blocks, the first entry", dc->ok && dc->count == 1 && !strcmp(dc->files[0].name, "RE_CV000.SYS")
	                                                          && dc->files[0].first_block == 199 && dc->files[0].dir_slot == 0 && dc->free_blocks == 198);
	check("its blocks the same bytes", !memcmp(d1 + 199 * VMU_BLOCK, c + card.files[1].first_block * VMU_BLOCK, VMU_BLOCK));
	static uint8_t full[VMU_CARD_BYTES];
	format(full);
	add_save(full, "BIG_______01", "BIG", 190, 2026, 1, 1, 0x11);
	check("not enough room: refused", vmucard_copy(c, &card.files[0], full) == VMUCARD_NO_ROOM);
	static uint8_t prot[VMU_CARD_BYTES];
	memcpy(prot, c, sizeof(prot));
	prot[card.files[0].dir_block * VMU_BLOCK + card.files[0].dir_slot * 32 + 1] = 0xFF;
	vmucard_read(prot, sizeof(prot), dc);
	check("a copy-protected save: refused", vmucard_copy(prot, &dc->files[0], d1) == VMUCARD_PROTECTED);
	vmucard_read(d1, sizeof(d1), dc);
	static uint8_t bl[VMU_CARD_BYTES];
	vmucard_blank_like(c, bl);
	vmucard_read(bl, sizeof(bl), dc);
	check("a blank card like another: no files, 200 blocks free, its root block", dc->ok && dc->count == 0 && dc->free_blocks == 200
	                                                                               && !memcmp(bl + 255 * VMU_BLOCK, c + 255 * VMU_BLOCK, VMU_BLOCK));
	vmucard_read(d1, sizeof(d1), dc);
	check("deleted: the blank card again", vmucard_delete(d1, &dc->files[0]) == VMUCARD_OK);
	vmucard_read(d1, sizeof(d1), dc);
	check("no saves, 200 blocks free", dc->ok && dc->count == 0 && dc->free_blocks == 200);
	check("a stale file (deleted already): refused", vmucard_delete(d1, &card.files[0]) == VMUCARD_BAD);

	/* a VMU game: from block 0, one after another */
	static uint8_t g1[VMU_CARD_BYTES], g2[VMU_CARD_BYTES];
	format(g1);
	add_save(g1, "MINIGAME__VM", "A GAME", 30, 2026, 1, 1, 0x22);
	uint8_t* e0 = g1 + 253 * VMU_BLOCK;
	e0[0] = 0xCC; /* (made a game, its blocks where add_save put them: 199 down) */
	vmucard_read(g1, sizeof(g1), dc);
	format(g2);
	add_save(g2, "OTHER_SAVE01", "OTHER", 4, 2026, 1, 1, 0x33);
	check("a VMU game copied", dc->ok && dc->files[0].game && vmucard_copy(g1, &dc->files[0], g2) == VMUCARD_OK);
	VmuCard* gc = malloc(sizeof(VmuCard));
	vmucard_read(g2, sizeof(g2), gc);
	int gi = -1;
	for (int i = 0; i < gc->count; ++i)
		if (gc->files[i].game) gi = i;
	bool runs = gi >= 0 && gc->files[gi].first_block == 0;
	for (int b = 0; runs && b < 30; ++b) {
		unsigned next = g2[254 * VMU_BLOCK + 2 * b] | g2[254 * VMU_BLOCK + 2 * b + 1] << 8;
		runs = next == (b < 29 ? (unsigned) b + 1 : 0xFFFAu) && !memcmp(g2 + b * VMU_BLOCK, g1 + (199 - b) * VMU_BLOCK, VMU_BLOCK);
	}
	check("it runs from block 0, one block after another, the same bytes", gc->ok && gc->count == 2 && runs);
	memcpy(e0 + 4, "MINIGAME2_VM", 12); /* (another game, by another name) */
	vmucard_read(g1, sizeof(g1), dc);
	check("a second VMU game onto that card: refused", vmucard_copy(g1, &dc->files[0], g2) == VMUCARD_GAME_FILE);
	static uint8_t g3[VMU_CARD_BYTES];
	format(g3);
	add_save(g3, "LOW_BLOCKS01", "LOW", 195, 2026, 1, 1, 0x44); /* (takes 199 down to 5) */
	check("no room at block 0: refused", vmucard_copy(g1, &dc->files[0], g3) == VMUCARD_NO_ROOM);
	free(gc);
	free(dc);
	check("the newest save's date", vmucard_newest(&card) == 20261219221500LL);

	/* cards that aren't VMU cards */
	vmucard_read(c, sizeof(c) - 1, &card);
	check("a card one byte short is refused", !card.ok && strstr(card.why, "bytes"));
	static uint8_t bad[VMU_CARD_BYTES];
	memcpy(bad, c, sizeof(bad));
	bad[255 * VMU_BLOCK] = 0;
	vmucard_read(bad, sizeof(bad), &card);
	check("a card with no root block is refused", !card.ok);
	memcpy(bad, c, sizeof(bad));
	put16(bad + 255 * VMU_BLOCK + 0x46, 200);
	vmucard_read(bad, sizeof(bad), &card);
	check("a card with its FAT elsewhere is refused", !card.ok);
	memcpy(bad, c, sizeof(bad));
	put16(bad + 254 * VMU_BLOCK + 2 * 190, 199); /* the first save's chain loops back */
	vmucard_read(bad, sizeof(bad), &card);
	check("a save whose blocks loop is refused", !card.ok && strstr(card.why, "twice"));
	memcpy(bad, c, sizeof(bad));
	put16(bad + 253 * VMU_BLOCK + 0x18, 17); /* its entry says 17, its chain is 18 */
	vmucard_read(bad, sizeof(bad), &card);
	check("a save shorter by its entry than its chain is refused", !card.ok);
	memcpy(bad, c, sizeof(bad));
	put16(bad + 254 * VMU_BLOCK + 2 * 182, 230); /* the chain runs off the save blocks */
	vmucard_read(bad, sizeof(bad), &card);
	check("a save whose chain leaves the save blocks is refused", !card.ok);

	char id[16];
	/* openMenu's Card Manager's rule (findings.md, Dec 20, 2026) */
	check("MK-51117 is MK51117", vmucard_pro_id("MK-51117", "20010529", id, sizeof(id)) && !strcmp(id, "MK51117"));
	check("T1204N stays T1204N", vmucard_pro_id("T1204N", "20000223", id, sizeof(id)) && !strcmp(id, "T1204N"));
	check("cut at the first space", vmucard_pro_id("HDR 0001", NULL, id, sizeof(id)) && !strcmp(id, "HDR"));
	check("letters and digits only, in capitals", vmucard_pro_id(" t-12_04.n ", NULL, id, sizeof(id)) && !strcmp(id, "T1204N"));
	check("at most 10", vmucard_pro_id("MK-5111750123", NULL, id, sizeof(id)) && !strcmp(id, "MK51117501"));
	check("a corrected disc: Nightmare Creatures II (USA)", vmucard_pro_id("T9504M", "20000407", id, sizeof(id)) && !strcmp(id, "T9504N"));
	check("the same number, another date: not corrected", vmucard_pro_id("T9504M", "20000408", id, sizeof(id)) && !strcmp(id, "T9504M"));
	check("Skies of Arcadia (US, Oct 10, 2000): MK51052", vmucard_pro_id("MK-51052", "20001010", id, sizeof(id)) && !strcmp(id, "MK51052"));
	check("Skies of Arcadia (PAL, Mar 6, 2001): MK5105250", vmucard_pro_id("MK-51052", "20010306", id, sizeof(id)) && !strcmp(id, "MK5105250"));
	check("an empty product number gives no id", !vmucard_pro_id("- -", NULL, id, sizeof(id)));
	check("too long for out gives no id", !vmucard_pro_id("ABCDEFGH", NULL, id, 8));
}

/* sides for the rule */
static VmuSide side(int hash, bool empty) {
	VmuSide s = { .present = true, .readable = true, .empty = empty };
	memset(s.hash, hash, 32);
	return s;
}

static void test_rule(void) {
	VmuSide none = { 0 }, a = side(1, false), b = side(2, false), c = side(3, false);
	VmuSide blank = side(9, true), blank2 = side(8, true);
	VmuSide broken = { .present = true, .readable = false };
	memset(broken.hash, 7, 32);
	uint8_t ha[32], hb[32], hblank[32];
	memset(ha, 1, 32), memset(hb, 2, 32), memset(hblank, 9, 32);

	check("neither side has the card: nothing", vmusync_decide(&none, &none, NULL) == VMUSYNC_NOTHING);
	check("the same both sides: nothing", vmusync_decide(&a, &a, NULL) == VMUSYNC_NOTHING);
	check("the same both sides, a record: nothing", vmusync_decide(&a, &a, hb) == VMUSYNC_NOTHING);
	check("only the Duo has it: to the VMU Pro", vmusync_decide(&a, &none, NULL) == VMUSYNC_TO_VMUPRO);
	check("only the VMU Pro has it: to the Duo", vmusync_decide(&none, &a, NULL) == VMUSYNC_TO_DUO);
	check("only the Duo has it, synced before: to the VMU Pro (nothing replaced)", vmusync_decide(&a, &none, ha) == VMUSYNC_TO_VMUPRO);
	check("the VMU Pro's is blank, never synced: to the VMU Pro", vmusync_decide(&a, &blank, NULL) == VMUSYNC_TO_VMUPRO);
	check("the Duo's is blank, never synced: to the Duo", vmusync_decide(&blank, &a, NULL) == VMUSYNC_TO_DUO);
	check("both blank, different: nothing", vmusync_decide(&blank, &blank2, NULL) == VMUSYNC_NOTHING);
	check("a blank and a missing card: nothing", vmusync_decide(&blank, &none, NULL) == VMUSYNC_NOTHING);
	check("never synced, both have saves: ask", vmusync_decide(&a, &b, NULL) == VMUSYNC_ASK);
	check("the Duo's unchanged since, the VMU Pro's changed: to the Duo", vmusync_decide(&a, &b, ha) == VMUSYNC_TO_DUO);
	check("the VMU Pro's unchanged since, the Duo's changed: to the VMU Pro", vmusync_decide(&a, &b, hb) == VMUSYNC_TO_VMUPRO);
	check("both changed since: ask", vmusync_decide(&a, &b, (uint8_t[32]) { 3 }) == VMUSYNC_ASK);
	check("both changed since (the record a third card): ask", vmusync_decide(&b, &c, ha) == VMUSYNC_ASK);
	check("the VMU Pro's emptied since the sync: ask, never wipe the Duo's saves", vmusync_decide(&a, &blank, ha) == VMUSYNC_ASK);
	check("the Duo's emptied since the sync: ask", vmusync_decide(&blank, &a, ha) == VMUSYNC_ASK);
	check("a blank card synced, then saves made on the Duo: to the VMU Pro", vmusync_decide(&a, &blank, hblank) == VMUSYNC_TO_VMUPRO);
	check("a blank card synced, then saves made on the VMU Pro: to the Duo", vmusync_decide(&blank, &a, hblank) == VMUSYNC_TO_DUO);
	check("the Duo's isn't a VMU card: unreadable", vmusync_decide(&broken, &a, NULL) == VMUSYNC_UNREADABLE);
	check("the VMU Pro's isn't a VMU card: unreadable", vmusync_decide(&a, &broken, ha) == VMUSYNC_UNREADABLE);
	check("an unreadable card alone: unreadable", vmusync_decide(&broken, &none, NULL) == VMUSYNC_UNREADABLE);
	check("the same unreadable bytes both sides: nothing", vmusync_decide(&broken, &broken, NULL) == VMUSYNC_NOTHING);

	/* sides from real bytes */
	static uint8_t c1[VMU_CARD_BYTES], c2[VMU_CARD_BYTES];
	format(c1);
	VmuSide s1, s2;
	vmusync_side(&s1, c1, sizeof(c1));
	check("a blank card's side: present, readable, empty", s1.present && s1.readable && s1.empty);
	memcpy(c2, c1, sizeof(c2));
	add_save(c2, "SONIC2___S01", "SONIC ADVENTURE2", 18, 2026, 12, 19, 0xA5);
	vmusync_side(&s2, c2, sizeof(c2));
	check("a card with a save: not empty, another hash", s2.readable && !s2.empty && memcmp(s1.hash, s2.hash, 32));
	vmusync_side(&s1, NULL, 0);
	check("no card: not present", !s1.present);
	c2[255 * VMU_BLOCK] = 0;
	vmusync_side(&s2, c2, sizeof(c2));
	check("a card with no root block: present, unreadable", s2.present && !s2.readable);
}

static char scratch[512];

static int count_files(const char* folder, const char* must_have) {
	DIR* d = opendir(folder);
	if (!d) return -1;
	int n = 0, found = must_have ? 0 : 1;
	struct dirent* e;
	while ((e = readdir(d)))
		if (e->d_name[0] != '.') {
			++n;
			if (must_have && !strcmp(e->d_name, must_have)) found = 1;
		}
	closedir(d);
	return found ? n : -n - 100;
}

static void test_records(void) {
	char path[600];
	snprintf(path, sizeof(path), "%s/records.txt", scratch);
	VmuSyncRecords* recs = calloc(1, sizeof(*recs));
	VmuSyncRecords* back = calloc(1, sizeof(*back));
	check("no records file: none, fine", vmusync_records_load(recs, path) && recs->count == 0);
	uint8_t h1[32], h2[32];
	for (int i = 0; i < 32; ++i) h1[i] = (uint8_t) i, h2[i] = (uint8_t) (255 - i);
	check("remember a card", vmusync_remember(recs, "MK51117-1", h1, 1797718500));
	check("remember another", vmusync_remember(recs, "T1204N-1", h2, 1797718600));
	check("remember the first again (updated, not added)", vmusync_remember(recs, "MK51117-1", h2, 1797718700) && recs->count == 2);
	vmusync_remember(recs, "MK51052-1", h1, 1);
	vmusync_forget(recs, "MK51052-1");
	check("a card forgotten, the others kept", recs->count == 2 && !vmusync_last(recs, "MK51052-1") && vmusync_last(recs, "T1204N-1"));
	check("a card named with a slash is refused", !vmusync_remember(recs, "../x", h1, 0));
	check("the records written", vmusync_records_save(recs, path));
	check("no temporary file left", access("records.txt.new", F_OK) != 0);
	check("the records read back", vmusync_records_load(back, path) && back->count == 2);
	const uint8_t* last = vmusync_last(back, "MK51117-1");
	check("the first card's hash, updated", last && !memcmp(last, h2, 32) && back->r[0].when == 1797718700);
	check("the second card's hash", (last = vmusync_last(back, "T1204N-1")) && !memcmp(last, h2, 32));
	check("a card never synced: no record", !vmusync_last(back, "MK51052-1"));

	FILE* f = fopen(path, "a");
	fprintf(f, "garbage\nMK51062-1 1234 99\n../up 0000000000000000000000000000000000000000000000000000000000000000 1\n"
	           "MK51052-1 zz00000000000000000000000000000000000000000000000000000000000000 1\n");
	fclose(f);
	check("lines it can't read are left out", vmusync_records_load(back, path) && back->count == 2);
	free(recs);
	free(back);
}

static void test_backups(void) {
	char dir[600], folder[700];
	snprintf(dir, sizeof(dir), "%s/backups", scratch);
	snprintf(folder, sizeof(folder), "%s/MK51117-1", dir);
	static uint8_t c[VMU_CARD_BYTES];
	format(c);
	time_t t0 = 1797718500; /* Dec 19, 2026, 22:15:00 UTC */
	char path[800];
	for (int i = 0; i < 7; ++i) {
		c[0] = (uint8_t) i;
		check("a backup written", vmusync_backup(dir, "MK51117-1", i & 1 ? "duo" : "vmupro", c, sizeof(c), t0 + 60 * i, VMUSYNC_KEEP));
	}
	check("five kept, the newest", count_files(folder, "20261219-222100-vmupro.vmu") == 5);
	snprintf(path, sizeof(path), "%s/20261219-221500-vmupro.vmu", folder);
	check("the oldest dropped", access(path, F_OK) != 0 && count_files(folder, "20261219-221700-vmupro.vmu") == 5);
	size_t len = 0;
	snprintf(path, sizeof(path), "%s/20261219-222000-duo.vmu", folder);
	uint8_t* b = read_file(path, &len);
	check("a backup holds the card's bytes", b && len == VMU_CARD_BYTES && b[0] == 5 && !memcmp(b + 1, c + 1, VMU_CARD_BYTES - 1));
	free(b);
	check("two in one second: the second a second on", vmusync_backup(dir, "MK51117-1", "vmupro", c, sizeof(c), t0 + 360, VMUSYNC_KEEP)
	                                                  && count_files(folder, "20261219-222101-vmupro.vmu") == 5);
	check("a card named with a slash is refused", !vmusync_backup(dir, "../MK51117-1", "duo", c, sizeof(c), t0, VMUSYNC_KEEP));
	/* the clock set back: what was just made is never the one dropped (it sorts first) */
	c[0] = 0x77;
	check("a backup made with the clock two days behind", vmusync_backup(dir, "MK51117-1", "duo-sync", c, sizeof(c), t0 - 172800, VMUSYNC_KEEP));
	check("it's there, and still five", count_files(folder, "20261217-221500-duo-sync.vmu") == 5);
	check("the oldest of the others went", count_files(folder, "20261219-221700-vmupro.vmu") < 0);
	/* those before a state are counted apart (#207) */
	for (int i = 0; i < 7; ++i) vmusync_backup(dir, "MK51117-1", VMUSYNC_STATE, c, sizeof(c), t0 + 3600 + i, VMUSYNC_KEEP);
	check("seven states loaded: five of theirs kept, the sync's five too", count_files(folder, "20261219-222000-duo.vmu") == 10);
	vmusync_backup(dir, "MK51117-2", "vmupro-sync", c, sizeof(c), t0 + 7200, VMUSYNC_KEEP);
	snprintf(path, sizeof(path), "%s/notes.vmu", folder);
	FILE* f = fopen(path, "w");
	fclose(f);
	static VmuBackup b2[40];
	int n = vmusync_backups(dir, "MK51117", b2, 40);
	check("the game's backups, all its channels', without a file that isn't one", n == 11);
	check("the newest first: channel 2's", b2[0].channel == 2 && b2[0].when == t0 + 7200 && !strcmp(b2[0].kind, "vmupro-sync"));
	check("then a state's", b2[1].channel == 1 && b2[1].when == t0 + 3606 && !strcmp(b2[1].kind, VMUSYNC_STATE));
	check("the oldest last", b2[10].when == t0 - 172800 && !strcmp(b2[10].kind, "duo-sync"));
	check("only as many as asked for", vmusync_backups(dir, "MK51117", b2, 3) <= 3);
	check("a game with none", vmusync_backups(dir, "MK51052", b2, 40) == 0);
	remove(path);
	snprintf(folder, sizeof(folder), "%s/T1204N-1", dir);
	check("each card its own folder", vmusync_backup(dir, "T1204N-1", "vmupro", c, sizeof(c), t0, VMUSYNC_KEEP)
	                                    && count_files(folder, NULL) == 1);
}

/* the VMU Pro app's side, on the PC: POSIX's files for the firmware's */
static char sdcard[600];
static bool posix_exists(const char* path) { return access(path, F_OK) == 0; }
static long posix_size(const char* path) {
	struct stat st;
	return stat(path, &st) == 0 ? (long) st.st_size : -1;
}
static void posix_make_folder(const char* path) { mkdir(path, 0755); }

static void* app_thread(void* arg) {
	int listener = (int) (intptr_t) arg;
	static uint8_t buf[SYNC_MSG_MAX], back[SYNC_CARD_BYTES];
	SyncHost host = { sdcard, posix_exists, posix_size, posix_make_folder, NULL, NULL };
	for (;;) {
		int c = accept(listener, NULL, NULL);
		if (c < 0) return NULL;
		sync_serve(c, &host, buf, back);
		close(c);
	}
}

/* a VMU Pro whose Wi-Fi goes halfway through a card */
static void* half_thread(void* arg) {
	int c = accept((int) (intptr_t) arg, NULL, NULL);
	static uint8_t buf[4096];
	size_t got = 0;
	const char hello[] = "retrods-sync 1 test";
	uint8_t head[8];
	if (recv(c, head, 5, MSG_WAITALL) == 5) { /* (the hello, answered as the app does: sync_proto.h) */
		uint8_t back[5] = { 'h', sizeof(hello) - 1, 0, 0, 0 };
		send(c, back, 5, MSG_NOSIGNAL), send(c, hello, sizeof(hello) - 1, MSG_NOSIGNAL);
	}
	while (got < VMU_CARD_BYTES / 2) {
		ssize_t n = recv(c, buf, sizeof(buf), 0);
		if (n <= 0) break;
		got += (size_t) n;
	}
	close(c);
	return NULL;
}

static void test_link(void) {
	snprintf(sdcard, sizeof(sdcard), "%s/sdcard", scratch);
	mkdir(sdcard, 0755);

	SyncHost host = { "/sdcard", posix_exists, posix_size, posix_make_folder, NULL, NULL };
	char path[200], folder[160];
	uint32_t at;
	check("a card's path", sync_card_path(&host, (const uint8_t*) "\x07MK51117\x01", 9, path, sizeof(path), folder, sizeof(folder), &at)
	                           && !strcmp(path, "/sdcard/Dreamcast/MK51117/MK51117-1.vmu") && !strcmp(folder, "/sdcard/Dreamcast/MK51117") && at == 9);
	check("channel 12's path", sync_card_path(&host, (const uint8_t*) "\x06T1204N\x0c", 8, path, sizeof(path), folder, sizeof(folder), &at)
	                               && !strcmp(path, "/sdcard/Dreamcast/T1204N/T1204N-12.vmu"));
	check("an id with a dash is refused", !sync_card_path(&host, (const uint8_t*) "\x08MK-51117\x01", 10, path, sizeof(path), folder, sizeof(folder), &at));
	check("an id going up a folder is refused", !sync_card_path(&host, (const uint8_t*) "\x02..\x01", 4, path, sizeof(path), folder, sizeof(folder), &at));
	check("channel 0 is refused", !sync_card_path(&host, (const uint8_t*) "\x07MK51117\x00", 9, path, sizeof(path), folder, sizeof(folder), &at));
	check("channel 100 is refused", !sync_card_path(&host, (const uint8_t*) "\x07MK51117\x64", 9, path, sizeof(path), folder, sizeof(folder), &at));
	check("a name cut short is refused", !sync_card_path(&host, (const uint8_t*) "\x07MK51117", 8, path, sizeof(path), folder, sizeof(folder), &at));

	int listener = socket(AF_INET, SOCK_STREAM, 0);
	struct sockaddr_in me = { .sin_family = AF_INET, .sin_addr.s_addr = htonl(INADDR_LOOPBACK) };
	socklen_t len = sizeof(me);
	if (bind(listener, (struct sockaddr*) &me, sizeof(me)) != 0 || listen(listener, 4) != 0 || getsockname(listener, (struct sockaddr*) &me, &len) != 0) {
		check("a loopback port for the app", false);
		return;
	}
	int port = ntohs(me.sin_port);
	pthread_t t;
	pthread_create(&t, NULL, app_thread, (void*) (intptr_t) listener);
	pthread_detach(t);

	VmuPro v;
	check("connected to the app", vmupro_connect(&v, "127.0.0.1", port, 2000));
	check("it says it's RetroDS's", !strncmp(v.who, "retrods-sync 1", 14));
	check("a card that isn't there: size 0", vmupro_card_size(&v, "MK51117", 1) == 0 && !v.error[0]);
	static uint8_t c[VMU_CARD_BYTES], got[VMU_CARD_BYTES];
	check("a card that isn't there: not read, no error", !vmupro_card_get(&v, "MK51117", 1, got) && !v.error[0]);
	format(c);
	add_save(c, "SONIC2___S01", "SONIC ADVENTURE2", 18, 2026, 12, 19, 0xA5);
	check("a card written", vmupro_card_put(&v, "MK51117", 1, c));
	char file[800];
	snprintf(file, sizeof(file), "%s/Dreamcast/MK51117/MK51117-1.vmu", sdcard);
	size_t n = 0;
	uint8_t* on_card = read_file(file, &n);
	check("it's on the VMU Pro's card, byte for byte", on_card && n == VMU_CARD_BYTES && !memcmp(on_card, c, n));
	free(on_card);
	check("its size", vmupro_card_size(&v, "MK51117", 1) == VMU_CARD_BYTES);
	check("read back whole", vmupro_card_get(&v, "MK51117", 1, got) && !memcmp(got, c, sizeof(c)));
	static uint8_t zeros[VMU_CARD_BYTES];
	check("128 KB that aren't a VMU card: refused", !vmupro_card_put(&v, "MK51117", 2, zeros) && strstr(v.error, "refused"));
	snprintf(file, sizeof(file), "%s/Dreamcast/MK51117/MK51117-2.vmu", sdcard);
	check("and nothing written", access(file, F_OK) != 0);
	check("an id with a dash: refused by the app", !vmupro_card_put(&v, "MK-5111", 1, c) && strstr(v.error, "refused"));
	check("still connected after refusals", vmupro_card_size(&v, "MK51117", 1) == VMU_CARD_BYTES);
	check("an id too long: refused here", vmupro_card_size(&v, "ABCDEFGHIJKLMNOP", 1) == -1 && v.error[0]);
	vmupro_close(&v);
	check("closed", v.sock < 0);
	check("connected again", vmupro_connect(&v, "127.0.0.1", port, 2000) && vmupro_card_size(&v, "MK51117", 1) == VMU_CARD_BYTES);
	vmupro_close(&v);
	check("not an address: refused", !vmupro_connect(&v, "vmupro.local", port, 500) && strstr(v.error, "address"));

	/* the connection gone halfway through a card: not written, whatever got there (a move waits for the yes, #207) */
	int broken = socket(AF_INET, SOCK_STREAM, 0);
	struct sockaddr_in h = { .sin_family = AF_INET, .sin_addr.s_addr = htonl(INADDR_LOOPBACK) };
	len = sizeof(h);
	bind(broken, (struct sockaddr*) &h, sizeof(h)), listen(broken, 1), getsockname(broken, (struct sockaddr*) &h, &len);
	pthread_create(&t, NULL, half_thread, (void*) (intptr_t) broken);
	check("connected to one that will drop", vmupro_connect(&v, "127.0.0.1", ntohs(h.sin_port), 2000));
	check("the connection gone halfway through a card: it says not written", !vmupro_card_put(&v, "MK51117", 1, c) && v.error[0]);
	pthread_join(t, NULL);
	vmupro_close(&v), close(broken);

	/* nothing listening there */
	int gone = socket(AF_INET, SOCK_STREAM, 0);
	struct sockaddr_in g = { .sin_family = AF_INET, .sin_addr.s_addr = htonl(INADDR_LOOPBACK) };
	len = sizeof(g);
	bind(gone, (struct sockaddr*) &g, sizeof(g));
	getsockname(gone, (struct sockaddr*) &g, &len);
	close(gone);
	check("no app there: not connected, said why", !vmupro_connect(&v, "127.0.0.1", ntohs(g.sin_port), 500) && strstr(v.error, "no answer"));
}

/* the owner's cards from the device test, when they're here */
static void test_real(const char* cards) {
	char p1[4200], p2[4200];
	snprintf(p1, sizeof(p1), "%s/flycast-cards/MK-51117.A1.bin", cards);
	snprintf(p2, sizeof(p2), "%s/vmupro-roundtrip/RDSTEST-1.vmu", cards);
	size_t l1 = 0, l2 = 0;
	uint8_t* flycast = read_file(p1, &l1);
	uint8_t* back = read_file(p2, &l2);
	if (!flycast || !back) {
		printf("skipped: the real cards (%s, %s)\n", flycast ? "here" : p1, back ? "here" : p2);
		free(flycast), free(back);
		return;
	}
	vmucard_read(flycast, l1, &card);
	check("Flycast's Sonic Adventure 2 card reads", card.ok);
	check("it has its one save", card.count == 1 && !strcmp(card.files[0].name, "SONIC2___S01") && card.files[0].blocks == 18);
	uint32_t icon[VMU_ICON * VMU_ICON];
	int opaque = 0, colours = 0;
	uint32_t seen[16];
	if (vmucard_icon(flycast, l1, &card.files[0], icon))
		for (int i = 0; i < VMU_ICON * VMU_ICON; ++i) {
			opaque += (icon[i] & 255) == 255;
			int k = 0;
			while (k < colours && seen[k] != icon[i]) ++k;
			if (k == colours && colours < 16) seen[colours++] = icon[i];
		}
	check("its long description", !strcmp(card.files[0].desc, "SONIC ADVENTURE 2 / Main File"));
	check("its icon: mostly opaque, several colours", opaque > 300 && colours >= 4);
	printf("  its icon: %d of 1024 pixels opaque, %d colours\n", opaque, colours);
	printf("  Flycast's card: %s, \"%s\", %d blocks, %04d-%02d-%02d %02d:%02d\n", card.files[0].name, card.files[0].title,
	       card.files[0].blocks, card.files[0].year, card.files[0].month, card.files[0].day, card.files[0].hour, card.files[0].minute);
	vmucard_read(back, l2, &card);
	check("the card back from the Dreamcast reads", card.ok);
	bool s1 = false, s2 = false;
	for (int i = 0; i < card.count; ++i) {
		s1 |= !strcmp(card.files[i].name, "SONIC2___S01");
		s2 |= !strcmp(card.files[i].name, "SONIC2___S02");
	}
	check("it has both saves", card.count == 2 && s1 && s2);
	VmuSide duo, pro;
	vmusync_side(&duo, flycast, l1);
	vmusync_side(&pro, back, l2);
	check("synced from the Duo, saved on the Dreamcast: back to the Duo", vmusync_decide(&duo, &pro, duo.hash) == VMUSYNC_TO_DUO);

	/* the organizer's copy against the console's own: the second save
	 * copied onto Flycast's card gives the card the Dreamcast wrote */
	static uint8_t made[VMU_CARD_BYTES];
	memcpy(made, flycast, VMU_CARD_BYTES);
	vmucard_read(back, l2, &card);
	int s2i = -1;
	for (int i = 0; i < card.count; ++i)
		if (!strcmp(card.files[i].name, "SONIC2___S02")) s2i = i;
	check("the second save copied onto Flycast's card", s2i >= 0 && vmucard_copy(back, &card.files[s2i], made) == VMUCARD_OK);
	int differ = 0;
	for (int i = 0; i < VMU_CARD_BYTES; ++i) differ += made[i] != back[i];
	check("it gives the card the Dreamcast wrote, byte for byte", differ == 0);
	if (differ) printf("  %d bytes differ\n", differ);
	check("copied again: the same name is refused", vmucard_copy(back, &card.files[s2i], made) == VMUCARD_SAME_NAME);
	/* and deleted again: Flycast's card as it was, but for the bytes a delete leaves */
	vmucard_read(made, VMU_CARD_BYTES, &card);
	int k2 = -1;
	for (int i = 0; i < card.count; ++i)
		if (!strcmp(card.files[i].name, "SONIC2___S02")) k2 = i;
	check("the second save deleted", k2 >= 0 && vmucard_delete(made, &card.files[k2]) == VMUCARD_OK);
	vmucard_read(made, VMU_CARD_BYTES, &card);
	check("one save left, 182 blocks free", card.ok && card.count == 1 && card.free_blocks == 182);
	check("its block table and directory as Flycast's were", !memcmp(made + 241 * VMU_BLOCK, flycast + 241 * VMU_BLOCK, 15 * VMU_BLOCK));
	free(flycast), free(back);
}

int main(int argc, char** argv) {
	/* (the real cards' folder, before this moves to its scratch folder) */
	char cards[4096];
	if (!realpath(argc > 1 ? argv[1] : "../test-data/dreamcast", cards)) snprintf(cards, sizeof(cards), "%s", argc > 1 ? argv[1] : "../test-data/dreamcast");
	snprintf(scratch, sizeof(scratch), "/tmp/retrods-test-vmu-XXXXXX");
	const char* tmpdir = getenv("TMPDIR");
	if (tmpdir && *tmpdir) snprintf(scratch, sizeof(scratch), "%s/retrods-test-vmu-XXXXXX", tmpdir);
	if (!mkdtemp(scratch)) {
		printf("FAIL no scratch folder\n");
		return 1;
	}
	if (chdir(scratch) != 0) return 1;

	test_cards();
	test_rule();
	test_records();
	test_backups();
	test_link();
	test_real(cards);

	char rm[600];
	snprintf(rm, sizeof(rm), "rm -rf '%s'", scratch);
	if (system(rm) != 0) printf("(the scratch folder %s is left)\n", scratch);
	printf("%d passed, %d failed\n", passes, fails);
	return fails ? 1 : 0;
}
