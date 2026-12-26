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
  mmxtap      MMX-5, 10: from every weapon to every other, with all of them and
              with some: straight there, no other weapon in use after any frame,
              no energy or Sub Tank touched; when it's done against when the
              game's own code switches; the options' buttons moved, or not set;
              charging, letting go, firing, a button held; nothing written off
              the game's list
  mmxstages   MMX-12: the portraits pixel for pixel the stage select's, bright
              and beaten; the Heart Tank, Sub Tank and skull the game's own;
              each item's bit lights its own stage's picture alone, and a dark
              shape only where the boss is beaten; Storm Eagle's real Heart
              Tank there or gone by the bit the page reads
  mmxtank     MMX-13: a few Sub Tanks used by the game's own weapons screen
              and by RetroDS: the same after; one at a time with everything
              still, in the air, riding, in a boss fight; when it neither asks
              nor writes
  mmxtanks    MMX-13: the same after for every tank of eight sets at seven
              healths (133)
  mmxweak     MMX-14: each boss hit by every weapon, plain and charged: a skull
              for the one the game's table has most for, none before it; it's
              known in Sigma's fortress too
  mmxscreens  MMX-1, 7, 12: what the second screen shows from the title through
              a stage, out of it, the weapon won, X lost, the game over; the
              logo the title screen's own
"""
import os
import re
from concurrent.futures import ThreadPoolExecutor

import numpy as np

import check_lib
from check_lib import png, report

MMX = "mega-man-x"
VERSIONS = (("1.0", ".sfc", ""), ("1.1", " (Rev 1).sfc", "-1.1"))
FULL = 28


def harness(rom, out, lines, tag):
    """check_lib's; a state that isn't there or doesn't load is an error, never the last one played on"""
    text = check_lib.harness(rom, out, lines, tag)
    lost = re.findall(r"^load (.*): FAILED", text, re.M)
    if lost:
        raise RuntimeError("no state %s" % ", ".join(sorted(set(lost))))
    return text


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


def taps(text):
    """[(the weapons in use, one after another, how it ended, frames, bytes written)] of `mmx tap`"""
    return [([int(v) for v in a.split()], why, int(f), int(n)) for a, why, f, n in re.findall(r"mmx tap \d: ([\d ]+): (.*), (\d+) frames, (\d+) written", text)]


def mmx_tap(rom, data, out):
    for name, r, st in versions(rom):
        o, d = os.path.join(out, name), os.path.join(data, MMX)
        start = ["load %s/stage-all-weapons%s.state" % (d, st), "wait 5"] + poke(0x1F83, 0x8E, 0x89, 0x85, 0x83)
        plan, lines = [], []
        for k, owned in OWNED.items():
            for a in sorted(owned):
                for b in sorted(owned - {a}):
                    # (a's own way in first, by the game: its byte isn't written here)
                    lines += start + poke(0x1F88, *[x for i in range(1, 9) for x in (0x80 | 0x40 | (9 + i) if i in owned else 0, 0)])
                    lines += (["mmx tap %d" % a, "wait 2"] if a else []) + ["mmx tap %d" % b, "wait 30", "peek 7E1F83 21"]
                    plan.append((k, a, b))
        text = harness(r, o, lines, "tap")
        got, memory = taps(text), [[int(v, 16) for v in m.split()] for m in re.findall(r"7E1F83: ([0-9A-F ]+)", text)]
        bad, at, most = [], 0, 0
        for i, (k, a, b) in enumerate(plan):
            at += a > 0
            path, why, frames, written = got[at]
            at += 1
            most = max(most, frames)
            m = memory[i]
            energy = all(m[5 + 2 * n] & 0x3F == (10 + n if n + 1 in OWNED[k] else 0) for n in range(8))
            if path != [a, b] or why != "in use" or m[:4] != [0x8E, 0x89, 0x85, 0x83] or not energy or written > 1:
                bad.append("%s %d to %d: %s %s, %s" % (k, a, b, path, why, " ".join("%02X" % v for v in m)))
        report("mmxtap", not bad and at == len(got), "%s: %d ways between weapons, each straight there in at most %d frames, energy and Sub Tanks as they were%s" % (name, len(plan), most, "; not: " + "; ".join(bad[:4]) if bad else ""))
        # when: the game's answer to R against RetroDS's
        when = {"play": [], "a shot": poke(0x0BDD, 1), "the boss beaten": poke(0x1F23, 0x80), "a scene": poke(0x1F31, 1), "state 18": poke(0x0BAA, 0x18), "state 42": poke(0x0BAA, 0x42)}
        lines = []
        for k, writes in when.items():
            lines += start + writes + ["mmx can", "hold R 1", "peek 7E0BDB 1"]
        text = harness(r, o, lines, "when")
        says = re.findall(r"mmx can (\w+)", text)
        does = [x == "02" for x in re.findall(r"7E0BDB: (\w\w)", text)]
        report("mmxtap", [a == "yes" for a in says] == does and does == [True] + [False] * 5, "%s: it says the game switches just when it does: %s" % (name, ", ".join("%s %s" % x for x in zip(when, says))))
        # the options' buttons: moved (SELECT and L), only one of them, none
        moved = ["load %s/stage-buttons-moved%s.state" % (d, st), "wait 5"]
        both = [x for i in range(8) for x in poke(0x1F88 + 2 * i, 0x5C)]
        lines = moved + ["mmx tap 5", "wait 2", "mmx tap 0", "wait 2", "mmx tap 8"]
        lines += moved + both + ["mmx tap 4", "wait 2", "mmx tap 8", "wait 2", "mmx tap 1"]
        for l, rr in ((0, 0x04), (0x08, 0)):
            for to in range(1, 9):
                lines += start + both + poke(0xFFC3, l, rr) + ["mmx tap 4", "wait 2", "mmx tap 0", "wait 2", "mmx tap %d" % to, "peek 7E1F86 1"]
        lines += start + both + poke(0xFFC3, 0, 0) + ["mmx tap 4"]
        text = harness(r, o, lines, "buttons")
        got = taps(text)
        # (the ends of the list from the X.Buster with one button: there a press at a time)
        ok = [g[0] for g in got[:6]] == [[0, 5], [5, 0], [0, 8], [0, 4], [4, 8], [8, 1]]
        ends = [got[6 + 3 * i:9 + 3 * i] for i in range(16)]
        ok &= all(g[1] == "in use" and g[0][-1] == to for i, e in enumerate(ends) for g, to in zip(e, (4, 0, i % 8 + 1)))
        ok &= got[-1][1] == "the game doesn't answer" and got[-1][0] == [0] and set(re.findall(r"7E1F86: (\w\w)", text)) == {"83"}
        report("mmxtap", ok, "%s: Select L and R moved in the options, only one of them, none: %s" % (name, "as it should" if ok else [g[:2] for g in got]))
        # what the player holds meanwhile
        charge = start + ["hold Y 150"]
        lines = charge + ["mmx tap 5 Y", "hold Y 20", "peek 7E0BDD 1"] + charge + ["mmx tap 5", "peek 7E0BDB 1"]
        lines += start + ["mmx tap 5 Y", "hold Y 3", "peek 7E1232 1"] + start + ["hold R 5", "mmx tap 8 R"] + start + ["mmx tap 3 RIGHT+B", "mmx offlist"]
        text = harness(r, o, lines, "held")
        got = taps(text)
        ok = [g[1] for g in got] == ["in use", "in use", "in use", "Select L or R held", "in use"] and got[0][2] == 1 and got[1][2] > 10
        ok &= re.findall(r"7E0BDD: (\w\w)", text) == ["00"] and re.findall(r"7E1232: (\w\w)", text) == ["0B"] and "mmx offlist -1, weapon 06" in text
        report("mmxtap", ok, "%s: a charged shot stays charged through a switch, one let go leaves first, a new one is the new weapon's; a button held; nothing off the list" % name)


STAGES = ["octopus", "chameleon", "armadillo", "mammoth", "eagle", "mandrill", "kuwanger", "penguin"]   # (as the game numbers them, from 1)
ORDER = [0, 7, 3, 6, 1, 5, 4, 2]   # on the page, four across
FACES = [(83, 19), (131, 163), (35, 67), (179, 67), (35, 115), (83, 163), (179, 115), (131, 19)]   # on the game's screen
# the bit of each in the game's memory, as the stages' lists have them
HEARTS = [0x80, 0x08, 0x02, 0x10, 0x04, 0x40, 0x20, 0x01]
SUBS = {2: 0x20, 3: 0x80, 4: 0x10, 5: 0x40}
ARMOR = {1: 0x04, 3: 0x02, 4: 0x01, 7: 0x08}


def told(beaten, hearts, upgrades):
    """the harness's line for the stage page, as MMX-12 says it"""
    out = "select"
    for i, name in enumerate(STAGES):
        has = [("H", hearts & HEARTS[i])] + ([("S", upgrades & SUBS[i])] if i in SUBS else []) + ([("A", upgrades & ARMOR[i])] if i in ARMOR else [])
        b = beaten >> i & 1
        out += " %s%s:%s" % (name, "*" if b else "", "".join(c if got else c.lower() if b else "" for c, got in has))
    return out


def mmx_stages(rom, data, out):
    for name, r, st in versions(rom):
        o, d = os.path.join(out, name), os.path.join(data, MMX)
        select = ["load %s/select-all-weapons%s.state" % (d, st), "wait 2"]
        # each bit alone, every boss beaten and none
        want, lines = [], list(select)
        for beaten in (0xFF, 0, 0x5A):
            lines += [x for i in range(8) for x in poke(0x1F88 + 2 * i, 0x40 if beaten >> i & 1 else 0)]
            for hearts, upgrades in [(1 << i, 0) for i in range(8)] + [(0, 1 << i) for i in range(8)] + [(0, 0), (0xFF, 0xFF)]:
                lines += poke(0x1F9C, hearts) + poke(0x1F99, upgrades) + ["mmx state"]
                want.append(told(beaten, hearts, upgrades))
        text = harness(r, o, lines, "bits")
        got = [x[4:] for x in text.splitlines() if x.startswith("mmx select")]
        bad = [(a, b) for a, b in zip(want, got) if a != b]
        report("mmxstages", got == want, "%s: %d sets of what's beaten and found, each stage's own%s" % (name, len(want), "; not " + repr(bad[0]) if bad else ""))
        # the pictures, against the game's: the page's portraits brought back to the game's size
        # (the last portraits bright: what's beaten is read as the game's screen is made)
        lines = select + ["shot dark", "mmx page darkpage"] + [x for i in range(8) for x in poke(0x1F88 + 2 * i, 0)] + ["mmx page lightpage"]
        lines += ["load %s/stage-new-game%s.state" % (d, st), "wait 2"]
        text = harness(r, o, lines, "faces")
        at = {int(i): tuple(int(v) for v in b) for i, *b in re.findall(r"mmx face (\d) at (-?\d+),(-?\d+) (\d+)x(\d+)", text)}
        game, page = png(o + "/dark.png"), png(o + "/darkpage.png")
        off = {}
        for i, (x, y) in enumerate(FACES):
            X, Y, W, H = at[i]
            k = W // 42
            mine, theirs = page[Y + k // 2:Y + H:k, X + k // 2:X + W:k], game[y:y + 41, x:x + 42]
            d_ = np.abs(mine - theirs).max(2) > 9
            off[i] = int(d_[1:40, 1:41].sum())   # (the game's frame lies over the edges)
        light = png(o + "/lightpage.png")
        brighter = all((light[at[i][1]:at[i][1] + at[i][3], at[i][0]:at[i][0] + at[i][2]].astype(int) - page[at[i][1]:at[i][1] + at[i][3], at[i][0]:at[i][0] + at[i][2]]).max() in range(60, 70) for i in at)
        report("mmxstages", len(at) == 8 and max(off.values()) == 0 and brighter, "%s: the portraits the stage select's own (%s pixels off), and brighter by the game's own 8 steps when not beaten" % (name, sorted(off.values())))
        # the real thing: Storm Eagle's Heart Tank beside his stage's start
        up = ["load %s/stage-eagle%s.state" % (d, st)]
        there = lambda bits: up + poke(0x1F9C, bits) + ["poke 7E0BAD 2 0x40", "poke 7E0BB0 2 0x560", "wait 90", "peek 7E1628 1", "peek 7E1632 2"]
        text = harness(r, o, there(0xFB) + ["shot heart"] + there(0x04), "heart")
        got = re.findall(r"7E1628: (\w\w)", text), re.findall(r"7E1632: (\w\w \w\w)", text)
        report("mmxstages", got[0] == ["01", "00"] and got[1][0] == "0B 04", "%s: Storm Eagle's own Heart Tank, there without its bit and gone with it: %s" % (name, got))


TANK_FILLS = [(14, 9, 5, 3), (14, 0, 0, 0), (3, 7, None, None), (14, 14, 6, None), (0, 0, 9, 0), (0, 0, 14, 14), (5, 0, 6, 0), (1, 14, 14, 14)]


def tanks_used(r, o, d, st, plan):
    """each (what's in the four, which, X's health) of plan used by the game's own weapons
    screen (its cursor put on the tank) and by RetroDS: (those that differ, how many filled X)"""
    load, lines = ["load %s/stage-part-used%s.state" % (d, st), "wait 2"], []
    for fill, t, health in plan:
        ready = load + [x for i, v in enumerate(fill) for x in poke(0x1F83 + i, 0 if v is None else 0x80 | v)] + poke(0x0BCF, health)
        end = ["peek 7E0BCF 1", "peek 7E1F83 4", "peek 7E0BDB 1", "peek 7E0BAA 1", "peek 7E1F13 7", "peek 7E1F24 1", "peek 7E1628 768"]
        lines += ready + ["hold START 2", "wait 100"] + poke(0x1ED2, 10 + t) + ["wait 2", "hold Y 2", "wait 90", "hold START 2", "wait 100"] + end
        lines += ready + ["mmx ask %d" % (t + 1), "mmx use %d" % (t + 1), "peek 7E1F24 1", "wait 130"] + end
    text = harness(r, o, lines, "use")
    ends = re.findall(r"mmx use \d: (.*), (\d+) frames, (\d+) written", text)
    asked = [int(v) for v in re.findall(r"mmx ask \d: yes, health to (\d+)", text)]
    got = list(zip(*[re.findall(r"%s: ([0-9A-F ]+)" % a, text) for a in ("7E0BCF", "7E1F83", "7E0BDB", "7E0BAA", "7E1F13", "7E1628")]))
    if len(got) != 2 * len(plan) or len(ends) != len(plan) or len(asked) != len(plan):
        return ["%d of %d played, %d asked (%s)" % (len(ends), len(plan), len(asked), o)], 0
    # (of the game's 16 items, which places are taken: a capsule gone leaves its bytes)
    got = [g[:5] + (g[5].split()[::48],) for g in got]
    bad = []
    for i, (fill, t, health) in enumerate(plan):
        game, mine = got[2 * i], got[2 * i + 1]
        if game != mine or ends[i][0] != "X's health fills" or ends[i][1] != "1" or asked[i] != int(mine[0], 16):
            bad.append("tank %d of %s at %d: %s, the game's %s, RetroDS's %s, asked for %d" % (t + 1, fill, health, ends[i][0], game[:5], mine[:5], asked[i]))
    return bad, sum(int(g[0], 16) == 0x1A for g in got[::2])


def mmx_tanks(rom, data, out):
    """every tank of eight sets at seven healths (heavy: each is seven seconds of play), on every core"""
    plan = [(fill, t, health) for fill in TANK_FILLS for t in range(4) if fill[t] for health in (1, 9, 10, 11, 12, 18, 24)]
    parts = 12
    with ThreadPoolExecutor(os.cpu_count() or 4) as pool:
        runs = [(name, pool.submit(tanks_used, r, os.path.join(out, name, "part%d" % k), os.path.join(data, MMX), st, plan[k::parts])) for name, r, st in versions(rom) for k in range(parts)]
        for name in dict.fromkeys(n for n, _ in runs):
            got = [f.result() for n, f in runs if n == name]
            bad, full = [b for g in got for b in g[0]], sum(g[1] for g in got)
            report("mmxtanks", not bad and 0 < full < len(plan), "%s: %d Sub Tanks used, X's health, the tanks and the rest as the game's own weapons screen leaves them%s" % (name, len(plan), "; not: " + "; ".join(bad[:4]) if bad else ""))


def mmx_tank(rom, data, out):
    slots = ["peek 7E%04X 1" % a for a in range(0x1628, 0x1928, 0x30)]
    for name, r, st in versions(rom):
        o, d = os.path.join(out, name), os.path.join(data, MMX)
        load = ["load %s/stage-part-used%s.state" % (d, st), "wait 2"]
        # a few of them against the game's own weapons screen (mmx_tanks: all): X's health on
        # both sides of where a tank gives double, a tank moved up, one wasted
        plan = [((14, 9, 5, 3), 0, 9), ((14, 9, 5, 3), 1, 11), ((14, 9, 5, 3), 3, 1), ((0, 0, 14, 14), 2, 11), ((3, 7, None, None), 1, 12), ((14, 0, 0, 0), 0, 24)]
        bad, full = tanks_used(r, o, d, st, plan)
        report("mmxtank", not bad and 0 < full < len(plan), "%s: %d Sub Tanks used, X's health, the tanks and the rest as the game's own weapons screen leaves them%s" % (name, len(plan), "; not: " + "; ".join(bad[:4]) if bad else ""))
        # one at a time, everything still, and on from where it was
        def moment(state, before, during="", after=130):
            return ["load %s/%s%s.state" % (d, state, st), "wait 2"] + poke(0x1F83, 0x8E, 0x80, 0x80, 0x80) + poke(0x0BCF, 4) + poke(0x1F9A, 16) + before
        moments = {"in the air": ("stage-part-used", ["hold B 12"]), "a shot flying": ("stage-part-used", ["hold Y 2", "wait 2"]), "a shot being charged": ("stage-part-used", ["hold Y 60"]),
                   "in the ride armor": ("stage-riding", []), "thrown back by a hit": ("stage-hurt", []), "a boss fight": ("fight-penguin", ["wait 40"] + poke(0x0BCF, 4))}
        bad = []
        for k, (state, before) in moments.items():
            see = ["peek 7E0BAA 12", "peek 7E1228 192", "peek 7E0E68 64", "peek 7E0BDD 1"]
            lines = moment(state, before) + see[:1] + ["mmx use 1"]
            for _ in range(40):
                lines += ["peek 7E0BCF 1", "peek 7E1F13 1"] + see[1:3] + ["wait 1"]
            lines += ["until 7E1F13:00 max=200", "wait 1"] + see[:1] + ["peek 7E0BCF 1", "wait 60", "peek 7E1F13 7"] + slots
            text = harness(r, o, lines, "moment")
            at = lambda a: re.findall(r"peek %s: ([0-9A-F ]+)" % a, text)
            health = [int(v, 16) & 127 for v in at("7E0BCF")]
            steps = [b - a for a, b in zip(health[:40], health[1:40])]
            x = [v.split() for v in at("7E0BAA")]
            fine = set(steps) == {0, 1} and 8 <= sum(steps) <= 10 and x[1][0] not in ('18', '0C') and set(at("7E1F13")[:40]) == {"01"} and set(at("7E1F13")[-1].split()) == {"00"}
            fine &= len(set(at("7E1228")[1:40])) == 1 and "X's health fills" in text and health[-1] == 16
            if not fine:
                bad.append("%s: %s, X's state %s to %s, still %s" % (k, health, x[0][0], x[-1][0], len(set(at("7E1228")[1:40]))))
        report("mmxtank", not bad, "%s: one at a time with everything still, then on as before: %s%s" % (name, ", ".join(moments), "; not: " + "; ".join(bad) if bad else ""))
        # just hit: he goes on blinking through it as in play, never gone for two frames (his blue, where he stands)
        lines = ["load %s/fight-penguin-tank%s.state" % (d, st), "wait 11", "mmx use 1"] + [x for k in range(20) for x in ("shot seen%d" % k, "wait 1")]
        harness(r, o, lines, "seen")
        there = ""
        for k in range(20):
            at = png(o + "/seen%d.png" % k)[150:200, :60]
            there += "X" if ((at[..., 2] > 180) & (at[..., 0] < 90)).sum() > 30 else "."
        report("mmxtank", "X" in there and ".." not in there, "%s: just hit, X blinks on while it fills: %s" % (name, there))
        # not at all: nothing written
        low = load + poke(0x0BCF, 8)
        refused = {"X full": poke(0x0BCF, 0x1A), "X lost": poke(0x0BCF, 0), "an empty tank": poke(0x1F83, 0x80), "one not found": poke(0x1F83, 0), "a scene": poke(0x1F31, 1), "START off": poke(0x1F3B, 1), "the boss beaten": poke(0x1F23, 0x80),
                   "the ending": poke(0x1F7F, 1), "no menu button": poke(0xFFC5, 0), "the weapons screen up": poke(0x1F24, 1), "something else being picked up": poke(0x1F13, 1)}
        lines = [x for w in refused.values() for x in low + w + ["mmx ask 1", "mmx use 1"]]
        text = harness(r, o, lines, "refused")
        ends = re.findall(r"mmx use \d: (.*), (\d+) frames, (\d+) written", text)
        ok = ends == [("it can't be used now", "0", "0")] * len(refused) and len(re.findall(r"mmx ask 1: no", text)) == len(refused)
        report("mmxtank", ok, "%s: neither asked nor used with %s" % (name, ", ".join(refused)))
        # its awkward moments
        every = [x for a in range(0x1628, 0x1928, 0x30) for x in poke(a, 1)]   # (things of kind 0: they do nothing)
        lines = low + every + ["mmx use 1", "peek 7E1F83 1"]
        lines += low + ["mmx use 1 START", "wait 60", "peek 7E1F24 1", "peek 7E1F83 1"]
        lines += low + poke(0xFFC0, 0) + ["mmx use 1", "wait 60", "peek 7E1F83 1"]
        text = harness(r, o, lines, "awkward")
        ends = re.findall(r"mmx use \d: (.*), (\d+) frames, (\d+) written", text)
        ok = ends[0][0] == "no place for a capsule" and ends[0][2] == "0" and [e[0] for e in ends[1:]] == ["X's health fills"] * 2 and re.findall(r"7E1F83: (\w\w)", text)[0] == "8E" and re.findall(r"7E1F24: (\w\w)", text) == ["00"]
        report("mmxtank", ok, "%s: with no place among the game's items nothing is written; with START held, and with no shot button set, it fills" % name)


def damage(r, row):
    """a row of the game's damage table, read here apart from src/mmx.c"""
    rom = open(r, "rb").read()
    at = 6 * 0x8000 + 0x6F37
    return rom[at + (rom[at + 2 * row] | rom[at + 2 * row + 1] << 8):][:32]


def mmx_weak(rom, data, out):
    rows = dict(zip(STAGES, (0x0C, 0x06, 0x0B, 0x08, 0x07, 0x0A, 0x0D, 0x09)))
    for name, r, st in versions(rom):
        o, d = os.path.join(out, name), os.path.join(data, MMX)
        bad, hits, found = [], 0, []
        for boss in STAGES:
            state = "%s/fight-%s%s.state" % (d, boss, st)
            text = harness(r, o, ["load " + state, "peek 7E0BAC 6"], "where")
            q = [int(v, 16) for v in re.search(r"7E0BAC: ([0-9A-F ]+)", text)[1].split()]
            x, y = q[1] | q[2] << 8, q[4] | q[5] << 8
            table = damage(r, rows[boss])
            plain = list(table[7:15])
            right = 7 + plain.index(max(plain))
            kinds = [k for k in [0] + list(range(7, 15)) if k != right] + [right]
            # for real: the X.Buster fired at the boss put before X, each shot
            # made another weapon's as it flies (some then miss: a kind of shot
            # flies its own way, a boss guards himself)
            near = poke(0x0E6D, x + 44 & 255, x + 44 >> 8) + poke(0x0E70, y & 255, y >> 8)
            lines = []
            for kind in kinds:
                lines += ["load " + state, "wait 1", "peek 7E0E8F 1"]
                for _ in range(8):
                    lines += ["hold Y 1"]
                    for _ in range(5):
                        lines += near + [x_ for s in range(3) for x_ in poke(0x1232 + 64 * s, kind)] + ["wait 1"]
                lines += ["peek 7E0E8F 1", "mmx weak"]
            text = harness(r, o, lines, boss)
            health = [int(v, 16) & 127 for v in re.findall(r"7E0E8F: (\w\w)", text)]
            weak = [int(v) for v in re.findall(r"weak boss \w\w weapon (\d)", text)]
            for i, kind in enumerate(kinds):
                lost = health[2 * i] - health[2 * i + 1]
                hits += lost > 0
                if lost not in (0, table[kind]) or weak[i] != (right - 6 if lost and kind == right else 0):
                    bad.append("%s, shot %02X: %d lost of %02X, marked %d" % (boss, kind, lost, table[kind], weak[i]))
                if lost and kind == right:
                    found.append(boss)
            # and every kind, charged too: what a hit leaves in the game's
            # memory, written as it does (each its own run: what's found stays)
            for last in (right, right + 9):
                tried = [k for k in range(24) if k not in (right, right + 9) and 0 < table[k] < 0x80] + [last]
                lines = [x_ for k in tried for x_ in ["load " + state, "until 7E0E90:%02X max=400" % rows[boss], "wait 1"] + poke(0x0E8F, 20 - table[k]) + poke(0x1F1D, k) + ["wait 1", "mmx weak"]]
                text = harness(r, o, lines, "%s-%02X" % (boss, last))
                weak = [int(v) for v in re.findall(r"weak boss \w\w weapon (\d)", text)]
                if weak != [0] * (len(tried) - 1) + [right - 6 if 0 < table[last] else 0] and table[last]:
                    bad.append("%s, all kinds then %02X: %s" % (boss, last, weak))
        report("mmxweak", not bad and hits >= 40 and len(found) > 3, "%s: %d real hits, the skull for the weakness of %s; of every kind of shot, plain or charged, only the one the table has most for%s" % (
            name, hits, ", ".join(found), "; not: " + "; ".join(bad[:5]) if bad else ""))
        # again in Sigma's fortress: found in his own stage, there from the start
        # (`mmx weak` first: the harness opens the cartridge for it at the first of its commands)
        text = harness(r, o, ["mmx weak", "load %s/fight-chameleon-again%s.state" % (d, st), "wait 2", "mmx weak", "load %s/fight-chameleon%s.state" % (d, st), "until 7E0E90:06 max=400", "wait 1"]
                       + poke(0x0E8F, 20) + poke(0x1F1D, 0x0D) + ["wait 1", "mmx weak", "load %s/fight-chameleon-again%s.state" % (d, st), "wait 2", "mmx weak"], "again")
        got = re.findall(r"weak boss (\w\w) weapon (\d)", text)
        report("mmxweak", got[1:] == [("0A", "0"), ("0A", "7"), ("0A", "7")], "%s: Sting Chameleon's, found in his stage, is marked when X meets him again in Sigma's fortress: %s" % (name, got))


def mmx_screens(rom, data, out):
    first = None
    for name, r, st in versions(rom):
        o, d = os.path.join(out, name), os.path.join(data, MMX)
        load = lambda s: ["load %s/%s%s.state" % (d, s, st), "wait 2"]
        steps = [   # what's done, what the page is then
            ("the title", ["wait 900", "tap START", "wait 90", "tap START", "wait 600", "tap START", "wait 100", "shot menu"], "logo"),
            ("the options", ["tap DOWN", "wait 12", "tap DOWN", "wait 12", "tap START", "wait 200"], "logo"),
            ("the stage select, everything won", load("select-all-weapons"), "select octopus*:H chameleon*:HA armadillo*:HS mammoth*:HSA eagle*:HSA mandrill*:HS kuwanger*:H penguin*:HA"),
            ("the stage select, out of a stage", load("select-energy-used"), "select octopus*:H chameleon*:HA armadillo*:HS mammoth*:HSA eagle*:HSA mandrill*:HS kuwanger*:H penguin*:HA"),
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
            ("then the stage select", ["tap START", "wait 300"], "select octopus: chameleon: armadillo*:hs mammoth: eagle*:hSA mandrill: kuwanger: penguin*:hA"),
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
    "mmxstages": ("mmx", mmx_stages),
    "mmxtank": ("mmx", mmx_tank),
    "mmxtanks": ("mmx", mmx_tanks),
    "mmxweak": ("mmx", mmx_weak),
    "mmxscreens": ("mmx", mmx_screens),
}
