/* Final Fantasy VI's part of the harness (tools/retrods-harness.c): the script's
 * commands for it, in a file of its own so that a change here runs its own
 * cases, not every game's (tools/regress_changed.py, #215).
 *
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
 *                          table, no state past the game's; exits 4 on any */
#include "harness.h"
#include "../src/ff6.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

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

/* an `ff6` line of the script; the harness's exit code when it stops there, else 0 */
static int script(Emu* e, const char* rom, const HarnessLine* l) {
	if (strcmp(l->cmd, "ff6")) return HARNESS_NOT_MINE;
	const char *p = l->p, *s1 = l->s1, *s2 = l->s2, *s3 = l->s3, *s4 = l->s4, *s5 = l->s5;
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
	return 0;
}

/* the keys the game gets this frame: RetroDS's queued presses instead of the script's while they play */
static uint32_t before_frame(Emu* e, uint32_t keys) {
	if (f6on && e == &inst[0]) {
		Ff6Part pt = ff6_part(e);
		if (pt == FF6_MENU && ff6_ending(e, f6rom)) pt = FF6_OTHER; /* (as the app: the ending's cinematics aren't a menu) */
		keys = ff6_play_keys(&f6play, e, keys);
		keys = ff6_out_keys(&f6out, e, pt, keys);
	}
	return keys;
}

static void after_frame(Emu* e) {
	if (f6on && e == &inst[0]) f6_tick(e);
}

/* (the page session starts again from a loaded state) */
static void loaded(Emu* e) {
	if (f6on && e == &inst[0]) ff6_play_reset(&f6play), ff6_out_reset(&f6out), f6ticked = ~0ul, f6_tick(e);
}

static int closed(void) {
	ep_end("the script ended");
	return soakFailed ? 4 : 0;
}

const HarnessGame harnessFf6 = { .script = script, .keys = before_frame, .frame = after_frame, .loaded = loaded, .closed = closed };
