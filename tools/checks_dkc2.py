"""Donkey Kong Country 2's checks (tools/check_games.py runs them), in a file
of their own so that a change here runs their own cases, not every game's
(tools/regress_changed.py, #215).

Donkey Kong Country 2 (docs/games/donkey-kong-country-2.md;
test-data/donkey-kong-country-2):
  dkc2tables  the worlds, their levels in order and their bonus rooms as the
              rules page has them, and the same tables, art and pages in 1.0
              and 1.1
  dkc2art     each picture on the pages pixel for pixel as the game draws it:
              counters, coins, heads, lettering, the logo; the background the
              file select's, darker
  dkc2walk    DKC2-1, 3, 5, 13: every path of a world's maps walked with the
              pad, there and back, the page read every four frames: always that
              world's; at each level the game's map writes its name, "!" and DK
              mark just as its row has them, and in French (part k of n)
  dkc2enter   DKC2-1, 2, 6: B on every spot of the maps, each level from each
              place it can begin at (its Star Barrel, out of its bonus rooms)
              and each boss: the page is that level's; a shop's is the logo
              (part k of n)
  dkc2rooms   DKC2-2, 5: each bonus room won alone lights its own Kremkoin, in
              the order they come along the level; one won for real; a room
              that counts stars leaves the player's bananas on the page
  dkc2lost    DKC2-4: the Lost World and its levels only once their toll is
              paid, though the game marks them reached from its second level on
  dkc2moves   DKC2-12: the heads and the banana the picture the game shows at
              that moment; all four letters: the flash, the flight, the life
  dkc2hide    DKC2-7: what's left out of the game's picture is its counters and
              nothing else, frame by frame; the game itself runs the same
"""
import itertools
import os
import re

import numpy as np

from check_lib import REPO, check_part, harness, report
from checks_dkc import found, found_shape, rgb, rgba

DKC2 = "donkey-kong-country-2"
VERSIONS = (("1.0", ".sfc", ""), ("1.1", " (Rev 1).sfc", "-1.1"))
PAGE = r"dkc2 (level|logo|world|as it was)"


def versions(rom):
    """[(its name, its ROM, its states' ending)] of those the owner has"""
    out = [(n, rom[:-4] + tail, st) for n, tail, st in VERSIONS]
    for n, r, _ in out:
        if not os.path.exists(r):
            print("dkc2 skip %s (no ROM)" % n)
    return [v for v in out if os.path.exists(v[1])]


class Rom:
    """the game's own tables, read here apart from src/dkc2.c"""

    def __init__(self, path):
        self.r = open(path, "rb").read()
        first = self.r.index(b">GANGPLANK GALLEON", 0x340000) - 16   # (its spot's record, just before its name)
        self.spots = self.r.index(bytes([0x0E, first & 255, first >> 8 & 255]), 0x340000)

    def word(self, a):
        return self.r[a] | self.r[a + 1] << 8

    def spot(self, s):
        """kind, level, name, French name, {pad key: the spot that way}"""
        a = 0x340000 | self.word(self.spots + 3 * s + 1)
        n, names = 0x340000 | self.word(a + 7), []
        for _ in range(2):
            names.append(self.r[n + 2:n + 2 + self.r[n]].decode("latin1"))
            n += self.r[n] + 2
        ways, link = {}, a + 11
        for i, key in enumerate(("RIGHT", "LEFT", "DOWN", "UP")):
            if self.r[a + 5] >> i & 1:
                ways[key] = self.word(link)
                link += 4
        return self.r[self.spots + 3 * s], self.word(a + 9), names[0], names[1], ways

    def level(self, n):
        """type, a bonus room's kind, exits, the places it can begin at"""
        y = 0x3D0000 | self.word(0x3D0000 + 2 * n)
        kind, t = 0, self.word(y)
        if t > 6 or t in (4, 5):
            return t, 0, [], []
        y += 2
        if t == 1:
            kind, y = self.r[y], y + 1
        y += 3
        while self.word(y):
            y += 3
        y += 6
        starts, exits = [], []
        while self.r[y] != 0xFF:
            starts.append((self.word(y + 1), self.word(y + 3)))
            y += 5
        y += 1
        while self.word(y) < 0x8000:
            exits.append(self.word(y) & 255)
            y += 2
        return t, kind, exits, starts

    def rooms(self, n):
        """its bonus rooms in the order they come along it"""
        _, _, exits, starts = self.level(0x9B if n == 0x9A else n)
        got = [(e, starts[i + 1][0]) for i, e in enumerate(exits[:8]) if e and self.level(e)[0] == 1 and self.level(e)[1]]
        if n == 0x07:   # (Hot-Head Hop: the only one the game numbers otherwise)
            got.sort(key=lambda g: g[1])
        return [e for e, _ in got]


def places(text):
    """`dkc2 tables`' levels: [(level, name, French name, [rooms])], a list a world"""
    worlds = []
    for x in text.splitlines():
        if x.startswith("dkc2 world "):
            worlds.append([])
        m = re.match(r"dkc2 place (..) (.*?) / (.*?) \|(.*)$", x)
        if m:
            worlds[-1].append((int(m[1], 16), m[2], m[3], [int(q, 16) for q in m[4].split()]))
    return worlds


def pages(text):
    return [x for x in text.splitlines() if re.match(PAGE, x)]


def dkc2_tables(rom, data, out):
    page = open(os.path.join(REPO, "docs", "games", "donkey-kong-country-2.md")).read()
    line = re.search(r"to check against: (.*?) 1 each\.\n", page, re.S).group(1)
    want = [[(m[0].strip().upper(), int(m[1])) for m in re.findall(r"([^,]+?) (\d)(?:,|$)", w)] for w in line.split("; ")[:7]]
    want.append([(n.strip().upper(), 1) for n in re.split(r", | and ", line.split("; ")[7])])
    d, first = os.path.join(data, DKC2), None
    for name, r, st in versions(rom):
        o = os.path.join(out, name)
        text = harness(r, o, ["wait 1", "dkc2 tables", "dkc2 art art", "dkc2 title title"], "tables")
        got, game = places(text), Rom(r)
        ok = [[(p[1], len(p[3])) for p in w[:-1]] for w in got] == want and all(not w[-1][3] for w in got) and "dkc2 version " + name in text
        report("dkc2tables", ok, "%s: %d worlds, %d levels and their bosses as the rules page has them" % (name, len(got), sum(len(w) - 1 for w in got)))
        bad = [p[1] for w in got for p in w if p[3] != game.rooms(p[0])]
        report("dkc2tables", not bad, "%s: each level's bonus rooms as the cartridge's record has them%s" % (name, "; not: " + ", ".join(bad) if bad else ""))
        lines = ["wait 900", "dkc2 state"]
        for s in ("map-world-1", "level-part-collected"):
            lines += ["load %s/%s%s.state" % (d, s, st), "wait 2", "poke 7E002A 2 0x40", "dkc2 state", "dkc2 page " + s]
        run = [x for x in harness(r, o, lines, "running").splitlines() if x.startswith("dkc2 ")]
        pics = [rgba(o + "/art.png"), rgb(o + "/title.png")] + [rgb("%s/%s.png" % (o, s)) for s in ("map-world-1", "level-part-collected")]
        if first is None:
            first = (got, run, pics)
            report("dkc2tables", run[0] == "dkc2 logo" and run[1].startswith("dkc2 world GANGPLANK GALLEON ") and run[-2].startswith("dkc2 level MAINBRACE MAYHEM rooms 2/3 (1-3) letters KO-G dk 0 "),
                   "%s: the logo at the title, the world's page on the map, the level's in it" % name)
        else:
            same = first[0] == got and first[1] == run and all(a.shape == b.shape and (a == b).all() for a, b in zip(first[2], pics))
            report("dkc2tables", same, "%s: the same tables, art, logo and pages as 1.0's" % name)


def pieces(text, art):
    return {(k, int(i)): art[int(y):int(y) + int(h), int(x):int(x) + int(w)] for k, i, x, y, w, h in re.findall(r"^dkc2 piece (\w+) (\d+) at (\d+),(\d+) (\d+)x(\d+)$", text, re.M)}


def dkc2_art(rom, data, out):
    d = os.path.join(data, DKC2)
    lines = ["load %s/level-before-g.state" % d, "wait 2"] + ["hold RIGHT 26"]
    lines += [x for i in range(20) for x in ("wait 3", "shot k%02d" % i)]
    # the bananas' digits two at a time, and the banana turning, with the counter up; the lives'
    for i, n in enumerate((0x10, 0x23, 0x45, 0x67, 0x89)):
        lines += ["poke 7E08BC 2 0x%X" % n, "poke 7E096D 2 0x%X" % n, "poke 7E096B 2 0x%X" % n, "poke 7E096F 2 0x3C", "wait 4", "shot d%d" % i]
    lines += [x for i in range(34) for x in ("poke 7E096F 2 0x3C", "wait 1", "shot b%02d" % i)]
    lines += ["load %s/level-before-g.state" % d, "wait 2", "poke 7E08BE 2 7", "poke 7E0973 2 0x78", "wait 40", "shot lives"]
    lines += ["load %s/level-before-coins.state" % d, "hold RIGHT 14", "wait 60"] + [x for i in range(20) for x in ("wait 2", "shot c%02d" % i)]
    lines += ["hold RIGHT 60", "wait 60"] + [x for i in range(20) for x in ("wait 2", "shot dk%02d" % i)]
    # (the Kremkoin at the top of the screen: where it lies, ropes are in front)
    lines += ["load %s/level-bonus-kremkoin.state" % d, "hold RIGHT 60", "wait 30"] + [x for i in range(20) for x in ("wait 2", "shot q%02d" % i)]
    # (the letter lying by the start, turning; then its animation K's, O's and N's own)
    for i, script in enumerate((0x660E, 0x663C, 0x666A, 0x6698)):
        lines += ["load %s/level-before-g.state" % d, "poke 7E0FF4 2 0x%X" % script, "wait 6"] + [x for j in range(12) for x in ("wait 3", "shot t%d%02d" % (i, j))]
    for st in ("map-world-1", "map-boss-reached", "map-krem-quay", "map-krazy-kremland", "map-lost-world"):
        lines += ["load %s/%s.state" % (d, st)] + [x for i in range(70 if st < "map-kr" or st == "map-world-1" else 1) for x in ("wait 1", "shot %s-%02d" % (st, i))]
    text = harness(rom, out, lines + ["dkc2 art art"], "art")
    shots = {f[:-4]: rgb(os.path.join(out, f)) for f in sorted(os.listdir(out)) if f.endswith(".png") and f != "art.png"}
    piece = pieces(text, rgba(os.path.join(out, "art.png")))
    o = os.path.join(out, "menu")
    harness(rom, o, ["wait 900"] + [x for i in range(12) for x in ("shot game%d" % i, "wait 9")] + ["dkc2 title title", "tap START", "wait 200"] + [x for i in range(40) for x in ("wait 1", "shot m%02d" % i)], "menu", env={"RETRODS_SAVE": os.path.join(d, "map-world-1.srm")})
    menu = [rgb("%s/m%02d.png" % (o, i)) for i in range(40)]
    written = set("MAINBRACEMAYHEMTOPSAILTROUBLESLIMECLIMB!HORNETHOLEJUNGLEJINX")   # (the names over those maps)
    where = {"letter": "k", "digit": "d", "banana": "b", "lives": "lives", "coin": "c", "dkcoin": "dk", "kremkoin": "q", "head": "map", "font": "map"}
    bad, n = [], 0
    for (name, i), mine in piece.items():
        ch = chr(0x21 + i)
        where["letterturn"] = "t%d" % (i // 8)
        if name in ("dot", "percent") or (name == "font" and ch not in written):
            continue
        n += 1
        on = menu if name.startswith("small") else [s for k, s in shots.items() if re.match(where[name] + r"(\d|-|$)" if name != "head" and name != "font" else "map", k)]
        area = {"coin": (0, 54, 88, 160), "letter": (0, 40, 70, 170), "digit": (0, 40, 0, 60), "banana": (0, 40, 0, 40), "lives": (0, 50, 190, 256), "smalldk": (50, 78, 120, 192)}
        y0, y1, x0, x1 = area.get({"kremkoin": "coin", "dkcoin": "coin", "smallkremkoin": "smalldk"}.get(name, name), (0, 240, 0, 256))
        on = [s[y0:y1, x0:x1] for s in on]
        if name == "font":   # (over the map or under it, one picture a map)
            on = [t for k, s in shots.items() if k.startswith("map") and k.endswith("-00") for t in (s[0:40], s[190:])]
        if name == "head":   # (a map each of them is on)
            on = [s for k, s in shots.items() if k.startswith("map-boss-reached")]
        # (each of a turning thing's pictures is up for four frames)
        on = on[::2] if name.endswith("coin") and not name.startswith("small") else on[::3] if name in ("head", "banana") or name.startswith("small") else on
        if not (mostly if name in ("coin", "kremkoin", "dkcoin") else found)(mine, on):
            bad.append("%s %s" % (name, ch if name == "font" else i))
    report("dkc2art", n > 130 and not bad, "%d pictures as the game draws them%s" % (n, ", but not: " + ", ".join(bad) if bad else ""))
    report("dkc2art", found_shape(piece[("percent", 0)], menu[0][50:80, 200:256]), "the percent sign the file select's, but for how bright")
    # (a twinkle moves about over the title: each pixel in one of twelve pictures)
    same = np.any([(rgb("%s/game%d.png" % (o, i))[:224] == rgb(o + "/title.png")).all(2) for i in range(12)], 0)
    report("dkc2art", same.all(), "the logo is the game's title screen, pixel for pixel")
    # the background: the file select's treasure map in half its light, below the chosen line, which is lit
    ours, theirs = rgba(os.path.join(out, "art.png"))[85:224, :256, :3].sum(2).ravel(), menu[0][84:223].sum(2).ravel()
    like = np.corrcoef(ours, theirs)[0, 1]
    report("dkc2art", like > .8, "the background is the file select's: %.2f alike, its words the rest" % like)


def mostly(piece, shots, part=.75):
    """the same, but for a corner with something in front of it (a coin's number, beside it)"""
    ys, xs = np.nonzero(piece[..., 3])
    col = piece[ys, xs, :3]
    h, w = piece.shape[:2]
    for s in shots:
        at = np.zeros((s.shape[0] - h + 1, s.shape[1] - w + 1), int)
        for y, x, c in zip(ys, xs, col):
            at += (s[y:y + at.shape[0], x:x + at.shape[1]] == c).all(2)
        if at.max() >= part * len(ys):
            return True
    return False


def words(piece, text):
    """the map's lettering put together: 8 pixels a letter"""
    im = np.zeros((16, 8 * len(text), 4), int)
    for i, c in enumerate(text):
        if c != " ":
            im[:, i * 8:i * 8 + 8] = piece[("font", ord(c) - 0x21)]
    return im


# (the map, where the walk begins, the world's name): Krazy Kremland's first map has two parts, its second between them
WALKS = [(1, 0x41, "GANGPLANK GALLEON"), (2, 0x10, "CROCODILE CAULDRON"), (3, 0x1B, "KREM QUAY"), (4, 0x50, "KRAZY KREMLAND"), (4, 0x45, "KRAZY KREMLAND"), (9, 0x49, "KRAZY KREMLAND"),
         (5, 0x28, "GLOOMY GULCH"), (6, 0x34, "K. ROOL'S KEEP"), (7, 0x5B, "THE FLYING KROCK"), (10, 0x5E, "LOST WORLD"), (12, 0x66, "LOST WORLD"), (14, 0x6E, "LOST WORLD")]
OFF_MAP = {0x44, 0x4E, 0x4F, 0x52}   # (where Krazy Kremland's paths go over to its other map)


def dkc2_walk(rom, data, out):
    import dkc2_save
    k, n = check_part()
    every = versions(rom)
    game = Rom(rom)
    todo = [(w, every[i % len(every)], i % 3 == 1) for i, w in enumerate(WALKS)]   # (the versions by turns, every third in French)
    for (m, start, world), (version, r, _), french in [t for i, t in enumerate(todo) if i % n == k - 1]:
        route, seen = [], set()

        def go(s):
            for key, t in game.spot(s)[4].items():
                if frozenset((s, t)) in seen or t in OFF_MAP:
                    continue
                seen.add(frozenset((s, t)))
                route.append((key, t))
                go(t)
                back = next((b for b, u in game.spot(t)[4].items() if u == s), None)
                route.append((back, s))
        go(start)
        spots = {start} | {t for _, t in route}
        # a level in three has all its rooms won, one all but one, one none; every other has its DK Coin
        states, rooms, coins = {}, [], []
        levels = {}
        for i, s in enumerate(sorted(range(0x78), key=lambda s: (s not in spots, s))):
            kind, level = game.spot(s)[:2]
            states[s] = 1
            if kind in (0x0E, 0x10) and level and s > 8:
                states[s] = 2 + i % 2
                mine = game.rooms(level) if kind == 0x0E else []
                won = mine if i % 3 == 0 else mine[1:] if i % 3 == 1 else []
                rooms += won
                if i % 2 and kind == 0x0E:
                    coins.append(level)
                levels[s] = (bool(mine) and won == mine, level in coins)
        o = os.path.join(out, "%X-%02X" % (m, start))
        os.makedirs(o, exist_ok=True)
        save = os.path.join(o, "walk.srm")
        with open(save, "wb") as f:
            f.write(dkc2_save.save(m, start, states, rooms, coins, paths=range(0x6C), tolls=range(2, 7)))
        lines = ["wait 1", "dkc2 art art", "wait 900", "tap START", "wait 200"] + (["poke 7E0617 2 1"] if french else []) + ["tap START", "wait 500", "shot at000"]
        for i, (key, t) in enumerate(route):
            lines += ["hold %s 6" % key] + ["wait 4", "dkc2 state"] * 40 + ["peek 7E06AB 1", "shot at%03d" % (i + 1)]
        text = harness(r, o, lines, "walk", env={"RETRODS_SAVE": save})
        piece = pieces(text, rgba(o + "/art.png"))
        blocks = re.split(r"^peek 7E06AB: (..) ?$", text, flags=re.M)
        bad, was, read = [], start, 0
        for i, (key, t) in enumerate([(None, start)] + route):
            if i:
                got = pages(blocks[2 * i - 2])
                off = sum(not (x.startswith("dkc2 world ") and (french or x.startswith("dkc2 world %s bananas" % world))) for x in got[-40:])
                if off or len(got) < 40:
                    bad.append("%02X to %02X: another page for %d of %d" % (was, t, off, len(got)))
                if int(blocks[2 * i - 1], 16) != t:
                    bad.append("%02X to %02X: stopped at %s" % (was, t, blocks[2 * i - 1]))
                    break
            was = t
            if t not in levels or (t, "read") in seen:
                continue
            seen.add((t, "read"))
            full, dk = levels[t]
            name = game.spot(t)[2 + french]
            shot = rgb("%s/at%03d.png" % (o, i))
            band = [shot[0:40], shot[190:224]]
            text_ = name + ("!" if full else "") + (' "@' if dk else "")
            if not found(words(piece, text_), band) or (not full and found(words(piece, name + "!"), band)) or (not dk and found(words(piece, '"@'), band)):
                bad.append("%s isn't written so there" % text_)
            row = re.findall(r"^dkc2 row \w+ %s(!?)( DK)? (?:rooms|no rooms)" % re.escape(name), blocks[0 if i == 0 else 2 * i - 2] if i else blocks[0], re.M)
            if row and row[-1] != ("!" if full else "", " DK" if dk else ""):
                bad.append("%s: its row says %s" % (text_, row[-1]))
            read += 1
        report("dkc2walk", not bad and read >= 1 and len(route) >= 2, "%s, map %X (%s%s): %d walks over %d spots, its page all the way, %d levels named as the game does%s" % (
            world, m, version, ", in French" if french else "", len(route), len(spots), read, "; not: " + "; ".join(bad[:5]) if bad else ""))


def dkc2_enter(rom, data, out):
    d, game = os.path.join(data, DKC2), Rom(rom)
    starts = []
    for s in list(range(9, 0x78)):
        kind, level, name = game.spot(s)[:3]
        if len(name) < 2 or not kind or (kind in (0x0E, 0x10) and not level) or name.startswith("RETURN"):
            continue
        ways = range(len(game.level(level)[3])) if kind == 0x0E and level != 0x9A else [0]
        starts += [(s, w) for w in ways]
    k, n = check_part()
    mine = [x for i, x in enumerate(starts) if i % n == k - 1]
    every = versions(rom)
    version, r, st = every[k % len(every)]
    lines = []
    for spot, start in mine:
        kind, level = game.spot(spot)[:2]
        lines += ["load %s/map-world-1%s.state" % (d, st), "wait 1", "poke 7E06AB 2 0x%02X" % spot, "poke 7E%04X 1 1" % (0x3200 + 4 * spot), "poke 7E%04X 1 0x%02X" % (0x3201 + 4 * spot, kind)]
        if start:   # (as after a Star Barrel: the level it's in, and where one begins)
            lines += ["poke 7E08AC 2 0x%02X" % level, "poke 7E08AA 2 %d" % start]
        lines += ["tap B", "wait 290", "dkc2 state", "peek 7E08A6 1"]
    text = harness(r, out, lines, "enter")
    got, at = pages(text), re.findall(r"^peek 7E08A6: (..)", text, re.M)
    bad = []
    for (spot, start), g, a in zip(mine, got, at):
        kind, level, name = game.spot(spot)[:3]
        want = "dkc2 level %s " % name if kind in (0x0E, 0x10) else "dkc2 logo"
        if not (g + " ").startswith(want) or (start and int(a, 16) not in (start, 1)):
            # (1: it began beside the Star Barrel, and touched it)
            bad.append("%s (%02X from %d, it says %s): %s" % (name, spot, start, a, g[5:40]))
    report("dkc2enter", len(got) == len(mine) and not bad, "%s: %d ways into the maps' spots, each on its own page%s" % (version, len(mine), "; not: " + "; ".join(bad[:6]) if bad else ""))


def dkc2_rooms(rom, data, out):
    d, game = os.path.join(data, DKC2), Rom(rom)
    levels = [p for w in places(harness(rom, out, ["wait 1", "dkc2 tables"], "tables")) for p in w]
    lines, want = ["load %s/level-part-collected.state" % d, "wait 1"] + ["poke 7E%04X 1 0" % (0x59B2 + i) for i in range(32)], []
    for level, name, _, _ in levels:
        rooms = game.rooms(level) if level in {game.spot(s)[1] for s in range(9, 0x78) if game.spot(s)[0] == 0x0E} else []
        for i, r in enumerate(rooms):
            at = 0x59B2 + r // 8
            lines += ["poke 7E08A8 2 0x%02X" % level, "poke 7E%04X 1 0x%02X" % (at, 1 << r % 8), "dkc2 state", "poke 7E%04X 1 0" % at]
            want.append("dkc2 level %s rooms 1/%d (%s) " % (name, len(rooms), "".join(str(j + 1) if j == i else "-" for j in range(len(rooms)))))
    got = pages(harness(rom, out, lines, "rooms"))
    bad = [w for w, g in zip(want, got) if not g.startswith(w)]
    report("dkc2rooms", len(want) == len(got) == 73 and not bad, "%d bonus rooms, each its own Kremkoin, in the order they come along their level%s" % (len(want), "; not: " + "; ".join(bad[:4]) if bad else ""))
    # one won: the Kremkoin taken in Pirate Panic's first, the game back in the level
    got = pages(harness(rom, out, ["load %s/level-bonus-kremkoin.state" % d, "wait 1", "dkc2 state", "hold RIGHT 60"] + ["wait 2", "dkc2 state"] * 700, "won"))
    runs = [g for i, g in enumerate(got) if i == 0 or g.split(" bananas")[0] != got[i - 1].split(" bananas")[0]]
    ok = "rooms 0/2 " in runs[0] and any("PIRATE PANIC rooms 1/2 (1-)" in g for g in runs) and not any("logo" in g or "world" in g for g in runs)
    report("dkc2rooms", ok, "a Kremkoin taken in Pirate Panic's first room: its page all through, 0/2 then 1/2")
    # stars instead of bananas
    for name, r, st in versions(rom):
        text = harness(r, os.path.join(out, name), ["load %s/level-star-bonus%s.state" % (d, st), "wait 2", "dkc2 state", "peek 7E08BC 2"] + ["wait 4", "dkc2 state"] * 600 + ["peek 7E00D3 1"], "stars")
        got = [g for g in pages(text) if "as it was" not in g]
        report("dkc2rooms", all("HOT-HEAD HOP rooms 1/3 (-2-)" in g and " bananas 34 " in g for g in got) and "peek 7E08BC: 60 00" in text and "peek 7E00D3: 07" in text,
               "%s: 60 stars on the game's counter, the player's 34 bananas on the page, and after it" % name)


def dkc2_lost(rom, data, out):
    d = os.path.join(data, DKC2)
    text = harness(rom, out, ["load %s/map-mainbrace-beaten.state" % d, "wait 2", "dkc2 state", "peek 7E5989 8", "poke 7E08FA 1 4", "dkc2 look 7", "dkc2 state", "poke 7E08FA 1 0x54", "dkc2 state"], "lost")
    b = re.split(r"(?=^dkc2 world )", text, flags=re.M)[1:]
    rows = [re.findall(r"^dkc2 row \w+ (.*?) (?:rooms|no rooms)", x, re.M) for x in b]
    marked = any(int(x, 16) for x in re.search(r"^peek 7E5989: (.*)$", text, re.M)[1].split())   # (the game's own table: reached)
    report("dkc2lost", marked and " worlds 01" in b[0] and "LOST" not in b[0], "two levels beaten, the Lost World's marked reached: nothing of it on the page")
    report("dkc2lost", " worlds 81" in b[1] and rows[1] == ["JUNGLE JINX"], "Crocodile Cauldron's toll paid: the Lost World with Jungle Jinx alone")
    report("dkc2lost", rows[2] == ["JUNGLE JINX", "KLOBBER KARNAGE", "ANIMAL ANTICS"], "three tolls paid: those three, in the order of their worlds")


def dkc2_moves(rom, data, out):
    d = os.path.join(data, DKC2)
    lines = ["wait 1", "dkc2 art art", "load %s/map-world-1.state" % d, "wait 2"]
    lines += [x for i in range(140) for x in ("wait 1", "shot m%03d" % i, "dkc2 state")]
    lines += ["load %s/level-before-g.state" % d, "wait 1", "poke 7E096F 2 0xF0"] + ["hold RIGHT 24"]
    lines += [x for i in range(300) for x in ("wait 1", "shot k%03d" % i, "dkc2 state")]
    text = harness(rom, out, lines, "moves")
    piece = pieces(text, rgba(os.path.join(out, "art.png")))
    pics = [dict(banana=int(a), head=int(h), off=int(o, 16), fly=[int(z) for z in f.split()], lives=int(l)) for l, a, h, o, f in
            re.findall(r"^dkc2 (?:world|level) .* lives (\d+).*\ndkc2 pics banana (\d+) coin \d+ kremkoin \d+ head (\d+) letter \d off (\w) flying (.*)$", text, re.M)]
    shots = {k: [rgb("%s/%s%03d.png" % (out, k, i)) for i in range(n)] for k, n in (("m", 140), ("k", 300))}
    page = {"m": pics[:140], "k": pics[140:]}

    def step(what, k, key, of, sheets, area, least):
        """frames where the game shows the picture the page has (its own can be a frame or two behind the memory)"""
        x0, y0, x1, y1 = area
        seen = good = 0
        for i in range(2, len(shots[k])):
            box = shots[k][i][y0:y1, x0:x1]
            near = {page[k][j][key] for j in (i - 2, i - 1, i)}
            now = {p for p in range(sheets) if found(piece[of(p)], [box])}
            seen += bool(now)
            good += bool(now & near)
        report("dkc2moves", seen >= least and good == seen, "%s: the page's picture the game's in %d of the %d frames it's seen in" % (what, good, seen))
    step("Diddy's head on the map", "m", "head", lambda p: ("head", p * 4), 16, (24, 60, 50, 92), 120)
    step("the banana", "k", "banana", lambda p: ("banana", p), 8, (4, 4, 28, 28), 60)
    # the collected letters' turn: the game's pictures in the game's order, as long as each is up on the one lying in the level, then a rest
    text = harness(rom, out, ["load %s/level-before-g.state" % d] + [x for i in range(300) for x in ("wait 1", "shot g%03d" % i if i < 80 else "", "dkc2 state") if x] + ["poke 7E0902 2 0"] + ["wait 1", "dkc2 state"] * 260, "turn")
    turn = [int(x) for x in re.findall(r"^dkc2 pics .* letter (\d) off", text, re.M)]
    runs = lambda l: [(v, len(list(g))) for v, g in itertools.groupby(l)]
    ours, theirs = runs(turn[:300]), runs([next((p for p in range(8) if found(piece[("letterturn", 24 + p)], [rgb("%s/g%03d.png" % (out, i))])), None) for i in range(80)])
    starts = [i for i in range(1, 300) if turn[i] == 1 and turn[i - 1] == 0]
    full = [ours[i:i + 7] for i in range(len(ours) - 7) if ours[i][0] == 1 and i]
    good = full and all(r == [(k, 4) for k in range(1, 8)] for r in full) and all(n == 4 for _, n in theirs[1:-1]) and all(b[0] == (a[0] + 1) % 8 for a, b in zip(theirs, theirs[1:]))
    report("dkc2moves", bool(good), "the collected letters turn once, 4 frames a picture, as the game's own does lying in the level (from frame %s)" % starts)
    report("dkc2moves", not any(turn[302:]), "with none collected, none turns")
    # all four letters: the row flashes, each flies, then the life
    ks = page["k"]
    offs = [i for i, p in enumerate(ks) if p["off"] == 15]
    first = [next((i for i, p in enumerate(ks) if p["fly"][j]), None) for j in range(4)]
    last = [max((i for i, p in enumerate(ks) if p["fly"][j]), default=0) for j in range(4)]
    life = next((i for i, p in enumerate(ks) if p["lives"] == ks[0]["lives"] + 1), 0)
    ok = 16 <= len(offs) <= 28 and None not in first and max(offs) < first[0] < first[1] < first[2] < first[3] and 0 <= life - last[3] <= 24
    ok = ok and all(ks[last[j]]["fly"][j] > 230 for j in range(4))
    # (what's in the memory is on the game's screen a frame on)
    row = [not found(piece[("letter", 3)], [shots["k"][i + 1][4:32, 130:170]]) for i in range(offs[0], offs[-1] + 1)] if offs else []
    same = sum(a == (i in offs) for a, i in zip(row, range(offs[0], offs[-1] + 1))) if offs else 0
    report("dkc2moves", ok and same == len(row), "all four letters: gone as the game's in %d of the %d frames of the flash, off to the lives at %s, the life at %d" % (same, len(row), first, life))


def dkc2_hide(rom, data, out):
    d = os.path.join(data, DKC2)
    # what's played, and where its counters are: the bananas', the lives', then the letters' or the coin's
    bananas, lives = (4, 28, 4, 48), (0, 44, 196, 248)
    show = ["poke 7E096F 2 0x100", "poke 7E0973 2 0x78", "poke 7E08BE 2 9"]
    runs = [("the fourth letter", "level-before-g", ["hold RIGHT 26"], 330, [bananas, lives, (0, 48, 64, 255)], 60),
            ("a Banana Coin", "level-before-coins", ["hold RIGHT 14"], 240, [bananas, lives, (0, 60, 72, 176)], 60),
            ("a DK Coin", "level-before-coins", ["hold RIGHT 60"], 240, [bananas, lives, (0, 60, 72, 176)], 60),
            ("a Kremkoin", "level-bonus-kremkoin", ["hold RIGHT 60"], 200, [bananas, lives, (0, 60, 72, 176)], 60),
            ("a room of stars", "level-star-bonus", ["hold RIGHT 20"], 120, [lives], 10)]
    for what, st, moves, n, boxes, least in runs:
        o = os.path.join(out, what.replace(" ", "-"))
        shots, texts = {}, {}
        for v in ("on", "off"):
            lines = ["load %s/%s.state" % (d, st), "wait 1"] + show + ["dkc2 hide " + v, "wait 1"]
            k = 0
            for m in moves + ["wait %d" % n]:
                keys, t = m.rsplit(" ", 1)
                for _ in range(int(t)):
                    lines += ["%s 1" % keys, "shot %s%03d" % (v, k)]
                    k += 1
            texts[v] = harness(rom, o, lines + ["dumpram end-" + v], v)
            shots[v] = [rgb("%s/%s%03d.png" % (o, v, i))[:224] for i in range(k)]
        box = np.zeros((224, 256), bool)
        for y0, y1, x0, x1 in boxes:
            box[y0:y1, x0:x1] = True
        diff = [(a != b).any(2) for a, b in zip(shots["on"], shots["off"])]
        left = sum(x.any() for x in diff)
        astray = [i for i, x in enumerate(diff) if (x & ~box).any()]
        report("dkc2hide", "the core can't" not in texts["on"] and left > least and not astray,
               "%s: left out in %d of %d frames, never outside the counters' places%s" % (what, left, len(diff), "; but at " + str(astray[:4]) if astray else ""))
        same = open(o + "/end-on.ram", "rb").read() == open(o + "/end-off.ram", "rb").read()
        report("dkc2hide", same, "%s: the game's memory the same at the end" % what)


CHECKS = {
    "dkc2tables": ("dkc2", dkc2_tables),
    "dkc2art": ("dkc2", dkc2_art),
    "dkc2walk": ("dkc2", dkc2_walk),
    "dkc2enter": ("dkc2", dkc2_enter),
    "dkc2rooms": ("dkc2", dkc2_rooms),
    "dkc2lost": ("dkc2", dkc2_lost),
    "dkc2moves": ("dkc2", dkc2_moves),
    "dkc2hide": ("dkc2", dkc2_hide),
}
