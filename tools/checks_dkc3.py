"""Donkey Kong Country 3's checks (tools/check_games.py runs them), in a file
of their own so that a change here runs their own cases, not every game's
(tools/regress_changed.py, #215).

Donkey Kong Country 3 (docs/games/donkey-kong-country-3.md;
test-data/donkey-kong-country-3):
  dkc3tables  the worlds, their levels in order and their bonus rooms as the
              cartridge's own records have them, the names as the game unpacks
              them, English and French
  dkc3art     each picture on the pages pixel for pixel as the game draws it:
              counters, coins, letters, items, lettering, the television, the
              logo
  dkc3maps    DKC3-3, 6, 14: each world's map from saves that differ: every
              level's flag on the map is the one its row has, and at each spot
              the game writes the name, with "!" or without, as its row does
              (part k of n)
  dkc3enter   DKC3-1, 2, 4: every level and boss, and every house and cave
              entered from the maps: the level's page, or the status page
              (part k of n)
  dkc3rooms   DKC3-2, 6: each bonus room entered, its level's page still up,
              and won alone it lights its own Bonus Coin; one won for real; a
              room that counts leaves the player's bananas on the page
  dkc3moves   DKC3-11: the banana the picture the game shows at that moment;
              the letters' turn; all four: the flash, the flight, the life
  dkc3hide    DKC3-8: what's left out of the game's picture is its counters and
              nothing else, frame by frame; the game itself runs the same
"""
import itertools
import os
import re

import numpy as np

from check_lib import check_part, harness, report
from checks_dkc import found, rgb, rgba
from checks_dkc2 import mostly, words

DKC3 = "donkey-kong-country-3"
WORLDS = 8
LEVELS = range(0x25, 0x4D)
PAGE = r"dkc3 (level|list|status|logo|as it was)"


class Rom:
    """the game's own tables, read here apart from src/dkc3.c"""

    def __init__(self, path):
        self.r = open(path, "rb").read()

    def word(self, a):
        return self.r[a] | self.r[a + 1] << 8

    def spots(self, world):
        """a map's spots: [(which name, what it is)]; 0 the big one"""
        at = lambda w: 0x340000 | self.word((0x340000 | self.word(0x34CFB9 + 2 * w)) + 6)
        a, out = at(world), []
        end = min((at(w) for w in range(WORLDS + 1) if at(w) > a), default=a + 11 * 9)
        while a + 11 <= end:
            out.append((self.r[a] & 0x7F, self.r[a + 1]))
            a += 11
        return out

    def rooms(self, level):
        """a level's bonus rooms: its ways out that lead to one"""
        a = 0x3D0000 | self.word(0x3D0000 + 2 * level)
        if self.word(a) != 1:
            return []
        a += 15
        while self.r[a] != 0xFF:
            a += 5
        out, a = [], a + 1
        while self.word(a) != 0xFFFF:
            if self.r[a] >= 0x50:
                out.append(self.r[a])
            a += 2
        return out


def pages(text):
    return [x for x in text.splitlines() if re.match(PAGE, x)]


def places(text):
    """`dkc3 tables`: [(level, name, French name, [rooms])], a list a world"""
    worlds = []
    for x in text.splitlines():
        if x.startswith("dkc3 world "):
            worlds.append([])
        m = re.match(r"dkc3 place (..) (.*?) / (.*?) \|(.*)$", x)
        if m:
            worlds[-1].append((int(m[1], 16), m[2], m[3], [int(q, 16) for q in m[4].split()]))
    return worlds


def pieces(text, art):
    return {(k, int(i)): art[int(y):int(y) + int(h), int(x):int(x) + int(w)] for k, i, x, y, w, h in re.findall(r"^dkc3 piece (\w+) (\d+) at (\d+),(\d+) (\d+)x(\d+)$", text, re.M)}


def ram(path):
    return open(path, "rb").read()


def names_of(m):
    """the maps' names in the game's memory, as it unpacked them"""
    out = []
    for i in range(0x55):
        a = 0xA9DE + (m[0xA7BA + 2 * i] | m[0xA7BB + 2 * i] << 8)
        out.append(m[a:m.index(b"\0", a)].decode("latin1"))
    return out


def dkc3_tables(rom, data, out):
    d, game = os.path.join(data, DKC3), Rom(rom)
    text = harness(rom, out, ["wait 1", "dkc3 tables"] + [x for st in ("map-world-2", "map-french") for x in ("load %s/%s.state" % (d, st), "wait 2", "dumpram " + st)], "tables")
    got = places(text)
    want = []
    for w in range(1, WORLDS + 1):
        here = [k for _, k in game.spots(w)]
        want.append([k for k in here if k in LEVELS] + [k for k in here if k == 0x1C + w])
    report("dkc3tables", [[p[0] for p in w] for w in got] == want, "%d worlds, %d places in the order of their maps' paths" % (len(got), sum(map(len, got))))
    bad = [p[1] for w in got for p in w if p[3] != game.rooms(p[0])]
    n = [len(p[3]) for w in got for p in w[:-1]]
    report("dkc3tables", not bad and sorted(n) == [0] + [2] * 36 + [3] * 3, "%d bonus rooms, each level's as the cartridge's record has them%s" % (sum(n), "; not: " + ", ".join(bad) if bad else ""))
    for i, st in enumerate(("map-world-2", "map-french")):
        names, bad = names_of(ram("%s/%s.ram" % (out, st))), []
        for w in range(1, WORLDS + 1):
            for which, k in game.spots(w):
                p = next((p for p in got[w - 1] if p[0] == k), None)
                if p and p[1 + i] != names[which - 1]:
                    bad.append(p[1 + i])
        report("dkc3tables", not bad, "the names in %s as the game unpacks them%s" % ("French" if i else "English", "; not: " + ", ".join(bad[:5]) if bad else ""))


def lit(piece, shots, glass):
    """is the piece on one of the pictures of the television, with what its
    glass mirrors added to it as the game does? (its pages leave that out)"""
    ys, xs = np.nonzero(piece[..., 3])
    col, h, w = piece[ys, xs, :3] >> 3, *piece.shape[:2]
    for s in shots:
        at = np.ones((s.shape[0] - h + 1, s.shape[1] - w + 1), bool)
        for y, x, c in zip(ys, xs, col):
            part = np.s_[y:y + at.shape[0], x:x + at.shape[1]]
            at &= (np.minimum(31, (glass[part] >> 3) + c) == s[part] >> 3).all(2)
            if not at.any():
                break
        if at.any():
            return True
    return False


def dkc3_art(rom, data, out):
    d = os.path.join(data, DKC3)
    lines = ["wait 1", "dkc3 art art", "dkc3 title title"]
    # the television, its coins turning and its bird looking round
    lines += ["load %s/house-television.state" % d] + [x for i in range(240) for x in ("wait 3", "shot tv%03d" % i)][:2 * 90]
    # the letter lying by the start, turning; then as each of the others does
    for i, script in enumerate(LETTERS):
        lines += ["load %s/level-before-g.state" % d, "poke 7E%04X 2 0x%X" % (LETTER_OBJECT + 0x40, 0x144 + i), "poke 7E%04X 2 0x%04X" % (LETTER_OBJECT + 0x46, script), "poke 7E%04X 2 0x172" % (LETTER_OBJECT + 0x12), "poke 7E%04X 2 0x1F4" % (LETTER_OBJECT + 0x16), "wait 6"] + [x for j in range(14) for x in ("wait 3", "shot k%d%02d" % (i, j))]
    for i, n in enumerate((0x10, 0x23, 0x45, 0x67, 0x89)):
        lines += ["poke 7E05D3 2 0x%X" % n, "poke 7E18CD 2 0x%X" % n, "poke 7E18CB 2 0x%X" % n, "poke 7E18CF 2 0x3C", "wait 4", "shot d%d" % i]
    lines += [x for i in range(12) for x in ("poke 7E18CF 2 0x3C", "wait 3", "shot b%02d" % i)] + ["poke 7E18D5 2 0x78", "wait 40", "shot lives"]
    lines += ["load %s/level-before-coins.state" % d, "hold RIGHT 40", "wait 40"] + [x for i in range(16) for x in ("wait 2", "shot bear%02d" % i)]
    lines += ["hold RIGHT 60", "wait 60"] + [x for i in range(26) for x in ("wait 2", "shot dk%02d" % i)]
    lines += ["load %s/level-bonus-coin.state" % d, "poke 7E%04X 2 0x204" % BONUS_COIN_Y] + [x for i in range(16) for x in ("wait 2", "shot bonus%02d" % i)]
    maps = ("map-new-game", "map-world-2", "map-krematoa", "map-french", "map-before-wrinkly")
    lines += [x for st in maps for x in ("load %s/%s.state" % (d, st), "wait 2", "shot " + st)]
    text = harness(rom, out, lines, "art")
    shots = {f[:-4]: rgb(os.path.join(out, f)) for f in sorted(os.listdir(out)) if f.endswith(".png") and f not in ("art.png", "title.png")}
    piece = pieces(text, rgba(os.path.join(out, "art.png")))
    frame, room, tray = piece[("frame", 0)], piece[("room", 0)], piece[("tray", 0)]
    glass = np.where(room[..., 3:] > 0, room, frame)[..., :3].astype(int)
    on_tv = ("tvbear", "tvbonus", "tvdk", "bird", "clock", "cog", "unknown", "numbers", "held", "given", "skis")
    of = lambda p: [s for k, s in shots.items() if re.match(p + r"\d*$", k)]
    where = {"digit": "d", "banana": "b", "lives": "lives", "bear": "bear", "dk": "dk", "dkback": "dk", "bonus": "bonus", "tvbear": "tv", "tvbonus": "tv", "tvdk": "tv", "bird": "tv", "clock": "tv", "cog": "tv", "unknown": "tv", "numbers": "tv"}
    seen = set("LAKESIDELIMBO" "BARRELSHIELDBUST-UP!" "BOOMER'SBOMBSHELTER" "CUVETTEPASCOOL!" "WRINKLY'SSAVECAVE")
    signs = "@\\"
    bad, n = [], 0
    for (name, i), mine in piece.items():
        ch = chr(0x21 + i)
        on, area = None, (0, 224, 0, 256)
        if name == "letter":
            on = of("k%d" % (i // 8))
        elif name == "font":
            on = [shots[m][190:] for m in maps] if ch in seen else None
        elif name == "numbers":     # (":" and "%" are signs of the game's own)
            on = of("tv")[:1] if ch in "0123" or ch in signs else None
        elif name in ("held", "given", "skis"):     # (which the state has: the shell given, the skis both held...)
            on = of("tv")[:1] if (name, i) in (("held", 0), ("given", 2), ("given", 5), ("given", 7), ("skis", 0)) else None
        elif name in where:
            on = of(where[name])
            area = {"digit": (0, 40, 0, 60), "banana": (0, 40, 0, 40), "lives": (0, 50, 190, 256), "bear": (0, 60, 80, 170), "dk": (0, 70, 80, 170), "dkback": (0, 70, 80, 170), "bonus": (0, 224, 0, 256)}.get(name, area)
        if on is None:
            continue
        n += 1
        y0, y1, x0, x1 = area
        if name in on_tv:
            ok = lit(mine, [s[70:165].astype(int) for s in on], glass[70:165])
        else:
            ok = (mostly if name in ("bear", "bonus", "dk", "dkback", "letter") or ch == "-" else found)(mine, [s[y0:y1, x0:x1] for s in on])
        if not ok:
            bad.append("%s %s" % (name, ch if name in ("font", "numbers") else i))
    report("dkc3art", n > 140 and not bad, "%d pictures as the game draws them%s" % (n, ", but not: " + ", ".join(bad) if bad else ""))
    # the television itself: its frame with what its glass mirrors, above and below what's written on it
    game = shots["tv000"][:224]
    band = np.r_[0:44, 168:224]
    report("dkc3art", (glass[band] == game[band]).all(), "the television as the game draws it: %d of %d pixels" % ((glass[band] == game[band]).all(2).sum(), len(band) * 256))
    ys, xs = np.nonzero(tray[..., 3])
    same = [(np.minimum(31, (tray[y, x, :3].astype(int) >> 3) + (glass[92 + y, x] >> 3)) == game[92 + y, x] >> 3).all() for y, x in zip(ys, xs)]
    report("dkc3art", np.mean(same) > TRAY_SAME, "the items' row and the cogs' tray where the game has them: %.0f%% of their pixels, the rest under a cog" % (100 * np.mean(same)))
    # DKC3-16: the page's lettering over each picture: 3 to 1 over the middle of what's behind it
    light = lambda c: np.where(c <= .03928, c / 12.92, ((c + .055) / 1.055) ** 2.4) @ [.2126, .7152, .0722]
    green = np.concatenate([p[p[..., 3] > 0][:, :3] for (name, i), p in piece.items() if name == "numbers" and 15 <= i < 25])
    green = np.median(light(green / 255)) + .05
    over = [green / (np.median(light(piece[("behind", i)][30:165, :, :3] / 255)) + .05) for i in range(1, 11)]
    report("dkc3art", min(over) >= 2.95, "the status page's green over the backdrops: %.1f to 1 at the least" % min(over))
    o = os.path.join(out, "title")
    harness(rom, o, ["wait 1500", "shot game", "tap START", "wait 200", "shot select"], "title")
    mine, game = piece[("behind", 2)][:184], rgb(o + "/select.png")[:184]
    wood = mine[..., :3].any(2)
    same = (mine[..., :3] == game.astype(int) * 42 // 100).all(2)[wood].mean()
    report("dkc3art", same > .85, "the file select's shelves, darkened: %.0f%% of their pixels, the rest under its slots" % (100 * same))
    a, b = rgb(o + "/game.png")[:224], rgb(os.path.join(out, "title.png"))
    report("dkc3art", (a == b).all(), "the logo is the game's title screen, pixel for pixel (%d off)" % (a != b).any(2).sum())


# (the G's object in level-before-g, and the letters' own animations: how each turns lying in a level)
LETTER_OBJECT = 0x0A9E      # (put where nothing is in front of it)
BONUS_COIN_Y = 0x0954 + 0x16 # (the Bonus Coin's in level-bonus-coin, out of the way of the sign)
LETTERS = (0x423A, 0x4254, 0x4280, 0x42AC)
TRAY_SAME = .85
SNOWY = 5                   # (K3, its map darker than the others)


def boot(world, spot, bits, **k):
    """a save, and the lines that start the game from it"""
    import dkc3_save
    return dkc3_save.save(world, spot, bits, **k), ["wait 200"] + ["tap START", "wait 110"] * 11 + ["tap START", "wait 260"]


def place_of(piece, shot, past=0, step=1):
    """where the piece is on the picture and how much of it can be seen there;
    `past`: it may run so far over the right edge, what's over it left out;
    `step`: one of its pixels in so many is enough"""
    ys, xs = (v[::step] for v in np.nonzero(piece[..., 3]))
    H, W = shot.shape[0] - piece.shape[0] + 1, shot.shape[1] - piece.shape[1] + 1 + past
    wide = np.full((shot.shape[0], shot.shape[1] + past, 3), -1)
    wide[:, :shot.shape[1]] = shot
    same, there = np.zeros((H, W), int), np.zeros((H, W), int)
    for y, x, c in zip(ys, xs, piece[ys, xs, :3]):
        part = wide[y:y + H, x:x + W]
        same += (part == c).all(2)
        there += part[..., 0] >= 0
    like = np.where(there * 3 >= len(ys), same / np.maximum(there, 1), 0)
    at = np.unravel_index(like.argmax(), like.shape)
    return like[at], at


def named(piece, name, shot):
    """is the name written there, and with "!"? (leaves can be in front of a bit of it)"""
    like, (y, x) = place_of(words(piece, name), shot)
    mark = piece[("font", 0)]
    ys, xs = np.nonzero(mark[..., 3])
    x += 8 * len(name)
    full = x + 8 <= shot.shape[1] and (shot[y + ys, x + xs] == mark[ys, xs, :3]).all(1).mean() > .7
    return like > .9, bool(full)


def dkc3_maps(rom, data, out):
    k, n = check_part()
    game, bad, flags, read, like = Rom(rom), [], 0, 0, []
    FLAG = {"pink": 0, "pink flying": 1, "blue": 2, "blue flying": 3, "K": 4, "K flying": 4}
    todo = [(w, v) for w in range(1, WORLDS + 1) for v in range(3)]
    mine = [t for i, t in enumerate(todo) if i % n == k - 1]
    for w, v in mine:
        spots = game.spots(w)
        levels = [(i, which, kind) for i, (which, kind) in enumerate(spots) if kind in LEVELS or kind == 0x1C + w]
        # each level another way: beaten or not, by whom, its rooms, its DK Coin
        bits = {}
        for j, (_, _, kind) in enumerate(levels):
            r = (j + 2 * v) % 6
            rooms = [4, 8, 0x10][:len(game.rooms(kind))]
            b = [1, 3 | sum(rooms), 3 | 0x40, 3 | sum(rooms) | 0x60, 3 | 0x20, 3 | 0x60 | sum(rooms[:1])][r]
            bits[kind] = b & 0x43 if kind < 0x25 else b
        french = v == 2
        for at, which, kind in levels[v::3]:      # (each level once, a third of them in French)
            o = os.path.join(out, "%d-%d-%02X" % (w, v, kind))
            os.makedirs(o, exist_ok=True)
            save, lines = boot(w, at, bits, french=french, rocks=5)
            with open(o + "/s.srm", "wb") as f:
                f.write(save)
            text = harness(rom, o, lines + ["wait 60", "dkc3 art art", "dkc3 state"] + [x for i in range(8) for x in ("shot m%d" % i, "wait 8")] + ["dumpram r"], "map", env={"RETRODS_SAVE": o + "/s.srm"})
            piece = pieces(text, rgba(o + "/art.png"))
            shots = [rgb("%s/m%d.png" % (o, i))[:224] for i in range(8)]
            # DKC3-16: the world's map, darkened (what's on it, and its water moving, isn't there)
            mine_, much = piece[("behind", 2 + w)][:190, :, :3], 21 if w == SNOWY else 34
            like.append(max((mine_ == s[:190].astype(int) * much // 100).all(2).mean() for s in shots))
            name = names_of(ram(o + "/r.ram"))[which - 1]
            rows = re.findall(r"^dkc3 row (\w+(?: flying)?)( pennant)? (.*?)(!?) (?:rooms|no rooms)", text, re.M)
            order = [x[2] for x in levels if x[2] >= 0x25] + [0x1C + w]
            if len(rows) != len(levels):
                bad.append("%s: %d rows" % (name, len(rows)))
                continue
            row = rows[order.index(kind)]
            read += 1
            if named(piece, name, shots[0][190:]) != (True, row[3] == "!"):
                bad.append("%s%s isn't written so" % (name, row[3]))
            if (at, which, kind) != levels[v]:
                continue
            for other, r in zip(order[:-1], rows):     # (the Kongs stand in front of their own)
                if other == kind:
                    continue
                kinds = [piece[("flag", FLAG[r[0]] * 16 + (8 if r[1] else 0) + i)] for i in range(8)]
                flags += 1
                if max(place_of(p[:16], s, 12, 3)[0] for p in kinds for s in shots[:2]) < .7 and not (other == 0x34 and r[0][0] == "K"):   # (that one hangs in a tree's shade, its colors darker)
                    bad.append("%s's flag isn't %s%s" % (r[2], r[0], r[1]))
    report("dkc3maps", read >= len(mine) and flags >= len(mine) * 3 and not bad, "%d maps: %d names written as their rows have them, %d flags%s" % (len(mine), read, flags, "; not: " + "; ".join(bad[:6]) if bad else ""))
    report("dkc3maps", min(like) > .6, "the maps as backdrops: %.0f%% of the pixels the game's, darkened, at the least" % (100 * min(like)))


def enter(level, parent=None):
    """on a map, B on a level: what the game does then"""
    return ["poke 7E00C0 2 0x%04X" % level, "poke 7E05B9 2 0x%04X" % (parent or level), "poke 7E05B7 2 0", "poke 7E004A 2 0x8348", "poke 7E004C 2 0x8348", "poke 7E004E 2 0x8493", "poke 7E0050 2 0x80"]


def dkc3_enter(rom, data, out):
    k, n = check_part()
    d, game = os.path.join(data, DKC3), Rom(rom)
    names = {p[0]: p[1] for w in places(harness(rom, out, ["wait 1", "dkc3 tables"], "tables")) for p in w}
    mine = [l for i, l in enumerate(sorted(names)) if i % n == k - 1]
    lines = []
    for l in mine:
        lines += ["load %s/map-new-game.state" % d, "wait 1"] + enter(l) + ["wait 330", "dkc3 state", "peek 7E00C0 1"]
    text = harness(rom, out, lines, "enter")
    got, at = pages(text), re.findall(r"^peek 7E00C0: (..)", text, re.M)
    bad = ["%s: %s" % (names[l], g) for l, g, a in zip(mine, got, at) if not g.startswith("dkc3 level %s%s " % (names[l], " (boss)" if l < 0x25 else "")) or int(a, 16) != l]
    report("dkc3enter", len(got) == len(mine) and not bad, "%d levels and bosses, each its own page%s" % (len(mine), "; not: " + "; ".join(bad[:5]) if bad else ""))
    houses = [(w, i, which) for w in range(WORLDS + 1) for i, (which, kind) in enumerate(game.spots(w)) if kind < 0x1D and which and (kind not in (0, 2) or w < 2) and kind != 9]
    here = [h for i, h in enumerate(houses) if i % n == k - 1]
    bad = []
    for w, spot, which in here:     # (Blue's hut, kind 9, is reached by walking: it's a door in the rock)
        o = os.path.join(out, "%d-%02d" % (w, spot))
        os.makedirs(o, exist_ok=True)
        save, boots = boot(w, spot, {l: 3 for l in range(0x1D, 0x4D)}, rocks=5, bear=20)
        with open(o + "/s.srm", "wb") as f:
            f.write(save)
        text = harness(rom, o, boots + ["wait 60", "dkc3 state", "tap B"] + ["wait 10", "dkc3 state"] * 40 + ["peek 7E004E 3"], "house", env={"RETRODS_SAVE": o + "/s.srm"})
        got, first = pages(text), "dkc3 list " if w else "dkc3 status "
        runs = [g for g, _ in itertools.groupby(re.match(PAGE, g)[1] for g in got)]
        if not got or not got[0].startswith(first) or runs[-1] != "status" or "logo" in runs or "level" in runs or re.search(r"^peek 7E004E: 79 B1", text, re.M):
            bad.append("%d-%02d: %s" % (w, spot, " > ".join(runs)))
    report("dkc3enter", len(here) >= 3 and not bad, "%d houses and caves: the status page inside, never the logo on the way%s" % (len(here), "; not: " + "; ".join(bad[:5]) if bad else ""))


def dkc3_rooms(rom, data, out):
    d, game = os.path.join(data, DKC3), Rom(rom)
    lines, want = ["load %s/level-part-collected.state" % d, "wait 1"], []
    names = {p[0]: p[1] for w in places(harness(rom, out, ["wait 1", "dkc3 tables"], "tables")) for p in w}
    for l in LEVELS:
        rooms = game.rooms(l)
        for i, r in enumerate(rooms):
            lines += ["poke 7E00C0 2 0x%X" % r, "poke 7E05B9 2 0x%X" % l, "poke 7E%04X 1 0x%X" % (0x632 + l, 3 | 4 << i), "dkc3 state"]
            want.append("dkc3 level %s rooms%s letters" % (names[l], "".join(" " + (str(j + 1) if j == i else "-") for j in range(len(rooms)))))
    got = pages(harness(rom, out, lines, "rooms"))
    bad = [w for w, g in zip(want, got) if not g.startswith(w)]
    report("dkc3rooms", len(want) == len(got) == 81 and not bad, "%d bonus rooms, each its own Bonus Coin%s" % (len(want), "; not: " + "; ".join(bad[:4]) if bad else ""))
    got = pages(harness(rom, out, ["load %s/level-bonus-coin.state" % d, "wait 1", "dkc3 state", "hold RIGHT 60"] + ["wait 2", "dkc3 state"] * 500 + ["peek 7E00C0 1"], "won"))
    ok = got[0].startswith("dkc3 level STAMPEDE SPRINT rooms - - - ") and got[-1].startswith("dkc3 level STAMPEDE SPRINT rooms 1 - - ") and all("STAMPEDE SPRINT" in g or "as it was" in g for g in got)
    report("dkc3rooms", ok and all(" bananas 22 " in g for g in got if "as it" not in g), "one won for real: its coin lights up, the level's page all through and after, the player's 22 bananas on it")
    text = harness(rom, out, ["load %s/level-star-bonus.state" % d, "wait 2", "dkc3 state", "peek 7E18CB 2"], "stars")
    report("dkc3rooms", " bananas 22 " in text and not re.search(r"^peek 7E18CB: 22", text, re.M), "a room of stars: the game's counter has the stars, the page the player's 22 bananas")


def dkc3_moves(rom, data, out):
    d = os.path.join(data, DKC3)
    lines = ["wait 1", "dkc3 art art", "load %s/level-before-g.state" % d, "wait 1", "poke 7E18CF 2 0x200"] + ["hold RIGHT 24"]
    lines += [x for i in range(330) for x in ("wait 1", "shot k%03d" % i, "dkc3 state")]
    text = harness(rom, out, lines, "moves")
    piece = pieces(text, rgba(os.path.join(out, "art.png")))
    pics = [dict(banana=int(a), letter=int(t), off=bool(o), fly=[int(z) for z in f.split()], lives=int(l)) for l, a, t, o, f in
            re.findall(r"^dkc3 level .* lives (\d+).*\ndkc3 pics banana (\d) coin \d letter (\d)( off)? .* flying (.*)$", text, re.M)]
    shots = [rgb("%s/k%03d.png" % (out, i)) for i in range(330)]
    seen = good = 0
    for i in range(2, 200):
        now = {p for p in range(8) if found(piece[("banana", p)], [shots[i][4:28, 4:28]])}
        seen += bool(now)
        good += bool(now & {pics[j]["banana"] for j in (i - 2, i - 1, i)})
    report("dkc3moves", seen >= 60 and good == seen, "the banana: the page's picture the game's in %d of the %d frames it's seen in" % (good, seen))
    offs = [i for i, p in enumerate(pics) if p["off"]]
    first = [next((i for i, p in enumerate(pics) if p["fly"][j]), None) for j in range(4)]
    last = [max((i for i, p in enumerate(pics) if p["fly"][j]), default=0) for j in range(4)]
    life = next((i for i, p in enumerate(pics) if p["lives"] == pics[0]["lives"] + 1), 0)
    ok = 16 <= len(offs) <= 28 and None not in first and max(offs) < first[0] < first[1] < first[2] < first[3] and 0 <= life - last[3] <= 60
    # (the row's own letters are smaller drawings: told by their rim's color)
    rim = piece[("letter", 0)][2:-2, 0:3].reshape(-1, 4)
    rim = max(map(tuple, rim[rim[:, 3] > 0][:, :3]), key=[tuple(c) for c in rim[:, :3]].count)
    row = [(shots[i + 1][6:26, 84:102] == rim).all(2).sum() < 10 for i in range(offs[0], offs[-1] + 1)] if offs else []
    same = sum(a == (i in offs) for a, i in zip(row, range(offs[0], offs[-1] + 1))) if offs else 0
    report("dkc3moves", ok and same >= len(row) - 2 and all(pics[last[j]]["fly"][j] > 230 for j in range(4)), "all four letters: gone as the game's in %d of the %d frames of the flash, off to the lives at %s, the life at %d" % (same, len(row), first, life))
    # the collected ones' turn, once every 256 frames
    text = harness(rom, out, ["load %s/level-part-collected.state" % d] + ["wait 1", "dkc3 state"] * 560 + ["poke 7E05D7 2 0"] + ["wait 1", "dkc3 state"] * 260, "turn")
    turn = [int(x) for x in re.findall(r"^dkc3 pics .* letter (\d)", text, re.M)]
    runs = [(v, len(list(g))) for v, g in itertools.groupby(turn[:560])]
    whole = [runs[i:i + 7] for i in range(1, len(runs) - 7) if runs[i][0] == 1]
    report("dkc3moves", bool(whole) and all(r == [(k, 4) for k in range(1, 8)] for r in whole) and not any(turn[562:]), "the collected letters turn once, 4 frames a picture, then rest; with none collected none turns")
    # never drawn two frames running for what turns: on the Duo the second waited 20 ms for its display
    all_ = re.findall(r"^dkc3 pics .*$", text, re.M)[:560]
    new = [x != y for x, y in zip(all_, all_[1:])]
    report("dkc3moves", sum(new) > 200 and not any(x and y for x, y in zip(new, new[1:])), "standing still, the page changes in %d of %d frames, never two running" % (sum(new), len(new)))


def dkc3_hide(rom, data, out):
    d = os.path.join(data, DKC3)
    bananas, lives = (0, 28, 4, 48), (0, 44, 196, 248)
    show = ["poke 7E18CF 2 0x100", "poke 7E18D5 2 0x78"]
    runs = [("the fourth letter", "level-before-g", ["hold RIGHT 40"], 300, [bananas, lives, (0, 48, 64, 255)], 60),
            ("a Bear Coin and the DK Coin", "level-before-coins", ["hold RIGHT 40", "wait 40", "hold RIGHT 60"], 200, [bananas, lives, (0, 64, 72, 176)], 60),
            ("a Bonus Coin", "level-bonus-coin", ["hold RIGHT 60"], 60, [lives, (0, 64, 72, 176)], 20),
            ("a room of stars", "level-star-bonus", ["hold RIGHT 20"], 60, [lives], 10)]
    for what, st, moves, n, boxes, least in runs:
        o = os.path.join(out, what.replace(" ", "-"))
        shots, texts = {}, {}
        for v in ("on", "off"):
            lines = ["load %s/%s.state" % (d, st), "wait 1"] + show + ["dkc3 hide " + v, "wait 1"]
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
        report("dkc3hide", "the core can't" not in texts["on"] and left > least and not astray,
               "%s: left out in %d of %d frames, never outside the counters' places%s" % (what, left, len(diff), "; but at " + str(astray[:4]) if astray else ""))
        report("dkc3hide", ram(o + "/end-on.ram") == ram(o + "/end-off.ram"), "%s: the game's memory the same at the end" % what)


CHECKS = {
    "dkc3tables": ("dkc3", dkc3_tables),
    "dkc3art": ("dkc3", dkc3_art),
    "dkc3maps": ("dkc3", dkc3_maps),
    "dkc3enter": ("dkc3", dkc3_enter),
    "dkc3rooms": ("dkc3", dkc3_rooms),
    "dkc3moves": ("dkc3", dkc3_moves),
    "dkc3hide": ("dkc3", dkc3_hide),
}
