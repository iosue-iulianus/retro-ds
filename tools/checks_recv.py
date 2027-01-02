"""Resident Evil Code: Veronica's checks (tools/check_games.py runs them), in a
file of their own so that a change here runs their own cases
(tools/regress_changed.py, #215).

Resident Evil Code: Veronica (docs/games/code-veronica.md;
test-data/dreamcast/code-veronica):
  cvown       CV-2, 5, 13: the boxes put together from the disc are the
              game's own item screen's, pixel for pixel
  cvmap       CV-3: a floor drawn from the disc against the game's own map
              screen: one in the prison, one in the palace, disc 2's first
  cvtouch     CV-6, 7, 11: each kind of touch, one after another, in the four
              button layouts; a full list, the side pack and a wide weapon, the
              last rounds, an item that can't be used; what the game has after
  cvmoments   CV-7: touches at a door, in a line of text, on the map, paused,
              with a gun raised, lost, and held by a zombie: done, or nothing
  cvsaves     CV-11: after each kind of touch, the game saved at its
              typewriter, switched off and on, and loaded: as it was
"""
import glob
import os
import re
import shutil
from concurrent.futures import ThreadPoolExecutor

import numpy as np

import check_lib
from check_lib import REPO, png, report

DC_CORE = os.path.join(os.path.dirname(REPO), "cores", "flycast", "build-host", "flycast_libretro.so")
STATES = "dreamcast/code-veronica"
ITEMS = 0x8C21614C
YARD = "hand 5 1:55 x1 2:12 x30 3:8 x0 4:21 x1 5:9 x12"


def harness(rom, out, data, state, lines, tag, env=None):
    load = ["load " + os.path.join(data, STATES, state + ".state"), "wait 40"] if state else []
    text = check_lib.harness(rom, out, load + lines, tag, env=env, core=DC_CORE)
    if re.search(r"^load (.*): FAILED", text, re.M):
        raise RuntimeError("no state %s" % state)
    return text


def touches(text):
    return re.findall(r"^recv touch \w+: (\w+(?: ended)?)", text, re.M)


def lists(text):
    """what the game has, each time it was asked: (health, "hand N, the items")"""
    return [(int(h), "hand %s %s" % (n, i.strip())) for h, n, i in re.findall(r"^recv who \d stage \d room \d+ health (-?\d+) hand (\d+) items ?([^\n(]*)", text, re.M)]


def side_by_side(jobs):
    with ThreadPoolExecutor(max(1, min(4, len(jobs)))) as pool:
        return list(pool.map(lambda j: j(), jobs))


def cv_own(rom, data, out):
    """CV-2, 5, 13"""
    def one(state):
        harness(rom, out + "/" + state, data, state, ["hold A 8", "wait 200", "shot game", "recv own ours"], "own")
        game, ours = (png("%s/%s/%s.png" % (out, state, n)).astype(int) for n in ("game", "ours"))
        game = np.roll(game, -1, 0)   # (the picture starts a line lower than what the game counts from)
        rows = 5 if state == "side-pack" else 4
        # (the list without its first item: the game's cursor is on it)
        parts = {"the weapon": (333, 40, 148, 76), "the lighter": (520, 40, 78, 76), "the list's frame": (436, 128, 18, 192), "the items": (460, 182, 136, 48 * rows - 56), "the text box": (28, 332, 396, 10)}
        worst = {n: (np.abs(game[y:y + h, x:x + w] - ours[y:y + h, x:x + w]).max(-1) <= 9).mean() * 100 for n, (x, y, w, h) in parts.items()}
        return state, worst
    for state, worst in side_by_side([lambda s=s: one(s) for s in ("yard-handgun", "side-pack")]):
        bad = ["%s %.1f%%" % x for x in worst.items() if x[1] < 99]
        report("cvown", not bad, "%s: the boxes as the game's own%s" % (state, "; not " + ", ".join(bad) if bad else ""))


def second_disc(rom):
    found = glob.glob(os.path.join(glob.escape(os.path.dirname(os.path.dirname(rom))), "*Code Veronica*Disc 2*", "*.gdi"))
    return found[0] if found else None


def cv_map(rom, data, out):
    """CV-3"""
    jobs = [(rom, "yard-whole-floor", "0,1"), (rom, "side-pack", "1,1")]
    if second_disc(rom):
        jobs.append((second_disc(rom), "disc-2-chris", "6,1"))
    else:
        print("cvmap skip disc 2 (not beside disc 1)")

    def one(disc, state, floor):
        text = harness(disc, out + "/" + state, data, state, ["hold X 8", "wait 330", "recv map ours", "shot game"], "map")
        game, ours = (png("%s/%s/%s.png" % (out, state, n)).astype(int) for n in ("game", "ours"))
        game = np.roll(game, -1, 0)
        flat = (ours[..., 2] > 30) | (ours[..., 0] > 20)   # (the rooms, off their edges, which are finer here)
        for dy in (-1, 0, 1):
            for dx in (-1, 0, 1):
                flat &= np.abs(np.roll(ours, (dy, dx), (0, 1)) - ours).max(-1) == 0
        same = (np.abs(game - ours).max(-1)[flat] <= 14).mean() * 100 if flat.sum() > 1000 else 0
        return state, re.search(r"recv map: floor (\S+)", text)[1].rstrip(","), floor, same
    for state, got, floor, same in side_by_side([lambda j=j: one(*j) for j in jobs]):
        report("cvmap", got == floor and same >= 98, "%s: floor %s, %.1f%% of the rooms as the game's map" % (state, got, same))


def cv_touch(rom, data, out):
    """CV-6, 7, 11"""
    def poke(place, item, count):
        return "poke %X 4 %08X" % (ITEMS + place * 4, item << 16 | count)
    full = [poke(6, 13, 6), poke(7, 20, 1), poke(8, 22, 1), poke(9, 31, 2)]
    after = [   # (state, what's put in the list first, the touches, what the game has after the last)
        ("each", "yard-handgun", [], ["combine 2 5", "equip 3", "use 4", "equip 4", "equip 1"], 160, "hand 1 1:55 x1 2:12 x27 3:8 x0 4:9 x15"),
        ("the other way round", "yard-handgun", [], ["combine 5 2"], 130, "hand 5 1:55 x1 2:12 x27 3:8 x0 4:21 x1 5:9 x15"),
        ("put away", "yard-handgun", [], ["equip 5"], 130, YARD.replace("hand 5", "hand 0")),
        ("two that don't fit", "yard-handgun", [], ["combine 3 4"], 130, YARD),
        ("no use for it", "yard-handgun", [], ["use 2"], 130, YARD),
        ("the last rounds", "yard-handgun", [poke(2, 12, 2)], ["combine 2 5"], 130, "hand 4 1:55 x1 2:8 x0 3:21 x1 4:9 x14"),
        ("a full list", "yard-handgun", full, ["use 7", "combine 4 7"], 160, "hand 5 1:55 x1 2:12 x30 3:8 x0 4:25 x1 5:9 x12 6:13 x6 7:31 x2"),
        ("sorted as it opens", "yard-handgun", [poke(4, 33, 50), poke(6, 21, 1)], ["equip 4"], 130, "hand 2 1:55 x1 2:33 x50 3:12 x30 4:8 x0 5:9 x12 6:21 x1"),
        ("the side pack's last two", "side-pack", [], ["combine 8 9", "use 10"], None, None),
    ]
    for i, name in enumerate("BCD", 1):
        after.append(("layout %s" % name, "yard-handgun", ["poke 8C215EE8 1 %02X" % i], ["combine 2 5"], 130, "hand 5 1:55 x1 2:12 x27 3:8 x0 4:21 x1 5:9 x15"))

    def one(n, case):
        text = harness(rom, "%s/%d" % (out, n), data, case[1], case[2] + ["wait 20"] + ["recv touch " + t for t in case[3]] + ["wait 90", "recv state"], "touch")
        return case, touches(text), lists(text), re.findall(r"^write .*", text, re.M)
    for case, ends, got, wrote in side_by_side([lambda n=n, c=c: one(n, c) for n, c in enumerate(after)]):
        name, _, _, asked, health, want = case
        ok = ends == ["done"] * len(asked) and not wrote and got and (want is None or (got[-1] == (health, want)))
        report("cvtouch", ok, "%s: %s%s" % (name, ", ".join(asked), "" if ok else "; ended %s, then %s" % (ends, got[-1:] or "nothing")))


def cv_moments(rom, data, out):
    """CV-7"""
    door = ["poke 8C215F4C 4 00000048", "poke 8C2414EC 4 C0010000", "poke 8C215F40 4 00000001", "poke 8C215F3C 4 00010002", "poke 8C240564 4 00000000", "poke 8C240568 4 00000000", "poke 8C24056C 4 FF000200"]
    moments = [   # (its name, its state, what comes first, the touch, does the game take it)
        ("a door opening", "yard-handgun", door + ["wait 12"], "equip 3", False),
        ("a room fading in", "yard-handgun", door + ["wait 80"], "equip 3", False),
        ("a line of text", "cell-text", [], "equip 1", False),
        ("paused", "yard-handgun", ["hold START 8", "wait 60"], "equip 3", False),
        ("the map up", "yard-handgun", ["hold X 8", "wait 200"], "equip 3", False),
        ("lost", "yard-handgun", ["poke 8C241880 4 FFFFFFFF", "wait 60"], "use 4", False),
        ("a gun raised", "yard-handgun", ["hold R 60"], "equip 3", True),
        ("just after a shot", "yard-handgun", ["hold R 50", "hold R+Y 6"], "equip 3", True),
        ("running", "yard-handgun", ["hold UP+B 20"], "equip 3", True),
        ("badly hurt", "yard-handgun", ["poke 8C241880 4 14", "wait 5"], "use 4", True),
    ]
    # (a zombie at her: whatever it does, a touch is done whole or not at all)
    moments += [("a zombie, %d frames on" % w, "canteen-zombie", ["wait %d" % w], "use 4", None) for w in range(5, 420, 83)]

    def one(n, m):
        text = harness(rom, "%s/%d" % (out, n), data, m[1], m[2] + ["recv state", "recv touch " + m[3], "wait 120", "recv state"], "moment")
        return m, touches(text), lists(text), len(re.findall(r"\(item screen\)", text.splitlines()[-1] if text else ""))
    for m, ends, got, left_open in side_by_side([lambda n=n, m=m: one(n, m) for n, m in enumerate(moments)]):
        name, _, _, asked, taken = m
        changed = len(got) > 1 and got[0][1] != got[-1][1]
        ok = ends in (["done"], ["busy"]) and changed == (ends == ["done"]) and (taken is None or (ends == ["done"]) == taken)
        ok = ok and (not left_open or name == "the map up")
        report("cvmoments", ok, "%s: %s%s" % (name, "the game took it" if ends == ["done"] else "nothing", "" if ok else "; %s, %s" % (ends, got)))


def cv_saves(rom, data, out):
    """CV-11"""
    room = ["poke 8C215F4C 4 00000048", "poke 8C2414EC 4 C0010000", "poke 8C215F40 4 00000001", "poke 8C215F3C 4 00010002", "poke 8C240564 4 00000000", "poke 8C240568 4 00000000", "poke 8C24056C 4 FF000100"]
    save = room + ["wait 455", "hold UP 15", "hold RIGHT 18", "hold UP 40", "wait 5", "hold Y 8", "wait 100", "hold Y 8", "wait 120", "hold Y 8", "wait 150", "hold Y 8", "wait 200", "hold Y 8", "wait 200", "hold Y 8", "wait 700", "recv state"]
    load = ["wait 2400", "hold START 8", "wait 300", "hold START 8", "wait 300", "hold START 8", "wait 600", "hold Y 8", "wait 200", "hold Y 8", "wait 250", "hold Y 8", "wait 700", "recv state"]
    kinds = [("take in hand", "equip 3"), ("put away", "equip 5"), ("use", "use 4"), ("combine", "combine 2 5"), ("two that don't fit", "combine 3 4")]

    def one(n, kind):
        a, b = "%s/%d-save" % (out, n), "%s/%d-load" % (out, n)
        os.makedirs(a), os.makedirs(b)
        open(a + "/none.srm", "w").close()
        first = harness(rom, a, data, "yard-handgun", ["poke %X 4 001F0003" % (ITEMS + 6 * 4), "wait 20", "recv touch " + kind[1], "wait 90"] + save, "save", {"RETRODS_SAVE": a + "/none.srm"})
        shutil.copy(a + "/T1204N.A1.bin", b)
        again = harness(rom, b, data, None, load, "load", {"RETRODS_SAVE": a + "/none.srm"})
        return kind, touches(first), lists(first), lists(again)
    for kind, ends, saved, loaded in side_by_side([lambda n=n, k=k: one(n, k) for n, k in enumerate(kinds)]):
        ok = ends == ["done"] and saved and loaded and saved[-1] == loaded[-1] and "31:" not in saved[-1][1] and " 6:31 x3" not in saved[-1][1]
        report("cvsaves", ok, "%s: saved, and the same from power-on%s" % (kind[0], "" if ok else "; %s, saved %s, loaded %s" % (ends, saved[-1:], loaded[-1:])))


CHECKS = {
    "cvown": ("cv", cv_own),
    "cvmap": ("cv", cv_map),
    "cvtouch": ("cv", cv_touch),
    "cvmoments": ("cv", cv_moments),
    "cvsaves": ("cv", cv_saves),
}
