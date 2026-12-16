/* Final Fantasy VI (Final Fantasy III USA 1.0): what RetroDS reads from the
 * game (docs/games/final-fantasy-vi.md). Addresses as the SNES CPU sees
 * them; the disassembly everything8215/ff6 (GPL-3.0) is the reference for
 * them, no code from it. */
#ifndef RETRODS_FF6_H
#define RETRODS_FF6_H

#include <stdbool.h>
#include <stdint.h>

#include "emu.h"
#include "writes.h"

#define FF6_CODE "A27F1C7A" /* Final Fantasy III (USA) 1.0 */
#define FF6_CODE_REV1 "C0FA0464" /* and 1.1 (Rev 1) */

bool ff6_is(const char* gameCode);

/* Which part of the game runs: from the NMI handler its program installed
 * ($1500 holds JML, $1501-$1503 the handler) */
typedef enum {
	FF6_OTHER,  /* the title, the opening, cutscenes, the ending: anything else */
	FF6_FIELD,  /* towns, dungeons */
	FF6_WORLD,  /* the world map (its program in bank $EE) */
	FF6_BATTLE,
	FF6_MENU,   /* the main menu (X) and its screens, save and load */
} Ff6Part;
Ff6Part ff6_part(Emu* e);
const char* ff6_part_name(Ff6Part p);

/* FF6-2: the battle windows, a strip of the game's picture (its pixels):
 * rows 151 to 213 hold every battle window (the party's, the commands,
 * the Magic and Item lists...); FF6_STRIP_Y0 to Y1 take them with their
 * edges. */
#define FF6_STRIP_Y0 150
#define FF6_STRIP_Y1 214 /* (exclusive) */
/* (the first row the game's windows draw on: the top row of their tiles,
 * 150, is see-through and the battlefield shows there, so RetroDS's party
 * list starts here and hides none of it) */
#define FF6_COVER_Y0 151

/* FF6-3: the battle menu as touch needs it */
typedef struct {
	bool open;         /* a character's battle menu is up ($7BCA) */
	int menu;          /* the state its queue is in ($7BC2): FF6_MENU_COMMANDS, FF6_MENU_TARGET, ... */
	int next;          /* and the one behind it ($7BC3) */
	bool closing;      /* the menu is closing ($7BCB): an action chosen, X or Y, or the game took it away */
	int shown;         /* the menu the page stands for (ff6_menu_shown) */
	int slot;          /* whose: the party slot, 0 to 3 ($62CA) */
	int cursor;        /* the command list's cursor, 0 to 3 ($890F + slot) */
	int cmd[4];        /* the slot's commands (their numbers), -1 none */
	bool disabled[4];  /* greyed out: the cursor skips them */
	bool shortSet;     /* Config's Command set "short" (a cross, not a list) */
	bool control;      /* Relm controlling a monster: cmd[] are its attacks */
	int listScroll;    /* an open list's scroll: the first row the game's own window shows (four from it); 0 none */
	/* choosing a target: who the game's cursor covers */
	int partyTarget;   /* bits 0-3, the party's slots ($7B7D) */
	int monTarget;     /* bits 0-5, the monsters ($7B7E) */
	/* the monsters */
	int monAlive;      /* bits 0-5 (here, $3AA8 + 2n bit 0; not dead, $3EEC + 2n bit 7) */
	int monType[6];    /* monster numbers ($2001), -1 none */
	bool slotStopped;  /* Slot: its three reels have stopped ($7B94), the game waiting for an A to go on */
	int monHide;       /* bits 0-5: the game hides this monster's name (its flags, $3C9D + 2n bit 2: Whelk's head) */
	int monX[6], monY[6]; /* places on the battlefield ($80C3, $80CF) */
	/* targeting (the game's checks, cursor.asm's target select) */
	int targetFlags;   /* the action's ($7A84: TARGET in the disassembly's const.inc) */
	int validParty;    /* $201D & $61AC & $61AD & $6193 */
	int validMons;     /* $0092 */
	int attack;        /* the spell or item chosen ($7A85) */
	int actionCmd;     /* the command of the action being chosen (the queue $2BAE, 8 bytes an action: the one with no character yet), -1 */
	/* an item picked up in the Item list to be moved ($7B02), from where
	 * ($7B03: its row x 5) */
	bool itemHeld;
	int itemHeldAt;
} Ff6Battle;
#define FF6_MENU_COMMANDS 0x05
#define FF6_MENU_TARGET 0x38
#define FF6_MENU_MAGIC 0x0E
#define FF6_MENU_ITEM 0x0A
#define FF6_MENU_LORE 0x1B
#define FF6_MENU_RAGE 0x1E
#define FF6_MENU_DANCE 0x21
#define FF6_MENU_MAGITEK 0x2A
#define FF6_MENU_THROW 0x2D
#define FF6_MENU_TOOLS 0x30
#define FF6_MENU_BLITZ 0x3D   /* (a button code, then A) */
#define FF6_MENU_BUSHIDO 0x37 /* (SwdTech: A when the bar is at the level) */
#define FF6_MENU_SLOT 0x08    /* (A stops the reels) */
#define FF6_MENU_ROW 0x24     /* (Row's window: A changes rows) */
#define FF6_MENU_DEF 0x27     /* (Def.'s: A defends) */
#define FF6_MENU_ESPER 0x16   /* (the Magic list's esper window: A summons, Down or Right closes it) */
#define FF6_MENU_EQUIP 0x0C   /* (the weapons in hand, Up from the Item list's top: the game's own window) */
/* The game's battle menu is a queue of states ($7BC2 to $7BC9; the
 * disassembly's MENU_INPUT): the ones that take the pad (the FF6_MENU_
 * above), and ones that only pass: a window opening or closing (01 waits
 * for it, the state to come behind it), a list scrolling a line (17, 18),
 * the Item list drawn again (31). The menu the page stands for: the state
 * the queue is in or coming to (the character's status window, 41, is the
 * target select's; Slot's fades are Slot's), or FF6_SHOWN_HOLD while it
 * only passes: the page before stays. */
#define FF6_SHOWN_HOLD -1
int ff6_menu_shown(int menu, int next);
/* the lists RetroDS draws (one of the FF6_MENU_ above) */
bool ff6_list_menu(int menu);
void ff6_battle(Emu* e, Ff6Battle* b);

/* FF6-3: touch done as the game's own menu does it: the menu's cursor
 * written where the tap was (writes.h: the cursor bytes the D-pad moves,
 * ff6_write_ranges), then A pressed, the game choosing as from its pad.
 * Each makes the writes into out (up to 4) and returns their count; -1
 * when the game wouldn't take it (a greyed command, a target its
 * targeting rules don't allow, an empty list row). */
const WriteRange* ff6_write_ranges(int* n);
/* a command: row 0 to 3 of the command list */
int ff6_command_writes(const Ff6Battle* b, int row, Write* out);
/* a target: a party slot 0 to 3, or 4 + a monster slot. 0 writes: the
 * game's cursor already covers it (a spell on all), or it can't be moved
 * (A takes the game's own choice) */
int ff6_target_writes(const Ff6Battle* b, int want, Write* out);
/* a row of an open list: its place in the game's list (FF6_ESPER: the
 * Magic list's esper, which Up on its top row opens) */
#define FF6_ESPER 255
int ff6_list_writes(const Ff6Battle* b, int index, Write* out);
/* the keys that choose that row once written (up to 3; 0: a pause, 12
 * frames): A; Item A twice (the game's first A picks an item up to move
 * it, a second on it uses it), after B if another item is held (else
 * they'd swap); the esper Up, a pause (its window opening), A */
int ff6_list_keys(const Ff6Battle* b, int index, uint32_t keys[3]);
/* FF6-2: the D-pad on the target page. The game moves its target cursor by
 * the fighters' places on the battlefield (among the party: Up and Down
 * through the slots, Left to the monsters, Right nowhere); the page lays
 * its buttons out as a grid of names and a row, so there the pad follows
 * the page. ff6_target_step: the target the page has in direction `dir`
 * (one of K_UP, K_DOWN, K_LEFT, K_RIGHT) of `from` (a party slot 0 to 3, or
 * 4 + a monster slot), among those the game's cursor could take for the
 * action; -1: none that way. ff6_target_place: the game's whole target
 * cursor put on `want` (its group and place in it $7ACE, $7ACF, as its own
 * moves leave them; the hands $7B7D, $7B7E; not on all $7B7F): up to 5
 * writes, -1 if the game has no such target. ff6_target_at: where the
 * game's cursor is, as `from`; -1 if it isn't on one target of the page */
typedef struct Ff6BattleView Ff6BattleView;
int ff6_target_step(const Ff6BattleView* v, int from, uint32_t dir);
int ff6_target_place(Emu* e, const Ff6Battle* b, int want, Write* out);
int ff6_target_at(Emu* e, const Ff6BattleView* v);
/* FF6-3: a Blitz (0 to 7): its code's buttons from the ROM, A last (up to
 * 11), pressed one at a time as the player would; 0 if none */
typedef struct Ff6Rom Ff6Rom;
int ff6_blitz_keys(const Ff6Rom* rom, int k, uint32_t keys[11]);

/* ---- FF6-5: the party screen, drawn by RetroDS from the game's data and
 * art: the main menu's party window and its Time and Steps / Gp windows,
 * in the player's window style and colours, the game's portraits, font and
 * rules for what it shows. */

#define FF6_PIC_W 256
#define FF6_PIC_H 224

/* The ROM as played (a copier header taken off), for the art; NULL if it
 * can't be read. Freed with ff6_rom_free. */
Ff6Rom* ff6_rom_load(const char* path);
void ff6_rom_free(Ff6Rom* r);

/* One character in the party, as the main menu shows it */
typedef struct {
	bool here;          /* a character in this slot */
	int id;             /* 0 to 15: the save's character */
	bool backRow;
	char name[7];       /* in the game's own text codes (FF6 encoding), 0-ended */
	int level, hp, hpMax, mp, mpMax;
	bool showMp;        /* the game shows MP (CheckMPVisible) */
	int portrait;       /* the portrait it uses */
} Ff6Member;

typedef struct {
	Ff6Member m[4];     /* by battle order */
	int style;          /* Config's Window, 0 to 7 */
	uint16_t winPal[7]; /* its colours 1 to 7 (BGR555) */
	uint16_t fontColour;
	int hours, minutes;
	uint32_t steps, gp;
} Ff6Party;

/* What the party screen is drawn from, read between frames: the field's
 * own copy of the party's flags while it runs ($0867 + 41 x n), else the
 * save's ($1850). */
/* FF6-7: the opening's march to Narshe. Its ground is a Mode 7 plane with
 * a table of one scale a line and no rotation (the cutscene program's
 * magitek march; the world map's UpdateMode7Vars fills the table: line i's
 * scale $4000 / (i x 292 >> 8), the picture's line r reading table line
 * r - 24). ff6_march: that scene is on, by its own marks. ff6_march_draw:
 * its ground as the Super Nintendo draws it, for any lines and columns of
 * the game's picture, past its edges too (line 224 on: the lines below
 * its last one), from the game's video memory, palette, centre and
 * brightness of this frame; w x h pixels, ABGR. Reads only. */
#define FF6_MARCH_MAX_W 640
#define FF6_MARCH_MAX_H 480
/* what the game holds after a frame */
typedef struct {
	uint8_t state;              /* the march's state ($19) */
	int16_t hofs, vofs, cx, cy; /* the Mode 7 scroll ($25, $27) and centre ($3F, $41) */
	uint8_t ini;                /* the brightness ($32: bit 7 the screen off) */
	uint16_t pal[256];          /* the palette ($3000) */
} Ff6March;
/* The picture the game has just made was drawn with older values than its
 * work RAM holds after the frame: it works out the next frame's during a
 * frame, sends them to the PPU at its interrupt, and the core's frame ends
 * a little after that interrupt. Measured against the game's picture,
 * frame by frame: the scroll and the palette are those of two frames
 * before, the brightness of one; the centre of two, sent only by the
 * march's states 1 and 2 (during its fade out the PPU keeps the last one
 * while the scroll goes on). ff6_march_tick, after every frame: reads the
 * game, and puts in `shown` what the picture just made was drawn with, so
 * the second screen moves and fades in the same frame as the game's.
 * False: not the march, or not read long enough yet. */
#define FF6_MARCH_LAG 2
typedef struct {
	Ff6March read[FF6_MARCH_LAG + 1]; /* after each frame, the newest first */
	int n;                            /* frames of the march read so far */
	Ff6March shown;
} Ff6MarchView;
bool ff6_march(Emu* e);
bool ff6_march_tick(Ff6MarchView* v, Emu* e);
/* how far the march has come up, 0 to 255, for the logo that first shows
 * with it (FF6-1): the march fades in by its ground's palette during its
 * first state ($19 at 1: the brightest colour of the palette its picture
 * was drawn with, of the 21 it comes to); 255 from then on, its fade out
 * too */
int ff6_march_rise(const Ff6MarchView* v);
void ff6_march_draw(Emu* e, const Ff6March* m, int col0, int line0, int w, int h, uint32_t* out);

/* FF6-8: the title's sky. The title (the cutscene program's first scene,
 * after the splash) is one picture 760 lines tall on the first background:
 * a bank of clouds at its top, dark sky with clouds that only the
 * lightning lights, a low layer of cloud, and Narshe's cliffs at its foot.
 * The game sinks down it (its scroll $27 from 1 to 287), burns the logo in
 * over it there, then pans on down to the cliffs (to 518). Its map is 95
 * rows of 32 tiles, kept whole in work RAM (7F:1BC0, where the game itself
 * sends rows from as they come into reach of its 64-row background: rows 0
 * to 31 of the picture, then that copy's rows 64 to 95, then its rows 32 to
 * 62); the tiles are in video memory; the lightning is the game's palette
 * of that frame (it flashes the clouds' palettes: nothing else lights
 * them). ff6_title: that scene is on, by its own marks. ff6_title_draw: the
 * picture's lines for any lines and columns of the game's picture, before
 * its first line and after its last (line -1 back: the sky above; line 224
 * on: below), w x h pixels, ABGR: the first background alone (no logo, no
 * flames, no bolts, no copyright lines, no town lights: those are the
 * game screen's); past the picture's ends the sky's own flat colour (its
 * top rows'), left and right of its 256 columns black, as beside the
 * game's own picture.
 * ff6_title_tick: as ff6_march_tick, after every frame: `shown` is what
 * the picture just made was drawn with (here the values of one frame
 * before, all three). Reads only. */
#define FF6_TITLE_LINES 760
bool ff6_title(Emu* e, const Ff6Rom* rom);
bool ff6_title_tick(Ff6MarchView* v, Emu* e, const Ff6Rom* rom);
void ff6_title_draw(Emu* e, const Ff6March* m, int col0, int line0, int w, int h, uint32_t* out);
/* FF6-8: the lightning's bolts on the second screen too (the owner's
 * exception): the game's own pictures, odds and timing, read from its
 * memory, with RetroDS's own dice (src/ff6.c); a bolt strikes only in the
 * clouds (wholly within the picture's lines 64 to 647: never over
 * Narshe's cliffs), by the game's place rule where the clouds are there.
 * A bolt starts in the frame the game's own would for the same flash.
 * ff6_bolts_tick after ff6_title_tick while the title is on (zeroed
 * otherwise: the same dice from each title's start), with the lines of
 * the game's picture the second screen shows (line0: its first, as
 * ff6_title_draw's; lines 0: no second screen, no bolts);
 * ff6_bolts_draw over ff6_title_draw's picture for those lines. Reads
 * only. */
#define FF6_BOLTS 3
typedef struct {
	bool on, mirror;
	int age, x, y;
} Ff6Bolt;
typedef struct {
	Ff6Bolt b[FF6_BOLTS]; /* one a flash task, as the game's */
	int dark[FF6_BOLTS];  /* frames each task's palette has been dark */
	uint32_t rng;
	int flashes, started; /* flashes seen so far, and the bolts they started */
} Ff6Bolts;
void ff6_bolts_tick(Ff6Bolts* s, const Ff6MarchView* v, Emu* e, int line0, int lines);
void ff6_bolts_draw(Emu* e, const Ff6Bolts* s, const Ff6March* m, int col0, int w, int h, uint32_t* out);

/* FF6-9 (the opening narration's scenes carried on): the field's
 * picture, for any lines and columns of the game's picture, past its edges
 * too. The field (towns, dungeons, the narration's four scenes) is mode 1:
 * two backgrounds of 16 x 16 tiles and a third of 2-bit ones, each map kept
 * whole in work RAM (7F:0000, 7F:4000, 7F:8000: a byte a tile, 256 a row),
 * their tiles' four pieces at 7F:C000 and 7F:C800 (the third's palettes at
 * 7F:D000); the art and its animation in video memory, the palette at
 * $7400. The game shows 240 columns (8 to 247, its window masks the rest)
 * and its lines 7 to 214; its row y shows the first background's line
 * $60 + y, its column x the map's column $5C + x - 8.
 * ff6_field_tick, after every frame while the field program runs: reads
 * the game, and puts in `shown` what the picture just made was drawn with
 * (the values of one frame before, video memory's too: the game sends its
 * animated tiles after the picture's last line). False: not the field, or
 * not read long enough. ff6_field_draw: w x h pixels, ABGR, from picture
 * row line0 and column col0 on: the backgrounds as the PPU puts them
 * together (priorities, the third background's colour math against the sub
 * screen), with FF6_FIELD_OBJS the map's people too, placed from the
 * game's object table as its own code places them (walking characters and
 * Magitek armors: no chocobos, rafts or special graphics). Past the first background's map
 * above its first line and below its last: one flat colour, the commonest
 * of the map's edge line there; beside the game's 240 columns, black, as
 * beside the game's own picture. Reads only. */
#define FF6_FIELD_LAG 1
#define FF6_FIELD_BG 1
#define FF6_FIELD_OBJS 2
/* The people as RetroDS stages them past the game's own screen (the owner's
 * exceptions, Dec 15, 2026: FF6-9), instead of as the
 * object table has them:
 * - an object walked by a script into a tile nobody can stand on (the
 *   game's own tile properties, 7E:7600: $F7) while off the game's screen
 *   stays at the last tile it stood clear on, standing, its art for that
 *   pose from the cartridge (the castle's guard at the guardrail: the game
 *   walks him on through the wall, where its own screen never shows him).
 *   In the castle he then looks out for a second and goes back the way he
 *   came, two tiles in the game's own steps, fading over the second into
 *   the dark foot of the staircase, and is gone (the owner's, Dec 16, 2026:
 *   the game's camera comes back down onto that terrace);
 * - the three armors of the mountaintop (with the second screen below the
 *   game): the game has them come from and leave to places just under its
 *   own picture, in the gap between the screens, where they stand for
 *   seconds. On the second screen they come up it before the game shows
 *   them, through the game's own four-second wait, at their own pace, timed
 *   to arrive as the game's begin to walk; and at the end each walks on
 *   down it from where the game stops it under the picture, without
 *   stopping, so they come in the order they left the game's screen in. So that little time is spent out of sight between the
 *   screens they are drawn a little further down than they are: by the
 *   rows hidden between the two pictures less FF6_GAP_BEAT frames of
 *   walking. Never onto a tile nobody can stand on. */
#define FF6_FIELD_STAGED 4
/* (with FF6_FIELD_STAGED; the owner's exception, Dec 15, 2026: FF6-9)
 * The mountaintop's descent. The opening's last scene, the
 * three armors on the mountaintop (map 18), has under what the game shows
 * of it only plain snow to the map's end. With this, from the map's row 22
 * of tiles on (its line 352: the game's own screen ends at line 295) the
 * first background is RetroDS's own arrangement of the game's tiles: the
 * mountaintop's own left edge (its rows 13 to 21) again three tiles out and
 * nine down, and again, so its triangle goes on at its own slope; at the
 * right, whole pieces of the cliffs' map (map 23, which has the same tiles:
 * read from the cartridge) whose left side stands in snow; the
 * mountaintop's own free rock and twigs lower down. A recipe of places
 * only (src/ff6.c): every tile number comes from the player's game. The
 * armors' way down it (the map's columns 144 to 223) is plain snow.
 * The castle's foot (the owner's pick from sketches, "C"). The third
 * scene's map (244) stops halfway down a wall, its row 33 of tiles, with
 * the map's own flat dark under it. With this the wall is finished with
 * its own lower two rows (as rows 28 and 29 have them), one more tier
 * follows (the map's last railing, rows 30 and 31, and a whole wall, across
 * the picture), and from the map's line 592 the castle fades into what the
 * map itself shows there, the dark, over 80 lines. */
#define FF6_FIELD_GROUND 8
#define FF6_GROUND_ROW0 22
#define FF6_GROUND_ROWS 26
/* (frames an armor is out of sight between the screens: about half a second.
 * At 28 or more the armor that stops nearest the second screen at the end,
 * and waits there for the last, stays just out of its sight whatever the gap) */
#define FF6_GAP_BEAT 28
typedef struct {
	uint16_t map;                  /* $82 */
	int16_t x[3], y[3];            /* the three backgrounds' scroll ($5C, $60; $64, $68; $6C, $70) */
	int16_t yoff[3];               /* a shaking screen's offsets to their lines ($074C on) */
	uint8_t mw[3], mh[3];          /* each map's width and height in tiles, less one ($86 to $8B) */
	uint8_t bright;                /* $4C: the brightness in its high four bits */
	uint8_t tm, ts, mathsel, math; /* what the map's own lines send to $212C, $212D, $2130, $2131 ($8163, $8164, $8C63, $8C64) */
	uint16_t fixed;                /* the fixed colour ($8753) */
	uint8_t flags;                 /* $0521: wavy backgrounds, spotlights */
	bool bg3hi;                    /* $0522 bit 7: the third background in front */
	int16_t shake;                 /* $7F: the sprites' offset while the screen shakes */
	uint32_t pc;                   /* the event script's pointer ($E5) */
	uint16_t pause;                /* and its wait's frames left ($E3) */
	uint16_t pal[256];             /* $7400 */
	uint8_t obj[50 * 41];          /* the objects ($0867) */
	uint8_t active[48], nActive;   /* the objects in the order the game draws them ($0803, $DD) */
} Ff6Field;
typedef struct {
	bool clear, held, armor, gone; /* it has stood on a tile it can stand on; stopped there; an armor the game shows; walking on by itself */
	bool own;                      /* its art is `art`, not video memory's */
	uint16_t heldFor;              /* frames since it stopped */
	uint8_t faded;                 /* how far RetroDS has it faded: 0 not at all, to 16 */
	uint8_t at[41];                /* the object as it last stood clear, or an armor as the game last showed it */
	int8_t vx, vy;                 /* an armor's last step */
	uint8_t still;                 /* frames since it */
	int16_t gx, gy;                /* where an armor is drawn */
	uint8_t art[6 * 32];           /* a pose's six tiles, from the cartridge */
} Ff6FieldStage;
typedef struct {
	Ff6Field read[FF6_FIELD_LAG + 1];           /* after each frame, the newest first */
	uint8_t vram[FF6_FIELD_LAG + 1][0x10000];   /* video memory after each */
	int n;
	Ff6Field shown;
	Ff6FieldStage stage[50];                    /* FF6_FIELD_STAGED: each object's */
	uint8_t staged[50 * 41];                    /* the object table as staged */
	int held, gone;                             /* how many are stopped, how many walk on */
	uint8_t ground[FF6_GROUND_ROWS * 32];       /* FF6_FIELD_GROUND: the first background's rows of tiles from groundRow0 on */
	bool groundOn;                              /* made, for this map */
	int groundRow0, groundRows, groundW;        /* its first row of tiles, how many, and their width in tiles (32 or 64) */
	int groundPast;                             /* the tile past its last row (the mountaintop's plain snow), or -1: the map's own */
	int groundFade0, groundFade;                /* from this line of the first background the arrangement fades into the map's own picture, over this many lines (0: no fade) */
	int barred;                                 /* frames an armor walking on stood over a tile nobody can stand on (the harness's check: none) */
	int line0;                                  /* the second screen's first row of the game's picture when it is below the game (0: it isn't) */
	int arrive;                                 /* frames till the mountaintop's armors take their first step (0: not known, or taken) */
	uint8_t stagedActive[56], stagedN;          /* the objects to draw, as staged ($0803's list and anyone staged who isn't on it yet) */
	uint16_t stageMap;                          /* the map they are of */
} Ff6FieldView;
/* rom: for the staging (NULL: none); line0: the second screen's first row
 * of the game's picture when it is below the game (0: it isn't, or there is none) */
bool ff6_field_tick(Ff6FieldView* v, Emu* e, const Ff6Rom* rom, int line0);
void ff6_field_draw(Emu* e, const Ff6Rom* rom, const Ff6FieldView* v, int col0, int line0, int w, int h, int what, uint32_t* out);
/* the sprites ff6_field_draw would make for the map's people, as the game's
 * sprite table has them (x, y, tile, attributes; its index in the table):
 * for a check against the game's own table. Returns how many (64 at most) */
typedef struct {
	int x, y, index;
	uint8_t tile, attr;
	int8_t obj, part; /* whose (its number in the object table), and which of its sprites (0 the upper, 1 the lower; an armor's: 2 on) */
} Ff6FieldSprite;
int ff6_field_sprites(const Ff6Rom* rom, const Ff6Field* f, const uint8_t* objs, const uint8_t* active, int nActive, Ff6FieldSprite* out, int* skipped);
/* the opening's narration is running (its event script, CC/985B on, called
 * by the start-up script after the title, with New Game or left alone) */
bool ff6_narration(Emu* e, const Ff6Rom* rom);
/* FF6-1: the march has begun (its first state) but may not be read long
 * enough to draw yet (ff6_march_tick): the second screen stays black those
 * frames, not the logo */
bool ff6_march_starting(Emu* e, const Ff6Rom* rom);

void ff6_party_read(Emu* e, Ff6Party* p);
/* FF6-5: when the party screen shows. The player has control when the game
 * itself would open its menu: on the field no event script running, on
 * the world map nothing under way. The screen comes up with control,
 * stays through a short scene and gives way to the logo once one has run
 * FF6_SCENE_FRAMES; nothing shows before the player first has control (the
 * opening). A session's: reset as a game starts, ticked after each frame */
typedef struct {
	bool had;       /* the player has had control since the session began */
	int scene;      /* frames a scene has run without control */
} Ff6Walk;
#define FF6_SCENE_FRAMES 600
bool ff6_control(Emu* e, Ff6Part part);
/* FF6-4: the menu program is running the ending's cinematics, not a menu:
 * the field's event pointer ($E5 to $E7) stands on its command $BA, which
 * calls them (the disassembly's EventCmd_ba) */
bool ff6_ending(Emu* e, const Ff6Rom* rom);
/* FF6-4, FF6-5: how bright the game has its screen, 0 (black) to 15, for
 * what RetroDS draws beside it in the game's fades: on the field its
 * brightness ($4C, sixteenths), on the world map its own ($23); the menu
 * program fades its palettes instead, so there the brightest thing in its
 * picture (a menu always has white in it) */
int ff6_bright(Emu* e, Ff6Part part, const uint32_t* fb, int w, int h);
/* the menu program is on its way out (its next state `$27` is TERMINATE:
 * the fade-out under way is its last, not one between two of its pages) */
bool ff6_menu_closing(Emu* e);
/* after a frame: does the party screen show now (given a party to show)? */
bool ff6_walk_tick(Ff6Walk* w, Emu* e, Ff6Part part);

/* The party screen as the game's main menu draws it (its command list
 * left out), 256 x 224, ABGR8888 (0xAABBGGRR). */
void ff6_party_draw(const Ff6Rom* rom, const Ff6Party* p, uint32_t* out);

/* ---- FF6-2: the battle screen, drawn by RetroDS (replacing the moved
 * windows): the party with portraits, HP, MP and time gauges, the active
 * character's commands, the enemies, in the game's windows and font,
 * laid out for a 4:3 second screen */

#define FF6_BATTLE_W 320
#define FF6_BATTLE_H 240

typedef struct {
	bool here;         /* on a line of the game's party window (Ff6BattleView's line[]) */
	char name[7];
	int portrait;
	int hp, hpMax, mp, mpMax;
	int atb;           /* the time gauge, 0 to 255 */
	int status;        /* the first status the game's status window would name (0 Wound, 1 Petrify...), -1 none */
} Ff6Fighter;

struct Ff6BattleView {
	bool ready;        /* the battle's copies are made (not as it starts) */
	int formation;     /* which battle this is ($11E0: the log's) */
	bool dialogue;     /* the game's battle dialogue window is up ($64D5; a boss speaking, "Hold it!"): in the battle windows' place, with every menu closed */
	Ff6Fighter f[4];
	int line[4];       /* the game's party window: the party slot on each of its four lines ($64D6 + line), -1 an empty one */
	Ff6Battle menu;
	/* an open list (Magic, Item, Lore, Rage, Dance, Magitek, Throw,
	 * Tools), as the game lays it out (so the pad moves its cursor as
	 * shown): its places in the game's order, gaps and all (listId FF: an
	 * empty place), listCols across; the Magic list's esper on a line of
	 * its own above them (listEsper). Lines: the esper's (0, if shown),
	 * then the rows of places. The game's cursor's place (FF6_ESPER: on
	 * the esper, its window open; -1 none) and line (-1); the first line
	 * shown (the play session's, FF6_LIST_LINES a page) */
	int nList, listCols, nLines;
	int listLast; /* the last place of the list that holds something (-1: none) */
	uint8_t listId[256], listVal[256]; /* what (spell, item...; FF empty), MP cost or how many */
	bool listOff[256];  /* greyed: too little MP, not for battle */
	bool listShowVal;   /* (MP or how many shown) */
	bool listEsper;     /* the esper's line shown */
	uint8_t esperId, esperVal;
	bool esperOff;
	int listCursor, listCursorLine, listTop;
	int listGameTop;    /* the first row the game's own window shows (its scroll: four rows from it) */
	/* Blitz: the ones known (bits); SwdTech: how many known, the bar (32 a
	 * level); the one tapped, waiting to be done (-1; the play session's) */
	int blitzKnown, bushidoKnown, bushidoBar, blitzWant, bushidoWant;
	int enemy[6];      /* the enemies alive, top to bottom on the battlefield: their monster slots */
	int nEnemies;
	bool gauge;        /* Config's time gauge on */
	int timer;         /* FF6-2: the countdown the game shows in battle, seconds left; -1 none */
	int style;
	uint16_t winPal[7];
	uint16_t fontColour;
};

void ff6_battle_view(Emu* e, Ff6BattleView* v);
void ff6_battle_draw(const Ff6Rom* rom, const Ff6BattleView* v, uint32_t* out);
/* which page it shows: waiting (the party two by two, the enemies),
 * someone's commands (their status, a button each), choosing a target
 * (the enemies' and the party's buttons, Back) */
enum { FF6_PAGE_WAIT, FF6_PAGE_COMMANDS, FF6_PAGE_TARGET, FF6_PAGE_LIST, FF6_PAGE_BLITZ, FF6_PAGE_BUSHIDO,
       FF6_PAGE_GAME /* one of the game's own windows RetroDS doesn't draw (Slot's reels, the weapons in hand): the game's picture's strip moved over */ };
#define FF6_LIST_LINES 5
int ff6_battle_page(const Ff6BattleView* v);
/* what's at x, y on it (its pixels): a command (arg: its row), an enemy
 * (arg: its monster slot), a character (arg: the party slot), Back, the
 * status window of whose turn it is (on the command page) */
enum { FF6_HIT_NONE, FF6_HIT_COMMAND, FF6_HIT_ENEMY, FF6_HIT_PARTY, FF6_HIT_BACK, FF6_HIT_STATUS, FF6_HIT_ROW, FF6_HIT_UP, FF6_HIT_DOWN, FF6_HIT_ROWCMD, FF6_HIT_DEF,
       FF6_HIT_KEY, /* (anywhere, while the game waits for a button on its words: A) */
       FF6_HIT_ALL /* the target page's All: the game's L (the action over everyone on the cursor's side) */ };
/* (FF6_HIT_ROW: a place in the list, arg its place in the game's list or
 * FF6_ESPER; Blitz, SwdTech: which) */
int ff6_battle_hit(const Ff6BattleView* v, int x, int y, int* arg);
/* the list page's first line (FF6-2): opened at its top, scrolled a line
 * at a time as the game's when its cursor goes past the lines shown (the
 * arrows' pages otherwise); top, seenLine, seenMenu the play session's
 * (0, -2, 0 to start), v->listTop set */
void ff6_list_follow(Ff6BattleView* v, int* top, int* seenLine, int* seenMenu);
/* where the last ff6_battle_draw put the game's hand: up to max of them
 * (x, y: its top left, in the picture's pixels); their count */
int ff6_battle_hands(int* xy, int max);

/* FF6-2: the party on the game screen, where the game's battle windows
 * were (from its row FF6_COVER_Y0): name, HP, MP, the time gauge */
#define FF6_STRIP_W 256
#define FF6_STRIP_H 64
void ff6_strip_draw(const Ff6Rom* rom, const Ff6BattleView* v, uint32_t* out);

/* FF6-2: is the game showing, where its battle windows are, what RetroDS
 * shows itself? Looked for in the game's picture, by the shape of the
 * game's own letters (a glyph's lit pixels brighter than its clear ones:
 * not by colour, so a yellow name, a grey row or a fade still count):
 * - the party window: every character shown ($201D), their names one under
 *   the other 12 lines apart, in the party's order;
 * - or, on someone's turn, their command window: every command's name
 *   (the Short command set's cross of commands lies over the party's names,
 *   through choosing a target too);
 * - or, with a list open that the page shows (Magic, Item, Rage...), the
 *   name of a row near the game's cursor (the esper's, its window open;
 *   "Needed" in Magic's and Lore's MP window when no row has a name);
 *   and while a target is chosen for what was picked from it, that row
 *   still where it was (the game leaves the list up for an enemy's turn
 *   to be picked).
 * Anything else there (a dialogue window, a message, nothing at all) isn't
 * recognized, and the cover comes off. */
typedef struct {
	bool seen;      /* in this frame's picture */
	bool blank;     /* nothing to look for: a list open with no name in it (an empty inventory) */
	int what;       /* what was seen: FF6_SEEN_* */
	int x, y;       /* where the party's first name was last found (the picture's pixels; -1: not yet) */
	int cx[4], cy[4]; /* the commands' names */
	int lx, ly;     /* and a list row's name: */
	char row[16];   /* the name last found (the game's text codes), whose turn it was */
	int rowSlot;
	int seenRun, unseenRun; /* frames in a row seen, not seen */
	bool covered;   /* the cover's state: off after FF6_COVER_OFF frames not seen, on again after FF6_COVER_ON seen */
	long looks, searches; /* (the checks': frames looked at, whole-strip searches made) */
} Ff6Look;
enum { FF6_SEEN_NONE, FF6_SEEN_PARTY, FF6_SEEN_COMMANDS, FF6_SEEN_LIST };
#define FF6_COVER_OFF 40
#define FF6_COVER_ON 3
/* one frame's look: fb the game's picture (w x h, a pixel 0xAABBGGRR; twice
 * as wide or high in hi-res or interlace: every other pixel read) */
bool ff6_look(const Ff6Rom* rom, const Ff6BattleView* v, const uint32_t* fb, int w, int h, Ff6Look* look);

/* ---- FF6-2, FF6-3: a battle's page through a play session, frame by
 * frame: what the app (game_ff6.c) and the harness both run, so the checks
 * test the app's own logic */
/* FF6-3: one press of a tap: `keys` pressed for 3 frames once the game's
 * menu is in the state the press is for (`need`, $7BC2: a window may still
 * be opening when the page already shows it), the cursor bytes written
 * just before it (or a target's, made when the game is there); `hold`
 * held all through it (the Short command set's L or R, which keep Row's and
 * Def.'s windows open) */
typedef struct {
	uint32_t keys, hold;
	int need;
	int nWrites;
	Write writes[3];
	int target; /* -1: none (ff6_target_writes' want) */
} Ff6Step;
#define FF6_STEPS 12
#define FF6_STEP_WAIT 90 /* frames a press waits for its state before the tap is dropped */

typedef struct {
	Ff6BattleView view;   /* the game as it is now */
	Ff6BattleView drawn;  /* the page as last drawn */
	bool valid;           /* drawn holds a page (not as a battle starts) */
	int waitFrames;       /* how long nobody's menu has been up */
	int listTop, listSeen, listMenu; /* the list page's first line (ff6_list_follow) */
	int blitzWant, bushidoWant;      /* the Blitz being entered, the SwdTech waited for (-1) */
	/* the presses a tap makes, played one at a time as a player's (down 3
	 * frames, up 9), each when the game's menu is ready for it; dropped,
	 * all that are left, if the menu closes or becomes another character's
	 * meanwhile */
	Ff6Step steps[FF6_STEPS];
	int nSteps, stepAt, stepFrame, stepWaited, stepSlot;
	char stepWhat[64];
	int dropped, refused; /* taps dropped before their last press; writes emu_apply refused (the checks') */
	Ff6Look look;         /* FF6-2: what the game's picture shows where the cover goes (ff6_play_look) */
	/* the log's lines (FF6-2): how long the cover has been off, how long
	 * the menu has stood in a state the page only waits through, the last
	 * state past the game's table that was said */
	int offFrames, heldFrames, pastSaid;
	/* FF6-3: the game is waiting for a button on its words (a dialogue, a
	 * battle's last lines: its text's wait mark, the counter $E9F5 running);
	 * a tap's A playing (frames left of FF6_KEY_FRAMES) */
	bool waitKey, keySeen; /* (keySeen: keyCount is from the frame before) */
	int keyCount, keyFrames;
	/* FF6-2: the D-pad on the target page follows the page (ff6_play_keys):
	 * the one direction the player holds there (0: none, or the page isn't
	 * the pad's), the moves made (the checks'); padOff: the page isn't on
	 * show (one screen), so the pad is the game's own everywhere */
	uint32_t padDir, padMask, padSent; /* (padMask: the two directions passed for it; padSent: the directions last frame's keys had) */
	int padMoves;
	bool padOff;
} Ff6Play;

void ff6_play_reset(Ff6Play* p);
/* not in battle: nothing drawn */
void ff6_play_idle(Ff6Play* p);
/* after a frame of battle: the game read; true when the page was drawn
 * again into px (FF6_BATTLE_W x FF6_BATTLE_H) */
bool ff6_play_tick(Ff6Play* p, Emu* e, const Ff6Rom* rom, uint32_t* px);
/* RetroDS's page is the one to show (else one of the game's own windows is
 * open, Slot's reels: the game's picture's strip, moved over) */
bool ff6_play_drawn(const Ff6Play* p);
/* FF6-2's one addition to the game's own moved windows (the owner, Dec 8,
 * 2026): Slot's reels all stopped and the game waiting for an A it doesn't
 * ask for: "Tap or" / "press A" in the game's font, FF6_HINT_W x FF6_HINT_H,
 * clear round the letters, to go at FF6_HINT_X, FF6_HINT_Y of the game's
 * picture (in the Slot window, left of the reels) */
#define FF6_HINT_W 56
#define FF6_HINT_H 20
#define FF6_HINT_X 12
#define FF6_HINT_Y 172
bool ff6_play_slot_waits(const Ff6Play* p);
void ff6_slot_hint_draw(const Ff6Rom* rom, const Ff6BattleView* v, uint32_t* out);
/* after ff6_play_tick, with the frame's picture (ff6_look's fb, w, h; NULL:
 * nothing seen): what the game shows where its battle windows are */
void ff6_play_look(Ff6Play* p, const Ff6Rom* rom, const uint32_t* fb, int w, int h);
/* FF6-2: the game screen's battle windows are covered by the party's list:
 * only while the game's picture shows there what RetroDS shows itself
 * (Ff6Look: its own party window, or the list the page shows), or while
 * the page below is that strip of the game's picture moved over (Slot's
 * reels: nothing of it is hidden). Never as a battle starts, nor while the
 * game's dialogue window is up ($64D5) */
bool ff6_play_cover(const Ff6Play* p);
/* a tap's presses are still playing */
bool ff6_play_busy(const Ff6Play* p);
/* FF6-3: a tap at x, y of the page as drawn (its pixels): the menu's cursor
 * written (emu_apply, the game's list), the presses queued. Returns what
 * was hit (FF6_HIT_*; arg its) */
/* FF6-2: a finger held on a list's page arrow (x, y on the page, for
 * `frames` frames now): the pages go on, the next after FF6_HOLD_FIRST
 * frames and one every FF6_HOLD_EVERY after. True when it turned one. */
#define FF6_KEY_FRAMES 12 /* a tap's A while the game waits for a button: held 3 frames, the pad waiting through the rest */
#define FF6_HOLD_FIRST 24
#define FF6_HOLD_EVERY 8
bool ff6_play_hold(Ff6Play* p, Emu* e, const Ff6Rom* rom, int x, int y, int frames);
int ff6_play_tap(Ff6Play* p, Emu* e, const Ff6Rom* rom, int x, int y, int* arg);
/* the keys for the next frame: the queued presses while they play (the
 * player's own held back meanwhile) */
uint32_t ff6_play_keys(Ff6Play* p, Emu* e, uint32_t keys);

/* ---- FF6-6: a tap outside battle, a play session's (reset as a game
 * starts; ff6_out_keys before every frame). While the field's dialogue
 * window has shown a page and waits for a button ($D3; no choice in it,
 * $056F under 2), a tap anywhere on the second screen is the game's A,
 * once; nothing is written. Anywhere else a tap does nothing. */
typedef struct {
	int keyFrames; /* the dialogue's A playing (frames left of FF6_KEY_FRAMES) */
	int keyWait;   /* a tap taken while the window waits for A to be let go: frames it may still wait */
	int taken;     /* (the checks': taps taken) */
} Ff6Out;
void ff6_out_reset(Ff6Out* o);
bool ff6_out_busy(const Ff6Out* o);
/* the field's dialogue window waits for a button (and offers no choice) */
bool ff6_dialogue_waits(Emu* e, Ff6Part part);
/* a tap on the second screen outside battle: true if it was taken (the
 * dialogue's A) */
bool ff6_out_tap(Ff6Out* o, Emu* e, Ff6Part part);
uint32_t ff6_out_keys(Ff6Out* o, Emu* e, Ff6Part part, uint32_t keys);

/* ---- FF6-1: the logo held back. The game's own title reveals its logo, so
 * the second screen is black till then: at power-on, through the splash
 * and the title, and in a new game through the opening till its march
 * (FF6-7 brings the logo, over the ground). Told from memory alone (a
 * reset, a state and a return to the title all come out right): the
 * game's start-up script (the field's event script; its commands at the
 * same addresses in both ROMs) is at its title command or between that
 * and its march command. False for a ROM whose script isn't the one
 * known. */
bool ff6_dark(Emu* e, const Ff6Rom* rom);

/* The page as text: every button a page shows (what a tap on it is, where,
 * its label in ASCII, greyed, the game's hand on it) */
typedef struct {
	int hit, arg;       /* FF6_HIT_* and its arg */
	int x, y, w, h;     /* on the page (pixels) */
	char label[24];
	bool grey, hand;
} Ff6Button;
int ff6_page_buttons(const Ff6Rom* rom, const Ff6BattleView* v, Ff6Button* out, int max);
const char* ff6_page_name(int page);
const char* ff6_hit_name(int hit);
/* how many times a name was asked for past the end of its table in the ROM
 * (the checks': a monster, spell or item number the game shouldn't hold) */
extern int ff6_range_errors;
/* what's being done, as the target page's header names it (the command,
 * or the spell, item, esper... chosen), in the game's text codes */
void ff6_action_name(const Ff6Rom* rom, const Ff6Battle* m, char out[14]);
/* names as the pages write them, in the game's text codes (the checks
 * compare them with the game's own windows in video memory): a monster's
 * (10 letters), command k of whose turn it is, place i of the open list */
void ff6_monster_name(const Ff6Rom* rom, int type, char out[16]);
/* monster n's name as the pages show it: empty when the game hides it */
void ff6_enemy_name(const Ff6Rom* rom, const Ff6Battle* m, int n, char out[16]);
void ff6_command_name(const Ff6Rom* rom, const Ff6Battle* m, int k, char out[16]);
void ff6_list_row_name(const Ff6Rom* rom, const Ff6BattleView* v, int i, char out[16]);
/* the game's text codes as ASCII (icons: *) */
void ff6_ascii(const char* in, char* out, int max);

#endif
