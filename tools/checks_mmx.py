"""Mega Man X's checks (tools/check_games.py runs them), in a file of their
own so that a change here runs their own cases, not every game's
(tools/regress_changed.py, #215).

Mega Man X (docs/games/mega-man-x.md; test-data/mega-man-x), each in 1.0 and
1.1:
  mmxown      MMX-2, 3, 4, 11: the page's pieces put together as the game has
              them are the game's own weapons screen, pixel for pixel: each
              weapon in use, every energy, each Sub Tank's level, every cap
              with its health, all sixteen armors, each number of lives,
              weapons taken away
  mmxtap      MMX-5: from every weapon to every other, with all of them and
              with some: the buttons a tap presses, pressed, end on it, by the
              shorter way; and what the game's own code says of when it switches
  mmxscreens  MMX-1, 6, 7: what the second screen shows from the title through
              a stage, out of it, the weapon won, X lost, the game over; the
              logo the title screen's own
"""
import os
import re

import numpy as np

from check_lib import harness, png, report

MMX = "mega-man-x"
VERSIONS = (("1.0", ".sfc", ""), ("1.1", " (Rev 1).sfc", "-1.1"))
FULL = 28


def versions(rom):
    """[(its name, its ROM, its states' ending)] of those the owner has"""
    out = [(n, rom[:-4] + tail, st) for n, tail, st in VERSIONS]
    for n, r, _ in out:
        if not os.path.exists(r):
            print("mmx skip %s (no ROM)" % n)
    return [v for v in out if os.path.exists(v[1])]


def poke(address, *values):
    return ["poke 7E%04X 1 %02X" % (address + i, v) for i, v in enumerate(values)]


def own_moments():
    """{name: the writes that make it}, from a stage with everything"""
    m = {}
    for i in range(9):   # each weapon in use, each with an energy of its own
        m["weapon%d" % i] = poke(0x0BDB, 2 * i) + [x for k in range(8) for x in poke(0x1F88 + 2 * k, 0x40 | (i * 8 + k) % (FULL + 1))]
    for i in range(0, 16, 4):
        m["tanks%d" % i] = [x for k in range(4) for x in poke(0x1F83 + k, 0x80 | min(15, i + k))]
    m["tank-gap"] = poke(0x1F83, 0x8E, 0x00, 0x83, 0x80)
    for i, cap in enumerate(range(16, 33, 2)):
        for left in (cap, cap - 1, cap // 2, 1 + i % 4):
            m["health%d-%d" % (left, cap)] = poke(0x1F9A, cap) + poke(0x0BCF, left)
    for i in range(16):
        m["armor%X" % i] = poke(0x1F99, i) + poke(0x1F80, i % 10) + poke(0x0BDB, 2 * (i % 9))
    m["none"] = [x for k in range(8) for x in poke(0x1F88 + 2 * k, 0)]
    m["some"] = [x for k in (0, 3, 4, 7) for x in poke(0x1F88 + 2 * k, 0)]
    m["no-escape"] = poke(0x1F98, 0)
    return m


def mmx_own(rom, data, out):
    for name, r, st in versions(rom):
        o = os.path.join(out, name)
        moments, lines = own_moments(), []
        for k, writes in moments.items():
            lines += ["load %s/%s/stage-all-weapons%s.state" % (data, MMX, st), "wait 5"] + writes
            lines += ["tap START", "wait 90", "shot game-" + k, "mmx own own-" + k]
        harness(r, o, lines, "own")
        bad = []
        for k in moments:
            # (the core gives a colour's five bits a hair otherwise; the console's last line is the backdrop's)
            a, b = png("%s/game-%s.png" % (o, k))[:223], png("%s/own-%s.png" % (o, k))[:223]
            n = int((np.abs(a - b).max(2) > 1).sum())
            if n or not a.any():
                bad.append("%s (%d pixels)" % (k, n))
        report("mmxown", not bad, "%s: the game's weapons screen from the page's pieces at %d moments%s" % (name, len(moments), "; not: " + ", ".join(bad[:6]) if bad else ""))


OWNED = {"all": set(range(9)), "some": {0, 1, 5, 8}, "one": {0, 6}}
BUTTON = {0x20: "L", 0x10: "R", 0x30: "L+R", 0x2000: "SELECT", 0x2020: "SELECT+L"}


def ways(owned, a, b):
    """how many presses of R, of L, take the game from one weapon to another"""
    ring = sorted(owned)
    on = (ring.index(b) - ring.index(a)) % len(ring)
    return on, len(ring) - on


def mmx_tap(rom, data, out):
    for name, r, st in versions(rom):
        o = os.path.join(out, name)
        start = ["load %s/%s/stage-all-weapons%s.state" % (data, MMX, st), "wait 5"]
        plan, lines = [], []
        for k, owned in OWNED.items():
            lines += start + poke(0x1F88, *[x for i in range(1, 9) for x in (0xDC if i in owned else 0, 0)])
            for a in sorted(owned):
                for b in sorted(owned - {a}):
                    on, back = ways(owned, a, b)
                    both = b == 0 and on > 1 and back > 1
                    n, key = (1, "L+R") if both else (on, "R") if on <= back else (back, "L")
                    lines += poke(0x0BDB, 2 * a) + ["wait 2"]
                    for _ in range(n):   # the press asked for is the one made, as in a session: two frames, two between
                        lines += ["mmx press %d" % b, "hold %s 2" % key, "wait 2"]
                    lines += ["mmx press %d" % b, "peek 7E0BDB 1"]
                    plan.append((k, a, b, n, key))
        text = harness(r, o, lines, "tap")
        asked = re.findall(r"mmx press \d: (\w{4}) (\w+|can't)", text)
        ended = [int(x, 16) for x in re.findall(r"7E0BDB: (\w\w)", text)]
        bad, at = [], 0
        for i, (k, a, b, n, key) in enumerate(plan):
            got = asked[at:at + n + 1]
            at += n + 1
            if [BUTTON.get(int(p, 16)) for p, _ in got[:n]] != [key] * n or got[n][0] != "0000" or ended[i] != 2 * b:
                bad.append("%s %d to %d" % (k, a, b))
        report("mmxtap", not bad and len(ended) == len(plan), "%s: %d ways between weapons, each with the game's own presses, the fewest%s" % (name, len(plan), "; not: " + ", ".join(bad[:6]) if bad else ""))
        # when: the game's answer to R against RetroDS's
        when = {"play": [], "a shot": poke(0x0BDD, 1), "the boss beaten": poke(0x1F23, 0x80), "a scene": poke(0x1F31, 1), "state 18": poke(0x0BAA, 0x18), "state 42": poke(0x0BAA, 0x42)}
        lines = []
        for k, writes in when.items():
            lines += start + writes + ["mmx press 1", "hold R 1", "peek 7E0BDB 1"]
        text = harness(r, o, lines, "when")
        says = re.findall(r"mmx press \d: \w{4} (\w+|can't)", text)
        does = [x == "02" for x in re.findall(r"7E0BDB: (\w\w)", text)]
        report("mmxtap", [s == "now" for s in says] == does and does == [True] + [False] * 5, "%s: it says the game switches just when it does: %s" % (name, ", ".join("%s %s" % x for x in zip(when, says))))
        # the buttons moved in Option Mode; none at all; one only
        s = "load %s/%s/stage-buttons-moved%s.state" % (data, MMX, st)
        lines = [s, "wait 5", "mmx press 5", "hold L 2", "wait 2", "peek 7E0BDB 1", "mmx press 0", "hold SELECT 2", "wait 2", "peek 7E0BDB 1"]
        lines += poke(0xFFC3, 0, 0) + ["mmx press 5"] + poke(0xFFC4, 0x10) + ["mmx press 8", "hold X 2", "wait 2", "hold X 2", "wait 2", "peek 7E0BDB 1"]
        text = harness(r, o, lines, "moved")
        got = [int(x, 16) for x in re.findall(r"mmx press \d: (\w{4})", text)], re.findall(r"7E0BDB: (\w\w)", text)
        report("mmxtap", got == ([0x20, 0x2000, 0, 0x40], ["0A", "00", "10"]), "%s: Select L and R moved in the options, set to nothing, only one of them: %s" % (name, got))


def mmx_screens(rom, data, out):
    first = None
    for name, r, st in versions(rom):
        o, d = os.path.join(out, name), os.path.join(data, MMX)
        load = lambda s: ["load %s/%s%s.state" % (d, s, st), "wait 2"]
        steps = [   # what's done, what the page is then
            ("the title", ["wait 900", "tap START", "wait 90", "tap START", "wait 600", "tap START", "wait 100", "shot menu"], "logo"),
            ("the options", ["tap DOWN", "wait 12", "tap DOWN", "wait 12", "tap START", "wait 200"], "logo"),
            ("the stage select, everything won", load("select-all-weapons"), "select weapon 0 energy 28 28 28 28 28 28 28 28 28 28 tanks 0 0 0 0 health 32/32 lives 2 armor F"),
            ("the stage select, energy used", load("select-energy-used"), "select weapon 0 energy 28 28 28 28 28 28 28 28 28 28 tanks 7 0 0 0 health 32/32 lives 2 armor F"),
            ("the next stage loading", ["tap LEFT", "wait 20", "tap B", "until 7E00D2:04 max=900"], "as it was"),
            ("the next stage", ["wait 700"], "stage weapon 0 energy 28 28 28 28 28 28 28 28 28 28 tanks 7 0 0 0 health 32/32 lives 2 armor F"),
            ("a new game", load("stage-new-game"), "stage weapon 0 energy 28 - - - - - - - - 28 tanks - - - - health 16/16 lives 2 armor 0"),
            ("two weapons", load("stage-two-weapons"), "stage weapon 0 energy 28 - - - - 28 - - 28 28 tanks 0 - - - health 16/16 lives 2 armor 9"),
            ("paused", ["tap START", "wait 90"], "stage weapon 0 energy 28 - - - - 28 - - 28 28 tanks 0 - - - health 16/16 lives 2 armor 9"),
            ("somebody talking", load("scene-zero"), "stage weapon 0 energy 28 28 28 28 28 28 28 28 28 28 tanks 0 0 0 0 health 32/32 lives 2 armor F"),
            ("riding", load("stage-riding"), "stage weapon 0 energy 28 28 - - - 28 - - 28 28 tanks - - - - health 32/32 lives 2 armor F"),
            ("partly used", load("stage-part-used"), "stage weapon 5 energy 28 19 28 11 - 28 7 - 24 28 tanks 14 5 0 - health 22/26 lives 3 armor F"),
            ("the password", load("password"), "logo"),
            ("the boss beaten: the weapon won", load("stage-two-weapons") + poke(0x1F23, 0x80) + ["wait 400"], "logo"),
            ("then the password", ["wait 1700"], "logo"),
            ("then the stage select", ["tap START", "wait 300"], "select weapon 0 energy 28 - - 28 - 28 - - 28 28 tanks 0 - - - health 16/16 lives 2 armor 9"),
            ("a boss's introduction", ["tap UP", "wait 20", "tap RIGHT", "wait 20", "tap B", "wait 500", "shot boss"], "logo"),
            ("X lost", load("stage-no-weapons") + poke(0x1F80, 0) + ["until 7E00D3:06 max=1500 keys=RIGHT"], "stage weapon 0 energy 28 - - - - - - - - 28 tanks - - - - health 0/16 lives 0 armor F"),
            ("the game over", ["wait 900", "shot over"], "logo"),
            ("the credits", load("select-all-weapons") + ["tap B", "wait 30"] + poke(0x1F7A, 2) + poke(0x1F7F, 1) + ["wait 1500", "shot credits"], "logo"),
        ]
        lines, said = [], []
        for _, moves, _ in steps:
            lines += moves + ["mmx state"]
        text = harness(r, o, lines + ["mmx title title"], "screens")
        said = [x[4:] for x in text.splitlines() if re.match(r"mmx (logo|select|stage|as it was)", x)]
        bad = ["%s: %s" % (w[0], got) for w, got in zip(steps, said) if got != w[2]]
        report("mmxscreens", len(said) == len(steps) and not bad, "%s: %d places%s" % (name, len(steps), "; not " + "; ".join(bad) if bad else ""))
        a, b = png(o + "/title.png"), png(o + "/menu.png")[13:113, 14:242]
        report("mmxscreens", a.shape == b.shape and np.abs(a - b).max() <= 1, "%s: the logo pixel for pixel the title screen's" % name)
        pages = []   # MMX-11: the same moment, the same page
        for s in ("stage-part-used", "select-energy-used"):
            harness(r, o, load(s) + ["mmx page %s 1280 960" % s], s)
            pages.append(png("%s/%s.png" % (o, s)))
        if first is not None:
            report("mmxscreens", all((x == y).all() for x, y in zip(first, pages)), "%s: the same pages as 1.0's" % name)
        first = first or pages


CHECKS = {
    "mmxown": ("mmx", mmx_own),
    "mmxtap": ("mmx", mmx_tap),
    "mmxscreens": ("mmx", mmx_screens),
}
