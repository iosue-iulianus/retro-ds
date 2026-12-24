"""Donkey Kong Country's checks (tools/check_games.py runs them), in a file
of their own so that a change here runs their own cases, not every game's
(tools/regress_changed.py, #215).

Donkey Kong Country (docs/games/donkey-kong-country.md; test-data/donkey-kong-country):
  dkctables  the worlds, their levels in order and their bonus rooms as the
             rules page has them, and the same tables, art and pages in 1.0,
             1.1 and 1.2
  dkcart     each picture on the pages pixel for pixel as the game draws it:
             the counters, tokens, barrel, heads, a name, the logo
  dkcmap     DKC-5: the "!" and the head on every level's row as the game's own
             map has them, for flags with none, some and all of its rooms
  dkcenter   DKC-1, 2: B on every spot of the maps, each level from each place
             it can begin at (its Star Barrel, out of its bonus rooms) and each
             boss: the page is that level's, by the name the game's map shows
             (part k of n)
  dkcwalk    DKC-1: every path of the six worlds' maps walked with the pad, there
             and back, the page read every four frames: always that world's
             (part k of n, a world each)
  dkchide    DKC-7: what's left out of the game's picture is its counters and
             nothing else, frame by frame, as a letter and a token are
             collected; the game itself runs the same
"""
import os
import re

import numpy as np
from PIL import Image

from check_lib import REPO, check_part, harness, report

DKC = "donkey-kong-country"
VERSIONS = (("1.0", "(USA).sfc", 0xE6B1), ("1.1", "(USA) (Rev 1).sfc", 0xE6B2), ("1.2", "(USA) (Rev 2).sfc", 0xE677))


def rgb(path):
    return np.asarray(Image.open(path).convert("RGB")).astype(int)


def rgba(path):
    """`dkc art`'s picture: its clear pixels are magenta"""
    p = rgb(path)
    return np.concatenate([p, 255 * (p != (255, 0, 255)).any(2)[..., None]], 2)


def dkc_tables(rom, data, out):
    page = open(os.path.join(REPO, "docs", "games", "donkey-kong-country.md")).read()
    line = re.search(r"to check against: (.*)\.\n", page).group(1)
    want = [[(m[0].strip(), int(m[1])) for m in re.findall(r"([^,]+?) (\d)(?:,|$)", w)] for w in line.split("; ")]
    first = None
    for name, tail, _ in VERSIONS:
        r = rom.replace("(USA).sfc", tail)
        if not os.path.exists(r):
            print("dkctables skip %s (no ROM)" % name)
            continue
        o = os.path.join(out, name)
        text = harness(r, o, ["wait 1", "dkc tables", "dkc art art", "dkc title title"], "tables")
        got, worlds = [x for x in text.splitlines() if x.startswith("dkc ")], []
        for x in got:
            if x.startswith("dkc world "):
                worlds.append([])
            m = re.match(r"dkc place .. (.*?) (?:rooms 0/(\d)|no rooms)$", x)
            if m:
                worlds[-1].append((m[1], int(m[2] or 0)))
        ok = [w[:-1] for w in worlds] == want and all(w[-1][1] == 0 for w in worlds) and "dkc version " + name in got
        report("dkctables", ok, "%s: %d worlds, %d levels and their bosses as the rules page has them" % (name, len(worlds), sum(len(w) - 1 for w in worlds)))
        pics = (rgba(o + "/art.png"), rgba(o + "/title.png"), [x for x in got if not x.startswith("dkc version")])
        if first:
            same = (first[0] == pics[0]).all() and (first[1] == pics[1]).all() and first[2] == pics[2]
            report("dkctables", same, "%s: the same art, title and tables as 1.0's" % name)
        first = first or pics
        # the game running: the map, then B into the level, and the title
        lines = ["wait 900", "tap START", "wait 200", "dkc state", "load %s/%s.state" % (os.path.join(data, DKC), "map-world-1" if name == "1.0" else "map-" + name),
                 "wait 2", "dkc state", "dkc page map", "tap B", "wait 420", "dkc state", "dkc page level"]
        text = [x for x in harness(r, o, lines, "running").splitlines() if x.startswith("dkc ")]
        run = (text, rgb(o + "/map.png"), rgb(o + "/level.png"))
        if name == "1.0":
            ran = run
            report("dkctables", text[0] == "dkc logo" and text[1].startswith("dkc world Kongo Jungle ") and text[-1].startswith("dkc level Barrel Cannon Canyon rooms 0/2 "), "1.0: the logo at the title, the world's page on the map, the level's in it")
        else:
            report("dkctables", text == ran[0] and (run[1] == ran[1]).all() and (run[2] == ran[2]).all(), "%s: the same pages as 1.0's at the title, on the map and in a level" % name)


def found(piece, shots):
    """is the piece somewhere on one of the pictures, every pixel of it?"""
    ys, xs = np.nonzero(piece[..., 3])
    col = piece[ys, xs, :3]
    h, w = piece.shape[:2]
    for s in shots:
        H, W = s.shape[:2]
        at = np.ones((H - h + 1, W - w + 1), bool)
        for y, x, c in zip(ys, xs, col):
            at &= (s[y:y + H - h + 1, x:x + W - w + 1] == c).all(2)
            if not at.any():
                break
        if at.any():
            return True
    return False


def dkc_art(rom, data, out):
    d = os.path.join(data, DKC)
    lines = ["load %s/level-jungle-hijinxs-before-k.state" % d, "wait 1", "poke 7E057F 1 0x07", "hold RIGHT+Y 1", "hold RIGHT+Y+B 19", "hold RIGHT+Y 24"]
    lines += [x for i in range(20) for x in ("wait 2", "shot k%02d" % i)]
    # the bananas' digits, two at a time, with the counter up
    for i in range(5):
        lines += ["poke 7E052B 1 0x%X" % (2 * i), "poke 7E052C 1 0x%X" % (2 * i + 1), "poke 7E052F 1 0x3C", "wait 2", "shot d%d" % i]
    lines += [x for i in range(16) for x in ("poke 7E052F 1 0x3C", "wait 1", "shot b%02d" % i)]
    for st, n in (("level-part-collected", 0), ("map-island-monkey-mines", 30), ("map-world-1", 2), ("level-tokens-rambi-enguarde", 20), ("level-tokens-expresso-winky", 90), ("level-barrel-cannon", 4)):
        lines += ["load %s/%s.state" % (d, st)] + [x for i in range(n) for x in ("wait 3", "shot %s-%02d" % (st, i))]
    text = harness(rom, out, lines + ["dkc art art"], "art")
    shots = {f[:-4]: rgb(os.path.join(out, f)) for f in sorted(os.listdir(out)) if f.endswith(".png") and f != "art.png"}
    art = rgba(os.path.join(out, "art.png"))
    bad = []
    n = 0
    for name, i, x, y, w, h in re.findall(r"^dkc piece (\w+) (\d+) at (\d+),(\d+) (\d+)x(\d+)$", text, re.M):
        i, x, y, w, h = int(i), int(x), int(y), int(w), int(h)
        ch = chr(33 + i)
        if name == "font" and ch not in "BarelCnoy":   # (the name over the map: Barrel Cannon Canyon)
            continue
        want = {"letter": "k", "digit": "d", "banana": "b", "balloon": "k", "barrel": "level-barrel", "token": "level-tokens", "head": "map", "font": "map-world"}[name]
        n += 1
        if not found(art[y:y + h, x:x + w], [s for k, s in shots.items() if k.startswith(want)]):
            bad.append("%s %s" % (name, ch if name == "font" else i))
    report("dkcart", n == 33 and not bad, "%d pictures as the game draws them%s" % (n, ", but not: " + ", ".join(bad) if bad else ""))
    # the logo is the title screen; the background the file select's, but for its words
    text = harness(rom, os.path.join(out, "title"), ["wait 900", "tap START", "wait 200", "shot game", "dkc title title", "tap START", "wait 200", "tap START", "wait 200", "shot menu", "dkc art art"], "title")
    o = os.path.join(out, "title")
    report("dkcart", (rgb(o + "/game.png")[:224] == rgb(o + "/title.png")).all(), "the logo is the game's title screen, pixel for pixel")
    # (the game shows the layer from its second line on)
    same = (rgb(o + "/menu.png")[:223] == rgb(o + "/art.png")[1:224, :256]).all(2)
    report("dkcart", same[:20].all() and same.mean() > .9, "the background is the file select's: %d%% of it the same, its words the rest" % (100 * same.mean()))


def dkc_map(rom, data, out):
    d = os.path.join(data, DKC)
    head = harness(rom, out, ["wait 1", "dkc tables"], "tables")
    levels = [(int(p, 16), n, int(r or 0)) for p, n, r in re.findall(r"^dkc place (..) (.*?) (?:rooms 0/(\d)|no rooms)$", head, re.M)]
    lines, want = ["load %s/map-everything.state" % d, "wait 1"], []
    # standing on each level in turn: its name, and the "!", are sprites the
    # game puts up each frame from the flags (tile 81 after the name)
    for place, name, n in levels:
        full = (1 << n) - 1 << 1
        for f in sorted({0, 1, 0x81, full, full | 1, full | 0x81, (full & ~2) | 1, full | 1 | (1 << n + 1 if n < 6 else 0)}):
            lines += ["poke 7E003E 1 0x%02X" % place, "poke 7E%04X 1 0x%02X" % (0x583 + place, f), "wait 3"] + ["peek 7E0%X 128" % a for a in (0x200, 0x280, 0x300, 0x380)] + ["dkc state"]
            want.append((name, f))
    text = harness(rom, out, lines, "map")
    blocks = re.split(r"(?=^peek 7E0200)", text, flags=re.M)[1:]
    bad, bangs = [], 0
    for (name, f), b in zip(want, blocks):
        oam = bytes.fromhex("".join(re.findall(r"^peek 7E0[23][08]0: (.*)$", b, re.M)))
        bang = any(oam[i + 2] == 0x81 and oam[i + 3] == 0x34 and oam[i + 1] < 224 for i in range(0, len(oam) - 3, 4))
        m = re.search(r"^dkc row (\w+) %s(!?) (?:rooms|no rooms)" % re.escape(name), b, re.M)
        want_head = "Kremling" if not f & 1 else "Diddy" if f & 0x80 else "Donkey"
        if not m or bool(m[2]) != bang or m[1] != want_head:
            bad.append("%s %02X" % (name, f))
        bangs += bang
    report("dkcmap", len(blocks) == len(want) and not bad and bangs > 30, "%d levels in %d ways, %d with the game's \"!\"%s" % (len(levels), len(want), bangs, "; unlike it: " + ", ".join(bad[:6]) if bad else ""))


def dkc_enter(rom, data, out):
    d = os.path.join(data, DKC)
    r = open(rom, "rb").read()
    names, levels_of, ways = r[0x38A07A:0x38A17A], r[0x3CBABA:0x3CBBBA], r[0x389853:]
    ways = ways[:ways.index(0)]

    def name(place):   # (as the game's map writes it)
        at = 0x380000 | int.from_bytes(r[0x38A1E2 + 2 * names[place]:][:2], "little")
        text = ""
        while not r[at] & 0x80:
            text, at = text + chr(r[at]), at + 1
        return text + chr(r[at] & 0x7F)

    # (every spot but the worlds' on the island)
    spots = sorted({s for i in range(0, len(ways), 3) for s in ways[i + 1:i + 3]} - {0xE6, 0xE7, 0xE8, 0xE9, 0xEB, 0xEC, 0xED})
    levels = {ways[i] for i in range(0, len(ways), 3)} | {0x68}
    starts = [(s, None) for s in spots] + [(levels_of[p], p) for p in range(0xE6) if levels_of[p] in levels and p != levels_of[p]]
    k, n = check_part()
    mine = [x for i, x in enumerate(starts) if i % n == k - 1]
    lines = []
    for spot, start in mine:
        lines += ["load %s/map-everything.state" % d, "wait 1", "poke 7E003E 1 0x%02X" % spot]
        if start is not None:
            lines.append("poke 7E%04X 1 0x%02X" % (0xF9FC + spot, start))
        lines += ["tap B", "wait 330", "dkc state"]
    got = [x for x in harness(rom, out, lines, "enter").splitlines() if re.match(r"dkc (level|logo|world)", x)]
    bad = []
    for (spot, start), g in zip(mine, got):
        shop = spot in (0xEE, 0xEF) or spot >= 0xF0
        want = "dkc logo" if shop else "dkc level %s " % name(spot)
        if not g.startswith(want):
            bad.append("%s (%02X%s): %s" % (name(spot), spot, "" if start is None else " from %02X" % start, g[4:30]))
    report("dkcenter", len(got) == len(mine) and not bad, "%d ways into the maps' %d spots, each on its own page%s" % (len(mine), len(spots), "; not: " + "; ".join(bad) if bad else ""))


def dkc_walk(rom, data, out):
    import dkc_save
    r = open(rom, "rb").read()
    ways = r[0x389853:]
    ways = ways[:ways.index(0)]
    ways = [ways[i:i + 3] for i in range(0, len(ways), 3)]
    pad = [("RIGHT", 0x3CF74B), ("LEFT", 0x3CF84B), ("UP", 0x3CF94B), ("DOWN", 0x3CFA4B)]   # (where each way leads, a byte a spot)
    beaten = {w[0]: 0x81 for w in ways}
    k, n = check_part()
    first = [(0x16, "Kongo Jungle"), (0xD9, "Monkey Mines"), (0xA5, "Vine Valley"), (0x24, "Gorilla Glacier"), (0x40, "Kremkroc Industries Inc."), (0x30, "Chimp Caverns")]
    for start, world in [w for i, w in enumerate(first) if i % n == k - 1]:
        # there and back over the whole map: down each way not walked yet, then back up it
        route, seen, spots = [], set(), {start}

        def go(s):
            for key, table in pad:
                t = r[table + s]
                joined = any({s, t} == set(w[1:]) for w in ways)
                if not joined or frozenset((s, t)) in seen:
                    continue
                back = next((b for b, tb in pad if r[tb + t] == s), None)
                seen.add(frozenset((s, t)))
                spots.add(t)
                route.append((key, t))
                go(t)
                if back:
                    route.append((back, s))
        go(start)
        o = os.path.join(out, "%02X" % start)
        os.makedirs(o, exist_ok=True)
        save = os.path.join(o, "walk.srm")
        with open(save, "wb") as f:
            f.write(dkc_save.save(start, beaten))
        lines = ["wait 900", "tap START", "wait 120", "tap START", "wait 120", "tap START", "wait 320", "tap B", "wait 600"]
        for key, t in route:
            lines += ["hold %s 6" % key] + ["wait 4", "dkc state"] * 75 + ["peek 7E003E 1"]
        text = harness(rom, o, lines, "walk", env={"RETRODS_SAVE": save})
        blocks = re.split(r"^peek 7E003E: (..)$", text, flags=re.M)
        bad, was = [], start
        for i, (key, t) in enumerate(route):
            pages = [x for x in blocks[2 * i].splitlines() if re.match(r"dkc (level|logo|world)", x)]
            off = sum(not x.startswith("dkc world %s " % world) for x in pages)
            if off or len(pages) != 75:
                bad.append("%02X to %02X: another page for %d of %d" % (was, t, off, len(pages)))
            if int(blocks[2 * i + 1], 16) != t:
                bad.append("%02X to %02X: stopped at %s" % (was, t, blocks[2 * i + 1]))
                break
            was = t
        report("dkcwalk", not bad and len(route) >= 12, "%s: %d walks over %d spots, its page all the way%s" % (world, len(route), len(spots), "; not: " + "; ".join(bad) if bad else ""))


def dkc_hide(rom, data, out):
    d = os.path.join(data, DKC)
    letter = ["hold RIGHT+Y 1", "hold RIGHT+Y+B 19", "hold RIGHT+Y 24"]
    runs = [("a letter", "level-jungle-hijinxs-before-k", ["poke 7E057F 1 0x04"], letter, 150),
            ("the fourth letter", "level-jungle-hijinxs-before-k", ["poke 7E057F 1 0x07"], letter, 330),
            ("tokens", "level-tokens-rambi-enguarde", [], ["hold RIGHT+B 14"], 130)]
    for what, st, first, moves, n in runs:
        o = os.path.join(out, what.replace(" ", "-"))
        shots, texts = {}, {}
        for v in ("on", "off"):
            lines = ["load %s/%s.state" % (d, st), "wait 1"] + first + ["dkc hide " + v, "wait 1"]
            k = 0
            for m in moves + ["wait %d" % n]:
                keys, t = m.rsplit(" ", 1)
                for _ in range(int(t)):
                    lines += ["%s 1" % keys, "shot %s%03d" % (v, k)]
                    k += 1
            texts[v] = harness(rom, o, lines + ["dumpram end-" + v], v)
            shots[v] = [rgb("%s/%s%03d.png" % (o, v, i))[:224] for i in range(k)]
        # where the counters are: the bananas', the letters', the lives' and the tokens' row
        box = np.zeros((224, 256), bool)
        box[4:28, 14:60] = box[0:34, 80:180] = box[0:36, 180:240] = True
        if what == "tokens":
            box[0:46, 70:190] = True
        diff = [(a != b).any(2) for a, b in zip(shots["on"], shots["off"])]
        left = sum(x.any() for x in diff)
        ok = "the core can't" not in texts["on"] and left > 40 and not any((x & ~box).any() for x in diff)
        report("dkchide", ok, "%s: left out in %d of %d frames, never outside the counters' places" % (what, left, len(diff)))
        same = open(o + "/end-on.ram", "rb").read() == open(o + "/end-off.ram", "rb").read()
        report("dkchide", same, "%s: the game's memory the same at the end" % what)
        # the new one rising is seen (it's on the picture though the row isn't), the row at rest isn't
        if what == "a letter":
            art = harness(rom, o, ["wait 1", "dkc art art"], "art")
            x, y = map(int, re.search(r"^dkc piece letter 0 at (\d+),(\d+)", art, re.M).groups())
            k_ = rgba(o + "/art.png")[y:y + 16, x:x + 16]
            seen = [found(k_, [s[0:60, 80:104]]) for s in shots["on"]]
            last = max([i for i, z in enumerate(seen) if z], default=-1)
            row = [found(k_, [s[12:28, 84:100]]) for s in shots["off"]]
            report("dkchide", any(seen) and row.index(True) - 1 <= last <= row.index(True) + 2, "the K seen rising until it reaches its place (frame %d), then gone" % last)


CHECKS = {
    "dkctables": ("dkc", dkc_tables),
    "dkcart": ("dkc", dkc_art),
    "dkcmap": ("dkc", dkc_map),
    "dkcenter": ("dkc", dkc_enter),
    "dkcwalk": ("dkc", dkc_walk),
    "dkchide": ("dkc", dkc_hide),
}
