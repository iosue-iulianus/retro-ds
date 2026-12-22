"""Final Fantasy VI's checks (tools/check_games.py runs them), in a file of
their own so that a change here runs their own cases, not every game's
(tools/regress_changed.py, #215).

Final Fantasy VI (FF3 USA 1.0):
  ff6party   the party screen RetroDS draws pixel for pixel as the game's
             main menu (seven saves; not the menu's command list, which it
             leaves out, nor the clock's minute, which ticks while the menu
             opens)
  ff6menus   a tap on each command opens the game's own menu for it, and
             the lists read as the game holds them (the commands put in the
             battle's command list where the test party hasn't them)
  ff6acts    taps that act: Fire's damage, Cure's healing, each Blitz
             queued as itself, Row and Def. queued, a target the game's
             rules don't allow refused
  ff6pad     the pad on each battle page moves the game's hand the way it
             was pressed on the page as drawn (the game's cursor drives it):
             the command column and Row / Def. (Window set), the Short set's
             cross, each list (Magic and its esper, Item, Lore, Rage, Dance,
             Magitek, Throw, Tools) scrolling a line at a time; and the
             target page, where the pad follows the page's own layout (the
             party's row, the enemies' two columns, across between them) in
             normal, back, pincer and side battles, held, with All, and the
             game's own order when the page isn't on show
  ff6dialogue FF6-6: a tap moves the field's dialogue on while its window
             waits for a button (straight after a page too), not at a
             choice (the Opera), walking or on the world map
  ff6title   FF6-1: from power-on no logo on the second screen through
             the splash, the title, New Game's narration and the cliff
             (black, the title's sky, the narration's scenes: FF6-8, FF6-9),
             the logo from the march on; with a save, none till the load screen
  ff6sky     FF6-8: from power-on, the title's sky as RetroDS draws it
             against the game's own lines, every frame of the title (the
             fade in, the sink, the lightning, the pan, the fade out), and
             of a title ended early with A; its bolt drawing against the
             game's own bolts, and its own bolts kept to the clouds
  ff6field   FF6-9: from power-on through New Game's narration and the
             talk on the mountaintop, the field's picture as RetroDS draws
             it against the game's own lines after every frame, with the
             people; its sprites against the game's own table; the armors
             as staged, without a jump or a tile nobody can stand on
  ff6states  the page against the game's menu frame by frame, through ten
             flows (lists scrolling, an item used through to the next turn,
             Cure and Back, the esper's window, Row and Def., the weapons
             in hand, Slot, X, Blitz, SwdTech): the page for the state the
             game's menu queue is in or coming to, unchanged while it only
             passes or closes, the character's whose menu it is
  ff6taps    taps as the app makes them, against what the game did: Row and
             Def. with either command set, a tap while a window still opens,
             a command with Row's window open, Back and a spell with the
             esper's window open, the esper, an item with another held, a
             Blitz's presses dropped when the menu closes, a greyed command
  ff6soak    ten battles (front, back, pincer, side, two saves' own, six
             Bombs, Vargas, Wrexsoul, Kefka's last form) played
             by seeded random taps and pad presses, every frame checked;
             with the address and undefined-behaviour sanitizers when
             build/host/retrods-harness-asan is built (make tools-asan)
  ff6cases   the staged battles of tools/ff6_cases.py's table (a row each:
             a party made by tools/ff6_save.py, loaded through the game's
             Continue, a formation started, a turn waited for), from their
             states: the steps, what the page and the game must show
             (RETRODS_CHECK_PART=k/n: every n-th row from the k-th, as the
             suite's five ff6-check-cases-* run it side by side)
  ff6fresh   from power-on with no state and no save, through New Game and
             the opening to the first battle at Narshe: the commands page
             for Terra in her Magitek armour, then that battle soaked
             (about 30 s)
  raversion  the app against tools/ra_mock.py (FF6 1.0 and Rev 1): a
             version the set is known not to work with says so ("Not supported
             by RetroAchievements"), not "no achievements yet" (#79)
"""
import os
import re
import shutil
import subprocess
import sys
import time

import check_lib as lib
from check_lib import HARNESS, REPO, check_part, harness, png, report
import games   # (the sanitizers' options, tests/lsan.supp: #166)

# serial: a check at a time in each process; tools/check_games.py and tools/regress.py run them side by side


FF6_PARTY_STATES = ["narshe-gate", "ff3-3-slot1-scenario-split", "ff3-3-slot2-world-map", "ff3-3-slot3-all-characters",
                    "finalf3-slot1-floating-continent", "finalf3-slot2-world-map", "finalf3-slot3-kefkas-tower"]
FF6_CMDBOX = (168, 0, 256, 131)   # the main menu's command list (x0, y0, x1, y1), left out of the party screen
FF6_MINUTE = (232, 143, 240, 151)  # the clock's minute digit
FF6_SABIN = "harness-ff3-3-battle-behemoth-sabin"  # Sabin's turn: Edgar, Sabin, Terra, Shadow v Behemoth, 2 Misfits
FF6_TERRA = "harness-ff3-3-battle-behemoth-terra"  # the same battle, Terra's turn


def ff6_party(rom, data, out):
    lines = []
    for s in FF6_PARTY_STATES:
        lines += ["load %s/final-fantasy-vi/harness-%s.state" % (data, s), "wait 2", "ff6 menu ours-" + s, "tap X", "wait 90", "shot game-" + s]
    harness(rom, out, lines, "ff6party")
    for s in FF6_PARTY_STATES:
        a, b = png(os.path.join(out, "ours-%s.png" % s)), png(os.path.join(out, "game-%s.png" % s))
        d = (a != b).any(2)
        for x0, y0, x1, y1 in (FF6_CMDBOX, FF6_MINUTE):
            d[y0:y1, x0:x1] = False
        n = int(d.sum())
        report("ff6party", n == 0, "%s: RetroDS's party screen vs the game's menu, %d pixels differ" % (s, n))


def ff6_state(data, name):
    return "load %s/final-fantasy-vi/%s.state" % (data, name)


def ff6_menus(rom, data, out):
    # (command number, the menu the game opens, rows its list should hold: -1 not a list)
    cases = [(0x00, 0x38, -1), (0x0A, 0x3D, -1), (0x02, 0x0E, 15), (0x01, 0x0A, 64), (0x08, 0x2D, 13), (0x09, 0x30, 2),
             (0x10, 0x1E, 10), (0x13, 0x21, 1), (0x0C, 0x1B, 3), (0x1D, 0x2A, 4), (0x07, 0x37, -1), (0x0F, 0x08, -1)]
    lines = []
    for cmd, _, _ in cases:
        # (Fight is Sabin's first; the others put in his second slot of the battle's command list,
        # $202E + 12 + 3, where the list's own targeting doesn't matter)
        if cmd == 0x00:
            lines += [ff6_state(data, FF6_SABIN), "ff6 cmd 0", "wait 30", "ff6 battle", "ff6 list"]
        else:
            lines += [ff6_state(data, FF6_SABIN), "poke 7E203D 1 %02X" % cmd, "poke 7E203E 1 00", "ff6 cmd 1", "wait 30", "ff6 battle", "ff6 list"]
    text = harness(rom, out, lines, "ff6menus")
    menus = re.findall(r"ff6 battle: open (\d), menu ([0-9A-F]{2})", text)
    lists = re.findall(r"ff6 list: menu ([0-9A-F]{2}), (\d+) rows", text)
    bad = []
    for (cmd, menu, rows), (op, got), (_, n) in zip(cases, menus, lists):
        if op != "1" or int(got, 16) != menu or (rows >= 0 and int(n) != rows):
            bad.append("%02X: menu %s, %s rows (wanted %02X, %d)" % (cmd, got, n, menu, rows))
    report("ff6menus", len(menus) == len(cases) and not bad, "%d commands opened their menus%s" % (len(cases) - len(bad), "; not: " + "; ".join(bad) if bad else ""))


def ff6_acts(rom, data, out):
    lines = [ff6_state(data, FF6_SABIN), "peek 7E3BFC 2", "ff6 cmd 2", "wait 20", "ff6 row 9", "wait 20", "ff6 target 4", "wait 240", "peek 7E3BFC 2"]
    lines += [ff6_state(data, FF6_TERRA), "peek 7E3BFA 2", "ff6 cmd 2", "wait 20", "ff6 row 0", "wait 40", "ff6 target 3", "wait 300", "peek 7E3BFA 2"]
    for k in range(4):
        lines += [ff6_state(data, FF6_SABIN), "ff6 cmd 1", "wait 20", "ff6 blitz %d" % k, "wait 10", "peek 7E2BAE 3"]
    for d in ("LEFT", "RIGHT"):
        lines += [ff6_state(data, FF6_SABIN), "tap " + d, "wait 4", "tap A", "wait 10", "peek 7E2BAE 3"]
    lines += [ff6_state(data, FF6_SABIN), "poke 7E203D 1 0C", "poke 7E203E 1 00", "ff6 cmd 1", "wait 30", "ff6 row 7", "wait 30", "ff6 target 1"]
    text = harness(rom, out, lines, "ff6acts")
    hp = [int(b + a, 16) for a, b in re.findall(r"peek 7E3BF[AC]: ([0-9A-F]{2}) ([0-9A-F]{2})", text)]
    report("ff6acts", len(hp) == 4 and hp[1] < hp[0], "Magic > Fire > Behemoth: HP %s" % (" > ".join(map(str, hp[:2]))))
    report("ff6acts", len(hp) == 4 and hp[3] > hp[2], "Magic > Cure > Shadow: HP %s" % (" > ".join(map(str, hp[2:]))))
    acts = re.findall(r"peek 7E2BAE: FF ([0-9A-F]{2}) ([0-9A-F]{2})", text)
    want = [("0A", "%02X" % k) for k in range(4)] + [("14", None), ("15", None)]
    ok = len(acts) == len(want) and all(c == wc and (wa is None or a == wa) for (c, a), (wc, wa) in zip(acts, want))
    report("ff6acts", ok, "Blitzes, Row, Def. queued: %s" % ", ".join("%s %s" % x for x in acts))
    refused = re.search(r"ff6 target 1: -1 writes", text) is not None
    report("ff6acts", refused, "a lore kept to the enemies, tapped on a character: %s" % ("refused" if refused else "NOT refused"))


# FF6-2: the pad against the page. Each case: a start (commands put in Sabin's
# second slot where the test party hasn't them; the list opened), then presses;
# after each, the page drawn and where its hand is (in a list, from the list's
# top: its first line shown x 24 added).
FF6_PAD = [
    ("command column, Row, Def.", [], ["DOWN", "DOWN", "DOWN", "UP", "UP", "UP", "LEFT", "RIGHT", "RIGHT", "LEFT"]),
    ("Short set's cross, Row (L), Def. (R)", ["SHORT"], ["LEFT", "RIGHT", "UP", "DOWN", "UP", "L", "R"]),
    ("Magic and its esper", ["cmd 2"], ["RIGHT", "DOWN", "DOWN", "DOWN", "DOWN", "DOWN", "LEFT", "UP", "UP", "UP", "UP", "UP", "UP", "DOWN"]),
    ("Item", ["cmd 3"], ["DOWN"] * 7 + ["UP"] * 3 + ["LEFT", "RIGHT"]),
    ("Lore", ["poke 7E203D 1 0C", "cmd 1"], ["DOWN"] * 6 + ["UP", "LEFT", "RIGHT"]),
    ("Rage", ["poke 7E203D 1 10", "cmd 1"], ["RIGHT", "DOWN", "DOWN", "LEFT", "UP"]),
    ("Dance", ["poke 7E203D 1 13", "cmd 1"], ["RIGHT", "DOWN", "LEFT", "UP"]),
    ("Magitek", ["poke 7E203D 1 1D", "cmd 1"], ["RIGHT", "DOWN", "LEFT", "UP"]),
    ("Throw", ["poke 7E203D 1 08", "cmd 1"], ["DOWN"] * 6 + ["UP", "LEFT", "RIGHT"]),
    ("Tools", ["poke 7E203D 1 09", "cmd 1"], ["RIGHT", "DOWN", "LEFT", "UP"]),
]


def ff6_pad(rom, data, out):
    cfg = int(re.search(r"peek 7E1D4D: ([0-9A-F]{2})", harness(rom, out, [ff6_state(data, FF6_SABIN), "peek 7E1D4D 1"], "ff6pad-cfg")).group(1), 16)
    lines = []
    for k, (_, setup, presses) in enumerate(FF6_PAD):
        lines += [ff6_state(data, FF6_SABIN)]
        for st in setup:
            if st == "SHORT":   # (Config's Command set: short, the battle's own copy of it)
                lines += ["poke 7E2F2E 1 01", "wait 2"]
            elif st.startswith("cmd"):
                lines += ["poke 7E203E 1 00", "ff6 " + st, "wait 30"]
            else:
                lines += [st]
        lines += ["ff6 battlepic pad%d-0" % k]
        for j, key in enumerate(presses):
            # (the Short set's Row and Def. stay open while L or R is held: the page drawn
            # then, and a pause after for the window to close)
            if key in ("L", "R"):
                lines += ["hold %s 20" % key, "ff6 battlepic pad%d-%d" % (k, j + 1), "wait 30"]
            else:
                lines += ["tap " + key, "wait 24", "ff6 battlepic pad%d-%d" % (k, j + 1)]
    text = harness(rom, out, lines, "ff6pad")
    hands = {}
    taps = []
    for name, page, menu, top, xy, hit, arg, cur, lcur in re.findall(
            r"ff6 hand \S*?pad(\d+-\d+): page (\d+) menu ([0-9A-F]{2}) top (\d+):((?: -?\d+,-?\d+)*) \| hit (-?\d+) (-?\d+) \| cursor (\d+) list (-?\d+)", text):
        pts = [tuple(map(int, q.split(","))) for q in xy.split()]
        hands[name] = (int(page), menu, int(top), pts)
        # a tap where the hand points hits the button of the game's cursor (FF6_HIT_COMMAND 1,
        # FF6_HIT_ROW 6, FF6_HIT_ROWCMD 9, FF6_HIT_DEF 10; a list's empty place: nothing)
        hit, arg = int(hit), int(arg)
        want = {"05": (1, int(cur)), "24": (9, -1), "27": (10, -1)}.get(menu) if page == "1" else None
        if page == "3":
            want = (6, int(lcur)) if (hit, arg) != (0, -1) else (0, -1)
        if want and (hit, arg) != want:
            taps.append("%s: hit %d %d, wanted %d %d" % (name, hit, arg, want[0], want[1]))
    for k, (title, _, presses) in enumerate(FF6_PAD):
        bad = []
        for j, key in enumerate(presses):
            a, b = hands.get("%d-%d" % (k, j)), hands.get("%d-%d" % (k, j + 1))
            if not a or not b or len(a[3]) != 1 or len(b[3]) != 1:
                bad.append("%s: %s hands" % (key, "no" if not a or not b else "%d/%d" % (len(a[3]), len(b[3]))))
                continue
            (ax, ay), (bx, by) = a[3][0], b[3][0]
            lst = a[0] == 3 and b[0] == 3   # (FF6_PAGE_LIST: from the list's top)
            if lst:
                ay += a[2] * 24
                by += b[2] * 24
            dx, dy = bx - ax, by - ay
            if key == "UP":
                ok = dy < 0
            elif key == "DOWN":
                ok = dy > 0
            elif key in ("LEFT", "L"):
                ok = dx < 0 or (lst and dy < 0)   # (a list's wrap: the line before's last column, as the game's)
            else:
                ok = dx > 0 or (lst and dy > 0)
            # (Row's and Def.'s windows: the press opened them)
            want = {"LEFT": "24", "L": "24", "RIGHT": "27", "R": "27"}.get(key) if a[1] == "05" and b[1] in ("24", "27") else None
            if want and b[1] != want:
                ok = False
            if key in ("L", "R") and b[1] != {"L": "24", "R": "27"}[key]:
                ok = False
            if not ok:
                bad.append("%s moved %+d,%+d (menu %s > %s)" % (key, dx, dy, a[1], b[1]))
        report("ff6pad", not bad, "%s: %d presses%s" % (title, len(presses), "; " + "; ".join(bad) if bad else " as shown"))
    report("ff6pad", not taps and len(hands) > 0, "a tap where the hand is hits the game's cursor's button, %d pages%s" % (len(hands), "; " + "; ".join(taps) if taps else ""))
    ff6_pad_targets(rom, data, out)


# FF6-2: the D-pad on the target page follows the page (#76). Each case: a
# staged battle's state, the taps that open the target page, then presses,
# each with what the hand must do on the page as drawn: "move" (to a button
# that way), "stay", or "any" (where the battle type decides the start).
# Whenever the hand moves it must be the way pressed; it is always on one
# button, with the game's own group and place for it.
FF6_PAD_FIGHT = ["LEFT any", "DOWN move", "LEFT move", "LEFT stay", "DOWN stay", "RIGHT move", "RIGHT move", "RIGHT move", "RIGHT stay", "UP move", "RIGHT stay",
                 "UP stay", "LEFT move", "LEFT stay", "RIGHT move", "DOWN move", "UP move"]
FF6_PAD_TARGETS = [
    ("Fight, a normal battle: two enemies, four in the party", "case-commands-window", ["ff6 touch command 0", "wait 30"], FF6_PAD_FIGHT),
    ("Fight, a back attack", "case-back-attack", ["ff6 touch command 0", "wait 30"], FF6_PAD_FIGHT),
    ("Fight, a pincer", "case-pincer", ["ff6 touch command 0", "wait 30"], FF6_PAD_FIGHT),
    ("Fight, a side attack (the party on two sides)", "case-side-attack", ["ff6 touch command 0", "wait 30"], FF6_PAD_FIGHT),
    ("Cure: along the party's row, up to the enemies and back", "case-commands-window", ["ff6 touch command 2", "wait 30", "ff6 touch row 0", "wait 40"],
     ["LEFT stay", "RIGHT move", "RIGHT move", "RIGHT move", "RIGHT stay", "DOWN stay", "UP move", "DOWN move", "LEFT move", "LEFT move", "UP move"]),
]


def ff6_pad_targets(rom, data, out):
    cur = r'ff6 cursor: target (-?\d+) "([^"]*)" at (-?\d+),(-?\d+) \| group (\d) place (\d+) hands (\w\w) (\w\w) all (\w\w) \| menu (\w\w) \| moves (\d+)'
    for k, (title, state, opens, presses) in enumerate(FF6_PAD_TARGETS):
        lines = [ff6_state(data, state), "wait 5"] + opens + ["ff6 cursor"]
        for pr in presses:
            lines += ["tap " + pr.split()[0], "wait 12", "ff6 cursor"]
        got = re.findall(cur, harness(rom, out, lines, "ff6pad-target-%d" % k))
        bad = []
        if len(got) != len(presses) + 1:
            bad.append("%d looks of %d" % (len(got), len(presses) + 1))
        for j, pr in enumerate(presses[:max(0, len(got) - 1)]):
            key, want = pr.split()
            a, b = got[j], got[j + 1]
            dx, dy = int(b[2]) - int(a[2]), int(b[3]) - int(a[3])
            moved = (dx, dy) != (0, 0)
            way = {"UP": dy < 0, "DOWN": dy > 0, "LEFT": dx < 0 and dy == 0, "RIGHT": dx > 0 and dy == 0}[key]
            # (one hand, on a button, the menu still choosing a target)
            one = bin(int(b[6], 16)).count("1") + bin(int(b[7], 16)).count("1") == 1 and b[0] != "-1" and b[8] == "00" and b[9] == "38"
            if (want == "move" and not moved) or (want == "stay" and moved) or (moved and not way) or not one:
                bad.append("%s %d: %s > %s (%+d,%+d)%s" % (key, j + 1, a[1] or a[0], b[1] or b[0], dx, dy, "" if one else ", not one hand on a button"))
        report("ff6pad", not bad, "the target page, %s: %d presses%s" % (title, len(presses), "; " + "; ".join(bad) if bad else " as the buttons lie"))
    # held: the game's own repeat, to the row's end; All (the game's L), then a direction: one target again;
    # two directions together: the game's sound and no move; a chosen target is the one the hand was on
    cure = [ff6_state(data, "case-commands-window"), "wait 5", "ff6 touch command 2", "wait 30", "ff6 touch row 0", "wait 40", "ff6 cursor"]
    text = harness(rom, out, cure + ["hold RIGHT 40", "wait 12", "ff6 cursor", "tap L", "wait 12", "ff6 cursor", "tap LEFT", "wait 12", "ff6 cursor",
                                     "hold UP+LEFT 14", "wait 12", "ff6 cursor", "tap A", "wait 40", "ff6 action"], "ff6pad-target-held")
    got = re.findall(cur, text)
    act = re.search(r"ff6 action: slot (\w\w) command (\w\w) attack (\w\w) targets (\w\w) (\w\w)", text)
    ok = len(got) == 5 and got[0][0] == "0" and got[1][0] == "3" and got[2][6] == "0F" and got[2][8] == "01" and got[3][0] == "2" and got[3][8] == "00" and got[4][0] == "2"
    ok = ok and act is not None and act.groups()[1:] == ("02", "2D", "04", "00")
    report("ff6pad", ok, "the target page, Cure: Right held runs to the row's end (%s), All covers the party (%s, flag %s), Left then picks one (%s), two directions together move nothing (%s), A chooses it (%s)" % (
        got[1][1] if len(got) > 1 else "?", got[2][6] if len(got) > 2 else "?", got[2][8] if len(got) > 2 else "?", got[3][1] if len(got) > 3 else "?",
        got[4][1] if len(got) > 4 else "?", "command %s attack %s on %s %s" % act.groups()[1:] if act else "no action"))
    # the page not on show (one screen): the game's own order (Down: the next slot), nothing written
    text = harness(rom, out, cure[:1] + ["wait 5", "ff6 padoff 1"] + cure[2:] + ["tap DOWN", "wait 12", "ff6 cursor", "tap RIGHT", "wait 12", "ff6 cursor"], "ff6pad-target-off")
    got = re.findall(cur, text)
    ok = len(got) == 3 and [g[0] for g in got] == ["0", "1", "1"] and got[2][10] == "0" and "the D-pad on the target page" not in text
    report("ff6pad", ok, "the target page not on show: the pad is the game's own (Down: %s; Right: %s; %s moves made by RetroDS)" % (
        got[1][1] if len(got) > 1 else "?", got[2][1] if len(got) > 2 else "?", got[2][10] if len(got) > 2 else "?"))


# FF6-2: the page against the game's menu, frame by frame. The game's battle
# menu is a queue of states at $7BC2 (the disassembly's MENU_INPUT): the ones
# that take the pad (a page each), and ones that only pass (a window opening
# or closing, 01 waiting for it with the state to come behind it, a list
# scrolling a line: 17 / 18). The page must be the one for the state the
# queue is in or coming to, stay as it was while the queue only passes and
# while the menu closes ($7BCB: an action chosen), and be the character's
# whose menu it is.
FF6_PAGE_OF = {0x05: "commands", 0x24: "commands", 0x27: "commands", 0x38: "target", 0x41: "target",
               0x0E: "list 0E", 0x16: "list 0E", 0x0A: "list 0A", 0x1B: "list 1B", 0x1E: "list 1E", 0x21: "list 21",
               0x2A: "list 2A", 0x2D: "list 2D", 0x30: "list 30", 0x3D: "blitz", 0x37: "swdtech",
               0x08: "game", 0x32: "game", 0x39: "game", 0x07: "game", 0x3A: "game", 0x34: "game", 0x0C: "game"}
FF6_PASSING = (0x01, 0x02, 0x17, 0x18, 0x31)
# (what to do from Sabin's turn; `sabin2 CMD`: that command put in his second place)
FF6_FLOWS = [
    ("Item: the list scrolled down and up", ["ff6 touch command 3", "ff6 trace 30", "ff6 trace 90 DOWN", "ff6 trace 12", "ff6 trace 60 UP", "ff6 trace 12"]),
    ("Item: a Tonic on Shadow, to the next turn", ["ff6 touch command 3", "ff6 trace 30", "ff6 touch row 2", "ff6 trace 40", "ff6 touch party 3", "ff6 trace 110"]),
    ("Magic: Cure, Back, the esper's window, Back", ["ff6 touch command 2", "ff6 trace 30", "ff6 touch row 0", "ff6 trace 40", "ff6 touch back", "ff6 trace 40",
                                                 "tap UP", "ff6 trace 30", "tap DOWN", "ff6 trace 30", "ff6 touch back", "ff6 trace 30"]),
    ("Fight: a target, Back", ["ff6 touch command 0", "ff6 trace 20", "ff6 touch back", "ff6 trace 20"]),
    ("Fight: Behemoth, to the next turn", ["ff6 touch command 0", "ff6 trace 20", "ff6 touch enemy 0", "ff6 trace 110"]),
    ("Row's and Def.'s windows", ["tap LEFT", "ff6 trace 30", "tap RIGHT", "ff6 trace 30", "tap RIGHT", "ff6 trace 30", "tap LEFT", "ff6 trace 30"]),
    ("Item: the weapons in hand (Up from the top), back down", ["ff6 touch command 3", "ff6 trace 30", "tap UP", "ff6 trace 40", "tap DOWN", "ff6 trace 40"]),
    ("Slot: the reels, Back", ["sabin2 0F", "ff6 touch command 1", "ff6 trace 80", "tap B", "ff6 trace 80"]),
    ("X: the next character", ["tap X", "ff6 trace 80"]),
    ("Blitz, Back; SwdTech, Back", ["ff6 touch command 1", "ff6 trace 20", "ff6 touch back", "ff6 trace 20", "sabin2 07", "ff6 touch command 1", "ff6 trace 30",
                                    "ff6 touch back", "ff6 trace 30"]),
]


def ff6_states(rom, data, out):
    for k, (title, steps) in enumerate(FF6_FLOWS):
        lines = [ff6_state(data, FF6_SABIN), "ff6 page"]
        for st in steps:
            if st.startswith("sabin2"):
                lines += ["poke 7E203D 1 %s" % st.split()[1], "poke 7E203E 1 00"]
            elif st.startswith("tap "):   # (a press, its frames traced too)
                lines += ["ff6 trace 3 " + st.split()[1], "ff6 trace 9"]
            else:
                lines += [st]
        text = harness(rom, out, lines, "ff6states-%d" % k)
        bad, n, prev = [], 0, None
        for q0, q1, q2, op, closing, slot, page in re.findall(
                r"ff6 trace: menu (\w\w) (\w\w) (\w\w) open (\d) closing (\d) slot (\d) \| page (.*)", text):
            n += 1
            q = [int(q0, 16), int(q1, 16), int(q2, 16)]
            i = 0
            while i < 2 and q[i] in FF6_PASSING:
                i += 1
            want = FF6_PAGE_OF.get(q[i])
            m = re.match(r"(\w+(?: [0-9A-F]{2})?)(?: slot (\d))?$", page)
            kind, pslot = m.group(1), m.group(2)
            if op == "1":
                if closing == "1" or want is None:
                    if prev is not None and page != prev:
                        bad.append("frame %d: menu %s %s%s: the page changed, %s > %s" % (n, q0, q1, " closing" if closing == "1" else "", prev, page))
                elif kind != want or (kind != "game" and pslot != slot):
                    bad.append("frame %d: menu %s %s (slot %s): page %s, wanted %s" % (n, q0, q1, slot, page, want))
            prev = page
        report("ff6states", n > 0 and not bad, "%s: %d frames%s" % (title, n, ", %d wrong; %s" % (len(bad), "; ".join(bad[:3])) if bad else ", the page as the game's menu"))


def ff6_taps(rom, data, out):
    """FF6-3: taps as the app makes them (ff6 touch), against what the game
    did: the action it queued ($2BAE: the character's slot or FF, the
    command, the attack), the menu it's in ($7BC2), the attack chosen ($7A85)"""
    sabin = ff6_state(data, FF6_SABIN)
    short = ["poke 7E2F2E 1 01", "wait 2"]   # (the battle's own copy of Config's Command set: short)
    end = ["wait 30", "peek 7E7BC2 1", "peek 7E7A85 1", "peek 7E2BAE 3", "peek 7E2686 1", "peek 7E2690 1"]
    cases = [
        # (title, script, what must hold: menu, attack, action bytes, a line the log must have / must not have)
        ("Row tapped, the Window set", [sabin, "ff6 touch rowcmd"], dict(action="FF 14")),
        ("Def. tapped, the Window set", [sabin, "ff6 touch def"], dict(action="FF 15")),
        ("Row tapped, the Short set (L held through the A)", [sabin] + short + ["ff6 touch rowcmd"], dict(action="FF 14")),
        ("Def. tapped, the Short set", [sabin] + short + ["ff6 touch def"], dict(action="FF 15")),
        ("a spell tapped while its window still opens", [sabin, "ff6 touch command 2", "ff6 touch row 0"], dict(menu="38", attack="2D")),
        ("a command tapped with Row's window open (the pad's Left)", [sabin, "tap LEFT", "wait 12", "ff6 touch command 2"], dict(menu="0E")),
        ("Back with the esper's window open", [sabin, "ff6 touch command 2", "wait 20", "tap UP", "wait 20", "ff6 touch back"], dict(menu="05")),
        ("the esper tapped in the Magic list", [sabin, "ff6 touch command 2", "wait 20", "ff6 touch esper"], dict(menu="38", action="FF 19")),
        ("a spell tapped with the esper's window open", [sabin, "ff6 touch command 2", "wait 20", "tap UP", "wait 20", "ff6 touch row 0"], dict(menu="38", attack="2D")),
        ("an item tapped with another held (the pad's A on the first)", [sabin, "ff6 touch command 3", "wait 20", "tap A", "wait 8", "ff6 touch row 2"],
         dict(menu="38", attack="E8", items="F6 E8")),   # (the Tonic used; the Sleeping Bag and it not swapped)
        ("a Blitz's presses dropped when the menu closes under them", [sabin, "ff6 touch command 1", "wait 20", "ff6 tapnow row 3", "wait 14", "poke 7E7BCB 1 01", "wait 90"],
         dict(log="dropped at press", action3="FF 0A FF")),   # (Blitz opened, no Blitz chosen)
        ("a greyed command isn't taken", [sabin, "poke 7E203B 1 80", "wait 2", "ff6 touch command 0"], dict(menu="05", log="hit command 0, nothing")),
    ]
    for k, (title, script, want) in enumerate(cases):
        text = harness(rom, out, script + end, "ff6taps-%d" % k)
        peek = lambda a, n=1: (re.findall(r"peek %s: ((?:\w\w ?){%d})" % (a, n), text) or ["?"])[-1].strip()
        got = dict(menu=peek("7E7BC2"), attack=peek("7E7A85"), action=peek("7E2BAE", 3)[:5], action3=peek("7E2BAE", 3), items=peek("7E2686") + " " + peek("7E2690"))
        bad = ["%s %s, wanted %s" % (key, got[key], v) for key, v in want.items() if key in got and got[key] != v]
        if "log" in want and want["log"] not in text:
            bad.append("no '%s'" % want["log"])
        report("ff6taps", not bad, "%s: %s" % (title, "; ".join(bad) if bad else ", ".join("%s %s" % (key, got[key]) for key in want if key in got) or "as wanted"))


# FF6: battles played by seeded random taps and pad presses as the app takes
# them (the harness's `ff6 soak`), every frame checked: the page is the
# game's menu's, a button tapped at its middle is that button, a tapped
# command opens its own menu, no write off FF6-3's list, no name read from
# past its table in the ROM, no menu state past the game's. With the
# sanitizers when that harness is built (make tools-asan): a read or write
# outside an array stops it.
# (the state to start from, the formation or - for the game's own, the battle's type or "", frames, seed)
FF6_SOAKS = [
    ("harness-ff3-3-slot2-world-map", "0x20", "", 4000, 7),
    ("harness-ff3-3-slot2-world-map", "0x20", "back", 4000, 8),
    ("harness-ff3-3-slot2-world-map", "0x20", "pincer", 4000, 11),
    ("harness-ff3-3-slot2-world-map", "0x20", "side", 4000, 12),
    ("harness-finalf3-slot2-world-map", "-", "", 4000, 9),
    ("harness-finalf3-slot3-kefkas-tower", "-", "", 6000, 3),
    ("harness-ff3-3-slot2-world-map", "0x88", "front", 4000, 5),    # six Bombs: six targets
    ("harness-ff3-3-slot2-world-map", "0x1B3", "front", 4000, 6),   # Vargas: dialogue, an event
    ("harness-ff3-3-slot2-world-map", "0x1CE", "front", 4000, 13),  # Wrexsoul
    ("harness-ff3-3-slot2-world-map", "0x202", "front", 4000, 14),  # Kefka, the last battle's last form
]
HARNESS_ASAN = os.path.join(REPO, "build", "host", "retrods-harness-asan")


FF6_SHORT_SOAK = 10   # RETRODS_SOAKS=short (regress.py's short soaks, #96): each battle's first tenth


def ff6_soak(rom, data, out):
    asan = os.path.exists(HARNESS_ASAN) and os.path.getmtime(HARNESS_ASAN) >= os.path.getmtime(os.path.join(REPO, "src", "ff6.c"))
    short = os.environ.get("RETRODS_SOAKS") == "short"
    for k, (state, formation, kind, frames, seed) in enumerate(FF6_SOAKS):
        if short:
            frames //= FF6_SHORT_SOAK
        o = os.path.join(out, "soak-%d" % k)
        os.makedirs(o, exist_ok=True)
        script = os.path.join(o, "soak.txt")
        with open(script, "w") as f:
            f.write("\n".join([ff6_state(data, state), "wait 5", "ff6 fight %s %s" % (formation, kind), "ff6 soak %d %d" % (frames, seed)]) + "\n")
        r = subprocess.run([HARNESS_ASAN if asan else HARNESS, lib.CORE, rom, o, script], capture_output=True, text=True,
                           env=dict(os.environ, **games.sanitizer_env()))
        text = r.stdout + r.stderr
        with open(os.path.join(o, "soak.log"), "w") as f:
            f.write(text)
        m = re.search(r"ff6 soak: (\d+ frames, \d+ taps \(\d+ taken, \d+ dropped before their last press\), \d+ pad presses), (\d+) failures", text)
        fails = re.findall(r"ff6 soak FAIL \(frame \d+\): (.*)", text)
        san = re.search(r"(ERROR: AddressSanitizer[^\n]*|runtime error:[^\n]*|ERROR: LeakSanitizer[^\n]*)", text)
        ok = r.returncode == 0 and m is not None and m.group(2) == "0" and not san
        report("ff6soak", ok, "%s, formation %s %s%s: %s%s%s" % (
            state[8:], formation, kind or "as the game chose", " (short)" if short else "", m.group(1) if m else "didn't run (exit %d)" % r.returncode,
            ", with the sanitizers" if asan else ", NO sanitizers (make tools-asan)",
            "; " + "; ".join(([san.group(1)] if san else []) + fails[:3]) if not ok else ""))


def ff6_cases(rom, data, out):
    """every staged battle of tools/ff6_cases.py's table, from its state
    (made by `ff6_cases.py make`): the case's steps, then what the page as
    text and the game's memory must show, and must not"""
    sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
    import ff6_cases as F
    k, n = check_part()
    for i, c in enumerate(F.CASES):
        if i % n != k - 1:
            continue
        path = F.state_path(data, c["name"])
        if not os.path.exists(path):
            report("ff6cases", False, "%s: no state (tools/ff6_cases.py make ROM)" % c["name"])
            continue
        try:
            text = harness(rom, out, ["load " + path, "wait 2"] + c["steps"], "case-" + c["name"])
        except RuntimeError as ex:
            report("ff6cases", False, "%s (%s): %s" % (c["name"], c["about"], ex))
            continue
        missing = [e for e in c.get("expect", []) if not re.search(e, text)]
        found = [e for e in c.get("never", []) if re.search(e, text)]
        report("ff6cases", not missing and not found, "%s (%s)%s%s" % (
            c["name"], c["about"], "; not shown: " + " | ".join(missing) if missing else "", "; shown: " + " | ".join(found) if found else ""))


REV1_NAME = "Final Fantasy III (USA) (Rev 1).sfc"


def ff6_rev1(rom, data, out):
    """Rev 1 (C0FA0464: only the battle code's banks differ from 1.0): the
    staged battles from states made with the Rev 1 ROM (tools/ff6_cases.py
    make REV1ROM --data ../test-data/rev1: the cases that start from a
    save; the ones on a 1.0 state made another way aren't there), and a
    battle soaked with every check. The ROM is looked for beside 1.0's."""
    sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
    import ff6_cases as F
    rev1 = os.path.join(os.path.dirname(rom), REV1_NAME)
    rdata = os.path.join(data, "rev1")
    if not os.path.exists(rev1):
        report("ff6rev1", False, "no %s beside the 1.0 ROM" % REV1_NAME)
        return
    ran = 0
    for c in F.CASES:
        path = F.state_path(rdata, c["name"])
        if "state" in c or c.get("fight", ("", "front"))[1] != "front":
            continue   # (on a 1.0 state; or a battle type the harness can only force on 1.0)
        if not os.path.exists(path):
            report("ff6rev1", False, "%s: no Rev 1 state (tools/ff6_cases.py make REV1ROM --data ../test-data/rev1)" % c["name"])
            continue
        try:
            text = harness(rev1, out, ["load " + path, "wait 2"] + c["steps"], "rev1-" + c["name"])
        except RuntimeError as ex:
            report("ff6rev1", False, "%s: %s" % (c["name"], ex))
            continue
        ran += 1
        missing = [e for e in c.get("expect", []) if not re.search(e, text)]
        found = [e for e in c.get("never", []) if re.search(e, text)]
        if missing or found:
            report("ff6rev1", False, "%s (%s)%s%s" % (c["name"], c["about"], "; not shown: " + " | ".join(missing) if missing else "", "; shown: " + " | ".join(found) if found else ""))
    report("ff6rev1", ran >= 30, "%d staged battles run on Rev 1 (their failures, if any, above)" % ran)
    walk = os.path.join(rdata, "final-fantasy-vi", "census-walk.state")
    if not os.path.exists(walk):
        report("ff6rev1", False, "no census-walk.state for Rev 1 (tools/ff6_census.py state REV1ROM --data ../test-data/rev1)")
        return
    try:
        text = harness(rev1, out, ["load " + walk, "wait 5", "ff6 fight 0x20", "ff6 soak 3000 7"], "rev1-soak")
    except RuntimeError:   # (a soak with failures exits 4: its log says which)
        text = open(os.path.join(out, "rev1-soak.log")).read()
    m = re.search(r"ff6 soak: (\d+ frames, \d+ taps \(\d+ taken, \d+ dropped before their last press\), \d+ pad presses), (\d+) failures", text)
    fails = re.findall(r"ff6 soak FAIL \(frame \d+\): (.*)", text)
    report("ff6rev1", m is not None and m.group(2) == "0", "a battle soaked on Rev 1: %s%s" % (m.group(1) if m else "didn't run", "; " + "; ".join(fails[:3]) if fails else ""))


def ff6_fresh(rom, data, out):
    """from power-on with no state and no save: the title, New Game, the
    opening's walk to Narshe and its first battle (Symphony of the Night's
    crash, #29, only showed from a fresh start): the commands page for
    Terra in her Magitek armour, then the battle soaked"""
    lines = ["wait 800", "tap A", "wait 60", "ff6 until battle 20000 UP", "until 7E7BCA:01 7E7BC2:05 max=1500", "ff6 page", "ff6 battlepic fresh", "shot fresh-game",
             "ff6 soak 3000 21", "ff6 part"]
    asan = os.path.exists(HARNESS_ASAN) and os.path.getmtime(HARNESS_ASAN) >= os.path.getmtime(os.path.join(REPO, "src", "ff6.c"))
    os.makedirs(out, exist_ok=True)
    script = os.path.join(out, "fresh.txt")
    with open(script, "w") as f:
        f.write("\n".join(lines) + "\n")
    r = subprocess.run([HARNESS_ASAN if asan else HARNESS, lib.CORE, rom, out, script], capture_output=True, text=True, env=dict(os.environ, **games.sanitizer_env()))
    text = r.stdout + r.stderr
    with open(os.path.join(out, "fresh.log"), "w") as f:
        f.write(text)
    m = re.search(r"ff6 until battle: there after (\d+) frames", text)
    page = re.search(r"ff6 page: (\w+)", text)
    cmds = re.findall(r'ff6 button: command \d "([^"]*)"', text)
    party = re.findall(r'ff6 fighter: \d "([^"]*)"', text)
    soak = re.search(r"ff6 soak: (\d+) frames, .* (\d+) failures", text)
    san = re.search(r"(ERROR: AddressSanitizer[^\n]*|runtime error:[^\n]*|ERROR: LeakSanitizer[^\n]*)", text)
    ok = r.returncode == 0 and m and page and page.group(1) == "commands" and "MagiTek" in cmds and len(party) == 3 and soak and soak.group(2) == "0" and not san
    report("ff6fresh", bool(ok), "power-on to Narshe's first battle in %s frames: page %s, commands %s, party %s; soak %s%s%s" % (
        m.group(1) if m else "?", page.group(1) if page else "?", cmds, party, "%s frames, %s failures" % soak.groups() if soak else "didn't run",
        ", with the sanitizers" if asan else "", "; " + san.group(1) if san else "" if r.returncode == 0 else "; exit %d" % r.returncode))


FF6_TOWER = "harness-finalf3-slot3-kefkas-tower"


FF6_WALK = "harness-ff3-3-slot3-all-characters"   # walking, four in the party


def ff6_dialogue(rom, data, out):
    """FF6-6: a tap moves the field's dialogue on, and only that (issue #78)"""
    sec = r"ff6 second: [^;]*; dialogue (waits for a button|not waiting) \(text (\w\w), keypress (\w\w), choices (\d+)\)"
    took = r"ff6 out: (the dialogue's A, taken|nothing)"
    # the opening's talk on the cliff, a page waiting: a tap is A; straight after the next page is up (the game still waits for A to be let go) too
    lines = [ff6_state(data, "reach-dialogue-wait"), "wait 30", "ff6 where", "peek 7E00C9 3", "ff6 out", "wait 4", "ff6 where", "until 7E00D3:02 max=600", "peek 7E00C9 3", "ff6 out",
             "wait 4", "ff6 where", "until 7E00D3:01 max=600", "ff6 where", "tap B", "wait 20", "ff6 where"]
    text = harness(rom, out, lines, "ff6dialogue")
    got, outs = re.findall(sec, text), re.findall(took, text)
    ptr = re.findall(r"peek 7E00C9: (\w\w \w\w \w\w)", text)
    ok = len(got) == 5 and got[0][0] == "waits for a button" and got[1][2] == "00" and got[2][2] == "00" and got[3][0] == "waits for a button" and got[4][0] == "waits for a button"
    ok = ok and outs == ["the dialogue's A, taken"] * 2 and len(ptr) == 2 and ptr[0] != ptr[1] and not re.search(r"^write ", text, re.M)
    report("ff6dialogue", ok, "the cliff's talk: a page waiting (keypress %s), a tap and the words go on (%s); a tap as the next page comes up is taken when the game asks (%s); B moves nothing; nothing written: %s" % (
        got[0][2] if got else "?", got[1][2] if len(got) > 1 else "?", got[2][2] if len(got) > 2 else "?", " / ".join(outs)))
    # a choice in the window (the Opera's lines): a tap does nothing, the pad still chooses; walking and the world map: nothing
    lines = [ff6_state(data, "reach-opera-prompt"), "wait 100", "ff6 where", "ff6 out", "wait 20", "ff6 where", "peek 7E056E 1", "tap DOWN", "wait 10", "peek 7E056E 1", "ff6 out",
             ff6_state(data, FF6_WALK), "wait 30", "ff6 where", "ff6 out", ff6_state(data, "harness-finalf3-slot2-world-map"), "wait 30", "ff6 where", "ff6 out"]
    text = harness(rom, out, lines, "ff6dialogue-not")
    got, outs = re.findall(sec, text), re.findall(took, text)
    sel = re.findall(r"peek 7E056E: (\w\w)", text)
    ok = len(got) == 4 and got[0] == got[1] and got[0][0] == "not waiting" and got[0][3] == "2" and sel == ["00", "01"] and outs == ["nothing"] * 4
    report("ff6dialogue", ok, "the Opera's choice (%s choices): a tap does nothing, the pad's Down moves the pointer (%s); walking and the world map: nothing (%s)" % (
        got[0][3] if got else "?", " > ".join(sel), " ".join(outs)))


def ff6_title(rom, data, out):
    """FF6-1: the logo held back till the game's own title has shown it
    (issue #77): from power-on, what the second screen is at every look"""
    sec = r"ff6 where: part ([\w ]+?), event (\w+),.*\nff6 second: (black|as usual)"
    # power-on, the splash and the title; A: New Game (no save), the narration and the cliff till the march; the march and after
    lines = ["ff6 where"]
    for _ in range(26):
        lines += ["wait 30", "ff6 where"]
    lines += ["tap A", "ff6 where"]
    for _ in range(280):
        lines += ["hold UP 28", "tap A", "ff6 where"]
    # (a folder of its own, emptied: a save the core left there from a run before would bring the load screen)
    fresh = os.path.join(out, "power-on")
    shutil.rmtree(fresh, ignore_errors=True)
    text = harness(rom, fresh, lines, "ff6title")
    got = re.findall(sec, text)
    title = got[:27]
    # (the logo comes in the march itself, the cutscene program again: at its first state, a look or two into it)
    lit = [i for i, g in enumerate(got) if g[2] == "as usual"]
    first = lit[0] if lit else len(got)
    before, after = got[27:first], got[first:]
    bad = [g for g in title + before if g[2] != "black"]
    light = [g for g in after if g[2] != "as usual"]
    ok = len(title) == 27 and len(before) > 100 and lit and got[first][0] == "other" and len(after) > 20 and not bad and not light and any(g[0] == "battle" for g in after)
    report("ff6title", bool(ok), "from power-on: no logo in %d of %d looks through the splash and the title, in %d of %d through New Game's narration and the cliff; the logo first in look %d, in the march (the program: %s), then in %d of %d (through the walk to the first battle)%s" % (
        len([g for g in title if g[2] == "black"]), len(title), len([g for g in before if g[2] == "black"]), len(before), first, got[first][0] if lit else "never",
        len([g for g in after if g[2] == "as usual"]), len(after), "; not black at %s %s" % bad[0][:2] if bad else ""))
    # the march's own start: black till its first state, the logo with it
    text = harness(rom, out, [ff6_state(data, "reach-before-march"), "wait 100", "ff6 where", "wait 150", "ff6 where", "wait 300", "ff6 where"], "ff6title-march")
    got = re.findall(sec, text)
    ok = [(g[0], g[2]) for g in got] == [("field", "black"), ("other", "as usual"), ("other", "as usual")]
    report("ff6title", ok, "a moment before the march: %s; in it: %s" % (got[0][2] if got else "?", ", ".join(g[2] for g in got[1:])))
    # with a save: black through the title, the game's load screen (the second screen's, FF6-4), then the party screen's turn
    save = os.path.join(data, "final-fantasy-vi", "zophar-ff3-3", "Ff3.srm")
    kept = os.path.join(out, "with-save")
    shutil.rmtree(kept, ignore_errors=True)
    lines = ["wait 400", "ff6 where", "wait 400", "ff6 where", "tap A", "ff6 until menu", "wait 60", "ff6 where", "wait 30", "tap A", "wait 90", "tap A", "ff6 until walk", "wait 120", "ff6 where"]
    got = re.findall(sec, harness(rom, kept, lines, "ff6title-save", env={"RETRODS_SAVE": save}))
    ok = [(g[0], g[2]) for g in got] == [("other", "black"), ("other", "black"), ("menu", "as usual"), ("field", "as usual")]
    report("ff6title", ok, "with a save: %s" % ", ".join("%s %s" % (g[0], g[2]) for g in got))
    # with control (a save loaded), in a battle, in the menu: as usual
    lines = [ff6_state(data, FF6_WALK), "wait 20", "ff6 where", "tap X", "wait 100", "ff6 where", ff6_state(data, FF6_SABIN), "wait 5", "ff6 where"]
    got = re.findall(sec, harness(rom, out, lines, "ff6title-later"))
    report("ff6title", [g[2] for g in got] == ["as usual"] * 3, "walking, in the menu and in a battle: %s" % ", ".join("%s %s" % (g[0], g[2]) for g in got))


def ff6_sky(rom, data, out):
    """FF6-8: the title's sky (issue #150). From power-on with no save,
    RetroDS's own drawing of the title's picture against the game's on the
    game's own lines after every frame (the harness's `ff6 titlerun`: the
    logo's band while the logo is up and the sprites' boxes left out): on
    from the title's fade in to its fade out and through all its states,
    never a pixel off, the palette followed through the lightning; not on
    in the splash before it or after it. The lightning's bolts: RetroDS's
    drawing of each of the game's own bolts (found in its sprite table) is
    the game's picture pixel for pixel, and its own bolts for the second
    screen (the Duo's lower one) come three times in four at most and are
    never out of the clouds. Then a title ended early (A while
    the logo is up): exact through its fade out, off after. A picture (the
    game's with the sky carried on 224 lines above and below) is kept in
    the output folder."""
    run = r"ff6 titlerun: (\d+) frames: on in (\d+) \(frames (\d+) to (\d+), states (\w+)\), exactly the game's in (\d+), (\d+) pixels differing in all \(the worst frame (\d+): (\d+)\), at least (\d+) pixels compared a frame, the palette changed in (\d+)"
    look = r"ff6 title: (on|off|starting) \(state"
    fresh = os.path.join(out, "power-on-sky")
    shutil.rmtree(fresh, ignore_errors=True)
    text = harness(rom, fresh, ["wait 500", "ff6 title", "ff6 titlerun 1610", "ff6 title sky-logo", "ff6 titlerun 3090", "ff6 title"], "ff6sky")
    runs = [[int(x, 16) if k == 4 else int(x) for k, x in enumerate(g)] for g in re.findall(run, text)]
    looks = re.findall(look, text)
    on, exact, differ = sum(r[1] for r in runs), sum(r[5] for r in runs), sum(r[6] for r in runs)
    states = 0
    for r in runs:
        states |= r[4]
    least = min([r[9] for r in runs] or [0])
    changed = sum(r[10] for r in runs)
    saved = len(re.findall(r"ff6 title [^\n]*\.png: ok", text))
    # (states 1 to $0B: the title's own; the logo's band and the copyright lines leave at least 100 of its 224 lines compared)
    ok = (len(runs) == 2 and looks == ["off", "on", "off"] and on >= 4300 and exact == on and differ == 0 and states == 0x0FFE
          and least >= 25600 and changed >= 1500 and saved == 1)
    # the bolts: RetroDS's drawing of the game's own bolts against the game's picture; RetroDS's own (the second screen's) kept to the clouds
    bolts = [[int(x) for x in g] for g in re.findall(r"ff6 titlerun bolts: the game's own: (\d+) found, (\d+) pictures of them drawn by RetroDS, (\d+) of (\d+) pixels exactly the game's; RetroDS's own: (\d+) started for (\d+) flashes, out of the clouds in (\d+) of their (\d+) frames", text)]
    found, pics, same, px = [sum(b[k] for b in bolts) for k in range(4)]
    started, flashes = (bolts[-1][4], bolts[-1][5]) if bolts else (0, 0)
    out_of, seen = sum(b[6] for b in bolts), sum(b[7] for b in bolts)
    okb = len(bolts) == 2 and found >= 50 and pics >= 200 and px >= 10000 and same == px and flashes >= 80 and 25 <= started <= flashes * 0.8 and out_of == 0 and seen >= 150
    report("ff6sky", bool(okb), "the bolts: %d of the game's own found, RetroDS's drawing of them exactly the game's in %d of %d pixels (%d pictures); its own on the second screen: %d for %d flashes, out of the clouds in %d of their %d frames" % (
        found, same, px, pics, started, flashes, out_of, seen))
    report("ff6sky", bool(ok), "from power-on: the title's sky on in %d frames (%s in the splash before, %s after), exactly the game's on its own lines in %d of them (%d pixels differing), at least %d pixels compared a frame, the palette changed in %d" % (
        on, looks[0] if looks else "?", looks[-1] if looks else "?", exact, differ, least, changed))
    early = os.path.join(out, "power-on-sky-early")
    shutil.rmtree(early, ignore_errors=True)
    text = harness(rom, early, ["wait 2400", "ff6 title", "ff6 titlerun 4 A", "ff6 titlerun 200", "ff6 title"], "ff6sky-early")
    runs = [[int(x, 16) if k == 4 else int(x) for k, x in enumerate(g)] for g in re.findall(run, text)]
    looks = re.findall(look, text)
    on, exact = sum(r[1] for r in runs), sum(r[5] for r in runs)
    # (the first look is the first frame read: "starting")
    ok = len(runs) == 2 and looks in (["on", "off"], ["starting", "off"]) and 10 <= on < 60 and exact == on
    report("ff6sky", bool(ok), "ended early with A: on for %d frames more (its fade out), exactly the game's in %d, then %s" % (on, exact, looks[-1] if looks else "?"))


def ff6_field(rom, data, out):
    """FF6-9: the opening narration's scenes (issue #151). From power-on
    with no save, New Game, and after every frame of the narration's four
    scenes and the talk on the mountaintop (the harness's `ff6 fieldrun`,
    A tapped once a second for the talk): RetroDS's own drawing of the
    field's picture against the game's on the game's own lines that show
    the map, with the map's people: never a pixel off; every sprite
    RetroDS works out from the object table in the game's own sprite table
    (the cliffs' one object with special graphics isn't drawn); and the
    mountaintop's armors as RetroDS stages them past the game's screen:
    no jump from one frame to the next, never over a tile nobody can
    stand on. The worst frame of each map is kept in the output folder."""
    line = (r"ff6 fieldrun map (\d+): frames \d+ to \d+ \((\d+), the narration's (\d+)\): exactly the game's in (\d+) \(backgrounds alone: \d+\), "
            r"(\d+) pixels differing of (\d+) compared \(backgrounds alone: \d+\), at least (\d+) a frame, the worst frame \d+: \d+ \| "
            r"sprites: (\d+) of RetroDS's (\d+) in the game's table, (\d+) of the game's (\d+) not RetroDS's, (\d+) objects not drawn \| .*? \| "
            r"the armors as staged: (\d+) frames, (\d+) jumps, over a tile nobody can stand on in (\d+)")
    fresh = os.path.join(out, "power-on-field")
    shutil.rmtree(fresh, ignore_errors=True)
    text = harness(rom, fresh, ["wait 800", "tap A", "wait 60", "ff6 fieldrun 7600 - field tap"], "ff6field")
    maps = {int(g[0]): [int(x) for x in g[1:]] for g in re.findall(line, text)}
    names = ((23, "the cliffs"), (20, "the town"), (244, "the castle"), (18, "the mountaintop"))
    ok, said = list(maps) == [n for n, _ in names], []
    for n, name in names:
        m = maps.get(n)
        if not m:
            ok = False
            continue
        frames, narr, exact, differ, compared, least, mine_in, mine, theirs_out, theirs, undrawn, staged, jumps, barred = m
        # (the cliffs: one object with special graphics, the game's own sprites for it; none of RetroDS's)
        ok = ok and frames >= 500 and narr == frames and exact == frames and differ == 0 and least >= 30000 and mine_in == mine and jumps == 0 and barred == 0
        ok = ok and (n == 23 or (theirs_out == 0 and undrawn == 0 and mine > 0)) and (n != 18 or staged >= 5000)
        said.append("%s %d of %d frames (%d pixels differing of %d), %d of its %d sprites the game's" % (name, exact, frames, differ, compared, mine_in, mine))
    m = maps.get(18, [0] * 14)
    report("ff6field", bool(ok), "from power-on, exactly the game's on its own lines: %s; the armors as staged: %d frames, %d jumps, over a tile nobody can stand on in %d" % (
        "; ".join(said) if said else "no scene found", m[11], m[12], m[13]))


def ff6_scenes(rom, data, out):
    """FF6-5: when the party screen shows. From power-on through New Game
    and the opening (an event script runs all the way to Narshe): never,
    though the party is already in memory; on a save where the player has
    control: at once; and with a scene's event pointer poked in on that
    save (the harness only): still there after five seconds, gone after
    ten, back when control returns."""
    lines = ["wait 800", "tap A", "wait 60"]
    for _ in range(12):
        lines += ["hold UP 40", "tap A", "wait 80", "ff6 where"]
    text = harness(rom, out, lines, "scenes-opening")
    got = re.findall(r"ff6 where: part (\w+).*?event (\w+).*?party of (\d).*?the party screen (shows|doesn't show)", text)
    bad = [g for g in got if g[3] == "shows"]
    report("ff6scenes", len(got) == 12 and not bad and any(g[2] != "0" for g in got), "the opening: %d looks, the party screen up in %d (a party of %s in memory, event %s)" % (
        len(got), len(bad), got[-1][2] if got else "?", got[-1][1] if got else "?"))
    walk = ff6_state(data, "harness-ff3-3-slot3-all-characters")
    lines = [walk, "wait 10", "ff6 where",
             "poke 7E00E5 2 9878", "poke 7E00E7 1 CC"]   # (an event pointer as the opening's: the game is not run on from here)
    text = harness(rom, out, lines + ["ff6 where"], "scenes-walk")
    got = re.findall(r"ff6 where: .*?control (yes|no) \(a scene for (\d+) frames\), the party screen (shows|doesn't show)", text)
    ok = len(got) == 2 and got[0] == ("yes", "0", "shows") and got[1][0] == "no"
    report("ff6scenes", ok, "a save with control: %s; with an event pointer poked in: control %s" % (
        "the party screen shows" if got and got[0][2] == "shows" else "NO party screen", got[1][0] if len(got) > 1 else "?"))
    # the world map's own test ($E7 bit 0: an event script running): a save standing on it
    text = harness(rom, out, [ff6_state(data, "harness-finalf3-slot2-world-map"), "wait 10", "ff6 where"], "scenes-world")
    got = re.findall(r"ff6 where: part world map, .*?control (yes|no) .*?the party screen (shows|doesn't show)", text)
    report("ff6scenes", got == [("yes", "shows")], "a save on the world map: %s" % ("control, the party screen shows" if got == [("yes", "shows")] else "NOT as expected: %s" % (got or text[-200:])))
    # walking on the world map isn't a scene (two steps held, looked at mid-step)
    text = harness(rom, out, [ff6_state(data, "harness-finalf3-slot2-world-map"), "wait 10", "ff6 where", "hold LEFT 40", "ff6 where", "hold DOWN 40", "ff6 where"], "scenes-world-walk")
    got = re.findall(r"ff6 where: part world map, .*?control (yes|no) \(a scene for (\d+) frames\)", text)
    report("ff6scenes", len(got) == 3 and all(g == ("yes", "0") for g in got), "walking on the world map: control in %d of %d looks (a scene for %s frames at most)" % (
        sum(g[0] == "yes" for g in got), len(got), max([int(g[1]) for g in got] or [0])))
    # a scripted airship flight is one: the descent onto Kefka's Tower (its
    # event's own lines from "Right. We're going in!", CA/01A8, started as the
    # field starts an event; the harness only), looked at every frame
    lines = [ff6_state(data, FF6_TOWER), "wait 10", "ff6 where", "ff6 event CA01A8"]
    for _ in range(4):
        lines += ["tap A", "wait 28"]
    for _ in range(130):
        lines += ["wait 1", "ff6 where"]
    text = harness(rom, out, lines, "scenes-flight")
    got = re.findall(r"ff6 where: part world map, .*?control (yes|no) \(a scene for (\d+) frames\)", text)
    counts = [int(g[1]) for g in got]
    ok = len(got) > 40 and all(g[0] == "no" for g in got) and counts == sorted(counts) and counts[0] > 100
    report("ff6scenes", ok, "a scripted airship flight (the descent onto Kefka's Tower): %d looks on the world map, control in %d; the scene's count goes on from the field's (%s to %s)" % (
        len(got), sum(g[0] == "yes" for g in got), counts[0] if counts else "?", counts[-1] if counts else "?"))
    # FF6-4: the menu program running the ending's cinematics isn't a menu.
    # The ending can't be reached here (no save near it), so its marks are
    # put in by hand, the harness only: the menu program's NMI handler
    # ($1501: C3/1387) and the event pointer on a $BA command (any byte BA
    # in the event scripts' bank does: the function reads that one byte)
    d = open(rom, "rb").read()
    d = d[512:] if len(d) % 1024 == 512 else d
    ba = next(a for a in range(0x0A0000, 0x0AFFFF) if d[a] == 0xBA)
    other = next(a for a in range(0x0A0000, 0x0AFFFF) if d[a] != 0xBA)
    seen = []
    for a in (ba, other):
        text = harness(rom, out, [walk, "wait 10", "poke 7E1501 2 1387", "poke 7E1503 1 C3", "poke 7E12E5 2 %04X" % (a & 0xFFFF), "poke 7E12E7 1 CA", "ff6 where"], "scenes-ending")
        seen.append("the ending's cinematics" in text and "part menu" in text)
    report("ff6scenes", seen == [True, False], "the menu program with the event pointer on command BA: %s; on another command: %s" % (
        "taken for the ending" if seen[0] else "NOT taken for the ending", "a menu" if not seen[1] else "taken for the ending too"))



def ff6_ending(rom, data, out):
    """FF6-4: the game's real ending, reached without playing: on a save in
    Kefka's Tower the field's event pointer is put on the ending's event
    (CA/1379, GameEnding; the harness only), which hands over to the menu
    program for the cinematics within a few frames. Every look taken while
    the menu program runs them must say so, and the party screen never
    shows."""
    lines = [ff6_state(data, FF6_TOWER), "wait 10", "poke 7E00E1 1 00", "poke 7E00E5 2 1379", "poke 7E00E7 1 CA"]
    for _ in range(25):
        lines += ["tap A", "wait 120", "ff6 where"]
    text = harness(rom, out, lines, "ending")
    rows = text.split("ff6 where: ")
    menu = [k for k, r in enumerate(rows) if r.startswith("part menu")]
    told = [k for k in menu if "the ending's cinematics" in rows[k - 1]]
    shown = [r for r in rows if "the party screen shows" in r]
    report("ff6ending", len(menu) >= 5 and told == menu and not shown,
           "the ending's event from a save in Kefka's Tower, 3000 frames: the menu program running in %d looks, taken for the ending's cinematics in %d; the party screen shown in %d" % (
               len(menu), len(told), len(shown)))


def ff6_final(rom, data, out):
    """The final battle the game's own way, without playing: from a save
    in Kefka's Tower the event pointer goes to the order menu (CA/0F4B,
    command $9D), START accepts the order, then to the battle command
    (CA/0F6D: battle 101). The battle is soaked with both detectors; the
    harness sets the monsters' HP to 1 % before each soak so the game's own
    script changes the battle (formation $1D7 to $200, $201, $202) and
    Kefka speaks. No soak may fail, every tier must be seen, his dialogue
    must be uncovered, and the battle must end."""
    lines = [ff6_state(data, FF6_TOWER), "wait 10", "poke 7E00E5 2 0F4B", "poke 7E00E7 1 CA", "wait 120", "ff6 where",
             "tap START", "wait 90", "poke 7E00E1 1 00", "poke 7E00E5 2 0F6D", "poke 7E00E7 1 CA", "wait 430", "ff6 episodes fin"]
    for k in range(12):
        lines += ["poke 7E3BF4 2 270F", "poke 7E3BF6 2 270F", "poke 7E3BF8 2 270F", "poke 7E3BFA 2 270F",
                  "ff6 monhp 1", "ff6 soak 2400 %d" % (301 + k), "peek 7E11E0 2", "ff6 page", "ff6 part"]
    text = harness(rom, out, lines, "final")
    order = "part menu" in text.split("ff6 where: ")[1] if "ff6 where: " in text else False
    soaks = re.findall(r"ff6 soak: (\d+) frames, .*? (\d+) failures", text)
    tiers = []
    for lo, hi in re.findall(r"peek 7E11E0: (\w\w) (\w\w)", text):
        f = "$%s%s" % (hi, lo)
        if f not in tiers:
            tiers.append(f)
    diffs = [sum(int(n) for n in d) for d in re.findall(r"the party (\d+), the commands (\d+), the enemies (\d+), the open list (\d+) differences that held", text)]
    dlg = re.findall(r"ff6 episode \d+: formation 0202 [^\n]*dialogue (\d+)", text)
    over = [e for e in re.findall(r"ff6 episode \d+: [^\n]*", text) if "over a dialogue" in e or "ordinary turn" in e]
    ended = "the battle ended" in text and text.rstrip().split("ff6 part: ")[-1].startswith("field")
    bad = [s for s in soaks if s[1] != "0"]
    # the lineup: who fell in one formation is replaced from the reserves in the next (the game's own; the page's party follows)
    lineup = {}
    for lo, hi, block in re.findall(r"peek 7E11E0: (\w\w) (\w\w)\nff6 page: [^\n]*\n((?:ff6 (?:button|fighter)[^\n]*\n)*)", text):
        who = re.findall(r'ff6 fighter: \d "([^"]+)" hp (\d+)/', block)
        if len(who) == 4:
            lineup["$%s%s" % (hi, lo)] = who
    names = {f: [w[0] for w in who] for f, who in lineup.items()}
    first, last = names.get("$01D7"), names.get("$0202")
    fallen = [w[0] for w in lineup.get("$0200", []) if w[1] == "0"]
    swapped = bool(first and last and first != last and fallen and all(n not in names.get("$0201", fallen) for n in fallen))
    report("ff6final", swapped, "the lineup: %s; fallen in $0200: %s, in the next formation's party: %s" % (
        "; ".join("%s %s" % (f, ", ".join(n)) for f, n in names.items()), ", ".join(fallen) or "nobody",
        ", ".join(n for n in fallen if n in names.get("$0201", [])) or "none of them (replaced from the reserves)"))
    ok = order and soaks and not bad and tiers == ["$01D7", "$0200", "$0201", "$0202"] and any(int(d) > 300 for d in dlg) and not over and ended and diffs and not sum(diffs)
    report("ff6final", bool(ok), "the order menu %s; the final battle's formations %s; %d soaks, %d with failures; Kefka's dialogue uncovered for %s frames; %s%s" % (
        "a menu" if order else "NOT taken for a menu", ", ".join(tiers), len(soaks), len(bad), max([int(d) for d in dlg] or [0]),
        "the battle ended" if ended else "the battle did NOT end", "; the game's text against RetroDS's: %d differences that held" % sum(diffs)))


def ff6_timing(rom, data, out):
    """FF6-5's timings on real scenes, reached the game's own way and
    looked at every frame. (1) The scenario choice (a save at it): Mog walks
    to Locke and A picks his scenario, a scene of narration and a walk into
    South Figaro: the party screen stays for the scene's first 600 frames,
    the logo from then, the party screen back in the very look control
    returns. (2) Sabin's scenario: nobody in the party during its narration
    (the logo), the party screen when he stands on the world map. (3) A Tent
    used on the world map from the game's menu (the harness puts one first
    in the inventory): a scene under ten seconds through the tent's own map
    and back, the party screen up throughout."""
    where = r"ff6 where: part ([\w ]+), .*?party of (\d), control (yes|no) \(a scene for (\d+) frames\), the party screen (shows|doesn't show)"
    split = ff6_state(data, "harness-ff3-3-slot1-scenario-split")

    def run(tag, walk, n):
        lines = [split, "wait 10", "ff6 where"] + walk + ["wait 8"]
        for _ in range(n):
            lines += ["tap A"] + ["wait 1", "ff6 where"] * 27
        return re.findall(where, harness(rom, out, lines, tag))

    got = run("timing-locke", ["hold LEFT 48", "wait 4", "hold DOWN 6"], 45)
    scene = [g for g in got if g[2] == "no"]
    early = [g for g in scene if int(g[3]) < 600]
    late = [g for g in scene if int(g[3]) >= 600]
    last = max([k for k, g in enumerate(got) if g[2] == "no"] or [0])
    back = got[last + 1] if last + 1 < len(got) else None
    ok = early and late and all(g[4] == "shows" for g in early) and all(g[4] != "shows" for g in late) and back and back[2] == "yes" and back[4] == "shows"
    report("ff6timing", bool(ok), "Locke's scenario: the party screen through the scene's first 600 frames (%.1f s; shown in %d of %d looks), the logo for the next %d frames (%.1f s), the party screen %s" % (
        600 / 60.1, sum(g[4] == "shows" for g in early), len(early), len(late), len(late) / 60.1,
        "back in the look control returns" if back and back[2] == "yes" and back[4] == "shows" else "NOT back with control"))
    got = run("timing-sabin", ["hold RIGHT 48", "wait 4", "hold DOWN 6"], 25)
    none = [g for g in got if g[1] == "0"]
    world = [g for g in got if g[0] == "world map" and g[2] == "yes"]
    ok = none and all(g[4] != "shows" for g in none) and world and all(g[4] == "shows" for g in world)
    report("ff6timing", bool(ok), "Sabin's scenario: nobody in the party for %d frames, the party screen up in %d of them; on the world map with control %d looks, shown in %d" % (
        len(none), sum(g[4] == "shows" for g in none), len(world), sum(g[4] == "shows" for g in world)))
    # (4) the way into Kefka's Tower, the game's own: the airship lifted off
    # (its wheel's event, CA/F58D), B over the tower (the world map's own
    # event: the airship goes down), "Right. We're going in!" on the deck,
    # the party selection (one character put in each group by the pad),
    # the scene that follows, the first group standing in the tower
    lines = [ff6_state(data, "harness-ff3-3-slot3-all-characters"), "wait 10", "ff6 where", "ff6 event CAF58D"] + ["wait 1", "ff6 where"] * 300 + ["tap B"] + ["wait 1", "ff6 where"] * 300 + ["tap A"] + ["wait 1", "ff6 where"] * 200
    for key in ["A", "DOWN", "DOWN", "A", "UP", "A", "DOWN", "RIGHT", "RIGHT", "A", "UP", "A", "DOWN", "RIGHT", "RIGHT", "A", "START"]:
        lines += ["tap %s" % key] + ["wait 1", "ff6 where"] * 24
    for _ in range(40):
        lines += ["tap A"] + ["wait 1", "ff6 where"] * 29
    got = re.findall(where, harness(rom, out, lines, "timing-tower"))
    down = [g for g in got[300:420] if g[0] == "world map" and g[2] == "no"]
    menu = [g for g in got if g[0] == "menu"]
    after = got[max(k for k, g in enumerate(got) if g[0] == "menu") + 1:] if menu else []
    early = [g for g in after if g[2] == "no" and int(g[3]) < 600]
    late = [g for g in after if g[2] == "no" and int(g[3]) >= 600]
    back = [g for g in after if g[2] == "yes"]
    ok = (len(down) > 30 and len(menu) > 300 and all(g[4] != "shows" for g in menu) and early and all(g[4] == "shows" for g in early)
          and late and all(g[4] != "shows" for g in late) and back and all(g[4] == "shows" for g in back) and back[0][0] == "field")
    report("ff6timing", bool(ok), "into Kefka's Tower from the airship: the airship going down, %d looks without control; the party selection %d looks (the menu below, never the party screen); after it the party screen for %d frames till the scene is ten seconds old, the logo for %d (%.1f s), the party screen back in the tower with control: %s" % (
        len(down), len(menu), len(early), len(late), len(late) / 60.1, "yes" if back and back[0][4] == "shows" else "NO"))
    lines = [ff6_state(data, "harness-finalf3-slot2-world-map"), "wait 10", "poke 7E1869 1 F7", "poke 7E1969 1 03", "ff6 where",
             "tap X", "wait 90", "tap A", "wait 40", "tap A", "wait 20", "tap A", "wait 20", "tap A"] + ["wait 1", "ff6 where"] * 900
    got = [g for g in re.findall(where, harness(rom, out, lines, "timing-tent")) if g[0] in ("field", "world map")]   # (not the menu's last frames)
    scene = [int(g[3]) for g in got if g[2] == "no"]
    ok = scene and 300 < max(scene) < 600 and all(g[4] == "shows" for g in got) and got[-1][0] == "world map" and got[-1][2] == "yes" and any(g[0] == "field" for g in got)
    report("ff6timing", bool(ok), "a Tent on the world map: a scene of %d frames (%.1f s) through the tent's map and back, the party screen up in %d of %d looks, control on the world map at the end: %s" % (
        max(scene or [0]), max(scene or [0]) / 60.1, sum(g[4] == "shows" for g in got), len(got), got[-1][2] if got else "?"))


def ff6_swap(rom, data, out):
    """FF6-5: Y on the field changes to the next of the player's parties
    (a save in Kefka's Tower, three parties). Each press: a short event of
    the game's own, the party screen up in every look, and a different
    party read afterwards; three presses come back to the first."""
    lines = [ff6_state(data, FF6_TOWER), "wait 10", "ff6 where", "ff6 menu swap0"]
    for k in range(3):
        lines += ["tap Y"] + ["wait 1", "ff6 where"] * 150 + ["ff6 menu swap%d" % (k + 1)]
    text = harness(rom, out, lines, "swap")
    parties = [tuple(re.findall(r"\[\d\] char (\d+)", line)) for line in re.findall(r"ff6 menu [^\n]*", text)]
    looks = re.findall(r"ff6 where: part (\w+), .*?control (yes|no) \(a scene for (\d+) frames\), the party screen (shows|doesn't show)", text)
    hidden = [g for g in looks if g[3] != "shows"]
    scenes = max([int(g[2]) for g in looks] or [0])
    ok = len(parties) == 4 and len(set(parties[:3])) == 3 and parties[3] == parties[0] and all(len(q) == 4 for q in parties) and len(looks) == 451 and not hidden and scenes < 60
    report("ff6swap", ok, "Y in Kefka's Tower, three presses: the parties read %s; back to the first: %s; the party screen up in %d of %d looks (the longest the game held control back: %d frames)" % (
        " / ".join(",".join(q) for q in parties[:3]), "yes" if len(parties) == 4 and parties[3] == parties[0] else "NO", len(looks) - len(hidden), len(looks), scenes))


FF6_WALK = "harness-ff3-3-slot3-all-characters"
FF6_WHERE = r"ff6 where: part ([\w ]+), .*?party of (\d), control (yes|no) \(a scene for (\d+) frames\), the party screen (shows|doesn't show)"


def ff6_looks(n, keys=None):
    return [("hold %s 1" % keys) if keys else "wait 1", "ff6 where"] * n


def ff6_vehicles(rom, data, out):
    """FF6-5 through the world map's vehicles (Mode 7), looked at every
    frame. A chocobo: the stable's own event from its Yes (CA/7A41: 80 GP,
    the ride out of the stable, the world map on the chocobo), ridden, B to
    get off. The airship: the wheel's own lift-off (CA/F58D), flown, X back
    to its deck. Both started as the field starts an event (the harness
    only). The party screen must be up in every look: no scene here is ten
    seconds long, and the rides themselves are the player's."""
    lines = [ff6_state(data, FF6_WALK), "wait 10", "ff6 where", "ff6 event CA7A41"] + ff6_looks(500) + ff6_looks(200, "A") + ff6_looks(100, "LEFT") + ["tap B"] + ff6_looks(200) + ff6_looks(60, "DOWN")
    got = re.findall(FF6_WHERE, harness(rom, out, lines, "vehicles-chocobo"))
    ride = [g for g in got[430:800] if g[0] == "world map" and g[2] == "yes"]
    ok = len(got) == 1061 and all(g[4] == "shows" for g in got) and len(ride) > 300 and got[-1][0] == "world map" and got[-1][2] == "yes" and max(int(g[3]) for g in got) < 600
    report("ff6vehicles", ok, "a chocobo from the stable, ridden and left with B: the party screen up in %d of %d looks; the longest scene %d frames; riding with control in %d looks; on foot with control at the end: %s" % (
        sum(g[4] == "shows" for g in got), len(got), max([int(g[3]) for g in got] or [0]), len(ride), got[-1][2] if got else "?"))
    lines = [ff6_state(data, FF6_WALK), "wait 10", "ff6 where", "ff6 event CAF58D"] + ff6_looks(300) + ff6_looks(200, "A") + ff6_looks(120, "LEFT") + ["tap X"] + ff6_looks(240)
    got = re.findall(FF6_WHERE, harness(rom, out, lines, "vehicles-airship"))
    fly = [g for g in got[200:620] if g[0] == "world map" and g[2] == "yes"]
    ok = len(got) == 861 and all(g[4] == "shows" for g in got) and len(fly) > 400 and got[-1][0] == "field" and got[-1][2] == "yes" and max(int(g[3]) for g in got) < 600
    report("ff6vehicles", ok, "the airship: lift-off, flown, X to its deck: the party screen up in %d of %d looks; the longest scene %d frames; flying with control in %d looks; on the deck with control at the end: %s" % (
        sum(g[4] == "shows" for g in got), len(got), max([int(g[3]) for g in got] or [0]), len(fly), got[-1][2] if got else "?"))


def ff6_countdown(rom, data, out):
    """FF6-2 and FF6-5 with one of the game's countdowns running: the
    Floating Continent's (its event's own two timer commands, CA/E3F5,
    started as the field starts an event; the harness only). In a battle
    the game writes the time left on its enemy window's last line, under
    the party's list: the page must show the same (a second either way),
    through a soak with both detectors. Walking, the party screen's Time is
    the countdown's minutes and seconds, as the game's menu shows then."""
    lines = [ff6_state(data, "census-walk"), "wait 10", "ff6 event CAE3F5", "wait 30", "ff6 where", "ff6 fight 0x20 front", "ff6 trace 150", "ff6 text", "ff6 page",
             "ff6 soak 1200 77", "ff6 page"]
    text = harness(rom, out, lines, "countdown-battle")
    shown = re.findall(r"ff6 countdown: the page (\d+):(\d\d), the game's window (\d+):(\d\d)", text)
    off = [abs((int(a) * 60 + int(b)) - (int(c) * 60 + int(d))) for a, b, c, d in shown]
    soak = re.search(r"ff6 soak: (\d+) frames, .* (\d+) failures", text)
    diffs = re.findall(r"the party (\d+), the commands (\d+), the enemies (\d+), the open list (\d+) differences that held", text)
    ok = len(shown) == 2 and max(off) <= 1 and int(shown[0][0]) == 5 and soak and soak.group(2) == "0" and diffs and not sum(int(n) for n in diffs[0]) and "ff6 text: DIFFERS" not in text
    report("ff6countdown", bool(ok), "a battle with the Floating Continent's countdown running: the page shows %s where the game's window has %s; a soak of %s frames, %s failures, %s text differences that held" % (
        " then ".join("%s:%s" % (a, b) for a, b, c, d in shown) or "NOTHING", " then ".join("%s:%s" % (c, d) for a, b, c, d in shown) or "?",
        soak.group(1) if soak else "?", soak.group(2) if soak else "?", sum(int(n) for n in diffs[0]) if diffs else "?"))
    # the Opera's five minutes (the rafters; its event's timer command, CA/BA02): the same on the page
    lines = [ff6_state(data, "census-walk"), "wait 10", "ff6 event CABA02", "wait 30", "ff6 fight 0x20 front", "ff6 trace 150", "ff6 text", "ff6 page"]
    text = harness(rom, out, lines, "countdown-opera")
    shown = re.findall(r"ff6 countdown: the page (\d+):(\d\d), the game's window (\d+):(\d\d)", text)
    ok = len(shown) == 1 and shown[0][0] == "4" and abs(int(shown[0][1]) - int(shown[0][3])) <= 1 and "ff6 text: DIFFERS" not in text
    report("ff6countdown", ok, "the Opera's countdown in a battle: the page %s, the game's window %s" % (
        "%s:%s" % shown[0][:2] if shown else "NOTHING", "%s:%s" % shown[0][2:] if shown else "?"))
    lines = [ff6_state(data, "harness-finalf3-slot1-floating-continent"), "wait 10", "ff6 menu cd0", "ff6 event CAE3F5", "wait 200", "peek 7E1189 2", "ff6 menu cd1"]
    text = harness(rom, out, lines, "countdown-walk")
    times = re.findall(r"ff6 menu [^\n]*; time (\d+):(\d\d);", text)
    left = re.search(r"peek 7E1189: (\w\w) (\w\w)", text)
    frames = int(left.group(2) + left.group(1), 16) if left else 0
    want = ("%d" % (frames // 60 // 60), "%02d" % (frames // 60 % 60))
    ok = len(times) == 2 and times[1] == want and times[0] != times[1] and want[0] == "5"
    report("ff6countdown", ok, "walking: the party screen's Time %s before, %s with the countdown running (%d frames left: the game's menu shows %s:%s)" % (
        ":".join(times[0]) if times else "?", ":".join(times[1]) if len(times) > 1 else "?", frames, want[0], want[1]))


def ff6_march(rom, data, out):
    """FF6-7, from power-on with no state and no save: New Game and the
    opening by the pad (A through the cliff's talk), then the march left to
    run. RetroDS's own Mode 7 drawing of the game's ground against the
    game's picture, on the game's own lines 150 to 223 (below the haze),
    every frame through the fade in, twenty frames of the middle and the
    whole fade out: it must be the game's picture pixel for pixel but for
    the armors and the snow (sprites: about a tenth of those lines), so
    never under 85 %, and all of it while both are black. Not on before the
    march, nor after it. The pictures (the game's with the ground carried
    on 224 lines below) are kept in the output folder."""
    lines = ["wait 800", "tap A", "wait 60"]
    for _ in range(99):
        lines += ["tap A", "wait 58"]
    lines += ["ff6 march", "wait 255"]
    lines += ["wait 1", "ff6 march"] * 45 + ["ff6 march march-start", "wait 2700"]
    lines += ["wait 1", "ff6 march"] * 20 + ["ff6 march march-middle", "wait 4195"]
    lines += ["ff6 march march-end"] + ["wait 1", "ff6 march"] * 70 + ["ff6 part"]
    text = harness(rom, out, lines, "march")
    looks = re.findall(r"ff6 march: (on|off|starting) \(state (\w\w), centre [-\d]+,[-\d]+, brightness (\w\w)\)(?:\nff6 march: the game's lines 150 to 223 drawn by RetroDS: \d+ of \d+ pixels exactly the game's \((\d+\.\d)%\))?", text)
    on = [g for g in looks if g[0] == "on"]
    pct = [float(g[3]) for g in on if g[3]]
    states = []
    for g in on:
        if g[1] not in states:
            states.append(g[1])
    fade = sorted(set(g[2] for g in on if g[1] == "FF"))
    first_on = next((k for k, g in enumerate(looks) if g[0] == "on"), -1)
    last_on = max([k for k, g in enumerate(looks) if g[0] == "on"] or [-1])
    before = looks[:first_on]
    after = looks[last_on + 1:]
    saved = len(re.findall(r"ff6 march [^\n]*\.png: ok", text))
    ok = (len(on) > 120 and len(pct) == len(on) and min(pct) >= 85.0 and max(pct) == 100.0 and states == ["01", "02", "03", "FF"] and len(fade) >= 12
          and before and all(g[0] != "on" for g in before) and len(after) >= 5 and all(g[0] == "off" for g in after) and saved == 3
          and text.rstrip().endswith("ff6 part: field"))
    report("ff6march", bool(ok), "from power-on to the march: RetroDS's ground on in %d looks (the march's states %s), the game's own lines its picture pixel for pixel in %.1f to %.1f %% of them (the rest the armors and the snow); %d steps of brightness followed through the fade out; off in the %d looks before and the %d after" % (
        len(on), ", ".join(states), min(pct or [0]), max(pct or [0]), len(fade), len(before), len(after)))


def ra_version(rom, data, out):
    """what the app says when RetroAchievements' set doesn't support the
    player's version (issue #79: Final Fantasy III 1.0, whose set needs Rev
    1): the app headless against tools/ra_mock.py, answering as the server
    did on the Duo. 1.0 as it answered (a stand-in game titled "Unsupported
    Game Version (...)"), the same with only the warning achievement saying
    so, and Rev 1 with a set: the first two say the version isn't
    supported (not "no achievements yet"), the third loads its set."""
    import socket
    sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
    import look
    rev1 = os.path.join(os.path.dirname(rom), REV1_NAME)
    for mode, game in (("unsupported", rom), ("warning-only", rom), ("supported", rev1)):
        if not os.path.exists(game):
            report("raversion", False, "%s: no %s" % (mode, game))
            continue
        with socket.socket() as sk:
            sk.bind(("127.0.0.1", 0))
            port = sk.getsockname()[1]
        srv = subprocess.Popen([sys.executable, os.path.join(REPO, "tools", "ra_mock.py"), "--mode", mode, "--port", str(port)],
                               stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True)
        try:
            for _ in range(50):
                try:
                    socket.create_connection(("127.0.0.1", port), timeout=0.2).close()
                    break
                except OSError:
                    time.sleep(0.1)
            r = look.run(game, "fresh", "240 SHOT:notice", out=os.path.join(out, mode), paced=True,
                         settings={"ra_host": "http://127.0.0.1:%d" % port, "ra_username": "Test", "ra_password": "x"})
        finally:
            srv.terminate()
        said = "the set doesn't support this version" in r["log"]
        loaded = re.search(r"^ra: Final Fantasy VI \(game 341\)", r["log"], re.M) is not None
        ok = (said and not loaded) if mode != "supported" else (loaded and not said)
        report("raversion", ok, "%s: %s" % (mode, "says the version isn't supported" if said else
                                             "the set loaded" if loaded else "neither in the log"))


CHECKS = {
    "raversion": ("ff6", ra_version),
    "ff6party": ("ff6", ff6_party),
    "ff6menus": ("ff6", ff6_menus),
    "ff6acts": ("ff6", ff6_acts),
    "ff6pad": ("ff6", ff6_pad),
    "ff6states": ("ff6", ff6_states),
    "ff6taps": ("ff6", ff6_taps),
    "ff6soak": ("ff6", ff6_soak),
    "ff6cases": ("ff6", ff6_cases),
    "ff6fresh": ("ff6", ff6_fresh),
    "ff6scenes": ("ff6", ff6_scenes),
    "ff6rev1": ("ff6", ff6_rev1),
    "ff6dialogue": ("ff6", ff6_dialogue),
    "ff6title": ("ff6", ff6_title),
    "ff6sky": ("ff6", ff6_sky),
    "ff6field": ("ff6", ff6_field),
    "ff6ending": ("ff6", ff6_ending),
    "ff6timing": ("ff6", ff6_timing),
    "ff6swap": ("ff6", ff6_swap),
    "ff6vehicles": ("ff6", ff6_vehicles),
    "ff6countdown": ("ff6", ff6_countdown),
    "ff6march": ("ff6", ff6_march),
    "ff6final": ("ff6", ff6_final),
}
