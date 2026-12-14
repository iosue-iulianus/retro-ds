#!/usr/bin/env python3
"""Final Fantasy VI's battle cases: one table, three uses.

Each case is a battle staged without playing: a save made by ff6_save.py
(a party, what it knows and carries), loaded through the game's own Continue
in the harness, a chosen formation started (ff6 fight), statuses asked for,
and the turn of the character the case is about waited for. The state at
that point is kept in test-data/final-fantasy-vi/case-NAME.state.

    ff6_cases.py make ROM [--data DIR] [--only NAME,...] [-j N]   make the states (side by side)
    ff6_cases.py sheet ROM OUT.png [--data DIR] [--only ...]
                                 the game's picture beside RetroDS's page
                                 for every case, in one image
    ff6_cases.py list            the cases, a line each (the coverage page's
                                 and the Duo checklist's source)

check_games.py's ff6cases runs every case from its state: the steps, then
what the page (as text, `ff6 page`) and the game must show.

A case: name; what it's about; save (ff6_save.py's arguments, on the base
save); fight (formation, type); setup (harness lines once the battle is
up); turn (whose turn to wait for, the party's place 0 to 3); steps (harness
lines from the state); expect (regular expressions the output must have);
never (ones it must not); note (for someone who doesn't know the game: what
to tap and what should happen).
"""
import argparse
import os
import re
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(HERE)
HARNESS = os.path.join(REPO, "build", "host", "retrods-harness")
CORE = os.path.join(REPO, "build", "host", "bsnes_libretro.so")
GAME = "final-fantasy-vi"
# the base: a player's save (zophar-ff3-3), slot 2 for the place (a map with
# random battles), slot 3 for the characters (everyone has joined)
BASE = ("zophar-ff3-3/Ff3.srm", 2, 3)
CONTINUE = ["wait 800", "tap A", "ff6 until menu", "wait 90", "tap A", "wait 90", "tap A", "ff6 until walk", "wait 120"]

CASES = [
    dict(name="commands-window", about="the command list, the Window set",
         save=["party=terra,locke,edgar,sabin", "config=window,wait,gauge"], turn=0,
         steps=["ff6 page"],
         expect=[r"ff6 page: commands", r'command 0 "Fight".*hand', r'rowcmd -1 "Row"', r'def -1 "Def\."'],
         note="Terra's turn. Four commands in a column, Row on the left, Def. on the right, the hand on Fight."),
    dict(name="commands-short", about="the command list, the Short set (a cross)",
         save=["party=terra,locke,edgar,sabin", "config=short,wait,gauge"], turn=0,
         steps=["ff6 page", "ff6 touch rowcmd", "wait 40", "ff6 action"],
         expect=[r'command 0 "Fight" at 112,64', r'command 3 "Item" at 112,160', r"ff6 action: slot .. command 14"],
         note="Terra's turn. The commands as a cross. Tap Row: she changes rows (walks back or forward), no other menu opens."),
    dict(name="morph", about="Terra's Morph, then Revert",
         save=["party=terra,locke,edgar,sabin", "commands=terra:fight,morph,magic,item", "espers=all", "esper=terra:0"], turn=0,
         steps=["ff6 page", "ff6 touch command 1", "ff6 trace 20", "ff6 page", "ff6 touch party 0", "wait 400", "ff6 turn 0", "ff6 page"],
         expect=[r'command 1 "Morph"', r'party 0 "TERRA" .*hand', r'command 1 "Revert"'],
         note="Terra's turn. Tap Morph: the hand is on Terra herself. Tap Terra: she transforms. On her next turn the button reads Revert."),
    dict(name="fixed-target", about="a target that can't be moved (Morph: the hand on Terra herself): a tap on any target confirms it",
         state="case-morph", save=[], turn=0,
         steps=["ff6 trace 6", "ff6 touch command 1", "ff6 trace 20", "ff6 page", "ff6 touch enemy 0", "wait 400", "ff6 turn 0", "ff6 page"],
         expect=[r'party 0 "TERRA" .*hand', r"ff6 touch enemy 0: .*taken", r'command 1 "Revert"'],
         never=[r"ff6 touch enemy 0: .*nothing"],
         note="Terra's turn. Tap Morph: the hand is on Terra herself and can't be moved. Tap an enemy's button (or anyone's): it confirms, she transforms. On her next turn the button reads Revert."),
    dict(name="gogo", about="Gogo: Mimic and the commands given in the Status screen",
         save=["party=gogo,locke,edgar,sabin", "commands=gogo:mimic,tools,blitz,swdtech", "blitzes=all", "swdtechs=all"], turn=0,
         steps=["ff6 page", "ff6 touch command 2", "ff6 trace 30", "ff6 page", "ff6 touch back", "ff6 trace 30", "ff6 touch command 3", "ff6 trace 40", "ff6 page"],
         expect=[r'command 0 "Mimic"', r'command 1 "Tools"', r'command 2 "Blitz"', r'command 3 "SwdTech".* grey', r"ff6 page: blitz", r'row 7 "Bum Rush"',
                 r"ff6 touch command 3: .*nothing"],
         never=[r"ff6 page: swdtech"],
         note="Gogo's turn: Mimic, Tools, Blitz, and SwdTech in grey (he holds no sword). Tap Blitz: eight Blitzes with their codes. Back. Tapping SwdTech does nothing."),
    dict(name="swdtech", about="Cyan's SwdTech, all eight: the bar",
         save=["party=cyan,locke,edgar,sabin", "swdtechs=all"], turn=0,
         steps=["ff6 touch command 1", "ff6 trace 40", "ff6 page", "ff6 touch row 2", "wait 30", "ff6 action"],
         expect=[r"ff6 page: swdtech", r'row 7 "Cleave"', r"ff6 action: slot .. command 07 attack 02"],
         note="Cyan's turn. Tap SwdTech: eight techniques and a bar that fills from 1 to 8 again and again. Tap the third (Slash): its name turns yellow, and when the bar reaches 3 he does it."),
    dict(name="swdtech-no-cursor", about="the SwdTech page before anything is tapped: no hand on any technique (the bar's level is the yellow number, not a hand stepping along the buttons)",
         state="case-swdtech", save=[], turn=0,
         steps=["ff6 trace 6", "ff6 touch command 1", "ff6 trace 100", "ff6 page"],
         expect=[r"ff6 page: swdtech", r'row 0 "Dispatch"', r'row 7 "Cleave"'],
         never=[r'ff6 button: row \d "[^"]*" .*hand'],
         note="Cyan's turn. Tap SwdTech: the numbers 1 to 8 over a bar that fills again and again, the number it has reached yellow; eight numbered techniques. No hand moves over them."),
    dict(name="swdtech-tapped", about="the SwdTech page with a technique tapped: the hand on that one, and only there, while the bar comes to it",
         state="case-swdtech", save=[], turn=0,
         steps=["ff6 trace 6", "ff6 touch command 1", "ff6 trace 40", "ff6 tapnow row 4", "wait 40", "ff6 page"],
         expect=[r'ff6 button: row 4 "Empowerer" .*hand'],
         never=[r'ff6 button: row [0-35-7] "[^"]*" .*hand'],
         note="Tap the fifth technique (Empowerer): the hand goes on it and stays there, its name yellow, till the bar reaches 5 and Cyan does it."),
    dict(name="target-all", about="All on the target page: the game's L, then a tap on a marked target confirms everyone (Cure over the whole party)",
         state="case-commands-window", save=[], turn=0,
         steps=["ff6 trace 6", "ff6 touch command 2", "ff6 trace 30", "ff6 touch row 0", "ff6 trace 40", "ff6 page", "ff6 touch all", "ff6 trace 20", "ff6 page", "ff6 touch party 2", "wait 60", "ff6 action"],
         expect=[r'ff6 button: all -1 "All"', r"ff6 touch all : .*hit all -1, taken", r'party 0 "TERRA" .*hand\n.*party 1 "LOCKE" .*hand\n.*party 2 "EDGAR" .*hand\n.*party 3 "SABIN" .*hand',
                 r"ff6 action: slot .. command 02 attack 2D targets 0F 00"],
         note="Terra's turn. Tap Magic, Cure: the target page has All above Back. Tap All: it turns yellow and the hand is on all four names (and on all four characters on the game screen). Tap any of them: everyone is healed."),
    dict(name="target-no-all", about="no All for an action the game doesn't let be spread (Fight)",
         state="case-commands-window", save=[], turn=0,
         steps=["ff6 trace 6", "ff6 touch command 0", "ff6 trace 30", "ff6 page"],
         expect=[r"ff6 page: target", r'ff6 button: back -1 "Back" at 256,184 64x56'],
         never=[r"ff6 button: all"],
         note="Tap Fight: the target page has Back alone at the bottom right, no All (an attack is on one enemy)."),
    # reached without playing (the owner's list of Dec 9, 2026): guests, the Colosseum, the Veldt, statuses
    dict(name="ghost-possess", about="a Phantom Train ghost in the party (the game's own guest, actor 16): Fight, Possess, Item; Possess takes the ghost and its target out of the battle",
         save=["party=strago,locke,edgar,sabin", "guest=strago:16", "level=strago:30", "hp=strago:900"], turn=0,
         steps=["ff6 trace 6", "ff6 page", "ff6 text", "ff6 touch command 1", "ff6 trace 30", "ff6 page", "ff6 header", "ff6 touch enemy 0", "wait 30", "ff6 action", "wait 400", "ff6 turn 1", "ff6 text", "ff6 touch command 0", "ff6 trace 30", "ff6 page", "ff6 text"],
         expect=[r'ff6 button: status -1 "\?\?\?\?\?"', r'command 0 "Fight"', r'command 1 "Possess"', r'command 3 "Item"', r"ff6 page: target", r'ff6 header: "Possess"', r"ff6 action: slot .. command 1C",
                 r'ff6 fighter: 0 "\?\?\?\?\?" hp 0/', r"ff6 text: as the game's own windows"],
         never=[r"ff6 text: DIFFERS", r'command 2 "', r'(?s)ff6 action.*ff6 button: enemy 0 "Brawler"'],
         note="A ghost from the Phantom Train in the first place. Its commands are Fight, Possess and Item. Tap Possess, then an enemy: the ghost and that enemy both vanish; the party's list has three names from then on."),
    dict(name="control-takes", about="Relm's Control when it takes: her commands become the monster's attacks",
         save=["party=relm,locke,edgar,sabin", "commands=relm:fight,control,magic,item", "level=relm:99"], fight=("0x04", "front"), turn=0,
         steps=["ff6 trace 6", "ff6 touch command 1", "ff6 trace 30", "ff6 page", "ff6 header", "ff6 touch enemy 0", "wait 400", "ff6 turn 0", "ff6 page", "ff6 text", "ff6 touch command 0", "ff6 trace 40", "ff6 page", "ff6 header", "ff6 text", "ff6 touch enemy", "wait 200", "ff6 text"],
         expect=[r"ff6 page: target", r'ff6 header: "Control"', r'ff6 header: "Battle"', r'ff6 button: command 0 "Battle"', r'ff6 button: command 1 "Special"', r"ff6 text: as the game's own windows", r"ff6 touch enemy : .*taken"],
         never=[r"ff6 text: DIFFERS", r'command \d "Control"\n(.*\n)*.*command 0 "Battle"\n(.*\n)*.*ff6 button: rowcmd'],
         note="Relm's turn. Tap Control, then the first Lobo: it takes. On her next turn her buttons are the Lobo's own attacks (Battle, Special) and there is no Row or Def.; tap Battle, then a target: the Lobo attacks it."),
    dict(name="leap-veldt", about="Gau's Leap on the Veldt (the battle's Veldt flag, $11E4 bit 1, set by the harness as the Veldt's battles set it)",
         save=["party=gau,locke,edgar,sabin"], turn=0, before=["ff6 atfight 0011E4 02"],
         steps=["ff6 trace 6", "ff6 page", "ff6 text", "ff6 touch command 1", "ff6 trace 40", "ff6 page", "ff6 header", "ff6 touch enemy", "wait 30", "ff6 action", "wait 900", "ff6 part"],
         expect=[r'command 1 "Leap"', r"ff6 text: as the game's own windows", r'ff6 header: "Leap"', r'party 0 "GAU" .*hand', r"ff6 action: slot .. command 11", r"ff6 part: field"],
         never=[r"ff6 text: DIFFERS"],
         note="Gau on the Veldt: his second command is Leap (off the Veldt the game leaves it out). Tap it: the hand is on Gau himself; any target confirms. He leaps away with the monsters and the battle ends."),
    dict(name="colosseum", about="the Colosseum's fight (formation $23F, the character $0208 and the monster $0206 as its event sets them): the character fights by himself",
         save=["party=sabin,locke,edgar,terra"], fight=("0x23F", "front"), before=["ff6 atfight 000208 05", "ff6 atfight 000206 20", "ff6 atfight 000207 00", "ff6 atfight 000205 E8"],
         wait=["wait 120"],
         steps=["ff6 trace 6", "ff6 episodes colosseum", "peek 7E3A97 1", "ff6 page", "ff6 text", "ff6 soak 1500 7", "ff6 part"],
         expect=[r"peek 7E3A97: FF", r"ff6 page: wait", r"ff6 text: as the game's own windows", r"ff6 soak: \d+ frames, \d+ taps \(0 taken, .* 0 failures"],
         never=[r"ff6 soak FAIL", r"ff6 text: DIFFERS", r"ff6 episode \d+: .*dialogue [1-9]"],
         note="The Colosseum: one character against one monster, and the game plays him (its Colosseum mode, $3A97). The bottom screen shows the waiting page the whole fight; no tap is taken; the party's list on the game screen has his line alone."),
    dict(name="guest-banon", about="Banon in the party (the game's own actor 14, his starting properties from the ROM): Fight, Health, Item; Health heals the whole party",
         save=["party=sabin,14,locke,edgar", "guest=14:14", "level=14:30", "hp=14:1500", "hp=sabin:1000/3415"], turn=1,
         steps=["ff6 trace 6", "ff6 page", "ff6 text", "ff6 touch command 1", "ff6 trace 40", "ff6 page", "ff6 header", "ff6 touch party 0", "wait 300", "ff6 action", "ff6 text"],
         expect=[r'ff6 button: status -1 "BANON"', r'command 0 "Fight"', r'command 1 "Health"', r'command 3 "Item"', r'ff6 header: "Health"', r"ff6 action: slot .. command 1A attack FF targets 0F 00", r"ff6 text: as the game's own windows"],
         never=[r"ff6 text: DIFFERS", r'command 2 "'],
         note="Banon's turn (second place). His commands are Fight, Health and Item, his portrait his own. Tap Health, then anyone: the party is healed."),
    dict(name="guest-leo", about="Leo in the party (actor 15): Fight, Shock, Item; Shock hits every enemy",
         save=["party=sabin,14,locke,edgar", "guest=14:15", "level=14:40", "hp=14:2500"], turn=1,
         steps=["ff6 trace 6", "ff6 page", "ff6 text", "ff6 touch command 1", "ff6 trace 40", "ff6 page", "ff6 header", "ff6 touch enemy", "wait 300", "ff6 action", "ff6 text"],
         expect=[r'ff6 button: status -1 "LEO"', r'command 1 "Shock"', r'ff6 header: "Shock"', r"ff6 action: slot .. command 1B", r"ff6 text: as the game's own windows"],
         never=[r"ff6 text: DIFFERS"],
         note="Leo's turn (second place): Fight, Shock, Item. Tap Shock, then an enemy: every enemy is hit."),
    dict(name="guest-moogle", about="one of the Narshe moogles in the party (Kupek, actor 18): Fight and Item alone",
         save=["party=sabin,cyan,locke,edgar", "guest=cyan:18", "level=cyan:20", "hp=cyan:800"], turn=1,
         steps=["ff6 trace 6", "ff6 page", "ff6 text", "ff6 touch command 0", "ff6 trace 40", "ff6 touch enemy", "wait 200", "ff6 action", "ff6 text"],
         expect=[r'ff6 button: status -1 "KUPEK"', r'command 0 "Fight"', r'command 3 "Item"', r"ff6 action: slot .. command 00", r"ff6 text: as the game's own windows"],
         never=[r"ff6 text: DIFFERS", r'command [12] "'],
         note="Kupek's turn (second place): a moogle with Fight and Item only, Mog's portrait. Tap Fight, then an enemy."),
    dict(name="window-style", about="a window style and a font colour other than the defaults (Config: window 5, a yellow font)",
         save=["party=terra,locke,edgar,sabin", "config=window=5", "font=F8D060"], turn=0,
         steps=["ff6 trace 6", "peek 7E1D4E 1", "peek 7E1D55 2", "ff6 page", "ff6 text", "ff6 episodes window-style", "ff6 touch command 0", "ff6 trace 30", "ff6 touch enemy", "wait 300", "ff6 page", "ff6 text",
                "ff6 touch command 2", "ff6 trace 40", "ff6 page", "ff6 text"],
         expect=[r"peek 7E1D4E: .4", r"peek 7E1D55: 5F 33", r"ff6 page: commands; the game screen's windows covered", r"ff6 page: list; the game screen's windows covered", r"ff6 text: as the game's own windows"],
         never=[r"ff6 text: DIFFERS", r"ff6 episode \d+:", r"windows shown"],
         note="The player's Config: the fifth window pattern and a yellow font. The pages and the party's list on the game screen are drawn in them; the list still covers the game's windows through a turn (it is told by the letters' shapes, not their colour)."),
    dict(name="status-charm-condemned", about="statuses the game puts on in battle: Condemned (named on the pages as the game's status window names it) and Charm (no turn while charmed)",
         state="case-commands-window", save=[], turn=0,
         steps=["ff6 trace 6", "ff6 status 1 condemned", "ff6 status 2 charm", "ff6 touch def", "ff6 turn 1", "ff6 page", "ff6 touch def", "ff6 trace 400", "ff6 touch def", "ff6 trace 400", "ff6 touch def", "ff6 trace 400",
                "ff6 soak 600 11"],
         expect=[r'ff6 fighter: 1 "LOCKE" .* status 15', r"\| page commands slot 3", r"\| page commands slot 0", r"ff6 soak: \d+ frames, .* 0 failures"],
         never=[r"ff6 soak FAIL", r"\| page commands slot 2"],
         note="Locke is condemned (the game counts down over his head) and Edgar charmed by an enemy. Edgar never gets a turn while charmed: his name never turns yellow and the commands never show for him. The others' turns come as usual."),
    # battle input and edge cases (the owner's second list of Dec 9, 2026; each lead checked against the disassembly)
    dict(name="switch-xy", about="X and Y in the command list: the next and the previous character who is ready (btlgfx/cursor.asm, the command select's own check); the page follows each switch",
         state="case-commands-window", save=[], turn=0,
         steps=["ff6 trace 400", "ff6 episodes switch", "ff6 page", "ff6 trace 3 X", "ff6 trace 60", "ff6 page", "ff6 text", "ff6 trace 3 X", "ff6 trace 60", "ff6 page", "ff6 text",
                "ff6 trace 3 Y", "ff6 trace 60", "ff6 page", "ff6 text", "ff6 touch command 0", "ff6 trace 30", "ff6 touch enemy", "wait 30", "ff6 action"],
         expect=[r'(?s)status -1 "TERRA".*status -1 "EDGAR".*status -1 "LOCKE".*status -1 "EDGAR"', r"ff6 action: slot .. command 00 attack .. targets 00 0[12]"],
         never=[r"ff6 text: DIFFERS", r"\| page (none|game)"],
         note="Wait at Terra's commands till the others' gauges are full. Press X: Edgar's commands (the next one ready). X again: Locke's. Y: back to Edgar's. Each time the window at the top names whose turn it is and the page never blanks. Tap Fight and an enemy: Edgar attacks."),
    dict(name="other-side", about="a target on the other side: Cure and Fenix Down on an undead monster, Fight on a sleeping ally (a tap moves the game's own cursor across)",
         save=["party=terra,locke,edgar,sabin", "items=0xF0:5,0xE8:5"], fight=("0x42", "front"), turn=0,
         steps=["ff6 trace 6", "ff6 touch command 2", "ff6 trace 30", "ff6 touch row 0", "ff6 trace 40", "ff6 page", "ff6 header", "ff6 touch enemy 2", "wait 30", "ff6 action", "ff6 text",
                "ff6 status 2 sleep", "wait 300", "ff6 turn 1", "ff6 touch command 0", "ff6 trace 30", "ff6 page", "ff6 touch party 2", "wait 30", "ff6 action", "ff6 text",
                "wait 300", "ff6 turn 3", "ff6 touch command 3", "ff6 trace 40", "ff6 page", "ff6 touch row 0", "ff6 trace 40", "ff6 page", "ff6 header", "ff6 touch enemy 3", "wait 30", "ff6 action", "ff6 text"],
         expect=[r"ff6 action: slot .. command 02 attack 2D targets 00 04", r"ff6 action: slot .. command 00 attack .. targets 04 00", r"ff6 action: slot .. command 01 attack F0 targets 00 08", r'"EDGAR" hp \d+/3270 [^\n]* status 8'],
         never=[r"ff6 text: DIFFERS"],
         note="Three Ghosts (undead). Terra: Magic, Cure, then tap the first Ghost: the hand crosses to it and the cure hurts it. Locke: Fight, then tap Edgar (asleep): Locke hits him and he wakes. Sabin: Item, Fenix Down, the second Ghost: it falls."),
    dict(name="pause", about="START pauses the battle (the game freezes and draws no word for it): the page and the party's list stay as they were",
         state="case-commands-window", save=[], turn=0,
         steps=["ff6 trace 6", "ff6 episodes pause", "ff6 page", "ff6 text", "ff6 trace 3 START", "ff6 trace 300", "ff6 page", "ff6 text", "ff6 trace 3 START", "ff6 trace 300", "ff6 page", "ff6 text"],
         expect=[r"ff6 page: commands", r'(?s)"LOCKE" hp 1802/1802.*"LOCKE" hp 1802/1802.*"LOCKE" hp 1[0-7]\d\d/1802'],
         never=[r"ff6 text: DIFFERS", r"\| page (none|game)", r"ff6 episode \d+:"],
         note="Terra's turn. Press START: everything stops (the gauges too), no window changes, the party's list stays over the game's windows and the page stays Terra's. START again: the battle goes on."),
    dict(name="run-lr", about="L and R held: the party runs (the pad only; nothing on the page takes L and R away while both are held)",
         state="case-commands-window", save=[], turn=0,
         steps=["ff6 trace 6", "ff6 episodes run", "ff6 touch command 2", "ff6 trace 30", "ff6 touch row 0", "ff6 trace 40", "ff6 page", "ff6 trace 60 L+R", "ff6 page", "ff6 touch back", "ff6 trace 30", "ff6 touch back", "ff6 trace 30", "ff6 page",
                "ff6 trace 900 L+R", "ff6 part"],
         expect=[r"ff6 part: field", r'(?s)ff6 page: target.*ff6 page: target.*ff6 page: commands'],
         never=[r"ff6 text: DIFFERS", r'party 1 "LOCKE" [^\n]*hand'],
         note="Terra's turn, Cure's target page open. Hold L and R together: the All button doesn't change (it takes L or R alone) and nothing is chosen. Back twice, then hold L and R: the party turns and runs and the battle ends."),
    dict(name="quick", about="Quick: the caster's next two turns come with nothing between them",
         save=["party=terra,locke,edgar,sabin", "spells=terra:43", "mp=terra:999"], turn=0,
         steps=["ff6 trace 6", "ff6 touch command 2", "ff6 trace 30"] + ["ff6 touch down", "ff6 trace 10"] * 5 + ["ff6 page", "ff6 touch row 52", "ff6 trace 40", "ff6 page", "ff6 header", "ff6 touch party 0", "ff6 episodes quick", "wait 120", "ff6 turn 0", "ff6 page", "ff6 text", "ff6 touch def", "ff6 trace 100", "ff6 page", "ff6 text"],
         expect=[r"ff6 page: target", r'ff6 header: "\*Quick"',
                 r"(?s)ff6 page: commands;[^\n]* slot 0\n.*ff6 touch def[^\n]*\n(ff6 trace: [^\n]* slot 0 \| page (commands|wait) slot 0\n)+ff6 page: commands;[^\n]* slot 0\n"],
         never=[r"ff6 text: DIFFERS", r"ff6 episode \d+:"],
         note="Terra: Magic, Quick (page down to it: the list keeps a place for every spell someone in the party knows), then any target (it's on herself). After the spell she gets a turn at once, and another right after it, before anyone else."),
    dict(name="palidor", about="Palidor: the whole party leaves the screen and comes down later; nobody gets a turn meanwhile",
         save=["party=terra,locke,edgar,sabin", "espers=all", "esper=terra:9", "mp=terra:999"], turn=0,
         steps=["ff6 trace 6", "ff6 touch command 2", "ff6 trace 30", "ff6 page", "ff6 touch esper", "ff6 trace 40", "ff6 page", "ff6 touch enemy", "ff6 episodes palidor", "ff6 trace 700", "ff6 page", "ff6 text", "ff6 trace 600", "ff6 page", "ff6 text"],
         expect=[r'row 255 "Palidor"', r'ff6 page: wait;[^\n]*\n(ff6 fighter: \d "[A-Z]+" [^\n]* status 26\n){4}ff6 text: as the game\'s own windows',
                 r"(?s)\| page wait slot \d\n(ff6 trace: [^\n]*\| page wait slot \d\n){500,}", r"ff6 page: commands;"],
         never=[r"ff6 text: DIFFERS", r"ff6 episode \d+:"],
         note="Terra: Magic, Palidor at the top of the list. The four jump off the screen; their names stay in the party's list and nobody's commands come up until they land on the enemies."),
    dict(name="all-only", about="spells that are always on everyone (their targeting bytes in the ROM: Quake, W Wind, Merton on both sides; Quartr, Meteor, Ultima on the enemies): no All button, any target confirms. This one: Ultima",
         save=["party=terra,locke,edgar,sabin", "spells=terra:17,19,20,21,22,23", "mp=terra:999"], turn=0,
         steps=["ff6 trace 6", "ff6 touch command 2", "ff6 trace 30"] + ["ff6 touch down", "ff6 trace 10"] * 3 + ["ff6 page", "ff6 touch row 29", "ff6 trace 40", "ff6 page", "ff6 header", "ff6 text", "ff6 touch party 3", "wait 30", "ff6 action"],
         expect=[r'ff6 header: "\*Ultima"', r'enemy 0 "Brawler" [^\n]*hand\n[^\n]*enemy 1 "Brawler" [^\n]*hand\n[^\n]*party 0 "TERRA" at [^\n]*56\n', r"ff6 action: slot .. command 02 attack 14 targets 00 03", r"ff6 text: as the game's own windows"],
         never=[r"ff6 text: DIFFERS", r"ff6 button: all"],
         note="Terra: Magic, page down three times, Ultima: the hand on both enemies, no All button. A tap on any target (even one of the party) casts it on the enemies."),
    dict(name="all-only-quake", about="always on everyone: Quake (the enemies and the party)",
         state="case-all-only", save=[], turn=0,
         steps=["ff6 trace 6", "ff6 touch command 2", "ff6 trace 30"] + ["ff6 touch down", "ff6 trace 10"] * 3 + ["ff6 touch row 30", "ff6 trace 40", "ff6 page", "ff6 header", "ff6 text", "ff6 touch enemy", "wait 30", "ff6 action"],
         expect=[r'ff6 header: "\*Quake"', r'enemy 0 "Brawler" [^\n]*hand\n[^\n]*enemy 1 "Brawler" [^\n]*hand\n[^\n]*party 0 "TERRA" [^\n]*hand\n[^\n]*party 1 "LOCKE" [^\n]*hand\n[^\n]*party 2 "EDGAR" [^\n]*hand\n[^\n]*party 3 "SABIN" [^\n]*hand', r"ff6 action: slot .. command 02 attack 15 targets 0F 03", r"ff6 text: as the game's own windows"],
         never=[r"ff6 text: DIFFERS", r"ff6 button: all"],
         note="Terra: Magic, page down three times, Quake: the hand on everyone, the party too, no All button; a tap on any target casts it."),
    dict(name="all-only-merton", about="always on everyone: Merton (the enemies and the party)",
         state="case-all-only", save=[], turn=0,
         steps=["ff6 trace 6", "ff6 touch command 2", "ff6 trace 30"] + ["ff6 touch down", "ff6 trace 10"] * 3 + ["ff6 touch row 32", "ff6 trace 40", "ff6 page", "ff6 header", "ff6 text", "ff6 touch enemy", "wait 30", "ff6 action"],
         expect=[r'ff6 header: "\*Merton"', r'enemy 0 "Brawler" [^\n]*hand\n[^\n]*enemy 1 "Brawler" [^\n]*hand\n[^\n]*party 0 "TERRA" [^\n]*hand\n[^\n]*party 1 "LOCKE" [^\n]*hand\n[^\n]*party 2 "EDGAR" [^\n]*hand\n[^\n]*party 3 "SABIN" [^\n]*hand', r"ff6 action: slot .. command 02 attack 17 targets 0F 03", r"ff6 text: as the game's own windows"],
         never=[r"ff6 text: DIFFERS", r"ff6 button: all"],
         note="Terra: Magic, page down three times, Merton: the hand on everyone, the party too, no All button; a tap on any target casts it."),
    dict(name="all-only-meteor", about="always on everyone: Meteor (the enemies)",
         state="case-all-only", save=[], turn=0,
         steps=["ff6 trace 6", "ff6 touch command 2", "ff6 trace 30"] + ["ff6 touch down", "ff6 trace 10"] * 3 + ["ff6 touch row 28", "ff6 trace 40", "ff6 page", "ff6 header", "ff6 text", "ff6 touch enemy", "wait 30", "ff6 action"],
         expect=[r'ff6 header: "\*Meteor"', r'enemy 0 "Brawler" [^\n]*hand\n[^\n]*enemy 1 "Brawler" [^\n]*hand\n[^\n]*party 0 "TERRA" at [^\n]*56\n', r"ff6 action: slot .. command 02 attack 13 targets 00 03", r"ff6 text: as the game's own windows"],
         never=[r"ff6 text: DIFFERS", r"ff6 button: all"],
         note="Terra: Magic, page down three times, Meteor: the hand on both enemies, no All button; a tap on any target casts it."),
    dict(name="all-only-quartr", about="always on everyone: Quartr (the enemies)",
         state="case-all-only", save=[], turn=0,
         steps=["ff6 trace 6", "ff6 touch command 2", "ff6 trace 30"] + ["ff6 touch down", "ff6 trace 10"] * 3 + ["ff6 touch row 26", "ff6 trace 40", "ff6 page", "ff6 header", "ff6 text", "ff6 touch enemy", "wait 30", "ff6 action"],
         expect=[r'ff6 header: "\*Quartr"', r'enemy 0 "Brawler" [^\n]*hand\n[^\n]*enemy 1 "Brawler" [^\n]*hand\n[^\n]*party 0 "TERRA" at [^\n]*56\n', r"ff6 action: slot .. command 02 attack 11 targets 00 03", r"ff6 text: as the game's own windows"],
         never=[r"ff6 text: DIFFERS", r"ff6 button: all"],
         note="Terra: Magic, page down three times, Quartr: the hand on both enemies, no All button; a tap on any target casts it."),
    dict(name="all-only-wwind", about="always on everyone: W Wind (the enemies and the party)",
         state="case-all-only", save=[], turn=0,
         steps=["ff6 trace 6", "ff6 touch command 2", "ff6 trace 30"] + ["ff6 touch down", "ff6 trace 10"] * 3 + ["ff6 touch row 31", "ff6 trace 40", "ff6 page", "ff6 header", "ff6 text", "ff6 touch enemy", "wait 30", "ff6 action"],
         expect=[r'ff6 header: "\*W Wind"', r'enemy 0 "Brawler" [^\n]*hand\n[^\n]*enemy 1 "Brawler" [^\n]*hand\n[^\n]*party 0 "TERRA" [^\n]*hand\n[^\n]*party 1 "LOCKE" [^\n]*hand\n[^\n]*party 2 "EDGAR" [^\n]*hand\n[^\n]*party 3 "SABIN" [^\n]*hand', r"ff6 action: slot .. command 02 attack 16 targets 0F 03", r"ff6 text: as the game's own windows"],
         never=[r"ff6 text: DIFFERS", r"ff6 button: all"],
         note="Terra: Magic, page down three times, W Wind: the hand on everyone, the party too, no All button; a tap on any target casts it."),

    dict(name="blitz-wrong", about="Sabin's Blitz: a wrong code on the pad",
         save=["party=sabin,locke,edgar,terra", "blitzes=all"], turn=0,
         steps=["ff6 touch command 1", "ff6 trace 30", "ff6 page", "tap UP", "tap UP", "tap A", "wait 200", "ff6 action", "ff6 turn 0", "ff6 touch command 1", "ff6 trace 30", "ff6 touch row 0", "wait 30",
                "ff6 action"],
         expect=[r"ff6 page: blitz", r'row 0 "Pummel"', r'row 7 "Bum Rush"', r"ff6 action: slot .. command 0A attack FF", r"ff6 action: slot .. command 0A attack 00"],
         note="Sabin's turn. Tap Blitz: eight Blitzes, each with its button code. On the pad press Up, Up, A (no Blitz's code): he stumbles and nothing happens. Next turn tap Pummel: the page presses its code for you and he does it."),
    dict(name="imp", about="Imp status: only Fight, Magic and Item can be chosen",
         save=["party=edgar,locke,terra,sabin", "status=edgar:imp"], turn=0,
         steps=["ff6 page", "ff6 touch command 1", "wait 30", "ff6 page"],
         expect=[r'command 1 "Tools".* grey', r"ff6 page: commands", r'fighter: 0 "EDGAR" .* portrait 15 '],
         never=[r"ff6 page: list"],
         note="Edgar is an imp (a small green creature). His Tools command is grey; tapping it does nothing."),
    dict(name="magitek", about="Magitek armour: Terra's eight attacks, the others' four",
         save=["party=terra,locke,edgar,sabin", "status=terra:magitek", "status=locke:magitek", "status=edgar:magitek", "status=sabin:magitek"], turn=0,
         steps=["ff6 page", "ff6 touch command 0", "ff6 trace 30", "ff6 page", "ff6 touch back", "ff6 trace 30", "ff6 turn 1", "ff6 touch command 0", "ff6 trace 30", "ff6 page"],
         expect=[r'command 0 "MagiTek"', r'row 3 "Bio Blast"', r'row 7 "TekMissile"', r'slot 1\n(?:ff6 button: row [0-9] .*\n)*ff6 button: row 4 "Heal Force"'],
         never=[r'(?s)slot 1\n.*"Bio Blast"'],
         note="Everyone rides Magitek armour. Terra's MagiTek list has eight attacks; Locke's (next turn) has four, with gaps where Terra's others are."),
    dict(name="tap-dialogue", about="a boss speaking (Whelk): a tap anywhere below is A, the speech goes on to its end",
         state="case-dialogue", save=[], turn=0,
         steps=["ff6 trace 6", "peek 7E64D5 1", "ff6 touch xy 300 20", "wait 70", "ff6 touch xy 300 20", "wait 70", "ff6 touch xy 300 20", "wait 70", "ff6 touch xy 300 20", "wait 70", "ff6 touch xy 300 20", "wait 70", "ff6 touch xy 300 20", "wait 70", "ff6 touch xy 300 20", "wait 70", "ff6 touch xy 300 20", "wait 70", "ff6 touch xy 300 20", "wait 70", "ff6 touch xy 300 20", "wait 70", "ff6 touch xy 300 20", "wait 70", "ff6 touch xy 300 20", "wait 70", "ff6 touch xy 300 20", "wait 70", "ff6 touch xy 300 20", "wait 70", "peek 7E64D5 1", "ff6 page"],
         expect=[r"peek 7E64D5: 01", r"hit key -1, taken", r"peek 7E64D5: 00", r"ff6 page: commands"],
         note="The boss that talks first. Tap anywhere on the bottom screen instead of pressing A: each tap shows the next box of the speech; when the talking is over a turn starts."),
    dict(name="tap-battle-end", about="the lines at a battle's end (the game waits for a button on each): a tap is A",
         state="case-commands-window", save=[], turn=0,
         steps=["ff6 trace 6", "ff6 monhp 1", "ff6 touch command 0", "ff6 trace 40", "ff6 touch enemy", "wait 260", "ff6 touch command 0", "ff6 trace 40", "ff6 touch enemy", "wait 1160", "ff6 part",
                "ff6 touch xy 300 20", "wait 100", "ff6 touch xy 300 20", "wait 100", "ff6 touch xy 300 20", "wait 100", "ff6 touch xy 300 20", "wait 400", "ff6 part"],
         expect=[r"ff6 part: battle\n(.*\n)*.*hit key -1, taken.*\n(.*\n)*.*ff6 part: field"],
         note="Both enemies beaten (the harness lowers their HP). The game shows what was won and waits; twenty seconds on it is still waiting. Tap the bottom screen: the lines go on and the battle ends, as with A."),
    dict(name="hold-arrow", about="a finger held on a list's page arrow (Rage's 26 pages): the pages go on, and stop at the last",
         state="case-rage-all", save=[], turn=0,
         steps=["ff6 trace 6", "ff6 touch command 0", "ff6 trace 30", "ff6 hold down 20", "ff6 hold down 120", "ff6 hold up 60", "ff6 hold down 400", "ff6 page"],
         expect=[r"ff6 hold down 20: the list's top line 0 to 5, 0 pages turned", r"ff6 hold down 120: the list's top line 5 to 75, 13 pages turned", r"ff6 hold up 60: the list's top line 75 to 45, 5 pages",
                 r"ff6 hold down 400: the list's top line 45 to 123,", r'ff6 button: up -1'],
         never=[r'ff6 button: down -1'],
         note="Gau's Rage list. Tap the down arrow: one page. Hold it: after a moment the pages run on, about seven a second, and stop at the last (26/26, the arrow gone). The up arrow the same."),
    dict(name="dance", about="Mog's Dance, all eight",
         save=["party=mog,locke,edgar,sabin", "dances=all"], turn=0,
         steps=["ff6 touch command 1", "ff6 trace 30", "ff6 page"],
         expect=[r"ff6 page: list", r'row 0 "Wind Song"', r'row 7 "Snowman Jazz"'],
         note="Mog's turn. Tap Dance: eight dances, two across."),
    dict(name="rage-all", about="Gau's Rage with every monster (the list's last page)",
         save=["party=gau,locke,edgar,sabin", "rages=all"], turn=0,
         steps=["ff6 touch command 0", "ff6 trace 30", "ff6 page", "ff6 trace 600 DOWN", "ff6 trace 20", "ff6 page", "ff6 list"],
         expect=[r"ff6 page: list", r'row 0 "Guard"', r"255 rows"],
         note="Gau's turn. Tap Rage: a long list of monster names, two across. Hold Down: it scrolls to the end and stops; the page counter reaches its last page."),
    dict(name="lore-all", about="Strago's Lore, all 24",
         save=["party=strago,locke,edgar,sabin", "lores=all"], turn=0,
         steps=["ff6 touch command 1", "ff6 trace 30", "ff6 page", "ff6 list"],
         expect=[r"ff6 page: list", r'row 0 "Condemned"', r"24 rows"],
         note="Strago's turn. Tap Lore: one column of 24 spells with their MP cost."),
    dict(name="roulette", about="a roulette target (the Lore Roulette, the only one in the ROM: the game's cursor goes round by itself, A stops it)",
         state="case-lore-all", save=[], turn=0,
         steps=["ff6 trace 6", "ff6 touch command 1", "ff6 trace 30", "ff6 touch row 1", "ff6 trace 40", "ff6 page", "peek 7E7A84 1", "ff6 touch enemy 0", "peek 7E62B1 1", "until 7E7BCA:00 max=1200", "wait 30", "ff6 action"],
         expect=[r'ff6 page: target', r"peek 7E7A84: C0", r"ff6 touch enemy 0: .*taken", r"peek 7E62B1: 0[1-9A-F]", r"ff6 action: slot .. command 0C attack 01"],
         note="Strago's turn. Tap Lore, then Roulette: the game's hand jumps from target to target by itself. A tap on any target stops it where it is (as A does): the game picks, not the finger."),
    dict(name="throw", about="Shadow's Throw",
         save=["party=shadow,locke,edgar,sabin"], turn=0,
         steps=["ff6 touch command 1", "ff6 trace 30", "ff6 page"],
         expect=[r"ff6 page: list"],
         note="Shadow's turn. Tap Throw: the weapons that can be thrown, one column, with how many."),
    dict(name="tools", about="Edgar's Tools",
         save=["party=edgar,locke,terra,sabin"], turn=0,
         steps=["ff6 touch command 1", "ff6 trace 30", "ff6 page"],
         expect=[r"ff6 page: list"],
         note="Edgar's turn. Tap Tools: his tools, two across."),
    dict(name="slot", about="Setzer's Slot (the game's own reels)",
         save=["party=setzer,locke,edgar,sabin"], turn=0,
         steps=["ff6 touch command 1", "ff6 trace 90", "ff6 page", "ff6 touch xy 100 100", "wait 60", "ff6 touch xy 100 100", "wait 60", "ff6 touch xy 100 100", "wait 60",
                "ff6 touch xy 100 100", "wait 120", "ff6 action"],
         expect=[r"ff6 page: the game's own windows", r"ff6 action: slot .. command 0F"],
         note="Setzer's turn. Tap Slot: the game's own three reels appear below. Tap anywhere four times: the reels start, then stop one by one, and an attack happens."),
    dict(name="sketch-control", about="Relm's Sketch and Control (Fake Mustache)",
         save=["party=relm,locke,edgar,sabin", "commands=relm:fight,control,magic,item"], turn=0,
         steps=["ff6 page", "ff6 touch command 1", "ff6 trace 30", "ff6 page"],
         expect=[r'command 1 "Control"', r"ff6 page: target"],
         note="Relm's turn. Tap Control: the enemies to choose from."),
    dict(name="xmagic", about="X-Magic: two spells, the Magic list twice",
         save=["party=terra,locke,edgar,sabin", "commands=terra:fight,xmagic,magic,item", "spells=terra:all"], turn=0,
         steps=["ff6 touch command 1", "ff6 trace 30", "ff6 page", "ff6 touch row 0", "ff6 trace 40", "ff6 touch enemy", "ff6 trace 60", "ff6 page", "ff6 touch row 1",
                "ff6 trace 40", "ff6 touch enemy", "ff6 trace 20", "ff6 action"],
         expect=[r"ff6 page: list.*\n(?:.*\n)*ff6 page: list", r"ff6 action: slot .. command 17 attack 2D targets 00 .. second 2E"],
         never=[r'row 255 '],
         note="Terra's turn. Tap X-Magic, a spell, an enemy: the spell list comes back for a second spell; choose it and an enemy, and she casts both."),
    dict(name="summon", about="the esper in the Magic list (Summon)",
         save=["party=terra,locke,edgar,sabin", "espers=all", "esper=terra:0", "spells=terra:all"], turn=0,
         steps=["ff6 touch command 2", "ff6 trace 30", "ff6 page", "ff6 touch esper", "ff6 trace 40", "ff6 page"],
         expect=[r'row 255 "Ramuh"', r"ff6 page: target"],
         note="Terra's turn. Tap Magic: Ramuh on a line of its own above the spells. Tap Ramuh: choose the enemies; the esper appears."),
    dict(name="jump", about="Jump (Dragoon Boots)",
         save=["party=edgar,locke,terra,sabin", "commands=edgar:jump,tools,magic,item"], turn=0,
         steps=["ff6 page", "ff6 touch command 0", "ff6 trace 30", "ff6 page"],
         expect=[r'command 0 "Jump"', r"ff6 page: target"],
         note="Edgar's turn. Tap Jump, then an enemy: he leaps off the screen and lands on it later."),
    dict(name="steal-runic", about="Steal (Locke), Runic (Celes)",
         save=["party=locke,celes,edgar,sabin"], turn=0,
         steps=["ff6 page", "ff6 touch command 1", "ff6 trace 30", "ff6 page", "ff6 touch back", "ff6 trace 30", "ff6 turn 1", "ff6 page"],
         expect=[r'command 1 "Steal"', r"ff6 page: target", r'command 1 "Runic"'],
         note="Locke's turn: Steal, then an enemy. Celes's: Runic (no target: she raises her sword)."),
    dict(name="capture", about="Capture: Locke's Steal with the Thief Glove on (the relic changes the command, as the game does at the battle's start)",
         save=["party=locke,celes,edgar,sabin", "relics=locke:0xCF,0xFF"], turn=0,
         steps=["ff6 trace 6", "ff6 page", "ff6 text", "ff6 touch command 1", "ff6 trace 30", "ff6 page", "ff6 header", "ff6 text", "ff6 touch enemy", "wait 30", "ff6 action"],
         expect=[r'command 1 "Capture"', r"ff6 page: target", r'ff6 header: "Capture"', r"ff6 action: slot .. command 06 attack .. targets 00 01", r"ff6 text: as the game's own windows"],
         never=[r"ff6 text: DIFFERS", r'command 1 "Steal"', r"ff6 button: all"],
         note="Locke wears the Thief Glove: his second command reads Capture, not Steal. Tap it, then an enemy: he attacks and tries to steal at once."),
    dict(name="gp-rain", about="GP Rain: Setzer's Slot with the Coin Toss on",
         save=["party=setzer,locke,edgar,sabin", "relics=setzer:0xD6,0xFF", "gp=50000"], turn=0,
         steps=["ff6 trace 6", "peek 7E1860 3", "ff6 page", "ff6 text", "ff6 touch command 1", "ff6 trace 30", "ff6 page", "ff6 header", "ff6 text", "ff6 touch enemy", "wait 30", "ff6 action", "wait 300", "peek 7E1860 3"],
         expect=[r'command 1 "GP Rain"', r"ff6 page: target", r'ff6 header: "GP Rain"', r'enemy 0 "Brawler" [^\n]*hand\n[^\n]*enemy 1 "Brawler" [^\n]*hand',
                 r"ff6 action: slot .. command 18 attack .. targets 00 03", r"(?s)peek 7E1860: 50 C3 00.*peek 7E1860: (?!50 C3 00)", r"ff6 text: as the game's own windows"],
         never=[r"ff6 text: DIFFERS", r'command 1 "Slot"', r"ff6 button: all"],
         note="Setzer wears the Coin Toss: his second command reads GP Rain, not Slot. Tap it: the hand is on every enemy and there is no All (it is always on all of them). Tap any target: he throws coins at them and the party's Gp goes down."),
    dict(name="umaro", about="Umaro: never controlled, no menu of his own",
         save=["party=umaro,locke,edgar,sabin"], turn=1,
         steps=["ff6 page", "ff6 trace 600", "ff6 page"],
         expect=[r'ff6 fighter: 0 "UMARO"'],
         never=[r'fighter: 0 "UMARO".* turn'],
         note="Umaro (a white yeti) attacks by himself. His name is in the party list; it never turns yellow and no commands appear for him."),
    dict(name="berserk-muddled", about="Berserk and Muddled: no turn of their own",
         save=["party=terra,locke,edgar,sabin"], turn=2, setup=["ff6 status 0 berserk", "ff6 status 1 muddled"],
         steps=["ff6 page", "ff6 trace 900", "ff6 page"],
         never=[r'fighter: 0 "TERRA".* turn', r'fighter: 1 "LOCKE".* turn'],
         note="Terra is berserk and Locke confused: they act by themselves. Only Edgar and Sabin get commands."),
    dict(name="stop-sleep-petrify", about="Stop, Sleep, Petrify: no turn",
         save=["party=terra,locke,edgar,sabin", "status=edgar:petrify"], turn=3, setup=["ff6 status 0 stop", "ff6 status 1 sleep"],
         steps=["ff6 page", "ff6 trace 600", "ff6 page"],
         never=[r'fighter: 0 "TERRA".* turn', r'fighter: 1 "LOCKE".* turn', r'fighter: 2 "EDGAR".* turn'],
         note="Terra is stopped, Locke asleep, Edgar turned to stone: only Sabin gets commands."),
    dict(name="zombie-wound", about="Zombie and Wound (dead): no turn; a dead character can be chosen for Fenix Down",
         save=["party=terra,locke,edgar,sabin", "status=locke:wound", "hp=locke:0/900", "status=edgar:zombie", "items=0xF0:5,0xE8:9"], turn=0,
         steps=["ff6 page", "ff6 touch command 3", "ff6 trace 30", "ff6 page", "ff6 touch row 0", "ff6 trace 40", "ff6 page", "ff6 touch party 1", "ff6 trace 40", "ff6 action"],
         expect=[r'row 0 "Fenix Down"', r"ff6 page: target", r'party 1 "LOCKE"', r"ff6 action: slot .. command 01 attack F0 targets 02 00"],
         note="Locke is dead and Edgar a zombie. Terra's turn: tap Item, Fenix Down, then Locke: he gets up."),
    dict(name="items-full", about="a full Item list (255 kinds): the last page, past the end",
         save=["party=terra,locke,edgar,sabin", "items=all"], turn=0,
         steps=["ff6 touch command 3", "ff6 trace 30", "ff6 page", "ff6 list", "ff6 trace 900 DOWN", "ff6 trace 30", "ff6 page"],
         expect=[r"ff6 list: menu 0A, 255 rows", r"ff6 page: list"],
         note="Terra's turn. Tap Item: a very long list. Hold Down for a while: it scrolls to its last line and stops."),
    dict(name="item-list-end", about="the Item list's end on the D-pad: Down held stops on the last place that holds an item, not in the game's empty rows after it",
         state="case-commands-window", save=[], turn=0,
         steps=["ff6 trace 6", "ff6 touch command 3", "ff6 trace 30", "ff6 trace 900 DOWN", "ff6 trace 30", "ff6 list", "ff6 page", "ff6 trace 60 UP", "ff6 trace 20", "ff6 list"],
         expect=[r"ff6 list: menu 0A, 64 rows, 68 places, 1 across, 68 lines, esper no, cursor 67 line 67", r"ff6 page: list", r"cursor [0-5][0-9] line"],
         never=[r"255 lines", r"ff6 button: down -1"],
         note="Tap Item and hold Down on the D-pad: the list scrolls to its last item (page 14 of 14) and stops there, as the arrows on the screen do. Up goes back."),
    dict(name="item-held", about="an item picked up with the pad's A (to move it): the game's second hand stays on it",
         save=["party=terra,locke,edgar,sabin", "items=0xE8:9,0xE9:5,0xEA:3,0xF0:2"], turn=0,
         steps=["ff6 touch command 3", "ff6 trace 30", "tap A", "wait 6", "tap DOWN", "tap DOWN", "ff6 page", "tap A", "wait 20", "ff6 page", "ff6 list"],
         expect=[r'row 0 "Tonic" .* hand\n.*row 1 .*\n.*row 2 "X-Potion" .* hand', r"ff6 list: .* 0:EA\(3\) 1:E9\(5\) 2:E8\(9\)"],
         note="Terra's turn. Tap Item. On the pad press A on Tonic: a hand stays on it. Move down twice: a second hand is on X-Potion. Press A: the two change places."),
    dict(name="items-empty", about="an empty Item list",
         save=["party=terra,locke,edgar,sabin", "items=none"], turn=0,
         steps=["ff6 touch command 3", "ff6 trace 30", "ff6 page", "ff6 touch back", "ff6 trace 30", "ff6 page"],
         expect=[r"ff6 page: list", r"ff6 page: commands"],
         never=[r'ff6 button: row '],
         note="No items. Terra's turn: tap Item: an empty list, the hand on its first line. Back returns to the commands."),
    dict(name="magic-none", about="Magic with no spell and no esper",
         save=["party=terra,locke,edgar,sabin", "spells=none", "esper=terra:-"], turn=0,
         steps=["ff6 page", "ff6 touch command 2", "ff6 trace 30", "ff6 page"],
         expect=[r"ff6 page: (list|commands)"],
         never=[r'ff6 button: row '],
         note="Terra knows no spell. Her Magic list is empty (or Magic is grey)."),
    dict(name="mp-short", about="too little MP: spells and the esper greyed",
         save=["party=terra,locke,edgar,sabin", "spells=terra:all", "espers=all", "esper=terra:0", "mp=terra:3/300"], turn=0,
         steps=["ff6 touch command 2", "ff6 trace 30", "ff6 page", "ff6 touch esper", "wait 30", "ff6 page"],
         expect=[r'row 255 "Ramuh".* grey', r"ff6 page: list"],
         never=[r"ff6 page: target"],
         note="Terra has 3 MP. In Magic, Ramuh and most spells are grey; tapping a grey one does nothing."),
    dict(name="limits", about="9999 HP, 999 MP, six-letter names",
         save=["party=terra,locke,edgar,sabin", "hp=terra:9999/9999", "mp=terra:999/999", "name=terra:WWWWWW", "hp=locke:1/9999", "name=locke:Mmmmmm"], turn=0,
         steps=["ff6 page"],
         expect=[r'fighter: 0 "WWWWWW" hp 9999/9999 mp 999/999', r'fighter: 1 "Mmmmmm" hp 1/9999'],
         note="Terra is named WWWWWW with 9999 HP and 999 MP: the numbers don't touch the HP and MP labels or each other."),
    dict(name="header", about="what's being done, on the target page (after someone chose something else)",
         save=["party=terra,locke,edgar,sabin"], turn=0,
         steps=["ff6 touch def", "until 7E7BCB:01", "until 7E7BCB:00 7E7BC2:05", "ff6 touch command 0", "ff6 trace 20", "ff6 page", "ff6 header"],
         expect=[r"ff6 page: target", r'ff6 header: "Fight"'],
         note="Terra's turn. Tap Def. (she defends). On the next character's turn tap Fight: the window top right reads Fight and the enemy the hand is on, not Def."),
    dict(name="guests", about="characters the game has no portrait for (an edited save: Kefka in the party)",
         state="harness-finalf3-battle-leo-kefka", save=[], turn=0,
         steps=["ff6 page"],
         expect=[r'fighter: 0 "Leo" .* portrait 16 ', r'fighter: 1 "Jon" .* portrait 1 ', r'fighter: 2 "Banon" .* portrait 17 ', r'fighter: 3 "Kefka" .* portrait -1 '],
         note="(An edited save, not reachable in the game.) Leo and the others have the portraits the game's menu gives them; Kefka, who has none in the game, shows no portrait rather than Terra's."),
    dict(name="dialogue", about="a battle that starts with dialogue (Whelk: \"Hold it!\"), in the battle windows' place on the game screen",
         save=["party=terra,locke,edgar,sabin"], fight=("0x1B0", "front"), wait=["until 7E64D5:01 max=900", "wait 30"],
         steps=["ff6 page", "shot dialogue", "until 7E64D5:00 max=3000 keys=A", "until 7E7BCA:01 7E7BC2:05 max=1500", "ff6 page"],
         expect=[r"ff6 page: wait; the game screen's windows shown", r"ff6 page: commands; the game screen's windows covered"],
         note="A boss battle that opens with someone speaking. The words (\"Hold it!\") show at the bottom of the game screen, not hidden behind the party list. Press A to go on; when the talking is over the party list is back."),
    dict(name="hidden-name", about="an enemy whose name the game hides (Whelk's head: the game's window names Whelk alone)",
         state="case-dialogue", save=[], turn=0,
         steps=["ff6 trace 6", "until 7E64D5:00 max=3000 keys=A", "until 7E7BCA:01 7E7BC2:05 max=1500", "wait 30", "ff6 text", "ff6 touch command 0", "ff6 trace 30", "ff6 page", "ff6 header",
                "ff6 battlepic hidden-name", "ff6 touch enemy 1", "wait 30", "ff6 action"],
         expect=[r"ff6 text: as the game's own windows", r'ff6 button: enemy 0 "Whelk"', r'ff6 button: enemy 1 "" .*hand', r"ff6 action: slot .. command 00 attack .. targets 00 02"],
         never=[r'"Head"'],
         note="Whelk, after the talking. Tap Fight: two enemy buttons, Whelk and one without a name (the head: the game itself doesn't name it; its hand is on the head on the game screen). Tap the nameless one: the character attacks the head."),
    dict(name="entering", about="enemies that come onto the field during the battle (Chaser, beaten, sends three Trappers in one after another): named, with their buttons, once they can be targeted; the game's own window names them seconds later",
         state="census-walk", save=[], turn=0,
         steps=["wait 3", "ff6 episodes entering", "ff6 fight 0x7A front", "wait 300", "ff6 monhp 1", "ff6 touch command 0", "ff6 trace 30", "ff6 touch enemy"] + ["wait 15", "ff6 text"] * 60 +
               ["ff6 turn 1", "ff6 touch command 0", "ff6 trace 30", "ff6 page"],
         expect=[r"ff6 gfx \(frame \d+\): 13 02 00 10", r"ff6 gfx \(frame \d+\): 13 02 00 04", r"ff6 text: as the game's own windows", r'ff6 button: enemy 2 "Trapper"', r'ff6 button: enemy 4 "Trapper"'],
         never=[r"ff6 text: DIFFERS", r'ff6 button: enemy \d "Chaser"'],
         note="Chaser, beaten (the harness lowers its HP; one Fight), leaves and sends three Trappers in one by one. Each Trapper's name (and its button on the target page) is there as soon as it stands on the field and can be attacked. The game's own list at the bottom of the game screen (seen with Party list Off) still says Chaser for two or three seconds: that is the game's own lateness."),
    dict(name="party-lines", about="a character the game's party window leaves out (Vargas blows the party's fourth away: its lines are $64D6)",
         save=["party=terra,locke,edgar,sabin", "level=60"], fight=("0x1B3", "front"),
         wait=["ff6 soak 1500 1435", "until 7E64D9:FF max=1500", "until 7E64D5:00 max=3000 keys=A", "wait 120"],
         steps=["ff6 trace 6", "peek 7E64D6 4", "ff6 text", "ff6 page", "ff6 battlepic party-lines"],
         expect=[r"peek 7E64D6: 00 01 02 FF", r"ff6 text: as the game's own windows", r'ff6 fighter: 0 "TERRA"', r'ff6 fighter: 2 "EDGAR"'],
         never=[r'ff6 fighter: 3 '],
         note="Vargas, once hurt, sends one of the party flying. The game's own list then has three names; so have RetroDS's list on the game screen and its pages."),
    dict(name="pad-targets", about="the D-pad on the target page follows the page: three in the party, a cure (FF6-2, issue #76)",
         save=["party=terra,locke,edgar", "config=window,wait,gauge"], turn=0,
         steps=["ff6 touch command 2", "ff6 trace 30", "ff6 touch row 0", "ff6 trace 40", "ff6 page", "ff6 cursor"] +
               [x for k in ("RIGHT", "RIGHT", "RIGHT", "LEFT", "DOWN", "UP", "DOWN") for x in ("tap " + k, "wait 12", "ff6 cursor")] + ["tap A", "wait 40", "ff6 action"],
         expect=[r"ff6 page: target", r'ff6 button: party 2 "EDGAR"',
                 r'(?s)ff6 cursor: target 0 "TERRA".*?target 1 "LOCKE".*?target 2 "EDGAR".*?target 2 "EDGAR".*?target 1 "LOCKE".*?target 1 "LOCKE".*?target [4-9] "\w+" at \d+,64.*?target 1 "LOCKE"',
                 r"ff6 action: slot \w\w command 02 attack 2D targets 02 00"],
         never=[r'ff6 button: party 3 ', r"ff6 cursor: target -1"],
         note="Terra's turn, three in the party. Magic, Cure: the hand is on TERRA in the row at the bottom. The D-pad's Right goes to LOCKE, then EDGAR, and stops there; Left comes back; Down does nothing; Up goes to the enemy above, Down back to the row. A cures whoever the hand is on."),
    # FF6-2's cover: the party's list on the game screen only while the game's picture shows there what RetroDS shows itself
    dict(name="cover-turn", about="the cover through ordinary turns (Fight on an enemy; an item on a character): never off",
         state="case-commands-window", save=[], turn=0,
         steps=["ff6 trace 6", "ff6 page", "ff6 episodes cover-turn", "ff6 touch command 0", "ff6 trace 30", "ff6 touch enemy 0", "wait 200", "ff6 turn 1", "ff6 touch command 3", "ff6 trace 40",
                "ff6 touch row 2", "ff6 trace 40", "ff6 touch party 0", "wait 300", "ff6 page"],
         expect=[r"ff6 page: commands; the game screen's windows covered", r"ff6 touch party 0: .*taken"],
         never=[r"ff6 episode \d+:", r"windows shown"],
         note="Two ordinary turns: Fight on an enemy, then an item on a character. The party's list stays on the game screen the whole time (no flicker to the game's own windows)."),
    dict(name="cover-short", about="the cover with the Short command set (the game's cross of commands lies over the party's names)",
         state="case-commands-short", save=[], turn=0,
         steps=["ff6 trace 6", "ff6 page", "ff6 episodes cover-short", "ff6 touch command 0", "ff6 trace 30", "ff6 touch enemy 0", "wait 300", "ff6 page"],
         expect=[r"ff6 page: commands; the game screen's windows covered"],
         never=[r"ff6 episode \d+:", r"windows shown"],
         note="The cross layout: the party's list is on the game screen as with the other layout, through a turn."),
    dict(name="cover-wide-names", about="the cover with names of wide letters (WWWWWW: a W has three clear pixels)",
         state="case-limits", save=[], turn=0,
         steps=["ff6 trace 6", "ff6 page"],
         expect=[r"ff6 page: commands; the game screen's windows covered"],
         note="Names made of the widest letters are still recognized: the party's list is on the game screen."),
    dict(name="cover-unflagged", about="the cover over something the game's memory doesn't flag (the dialogue window with its flag cleared by the harness): off, by the picture alone",
         state="case-dialogue", save=[], turn=0,
         steps=["ff6 trace 6", "poke 7E64D5 1 00", "wait 60", "ff6 page", "shot cover-unflagged"],
         expect=[r"ff6 page: wait; the game screen's windows shown",
                 r"ff6: the party's list has been off the game screen for a second: formation 01B0, menu \w\w \w\w open 0 closing 0, dialogue \d, the party window's lines 0 1 2 3"],
         note="(A harness trick, not reachable in play.) The boss's words are up but the game's dialogue flag is cleared: the party's list still doesn't cover them, because the game's party window isn't in the picture."),
    dict(name="cover-start", about="the cover as a battle starts: nothing covered till the game's windows are recognized",
         state="harness-ff3-3-slot2-world-map", save=[], turn=0,
         steps=["ff6 episodes cover-start", "ff6 fight 0x20 front", "wait 150", "ff6 page"],
         expect=[r"ff6 episode 1: formation 0020 frames \d+-\d+ \(\d+\) the cover came back \| reasons start \d+ dialogue 0 unseen \d+ blank \d+, a menu open 0 ", r"the game screen's windows covered"],
         never=[r"ff6 episode 2:"],
         note="A battle beginning: the game's own windows fade in with its picture; the party's list lies over them about a second later and stays."),
    dict(name="cover-magic-empty", about="the cover over a Magic list with an esper and no spell (no row to recognize: its MP window's \"Needed\")",
         save=["party=terra,locke,edgar,sabin", "spells=terra:none", "espers=all", "esper=terra:0"], turn=0,
         steps=["ff6 trace 6", "ff6 episodes cover-magic-empty", "ff6 touch command 2", "ff6 trace 40", "tap DOWN", "wait 80", "ff6 page"],
         expect=[r"ff6 page: list; the game screen's windows covered"],
         never=[r"ff6 episode \d+:"],
         note="Terra has an esper but knows no spell. Tap Magic: the list has only the esper's line; the party's list stays on the game screen."),
    dict(name="cover-items-empty", about="the cover over an empty Item list: nothing to recognize, so the game's (empty) window shows",
         state="case-items-empty", save=[], turn=0,
         steps=["ff6 trace 6", "ff6 page", "ff6 touch command 3", "wait 80", "ff6 page", "ff6 touch back", "wait 40", "ff6 page"],
         expect=[r"ff6 page: list; the game screen's windows shown", r"ff6 page: commands; the game screen's windows covered"],
         note="No items at all. Tap Item: after a moment the game's own empty list shows on the game screen too (there's nothing in it to recognize, so it isn't covered). Back: the party's list returns."),
    dict(name="back-attack", about="a back attack: the party on the left",
         save=["party=terra,locke,edgar,sabin"], fight=("0x20", "back"), turn=0,
         steps=["ff6 touch command 0", "ff6 trace 20", "ff6 page", "ff6 touch enemy", "ff6 trace 30", "ff6 action"],
         expect=[r"ff6 page: target", r"ff6 action: slot .. command 00 attack .. targets 00 (?!00)"],
         note="The enemies attack from behind. Fight, then tap an enemy: the attack goes to that enemy."),
    dict(name="pincer", about="a pincer attack: enemies on both sides",
         save=["party=terra,locke,edgar,sabin"], fight=("0x20", "pincer"), turn=0,
         steps=["ff6 touch command 0", "ff6 trace 20", "ff6 page", "ff6 touch enemy", "ff6 trace 30", "ff6 action"],
         expect=[r"ff6 page: target", r"ff6 action: slot .. command 00 attack .. targets 00 (?!00)"],
         note="Enemies on both sides of the party. Fight, then tap either enemy."),
    dict(name="side-attack", about="a side attack: the party on both sides",
         save=["party=terra,locke,edgar,sabin", "spells=terra:all"], fight=("0x20", "side"), turn=0,
         steps=["ff6 touch command 2", "ff6 trace 30", "ff6 touch row 0", "ff6 trace 40", "ff6 page", "ff6 touch party 3", "ff6 trace 30", "ff6 action"],
         expect=[r"ff6 page: target", r"ff6 action: slot .. command 02 attack 2D targets 08 00"],
         note="The party stands on both sides of the enemies. Terra's turn: Magic, a healing spell, then tap a character on the other side."),
]


def run(args, env=None):
    return subprocess.run(args, capture_output=True, text=True, env=dict(os.environ, **env) if env else None)


def state_path(data, name):
    for c in CASES:   # (a case on a state made another way: its own name)
        if c["name"] == name and "state" in c:
            return os.path.join(data, GAME, c["state"] + ".state")
    return os.path.join(data, GAME, "case-%s.state" % name)


def make(rom, data, only, out, jobs=1):
    """each case's state, made in the harness from its save: the cases side
    by side (jobs), each in its own folder and to its own state"""
    os.makedirs(out, exist_ok=True)
    todo = [c for c in CASES if not ((only and c["name"] not in only) or "state" in c)]

    def one(c):
        o = os.path.join(out, c["name"])
        os.makedirs(o, exist_ok=True)
        srm = os.path.join(o, "case.srm")
        base = os.path.join(data, GAME, BASE[0])
        r = run([sys.executable, os.path.join(HERE, "ff6_save.py"), base, srm, "slot=%d" % BASE[1], "chars=%s:%d" % (base, BASE[2]), "rom=" + rom] + c["save"])
        if r.returncode:
            return False, "%-20s the save: %s" % (c["name"], (r.stdout + r.stderr).strip())
        formation, kind = c.get("fight", ("0x20", "front"))   # (the type forced: the game's own choice is random)
        path = state_path(data, c["name"])
        if os.path.exists(path):
            os.chmod(path, 0o644)
        wait = c.get("wait") or ["ff6 turn %d" % c["turn"], "wait 4", "ff6 turn %d" % c["turn"]]   # (wait: something other than a turn)
        lines = CONTINUE + c.get("before", []) + ["ff6 fight %s %s" % (formation, kind)] + c.get("setup", []) + wait + ["save " + path]   # (before: the harness's own setup of the battle, `ff6 atfight`)
        script = os.path.join(o, "make.txt")
        with open(script, "w") as f:
            f.write("\n".join(lines) + "\n")
        r = run([HARNESS, CORE, rom, o, script], env={"RETRODS_SAVE": srm})
        text = r.stdout + r.stderr
        with open(os.path.join(o, "make.log"), "w") as f:
            f.write(text)
        ok = r.returncode == 0 and os.path.exists(path)
        return ok, "%-20s %s" % (c["name"], "made" if ok else "FAILED: " + (re.findall(r".*(?:TIMED OUT|NO BATTLE|NOT THEIR TURN).*", text) or [text[-200:]])[0])

    from concurrent.futures import ThreadPoolExecutor
    made = 0
    with ThreadPoolExecutor(max_workers=max(1, jobs)) as pool:
        for ok, line in pool.map(one, todo):   # (said in the table's order)
            made += ok
            print(line, flush=True)
    return 0 if made else 1


def sheet(rom, data, only, out_png, out):
    from PIL import Image, ImageDraw
    os.makedirs(out, exist_ok=True)
    rows = []
    for c in CASES:
        if only and c["name"] not in only:
            continue
        if not os.path.exists(state_path(data, c["name"])):
            continue
        # (the state, then the case's steps but for what only prints, the pictures after them)
        lines = ["load " + state_path(data, c["name"]), "wait 2", "ff6 page", "shot %s-g0" % c["name"], "ff6 battlepic %s-p0" % c["name"]]
        lines += [s for s in c["steps"] if not s.startswith("peek")] + ["shot %s-g1" % c["name"], "ff6 battlepic %s-p1" % c["name"]]
        script = os.path.join(out, c["name"] + ".txt")
        with open(script, "w") as f:
            f.write("\n".join(lines) + "\n")
        run([HARNESS, CORE, rom, out, script])
        try:
            ims = [Image.open(os.path.join(out, "%s-%s.png" % (c["name"], k))).convert("RGB") for k in ("g0", "p0", "p0-strip", "g1", "p1")]
        except OSError:
            continue
        rows.append((c, ims))
    w = 256 + 320 + 256 + 256 + 320 + 5 * 8
    img = Image.new("RGB", (w, len(rows) * 262 + 4), (32, 32, 32))
    d = ImageDraw.Draw(img)
    for k, (c, ims) in enumerate(rows):
        y, x = k * 262 + 4, 4
        d.text((4, y), "%s: %s   [the game | RetroDS's page | the party on the game screen | after the case's steps: the game | the page]" % (c["name"], c["about"]), fill=(255, 255, 0))
        for im in ims:
            img.paste(im, (x, y + 14))
            x += im.width + 8
    img.save(out_png)
    print("%s: %d cases" % (out_png, len(rows)))
    return 0


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("what", choices=["make", "sheet", "list"])
    ap.add_argument("rom", nargs="?")
    ap.add_argument("png", nargs="?")
    ap.add_argument("--data", default=os.path.join(os.path.dirname(REPO), "test-data"))
    ap.add_argument("--only")
    ap.add_argument("--out", default="/tmp/ff6-cases")
    ap.add_argument("-j", "--jobs", type=int, default=max(1, (os.cpu_count() or 2) - 1), help="states made side by side (default: the cores less one)")
    a = ap.parse_args()
    only = a.only.split(",") if a.only else None
    if a.what == "list":
        for c in CASES:
            print("%-20s %s\n%20s %s" % (c["name"], c["about"], "", c["note"]))
        return 0
    if a.what == "make":
        return make(os.path.abspath(a.rom), a.data, only, a.out, a.jobs)
    return sheet(os.path.abspath(a.rom), a.data, only, a.png, a.out)


if __name__ == "__main__":
    sys.exit(main())
