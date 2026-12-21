/* RetroDS M0 harness: two instances of a libretro core, driven by a script.
 *
 *   retrods-harness CORE ROM OUTDIR SCRIPT
 *
 * ROM may be a PlayStation disc (.cue, .chd, .pbp) with its core (SwanStation): then
 * only instance A runs, and RETRODS_BIOS_DIR names the BIOS folder.
 *
 * CORE is copied to OUTDIR/core-a.so and OUTDIR/core-b.so so the two
 * instances (A: the live game, B: the hidden copy) get separate globals.
 * Each has its own data directory (OUTDIR/a, OUTDIR/b) for SRAM.
 *
 * Script: one command per line, '#' comments. Prefix a command with "b " to
 * run it on instance B (default A).
 *   wait N                 run N frames, no keys
 *   hold KEYS N            hold KEYS for N frames (A B X Y L R START SELECT
 *                          UP DOWN LEFT RIGHT, joined with '+'; '-' none)
 *   tap KEYS [COUNT]       press 3 frames, release 9, COUNT times
 *   until ADDR:VAL[:MASK] ... [max=N] [keys=KEYS]
 *                          run frames (KEYS held, else none) until every
 *                          condition holds (hex; a MASK above FF reads 16
 *                          bits), at most N frames (600). If they don't in
 *                          time the script stops there and the harness
 *                          exits 3: a script that has drifted fails
 *                          instead of going on to take a wrong picture
 *   shot NAME              OUTDIR/NAME.png of the current picture
 *   save NAME / load NAME  OUTDIR/NAME.state (a path with '/' as it is;
 *                          loading also takes RetroArch state files)
 *   peek ADDR [LEN]        print LEN bytes (hex SNES address: 7E0998)
 *   hide LINES X Y         SNES (the bsnes patch): layer 3 left out of the
 *                          first LINES lines, the sprite at (X, Y) (hex) too
 *   poke ADDR LEN VAL      write 1 or 2 bytes
 *   ff6 part               Final Fantasy VI (src/ff6.c): which part of the
 *                          game runs (field, world map, battle, menu, other)
 *   ff6 battle             its battle menu: open, menu, slot, cursor, commands
 *   ff6 cmd ROW / target T / row I   FF6-3: a tap: the menu's cursor written, then A
 *   ff6 list               the open Magic / Item list as the second screen reads it
 *   ff6 menu NAME          FF6-5: the party screen RetroDS draws (src/ff6.c),
 *                          from A's RAM and the ROM: NAME.png, 256 x 224
 *   ff6 battlepic NAME     FF6-2: the battle screen RetroDS draws, NAME.png
 *   ff6 page               the battle page as the app's play session shows it
 *                          (src/ff6.c's Ff6Play, run after every frame from
 *                          the first of these commands on), as text: which
 *                          page, every button (what a tap on it is, its
 *                          label, greyed, the game's hand), the party; and
 *                          the game's own menu state beside it
 *   ff6 touch WHAT [N]     FF6-3: a tap as the app's, on a button of the page
 *                          as drawn (command K, enemy N, party S, row I,
 *                          esper, back, status, rowcmd, def, up, down) or at
 *                          `xy X Y`; then frames until its presses have played
 *   ff6 tapnow WHAT [N]    the same tap, the script going on at once
 *   ff6 hold up|down N     a finger held N frames on a list's page arrow
 *                          (FF6-2: the pages go on)
 *   ff6 trace N [KEYS]     N frames (KEYS held), a line each: the game's menu
 *                          queue ($7BC2...) and the page shown
 *   ff6 until PART [MAX] [KEYS]   frames till the game is in PART (field,
 *                          world, walk: either, battle, menu, other); exits 3
 *                          after MAX (3000). KEYS: held 40 frames, then A
 *                          tapped, again and again meanwhile (the opening's
 *                          walk and messages)
 *   ff6 turn SLOT [MAX]    frames till it's SLOT's turn (0 to 3), anyone whose
 *                          turn comes first defending; exits 3 after MAX (6000)
 *   ff6 action             the action the battle menu last finished choosing
 *                          (whose, the command, the attack, the targets)
 *   ff6 header             what's being done, as the target page names it
 *   ff6 fight F [KIND]     the harness only: from the field or the world map,
 *                          walk till the game picks a random battle and give
 *                          it formation F (a number; -: its own) before the
 *                          battle program reads it; KIND front, back, pincer
 *                          or side forces the battle's type (USA 1.0). Waits
 *                          till the battle is up; exits 3 if none came
 *   ff6 atfight ADDR VAL   the harness only: a byte (hex) the next `ff6 fight`
 *                          writes with its formation, before the battle
 *                          program reads the battle's setup (the Veldt's flag
 *                          0011E4 02; the Colosseum's 000205 to 000208)
 *   ff6 march [NAME]       FF6-7: whether the opening's march is on; with it on,
 *                          RetroDS's own drawing of its ground against the
 *                          game's picture on the game's own lines 150 to 223
 *                          (below the haze: the armors and the snow are the
 *                          only difference), and OUTDIR/NAME.png: the game's
 *                          picture with the ground carried on 224 lines below
 *   ff6 title [NAME]       FF6-8: whether the title's sky is on; with it on,
 *                          RetroDS's own drawing of the title's picture
 *                          against the game's on the game's own lines (not
 *                          compared: the logo's band, lines 60 to 131, while
 *                          the logo is up, and the sprites' boxes: the
 *                          copyright lines, the bolts, the town's lights),
 *                          and OUTDIR/NAME.png: the game's picture with the
 *                          sky carried on 224 lines above and 224 below
 *   ff6 titlerun N [KEYS]  N frames (KEYS held), the same comparison after
 *                          every one: the frames it was on, those exactly
 *                          the game's, the frames the palette changed in
 *                          (the lightning, the fades)
 *   ff6 fieldrun N [KEYS] [NAME] [tap]  issue #151: N frames (KEYS held, - none;
 *                          with `tap` pressed 3 frames in every 60), and
 *                          after every one in the field program RetroDS's
 *                          drawing of the field's picture against the
 *                          game's, on the game's own lines that show the
 *                          map (not the lines a dialogue or the narration's
 *                          words take over), with the map's people and
 *                          without; the sprites RetroDS works out from the
 *                          object table against the game's own sprite
 *                          table; a line for each map. NAME: the worst
 *                          frame of each map as OUTDIR/NAME-MAP.png (the
 *                          game's, RetroDS's, where they differ)
 *   ff6 fieldobjs N [KEYS] [tap]  issue #151: N frames, and for each map a line for
 *                          each object the game has on it: the frames it
 *                          was on the game's own screen and off it, whether
 *                          it moved and changed pose while off it, whether
 *                          its art in video memory was then what the same
 *                          pose's is on screen, and the frames it stood on
 *                          the lines a second screen would show (the Duo's:
 *                          224 lines from 82 past the game's edge)
 *   ff6 field NAME [ABOVE BELOW]  issue #151: OUTDIR/NAME.png, the game's
 *                          picture with the field carried on ABOVE lines
 *                          over it and BELOW under it (224 each), the
 *                          people too; NAME-bg.png without them, and
 *                          NAME-staged.png with them as RetroDS stages
 *                          them past the game's screen (FF6_FIELD_STAGED)
 *   ff6 event ADDR         the harness only: start the event script at ADDR
 *                          (hex, CA0F4B) the way the field does when the
 *                          party steps on a trigger (C0/480C: the pointer,
 *                          the stack with NoEvent at its bottom, the party
 *                          object "activated"), so its return gives control
 *                          back. From a state where the player walks
 *   ff6 status SLOT NAME   a status asked for on a character in battle, as
 *                          the game's own effects ask (imp, berserk, muddled,
 *                          sleep, stop, zombie, petrify, wound, morph, ...)
 *   ff6 text               the game's own battle windows (their text in video
 *                          memory) against what RetroDS reads and draws: the
 *                          party's names and HP, the commands, the enemies'
 *                          names, the open list's rows (ff6 soak checks it
 *                          every frame: a difference that holds 45 frames)
 *   ff6 where              outside battle: the program running, the field's
 *                          event script pointer, its control and menu flags,
 *                          the countdown timer, whether the party screen shows
 *   ff6 monhp PCT          the harness only: every monster on the field given
 *                          PCT percent of its most HP (a script's "HP below"
 *                          moments, its last words)
 *   ff6 episodes NAME      from now on, each run of battle frames in which
 *                          the party's list doesn't cover the game screen's
 *                          windows (FF6-2: nothing recognized there, the
 *                          dialogue window, a battle starting) is printed
 *                          when it ends (the formation, the frames, why,
 *                          the menu queue, the graphics script's command)
 *                          and its middle frame saved as NAME-K.png; and a
 *                          line for each staging command the battle's
 *                          graphics script runs ("ff6 gfx": dialogue,
 *                          battle events, monsters entering and leaving)
 *   ff6 soak FRAMES SEED   FRAMES of battle (or till it ends) with seeded
 *                          random taps and pad presses as the app takes them,
 *                          checked after every frame: the page is the game's
 *                          menu's, a button tapped at its middle is that
 *                          button, a tapped command opens its own menu, no
 *                          write off FF6-3's list, no name from past its
 *                          table, no state past the game's; exits 4 on any
 *   cheat CODE|off         give the core a cheat code as the app does
 *                          (emu_cheats_add: "06c64c=d0?80"); off: none
 *   sram OFFSET VAL        write a byte of the battery save's memory (hex), as
 *                          the game saving would (its file is written as the app
 *                          writes it: checked each 30 frames, and on closing)
 *   pokefile ADDR FILE [OFF LEN]  write FILE's bytes (LEN from OFF, else all)
 *                          from ADDR (Final Fantasy VI: a save slot's block
 *                          into $1600 for its party in the menu)
 *   dumpram NAME           OUTDIR/NAME.ram: the 128 KB of work RAM
 *   dumpvram NAME          OUTDIR/NAME.vram: the 64 KB of video RAM
 *   runahead KEYS [FRAMES] run-ahead (emu_frame_ahead, #135) at 1 and 2
 *                          frames against none, each from the same moment:
 *                          FRAMES (600) with KEYS and the pad's directions
 *                          by turns, and after every frame the real frame's
 *                          memory, video memory, picture and sound compared
 *                          (they must be the same: "DIFFERENT" if not), and
 *                          the states at the end; then KEYS pressed and
 *                          held, and the frames until the picture shown
 *                          differs from the one with nothing pressed. A
 *                          script with it opens the copies with their
 *                          sound on, and should run nothing before it but
 *                          `load` (see runahead_cmd)
 *   states N [KEYS]        #183: N frames (KEYS held), and after each the
 *                          state taken and loaded back both ways RetroDS
 *                          loads one: as a state file (Load state,
 *                          Continue) and as run-ahead and rewind do (the
 *                          same instance). Stops at the first refused
 *                          (SwanStation then resets the console)
 *   rewind N [KEYS]        #183: rewind as the app keeps it (emu_rewind_*):
 *                          N frames (KEYS held), each recorded, then N steps
 *                          back, each of which must load; then the game's
 *                          memory and video memory against before the first
 *   copy                   A's state into B (timed)
 *   mapcap NAME [opts]     copy A into B, press a button on B and run B
 *                          until the screen is up and settled; writes
 *                          NAME-a.png (A, untouched) and NAME-b.png (B).
 *                          opts (key=value): press=START hold=4
 *                          until=ADDR:VAL[:MASK] (up to 4, all must hold)
 *                          stable=8 maxdiff=64 max=600 blind=1 (frames
 *                          before `until` holds run without drawing)
 *                          verbose=1 (pixels changed, frame by frame)
 *   smmap NAME [VX VY|game|page]  Super Metroid's map as RetroDS draws it
 *                          (src/smmap.c), from A's RAM: NAME.png, 256 x
 *                          178, at the view given, the game's own ($B1,
 *                          $B3: its pause screen, the blinking as on its
 *                          picture) or where RetroDS rests it; or its
 *                          equipment page
 *   smtoggle CAT INDEX     Super Metroid: switch an item on or off as
 *                          the drawn equipment page does (src/smmap.c:
 *                          CAT 1 beams, 2 suit / misc., 3 boots)
 *   alttp on|off           A Link to the Past (src/alttp.c): read A's RAM
 *                          after every frame from now on (the map takes the
 *                          ground on screen as the app would)
 *   alttp items NAME       the items screen as the second screen shows it
 *   alttp map NAME ZOOM X Y W H   the world map Link is in, W x H shown
 *                          pixels from world pixel (X, Y) at ZOOM (1, 2, 4)
 *   alttp dungeon NAME [FLOOR]   the dungeon map Link is in (FLOOR at
 *                          the top, else as the game opens it)
 *   alttp piece NAME W I L   the map's piece I of world W at level L as
 *                          the app's GPU map draws it (NAME.png)
 *   alttp seen NAME W GX GY GW GH   the seen squares of world W, GW x GH
 *                          of them from square (GX, GY), a pixel each
 *                          (white: seen)
 *   alttp goals            the world map's markers shown now (ALTTP-11)
 *   alttp marker NAME      Link's marker on the map (32 x 32, its middle at
 *                          Link's place) and where it goes on the picture
 *   alttp select ITEM      select Y item ITEM (1 bow ... 20 mirror) as a
 *                          tap on the items screen would
 *   alttp offlist          a write off the game's list (the module's
 *                          $7E0010): emu_apply must refuse it, nothing written
 *   alttp take             take the ground on screen now, whatever the game
 *                          is doing
 *   alttp save PATH / alttp load PATH   the seen record
 *   alttp merge PATH       a saved record merged into the one held (as
 *                          loading a state with one does)
 *   smw levels             Super Mario World (src/smw.c): every level with
 *                          an exit to record, in the list's order
 *   smw list NAME [W H]    the collection page as the second screen shows
 *                          it (NAME.png, W x H of the game's pixels,
 *                          480 x 270 unless given) from A's memory, and
 *                          its rows as text
 *   smw enter TRANSLEVEL   RetroDS's own record: this level entered (hex)
 *   smw level NAME [W H]   the level page as the second screen shows it
 *                          (NAME.png), and where its pieces are
 *   disc [NAME]            a PlayStation disc as RetroDS reads it itself
 *                          (src/disc.c, any of .cue, .chd, .pbp): its code,
 *                          its boot program (name, size, CRC32) and
 *                          Symphony of the Night's logo (size, CRC32 of its
 *                          RGBA; NAME.png when NAME is given)
 *   ra hash                RetroAchievements: the game's hash (src/ra_game.c)
 *   ra peek ADDR [LEN]     LEN bytes of memory as the achievements address
 *                          it (hex: SNES 0 work RAM, 20000 save RAM; PSX 0
 *                          RAM, 200000 scratchpad)
 *   ra load PATCH          rcheevos' client with an offline server: signs in
 *                          as a made-up user and loads the game from PATCH
 *                          (an achievementsets response: the set as JSON);
 *                          from now on it runs after each of A's frames and
 *                          prints each unlock ("ra: unlocked ID at frame N")
 *   ra list                each achievement's state (and progress)
 *   bench [FRAMES]         the M0 measurements (git show 25d462c:docs/M0-results.md)
 *   context N              savestate context for both (0 normal,
 *                          1 runahead same instance, 2 same binary)
 *   pattern N              bench's input: 0 none, 1 right/left/jump/stand
 *                          30 frames each (default), 2 right held, 3 as 1
 *                          but changing 15 frames off the serializes
 *   keysfirst 0|1          bench serializes A with emu_state_save_live
 *                          (the next frame's keys given first) or not (0,
 *                          the default, shows the problem it fixes)
 */
#include "../src/emu.h"
#include "../src/libretro.h"
#include "../src/ra_game.h"
#include "../src/alttp.h"
#include "../src/smmap.h"
#include "../src/smw.h"
#include "../src/yi.h"
#include "../src/sotn.h"
#include "../src/ff6.h"
#include "../src/disc.h"

#include "rc_client.h"

#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>

static const char* outDir;
static Emu inst[2];

static double now_ms(void) {
	struct timespec t;
	clock_gettime(CLOCK_MONOTONIC, &t);
	return t.tv_sec * 1e3 + t.tv_nsec / 1e6;
}

static void out_path(char* buf, size_t n, const char* name, const char* ext) {
	if (strchr(name, '/')) snprintf(buf, n, "%s", name);
	else snprintf(buf, n, "%s/%s%s", outDir, name, ext);
}

static uint32_t parse_keys(const char* s) {
	static const struct { const char* name; uint32_t bit; } names[] = {
		{ "A", K_A }, { "B", K_B }, { "X", K_X }, { "Y", K_Y }, { "L", K_L }, { "R", K_R },
		{ "START", K_START }, { "SELECT", K_SELECT },
		{ "UP", K_UP }, { "DOWN", K_DOWN }, { "LEFT", K_LEFT }, { "RIGHT", K_RIGHT },
	};
	uint32_t keys = 0;
	char tmp[128];
	snprintf(tmp, sizeof tmp, "%s", s);
	char* save = NULL;
	for (char* tok = strtok_r(tmp, "+", &save); tok; tok = strtok_r(NULL, "+", &save)) {
		if (!strcmp(tok, "-")) continue;
		bool found = false;
		for (size_t i = 0; i < sizeof names / sizeof *names; ++i) {
			if (!strcmp(tok, names[i].name)) keys |= names[i].bit, found = true;
		}
		if (!found) fprintf(stderr, "unknown key %s\n", tok);
	}
	return keys;
}

static void disc_cmd(const char* discPath, const char* name) {
	char code[32] = "", boot[64] = "";
	size_t n = 0;
	printf("disc code %s\n", disc_code(discPath, code, sizeof code) ? code : "(none)");
	uint8_t* exe = disc_boot_program(discPath, boot, sizeof boot, &n);
	printf("disc boot %s %zu %08X\n", exe ? boot : "(none)", n, exe ? emu_crc32(0, exe, n) : 0);
	free(exe);
	int w = 0, h = 0;
	uint8_t* logo = sotn_disc_logo(discPath, &w, &h);
	printf("disc logo %dx%d %08X\n", w, h, logo ? emu_crc32(0, logo, (size_t) w * h * 4) : 0);
	if (logo && name && *name) {
		char path[1200];
		out_path(path, sizeof path, name, ".png");
		if (!write_png(path, (const uint32_t*) logo, w, h, w)) fprintf(stderr, "can't write %s\n", path);
	}
	free(logo);
}

static void shot(Emu* e, const char* name) {
	char path[1200];
	out_path(path, sizeof path, name, ".png");
	if (!write_png(path, e->fb, e->w, e->h, e->w)) fprintf(stderr, "can't write %s\n", path);
	else printf("shot %s (%dx%d)\n", path, e->w, e->h);
}

/* ---- Yoshi's Island (src/yi.c, YI-1 and on) ----
 *   yi art                the hidden copy's runs (YI-7) on a third copy:
 *                         OUTDIR/yi-glyphs.png, then A's battery save's file
 *                         being played: OUTDIR/yi-panels.png (timed)
 *   yi map NAME [WORLD [SCORES [CARD [black]]]]  the overworld page from A
 *   yi level NAME [black] the level page from A (1920 x 1080)
 *   yi save               A's battery save's three files as yi_file reads them
 *   yi state              A's state as yi_state reads it
 *   yi cover NAME         YI-14's cover from A's picture (no logo) */
static Yi* yiArt;
static uint32_t* yiPanels;
static int yiWorlds;
static void yi_cmd(Emu* a, const char* romPath, const char* sub, const char* s2, const char* s3, const char* s4, const char* s5) {
	char path[1200];
	if (!strcmp(sub, "art")) {
		size_t gn = (size_t) YI_FW * YI_FH * YI_GLYPH_PLATES;
		uint32_t* g = malloc(gn * 4);
		Emu e = { 0 };
		out_path(path, sizeof path, "yi-art", ".srm");
		double t0 = now_ms();
		bool ok = g && yi_art_save(path) && emu_open(&e, romPath, path, false) && yi_run_glyphs(&e, g, NULL, NULL);
		emu_close(&e);
		printf("yi art: glyphs %s in %.0f ms\n", ok ? "made" : "NOT made", now_ms() - t0);
		if (!ok) return;
		out_path(path, sizeof path, "yi-glyphs", ".png");
		write_png(path, g, YI_FW, YI_FH * YI_GLYPH_PLATES, YI_FW);
		yi_free(yiArt);
		yiArt = yi_new(g);
		free(g);
		printf("yi art: glyphs %s\n", yiArt ? "check out" : "DON'T check out");
		size_t sn = 0;
		uint8_t* sr = emu_memory(a, EMU_MEM_SRAM, &sn);
		out_path(path, sizeof path, "yi-player", ".srm");
		FILE* f = sr ? fopen(path, "wb") : NULL;
		if (f) fwrite(sr, 1, sn, f), fclose(f);
		/* (A's state, as the app hands the hidden copy the game's: yi art boot boots instead) */
		void* yiState = NULL;
		if (strcmp(s2, "boot")) {
			yiState = malloc(emu_state_size(a));
			if (yiState && !emu_state_save_live(a, 0, yiState)) free(yiState), yiState = NULL;
		}
		size_t pn = (size_t) YI_FW * YI_PANEL_H * 12;
		free(yiPanels);
		yiPanels = calloc(pn, 4);
		Emu p = { 0 };
		YiState st;
		size_t wn = 0;
		const uint8_t* wr = emu_memory(a, EMU_MEM_WRAM, &wn);
		yi_state(wr, wn, &st);
		t0 = now_ms();
		ok = emu_open(&p, romPath, path, false) && yi_run_panels(&p, st.file, st.world, yiState, yiPanels, &yiWorlds, NULL, NULL);
		emu_close(&p);
		printf("yi art: panels %s (worlds %02X, file %d) in %.0f ms\n", ok ? "made" : "NOT made", yiWorlds, st.file + 1, now_ms() - t0);
		free(yiState);
		if (!ok) return;
		out_path(path, sizeof path, "yi-panels", ".png");
		write_png(path, yiPanels, YI_FW, YI_PANEL_H * 12, YI_FW);
		if (yiArt) yi_set_panels(yiArt, yiPanels, yiWorlds);
		return;
	}
	if (!strcmp(sub, "save")) {
		/* yi save: each file of A's battery save as yi_file reads it */
		size_t sn = 0;
		uint8_t* sr = emu_memory(a, EMU_MEM_SRAM, &sn);
		for (int f = 0; f < 3; ++f) {
			YiFile yf;
			yi_file(sr, sn, f, &yf);
			printf("yi save %d used %d lives %d scores", f, yf.used, yf.lives);
			for (int i = 0; i < YI_STAGES; ++i) printf(" %02X", yf.score[i]);
			printf(" items");
			for (int i = 0; i < YI_ITEMS; ++i) printf(" %02X", yf.items[i]);
			printf("\n");
		}
		return;
	}
	if (!strcmp(sub, "state")) {
		/* yi state: A's state as yi_state reads it */
		size_t wn = 0, sn = 0;
		const uint8_t* wr = emu_memory(a, EMU_MEM_WRAM, &wn);
		const uint8_t* sr = emu_memory(a, EMU_MEM_SRAM, &sn);
		YiState st;
		yi_state(wr, wn, &st);
		st.eggs = yi_eggs(sr, sn);
		printf("yi state mode %02X map %d level %d world %d stage %d cursor %d file %d stars %d red %d flowers %d lives %d coins %d eggs %d pause %d items",
		       st.mode, st.map, st.level, st.world, st.stage, st.cursor, st.file, st.stars, st.red, st.flowers, st.lives, st.coins, st.eggs, st.pause);
		for (int i = 0; i < YI_ITEMS; ++i) printf(" %02X", st.items[i]);
		printf("\n");
		return;
	}
	if (!strcmp(sub, "cover")) {
		/* YI-14's cover from A's picture, without the logo: yi cover NAME */
		uint32_t* out = calloc((size_t) YI_FW * YI_COVER_H, 4);
		int lw = 0, lh = 0;
		yi_map_cover(a->fb, a->w, NULL, 0, 0, NULL, out);
		out_path(path, sizeof path, s2, ".png");
		write_png(path, out, YI_FW, YI_COVER_H, YI_FW);
		printf("yi cover %s (logo %dx%d)\n", path, lw, lh);
		free(out);
		return;
	}
	if (!yiArt) {
		printf("yi: run 'yi art' first\n");
		return;
	}
	size_t wn = 0, sn = 0;
	const uint8_t* w = emu_memory(a, EMU_MEM_WRAM, &wn);
	const uint8_t* sr = emu_memory(a, EMU_MEM_SRAM, &sn);
	YiState st;
	YiFile f;
	yi_state(w, wn, &st);
	st.eggs = yi_eggs(sr, sn);
	yi_file(sr, sn, st.file, &f);
	const int W = 1920, H = 1080;
	uint32_t* px = calloc((size_t) W * H, 4);
	YiView v = { .chalk = true, .world = st.world, .scores = false, .card = st.cursor < 10 ? st.cursor : -1, .hand = st.cursor, .tab = -1, .start = true };
	if (!strcmp(sub, "map")) {
		if (*s3) v.world = atoi(s3);
		if (*s4) v.scores = atoi(s4);
		if (*s5) v.card = atoi(s5);
		YiRun runs[YI_STAGES];
		memset(runs, 0xFF, sizeof runs);
		/* (a made-up run for the card's level, adding up to its score, to see the rows) */
		int stage = v.world * 12 + (v.card >= 0 ? v.card : 0), sc = f.score[stage] & 0x7F;
		if (f.score[stage] & 0x80) {
			int fl = sc >= 50 ? 5 : sc / 10, rest = sc - fl * 10, s = rest > 30 ? 30 : rest;
			runs[stage] = (YiRun) { (uint8_t) s, (uint8_t) (rest - s), (uint8_t) fl };
		}
		YiHits hits;
		yi_draw_map_page(yiArt, &st, &f, runs, &v, W, H, px, &hits);
	} else if (!strcmp(sub, "level")) {
		if (!strcmp(s3, "black")) v.chalk = false;
		YiHits hits;
		v.items = st.pause >= 0x0C;
		yi_draw_level_page(yiArt, &st, &f, &v, W, H, px, &hits);
	}
	out_path(path, sizeof path, s2, ".png");
	write_png(path, px, W, H, W);
	printf("yi %s %s: mode %02X world %d stage %d cursor %d file %d stars %d red %d flowers %d\n", sub, path, st.mode, st.world + 1, st.stage,
	       st.cursor, st.file + 1, st.stars, st.red, st.flowers);
	free(px);
}

/* ---- Super Mario World's collection page ---- */

static void frame(Emu* e, uint32_t keys);

static Smw* smw;
static uint8_t smwEntered[SMW_ENTERED];

static void smw_cmd(Emu* e, const char* romPath, const char* sub, const char* a, const char* b, const char* c) {
	if (!smw) {
		size_t n = 0;
		uint8_t* rom = emu_rom_read_played(romPath, &n, NULL, NULL, NULL);
		smw = rom ? smw_new(rom, n) : NULL;
		free(rom);
		if (!smw) {
			fprintf(stderr, "smw: not a ROM it knows\n");
			return;
		}
	}
	const SmwLevel* ls;
	int nl = smw_levels(smw, &ls);
	if (!strcmp(sub, "levels")) {
		int idx[SMW_TILES], n = 0;
		for (int i = 0; i < nl; ++i) {
			if (ls[i].order >= 0) idx[n++] = i;
		}
		for (int i = 1; i < n; ++i) {
			for (int k = i; k > 0 && ls[idx[k]].order < ls[idx[k - 1]].order; --k) {
				int t = idx[k];
				idx[k] = idx[k - 1], idx[k - 1] = t;
			}
		}
		for (int i = 0; i < n; ++i) {
			const SmwLevel* l = &ls[idx[i]];
			printf("smw level %02X map %d secret %d coins %d name", l->translevel, l->map, l->secret, l->coins);
			for (int k = 0; k < l->nameLen; ++k) printf(" %02X", l->name[k]);
			printf("\n");
		}
		return;
	}
	if (!strcmp(sub, "enter")) {
		unsigned tl = (unsigned) strtoul(a, NULL, 16);
		if (tl < SMW_ENTERED * 8) smwEntered[tl >> 3] |= (uint8_t) (0x80 >> (tl & 7));
		return;
	}
	size_t n, vn;
	const uint8_t* w = emu_memory(e, EMU_MEM_WRAM, &n);
	const uint8_t* v = emu_memory(e, EMU_MEM_VRAM, &vn);
	/* SMW-20's choices: RETRODS_SMW_LOOK=backdrop,panels,run (game|sea|pattern|black, black|cream, 1|0) */
	SmwLook look = { SMW_BACK_PATTERN, false, true }; /* (the app's default) */
	const char* lk = getenv("RETRODS_SMW_LOOK");
	if (lk) {
		look.back = !strncmp(lk, "sea", 3) ? SMW_BACK_SEA : !strncmp(lk, "pattern", 7) ? SMW_BACK_PATTERN : !strncmp(lk, "black", 5) ? SMW_BACK_BLACK : SMW_BACK_GAME;
		look.cream = strstr(lk, ",cream") != NULL;
		look.runMeter = !strstr(lk, ",0");
	}
	if (!strcmp(sub, "level")) {
		smw_art(smw, v, w);
		int W = *b ? atoi(b) : 480, H = *c ? atoi(c) : 270;
		SmwState st;
		smw_state(smw, w, &st);
		smw_set_room(smw, w, &st, -1);
		SmwLevelLayout l;
		smw_level_layout(W, H, st.dragonTotal > st.dragon ? st.dragonTotal : st.dragon, &l);
		uint32_t* px = malloc((size_t) W * (size_t) H * 4);
		smw_draw_level(smw, &l, &st, &look, v, w, px);
		if (look.back == SMW_BACK_GAME) {
			/* under the page, the level's own background where the game's camera has it */
			uint32_t* bg = malloc((size_t) SMW_BG * SMW_BG * 4);
			int u, vv;
			smw_draw_background(smw, v, w, bg);
			smw_background_place(w, W, H, &u, &vv);
			for (int y = 0; y < H; ++y) {
				for (int x = 0; x < W; ++x) {
					if (!px[y * W + x]) px[y * W + x] = bg[((vv + y) % SMW_BG) * SMW_BG + (u + x) % SMW_BG];
				}
			}
			free(bg);
		}
		uint32_t* pl = malloc(SMW_PLAYER * SMW_PLAYER * 4);
		int mx, my, low = smw_draw_player(smw, v, w, pl);
		if (low >= 0 && smw_strip_mario(&l, &st, &mx, &my)) {
			my += SMW_PLAYER - 1 - low;
			for (int y = 0; y < SMW_PLAYER; ++y) {
				for (int x = 0; x < SMW_PLAYER; ++x) {
					if (pl[y * SMW_PLAYER + x] && my + y >= 0 && my + y < H && mx + x >= 0 && mx + x < W) px[(my + y) * W + mx + x] = pl[y * SMW_PLAYER + x];
				}
			}
		}
		free(pl);
		printf("smw level %s: translevel %02X lives %d reserve %d secret %d dragon %d coins %d score %d time %d run %d room %X screens %d midway %d goal %d\n", a,
		       st.translevel, st.lives, st.reserve, st.secretFound, st.dragon, st.coins, st.score, st.time, st.run, st.room, st.screens, st.midway, st.goal);
		printf("smw ends %s: keyhole %d sphere %d switch %d doors", a, st.keyhole, st.sphere, st.swAt);
		for (int i = 0; i < st.nDoors; ++i) printf(" %s%d", st.door[i] & SMW_BOSS_DOOR ? "boss:" : "", st.door[i] & 0xFFF);
		printf("\n");
		char path[1200];
		out_path(path, sizeof path, a, ".png");
		if (!write_png(path, px, W, H, W)) fprintf(stderr, "can't write %s\n", path);
		free(px);
		return;
	}
	if (strcmp(sub, "list")) {
		fprintf(stderr, "smw: levels, list NAME [W H], level NAME [W H], enter TRANSLEVEL\n");
		return;
	}
	if (!w || !v || n < 0x20000 || !smw_art(smw, v, w)) {
		printf("smw list %s: not on the overworld or in a level\n", a);
		return;
	}
	int W = *b ? atoi(b) : 480, H = *c ? atoi(c) : 270;
	SmwState st;
	smw_state(smw, w, &st);
	SmwRow rows[SMW_TILES + 8];
	int nr = smw_rows(smw, w, smwEntered, rows, SMW_TILES + 8);
	printf("smw list %s: mode %02X translevel %02X lives %d exits %d switches %d%d%d%d rows %d\n", a, st.mode, st.translevel, st.lives,
	       st.exits, st.switches[0], st.switches[1], st.switches[2], st.switches[3], nr);
	for (int i = 0; i < nr; ++i) {
		if (rows[i].level < 0) printf("smw row --\n");
		else printf("smw row %02X exit %d secret %d coins %d%s\n", ls[rows[i].level].translevel, rows[i].exit, rows[i].secret, rows[i].coins,
			            ls[rows[i].level].translevel == st.translevel ? " <" : "");
	}
	uint32_t* px = malloc((size_t) W * (size_t) H * 4);
	smw_draw_page(smw, W, H, &st, &look, v, w, px);
	SmwMaps m;
	smw_draw_maps(smw, rows, nr, &st, &look, v, w, W, H - SMW_MAPS_Y, NULL, &m);
	uint32_t* strip = malloc((size_t) W * (size_t) m.h * 4);
	smw_draw_maps(smw, rows, nr, &st, &look, v, w, W, H - SMW_MAPS_Y, strip, &m);
	for (int i = 0; i < m.nNodes; ++i) printf("smw node %02X at %d,%d\n", m.node[i].translevel, m.node[i].x, m.node[i].y);
	/* the maps at rest: the map Mario is on in view */
	int view = H - SMW_MAPS_Y, top = 0;
	if (m.curTop >= 0 && m.curTop + m.curH > view) {
		top = m.curTop + m.curH - view;
		for (int i = 0; i < m.nRows; ++i) {
			if (m.rowTop[i] >= top) {
				top = m.rowTop[i] - 4;
				break;
			}
		}
	}
	if (top < 0) top = 0;
	for (int y = 0; y < view && top + y < m.h; ++y) {
		for (int x = 0; x < W; ++x) {
			uint32_t c2 = strip[(top + y) * W + x];
			if (c2) px[(SMW_MAPS_Y + y) * W + x] = c2;
		}
	}
	uint32_t mario[16 * 32];
	smw_draw_mario(smw, v, w, mario);
	if (m.marioX >= 0) {
		int mk = m.marioK > 0 ? m.marioK : 1;
		for (int y = 0; y < 32 * mk; ++y) {
			int Y = SMW_MAPS_Y + m.marioY - top + y;
			for (int x = 0; x < 16 * mk; ++x) {
				uint32_t c2 = mario[(y / mk) * 16 + x / mk];
				if (c2 && Y >= SMW_MAPS_Y && Y < H && m.marioX + x < W) px[Y * W + m.marioX + x] = c2;
			}
		}
	}
	/* SMW-7's arrows where there's more to see */
	for (int d = 0; d < 2; ++d) {
		if (d == 0 ? top + view >= m.h - 8 : top <= 0) continue;
		uint32_t ar[256];
		smw_draw_arrow(smw, ar, d == 0);
		int ay = d == 0 ? H - 18 : SMW_MAPS_Y + 2;
		for (int i = 0; i < 256; ++i)
			if (ar[i]) px[(ay + i / 16) * W + W - 18 + i % 16] = ar[i];
	}
	free(strip);
	char path[1200];
	out_path(path, sizeof path, a, ".png");
	if (!write_png(path, px, W, H, W)) fprintf(stderr, "can't write %s\n", path);
	free(px);
}

/* ---- Super Metroid's native map ---- */

static SmMap* sm;
static bool sm_open(const char* romPath) {
	if (!sm) {
		size_t n = 0;
		uint8_t* rom = emu_rom_read_played(romPath, &n, NULL, NULL, NULL);
		sm = smmap_new(rom, n);
		if (!sm) fprintf(stderr, "smmap: not a ROM it knows\n");
	}
	return sm != NULL;
}

static void smtoggle_cmd(Emu* e, const char* romPath, int cat, int index) {
	size_t n;
	const uint8_t* w = emu_memory(e, EMU_MEM_WRAM, &n);
	if (!sm_open(romPath) || !w || n < 0x20000) return;
	Write out[128];
	int k = smmap_toggle(sm, w, cat, index, out, 128), nOk;
	const WriteRange* ok = smmap_write_ranges(&nOk);
	int done = k > 0 ? emu_apply(e, "smtoggle", out, k, ok, nOk) : 0;
	printf("smtoggle %d %d: %d byte(s) written%s\n", cat, index, done < 0 ? 0 : done, done < 0 ? " (REFUSED: off the list)" : "");
}

static void smmap_cmd(Emu* e, const char* romPath, const char* name, const char* a, const char* b) {
	if (!sm) {
		size_t n = 0;
		uint8_t* rom = emu_rom_read_played(romPath, &n, NULL, NULL, NULL);
		sm = smmap_new(rom, n);
		if (!sm) {
			fprintf(stderr, "smmap: not a ROM it knows\n");
			return;
		}
	}
	size_t n;
	const uint8_t* w = emu_memory(e, EMU_MEM_WRAM, &n);
	if (!w || n < 0x20000) return;
	smmap_update(sm, w);
	int vx, vy;
	if (!strcmp(a, "page")) {
		/* the equipment page, its pulsing as on the game's screen */
		smmap_set_blink(sm, -1, w[0x074F]);
		vx = vy = 0;
	} else if (!strcmp(a, "game")) {
		vx = (int16_t) (w[0xB1] | w[0xB2] << 8), vy = (int16_t) (w[0xB3] | w[0xB4] << 8);
		/* the marker as the picture has it: a frame late ($82:B9FC) */
		static const int seq[4] = { 0, 1, 2, 1 }, delay[4] = { 8, 4, 8, 4 };
		int f = (w[0x0776] >> 1) & 3;
		if ((w[0x0778] | w[0x0779] << 8) == delay[f] - 1) f = (f + 3) & 3;
		smmap_set_blink(sm, seq[f], w[0x074F]);
	} else if (*a) {
		vx = atoi(a), vy = atoi(b);
	} else {
		smmap_home(sm, &vx, &vy);
	}
	static uint32_t px[SMMAP_W * SMMAP_H];
	if (!strcmp(a, "page")) memcpy(px, smmap_page(sm), sizeof(px));
	else smmap_compose(sm, vx, vy, px);
	char path[1200];
	out_path(path, sizeof path, name, ".png");
	if (!write_png(path, px, SMMAP_W, SMMAP_H, SMMAP_W)) fprintf(stderr, "can't write %s\n", path);
	else printf("smmap %s (view %d, %d)\n", path, vx, vy);
}

/* ---- A Link to the Past (src/alttp.c) ---- */

static Alttp* alt;
static bool altTrack;

static bool alt_open(const char* romPath) {
	if (!alt) {
		size_t n = 0;
		uint8_t* rom = emu_rom_read_played(romPath, &n, NULL, NULL, NULL);
		alt = alttp_new(rom, n);
		if (!alt) fprintf(stderr, "alttp: not a ROM it knows\n");
	}
	return alt != NULL;
}

static void alt_update(Emu* e) {
	size_t n, vn, sn;
	const uint8_t* w = emu_memory(e, EMU_MEM_WRAM, &n);
	const uint8_t* v = emu_memory(e, EMU_MEM_VRAM, &vn);
	const uint8_t* s = emu_memory(e, EMU_MEM_SRAM, &sn);
	if (w && n >= 0x20000) alttp_update(alt, w, v && vn >= 0x10000 ? v : NULL, s && sn >= 0x2000 ? s : NULL);
}

/* One frame of A or B; A's RAM read after it while tracking */
/* ------------------------------------------------------------ RetroAchievements, offline */

static rc_client_t* raClient;
static Emu* raEmu;
static char* raPatch; /* the achievementsets response */
static int raLeft;     /* achievements not unlocked yet (the server counts them) */

static uint32_t ra_read(uint32_t addr, uint8_t* buf, uint32_t n, rc_client_t* c) {
	(void) c;
	return raEmu ? ra_game_read(raEmu, addr, buf, n) : 0;
}

/* The server, answered here at once by the request's r= (no network: the
 * made-up user's sign-in, the set from the file, nothing unlocked yet). */
static void ra_server(const rc_api_request_t* req, rc_client_server_callback_t cb, void* cbData, rc_client_t* c) {
	(void) c;
	const char* q = req->post_data ? req->post_data : req->url;
	const char* r = strstr(q, "r=");
	const char* body = "{\"Success\":true}";
	if (r && !strncmp(r + 2, "login2", 6))
		body = "{\"Success\":true,\"User\":\"Harness\",\"Token\":\"offline\",\"Score\":0,\"SoftcoreScore\":0,\"Messages\":0}";
	else if (r && !strncmp(r + 2, "achievementsets", 15)) body = raPatch;
	else if (r && !strncmp(r + 2, "startsession", 12)) body = "{\"Success\":true,\"Unlocks\":[],\"HardcoreUnlocks\":[],\"ServerNow\":0}";
	else if (r && !strncmp(r + 2, "awardachievement", 16)) {
		static char award[160];
		const char* id = strstr(q, "&a=");
		if (raLeft > 0) --raLeft;
		snprintf(award, sizeof award, "{\"Success\":true,\"Score\":0,\"SoftcoreScore\":1,\"AchievementID\":%lu,\"AchievementsRemaining\":%d}",
		         id ? strtoul(id + 3, NULL, 10) : 0ul, raLeft);
		body = award;
	}
	else if (r) printf("ra: server %.*s: answered with success\n", (int) strcspn(r + 2, "&"), r + 2);
	rc_api_server_response_t resp = { body, strlen(body), 200 };
	cb(&resp, cbData);
}

static void ra_event(const rc_client_event_t* ev, rc_client_t* c) {
	(void) c;
	if (ev->type == RC_CLIENT_EVENT_ACHIEVEMENT_TRIGGERED)
		printf("ra: unlocked %u \"%s\" at frame %lu\n", ev->achievement->id, ev->achievement->title, raEmu ? raEmu->frames : 0);
	else if (ev->type == RC_CLIENT_EVENT_GAME_COMPLETED) printf("ra: game completed\n");
}

static void ra_log(const char* msg, const rc_client_t* c) {
	(void) c;
	printf("ra: rcheevos: %s\n", msg);
}

static void ra_done(int result, const char* error, rc_client_t* c, void* ud) {
	(void) c;
	printf("ra: %s: %s\n", (const char*) ud, result == RC_OK ? "ok" : (error ? error : rc_error_str(result)));
}

/* line: the whole command (a set's path can be longer than the fields
 * the script's other commands are parsed into) */
static void ra_cmd(Emu* e, const char* romPath, const char* line, const char* sub, const char* a, const char* b) {
	if (!strcmp(sub, "hash")) {
		char h[33];
		printf("ra hash %s\n", ra_game_hash(e, romPath, h) ? h : "(none)");
	} else if (!strcmp(sub, "peek")) {
		uint32_t addr = (uint32_t) strtoul(a, NULL, 16);
		int len = *b ? atoi(b) : 1;
		uint8_t buf[256];
		if (len < 1 || len > 256) len = 1;
		uint32_t got = ra_game_read(e, addr, buf, (uint32_t) len);
		printf("ra peek %06X:", addr);
		for (uint32_t i = 0; i < got; ++i) printf(" %02X", buf[i]);
		if (got < (uint32_t) len) printf(" (%u past the map)", (uint32_t) len - got);
		printf("\n");
	} else if (!strcmp(sub, "load")) {
		const char* path = strstr(line, "load") + 4;
		path += strspn(path, " \t");
		size_t n = 0;
		FILE* f = fopen(path, "rb");
		free(raPatch);
		raPatch = NULL;
		if (f && fseek(f, 0, SEEK_END) == 0 && (n = (size_t) ftell(f)) > 0 && (raPatch = malloc(n + 1))) {
			rewind(f);
			raPatch[fread(raPatch, 1, n, f)] = 0;
		}
		if (f) fclose(f);
		if (!raPatch) {
			printf("ra: can't read %s\n", path);
			return;
		}
		if (raClient) rc_client_destroy(raClient);
		raLeft = 0;
		for (const char* m = raPatch; (m = strstr(m, "\"MemAddr\"")); ++m) ++raLeft;
		raEmu = e;
		raClient = rc_client_create(ra_read, ra_server);
		rc_client_enable_logging(raClient, RC_CLIENT_LOG_LEVEL_WARN, ra_log);
		rc_client_set_event_handler(raClient, ra_event);
		rc_client_set_hardcore_enabled(raClient, 0); /* casual, as RetroDS plays */
		rc_client_begin_login_with_token(raClient, "Harness", "offline", ra_done, "sign-in");
		char h[33];
		if (!ra_game_hash(e, romPath, h)) snprintf(h, sizeof h, "0");
		rc_client_begin_load_game(raClient, h, ra_done, "load");
	} else if (!strcmp(sub, "list")) {
		if (!raClient) return;
		rc_client_achievement_list_t* list = rc_client_create_achievement_list(raClient, RC_CLIENT_ACHIEVEMENT_CATEGORY_CORE_AND_UNOFFICIAL, RC_CLIENT_ACHIEVEMENT_LIST_GROUPING_LOCK_STATE);
		static const char* states[] = { "inactive", "active", "unlocked", "disabled" };
		for (uint32_t i = 0; list && i < list->num_buckets; ++i) {
			for (uint32_t j = 0; j < list->buckets[i].num_achievements; ++j) {
				const rc_client_achievement_t* x = list->buckets[i].achievements[j];
				printf("ra: %u \"%s\" %s%s%s\n", x->id, x->title, x->state < 4 ? states[x->state] : "?", x->measured_progress[0] ? " " : "", x->measured_progress);
			}
		}
		if (list) rc_client_destroy_achievement_list(list);
	} else {
		fprintf(stderr, "ra: hash, peek, load or list\n");
	}
}

/* Final Fantasy VI: the battle page's play session (src/ff6.c's Ff6Play),
 * run on A after every frame once an `ff6` command has asked for it, as
 * the app runs it: its queued presses instead of the script's keys while
 * they play */
static Ff6Play f6play;
static Ff6Out f6out; /* FF6-6: a tap outside battle, as the app's */
static Ff6Walk f6walk;   /* FF6-5: control and scenes, ticked as the app's */
static Ff6MarchView f6March; /* FF6-7: the march, ticked after each frame as the app's */
static bool f6MarchOn;
static Ff6MarchView f6Title; /* FF6-8: the title's sky, ticked the same way */
static bool f6TitleOn;
static Ff6Bolts f6Bolts;     /* FF6-8: RetroDS's own bolts, ticked as the app's */
static Ff6FieldView f6Field; /* issue #151: the field's picture, ticked the same way */
static bool f6FieldOn;
static uint8_t f6Oam[3][0x220]; /* (the game's sprite table, $0300, after each of the last frames: the title's comparison leaves their boxes out) */
static int f6Countdown = -1; /* FF6-2: the countdown last read in the game's enemy window (seconds), for `ff6 page` */
static bool f6walkShown;
static Ff6Rom* f6rom;
static bool f6on;
static unsigned long f6ticked = ~0ul; /* the frame the session last read */
static uint32_t f6px[FF6_BATTLE_W * FF6_BATTLE_H];
static long f6draws;
static bool soakFailed; /* (the harness exits 4) */
static double f6lookMs; /* (the time spent looking at the game's picture for the cover) */

/* ff6 episodes NAME: every run of battle frames in which the party's list
 * doesn't cover the game screen's battle windows (an episode: the cover's
 * recognition saw nothing it knows there, the game's dialogue window is up,
 * or the battle is starting) is printed when it ends, and the game's
 * picture from its middle saved as OUTDIR/NAME-K.png. What a person who
 * knows the game would look at, listed by the game itself: each kind of
 * episode gets explained from the disassembly (tools/ff6_census.py) */
#define EP_SAMPLES 16
typedef struct {
	unsigned long frame;
	uint8_t q[4], open, closing, dlg, gfx;
	uint16_t gfxPtr;
	bool valid;
	int page, w, h;
	uint32_t* px;
} EpSample;
static struct {
	bool on, open;
	char name[64];
	int count;              /* episodes ended */
	unsigned long first, last;
	int start, dialogue, unseen, menuOpen; /* frames of each reason; frames with someone's menu open and not closing */
	int blank;              /* of the unseen ones: frames with nothing to look for (nobody on the party window's lines, an empty list) */
	int stride, nSamples;
	EpSample samples[EP_SAMPLES], firstState;
	uint16_t formation;
} ep;

static void ep_state(Emu* e, EpSample* s) {
	s->frame = e->frames;
	for (int j = 0; j < 4; ++j) s->q[j] = emu_read8(e, 0x7E7BC2 + (uint32_t) j);
	s->open = emu_read8(e, 0x7E7BCA), s->closing = emu_read8(e, 0x7E7BCB), s->dlg = emu_read8(e, 0x7E64D5);
	/* the battle graphics script's command being run ($76: its pointer into the commands at $2D6E) */
	s->gfxPtr = emu_read16(e, 0x7E0076);
	s->gfx = s->gfxPtr >= 0x2D6E && s->gfxPtr < 0x2F00 ? emu_read8(e, 0x7E0000 + s->gfxPtr) : 0xFF;
	s->valid = f6play.valid;
	s->page = !f6play.valid ? -1 : !ff6_play_drawn(&f6play) ? FF6_PAGE_GAME : ff6_battle_page(&f6play.drawn);
}

static void ep_end(const char* how) {
	if (!ep.open) return;
	ep.open = false;
	int n = (int) (ep.last - ep.first + 1), k = ++ep.count;
	/* the sample nearest the middle */
	unsigned long mid = ep.first + (unsigned long) n / 2;
	EpSample* m = &ep.samples[0];
	for (int i = 1; i < ep.nSamples; ++i) {
		unsigned long a = ep.samples[i].frame > mid ? ep.samples[i].frame - mid : mid - ep.samples[i].frame, b = m->frame > mid ? m->frame - mid : mid - m->frame;
		if (a < b) m = &ep.samples[i];
	}
	const EpSample* f = &ep.firstState;
	char path[1200] = "", name[96];
	if (m->px) {
		snprintf(name, sizeof name, "%s-%d", ep.name, k);
		out_path(path, sizeof path, name, ".png");
		if (!write_png(path, m->px, m->w, m->h, m->w)) path[0] = 0;
	}
	printf("ff6 episode %d: formation %04X frames %lu-%lu (%d) %s | reasons start %d dialogue %d unseen %d blank %d, a menu open %d | first: valid %d dlg %d menu %02X %02X open %d closing %d page %s gfx %04X:%02X"
	       " | middle (frame %lu): valid %d dlg %d menu %02X %02X %02X %02X open %d closing %d page %s gfx %04X:%02X | picture %s\n",
	       k, ep.formation, ep.first, ep.last, n, how, ep.start, ep.dialogue, ep.unseen, ep.blank, ep.menuOpen,
	       f->valid, f->dlg, f->q[0], f->q[1], f->open, f->closing, f->page < 0 ? "none" : ff6_page_name(f->page), f->gfxPtr, f->gfx,
	       m->frame, m->valid, m->dlg, m->q[0], m->q[1], m->q[2], m->q[3], m->open, m->closing, m->page < 0 ? "none" : ff6_page_name(m->page), m->gfxPtr, m->gfx, path[0] ? path : "-");
	for (int i = 0; i < ep.nSamples; ++i) free(ep.samples[i].px), ep.samples[i].px = NULL;
	ep.nSamples = 0;
}

/* the battle graphics script's staging commands as they run (with `ff6
 * episodes` on): the script census (tools/ff6_census.py) tells from them
 * which of a monster's scripted moments were reached. A line when the
 * command at the script's pointer ($76, into $2D6E on) is one of: 02 an
 * attack's message, 0A the dialogue window (a `dlg`), 0F a battle event,
 * 10 a monster's words, 12 the battle changed for another, 13 monsters
 * entering or leaving; with its data bytes (the first: which) */
static void gfx_frame(Emu* e) {
	static uint32_t last = ~0u;
	uint16_t ptr = emu_read16(e, 0x7E0076);
	if (ptr < 0x2D6E || ptr >= 0x2F00) return;
	uint8_t c = emu_read8(e, 0x7E0000 + ptr), b1 = emu_read8(e, 0x7E0001 + ptr);
	uint32_t key = (uint32_t) ptr << 16 | (uint32_t) c << 8 | b1;
	if (key == last) return;
	last = key;
	if (c == 0x02 || c == 0x0A || c == 0x0F || c == 0x10 || c == 0x12 || c == 0x13)
		printf("ff6 gfx (frame %lu): %02X %02X %02X %02X\n", (unsigned long) e->frames, c, b1, emu_read8(e, 0x7E0002 + ptr), emu_read8(e, 0x7E0003 + ptr));
}

/* after a battle frame: the episode this frame belongs to, if any */
static void ep_frame(Emu* e) {
	if (!ep.on) return;
	gfx_frame(e);
	if (ff6_play_cover(&f6play)) {
		ep_end("the cover came back");
		return;
	}
	if (!ep.open) {
		ep.open = true, ep.first = e->frames, ep.start = ep.dialogue = ep.unseen = ep.menuOpen = ep.blank = 0, ep.stride = 1, ep.nSamples = 0;
		ep.formation = emu_read16(e, 0x7E11E0);
		ep_state(e, &ep.firstState);
	}
	ep.last = e->frames;
	if (!f6play.valid) ++ep.start;
	else if (f6play.view.dialogue) ++ep.dialogue;
	else ++ep.unseen, ep.blank += f6play.look.blank;
	if (f6play.valid && f6play.view.menu.open && !f6play.view.menu.closing) ++ep.menuOpen;
	/* its pictures: every stride-th frame, half of them dropped and the
	 * stride doubled when the samples are full */
	if ((e->frames - ep.first) % (unsigned long) ep.stride) return;
	if (ep.nSamples == EP_SAMPLES) {
		for (int i = 0; i < EP_SAMPLES; i += 2) {
			free(ep.samples[i + 1].px);
			EpSample keep = ep.samples[i];
			ep.samples[i + 1].px = NULL;
			ep.samples[i / 2] = keep;
		}
		for (int i = EP_SAMPLES / 2; i < EP_SAMPLES; ++i) ep.samples[i].px = NULL;
		ep.nSamples = EP_SAMPLES / 2, ep.stride *= 2;
		if ((e->frames - ep.first) % (unsigned long) ep.stride) return;
	}
	EpSample* s = &ep.samples[ep.nSamples++];
	ep_state(e, s);
	s->w = e->w, s->h = e->h;
	s->px = e->fb ? malloc(sizeof(uint32_t) * (size_t) e->w * (size_t) e->h) : NULL;
	if (s->px) memcpy(s->px, e->fb, sizeof(uint32_t) * (size_t) e->w * (size_t) e->h);
}

static void f6_tick(Emu* e) {
	if (e->frames == f6ticked) return;
	f6ticked = e->frames;
	if (ff6_part(e) == FF6_BATTLE) {
		f6draws += ff6_play_tick(&f6play, e, f6rom, f6px);
		double t0 = now_ms();
		ff6_play_look(&f6play, f6rom, e->fb, e->w, e->h);
		f6lookMs += now_ms() - t0;
		/* (FF6_LOOK_LOG: a line a frame, what the cover's recognition saw) */
		static int lookLog = -1;
		if (lookLog < 0) lookLog = getenv("FF6_LOOK_LOG") != NULL;
		if (lookLog) {
			const Ff6Look* l = &f6play.look;
			printf("ff6 look (frame %lu): menu %02X %02X open %d closing %d dlg %d | page %s | seen %s at %d,%d | cover %s\n", (unsigned long) e->frames,
			       emu_read8(e, 0x7E7BC2), emu_read8(e, 0x7E7BC3), emu_read8(e, 0x7E7BCA), emu_read8(e, 0x7E7BCB), emu_read8(e, 0x7E64D5),
			       !f6play.valid ? "none" : !ff6_play_drawn(&f6play) ? "game" : ff6_page_name(ff6_battle_page(&f6play.drawn)),
			       l->what == FF6_SEEN_PARTY ? "party" : l->what == FF6_SEEN_COMMANDS ? "commands" : l->what == FF6_SEEN_LIST ? "list" : "-", l->what == FF6_SEEN_LIST ? l->lx : l->x, l->what == FF6_SEEN_LIST ? l->ly : l->y,
			       ff6_play_cover(&f6play) ? "on" : "off");
		}
		ep_frame(e);
	} else {
		ff6_play_idle(&f6play);
		ep_end("the battle ended");
	}
	f6walkShown = ff6_walk_tick(&f6walk, e, ff6_part(e));
	/* (FF6-7: what the picture just made was drawn with) */
	f6MarchOn = ff6_march_tick(&f6March, e);
	f6TitleOn = ff6_title_tick(&f6Title, e, f6rom);
	f6FieldOn = ff6_field_tick(&f6Field, e, f6rom, 224 + 82);
	/* (the second screen as the Duo's lower one: 224 lines from 82 under the game's last, look's 25 mm) */
	if (f6Title.n > 0) ff6_bolts_tick(&f6Bolts, &f6Title, e, 224 + 82, 224);
	else memset(&f6Bolts, 0, sizeof f6Bolts);
	memmove(f6Oam[1], f6Oam[0], 2 * sizeof f6Oam[0]);
	for (uint32_t i = 0; i < sizeof f6Oam[0]; ++i) f6Oam[0][i] = emu_read8(e, 0x7E0300 + i);
}

/* FF6-8: RetroDS's drawing of the title's picture (pic: 256 x 224, the
 * game's own lines) against the game's. Left out: the logo's band while
 * the logo is up (the game's per-line scroll shows the lettering and its
 * flames there), and every sprite's box of the last three frames (the
 * copyright lines, the bolts, the town's lights: 32 x 32 at most). Returns
 * the pixels that differ; *all: those compared */
static int f6_title_cmp(Emu* e, const uint32_t* pic, int* all) {
	static uint8_t skip[224][256];
	memset(skip, 0, sizeof skip);
	bool band = false;
	for (int k = 0; k <= FF6_MARCH_LAG; ++k) band |= f6Title.read[k].state >= 2 && f6Title.read[k].state <= 8;
	if (band) memset(skip[60], 1, 72 * 256);
	for (int k = 0; k < 3; ++k) {
		for (int i = 0; i < 128; ++i) {
			int x = f6Oam[k][4 * i], y = f6Oam[k][4 * i + 1];
			if (f6Oam[k][0x200 + i / 4] >> (2 * (i % 4)) & 1) x -= 256;
			if (y >= 224) y -= 256;
			for (int yy = y; yy < y + 32; ++yy) { /* (the picture's row y is the PPU's line y + 1: a sprite's first row is its Y) */
				for (int xx = x; xx < x + 32; ++xx) {
					if (yy >= 0 && yy < 224 && xx >= 0 && xx < 256) skip[yy][xx] = 1;
				}
			}
		}
	}
	int n = 0, differ = 0;
	for (int y = 0; y < 224 && y < e->h; ++y) {
		for (int x = 0; x < 256; ++x) {
			if (skip[y][x]) continue;
			++n, differ += e->fb[(size_t) y * (size_t) e->w + x] != pic[y * 256 + x];
		}
	}
	*all = n;
	return differ;
}

static void f6_start(Emu* e, const char* romPath) {
	if (!f6rom) f6rom = ff6_rom_load(romPath);
	if (!f6on) ff6_play_reset(&f6play), ff6_out_reset(&f6out), f6on = true;
	f6_tick(e);
}

static void frame(Emu* e, uint32_t keys);

/* Final Fantasy VI, the harness only (never the app): a battle with a
 * chosen formation, from the field or the world map. The game is walked
 * (left and right) till it picks a random battle (it writes the formation
 * to $11E0 and plays its blur, about half a second, before the battle
 * program reads it): the formation is replaced meanwhile. kind: 0 as the
 * game chooses, else the battle type forced (1 front, 2 back, 3 pincer, 4
 * side) with a cheat on the battle program's own choice (USA 1.0: C2/2E3F,
 * `lda $2f48`, the formation's possible types, made `lda #type`), taken
 * off once the battle is up. Returns the frames it took, -1 if no battle
 * came */
/* `ff6 atfight`: bytes written with the next forced battle's formation,
 * when the game has just set the battle up and before the battle program
 * reads it (the Veldt's flag $11E4, the Colosseum's $0205 to $0208) */
static struct { uint32_t addr; uint8_t val; } f6AtFight[16];
static int f6NAtFight;

static int f6_fight(Emu* e, const char* romPath, int formation, int kind) {
	f6_start(e, romPath);
	if (ff6_part(e) != FF6_FIELD && ff6_part(e) != FF6_WORLD) return -1;
	emu_write16(e, 0x7E11E0, 0xFFFF);
	int n = 0;
	for (; n < 8000 && emu_read16(e, 0x7E11E0) == 0xFFFF && ff6_part(e) != FF6_BATTLE; ++n) frame(e, (n / 24) % 2 ? K_LEFT : K_RIGHT);
	if (emu_read16(e, 0x7E11E0) == 0xFFFF) return -1;
	if (formation >= 0) emu_write16(e, 0x7E11E0, (uint16_t) formation);
	for (int i = 0; i < f6NAtFight; ++i) emu_write8(e, f6AtFight[i].addr, f6AtFight[i].val);
	f6NAtFight = 0;
	if (kind >= 1 && kind <= 4 && !strcmp(e->gameCode, FF6_CODE)) {
		char c[3][16];
		snprintf(c[0], sizeof c[0], "c22e3f=a9"), snprintf(c[1], sizeof c[1], "c22e40=%02x", 0x08 << kind), snprintf(c[2], sizeof c[2], "c22e41=ea");
		const char* codes[3] = { c[0], c[1], c[2] };
		emu_cheats_add(e, "ff6 fight", codes, 3);
	}
	/* (a party of guests made by the save tool can take the field over a thousand frames to hand over) */
	for (int i = 0; i < 4000 && !(ff6_part(e) == FF6_BATTLE && f6play.valid); ++i, ++n) frame(e, 0);
	if (kind) emu_cheats_clear(e);
	return ff6_part(e) == FF6_BATTLE && f6play.valid ? n : -1;
}

/* ---- the game's own text against RetroDS's (FF6-2): the game's battle
 * windows are tiles in video memory (a character every 2 bytes, the
 * game's text codes, 64 bytes a row): words $7800 the top windows (rows 1,
 * 3, 5, 7: an enemy name at column 2, the party's names at 14, HP at 21),
 * $7900 the command window's text, $7C00 the open list (five rows of two
 * tile rows, a ring: the window's top row in place ($7AFD + 1) % 5).
 * Compared after a
 * frame with what RetroDS reads and draws: the party's names and HP, the
 * commands of whose turn it is (greyed: the tile's palette 1), the
 * enemies' names (the game lists each kind once, RetroDS a button for each
 * monster: a name RetroDS has and the game's window doesn't is a
 * difference; one only the game has is noted), every monster the game
 * lets be targeted against the target page's buttons, the rows of the
 * open list the game's window shows.
 * Returns the kinds that differ (bits), the first of each described */
enum { TEXT_PARTY = 1, TEXT_COMMANDS = 2, TEXT_ENEMIES = 4, TEXT_LIST = 8 };
static const char* textKinds[] = { "the party's names and HP", "the commands", "the enemies' names", "the open list's rows" };

/* a tile row's text as ASCII: n characters from column col of row `row` of the block at VRAM byte `base` */
static void vram_text(const uint8_t* v, uint32_t base, int row, int col, int n, char* out, size_t max) {
	char codes[40];
	if (n > 32) n = 32;
	for (int i = 0; i < n; ++i) {
		uint8_t c = v[base + 64 * (uint32_t) row + 2 * (uint32_t) (col + i)];
		codes[i] = (char) (c ? c : 0xFF);
	}
	codes[n] = 0;
	ff6_ascii(codes, out, (int) max);
}

/* where a name (the game's text codes, as the pages hold it: an icon and
 * padding round its letters) is in a tile row: the column of its first
 * letter, -1 if it isn't there. cols: how many columns to look through */
static int vram_find(const uint8_t* v, uint32_t base, int row, const char* codes, int cols) {
	int a = 0, n = (int) strlen(codes);
	while (n && (uint8_t) codes[n - 1] == 0xFF) --n;
	while (a < n && ((uint8_t) codes[a] == 0xFF || (uint8_t) codes[a] < 0x80)) ++a;
	if (a >= n) return -1;
	for (int c = 0; c + (n - a) <= cols; ++c) {
		bool same = true;
		for (int i = a; i < n && same; ++i) same = v[base + 64 * (uint32_t) row + 2 * (uint32_t) (c + i - a)] == (uint8_t) codes[i];
		if (same) return c;
	}
	return -1;
}

static void trim(char* s) {
	size_t n = strlen(s), a = 0;
	while (n && s[n - 1] == ' ') s[--n] = 0;
	while (s[a] == ' ' || s[a] == '*') ++a; /* (padding; an icon) */
	memmove(s, s + a, n - a + 1);
}

static char f6TextOnlyGame[64];
static int f6NameEarly, f6NameEarlyMax; /* frames RetroDS has named a monster the game's list of names doesn't hold yet; the longest */
static char f6NameEarlyWho[16];
static bool f6ListWrote; /* a tap just wrote a list's scroll to a row outside the game's window (set by the soak) */
static long f6ListStale; /* frames the game's list window has shown the rows from before such a tap */ /* (the last name only the game's window had: said once) */
static int f6_text_check(Emu* e, char why[4][200]) {
	size_t vn;
	const uint8_t* v = emu_memory(e, EMU_MEM_VRAM, &vn);
	const Ff6BattleView* view = &f6play.view;
	const Ff6Battle* m = &view->menu;
	int bad = 0;
	if (!v || vn < 0x10000 || !f6play.valid || view->dialogue) return 0;
	char game[48], ours[48];
	/* the party */
	for (int r = 0; r < 4; ++r) {
		/* (line r of the game's window against the same line of RetroDS's list) */
		const Ff6Fighter* f = view->line[r] >= 0 ? &view->f[view->line[r]] : NULL;
		vram_text(v, 0xF000, 1 + 2 * r, 14, 6, game, sizeof game);
		ours[0] = 0;
		if (f) ff6_ascii(f->name, ours, sizeof ours);
		trim(game), trim(ours);
		char hp[16];
		vram_text(v, 0xF000, 1 + 2 * r, 21, 4, hp, sizeof hp);
		trim(hp);
		bool nameBad = strcmp(game, ours) != 0, hpBad = f && atoi(hp) != f->hp;
		if ((nameBad || hpBad) && !(bad & TEXT_PARTY)) {
			bad |= TEXT_PARTY;
			snprintf(why[0], 200, "line %d: the game's window has \"%s\" %s, RetroDS \"%s\" %d", r, game, hp, ours, f ? f->hp : -1);
		}
	}
	/* the commands, while the command list is up (wherever the game lays
	 * them: each name somewhere in its command window's text) */
	if (m->open && !m->closing && m->menu == FF6_MENU_COMMANDS && m->shown == FF6_MENU_COMMANDS) {
		for (int k = 0; k < 4; ++k) {
			char codes[16];
			ff6_command_name(f6rom, m, k, codes);
			if (!codes[0]) continue;
			ff6_ascii(codes, ours, sizeof ours);
			trim(ours);
			if (!ours[0]) continue;
			bool found = false, grey = false;
			for (int row = 0; row < 8 && !found; ++row) {
				int col = vram_find(v, 0xF200, row, codes, 20); /* (the Short set's cross reaches column 19) */
				if (col >= 0) found = true, grey = (v[0xF200 + 64 * row + 2 * col + 1] & 0x1C) == 0x04;
			}
			if ((!found || grey != m->disabled[k]) && !(bad & TEXT_COMMANDS)) {
				bad |= TEXT_COMMANDS;
				snprintf(why[1], 200, "command %d \"%s\"%s: %s", k, ours, m->disabled[k] ? " (grey)" : "", !found ? "not in the game's command window" : grey ? "grey in the game's" : "not grey in the game's");
			}
		}
	}
	/* the enemies, as sets of names */
	{
		char g[4][16], r[6][16];
		bool rCan[6] = { false };
		int ng = 0, nr = 0;
		/* (a monster that came onto the field during the battle is there, and
		 * can be targeted, $2F2F, seconds before the game makes its list of
		 * names again: Chupon 255 frames, Chaser's first Trapper 165. RetroDS
		 * names it by then, FF6-3: not a difference) */
		uint8_t canTarget = emu_read8(e, 0x7E2F2F);
		for (int k = 0; k < 4; ++k) {
			vram_text(v, 0xF000, 1 + 2 * k, 2, 10, g[ng], sizeof g[0]);
			trim(g[ng]);
			/* (FF6-2: a countdown on the window's last line, as the game
			 * writes it each second: RetroDS's must read the same, a second
			 * either way) */
			int mm, ss;
			char tail;
			if (k == 3 && sscanf(g[ng], "%d:%2d%c", &mm, &ss, &tail) == 2) {
				int game = mm * 60 + ss, d = view->timer - game;
				if (view->timer < 0 || d < -1 || d > 1)
					bad |= TEXT_ENEMIES, snprintf(why[2], 200, "the game's window has the countdown \"%s\", RetroDS %d:%02d", g[ng], view->timer < 0 ? -1 : view->timer / 60, view->timer < 0 ? 0 : view->timer % 60);
				f6Countdown = game;
				continue;
			}
			if (g[ng][0]) ++ng;
		}
		for (int i = 0; i < view->nEnemies; ++i) {
			char codes[16];
			ff6_enemy_name(f6rom, m, view->enemy[i], codes); /* (as the pages name it: not at all if the game hides it) */
			ff6_ascii(codes, r[nr], sizeof r[0]);
			trim(r[nr]);
			int at = nr;
			for (int j = 0; j < nr; ++j) at = !strcmp(r[j], r[nr]) ? j : at;
			rCan[at] |= canTarget >> view->enemy[i] & 1;
			if (at == nr) ++nr;
		}
		/* a name RetroDS shows must be in the game's own list of names ($200D:
		 * four kinds; its window is written from it a little later, so the
		 * window itself can lag: FlameEater's Balloons are in the list before
		 * they're in the window) */
		bool early = false;
		for (int i = 0; i < nr && !(bad & TEXT_ENEMIES); ++i) {
			bool in = !r[i][0];
			for (int k = 0; k < 4; ++k) {
				uint16_t id = emu_read16(e, 0x7E200D + 2 * (uint32_t) k);
				char codes[16], nm[16];
				if (id == 0xFFFF) continue;
				ff6_monster_name(f6rom, id & 0x1FF, codes);
				ff6_ascii(codes, nm, sizeof nm);
				trim(nm);
				in |= !strcmp(nm, r[i]);
			}
			/* (ahead of the game's list, for a monster it lets be targeted:
			 * counted, and a difference only past fifteen seconds. The game
			 * makes its list again when an action has played out: Shiva,
			 * after Ifrit, 596 frames in the staging run) */
			if (!in && rCan[i] && f6NameEarly < 900) {
				early = in = true;
				if (++f6NameEarly > f6NameEarlyMax) f6NameEarlyMax = f6NameEarly, snprintf(f6NameEarlyWho, sizeof f6NameEarlyWho, "%s", r[i]);
			}
			if (!in) bad |= TEXT_ENEMIES, snprintf(why[2], 200, "RetroDS names \"%s\", the game's list of names ($200D) doesn't hold it (its window has %d names: \"%s\" ...)", r[i], ng, ng ? g[0] : "");
		}
		if (!early && !(bad & TEXT_ENEMIES)) f6NameEarly = 0;
		/* (a name the game's window has and RetroDS doesn't isn't a failure:
		 * the game leaves a name up for a monster that has left the field,
		 * as Wrexsoul hidden in a character, and at a battle's end. Counted,
		 * for the census: f6TextOnlyGame) */
		for (int j = 0; j < ng && view->nEnemies; ++j) {
			bool in = false;
			for (int i = 0; i < nr; ++i) in |= !strcmp(g[j], r[i]);
			if (!in && strcmp(f6TextOnlyGame, g[j])) {
				snprintf(f6TextOnlyGame, sizeof f6TextOnlyGame, "%s", g[j]);
				printf("ff6 text note (frame %lu): the game's window names \"%s\", RetroDS has no enemy of that name on the field (%d alive)\n", (unsigned long) e->frames, g[j], view->nEnemies);
			}
		}
		/* what matters to a finger: every monster the game lets be targeted
		 * now ($0092) has a button on the target page */
		if (m->open && !m->closing && m->menu == FF6_MENU_TARGET && m->shown == FF6_MENU_TARGET) {
			for (int n = 0; n < 6 && !(bad & TEXT_ENEMIES); ++n) {
				if (!(m->validMons >> n & 1)) continue;
				/* (a monster that has died stays in the mask till the battle's
				 * over, and one that is leaving, its Escape still playing, is
				 * already marked gone in $3A3A: formation $1A5 in Active mode) */
				if (!(emu_read8(e, 0x7E3AA8 + 2 * (uint32_t) n) & 1) || (emu_read8(e, 0x7E3EEC + 2 * (uint32_t) n) & 0x80)) continue;
				if (emu_read8(e, 0x7E3A3A) >> n & 1) continue;
				bool has = false;
				for (int i = 0; i < view->nEnemies; ++i) has |= view->enemy[i] == n;
				if (!has) bad |= TEXT_ENEMIES, snprintf(why[2], 200, "the game lets monster %d be targeted ($0092 %02X), RetroDS has no button for it", n, m->validMons);
			}
		}
	}
	/* the open list: the four rows the game's window shows. Not after a
	 * tap of RetroDS's own wrote the list's scroll (a row outside the
	 * game's window): the game takes its cursor from there but draws its
	 * window again only when it scrolls itself, so its window shows the
	 * rows from before till then (f6ListStale, counted) */
	static int staleMenu = -1, staleSlot = -1;
	/* (till that character's menu closes: the game draws a list's four rows
	 * when it opens it for a turn, and one row for each line it scrolls
	 * itself, so after such a tap its window can hold rows from before and
	 * after for the rest of the turn) */
	if (!m->open || m->slot != staleSlot) staleMenu = -1;
	if (f6ListWrote) {
		f6ListWrote = false;
		staleMenu = m->shown, staleSlot = m->slot;
	}
	if (staleMenu >= 0) ++f6ListStale;
	if (staleMenu < 0 && m->open && !m->closing && ff6_list_menu(m->shown) && m->menu == m->shown && m->shown != FF6_MENU_ESPER && view->listCols > 0) {
		/* (the ring: the window's top row is in place ($7AFD + 1) % 5, the next rows after it) */
		int ring0 = (emu_read8(e, 0x7E7AFD) + 1) % 5;
		for (int r = view->listGameTop; r < view->listGameTop + 4; ++r) {
			int place = (ring0 + r - view->listGameTop) % 5;
			vram_text(v, 0xF800, 1 + 2 * place, 0, 32, game, sizeof game);
			for (int c = 0; c < view->listCols; ++c) {
				int i = r * view->listCols + c;
				char codes[16];
				ff6_list_row_name(f6rom, view, i, codes);
				if (!codes[0]) continue;
				ff6_ascii(codes, ours, sizeof ours);
				trim(ours);
				if (!ours[0]) continue;
				int col = vram_find(v, 0xF800, 1 + 2 * place, codes, 32);
				bool at = col >= 0, grey = at && (v[0xF800 + 64 * (1 + 2 * place) + 2 * col + 1] & 0x1C) == 0x04;
				if ((!at || grey != view->listOff[i]) && !(bad & TEXT_LIST)) {
					bad |= TEXT_LIST;
					snprintf(why[3], 200, "row %d \"%s\"%s: %s (the game's line: \"%s\")", i, ours, view->listOff[i] ? " (grey)" : "",
					         !at ? "not in the game's list there" : grey ? "grey in the game's" : "not grey in the game's", game);
				}
			}
		}
	}
	return bad;
}

/* the soak's own dice (seeded: a run can be made again) */
static uint32_t f6seed = 1;
static uint32_t f6_rand(void) {
	f6seed ^= f6seed << 13, f6seed ^= f6seed >> 17, f6seed ^= f6seed << 5;
	return f6seed;
}

/* the menu each battle command opens (the disassembly's InitCmdSelectTbl):
 * what a tap on a command must bring the game to, unless it needs no more
 * (the menu closes) */
static int f6_cmd_menu(int cmd) {
	switch (cmd & 0x7F) {
	case 0x01: return FF6_MENU_ITEM;
	case 0x02: case 0x17: return FF6_MENU_MAGIC;
	case 0x07: return FF6_MENU_BUSHIDO;
	case 0x08: return FF6_MENU_THROW;
	case 0x09: return FF6_MENU_TOOLS;
	case 0x0A: return FF6_MENU_BLITZ;
	case 0x0C: return FF6_MENU_LORE;
	case 0x0F: return FF6_MENU_SLOT;
	case 0x10: return FF6_MENU_RAGE;
	case 0x13: return FF6_MENU_DANCE;
	case 0x14: return FF6_MENU_ROW;
	case 0x15: return FF6_MENU_DEF;
	case 0x1D: return FF6_MENU_MAGITEK;
	default: return FF6_MENU_TARGET;
	}
}

/* ff6 soak: FRAMES of battle with seeded random taps and pad presses, as
 * the app would take them, checked after every frame. Returns its failures */
static int f6_soak(Emu* e, const char* romPath, int frames, uint32_t seed) {
	static Ff6Button btn[64];
	f6_start(e, romPath);
	f6seed = seed ? seed : 1;
	int fails = 0, taps = 0, taken = 0, pads = 0, heldFrames = 0, ran = 0, expect = -1, expectLeft = 0, expectSlot = 0, expectFrom = 0;
	int range0 = ff6_range_errors, dropped0 = f6play.dropped, refused0 = f6play.refused;
	long looks0 = f6play.look.looks, searches0 = f6play.look.searches;
	double lookMs0 = f6lookMs;
	bool wasCovered = ff6_play_cover(&f6play);
	int coveredFrames = 0, offOnTurn = 0;
	int textRun[4] = { 0, 0, 0, 0 }, textFails[4] = { 0, 0, 0, 0 }, textFrames = 0, padEnd = -100;
	long stale0 = f6ListStale;
	int early0 = f6NameEarlyMax;
	bool textArmed = f6play.valid && f6play.look.what != FF6_SEEN_NONE;
	uint32_t padKey = 0;
	int padLeft = 0;
	char expectWhat[64] = "";
	#define FAIL(...) do { if (++fails <= 20) printf("ff6 soak FAIL (frame %d): ", ran), printf(__VA_ARGS__), printf("\n"); } while (0)
	for (; ran < frames && ff6_part(e) == FF6_BATTLE; ++ran) {
		const Ff6Battle* b = &f6play.view.menu;
		/* something to do, now and then: a tap on a button of the page as
		 * drawn (or anywhere on it), or a press of the pad */
		if (!ff6_play_busy(&f6play) && padLeft <= 0 && f6play.valid && f6_rand() % 6 == 0) {
			uint32_t r = f6_rand() % 100;
			if (r < 60) {
				int n = ff6_play_drawn(&f6play) ? ff6_page_buttons(f6rom, &f6play.drawn, btn, 64) : 0, x = (int) (f6_rand() % FF6_BATTLE_W), y = (int) (f6_rand() % FF6_BATTLE_H);
				const Ff6Button* k = n && r < 55 ? &btn[f6_rand() % (uint32_t) n] : NULL;
				if (k) x = k->x + k->w / 2, y = k->y + k->h / 2;
				int arg = -1, hit = ff6_play_tap(&f6play, e, f6rom, x, y, &arg);
				++taps;
				if (getenv("FF6_SOAK_LOG")) printf("ff6 soak act (frame %d): tap %d,%d %s %d%s; menu %02X %02X\n", ran, x, y, ff6_hit_name(hit), arg, ff6_play_busy(&f6play) ? " taken" : "", b->menu, b->next);
				if (k && (hit != k->hit || arg != k->arg) && ff6_play_drawn(&f6play)) FAIL("the button %s %d \"%s\" tapped at its middle hit %s %d", ff6_hit_name(k->hit), k->arg, k->label, ff6_hit_name(hit), arg);
				if (ff6_play_busy(&f6play)) {
					++taken;
					/* (a list row outside the four lines the game's window shows: the tap writes the list's scroll) */
					if (hit == FF6_HIT_ROW && arg != FF6_ESPER && ff6_battle_page(&f6play.drawn) == FF6_PAGE_LIST && f6play.drawn.listCols > 0) {
						int line = arg / f6play.drawn.listCols;
						if (line < f6play.view.listGameTop || line > f6play.view.listGameTop + 3) f6ListWrote = true;
					}
					/* a command taken: the menu it must open (not when the pad was
					 * pressed just before: the game may still be acting on that) */
					if (ran - padEnd < 20) expect = -1;
					else if (hit == FF6_HIT_COMMAND && !f6play.drawn.menu.control)
						expect = f6_cmd_menu(f6play.drawn.menu.cmd[arg & 3]), expectLeft = 150, expectSlot = b->slot, expectFrom = b->shown, snprintf(expectWhat, sizeof expectWhat, "command %02X tapped", f6play.drawn.menu.cmd[arg & 3]);
					else if (hit == FF6_HIT_ROWCMD || hit == FF6_HIT_DEF)
						expect = hit == FF6_HIT_DEF ? FF6_MENU_DEF : FF6_MENU_ROW, expectLeft = 150, expectSlot = b->slot, expectFrom = b->shown, snprintf(expectWhat, sizeof expectWhat, "%s tapped", ff6_hit_name(hit));
				}
			} else {
				static const uint32_t pad[] = { K_UP, K_DOWN, K_LEFT, K_RIGHT, K_A, K_B, K_UP, K_DOWN, K_LEFT, K_RIGHT, K_A, K_X, K_Y, K_L, K_R };
				padKey = pad[f6_rand() % (sizeof pad / sizeof pad[0])], padLeft = 3 + (int) (f6_rand() % 12), ++pads;
				expect = -1; /* (the player's own press: whatever it opens) */
				if (getenv("FF6_SOAK_LOG")) printf("ff6 soak act (frame %d): pad %X for %d; menu %02X %02X\n", ran, (unsigned) padKey, padLeft, b->menu, b->next);
			}
		}
		frame(e, padLeft > 0 ? padKey : 0);
		if (padLeft > 0) padEnd = ran;
		--padLeft;
		b = &f6play.view.menu;
		/* after the frame: the page against the game */
		if (f6play.valid && b->open && !b->closing && b->shown != FF6_SHOWN_HOLD) {
			if (f6play.drawn.menu.shown != b->shown || f6play.drawn.menu.slot != b->slot)
				FAIL("the game's menu is %02X %02X (slot %d), the page %02X (slot %d)", b->menu, b->next, b->slot, f6play.drawn.menu.shown, f6play.drawn.menu.slot);
			heldFrames = 0;
		} else if (f6play.valid && b->open && !b->closing && ++heldFrames == 180) {
			FAIL("the game's menu has been at %02X %02X for 180 frames, a state the page only waits through", b->menu, b->next);
		}
		if (b->open && b->menu > 0x41) FAIL("a menu state past the game's table: %02X", b->menu);
		/* FF6-2's cover: never over the game's dialogue window; and once on,
		 * never off on someone's turn (their menu open: a flicker), but for
		 * a list with nothing in it to recognize */
		bool cover = ff6_play_cover(&f6play), dlg = emu_read8(e, 0x7E64D5) != 0;
		coveredFrames += cover;
		if (cover && dlg) FAIL("the party's list covers the game's dialogue window");
		/* (in a state that takes the pad: a window that waits to open while
		 * the game is busy holds the windows half way, and is an episode) */
		if (wasCovered && !cover && f6play.valid && !dlg && b->open && !b->closing && b->menu == b->shown && !f6play.look.blank && ++offOnTurn <= 3)
			FAIL("the party's list came off the game screen on a turn: menu %02X %02X (slot %d), nothing recognized for %d frames", b->menu, b->next, b->slot, f6play.look.unseenRun);
		wasCovered = cover;
		/* the game's own text against RetroDS's: a difference that holds for
		 * 45 frames (the game writes its windows a few frames after its
		 * memory changes; HP counts) */
		char why[4][200];
		/* (from the first time the game's windows were recognized in its
		 * picture: as a battle starts RetroDS reads the party and the
		 * enemies from memory about a second before the game writes them
		 * into its windows) */
		if (!f6play.valid) textArmed = false;
		else if (f6play.look.what != FF6_SEEN_NONE) textArmed = true;
		int tb = textArmed ? f6_text_check(e, why) : 0;
		textFrames += textArmed;
		for (int k = 0; k < 4; ++k) {
			if (!(tb >> k & 1)) textRun[k] = 0;
			else if (++textRun[k] == 45 && ++textFails[k] <= 2) FAIL("%s differ from the game's own windows: %s", textKinds[k], why[k]);
		}
		/* a tapped command's menu */
		if (expect >= 0) {
			if (!b->open || b->closing || b->slot != expectSlot || (b->shown == expect && b->menu == expect)) expect = -1;
			else if (b->shown != FF6_SHOWN_HOLD && b->menu == b->shown && b->shown != FF6_MENU_COMMANDS && b->shown != expect && b->shown != expectFrom) {
				/* (expectFrom: Row's or Def.'s window the tap began in, closed first) */
				FAIL("%s: the game went to %02X, not %02X", expectWhat, b->shown, expect);
				expect = -1;
			} else if (--expectLeft <= 0) {
				if (!ff6_play_busy(&f6play) && b->shown == FF6_MENU_COMMANDS) FAIL("%s: the game stayed at the commands", expectWhat);
				expect = -1;
			}
		}
	}
	if (ff6_range_errors != range0) FAIL("%d names asked for past their tables' ends", ff6_range_errors - range0);
	if (f6play.refused != refused0) FAIL("%d writes refused (off FF6-3's list)", f6play.refused - refused0);
	#undef FAIL
	printf("ff6 soak: %d frames, %d taps (%d taken, %d dropped before their last press), %d pad presses, %d failures%s\n", ran, taps, taken,
	       f6play.dropped - dropped0, pads, fails, ff6_part(e) == FF6_BATTLE ? "" : "; the battle ended");
	printf("ff6 text: the game's windows in video memory against RetroDS's, %d frames: the party %d, the commands %d, the enemies %d, the open list %d differences that held\n", textFrames,
	       textFails[0], textFails[1], textFails[2], textFails[3]);
	if (f6NameEarlyMax > early0) printf("ff6 text note: RetroDS named \"%s\" %d frames before the game's own list of names held it (on the field and to be targeted meanwhile)\n", f6NameEarlyWho, f6NameEarlyMax);
	if (f6ListStale != stale0) printf("ff6 text note: %ld frames the game's own list window showed the rows from before a tap that went outside it (the game draws it again when it scrolls)\n", f6ListStale - stale0);
	printf("ff6 cover: the party's list on the game screen %d of %d frames; the picture looked at %ld times, %ld searches of the whole strip, %.3f ms a frame (host)\n", coveredFrames, ran,
	       f6play.look.looks - looks0, f6play.look.searches - searches0, ran ? (f6lookMs - lookMs0) / ran : 0.0);
	return fails;
}

static void frame(Emu* e, uint32_t keys) {
	if (f6on && e == &inst[0]) {
		Ff6Part pt = ff6_part(e);
		if (pt == FF6_MENU && ff6_ending(e, f6rom)) pt = FF6_OTHER; /* (as the app: the ending's cinematics aren't a menu) */
		keys = ff6_play_keys(&f6play, e, keys);
		keys = ff6_out_keys(&f6out, e, pt, keys);
	}
	emu_frame(e, keys);
	if (f6on && e == &inst[0]) f6_tick(e);
	if (altTrack && alt && e == &inst[0]) alt_update(e);
	if (raClient && e == raEmu) rc_client_do_frame(raClient);
}

static void alttp_cmd(Emu* e, const char* romPath, const char* line) {
	char sub[16] = "", name[512] = "";
	int zoom = 1, x = 0, y = 0, w = 256, h = 224;
	sscanf(line, "%*s %15s %511s %d %d %d %d %d", sub, name, &zoom, &x, &y, &w, &h);
	if (!alt_open(romPath)) return;
	char path[1200];
	if (!strcmp(sub, "on") || !strcmp(sub, "off")) {
		altTrack = sub[1] == 'n';
		if (altTrack) alt_update(e);
	} else if (!strcmp(sub, "items")) {
		alt_update(e);
		out_path(path, sizeof path, name, ".png");
		bool ok = write_png(path, alttp_items(alt), ALTTP_W, ALTTP_H, ALTTP_W);
		printf("alttp items %s: %s\n", path, ok ? "ok" : "FAILED");
	} else if (!strcmp(sub, "seen")) {
		/* (zoom, x, y, w, h: the world and the squares, a pixel each) */
		if (w < 1 || h < 1 || w > 256 || h > 256) return;
		uint32_t* px = malloc((size_t) w * h * 4);
		for (int gy = 0; px && gy < h; ++gy) {
			for (int gx = 0; gx < w; ++gx) px[gy * w + gx] = alttp_seen_at(alt, zoom, (x + gx) * 16, (y + gy) * 16) ? 0xFFFFFFFFu : 0xFF000000u;
		}
		out_path(path, sizeof path, name, ".png");
		bool ok = px && write_png(path, px, w, h, w);
		printf("alttp seen %s: %s\n", path, ok ? "ok" : "FAILED");
		free(px);
	} else if (!strcmp(sub, "piece")) {
		/* (zoom, x, y: the world, the piece, the level) */
		int n = ALTTP_PIECE >> (y < 0 ? 0 : y > 4 ? 4 : y);
		uint32_t* px = malloc((size_t) ALTTP_PIECE * ALTTP_PIECE * 4);
		double t0 = now_ms();
		if (px) alttp_piece(alt, zoom, x, y, px);
		double t1 = now_ms();
		out_path(path, sizeof path, name, ".png");
		bool ok = px && write_png(path, px, n, n, n);
		printf("alttp piece %s (version %u, %.1f ms): %s\n", path, alttp_piece_version(alt, zoom, x), t1 - t0, ok ? "ok" : "FAILED");
		free(px);
	} else if (!strcmp(sub, "goals")) {
		alt_update(e);
		const AltGoal* g;
		int n = alttp_goals(alt, &g);
		printf("alttp goals: %d\n", n);
		for (int i = 0; i < n; ++i) printf("  %d,%d size %d from %d,%d\n", g[i].x, g[i].y, g[i].size, g[i].dx, g[i].dy);
	} else if (!strcmp(sub, "marker")) {
		alt_update(e);
		size_t n;
		const uint8_t* wr = emu_memory(e, EMU_MEM_WRAM, &n);
		int world, lx, ly;
		alttp_link(alt, &world, &lx, &ly);
		out_path(path, sizeof path, name, ".png");
		bool ok = write_png(path, alttp_marker(alt), 32, 32, 32);
		/* (the marker's top left on the picture: Link's place less the camera) */
		int px = lx - 16 - (wr[0xE2] | wr[0xE3] << 8), py = ly - 16 - (wr[0xE8] | wr[0xE9] << 8) - 1;
		printf("alttp marker %s (on the picture at %d,%d): %s\n", path, px, py, ok ? "ok" : "FAILED");
	} else if (!strcmp(sub, "map")) {
		if (w < 1 || h < 1 || w > 4096 || h > 4096) return;
		uint32_t* px = malloc((size_t) w * h * 4);
		int world, lx, ly;
		alttp_link(alt, &world, &lx, &ly);
		alttp_compose(alt, world, zoom, x, y, w, h, px);
		out_path(path, sizeof path, name, ".png");
		bool ok = px && write_png(path, px, w, h, w);
		printf("alttp map %s (world %d, Link %d,%d): %s\n", path, world, lx, ly, ok ? "ok" : "FAILED");
		free(px);
	} else if (!strcmp(sub, "dungeon")) {
		size_t vn;
		alt_update(e);
		const uint8_t* v = emu_memory(e, EMU_MEM_VRAM, &vn);
		int floor = ALTTP_FLOOR_AS_GAME;
		sscanf(line, "%*s %*s %*s %d", &floor);
		const uint32_t* px = alttp_dungeon_map(alt, v, floor);
		out_path(path, sizeof path, name, ".png");
		bool ok = px && write_png(path, px, ALTTP_W, ALTTP_H, ALTTP_W);
		printf("alttp dungeon %s: %s\n", path, ok ? "ok" : px ? "FAILED" : "not in a dungeon");
	} else if (!strcmp(sub, "select")) {
		size_t n;
		alt_update(e);
		const uint8_t* wr = emu_memory(e, EMU_MEM_WRAM, &n);
		Write out[32];
		int k = alttp_select(alt, wr, atoi(name), out, 32), nOk;
		const WriteRange* ok = alttp_write_ranges(&nOk);
		int done = k > 0 ? emu_apply(e, "alttp select", out, k, ok, nOk) : 0;
		printf("alttp select %d: %d byte(s) written%s\n", atoi(name), done < 0 ? 0 : done, done < 0 ? " (REFUSED: off the list)" : "");
	} else if (!strcmp(sub, "offlist")) {
		size_t n;
		const uint8_t* wr = emu_memory(e, EMU_MEM_WRAM, &n);
		uint8_t before = wr ? wr[0x10] : 0;
		Write w[2] = { { 0x7E0202, 1 }, { 0x7E0010, (uint8_t) (before ^ 0xFF) } }; /* (one listed, one not) */
		int nOk;
		const WriteRange* ok = alttp_write_ranges(&nOk);
		uint8_t item = wr ? wr[0x202] : 0;
		int done = emu_apply(e, "offlist", w, 2, ok, nOk);
		printf("alttp offlist: %s; $7E0010 %s, $7E0202 %s\n", done < 0 ? "refused" : "APPLIED", wr && wr[0x10] == before ? "unchanged" : "CHANGED",
		       wr && wr[0x202] == item ? "unchanged" : "CHANGED");
	} else if (!strcmp(sub, "take")) {
		size_t n, vn;
		const uint8_t* wr = emu_memory(e, EMU_MEM_WRAM, &n);
		const uint8_t* v = emu_memory(e, EMU_MEM_VRAM, &vn);
		if (wr && v) alttp_capture_now(alt, wr, v);
	} else if (!strcmp(sub, "merge")) {
		FILE* f = fopen(name, "rb");
		uint8_t* d = NULL;
		long n = 0;
		if (f) {
			fseek(f, 0, SEEK_END), n = ftell(f), fseek(f, 0, SEEK_SET);
			d = n > 0 ? malloc((size_t) n) : NULL;
			if (d && fread(d, 1, (size_t) n, f) != (size_t) n) n = 0;
			fclose(f);
		}
		bool ok = d && n > 0 && alttp_seen_merge(alt, d, (size_t) n);
		free(d);
		printf("alttp merge %s: %s\n", name, ok ? "ok" : "FAILED");
	} else if (!strcmp(sub, "save") || !strcmp(sub, "load")) {
		double t0 = now_ms();
		bool ok = sub[0] == 's' ? alttp_save_seen(alt, name) : alttp_load_seen(alt, name);
		struct stat st;
		printf("alttp %s %s: %s (%.1f ms, %lld bytes)\n", sub, name, ok ? "ok" : "FAILED", now_ms() - t0,
		       stat(name, &st) == 0 ? (long long) st.st_size : -1LL);
	}
}

/* ---- state copy ---- */

static uint8_t* stateBuf;
static size_t stateCap;

/* A's state into B; returns ms, or -1 */
static double copy_state(Emu* from, Emu* to, size_t* sizeOut) {
	double t0 = now_ms();
	size_t n = emu_state_size(from);
	if (n > stateCap) {
		free(stateBuf);
		stateBuf = malloc(n);
		stateCap = n;
	}
	if (!emu_state_save(from, stateBuf) || !emu_state_load(to, stateBuf)) return -1;
	if (sizeOut) *sizeOut = n;
	return now_ms() - t0;
}

/* ---- map capture ---- */

typedef struct { uint32_t addr, value, mask; } Cond;

static bool conds_hold(Emu* e, const Cond* c, int n) {
	for (int i = 0; i < n; ++i) {
		uint32_t v = c[i].mask > 0xFF ? emu_read16(e, c[i].addr) : emu_read8(e, c[i].addr);
		if ((v & c[i].mask) != c[i].value) return false;
	}
	return true;
}

static int count_diff(const uint32_t* a, const uint32_t* b, size_t n) {
	int d = 0;
	for (size_t i = 0; i < n; ++i) d += (a[i] & 0xFFFFFF) != (b[i] & 0xFFFFFF);
	return d;
}

static bool all_black(const Emu* e) {
	for (size_t i = 0; i < (size_t) e->w * e->h; ++i) {
		if (e->fb[i] & 0xFFFFFF) return false;
	}
	return true;
}

static void mapcap(char* args) {
	char name[256] = "map";
	uint32_t press = K_START;
	int hold = 4, stable = 8, maxdiff = 64, maxFrames = 600;
	bool blind = true, verbose = false;
	Cond conds[4];
	int nConds = 0;
	char* save = NULL;
	for (char* tok = strtok_r(args, " \t", &save); tok; tok = strtok_r(NULL, " \t", &save)) {
		char* eq = strchr(tok, '=');
		if (!eq) {
			snprintf(name, sizeof name, "%s", tok);
			continue;
		}
		*eq = 0;
		const char* v = eq + 1;
		if (!strcmp(tok, "press")) press = parse_keys(v);
		else if (!strcmp(tok, "hold")) hold = atoi(v);
		else if (!strcmp(tok, "stable")) stable = atoi(v);
		else if (!strcmp(tok, "maxdiff")) maxdiff = atoi(v);
		else if (!strcmp(tok, "max")) maxFrames = atoi(v);
		else if (!strcmp(tok, "blind")) blind = atoi(v) != 0;
		else if (!strcmp(tok, "verbose")) verbose = atoi(v) != 0;
		else if (!strcmp(tok, "until") && nConds < 4) {
			unsigned a = 0, val = 0, mask = 0xFF;
			if (sscanf(v, "%x:%x:%x", &a, &val, &mask) >= 2) conds[nConds++] = (Cond) { a, val, mask };
		}
	}
	Emu* a = &inst[0];
	Emu* b = &inst[1];
	double t0 = now_ms();
	size_t stateSize = 0;
	double copyMs = copy_state(a, b, &stateSize);
	if (copyMs < 0) {
		printf("mapcap %s: state copy failed\n", name);
		return;
	}
	int f = 0;
	for (; f < hold; ++f) blind ? emu_frame_blind(b, press) : emu_frame(b, press);

	/* until the conditions hold: without drawing if blind */
	int condFrame = -1;
	while (f < maxFrames && nConds && !conds_hold(b, conds, nConds)) {
		blind ? emu_frame_blind(b, 0) : emu_frame(b, 0);
		++f;
	}
	if (nConds && f < maxFrames) condFrame = f;

	/* then until the picture holds still (not black) for `stable` frames */
	size_t cap = 0;
	uint32_t* prev = NULL;
	int quiet = 0, settleFrame = -1;
	while (f < maxFrames) {
		emu_frame(b, 0);
		++f;
		size_t n = (size_t) b->w * b->h;
		int diff = prev && n == cap ? count_diff(prev, b->fb, n) : -1;
		if (verbose) printf("  frame %d: %d pixels changed%s\n", f, diff, all_black(b) ? " (black)" : "");
		if (nConds && !conds_hold(b, conds, nConds)) quiet = 0;
		else if (diff >= 0 && !all_black(b) && diff <= maxdiff) ++quiet;
		else quiet = 0;
		if (n != cap) {
			free(prev);
			prev = malloc(n * sizeof *prev);
			cap = n;
		}
		memcpy(prev, b->fb, n * sizeof *prev);
		if (quiet >= stable) {
			settleFrame = f;
			break;
		}
	}
	free(prev);
	double ms = now_ms() - t0;
	if (settleFrame < 0) printf("mapcap %s: FAILED, not settled within %d frames (conditions %s)\n", name, maxFrames, condFrame >= 0 ? "held" : nConds ? "never held" : "none");
	else printf("mapcap %s: ok: state %zu bytes copied in %.2f ms; conditions at frame %d; settled at frame %d (%d stable); %.1f ms in all\n", name, stateSize, copyMs, condFrame, settleFrame, stable, ms);
	char nm[300];
	snprintf(nm, sizeof nm, "%s-a", name);
	shot(a, nm);
	snprintf(nm, sizeof nm, "%s-b", name);
	shot(b, nm);
}

/* ---- bench ---- */

static void* run_frames(void* p) {
	Emu* e = p;
	emu_frame(e, 0);
	return NULL;
}

/* a fixed input pattern for the comparisons: run right, run left, jump,
 * stand, 30 frames each, so the game state actually moves */
static bool keysFirst; /* script: keysfirst 1 */
static int patternMode = 1; /* script: pattern 0 (no keys), 1 (the pattern), 2 (RIGHT held), 3 (the pattern 15 frames later) */

static uint32_t pattern(int i) {
	static const uint32_t keys[4] = { K_RIGHT, K_LEFT, K_A, 0 };
	if (patternMode == 0) return 0;
	if (patternMode == 2) return K_RIGHT;
	if (patternMode == 3) return keys[((i + 15) / 30) % 4]; /* changes away from the serializes */
	return keys[(i / 30) % 4];
}

static bool same_machine(Emu* x, Emu* y, int* wramDiff, int* fbDiff) {
	size_t nx, ny;
	uint8_t* wx = emu_memory(x, EMU_MEM_WRAM, &nx);
	uint8_t* wy = emu_memory(y, EMU_MEM_WRAM, &ny);
	*wramDiff = 0;
	for (size_t i = 0; wx && wy && i < nx && i < ny; ++i) {
		if (wx[i] == wy[i]) continue;
		if (*wramDiff < 24) printf("%s%06zX:%02X/%02X", *wramDiff ? " " : "    differing (A/B): ", 0x7E0000 + i, wx[i], wy[i]);
		++*wramDiff;
	}
	if (*wramDiff) printf("\n");
	*fbDiff = x->w == y->w && x->h == y->h ? count_diff(x->fb, y->fb, (size_t) x->w * x->h) : -1;
	return *wramDiff == 0 && *fbDiff == 0;
}

static void bench(int frames) {
	Emu* a = &inst[0];
	Emu* b = &inst[1];
	printf("bench: ROM %s, %d frames per run, state context %d\n", a->gameCode, frames, a->stateContext);

	/* keep a starting point so every test starts from the same moment */
	size_t n = emu_state_size(a);
	uint8_t* start = malloc(n);
	uint8_t* tmp = malloc(n);
	uint8_t* tmp2 = malloc(n);
	emu_state_save(a, start);
	emu_state_load(b, start);

	double t0 = now_ms();
	for (int i = 0; i < frames; ++i) emu_frame(a, 0);
	double vis = (now_ms() - t0) / frames;
	emu_state_load(a, start);
	t0 = now_ms();
	for (int i = 0; i < frames; ++i) emu_frame_blind(a, 0);
	double blind = (now_ms() - t0) / frames;
	printf("  one instance: %.3f ms/frame drawn (%.0f fps), %.3f ms/frame blind (%.0f fps)\n", vis, 1000 / vis, blind, 1000 / blind);

	emu_state_load(a, start);
	t0 = now_ms();
	for (int i = 0; i < frames; ++i) {
		pthread_t t;
		pthread_create(&t, NULL, run_frames, b);
		emu_frame(a, 0);
		pthread_join(t, NULL);
	}
	double par = (now_ms() - t0) / frames;
	printf("  A and B at once on two threads: %.3f ms per frame pair (%.0f fps)\n", par, 1000 / par);

	int reps = 200;
	emu_state_load(a, start);
	t0 = now_ms();
	size_t sz = 0;
	for (int i = 0; i < reps; ++i) sz = emu_state_size(a);
	double sizeMs = (now_ms() - t0) / reps;
	t0 = now_ms();
	for (int i = 0; i < reps; ++i) emu_state_save(a, tmp);
	double saveMs = (now_ms() - t0) / reps;
	t0 = now_ms();
	for (int i = 0; i < reps; ++i) emu_state_load(a, tmp);
	double loadMs = (now_ms() - t0) / reps;
	t0 = now_ms();
	for (int i = 0; i < reps; ++i) emu_state_load(b, tmp);
	double loadBMs = (now_ms() - t0) / reps;
	printf("  state: %zu bytes; serialize_size %.3f ms, serialize %.3f ms, unserialize %.3f ms (same instance), %.3f ms (into B)\n", sz, sizeMs, saveMs, loadMs, loadBMs);

	/* does serializing run the core? two saves in a row with no frame between */
	emu_state_load(a, start);
	emu_frame(a, 0);
	emu_state_save(a, tmp);
	emu_state_save(a, tmp2);
	size_t diffBytes = 0;
	for (size_t i = 0; i < n; ++i) diffBytes += tmp[i] != tmp2[i];
	printf("  two serializes in a row differ in %zu bytes (%s)\n", diffBytes, diffBytes ? "the core ran between them: serialize advances it" : "serialize doesn't run the core");

	/* does serializing the live game every second change where it goes?
	 * A: serialize every 60 frames; B: never; same start, same (no) input */
	emu_state_load(a, start);
	emu_state_load(b, start);
	for (int i = 0; i < 600; ++i) {
		if (i % 60 == 0) {
			if (keysFirst) emu_state_save_live(a, pattern(i), tmp);
			else emu_state_save(a, tmp);
		}
		emu_frame(a, pattern(i));
		emu_frame(b, pattern(i));
	}
	int wd, fd;
	bool same = same_machine(a, b, &wd, &fd);
	printf("  600 frames with input, A serialized every 60, B never: %s (WRAM bytes differing %d, pixels differing %d)\n", same ? "identical" : "DIFFERENT", wd, fd);

	/* is a state copied from A into B faithful? both run 120 frames after */
	emu_state_load(a, start);
	for (int i = 0; i < 30; ++i) emu_frame(a, pattern(i));
	copy_state(a, b, NULL);
	for (int i = 0; i < 240; ++i) {
		emu_frame(a, pattern(i));
		emu_frame(b, pattern(i));
	}
	same = same_machine(a, b, &wd, &fd);
	printf("  copied A into B, 240 frames with input on both: %s (WRAM bytes differing %d, pixels differing %d)\n", same ? "identical" : "DIFFERENT", wd, fd);

	emu_state_load(a, start);
	emu_state_load(b, start);
	free(start);
	free(tmp);
	free(tmp2);
}

/* ---- run-ahead (#135): the real frame must be the same with it on */

static uint64_t fnv(uint64_t h, const void* data, size_t n) {
	const uint8_t* p = data;
	for (size_t i = 0; i < n; ++i) h = (h ^ p[i]) * 1099511628211ull;
	return h;
}
#define FNV0 1469598103934665603ull

typedef struct {
	uint64_t mem, vram, pic;
} AheadSig;

/* a run's sound, every sample in order */
typedef struct {
	int16_t* s;
	size_t n, cap; /* stereo frames */
} AheadSound;

/* the frame just run, as everything but the game's screen reads it; its
 * sound added to snd (NULL: thrown away) */
static void ahead_sig(Emu* e, AheadSig* g, AheadSound* snd) {
	size_t n = 0;
	const uint8_t* m = emu_memory(e, EMU_MEM_WRAM, &n);
	g->mem = m ? fnv(FNV0, m, n) : 0;
	m = emu_memory(e, EMU_MEM_VRAM, &n);
	g->vram = m ? fnv(FNV0, m, n) : 0;
	g->pic = fnv(fnv(FNV0, &e->w, sizeof e->w), e->fb, (size_t) e->w * e->h * 4);
	static int16_t smp[4096 * 2];
	size_t got;
	while ((got = emu_audio_read(e, smp, 4096)) > 0) {
		if (!snd) continue;
		if (snd->n + got > snd->cap) snd->cap = (snd->n + got) * 2, snd->s = realloc(snd->s, snd->cap * 4);
		memcpy(snd->s + snd->n * 2, smp, got * 4);
		snd->n += got;
	}
}

/* the picture the game's screen shows */
static uint64_t ahead_shown(const Emu* e) {
	if (e->ahead > 0) return fnv(fnv(FNV0, &e->aheadW, sizeof e->aheadW), e->aheadFb, (size_t) e->aheadW * e->aheadH * 4);
	return fnv(fnv(FNV0, &e->w, sizeof e->w), e->fb, (size_t) e->w * e->h * 4);
}

/* Two runs' sound, sample for sample; *diff: how many differ */
static bool ahead_same_sound(const AheadSound* a, const AheadSound* b, size_t* diff) {
	*diff = a->n > b->n ? a->n - b->n : b->n - a->n;
	for (size_t i = 0; i < a->n && i < b->n; ++i) *diff += a->s[i * 2] != b->s[i * 2] || a->s[i * 2 + 1] != b->s[i * 2 + 1];
	return !*diff;
}

/* KEYS and the directions by turns, changing every 7 frames: presses that
 * land on every phase of a run-ahead step */
static uint32_t ahead_keys(uint32_t keys, int i) {
	const uint32_t turn[6] = { keys, K_RIGHT, keys | K_LEFT, 0, K_DOWN, keys | K_UP };
	return turn[(i / 7) % 6];
}

/* Against what the real frames are compared. A core with a second copy
 * (bsnes): B, run frame for frame beside A with no run-ahead. bsnes's
 * resampler and the buffer it hands its sound over in are outside its
 * states and live on from run to run, so one copy's sound can't be held
 * against its own of an earlier run; A's and B's can, as long as both have
 * made the same sound until now (none, with nothing run before this; then
 * each run here that comes out the same leaves them so). A core with one
 * copy (SwanStation, which keeps nothing of the kind): A's own run without
 * run-ahead, first. */
static void runahead_cmd(Emu* a, uint32_t keys, const char* keyName, int frames) {
	enum { LAG = 90, MOST = 2 }; /* (the app's most: game.c's RUN_AHEAD_MOST) */
	Emu* b = inst[1].core ? &inst[1] : NULL;
	if (frames <= 0) frames = 600;
	size_t n = emu_state_size(a);
	uint8_t* start = malloc(n);
	uint8_t* endRef = calloc(1, n);
	uint8_t* end = calloc(1, n);
	AheadSig* ref = calloc((size_t) frames, sizeof *ref);
	AheadSound sndRef = { 0 }, snd = { 0 };
	if (!start || !endRef || !end || !ref || !emu_state_save(a, start)) {
		printf("runahead: FAILED (no state)\n");
		return;
	}
	if (b && b->frames != a->frames) printf("runahead: A has run %lu frames and B %lu: their sound may not compare\n", a->frames, b->frames);
	bool same[MOST + 1] = { false };
	char why[MOST + 1][240] = { "" };
	double ms[MOST + 1] = { 0 };
	size_t samples[MOST + 1] = { 0 };
	for (int ahead = b ? 1 : 0; ahead <= MOST; ++ahead) {
		AheadSig g, gb;
		emu_state_load(a, start);
		ahead_sig(a, &g, NULL); /* (the sound still waiting isn't this run's) */
		if (b) emu_state_load(b, start), ahead_sig(b, &gb, NULL);
		snd.n = 0;
		if (b || !ahead) sndRef.n = 0;
		int dMem = 0, dVram = 0, dPic = 0, none = 0, first = -1;
		double plain = 0;
		for (int i = 0; i < frames; ++i) {
			double t0 = now_ms();
			emu_frame_ahead(a, ahead_keys(keys, i), ahead);
			ms[ahead] += (now_ms() - t0) / frames;
			if (ahead && !a->ahead) ++none;
			ahead_sig(a, &g, ahead ? &snd : &sndRef);
			if (b) {
				t0 = now_ms();
				emu_frame(b, ahead_keys(keys, i));
				plain += (now_ms() - t0) / frames;
				ahead_sig(b, &ref[i], &sndRef);
			} else if (!ahead) {
				ref[i] = g;
				continue;
			}
			bool bad = g.mem != ref[i].mem || g.vram != ref[i].vram || g.pic != ref[i].pic;
			dMem += g.mem != ref[i].mem, dVram += g.vram != ref[i].vram, dPic += g.pic != ref[i].pic;
			if (bad && first < 0) first = i;
		}
		if (b) ms[0] = plain;
		if (b) emu_state_save(b, endRef);
		emu_state_save(a, ahead ? end : endRef);
		if (!ahead) continue;
		size_t dState = 0, dSound = 0;
		for (size_t k = 0; k < n; ++k) dState += end[k] != endRef[k];
		bool sameSound = ahead_same_sound(&sndRef, &snd, &dSound);
		samples[ahead] = snd.n;
		same[ahead] = !dMem && !dVram && !dPic && sameSound && !dState && !none;
		if (!same[ahead]) snprintf(why[ahead], sizeof why[ahead], " (frames differing: memory %d, video memory %d, picture %d, the first %d; sound: %zu samples of %zu; the state at the end: %zu bytes; no picture run ahead in %d frames)",
		                           dMem, dVram, dPic, first, dSound, snd.n, dState, none);
	}

	/* KEYS pressed and held from the first frame: how many frames run
	 * before the game's screen shows a picture it wouldn't have. (After
	 * the comparisons: only A runs here.) */
	int lag[MOST + 1] = { 0 };
	for (int ahead = 0; ahead <= MOST; ++ahead) {
		uint64_t still[LAG];
		emu_state_load(a, start);
		for (int i = 0; i < LAG; ++i) emu_frame_ahead(a, 0, ahead), still[i] = ahead_shown(a);
		emu_state_load(a, start);
		for (int i = 0; i < LAG && !lag[ahead]; ++i) {
			emu_frame_ahead(a, keys, ahead);
			if (ahead_shown(a) != still[i]) lag[ahead] = i + 1;
		}
	}
	printf("runahead 0: %d frames, %.3f ms a frame; %s shows in frame %d after the press\n", frames, ms[0], keyName, lag[0]);
	for (int ahead = 1; ahead <= MOST; ++ahead) {
		printf("runahead %d: the real frame %s in %d frames (memory, video memory, picture, %zu samples of sound, the state at the end)%s; %.3f ms a frame; %s shows in frame %d after the press (%d without)\n",
		       ahead, same[ahead] ? "the same" : "DIFFERENT", frames, samples[ahead], why[ahead], ms[ahead], keyName, lag[ahead], lag[0]);
	}
	AheadSig g;
	emu_state_load(a, start);
	ahead_sig(a, &g, NULL);
	free(start), free(endRef), free(end), free(ref), free(sndRef.s), free(snd.s);
}

/* states N [KEYS] (#183): a core that refuses a state it has just saved
 * (SwanStation did, two seconds into Symphony of the Night: its check of the
 * GPU's timing event) can't take back a frame run ahead or rewound, and
 * resets the console when it's asked to; the player's state saved then
 * never loads. After each frame the state is taken and loaded back as a
 * state file is (the normal context) and as run-ahead and rewind load
 * theirs (the same instance). */
static void states_cmd(Emu* e, int frames, uint32_t keys) {
	static const struct { int context; const char* how; } ways[] = {
		{ RETRO_SAVESTATE_CONTEXT_NORMAL, "as a state file" },
		{ RETRO_SAVESTATE_CONTEXT_RUNAHEAD_SAME_INSTANCE, "as run-ahead and rewind" },
	};
	uint8_t* buf = malloc(emu_state_size(e));
	if (!buf) return;
	const int was = e->stateContext;
	bool failed = false;
	for (int i = 0; i < frames && !failed; ++i) {
		frame(e, keys);
		if (!emu_state_save(e, buf)) {
			printf("states: frame %d: FAILED (no state)\n", i + 1);
			failed = true;
		}
		for (size_t w = 0; w < 2 && !failed; ++w) {
			e->stateContext = ways[w].context;
			if (!emu_state_load(e, buf)) {
				printf("states: frame %d of %d (%lu since power-on): the state didn't load back %s: FAILED\n", i + 1, frames, e->frames, ways[w].how);
				failed = true;
			}
		}
	}
	e->stateContext = was;
	if (!failed) printf("states: %d frames, every state loaded back as a state file and as run-ahead and rewind\n", frames);
	free(buf);
}

/* rewind N [KEYS] (#183): N frames recorded as the app's rewind records
 * them, then N steps back */
static void rewind_cmd(Emu* e, int frames, uint32_t keys) {
	if (frames <= 0) frames = 60;
	emu_rewind_init(e, (size_t) frames + 1);
	AheadSig before, after;
	ahead_sig(e, &before, NULL);
	emu_rewind_append(e);
	for (int i = 0; i < frames; ++i) frame(e, keys), emu_rewind_append(e);
	int back = 0;
	while (back < frames && emu_rewind_step(e)) ++back;
	ahead_sig(e, &after, NULL);
	emu_rewind_deinit();
	if (back < frames) printf("rewind: step %d of %d back didn't load: FAILED\n", back + 1, frames);
	else printf("rewind: %d frames back, every step loaded; the game's memory %s and its video memory %s as before them\n", frames,
	            before.mem == after.mem ? "the same" : "DIFFERENT", before.vram == after.vram ? "the same" : "DIFFERENT");
}

/* ---- Symphony of the Night (src/sotn.c): the second screen as composed,
 * W x H of the game's pixels (384 x 216: the Duo's top screen at 5), with
 * the map cursor at its frame 40; the logo's place outlined */
static void sotn_cmd(Emu* e, const char* name, int w, int h) {
	static SotnView v;
	static uint32_t map[SOTN_PIC_W * SOTN_PIC_H];
	if (w <= 0) w = 384;
	if (h <= 0) h = 216;
	if (!sotn_read(e, &v)) {
		printf("sotn: no video RAM\n");
		return;
	}
	uint32_t* px = calloc((size_t) w * h, 4);
	SotnLayout l;
	sotn_compose(&v, px, w, h, &l);
	/* the map at rest, inside the window */
	sotn_map_pixels(&v, map);
	for (int y = 0; y < SOTN_PIC_H; ++y) {
		for (int x = 0; x < SOTN_PIC_W; ++x) {
			int X = l.mapX + x, Y = l.mapY + y;
			if (map[y * SOTN_PIC_W + x] && X >= l.winX && Y >= l.winY && X < l.winX + l.winW && Y < l.winY + l.winH) px[Y * w + X] = map[y * SOTN_PIC_W + x];
		}
	}
	/* the cursor, half and half as the game's */
	uint32_t cur[32 * 32];
	sotn_cursor_pixels(&v, cur);
	int cx, cy, cs;
	sotn_cursor_rect(&v, 40, &cx, &cy, &cs);
	for (int y = 0; y < cs; ++y) {
		for (int x = 0; x < cs; ++x) {
			int X = l.mapX + cx + x, Y = l.mapY + cy + y;
			uint32_t c = cur[(y * 32 / cs) * 32 + x * 32 / cs];
			if (!c || X < 0 || Y < 0 || X >= w || Y >= h) continue;
			uint32_t d = px[Y * w + X], o = 0xFF000000u;
			for (int k = 0; k < 24; k += 8) o |= ((((c >> k) & 255) + ((d >> k) & 255)) / 2) << k;
			px[Y * w + X] = o;
		}
	}
	/* the pane over it, the logo's place outlined */
	if (l.paneW) {
		uint32_t* pane = calloc((size_t) l.paneW * l.paneH, 4);
		sotn_pane_pixels(&v, &l, pane);
		for (int y = 0; y < l.paneH; ++y) memcpy(px + (size_t) (l.paneY + y) * w + l.paneX, pane + (size_t) y * l.paneW, (size_t) l.paneW * 4);
		free(pane);
	}
	for (int x = (int) l.logoX; x < (int) (l.logoX + l.logoW); ++x) px[(int) l.logoY * w + x] = px[(int) (l.logoY + l.logoH) * w + x] = 0xFF00FFFFu;
	char path[1200];
	out_path(path, sizeof path, name, ".png");
	write_png(path, px, w, h, w);
	printf("sotn %s: state %d, rooms %d, %s castle, square %d,%d, window %d,%d,%d, logo %.0fx%.0f at %.0f,%.0f\n", path, v.state, v.rooms,
	       v.inverted ? "inverted" : "first", v.sqX, v.sqY, v.window[0], v.window[1], v.window[2], l.logoW, l.logoH, l.logoX, l.logoY);
	free(px);
}

/* ---- script ---- */

int main(int argc, char** argv) {
	if (argc != 5) {
		fprintf(stderr, "usage: retrods-harness CORE ROM OUTDIR SCRIPT\n");
		return 2;
	}
	const char* core = argv[1];
	const char* rom = argv[2];
	outDir = argv[3];
	mkdir(outDir, 0755);

	/* the core copied to OUTDIR/core-a.so and core-b.so: one copy per instance.
	 * RETRODS_SAVE: a battery save for instance A, copied to OUTDIR/game.srm
	 * first (the game writes to its save: the original is never touched) */
	const System* sys = system_for_path(rom);
	if (!sys) {
		fprintf(stderr, "%s isn't a game RetroDS plays\n", rom);
		return 2;
	}
	if (!emu_set_core_copies(sys->id, core, outDir)) return 1;
	/* RETRODS_BIOS_DIR: the folder with the player's BIOS files
	 * (PlayStation: scph5501.bin) */
	if (getenv("RETRODS_BIOS_DIR")) emu_set_bios_dir(getenv("RETRODS_BIOS_DIR"));
	char save[1200] = "";
	if (getenv("RETRODS_SAVE") && getenv("RETRODS_SAVE")[0]) {
		snprintf(save, sizeof save, "%s/game.srm", outDir);
		size_t n = 0;
		FILE* in = fopen(getenv("RETRODS_SAVE"), "rb");
		FILE* out = in ? fopen(save, "wb") : NULL;
		char buf[1 << 16];
		while (in && out && (n = fread(buf, 1, sizeof buf, in)) > 0) fwrite(buf, 1, n, out);
		if (in) fclose(in);
		if (out) fclose(out);
		if (!in || !out) {
			fprintf(stderr, "can't copy the save %s to %s\n", getenv("RETRODS_SAVE"), save);
			return 1;
		}
	}
	/* (a script with `runahead` compares the sound too: opened with it on) */
	bool sound = false;
	{
		FILE* sf = fopen(argv[4], "r");
		char l[1024];
		while (sf && fgets(l, sizeof l, sf)) sound = sound || !strncmp(l + strspn(l, " \t"), "runahead", 8);
		if (sf) fclose(sf);
	}
	/* (one core copy for a system that has one: instance B stays closed) */
	for (int i = 0; i < 2 && i < sys->coreCopies; ++i) {
		if (!emu_open(&inst[i], rom, i == 0 && save[0] ? save : NULL, sound)) return 1;
	}
	size_t wn = 0, sn = 0;
	emu_memory(&inst[0], EMU_MEM_WRAM, &wn);
	emu_memory(&inst[0], EMU_MEM_SRAM, &sn);
	printf("ROM %s (as played %08X), %dx%d at %.3f fps, work RAM %zu bytes, save RAM %zu bytes, state %zu bytes\n",
	       inst[0].gameCode, inst[0].romCrc, inst[0].w, inst[0].h, inst[0].fps, wn, sn, emu_state_size(&inst[0]));

	FILE* f = fopen(argv[4], "r");
	if (!f) {
		fprintf(stderr, "can't read %s\n", argv[4]);
		return 1;
	}
	char line[1024];
	while (fgets(line, sizeof line, f)) {
		char* hash = strchr(line, '#');
		if (hash) *hash = 0;
		char* p = line + strspn(line, " \t");
		p[strcspn(p, "\r\n")] = 0;
		if (!*p) continue;
		Emu* e = &inst[0];
		if (!strncmp(p, "b ", 2)) e = &inst[1], p += 2;
		else if (!strncmp(p, "a ", 2)) p += 2;

		char cmd[32] = "", s1[512] = "", s2[64] = "", s3[64] = "", s4[64] = "", s5[64] = "";
		sscanf(p, "%31s %511s %63s %63s %63s %63s", cmd, s1, s2, s3, s4, s5);
		if (!strcmp(cmd, "wait")) {
			for (int i = atoi(s1); i > 0; --i) frame(e, 0);
		} else if (!strcmp(cmd, "hold")) {
			uint32_t k = parse_keys(s1);
			for (int i = atoi(s2); i > 0; --i) frame(e, k);
		} else if (!strcmp(cmd, "tap")) {
			uint32_t k = parse_keys(s1);
			int count = *s2 ? atoi(s2) : 1;
			for (int c = 0; c < count; ++c) {
				for (int i = 0; i < 3; ++i) frame(e, k);
				for (int i = 0; i < 9; ++i) frame(e, 0);
			}
		} else if (!strcmp(cmd, "until")) {
			/* wait for the game, not for a count of frames */
			Cond conds[8];
			int nConds = 0, maxFrames = 600, n = 0;
			uint32_t keys = 0;
			char args[1024];
			snprintf(args, sizeof args, "%s", p + strlen("until"));
			for (char* tok = strtok(args, " \t"); tok; tok = strtok(NULL, " \t")) {
				unsigned a = 0, val = 0, mask = 0xFF;
				if (!strncmp(tok, "max=", 4)) maxFrames = atoi(tok + 4);
				else if (!strncmp(tok, "keys=", 5)) keys = parse_keys(tok + 5);
				else if (nConds < 8 && sscanf(tok, "%x:%x:%x", &a, &val, &mask) >= 2) conds[nConds++] = (Cond) { a, val, mask };
				else fprintf(stderr, "until: can't read %s\n", tok);
			}
			while (n < maxFrames && !conds_hold(e, conds, nConds)) frame(e, keys), ++n;
			if (nConds && conds_hold(e, conds, nConds)) {
				printf("until%s: after %d frames\n", p + strlen("until"), n);
			} else {
				printf("until%s: TIMED OUT after %d frames:", p + strlen("until"), n);
				for (int i = 0; i < nConds; ++i)
					printf(" %06X is %X", (unsigned) conds[i].addr, (unsigned) (conds[i].mask > 0xFF ? emu_read16(e, conds[i].addr) : emu_read8(e, conds[i].addr)));
				printf("\nthe script stops here (line: %s)\n", p);
				fflush(stdout);
				fclose(f);
				emu_close(&inst[1]);
				emu_close(&inst[0]);
				return 3;
			}
		} else if (!strcmp(cmd, "ff6")) {
			static int listTop, listSeen = -2, listMenu; /* (the list page's scroll, as the play session's) */
			Ff6Battle b;
			ff6_battle(e, &b);
			if (!strcmp(s1, "part")) {
				printf("ff6 part: %s\n", ff6_part_name(ff6_part(e)));
			} else if (!strcmp(s1, "where")) {
				/* outside battle: which program runs, the field's event script
				 * pointer ($E5 to $E7: CA/0000, the disassembly's NoEvent, when
				 * none runs), the field's flags (user control off $1EB9 bit 7,
				 * the main menu off $1EB8), the countdown timer ($1188 bit 4),
				 * and who the party screen would show */
				Ff6Party party;
				ff6_party_read(e, &party);
				int n = 0;
				for (int k = 0; k < 4; ++k) n += party.m[k].here;
				f6_start(e, rom);
				if (ff6_part(e) == FF6_MENU && ff6_ending(e, f6rom)) printf("ff6 where: the menu program is running the ending's cinematics (the event pointer on command BA): not a menu\n");
				printf("ff6 where: part %s, event %02X%04X, control flags %02X, menu flags %02X, timer %02X, party of %d, control %s (a scene for %d frames), the party screen %s\n",
				       ff6_part_name(ff6_part(e)), emu_read8(e, 0x7E00E7), emu_read16(e, 0x7E00E5), emu_read8(e, 0x7E1EB9), emu_read8(e, 0x7E1EB8), emu_read8(e, 0x7E1188),
				       n, ff6_control(e, ff6_part(e)) ? "yes" : "no", f6walk.scene,
				       (ff6_part(e) == FF6_FIELD || ff6_part(e) == FF6_WORLD) && n && f6walkShown ? "shows" : "doesn't show (the logo)");
				/* FF6-1: the logo held back till the game has shown it; FF6-6: the
				 * dialogue's wait ($D3, its choices $056F) */
				printf("ff6 second: %s; dialogue %s (text %02X, keypress %02X, choices %d)\n", ff6_dark(e, f6rom) ? "black (the title hasn't shown the logo yet)" : "as usual",
				       ff6_dialogue_waits(e, ff6_part(e)) ? "waits for a button" : "not waiting", emu_read8(e, 0x7E0568), emu_read8(e, 0x7E00D3), emu_read8(e, 0x7E056F));
			} else if (!strcmp(s1, "battle")) {
				printf("ff6 battle: open %d, menu %02X, slot %d, cursor %d, commands %d%s %d%s %d%s %d%s%s\n", b.open, b.menu, b.slot, b.cursor,
				       b.cmd[0], b.disabled[0] ? "(grey)" : "", b.cmd[1], b.disabled[1] ? "(grey)" : "", b.cmd[2], b.disabled[2] ? "(grey)" : "",
				       b.cmd[3], b.disabled[3] ? "(grey)" : "", b.shortSet ? ", short" : "");
			} else if (!strcmp(s1, "menu")) {
				static Ff6Rom* from;
				if (!from) from = ff6_rom_load(rom);
				Ff6Party party;
				ff6_party_read(e, &party);
				static uint32_t pic[FF6_PIC_W * FF6_PIC_H];
				ff6_party_draw(from, &party, pic);
				char path[1200];
				out_path(path, sizeof path, s2, ".png");
				printf("ff6 menu %s: %s; style %d; time %d:%02d;", path, write_png(path, pic, FF6_PIC_W, FF6_PIC_H, FF6_PIC_W) ? "ok" : "FAILED", party.style, party.hours, party.minutes);
				for (int k = 0; k < 4; ++k)
					if (party.m[k].here)
						printf(" [%d] char %d lv %d hp %d/%d mp %d/%d%s%s", k, party.m[k].id, party.m[k].level, party.m[k].hp, party.m[k].hpMax, party.m[k].mp,
						       party.m[k].mpMax, party.m[k].showMp ? "" : " (no MP)", party.m[k].backRow ? " back" : "");
				printf("\n");
			} else if (!strcmp(s1, "battlepic")) {
				static Ff6Rom* from;
				if (!from) from = ff6_rom_load(rom);
				Ff6BattleView v;
				ff6_battle_view(e, &v);
				ff6_list_follow(&v, &listTop, &listSeen, &listMenu);
				static uint32_t pic[FF6_BATTLE_W * FF6_BATTLE_H];
				ff6_battle_draw(from, &v, pic);
				char path[1200];
				out_path(path, sizeof path, s2, ".png");
				printf("ff6 battlepic %s: %s\n", path, write_png(path, pic, FF6_BATTLE_W, FF6_BATTLE_H, FF6_BATTLE_W) ? "ok" : "FAILED");
				/* where the hand is: page, menu, the list's first line, the hands */
				int xy[16], n = ff6_battle_hands(xy, 8);
				printf("ff6 hand %s: page %d menu %02X top %d:", s2, ff6_battle_page(&v), v.menu.menu, v.listTop);
				for (int k = 0; k < n; ++k) printf(" %d,%d", xy[2 * k], xy[2 * k + 1]);
				/* and what a tap just right of the first hand hits (as the
				 * play session's): the button it points at; the game's cursor */
				int arg = -1, hit = n ? ff6_battle_hit(&v, xy[0] + 24, xy[1] + 4, &arg) : -1;
				printf(" | hit %d %d | cursor %d list %d\n", hit, arg, v.menu.cursor, v.listCursor);
				/* and the party on the game screen: NAME-strip.png */
				static uint32_t strip[FF6_STRIP_W * FF6_STRIP_H];
				ff6_strip_draw(from, &v, strip);
				out_path(path, sizeof path, s2, "-strip.png");
				write_png(path, strip, FF6_STRIP_W, FF6_STRIP_H, FF6_STRIP_W);
			} else if (!strcmp(s1, "cmd") || !strcmp(s1, "target") || !strcmp(s1, "row")) {
				/* FF6-3: a tap as the play session does it: the menu's cursor
				 * written (cmd ROW, target T: 0-3 the party, 4-9 a monster
				 * slot; row I: a place in the open Magic / Item list), then A */
				Write w[4];
				int v = atoi(s2);
				int n = !strcmp(s1, "cmd") ? ff6_command_writes(&b, v, w) : !strcmp(s1, "target") ? ff6_target_writes(&b, v, w) : ff6_list_writes(&b, v, w);
				printf("ff6 %s %d: %d writes\n", s1, v, n);
				int nOk;
				const WriteRange* ok = ff6_write_ranges(&nOk);
				uint32_t keys[3] = { K_A };
				int nk = !strcmp(s1, "row") ? ff6_list_keys(&b, v, keys) : 1;
				if (n >= 0 && (n == 0 || emu_apply(e, s1, w, n, ok, nOk) == n)) {
					for (int k = 0; k < nk; ++k) {
						for (int i = 0; i < 3; ++i) frame(e, keys[k]);
						for (int i = 0; i < 9; ++i) frame(e, 0);
					}
				}
			} else if (!strcmp(s1, "blitz")) {
				/* FF6-3: a Blitz's code pressed (each 3 frames down, 9 up), A last */
				static Ff6Rom* from;
				if (!from) from = ff6_rom_load(rom);
				uint32_t keys[11];
				int n = ff6_blitz_keys(from, atoi(s2), keys);
				printf("ff6 blitz %d: %d presses\n", atoi(s2), n);
				for (int k = 0; k < n; ++k) {
					for (int i = 0; i < 3; ++i) frame(e, keys[k]);
					for (int i = 0; i < 9; ++i) frame(e, 0);
				}
			} else if (!strcmp(s1, "swd")) {
				/* FF6-3: SwdTech: A when the bar ($7B82, 32 a level) is at s2 */
				int want = atoi(s2), waited = 0;
				while (waited < 3000) {
					int bar = emu_read8(e, 0x7E7B82);
					if ((bar >> 5) == want && (bar & 31) < 28) break;
					frame(e, 0), ++waited;
				}
				printf("ff6 swd %d: after %d frames\n", want, waited);
				for (int i = 0; i < 3; ++i) frame(e, K_A);
				for (int i = 0; i < 9; ++i) frame(e, 0);
			} else if (!strcmp(s1, "page")) {
				/* the page as the play session shows it, as text, beside
				 * what the game's memory says */
				f6_start(e, rom);
				const Ff6BattleView* v = &f6play.drawn;
				uint8_t q[10];
				for (int k = 0; k < 10; ++k) q[k] = emu_read8(e, 0x7E7BC2 + (uint32_t) k);
				printf("ff6 page: %s; the game screen's windows %s; game: part %s, menu %02X %02X %02X %02X, open %d, closing %d, slot %d\n",
				       !f6play.valid ? "none (the logo)" : !ff6_play_drawn(&f6play) ? "the game's own windows" : ff6_page_name(ff6_battle_page(v)),
				       ff6_play_cover(&f6play) ? "covered" : "shown", ff6_part_name(ff6_part(e)), q[0], q[1], q[2], q[3], q[8], q[9], emu_read8(e, 0x7E62CA));
				if (f6play.valid && ff6_play_drawn(&f6play)) {
					static Ff6Button btn[64];
					int n = ff6_page_buttons(f6rom, v, btn, 64);
					for (int k = 0; k < n; ++k) {
						int arg = -1, hit = ff6_battle_hit(v, btn[k].x + btn[k].w / 2, btn[k].y + btn[k].h / 2, &arg);
						printf("ff6 button: %s %d \"%s\" at %d,%d %dx%d%s%s%s\n", ff6_hit_name(btn[k].hit), btn[k].arg, btn[k].label, btn[k].x, btn[k].y,
						       btn[k].w, btn[k].h, btn[k].grey ? " grey" : "", btn[k].hand ? " hand" : "",
						       hit == btn[k].hit && arg == btn[k].arg ? "" : " MISHIT");
					}
					char nm[16];
					for (int k = 0; k < 4; ++k) {
						const Ff6Fighter* f = &v->f[k];
						if (!f->here) continue;
						ff6_ascii(f->name, nm, sizeof nm);
						printf("ff6 fighter: %d \"%s\" hp %d/%d mp %d/%d atb %d portrait %d status %d%s\n", k, nm, f->hp, f->hpMax, f->mp, f->mpMax, f->atb,
						       f->portrait, f->status, v->menu.open && v->menu.slot == k ? " turn" : "");
					}
					/* (FF6-2: the countdown the page shows; the game's own, from
					 * its window, once `ff6 text` or a soak has read it) */
					if (v->timer >= 0) printf("ff6 countdown: the page %d:%02d, the game's window %d:%02d\n", v->timer / 60, v->timer % 60, f6Countdown < 0 ? 0 : f6Countdown / 60, f6Countdown < 0 ? 0 : f6Countdown % 60);
				}
			} else if (!strcmp(s1, "touch") || !strcmp(s1, "tapnow")) {
				/* FF6-3: a tap as the app's: on a button of the page as drawn
				 * (command K, enemy N, party S, row I, esper, back, status,
				 * rowcmd, def, up, down) or at xy X Y of the page; then frames
				 * until its presses have played */
				f6_start(e, rom);
				int x = -1, y = -1;
				if (!strcmp(s2, "xy")) {
					x = atoi(s3), y = atoi(s4);
				} else {
					static Ff6Button btn[64];
					int n = ff6_page_buttons(f6rom, &f6play.drawn, btn, 64);
					int want = !strcmp(s2, "esper") ? FF6_ESPER : *s3 ? atoi(s3) : -1;
					const char* kind = !strcmp(s2, "esper") ? "row" : s2;
					for (int k = 0; k < n && x < 0; ++k)
						if (!strcmp(ff6_hit_name(btn[k].hit), kind) && (btn[k].arg == want || want < 0)) x = btn[k].x + btn[k].w / 2, y = btn[k].y + btn[k].h / 2;
				}
				if (x < 0) {
					printf("ff6 touch %s %s: not on the page\n", s2, s3);
				} else {
					int arg = -1, hit = ff6_play_tap(&f6play, e, f6rom, x, y, &arg), waited = 0;
					bool busy = ff6_play_busy(&f6play) || f6play.bushidoWant >= 0;
					/* (tapnow: the script goes on at once, its presses playing as its frames run) */
					while (!strcmp(s1, "touch") && (ff6_play_busy(&f6play) || f6play.bushidoWant >= 0) && waited < 3000) frame(e, 0), ++waited;
					printf("ff6 %s %s %s: at %d,%d hit %s %d, %s, %d frames\n", s1, s2, s3, x, y, ff6_hit_name(hit), arg, busy ? "taken" : "nothing", waited);
				}
			} else if (!strcmp(s1, "out")) {
				/* FF6-6: a tap on the second screen outside battle, as the app's;
				 * then frames until its press has played */
				f6_start(e, rom);
				Ff6Part pt = ff6_part(e);
				if (pt == FF6_MENU && ff6_ending(e, f6rom)) pt = FF6_OTHER;
				bool took = ff6_out_tap(&f6out, e, pt);
				int waited = 0;
				while (ff6_out_busy(&f6out) && waited < 600) frame(e, 0), ++waited;
				printf("ff6 out: %s, %d frames\n", took ? "the dialogue's A, taken" : "nothing", waited);
			} else if (!strcmp(s1, "cursor")) {
				/* FF6-2: the target page's hand: where the game's target cursor
				 * is (0-3 the party, 4-9 a monster slot; -1 not on one button),
				 * its group and place ($7ACE, $7ACF), its hands ($7B7D to $7B7F),
				 * and the page's button for it */
				f6_start(e, rom);
				int at = ff6_target_at(e, &f6play.view);
				static Ff6Button btn[64];
				int n = f6play.valid && ff6_play_drawn(&f6play) ? ff6_page_buttons(f6rom, &f6play.view, btn, 64) : 0, bx = -1, by = -1;
				char label[24] = "";
				for (int k = 0; k < n; ++k) {
					bool mine = at >= 0 && ((at < 4 && btn[k].hit == FF6_HIT_PARTY && btn[k].arg == at) || (at >= 4 && btn[k].hit == FF6_HIT_ENEMY && btn[k].arg == at - 4));
					if (mine) bx = btn[k].x, by = btn[k].y, snprintf(label, sizeof label, "%s", btn[k].label);
				}
				printf("ff6 cursor: target %d \"%s\" at %d,%d | group %d place %d hands %02X %02X all %02X | menu %02X | moves %d\n", at, label, bx, by, emu_read8(e, 0x7E7ACE),
				       emu_read8(e, 0x7E7ACF), emu_read8(e, 0x7E7B7D), emu_read8(e, 0x7E7B7E), emu_read8(e, 0x7E7B7F), emu_read8(e, 0x7E7BC2), f6play.padMoves);
			} else if (!strcmp(s1, "padoff")) {
				/* FF6-2: the page not on show (one screen): the pad is the game's own */
				f6_start(e, rom);
				f6play.padOff = atoi(s2) != 0;
				printf("ff6 padoff %d\n", f6play.padOff);
			} else if (!strcmp(s1, "hold")) {
				/* FF6-2: a finger held N frames on a list's page arrow (up, down),
				 * as the app's: the tap, then ff6_play_hold a frame at a time */
				f6_start(e, rom);
				static Ff6Button btn[64];
				int n = ff6_page_buttons(f6rom, &f6play.drawn, btn, 64), x = -1, y = -1, turned = 0;
				for (int k = 0; k < n && x < 0; ++k)
					if (!strcmp(ff6_hit_name(btn[k].hit), s2)) x = btn[k].x + btn[k].w / 2, y = btn[k].y + btn[k].h / 2;
				if (x < 0) {
					printf("ff6 hold %s: not on the page\n", s2);
				} else {
					int top = f6play.listTop;
					ff6_play_tap(&f6play, e, f6rom, x, y, NULL);
					for (int i = 1; i <= atoi(s3); ++i) {
						frame(e, 0);
						turned += ff6_play_hold(&f6play, e, f6rom, x, y, i);
					}
					printf("ff6 hold %s %s: the list's top line %d to %d, %d pages turned while held\n", s2, s3, top, f6play.listTop, turned);
				}
			} else if (!strcmp(s1, "trace")) {
				/* N frames (KEYS held), a line each: the game's menu queue and
				 * the page the session shows */
				f6_start(e, rom);
				uint32_t k = *s3 ? parse_keys(s3) : 0;
				for (int i = atoi(s2); i > 0; --i) {
					frame(e, k);
					uint8_t q[10];
					for (int j = 0; j < 10; ++j) q[j] = emu_read8(e, 0x7E7BC2 + (uint32_t) j);
					bool list = f6play.valid && ff6_play_drawn(&f6play) && ff6_battle_page(&f6play.drawn) == FF6_PAGE_LIST;
					printf("ff6 trace: menu %02X %02X %02X open %d closing %d slot %d | page %s", q[0], q[1], q[2], q[8], q[9], emu_read8(e, 0x7E62CA) & 3,
					       !f6play.valid ? "none" : !ff6_play_drawn(&f6play) ? "game" : ff6_page_name(ff6_battle_page(&f6play.drawn)));
					if (list) printf(" %02X", f6play.drawn.menu.shown == FF6_MENU_ESPER ? FF6_MENU_MAGIC : f6play.drawn.menu.shown);
					if (f6play.valid) printf(" slot %d", f6play.drawn.menu.slot);
					printf("\n");
				}
			} else if (!strcmp(s1, "action")) {
				/* the action the menu last finished choosing: the game's buffer of
				 * four at $2BAE (8 bytes: the character's slot, the command, the
				 * attack, the targets: the party, the monsters; X-Magic's second
				 * attack and targets), the one before the one it's filling ($7B80) */
				uint32_t a = 0x7E2BAE + 8 * (uint32_t) ((emu_read8(e, 0x7E7B80) - 1) & 3);
				printf("ff6 action: slot %02X command %02X attack %02X targets %02X %02X second %02X targets %02X %02X\n", emu_read8(e, a), emu_read8(e, a + 1),
				       emu_read8(e, a + 2), emu_read8(e, a + 3), emu_read8(e, a + 4), emu_read8(e, a + 5), emu_read8(e, a + 6), emu_read8(e, a + 7));
			} else if (!strcmp(s1, "header")) {
				/* what's being done, as the target page's header names it */
				f6_start(e, rom);
				char raw[14], nm[24];
				ff6_action_name(f6rom, &f6play.drawn.menu, raw);
				ff6_ascii(raw, nm, sizeof nm);
				printf("ff6 header: \"%s\" (command %02X, attack %02X)\n", nm, f6play.drawn.menu.actionCmd & 0xFF, f6play.drawn.menu.attack);
			} else if (!strcmp(s1, "until")) {
				/* frames till the game is in a part (field, world, walk: either,
				 * battle, menu, other), at most MAX (3000); exits 3 if it isn't */
				int max = *s3 ? atoi(s3) : 3000, n = 0;
				uint32_t walk = *s4 ? parse_keys(s4) : 0; /* (KEYS: held 40 frames, then A tapped, over and over: through an opening's walk and its messages) */
				for (; n < max; ++n) {
					Ff6Part pt = ff6_part(e);
					if ((!strcmp(s2, "field") && pt == FF6_FIELD) || (!strcmp(s2, "world") && pt == FF6_WORLD) || (!strcmp(s2, "battle") && pt == FF6_BATTLE) ||
					    (!strcmp(s2, "menu") && pt == FF6_MENU) || (!strcmp(s2, "other") && pt == FF6_OTHER) || (!strcmp(s2, "walk") && (pt == FF6_FIELD || pt == FF6_WORLD)))
						break;
					frame(e, !walk ? 0 : n % 52 < 40 ? walk : n % 52 < 43 ? K_A : 0);
				}
				printf("ff6 until %s: %s after %d frames (%s)\n", s2, n < max ? "there" : "TIMED OUT", n, ff6_part_name(ff6_part(e)));
				if (n >= max) {
					printf("the script stops here (line: %s)\n", p);
					fflush(stdout);
					return 3;
				}
			} else if (!strcmp(s1, "turn")) {
				/* frames till it's SLOT's turn (their command list up); anyone
				 * else whose turn comes first defends (a tap on Def., as the
				 * app's), so time goes on. Exits 3 after MAX frames (6000) */
				static Ff6Button btn[64];
				int want = atoi(s2), max = *s3 ? atoi(s3) : 6000, n = 0, defs = 0;
				f6_start(e, rom);
				for (; n < max && ff6_part(e) == FF6_BATTLE; ++n) {
					const Ff6Battle* b = &f6play.view.menu;
					if (f6play.valid && b->open && !b->closing && b->menu == FF6_MENU_COMMANDS && !ff6_play_busy(&f6play)) {
						if (b->slot == want) break;
						int nb = ff6_page_buttons(f6rom, &f6play.drawn, btn, 64);
						for (int k = 0; k < nb; ++k)
							if (btn[k].hit == FF6_HIT_DEF && f6play.drawn.menu.slot == b->slot) ff6_play_tap(&f6play, e, f6rom, btn[k].x + 4, btn[k].y + 4, NULL), ++defs, k = nb;
					}
					frame(e, 0);
				}
				bool ok = n < max && ff6_part(e) == FF6_BATTLE;
				printf("ff6 turn %d: %s after %d frames (%d others defended)\n", want, ok ? "their turn" : "NOT THEIR TURN", n, defs);
				if (!ok) {
					printf("the script stops here (line: %s)\n", p);
					fflush(stdout);
					return 3;
				}
			} else if (!strcmp(s1, "fight")) {
				static const char* const kinds[] = { "", "front", "back", "pincer", "side" };
				int kind = 0, formation = !strcmp(s2, "-") ? -1 : (int) strtol(s2, NULL, 0);
				for (int k = 1; k < 5; ++k) kind = !strcmp(s3, kinds[k]) ? k : kind;
				int n = f6_fight(e, rom, formation, kind);
				printf("ff6 fight %s %s: %s after %d frames; type %d, monsters", s2, s3, n < 0 ? "NO BATTLE" : "a battle", n, emu_read8(e, 0x7E201F));
				for (uint32_t k = 0; k < 6; ++k) printf(" %04X", emu_read16(e, 0x7E2001 + 2 * k));
				printf("\n");
				if (n < 0) {
					printf("the script stops here (line: %s)\n", p);
					fflush(stdout);
					return 3;
				}
			} else if (!strcmp(s1, "march")) {
				f6_start(e, rom); /* (from here on the march is read after every frame) */
				bool on = f6MarchOn;
				printf("ff6 march: %s (state %02X, centre %d,%d, brightness %02X)\n", on ? "on" : ff6_march(e) ? "starting" : "off", emu_read8(e, 0x7E0019),
				       (int16_t) emu_read16(e, 0x7E003F), (int16_t) emu_read16(e, 0x7E0041), emu_read8(e, 0x7E0032));
				if (on && e->fb && e->w == 256) {
					static uint32_t pic[256 * 448];
					ff6_march_draw(e, &f6March.shown, 0, 0, 256, 448, pic);
					/* (the game's own lines: its picture against RetroDS's) */
					int same = 0, all = 0;
					for (int y = 150; y < 224 && y < e->h; ++y) {
						for (int x = 0; x < 256; ++x) {
							uint32_t g = e->fb[(size_t) y * (size_t) e->w + x], o = pic[y * 256 + x];
							int d0 = abs((int) (g & 0xFF) - (int) (o & 0xFF)), d1 = abs((int) (g >> 8 & 0xFF) - (int) (o >> 8 & 0xFF)), d2 = abs((int) (g >> 16 & 0xFF) - (int) (o >> 16 & 0xFF));
							++all, same += d0 + d1 + d2 == 0;
						}
					}
					printf("ff6 march: the game's lines 150 to 223 drawn by RetroDS: %d of %d pixels exactly the game's (%.1f%%)\n", same, all, all ? 100.0 * same / all : 0.0);
					if (s2[0]) {
						for (int y = 0; y < 224 && y < e->h; ++y) memcpy(pic + y * 256, e->fb + (size_t) y * (size_t) e->w, 256 * 4);
						char path[1200];
						out_path(path, sizeof path, s2, ".png");
						printf("ff6 march %s: %s\n", path, write_png(path, pic, 256, 448, 256) ? "ok" : "FAILED");
					}
				}
			} else if (!strcmp(s1, "title")) {
				f6_start(e, rom); /* (from here on the title is read after every frame) */
				printf("ff6 title: %s (state %02X, scroll %d, brightness %02X)\n", f6TitleOn ? "on" : ff6_title(e, f6rom) ? "starting" : "off", emu_read8(e, 0x7E0019),
				       emu_read16(e, 0x7E0027), emu_read8(e, 0x7E0032));
				if (f6TitleOn && e->fb && e->w == 256) {
					static uint32_t pic[256 * 672];
					ff6_title_draw(e, &f6Title.shown, 0, -224, 256, 672, pic);
					int all = 0, differ = f6_title_cmp(e, pic + 224 * 256, &all);
					printf("ff6 title: the game's own lines drawn by RetroDS: %d of %d pixels exactly the game's (%.1f%%), %d not compared\n", all - differ, all, all ? 100.0 * (all - differ) / all : 0.0, 224 * 256 - all);
					if (s2[0]) {
						for (int y = 0; y < 224 && y < e->h; ++y) memcpy(pic + (224 + y) * 256, e->fb + (size_t) y * (size_t) e->w, 256 * 4);
						char path[1200];
						out_path(path, sizeof path, s2, ".png");
						printf("ff6 title %s: %s\n", path, write_png(path, pic, 256, 672, 256) ? "ok" : "FAILED");
					}
				}
			} else if (!strcmp(s1, "titlerun")) {
				f6_start(e, rom);
				int frames = atoi(s2), on = 0, exact = 0, changed = 0, worst = 0, least = 224 * 256;
				unsigned long worstAt = 0, first = 0, last = 0;
				long total = 0;
				uint32_t keys = parse_keys(s3);
				unsigned states = 0;
				static uint16_t before[256];
				/* the game's own bolts, found in its sprite table (a spark: tile $4C in the
				 * bolts' palette, 8 right of the bolt's place): RetroDS's drawing of the same
				 * bolt (ff6_bolts_draw, as it draws its own) against the game's picture */
				Ff6Bolt gb[8];
				memset(gb, 0, sizeof gb);
				int gFound = 0, gPics = 0, ownFlashes = 0, ownStarted = 0, ownSeen = 0, ownOut = 0;
				long gAll = 0, gDiffer = 0;
				double drawMs = 0;
				for (int i = 0; i < frames; ++i) {
					frame(e, keys);
					if (!f6TitleOn || !e->fb || e->w != 256) continue;
					static uint32_t pic[256 * 224];
					double t0 = now_ms();
					ff6_title_draw(e, &f6Title.shown, 0, 0, 256, 224, pic);
					drawMs += now_ms() - t0;
					int all = 0, differ = f6_title_cmp(e, pic, &all);
					if (!on++) first = e->frames;
					last = e->frames;
					exact += !differ, total += differ;
					if (differ > worst) worst = differ, worstAt = e->frames;
					if (all < least) least = all;
					if (f6Title.shown.state < 16) states |= 1u << f6Title.shown.state;
					changed += on > 1 && memcmp(before, f6Title.shown.pal, sizeof before) != 0;
					memcpy(before, f6Title.shown.pal, sizeof before);
					ownFlashes = f6Bolts.flashes, ownStarted = f6Bolts.started;
					/* (RetroDS's own, on the Duo's lower screen: each wholly in the clouds, the picture's lines 64 to 647) */
					for (int k = 0; k < FF6_BOLTS; ++k) {
						if (!f6Bolts.b[k].on) continue;
						int t = f6Title.shown.vofs + 224 + 82 + f6Bolts.b[k].y + 1;
						++ownSeen, ownOut += t < 64 || t + 48 > 648;
					}
					for (int k = 0; k < 8; ++k) {
						if (gb[k].on && ++gb[k].age > 7) gb[k].on = false;
					}
					/* (the picture shows the sprite table of the frame before, as the palette's) */
					for (int k = 0; k < 128; ++k) {
						const uint8_t* sp = f6Oam[1] + 4 * k;
						if (sp[2] != 0x4C || (sp[3] != 0x35 && sp[3] != 0x75) || sp[1] >= 0xE0) continue;
						for (int q = 0; q < 8; ++q) {
							if (gb[q].on) continue;
							gb[q] = (Ff6Bolt) { .on = true, .mirror = sp[3] == 0x75, .age = 0, .x = (sp[0] - 8) & 0xFF, .y = sp[1] };
							++gFound;
							break;
						}
					}
					for (int k = 0; k < 8; ++k) {
						if (!gb[k].on || (gb[k].age & 1)) continue;
						static uint32_t own[256 * 224];
						memset(own, 0, sizeof own);
						Ff6Bolts one;
						memset(&one, 0, sizeof one);
						one.b[0] = gb[k];
						ff6_bolts_draw(e, &one, &f6Title.shown, 0, 256, 224, own);
						int n = 0;
						for (int y = 0; y < 224 && y < e->h; ++y) {
							for (int x = 0; x < 256; ++x) {
								if (!own[y * 256 + x]) continue;
								++n, gDiffer += e->fb[(size_t) y * (size_t) e->w + x] != own[y * 256 + x];
							}
						}
						gAll += n, gPics += n > 0;
					}
				}
				printf("ff6 titlerun: %d frames: on in %d (frames %lu to %lu, states %04X), exactly the game's in %d, %ld pixels differing in all (the worst frame %lu: %d), at least %d pixels compared a frame, the palette changed in %d, %.2f ms a picture\n",
				       frames, on, first, last, states, exact, total, worstAt, worst, on ? least : 0, changed, on ? drawMs / on : 0.0);
				printf("ff6 titlerun bolts: the game's own: %d found, %d pictures of them drawn by RetroDS, %ld of %ld pixels exactly the game's; RetroDS's own: %d started for %d flashes, out of the clouds in %d of their %d frames\n",
				       gFound, gPics, gAll - gDiffer, gAll, ownStarted, ownFlashes, ownOut, ownSeen);
			} else if (!strcmp(s1, "fieldrun")) {
				f6_start(e, rom);
				int frames = atoi(s2);
				uint32_t keys = parse_keys(s3[0] ? s3 : "-");
				bool tap = !strcmp(s5, "tap"); /* (KEYS pressed 3 frames in every 60: a dialogue moved on) */
				struct {
					int map, on, exact, exactBg, least, worst, sprWant, sprFound, gameSpr, gameOther, skipped, held[2], narr, jumps, armorFrames;
					long differ, differBg, compared;
					unsigned long first, last, worstAt;
					double ms, msObjs;
				} m = { .map = -1 };
				static uint32_t pic[256 * 224], bg[256 * 224], worstPic[3 * 256 * 224];
				for (int i = 0; i <= frames; ++i) {
					bool on = false;
					if (i < frames) {
						frame(e, tap && i % 60 >= 3 ? 0 : keys);
						on = f6FieldOn && e->fb && e->w == 256 && (f6Field.shown.bright >> 4) > 0;
					}
					if (m.map >= 0 && (!on || f6Field.shown.map != m.map)) {
						printf("ff6 fieldrun map %d: frames %lu to %lu (%d, the narration's %d): exactly the game's in %d (backgrounds alone: %d), %ld pixels differing of %ld compared (backgrounds alone: %ld), at least %d a frame, the worst frame %lu: %d | sprites: %d of RetroDS's %d in the game's table, %d of the game's %d not RetroDS's, %d objects not drawn | lines the map holds: %d above the game's first, %d below its last, at the least | the armors as staged: %d frames, %d jumps, over a tile nobody can stand on in %d | %.2f ms a picture, %.2f with the people\n",
						       m.map, m.first, m.last, m.on, m.narr, m.exact, m.exactBg, m.differ, m.compared, m.differBg, m.least, m.worstAt, m.worst, m.sprFound, m.sprWant, m.gameOther, m.gameSpr, m.skipped, m.held[0], m.held[1], m.armorFrames, m.jumps, f6Field.barred, m.on ? m.ms / m.on : 0.0, m.on ? m.msObjs / m.on : 0.0);
						if (s4[0] && m.worst > 0) {
							char name[300], path[1200];
							snprintf(name, sizeof name, "%s-%d", s4, m.map);
							out_path(path, sizeof path, name, ".png");
							write_png(path, worstPic, 3 * 256, 224, 3 * 256);
						}
						m.map = -1;
					}
					if (!on) continue;
					const Ff6Field* f = &f6Field.shown;
					if (m.map < 0) {
						memset(&m, 0, sizeof m);
						m.map = f->map, m.first = e->frames, m.least = 224 * 256, m.held[0] = m.held[1] = 1 << 20;
					}
					++m.on, m.last = e->frames, m.narr += ff6_narration(e, f6rom);
					double t0 = now_ms();
					ff6_field_draw(e, f6rom, &f6Field, 0, 0, 256, 224, FF6_FIELD_BG, bg);
					m.ms += now_ms() - t0;
					t0 = now_ms();
					ff6_field_draw(e, f6rom, &f6Field, 0, 0, 256, 224, FF6_FIELD_BG | FF6_FIELD_OBJS, pic);
					m.msObjs += now_ms() - t0;
					/* (the lines of the game's picture that are the map's own: what each sends the PPU, hdma.asm) */
					int all = 0, differ = 0, differBg = 0;
					for (int y = 0; y < 215; ++y) {
						int strip = y < 7 ? 0 : 1 + (y - 7) / 8, in = y < 7 ? y : (y - 7) % 8;
						uint32_t sc = 0x7E0000 + emu_read16(e, 0x7E7B9C + 3 * (uint32_t) strip) + 4 * (uint32_t) in;
						uint32_t tm = 0x7E0000 + emu_read16(e, 0x7E7DBE + 3 * (uint32_t) strip) + 2 * (uint32_t) in;
						uint32_t cm = 0x7E0000 + emu_read16(e, 0x7E7E19 + 3 * (uint32_t) strip) + 2 * (uint32_t) in;
						if (emu_read8(e, sc + 3) != 0x58 || emu_read8(e, tm) != f->tm || emu_read8(e, tm + 1) != f->ts || emu_read8(e, cm + 1) != f->math) continue;
						for (int x = 8; x < 248; ++x) {
							uint32_t g = e->fb[(size_t) y * (size_t) e->w + x];
							++all, differ += g != pic[y * 256 + x], differBg += g != bg[y * 256 + x];
						}
					}
					m.compared += all, m.differ += differ, m.differBg += differBg, m.exact += !differ, m.exactBg += !differBg;
					if (differ && getenv("FF6_FIELDRUN_LOG")) printf("ff6 fieldrun frame %lu (map %d): %d differ (backgrounds alone %d), brightness %02X, scroll %d %d\n", (unsigned long) e->frames, f->map, differ, differBg, f->bright, f->x[0], f->y[0]);
					if (all < m.least) m.least = all;
					if (differ > m.worst || m.on == 1) {
						m.worst = differ, m.worstAt = e->frames;
						for (int y = 0; y < 224; ++y) {
							for (int x = 0; x < 256; ++x) {
								uint32_t g = e->fb[(size_t) y * (size_t) e->w + x];
								worstPic[y * 768 + x] = g, worstPic[y * 768 + 256 + x] = pic[y * 256 + x];
								worstPic[y * 768 + 512 + x] = g != pic[y * 256 + x] ? 0xFFFFFFFFu : 0xFF000000u;
							}
						}
					}
					/* (how far the map goes past the picture's lines 7 to 214) */
					int mapH = ((f->mh[0] & 63) + 1) * 16, above = f->y[0] + 8, below = mapH - (f->y[0] + 216);
					if (above < m.held[0]) m.held[0] = above;
					if (below < m.held[1]) m.held[1] = below;
					/* the sprites worked out from the object table, against the game's own
					 * table of the same frame (those its own code would leave out: off its screen) */
					/* the armors as staged (objects 0, 14 and 15): a place more than two pixels from the frame before's is a jump */
					for (int k = 0; k < 3; ++k) {
						static const int who[3] = { 0, 14, 15 };
						static int lastX[3], lastY[3];
						static unsigned long lastAt[3];
						const uint8_t* g = f6Field.staged + 41 * who[k];
						bool drawn = false;
						for (int q = 0; 2 * q < f6Field.stagedN; ++q) drawn |= (f6Field.stagedActive[2 * q] | f6Field.stagedActive[2 * q + 1] << 8) == 41 * who[k];
						if (!drawn || !(g[0] & 0x80) || (g[1] & 0x60) != 0x40) continue;
						int gx = (int16_t) (g[3] | g[4] << 8), gy = (int16_t) (g[6] | g[7] << 8);
						if (lastAt[k] + 1 == e->frames && (abs(gx - lastX[k]) > 2 || abs(gy - lastY[k]) > 2)) ++m.jumps;
						++m.armorFrames, lastX[k] = gx, lastY[k] = gy, lastAt[k] = e->frames;
					}
					Ff6FieldSprite sp[64];
					int skipped = 0, n = ff6_field_sprites(f6rom, f, f->obj, f->active, f->nActive, sp, &skipped);
					bool taken[128] = { false };
					if (skipped > m.skipped) m.skipped = skipped;
					for (int q = 0; q < n; ++q) {
						/* (the object's own place, as the game tests it: a walking one by its lower sprite, an armor by its lower left one) */
						int ox = 0, oy = 0;
						bool armor = false;
						for (int k = 0; k < n; ++k) {
							if (sp[k].obj != sp[q].obj) continue;
							if (sp[k].part == 1) ox = sp[k].x, oy = sp[k].y;
							if (sp[k].part == 4) ox = sp[k].x, oy = sp[k].y, armor = true;
						}
						if (armor ? (oy + 8 < 0 || oy + 8 > 255 || ox < -32 || ox >= 0x120) : (ox < -8 || ox > 247 || oy < -16 || oy > 239)) continue;
						++m.sprWant;
						for (int j = 0; j < 128; ++j) {
							const uint8_t* g = f6Oam[FF6_FIELD_LAG] + 4 * j;
							bool hi = f6Oam[FF6_FIELD_LAG][0x200 + j / 4] >> (2 * (j % 4)) & 1;
							if (taken[j] || g[0] != (uint8_t) sp[q].x || g[1] != (uint8_t) sp[q].y || g[2] != sp[q].tile || g[3] != sp[q].attr || hi != (sp[q].x < 0)) continue;
							taken[j] = true, ++m.sprFound;
							break;
						}
					}
					for (int j = 0; j < 128; ++j) {
						const uint8_t* g = f6Oam[FF6_FIELD_LAG] + 4 * j;
						if (g[1] == 0xEF) continue; /* (as the game clears its table) */
						++m.gameSpr, m.gameOther += !taken[j];
					}
				}
			} else if (!strcmp(s1, "fieldobjs")) {
				f6_start(e, rom);
				int frames = atoi(s2), map = -1, nArt = 0;
				uint32_t keys = parse_keys(s3[0] ? s3 : "-");
				bool tap = !strcmp(s4, "tap");
				struct { int seen, on, off, movedOff, poseOff, artSame, artOther, artNew, below, above, gfx, kind, x0, y0, x1, y1; uint8_t last[41]; bool had; } ob[50];
				static struct { int gfx, pose; uint32_t crc; } art[512];
				unsigned long first = 0;
				memset(ob, 0, sizeof ob);
				for (int i = 0; i <= frames; ++i) {
					bool on = false;
					if (i < frames) {
						frame(e, tap && i % 60 >= 3 ? 0 : keys);
						on = f6FieldOn && (f6Field.shown.bright >> 4) > 0;
					}
					if (map >= 0 && (!on || f6Field.shown.map != map)) {
						printf("ff6 fieldobjs map %d, frames %lu to %lu:\n", map, first, (unsigned long) e->frames - 1);
						for (int n = 0; n < 50; ++n) {
							if (!ob[n].seen) continue;
							printf("  object %d (%s, graphics %d): from %d,%d to %d,%d; on the game's screen %d frames, off it %d (moved in %d, changed pose in %d; its art in video memory as on screen in %d, not in %d, a pose not seen on screen in %d); on a second screen's lines below %d, above %d\n",
							       n, ob[n].kind == 0 ? "walking" : ob[n].kind == 1 ? "special graphics" : "a vehicle", ob[n].gfx, ob[n].x0, ob[n].y0, ob[n].x1, ob[n].y1, ob[n].on, ob[n].off, ob[n].movedOff, ob[n].poseOff, ob[n].artSame, ob[n].artOther, ob[n].artNew, ob[n].below, ob[n].above);
						}
						map = -1;
					}
					if (!on) continue;
					const Ff6Field* f = &f6Field.shown;
					if (map < 0) map = f->map, first = e->frames, memset(ob, 0, sizeof ob), nArt = 0;
					for (int pass = 0; pass < 2; ++pass) {
						for (int k = 0; k < 24 && 2 * k < f->nActive; ++k) {
							unsigned at0 = f->active[2 * k] | f->active[2 * k + 1] << 8;
							if (at0 + 41 > sizeof f->obj || at0 % 41) continue;
							int n = (int) (at0 / 41);
							const uint8_t* o = f->obj + at0;
							if (!(o[0] & 0x80)) continue;
							int x = (int16_t) ((o[3] | o[4] << 8) - f->x[0] + 8), y = (int16_t) ((o[6] | o[7] << 8) - f->y[0] - 1 - 16);
							bool shown = x >= -8 && x <= 247 && y + 16 >= -16 && y + 16 <= 239;
							/* (the six tiles of its place in the animation queue, as its sprites had them) */
							int t = (o[0x28] >> 1 & 3) * 4 + (o[0x28] >> 3) * 0x20, pose = o[0x0F] & 0x3F;
							uint32_t crc = emu_crc32(0, f6Field.vram[0] + 0xC000 + 32 * t, 4 * 32);
							crc = emu_crc32(crc, f6Field.vram[0] + 0xC000 + 32 * (t + 16), 2 * 32);
							int known = -1;
							for (int q = 0; q < nArt; ++q) {
								if (art[q].gfx == o[0x12] && art[q].pose == pose) known = q;
							}
							if (!pass) {
								/* (first, what every pose looks like on the game's own screen this frame) */
								if (shown && known < 0 && nArt < 512) art[nArt++] = (typeof(art[0])) { o[0x12], pose, crc };
								continue;
							}
							if (!ob[n].seen++) ob[n].x0 = o[3] | o[4] << 8, ob[n].y0 = o[6] | o[7] << 8;
							ob[n].x1 = o[3] | o[4] << 8, ob[n].y1 = o[6] | o[7] << 8;
							ob[n].gfx = o[0x12], ob[n].kind = (o[1] & 0xE0) == 0x80 ? 1 : (!(o[0x25] & 0x20) && (o[1] & 0x60)) ? 2 : 0;
							if (shown) {
								++ob[n].on;
							} else {
								++ob[n].off;
								if (ob[n].had) ob[n].movedOff += memcmp(ob[n].last + 2, o + 2, 6) != 0, ob[n].poseOff += ob[n].last[0x0F] != o[0x0F];
								if (known < 0) ++ob[n].artNew;
								else if (art[known].crc == crc) ++ob[n].artSame;
								else ++ob[n].artOther;
							}
							/* (its 32 lines on the Duo's second screen: 224 lines from 82 past the game's picture) */
							ob[n].below += y + 32 > 224 + 82 && y < 224 + 82 + 224, ob[n].above += y + 32 > -82 - 224 && y < -82;
							memcpy(ob[n].last, o, 41), ob[n].had = true;
						}
					}
				}
			} else if (!strcmp(s1, "field")) {
				f6_start(e, rom);
				int above = s3[0] ? atoi(s3) : 224, below = s4[0] ? atoi(s4) : 224;
				printf("ff6 field: %s (map %d, scroll %d %d, brightness %02X, the narration %s)\n", f6FieldOn ? "on" : "off", f6Field.shown.map, f6Field.shown.x[0], f6Field.shown.y[0], f6Field.shown.bright, ff6_narration(e, f6rom) ? "on" : "off");
				if (f6FieldOn && e->fb && e->w == 256 && s2[0] && above >= 0 && below >= 0 && above + below <= 2000) {
					int h = above + 224 + below;
					uint32_t* pic = malloc((size_t) 256 * (size_t) h * 4);
					printf("ff6 field: staged: %d stopped, %d walking on; RetroDS's own arrangement of the map's rows %s, an armor over a tile nobody can stand on in %d frames\n", f6Field.held, f6Field.gone, f6Field.groundOn ? "made" : "not made", f6Field.barred);
					for (int n = 0; n < 50; ++n) {
						const Ff6FieldStage* st = &f6Field.stage[n];
						const uint8_t *o = f6Field.shown.obj + 41 * n, *g = f6Field.staged + 41 * n;
						if (st->held || st->gone) printf("ff6 field: object %d %s: the game's %d,%d (pose %02X, visible %d), staged %d,%d (pose %02X)\n", n, st->held ? "stopped" : "walking on",
						                                 o[3] | o[4] << 8, o[6] | o[7] << 8, o[0x0F], o[0] >> 7, g[3] | g[4] << 8, g[6] | g[7] << 8, g[0x0F]);
					}
					for (int k = 0; k < 3 && pic; ++k) {
						ff6_field_draw(e, f6rom, &f6Field, 0, -above, 256, h, k == 1 ? FF6_FIELD_BG : k ? FF6_FIELD_BG | FF6_FIELD_OBJS | FF6_FIELD_STAGED | FF6_FIELD_GROUND : FF6_FIELD_BG | FF6_FIELD_OBJS, pic);
						for (int y = 0; y < 224 && y < e->h; ++y) memcpy(pic + (above + y) * 256, e->fb + (size_t) y * (size_t) e->w, 256 * 4);
						char name[300], path[1200];
						snprintf(name, sizeof name, "%s%s", s2, k == 1 ? "-bg" : k ? "-staged" : "");
						out_path(path, sizeof path, name, ".png");
						printf("ff6 field %s: %s\n", path, write_png(path, pic, 256, h, 256) ? "ok" : "FAILED");
					}
					free(pic);
				}
			} else if (!strcmp(s1, "event")) {
				/* start an event as the field's own code does (ff6-disasm
				 * src/field/player.asm, @480c on) */
				uint32_t a = (uint32_t) strtoul(s2, NULL, 16);
				uint32_t y = 0x7E0000 + emu_read16(e, 0x7E00DA);   /* (the party object's data) */
				for (int k = 0; k < 3; ++k) {
					emu_write8(e, 0x7E00E5 + k, (uint8_t) (a >> 8 * k));
					emu_write8(e, 0x7E05F4 + k, (uint8_t) (a >> 8 * k));
				}
				emu_write8(e, 0x7E0594, 0x00), emu_write8(e, 0x7E0595, 0x00), emu_write8(e, 0x7E0596, 0xCA);   /* NoEvent */
				emu_write8(e, 0x7E05C7, 0x01);
				emu_write8(e, 0x7E00E8, 0x03), emu_write8(e, 0x7E00E9, 0x00);
				emu_write8(e, y + 0x087D, emu_read8(e, y + 0x087C));
				emu_write8(e, y + 0x087C, 0x04);
				printf("ff6 event %06X: started as the field starts one\n", a);
			} else if (!strcmp(s1, "atfight")) {
				/* a byte for the next `ff6 fight` to write with its formation */
				if (f6NAtFight < 16) {
					f6AtFight[f6NAtFight].addr = (uint32_t) strtoul(s2, NULL, 16);
					f6AtFight[f6NAtFight++].val = (uint8_t) strtoul(s3, NULL, 16);
				}
				printf("ff6 atfight %s %s: with the next battle's formation\n", s2, s3);
			} else if (!strcmp(s1, "status") && !strcmp(s3, "charm")) {
				/* charmed, as the game marks it: the character's charm attacker
				 * ($3395 + 2 x slot) a monster's index (8: the first), that
				 * monster's charm target ($3394 + 8) the character's */
				uint32_t slot = (uint32_t) atoi(s2) & 3;
				emu_write8(e, 0x7E3395 + 2 * slot, 0x08);
				emu_write8(e, 0x7E339C, (uint8_t) (2 * slot));
				printf("ff6 status %u charm: asked for\n", slot);
			} else if (!strcmp(s1, "status")) {
				/* a status put on a character in battle, as the game's own
				 * effects do it: its bit in the statuses to set ($3DD4 + 2 x
				 * the slot: 1, 2; $3DE8: 3, 4), which the battle program takes
				 * up at its next update */
				static const struct { const char* name; int byte, bit; } st[] = {
					{ "dark", 0, 0x01 }, { "zombie", 0, 0x02 }, { "poison", 0, 0x04 }, { "magitek", 0, 0x08 }, { "clear", 0, 0x10 }, { "imp", 0, 0x20 },
					{ "petrify", 0, 0x40 }, { "wound", 0, 0x80 }, { "condemned", 1, 0x01 }, { "image", 1, 0x04 }, { "mute", 1, 0x08 }, { "berserk", 1, 0x10 },
					{ "muddled", 1, 0x20 }, { "seizure", 1, 0x40 }, { "sleep", 1, 0x80 }, { "reflect", 2, 0x02 }, { "safe", 2, 0x04 }, { "shell", 2, 0x08 },
					{ "stop", 2, 0x10 }, { "haste", 2, 0x20 }, { "slow", 2, 0x40 }, { "regen", 2, 0x80 }, { "morph", 3, 0x08 }, { "float", 3, 0x80 },
				};
				uint32_t slot = (uint32_t) atoi(s2) & 3;
				bool found = false;
				for (size_t k = 0; k < sizeof st / sizeof st[0]; ++k) {
					if (strcmp(st[k].name, s3)) continue;
					uint32_t a = (st[k].byte < 2 ? 0x7E3DD4 : 0x7E3DE8) + 2 * slot + (uint32_t) (st[k].byte & 1);
					emu_write8(e, a, (uint8_t) (emu_read8(e, a) | st[k].bit));
					found = true;
				}
				printf("ff6 status %u %s: %s\n", slot, s3, found ? "asked for" : "NOT A STATUS");
			} else if (!strcmp(s1, "text")) {
				/* the game's own windows' text against RetroDS's, now (f6_text_check) */
				f6_start(e, rom);
				char why[4][200];
				int tb = f6_text_check(e, why);
				printf("ff6 text: %s\n", tb ? "DIFFERS" : "as the game's own windows");
				for (int k = 0; k < 4; ++k) {
					if (tb >> k & 1) printf("ff6 text: %s: %s\n", textKinds[k], why[k]);
				}
			} else if (!strcmp(s1, "monhp")) {
				/* the harness only: every monster on the field given PCT percent of
				 * its most HP (at least 1), to bring a script's "HP below" moments
				 * and its last words without playing the battle out */
				int pct = atoi(s2), n = 0;
				for (int i = 0; i < 6; ++i) {
					if (!(b.monAlive >> i & 1)) continue;
					uint32_t max = emu_read16(e, 0x7E3C24 + 2 * (uint32_t) i), hp = max * (uint32_t) pct / 100;
					emu_write16(e, 0x7E3BFC + 2 * (uint32_t) i, (uint16_t) (hp ? hp : 1));
					++n;
				}
				printf("ff6 monhp %d: %d monsters\n", pct, n);
			} else if (!strcmp(s1, "episodes")) {
				/* the cover's episodes from now on (see ep above): NAME-K.png */
				f6_start(e, rom);
				ep.on = true;
				snprintf(ep.name, sizeof ep.name, "%s", *s2 ? s2 : "episode");
			} else if (!strcmp(s1, "soak")) {
				int fails = f6_soak(e, rom, atoi(s2), (uint32_t) strtoul(s3, NULL, 0));
				if (fails) soakFailed = true;
			} else if (!strcmp(s1, "list")) {
				Ff6BattleView v;
				ff6_battle_view(e, &v);
				int held = v.listEsper; /* (the esper counted, as the game's list holds it) */
				for (int k = 0; k < v.nList; ++k) held += v.listId[k] != 0xFF;
				printf("ff6 list: menu %02X, %d rows, %d places, %d across, %d lines, esper %s, cursor %d line %d:", v.menu.menu, held, v.nList, v.listCols,
				       v.nLines, v.listEsper ? "yes" : "no", v.listCursor, v.listCursorLine);
				for (int k = 0; k < v.nList && k < 40; ++k)
					if (v.listId[k] != 0xFF) printf(" %d:%02X%s(%d)", k, v.listId[k], v.listOff[k] ? "-" : "", v.listVal[k]);
				printf("\n");
			}
		} else if (!strcmp(cmd, "alttp")) {
			alttp_cmd(e, rom, p);
		} else if (!strcmp(cmd, "sotnwide")) {
			/* SOTN-7: the picture widened to 16:9 */
			int ow = *s3 ? atoi(s3) : e->w * 4 / 3;
			uint32_t* out = calloc((size_t) ow * e->h, 4);
			int pox = 0;
			bool ok = sotn_widen(e->fb, e->w, e->h, out, ow, &pox);
			char path[1200];
			out_path(path, sizeof path, s1, ".png");
			if (ok) write_png(path, out, ow, e->h, ow);
			printf("sotnwide %s: %s, %dx%d -> %d wide, engine %d, menu step %X\n", path, ok ? "widened" : "no window", e->w, e->h, ow, sotn_engine(e), sotn_menu_step(e));
			free(out);
		} else if (!strcmp(cmd, "sotn")) {
			sotn_cmd(e, s1, atoi(s2), atoi(s3));
		} else if (!strcmp(cmd, "smtoggle")) {
			smtoggle_cmd(e, rom, atoi(s1), atoi(s2));
		} else if (!strcmp(cmd, "srampeek")) {
			/* srampeek OFFSET LEN: the battery RAM's bytes (hex offset) */
			size_t sn = 0;
			uint8_t* sr = emu_memory(e, EMU_MEM_SRAM, &sn);
			unsigned long off = strtoul(s1, NULL, 16), len = *s2 ? strtoul(s2, NULL, 0) : 16;
			printf("srampeek %06lX:", off);
			for (unsigned long i = 0; sr && i < len && off + i < sn; ++i) printf(" %02X", sr[off + i]);
			printf("\n");
		} else if (!strcmp(cmd, "yi")) {
			yi_cmd(e, rom, s1, s2, s3, s4, s5);
		} else if (!strcmp(cmd, "smw")) {
			smw_cmd(e, rom, s1, s2, s3, s4);
		} else if (!strcmp(cmd, "ra")) {
			ra_cmd(e, rom, p, s1, s2, s3);
		} else if (!strcmp(cmd, "disc")) {
			disc_cmd(rom, s1);
		} else if (!strcmp(cmd, "smmap")) {
			smmap_cmd(e, rom, s1, s2, s3);
		} else if (!strcmp(cmd, "hide")) {
			int x = *s2 ? (int) strtol(s2, NULL, 16) : -1, y = *s3 ? (int) strtol(s3, NULL, 16) : -1;
			printf("hide %d lines, sprite %d,%d: %s\n", atoi(s1), x, y, emu_hide(e, atoi(s1), x, y) ? "ok" : "the core can't");
		} else if (!strcmp(cmd, "shot")) {
			shot(e, s1);
		} else if (!strcmp(cmd, "save") || !strcmp(cmd, "load")) {
			char path[1200];
			out_path(path, sizeof path, s1, ".state");
			bool ok = cmd[0] == 's' ? emu_state_save_file(e, path) : emu_state_load_file(e, path);
			printf("%s %s: %s\n", cmd, path, ok ? "ok" : "FAILED");
			/* (Final Fantasy VI's page session starts again from a loaded state) */
			if (cmd[0] == 'l' && f6on && e == &inst[0]) ff6_play_reset(&f6play), ff6_out_reset(&f6out), f6ticked = ~0ul, f6_tick(e);
		} else if (!strcmp(cmd, "peek")) {
			unsigned addr = (unsigned) strtoul(s1, NULL, 16);
			int len = *s2 ? atoi(s2) : 1;
			printf("peek %06X:", addr);
			for (int i = 0; i < len; ++i) printf(" %02X", emu_read8(e, addr + i));
			printf("\n");
		} else if (!strcmp(cmd, "poke")) {
			unsigned addr = (unsigned) strtoul(s1, NULL, 16);
			unsigned v = (unsigned) strtoul(s3, NULL, 16);
			if (atoi(s2) == 2) emu_write16(e, addr, (uint16_t) v);
			else emu_write8(e, addr, (uint8_t) v);
		} else if (!strcmp(cmd, "pokefile")) {
			unsigned addr = (unsigned) strtoul(s1, NULL, 16);
			FILE* in = fopen(s2, "rb");
			long off = s3[0] ? strtol(s3, NULL, 0) : 0, len = -1, n = 0;
			char lenArg[32] = "";
			if (sscanf(line, "%*s %*s %*s %*s %31s", lenArg) == 1) len = strtol(lenArg, NULL, 0);
			int c;
			if (in && off) fseek(in, off, SEEK_SET);
			while (in && (len < 0 || n < len) && (c = fgetc(in)) != EOF) emu_write8(e, addr + (unsigned) n++, (uint8_t) c);
			if (in) fclose(in);
			printf("pokefile %s: %ld bytes at %06X\n", s2, n, addr);
		} else if (!strcmp(cmd, "cheat")) {
			if (!strcmp(s1, "off")) emu_cheats_clear(e);
			else {
				const char* c[] = { s1 };
				emu_cheats_add(e, "harness", c, 1);
			}
			printf("cheat %s\n", s1);
		} else if (!strcmp(cmd, "sram")) {
			size_t n = 0;
			uint8_t* m = emu_memory(e, EMU_MEM_SRAM, &n);
			unsigned off = (unsigned) strtoul(s1, NULL, 16);
			if (m && off < n) m[off] = (uint8_t) strtoul(s2, NULL, 16);
			else printf("sram %s: no such byte\n", s1);
		} else if (!strcmp(cmd, "dumpram") || !strcmp(cmd, "dumpvram")) {
			bool video = cmd[4] == 'v';
			char path[1200];
			out_path(path, sizeof path, s1, video ? ".vram" : ".ram");
			size_t n;
			uint8_t* w = emu_memory(e, video ? EMU_MEM_VRAM : EMU_MEM_WRAM, &n);
			FILE* o = w ? fopen(path, "wb") : NULL;
			if (o) {
				fwrite(w, 1, n, o);
				fclose(o);
			}
			printf("dumpram %s: %s\n", path, o ? "ok" : "FAILED");
		} else if (!strcmp(cmd, "frame")) {
			printf("frame %lu\n", e->frames);
		} else if (!strcmp(cmd, "copy")) {
			size_t n = 0;
			double ms = copy_state(&inst[0], &inst[1], &n);
			printf("copy: %zu bytes, %.3f ms%s\n", n, ms, ms < 0 ? " FAILED" : "");
		} else if (!strcmp(cmd, "mapcap")) {
			mapcap(p + strlen("mapcap"));
		} else if (!strcmp(cmd, "runahead")) {
			runahead_cmd(e, parse_keys(s1), s1, atoi(s2));
		} else if (!strcmp(cmd, "states")) {
			states_cmd(e, atoi(s1), parse_keys(s2));
		} else if (!strcmp(cmd, "rewind")) {
			rewind_cmd(e, atoi(s1), parse_keys(s2));
		} else if (!strcmp(cmd, "bench")) {
			bench(*s1 ? atoi(s1) : 600);
		} else if (!strcmp(cmd, "keysfirst")) {
			keysFirst = atoi(s1) != 0;
		} else if (!strcmp(cmd, "pattern")) {
			patternMode = atoi(s1);
		} else if (!strcmp(cmd, "context")) {
			inst[0].stateContext = inst[1].stateContext = atoi(s1);
		} else {
			fprintf(stderr, "unknown command: %s\n", p);
		}
		fflush(stdout);
	}
	fclose(f);
	emu_close(&inst[1]);
	emu_close(&inst[0]);
	ep_end("the script ended");
	return soakFailed ? 4 : 0;
}
