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
  dkcprogress  DKC-2, 3, 5: each bonus room lights its own barrel, in the order
             they come along the level; three tokens spent once their bonus is
             over; the percentage the game's own, saved at Candy's
  dkcmoves   DKC-13: the heads, banana and balloon the picture the game shows
             at that moment; all four letters: the flash, the flight, the life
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
                 "wait 2", "tap B", "wait 420", "poke 7E0028 2 0x40", "dkc state", "dkc page level"]   # (the same moment of the animations)
        lines[4:4] = [lines[4], "wait 2", "poke 7E0028 2 0x40", "dkc state", "dkc page map"]
        text = [x for x in harness(r, o, lines, "running").splitlines() if x.startswith("dkc ")]
        run = (text, rgb(o + "/map.png"), rgb(o + "/level.png"))
        if name == "1.0":
            ran = run
            report("dkctables", text[0] == "dkc logo" and text[1].startswith("dkc world Kongo Jungle ") and text[-2].startswith("dkc level Barrel Cannon Canyon rooms 0/2 "), "1.0: the logo at the title, the world's page on the map, the level's in it")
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


def found_shape(piece, shot):
    """the piece on the picture in other colors: each of its own always the same one there"""
    ys, xs = np.nonzero(piece[..., 3])
    kinds = np.unique(piece[ys, xs, :3], axis=0, return_inverse=True)[1].ravel()
    h, w = piece.shape[:2]
    for y in range(shot.shape[0] - h + 1):
        for x in range(shot.shape[1] - w + 1):
            c = shot[y + ys, x + xs]
            if len({(k, *v) for k, v in zip(kinds, c)}) == kinds.max() + 1:
                return True
    return False


def dkc_art(rom, data, out):
    d = os.path.join(data, DKC)
    lines = ["load %s/level-jungle-hijinxs-before-k.state" % d, "wait 1", "poke 7E057F 1 0x07", "hold RIGHT+Y 1", "hold RIGHT+Y+B 19", "hold RIGHT+Y 24"]
    lines += [x for i in range(45) for x in ("wait 2", "shot k%02d" % i)]
    # the bananas' digits, two at a time, with the counter up
    for i in range(5):
        lines += ["poke 7E052B 1 0x%X" % (2 * i), "poke 7E052C 1 0x%X" % (2 * i + 1), "poke 7E052F 1 0x3C", "wait 2", "shot d%d" % i]
    lines += [x for i in range(36) for x in ("poke 7E052F 1 0x3C", "wait 1", "shot b%02d" % i)]
    lines += ["load %s/level-contest.state" % d] + ["hold RIGHT 60", "wait 60", "hold RIGHT 60", "wait 45"] + [x for i in range(30) for x in ("wait 1", "shot burst%02d" % i)]
    for st, n in (("level-part-collected", 0), ("map-island-monkey-mines", 50), ("map-world-1", 50), ("level-tokens-rambi-enguarde", 20), ("level-tokens-expresso-winky", 90), ("level-barrel-cannon", 4)):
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
        want = {"letter": "k", "digit": "d", "banana": "b", "balloon": "k" if i < 8 else "burst", "sparkle": "level-tokens", "dot": "map-world", "barrel": "level-barrel", "token": "level-tokens", "head": "map", "font": "map-world"}[name]
        n += 1
        mine, on = art[y:y + h, x:x + w], [s for k, s in shots.items() if k.startswith(want)]
        # (the balloon bursting is in that level's shade of it)
        if not (any(found_shape(mine, s[0:44, 176:220]) for s in on) if want == "burst" else found(mine, on)):
            bad.append("%s %s" % (name, ch if name == "font" else i))
    report("dkcart", n == 83 and not bad, "%d pictures as the game draws them%s" % (n, ", but not: " + ", ".join(bad) if bad else ""))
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


def rooms_along(rom):
    """each level's bonus rooms as they come along it: {level: [(across, its number)]},
    from the lists of things, sorted by where they are"""
    r = open(rom, "rb").read()
    words = {1: 1, 2: 1, 8: 1, 13: 1, 14: 1, 15: 2, 16: 2, 17: 1, 18: 2, 20: 3, 21: 1, 22: 1, 23: 1}

    def word(a):
        return r[a] | r[a + 1] << 8

    def script(s):
        got = {}
        while True:
            op = word(0x350000 | s)
            s += 2
            if op < 0x8000:
                got[op] = word(0x350000 | s)
                s += 2
                continue
            op = op >> 8 & 127
            if op == 0:
                return got
            if op == 2:
                got.update(script(word(0x350000 | s)))
            s += 2 * words.get(op, 0)

    def things(place):
        a, got = 0x3D0000 | word(0x3D8000 + 2 * place), []
        while word(a):
            k = script(word(a + 6))
            if k.get(0x0D45) in (0x14, 0x38) and k.get(0x12D9):
                got.append((word(a + 2), k[0x12D9], (k.get(0x1375) if k[0x0D45] == 0x14 else k.get(0x1561)) & 255))
            a += 8
        return got
    return things


def dkc_progress(rom, data, out):
    d = os.path.join(data, DKC)
    head = harness(rom, out, ["wait 1", "dkc tables"], "tables")
    levels = [(int(p, 16), n, int(r or 0)) for p, n, r in re.findall(r"^dkc place (..) (.*?) (?:rooms 0/(\d)|no rooms)$", head, re.M)]
    # one room found at a time, each level's page: which barrel is lit
    things = rooms_along(rom)
    lines, want = ["load %s/level-part-collected.state" % d, "wait 1"], []
    for place, name, n in levels:
        order = [(x, k) for x, k, _ in things(place)]
        for x, k, to in things(place):   # (a room entered from inside another: right after that one)
            order += [(x + .5, k2) for _, k2, _ in things(to)]
        order = [k for _, k in sorted(order)]
        if name == "Slipslide Ride":     # (it winds up from the left: the ledge over the start first)
            order = [1, 2, 3]
        for k in range(1, n + 1):
            lines += ["poke 7E0563 1 0x%02X" % place, "poke 7E%04X 1 0x%02X" % (0x583 + place, 1 << k), "dkc state"]
            want.append("dkc level %s rooms 1/%d (%s)" % (name, n, "".join(str(i + 1) if o == k else "-" for i, o in enumerate(order))))
    got = [x for x in harness(rom, out, lines, "rooms").splitlines() if x.startswith("dkc level")]
    bad = [w for w, g in zip(want, got) if not g.startswith(w + " ")]
    report("dkcprogress", len(want) == len(got) == 67 and not bad, "%d bonus rooms, each its own barrel, in the order they come along their level%s" % (len(want), "; not: " + "; ".join(bad[:4]) if bad else ""))
    # a third token, its bonus left to run out, and back: 2, then 3, then 0, each once
    lines = ["load %s/level-tokens-rambi-enguarde.state" % d, "wait 1", "poke 7E0563 1 0x16", "poke 7E0573 1 2"]
    for i in range(3400):
        lines += ["hold RIGHT+B 1" if i < 14 else "wait 1", "dkc state", "peek 7E1E15 2"]
    text = harness(rom, out, lines, "tokens")
    runs = []
    for n in re.findall(r"^dkc level .* tokens (\d) ", text, re.M):
        if not runs or runs[-1][0] != n:
            runs.append([n, 0])
        runs[-1][1] += 1
    flags = re.findall(r"^peek 7E1E15: (.*)$", text, re.M)   # (0402 the bonus, 0001 the level)
    ran = "02 04" in flags and flags[-1].strip() == "01 00"
    report("dkcprogress", ran and [r[0] for r in runs] == ["2", "3", "0"], "three of an animal's tokens: the count %s" % ", then ".join("%s for %d frames" % tuple(r) for r in runs))
    # the percentage: saved at Candy's, and the game's own in the record
    for what, pokes in (("everything but the last boss", []), ("some undone", ["poke 7E0588 1 0", "poke 7E0590 1 5", "poke 7E05EB 1 1", "poke 7E05A7 1 0"]), ("the last boss too", ["poke 7E05EB 1 1"])):
        o = os.path.join(out, what.replace(" ", "-"))
        text = harness(rom, o, ["load %s/map-everything.state" % d, "wait 1"] + pokes + ["dkc state", "poke 7E003E 1 0xFA", "tap B", "wait 400", "tap B", "wait 500"], "candy")
        save = open(os.path.join(o, "core-a", "rom-C946DCA0.srm"), "rb").read()
        ours, spot, game = int(re.search(r" done (\d+)% ", text)[1]), save[8 + 13], save[8 + 14]
        report("dkcprogress", spot == 0xFA and ours == game, "%s: %d%%, and the game's own at Candy's %d%%" % (what, ours, game))


def dkc_moves(rom, data, out):
    d = os.path.join(data, DKC)
    lines = ["wait 1", "dkc art art", "load %s/map-world-1.state" % d, "wait 2"]
    lines += [x for i in range(140) for x in ("wait 1", "shot m%03d" % i, "dkc state")]
    lines += ["load %s/level-jungle-hijinxs-before-k.state" % d, "wait 1", "poke 7E057F 1 0x07", "hold RIGHT+Y 1", "hold RIGHT+Y+B 19", "hold RIGHT+Y 14"]
    lines += [x for i in range(260) for x in ("wait 1", "shot k%03d" % i, "dkc state")]
    text = harness(rom, out, lines, "moves")
    art = rgba(os.path.join(out, "art.png"))
    piece = {(k, int(i)): art[int(y):int(y) + int(h), int(x):int(x) + int(w)] for k, i, x, y, w, h in re.findall(r"^dkc piece (\w+) (\d+) at (\d+),(\d+) (\d+)x(\d+)$", text, re.M)}
    pics = [dict(banana=int(a), balloon=int(b), head=int(c), off=int(r, 16), fly=[int(z) for z in f.split()], lives=int(l)) for l, a, b, c, r, f in
            re.findall(r"^dkc (?:world|level) .* lives (\d+).*(?:\n(?!dkc pics).*)*\ndkc pics banana (\d+) balloon (\d+) head (\d+) sparkle \d+ off (\w) flying (.*)$", text, re.M)]
    shots = {k: [rgb("%s/%s%03d.png" % (out, k, i)) for i in range(n)] for k, n in (("m", 140), ("k", 260))}
    page = {"m": pics[:140], "k": pics[140:]}

    def step(what, k, key, name, of, area, least):
        """frames where the game shows the picture the page has (its own can be a frame or two behind the memory)"""
        x0, y0, x1, y1 = area
        seen = good = 0
        for i in range(2, len(shots[k])):
            box = shots[k][i][y0:y1, x0:x1]
            near = {page[k][j][key] for j in (i - 2, i - 1, i)}
            now = [n for n in range(8) if found(piece[(name, of(n))], [box])]
            seen += bool(now)
            good += bool(now) and bool(near & set(now))
        report("dkcmoves", seen >= least and good == seen, "%s: the page's picture the game's in %d of the %d frames it's seen in" % (what, good, seen))
    step("Diddy's head on the map", "m", "head", "head", lambda n: n * 3 + 2, (104, 186, 138, 214), 100)
    step("the banana", "k", "banana", "banana", lambda n: n, (14, 6, 34, 26), 8)
    step("the balloon", "k", "balloon", "balloon", lambda n: n, (180, 4, 216, 36), 60)
    # the fourth letter: the row flashes, each flies, then the life
    ks = page["k"]
    offs = [[i for i, p in enumerate(ks) if p["off"] & 8 >> j] for j in range(4)]
    first = [next((i for i, p in enumerate(ks) if p["fly"][j]), None) for j in range(4)]
    last = [max((i for i, p in enumerate(ks) if p["fly"][j]), default=0) for j in range(4)]
    life = next((i for i, p in enumerate(ks) if p["lives"] == ks[0]["lives"] + 1), 0)
    ok = all(len(x) == 32 for x in offs) and None not in first and max(offs[3]) < first[0] < first[1] < first[2] < first[3] and 0 <= life - last[3] <= 3
    ok = ok and all(ks[last[j]]["fly"][j] > 230 for j in range(4))
    # (what's in the memory is on the game's screen a frame on)
    same = 0
    for i in range(offs[0][0], offs[3][-1] + 1):
        row = shots["k"][i + 1][8:32]
        same += [not found(piece[("letter", j)], [row]) for j in range(4)] == [i in offs[j] for j in range(4)]
    n = offs[3][-1] + 1 - offs[0][0]
    report("dkcmoves", ok and same == n, "the fourth letter: each letter there and gone as the game's in %d of the %d frames of the flash, off to the balloon at %s, the life at %d" % (same, n, first, life))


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
    "dkcprogress": ("dkc", dkc_progress),
    "dkcmoves": ("dkc", dkc_moves),
    "dkcenter": ("dkc", dkc_enter),
    "dkcwalk": ("dkc", dkc_walk),
    "dkchide": ("dkc", dkc_hide),
}
