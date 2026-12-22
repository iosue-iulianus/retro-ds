"""A Link to the Past's checks (tools/check_games.py runs them), in a file of
their own so that a change here runs their own cases, not every game's
(tools/regress_changed.py, #215).

A Link to the Past:
  items      the items screen's tilemap word for word as the game's
             (alttp_items.py --check), and the harness's picture of it the
             same as the Python one (three sets of items)
  dungeon    the dungeon map's tilemaps and sprites as the game's, and
             RetroDS's picture pixel for pixel as the game's screen
  marker     Link's marker: his pixels the same as on the game's picture,
             walking every way (Light and Dark World)
  pieces     the GPU map pieces (levels 0 to 2) the same as the map
             composed whole, away from the fog's edge (which only the
             pieces draw), with the owner's seen record from the Duo and
             a walk in each world
  writes     every item select's writes on the game's list; a write off it
             refused, nothing written
"""
import os
import re

import numpy as np

from check_lib import REPO, harness, png, report, tool


ITEM_STATES = ["harness-opening-rain-outside", "harness-pendants-outside", "harness-dw-pyramid-free"]
DUNGEON_STATES = ["harness-eastern-palace-dungeon-map-open", "harness-eastern-palace-dungeon-map-open-with-map-compass"]
MARKER_STATES = ["harness-lw-day-outside", "harness-pendants-outside", "harness-dw-pyramid-free"]
WALK = ["LEFT"] * 3 + ["DOWN"] * 3 + ["RIGHT"] * 3 + ["UP"] * 3 + ["-"]
PIECE = 512   # world pixels a piece
CELL = 16     # world pixels a seen square
PIECE_STATES = ["harness-lw-day-outside", "harness-dw-pyramid-free"]  # a state in each world
PIECE_WALK = ["LEFT", "LEFT", "DOWN", "DOWN", "RIGHT", "RIGHT", "RIGHT", "RIGHT", "UP", "UP"]  # (adds ground the record lacks)
SEEN_RECORD = "duo-seen-2026-11-23.alttp1"  # the owner's seen record (file 1), from the Duo
FOG_M = 3     # squares round a seen one the fog's edge can reach (alttp.c: FOG_REACH + 1)


def alttp_items(rom, data, out):
    lines = []
    for s in ITEM_STATES:
        lines += ["load %s/%s.state" % (data, s), "alttp on", "hold START 3", "wait 60",
                  "dumpram it-" + s, "dumpvram it-" + s, "alttp items itc-" + s]
    harness(rom, out, lines, "items")
    for s in ITEM_STATES:
        base = os.path.join(out, "it-" + s)
        rc, text = tool(os.path.join(REPO, "tools", "alttp_items.py"), rom, "--check", base)
        last = text.splitlines()[-1] if text else ""
        report("items", rc == 0, "%s: %s" % (s, last))
        rc2, text2 = tool(os.path.join(REPO, "tools", "alttp_items.py"), rom, base, base + "-py.png", "--layout", "touch")
        a, b = png(os.path.join(out, "itc-" + s + ".png")), png(base + "-py.png")
        n = int((a != b).any(2).sum()) if a.shape == b.shape else -1
        report("items", rc2 == 0 and n == 0, "%s: picture vs alttp_items.py, %d pixels differ" % (s, n))


def alttp_dungeon(rom, data, out):
    lines = []
    for s in DUNGEON_STATES:
        lines += ["load %s/%s.state" % (data, s), "alttp on", "wait 2",
                  "dumpram du-" + s, "dumpvram du-" + s, "shot du-" + s, "alttp dungeon duc-" + s]
    harness(rom, out, lines, "dungeon")
    for s in DUNGEON_STATES:
        base = os.path.join(out, "du-" + s)
        rc, text = tool(os.path.join(REPO, "tools", "alttp_dungeon.py"), rom, "--check", base, "--shot", base + ".png")
        report("dungeon", rc == 0, "%s: alttp_dungeon.py %s" % (s, "; ".join(text.splitlines())))
        a, b = png(os.path.join(out, "duc-" + s + ".png")), png(base + ".png")
        n = int((a != b).any(2).sum()) if a.shape == b.shape else -1
        report("dungeon", n == 0, "%s: RetroDS's picture vs the game's, %d pixels differ" % (s, n))


def alttp_marker(rom, data, out):
    lines = []
    for s in MARKER_STATES:
        lines += ["load %s/%s.state" % (data, s), "alttp on", "wait 3"]
        for i, d in enumerate(WALK):
            lines += ["hold %s 4" % d, "alttp marker mk-%s-%d" % (s, i), "shot ms-%s-%d" % (s, i)]
    text = harness(rom, out, lines, "marker")
    places = re.findall(r"alttp marker \S+/mk-(\S+)-(\d+)\.png \(on the picture at (-?\d+),(-?\d+)\)", text)

    def compare(m, shot, ox, oy):
        """(same, differ): the marker's pixels (black ones aren't Link's) on the picture at (ox, oy)"""
        h, w = shot.shape[:2]
        same = bad = 0
        for y in range(32):
            for x in range(32):
                c = m[y, x]
                if not c.any():
                    continue
                X, Y = ox + x, oy + y
                if 0 <= X < w and 0 <= Y < h and (shot[Y, X] == c).all():
                    same += 1
                else:
                    bad += 1
        return same, bad

    for s in MARKER_STATES:
        frames = [(int(i), int(x), int(y)) for st, i, x, y in places if st == s]
        bad = same = moved = 0
        for i, ox, oy in frames:
            m = png(os.path.join(out, "mk-%s-%d.png" % (s, i)))
            shot = png(os.path.join(out, "ms-%s-%d.png" % (s, i)))
            k, b = compare(m, shot, ox, oy)
            if b:
                # (the harness places the marker from this frame's Link and
                # camera, the picture is a frame behind: while the camera
                # scrolls he can be a pixel or two off; his pixels are what's checked)
                k, b = max((compare(m, shot, ox + dx, oy + dy) for dy in range(-2, 3) for dx in range(-2, 3)), key=lambda r: r[0] - r[1])
                moved += 1
            same += k
            bad += b
        ok = len(frames) == len(WALK) and bad == 0 and same >= 100 * len(WALK)
        report("marker", ok, "%s: %d frames (%d placed within 2 px), %d of Link's pixels as the game's, %d differ" % (s, len(frames), moved, same, bad))


def alttp_pieces(rom, data, out):
    g = PIECE // CELL        # squares a piece across
    for world, state in enumerate(PIECE_STATES):
        start = ["load %s/%s.state" % (data, state), "alttp on", "wait 1", "alttp load %s/%s" % (data, SEEN_RECORD)]
        start += ["hold %s 40" % d for d in PIECE_WALK]
        text = harness(rom, out, start + ["alttp seen sn-%d %d 0 0 256 256" % (world, world)], "seen-%d" % world)
        if "alttp load" not in text or ": ok" not in text.split("alttp load", 1)[1].splitlines()[0]:
            raise RuntimeError("the seen record %s didn't load" % SEEN_RECORD)
        seen = np.pad(png(os.path.join(out, "sn-%d.png" % world))[..., 0] > 0, FOG_M)
        # a square is clear of the fog's edge when every square within FOG_M of it is seen
        n = seen.shape[0] - 2 * FOG_M
        clear = np.ones((n, n), bool)
        for dy in range(-FOG_M, FOG_M + 1):
            for dx in range(-FOG_M, FOG_M + 1):
                clear &= seen[FOG_M + dy:FOG_M + dy + n, FOG_M + dx:FOG_M + dx + n]
        pieces = [i for i in range(64) if clear[(i // 8) * g:(i // 8 + 1) * g, (i % 8) * g:(i % 8 + 1) * g].any()]
        lines = list(start)
        for i in pieces:
            for level in range(3):
                k = PIECE >> level
                lines.append("alttp piece pc-%d-%d-%d %d %d %d" % (world, i, level, world, i, level))
                lines.append("alttp map mp-%d-%d-%d %d %d %d %d %d" % (world, i, level, 1 << level, (i % 8) * PIECE, (i // 8) * PIECE, k, k))
        harness(rom, out, lines, "pieces-%d" % world)
        compared, bad = [0, 0, 0], []
        for i in pieces:
            c = clear[(i // 8) * g:(i // 8 + 1) * g, (i % 8) * g:(i % 8 + 1) * g]
            for level in range(3):
                a = png(os.path.join(out, "pc-%d-%d-%d.png" % (world, i, level)))
                b = png(os.path.join(out, "mp-%d-%d-%d.png" % (world, i, level)))
                mask = np.kron(c, np.ones((CELL >> level, CELL >> level), bool))
                # level 0 is exact; averaged levels may round differently (by 2 at most)
                tol = 0 if level == 0 else 2
                d = int(((np.abs(a - b) > tol).any(2) & mask).sum())
                compared[level] += int(mask.sum())
                if d:
                    bad.append("piece %d level %d: %d" % (i, level, d))
        report("pieces", not bad and len(pieces) > 0,
               "%s world, %d pieces, pixels clear of the fog compared at levels 0/1/2: %s; %s" % (
                   ("Light", "Dark")[world], len(pieces), "/".join(map(str, compared)), "; ".join(bad) if bad else "none differ"))


def alttp_writes(rom, data, out):
    lines = ["load %s/harness-pendants-outside.state" % data, "alttp on", "wait 2"]
    lines += ["alttp select %d" % i for i in range(1, 21)]
    lines += ["wait 2", "alttp offlist"]
    text = harness(rom, out, lines, "writes")
    sel = re.findall(r"alttp select (\d+): (\d+) byte\(s\) written(.*)", text)
    refused = [i for i, n, rest in sel if "REFUSED" in rest]
    wrote = [i for i, n, rest in sel if int(n) > 0]
    report("writes", len(sel) == 20 and not refused and len(wrote) >= 10,
           "alttp select 1-20: %d selected, %d refused%s" % (len(wrote), len(refused), " (" + ",".join(refused) + ")" if refused else ""))
    m = re.search(r"alttp offlist: (\S+); \$7E0010 (\S+), \$7E0202 (\S+)", text)
    report("writes", bool(m) and m.groups() == ("refused", "unchanged", "unchanged"),
           "alttp offlist: " + (" ".join(m.groups()) if m else "no output"))


CHECKS = {
    "items": ("alttp", alttp_items),
    "dungeon": ("alttp", alttp_dungeon),
    "marker": ("alttp", alttp_marker),
    "pieces": ("alttp", alttp_pieces),
    "writes": ("alttp", alttp_writes),
}
