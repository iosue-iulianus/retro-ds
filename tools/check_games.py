#!/usr/bin/env python3
"""The second screens' regression check: both games' harness checks in one run.

Runs the harness (build/host/retrods-harness) on the test states and compares
what RetroDS draws with the game's own screens and with the Python
references, as each check in docs/games/*.md was first made. Run it before
merging a branch that touches a second screen (scripts/check-games.sh
builds the harness first).

    check_games.py --alttp ROM --sm ROM --smw ROM [--data DIR] [--out DIR] [--only NAME,...]

--data: the test states (default ../test-data beside the repo); --out: where
the harness writes (default a new folder in /tmp, removed when everything
passes). A game whose ROM isn't given is skipped. Exits 1 if any check
fails.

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
Super Metroid:
  smmap      the map as RetroDS draws it pixel for pixel as the game's pause
             screen (its frame and map; not the game's scroll arrows), and
             sm_map.py's reference too
  smpage     the equipment page as the game's but for its cursor
  smwrites   every item switch's writes on the game's list, twice; none
             while paused (SM-10's gate)
Super Mario World:
  smwlevels  the levels with an exit to record, their order, names and
             secret exits as tools/smw_records.py reads them from the ROM
  smwrows    the collection page's levels for each test state as
             smw_records.py lists them from the same memory: which levels,
             in which order, which exits found, all five Dragon Coins taken
  smwpattern with the Pattern backdrop (SMW-20), the page's edges pixel for
             pixel as the game's own overworld border: down both sides
             (the panels can reach the bottom: the next level's hint)
  smwstatus  the level page's numbers (lives, this visit's Dragon Coins,
             coins, score, time, the run meter) as the game's memory has
             them, read by this script on its own
  smwstrip   the progress strip's room, length, midway gate and goal tape
  smwends    what ends a room without a tape on the strip: doors, the boss door, a keyhole
  smwpaths   the worlds' paths (src/smw.c USA_PATHS) against the ROM's own exits walk
             as smw_records.py reads that room from the ROM
  smwbar     the level page's status: the game's own status bar pixel for
             pixel as the game's picture has it on the same frame, less
             the reserve box
"""
import argparse
import os
import re
import shutil
import subprocess
import sys
import tempfile

import numpy as np
from PIL import Image

REPO = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
HARNESS = os.path.join(REPO, "build", "host", "retrods-harness")
CORE = os.path.join(REPO, "build", "host", "bsnes_libretro.so")

results = []


def report(name, ok, detail):
    results.append((name, ok))
    print("%-9s %-4s %s" % (name, "ok" if ok else "FAIL", detail), flush=True)


def harness(rom, out, lines, tag, env=None):
    os.makedirs(out, exist_ok=True)
    script = os.path.join(out, tag + ".txt")
    with open(script, "w") as f:
        f.write("\n".join(lines) + "\n")
    r = subprocess.run([HARNESS, CORE, rom, out, script], capture_output=True, text=True,
                       env=dict(os.environ, **env) if env else None)
    text = r.stdout + r.stderr
    with open(os.path.join(out, tag + ".log"), "w") as f:
        f.write(text)
    if r.returncode != 0:
        raise RuntimeError("harness %s exited %d (see %s.log)" % (tag, r.returncode, tag))
    return text


def png(path):
    return np.asarray(Image.open(path).convert("RGB")).astype(int)


def tool(*args):
    r = subprocess.run([sys.executable] + list(args), capture_output=True, text=True)
    return r.returncode, (r.stdout + r.stderr).strip()


# ---- A Link to the Past ----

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


# ---- Super Metroid ----

# (state, paused by START first): the opening's, and two of the owner's with the map station's reveal
SM_MAP_STATES = [("crateria-pause-map", False), ("duo-slot0-mapstation-2026-11-21", False), ("duo-auto-latest", True)]
# the game's scroll arrows (x0, y0, x1, y1 on RetroDS's picture): RetroDS's map is dragged instead
SM_ARROWS = [(118, 11, 137, 23), (120, 140, 135, 150), (11, 74, 21, 89), (234, 74, 245, 91)]
# all items and beams collected; some on (Varia, Spring Ball off; Charge, Wave)
SM_ITEMS = ["poke 7E09A4 2 F32F", "poke 7E09A2 2 F32D", "poke 7E09A8 2 100F", "poke 7E09A6 2 1009"]
SM_TOGGLES = [(1, i) for i in range(5)] + [(2, i) for i in range(6)] + [(3, i) for i in range(3)]
SM_TOP = 38       # the game's pause screen frame starts 38 lines down
SM_ROWS = 161     # RetroDS's frame and map (its buttons below are its own)
SM_CURSOR = (0, 0, 80, 100)  # x0, y0, x1, y1: where the game's cursor and arrow are on the page


def sm_map(rom, data, out):
    lines = []
    for s, pause in SM_MAP_STATES:
        lines += ["load %s/super-metroid/%s.state" % (data, s), "wait 2"]
        if pause:
            lines += ["hold START 4", "wait 150"]
        lines += ["dumpram sm-" + s, "shot sm-" + s, "smmap smc-%s game" % s]
    harness(rom, out, lines, "smmap")
    for s, _ in SM_MAP_STATES:
        base = os.path.join(out, "sm-" + s)
        rc, text = tool(os.path.join(REPO, "tools", "sm_map.py"), rom, base + ".ram", base + "-py.png", "--check", base + ".png")
        report("smmap", rc == 0, "%s: sm_map.py %s" % (s, text.splitlines()[-1] if text else ""))
        a, b = png(os.path.join(out, "smc-%s.png" % s)), png(base + ".png")
        d = (a[:SM_ROWS] != b[SM_TOP:SM_TOP + SM_ROWS]).any(2)
        arrows = 0
        for x0, y0, x1, y1 in SM_ARROWS:
            arrows += int(d[y0:y1, x0:x1].sum())
            d[y0:y1, x0:x1] = False
        n = int(d.sum())
        report("smmap", n == 0, "%s: RetroDS's map vs the game's pause screen, %d pixels differ (%d in the game's scroll arrows)" % (s, n, arrows))


def sm_page(rom, data, out):
    lines = ["load %s/super-metroid/crateria-ship.state" % data] + SM_ITEMS
    lines += ["wait 10", "hold START 4", "wait 120", "hold R 10", "wait 120", "peek 7E0727 1", "shot pg", "smmap pgc page"]
    text = harness(rom, out, lines, "smpage")
    on_page = "peek 7E0727: 01" in text
    a, b = png(os.path.join(out, "pgc.png")), png(os.path.join(out, "pg.png"))
    d = (a[:SM_ROWS] != b[SM_TOP:SM_TOP + SM_ROWS]).any(2)
    x0, y0, x1, y1 = SM_CURSOR
    inside = int(d[y0:y1, x0:x1].sum())
    outside = int(d.sum()) - inside
    report("smpage", on_page and outside == 0 and inside < 400,
           "equipment page: %d pixels differ outside the cursor's corner, %d in it%s" % (outside, inside, "" if on_page else " (the game's page didn't open)"))


def sm_writes(rom, data, out):
    lines = ["load %s/super-metroid/crateria-ship.state" % data] + SM_ITEMS + ["wait 2"]
    lines += ["smtoggle %d %d" % t for t in SM_TOGGLES for _ in range(2)]
    lines += ["load %s/super-metroid/crateria-pause-map.state" % data] + SM_ITEMS + ["wait 2", "peek 7E0998 1"]
    lines += ["smtoggle %d %d" % t for t in SM_TOGGLES]
    text = harness(rom, out, lines, "smwrites")
    played, paused = text.split("peek 7E0998")
    res = re.findall(r"smtoggle (\d+) (\d+): (\d+) byte\(s\) written(.*)", played)
    bad = [(c, i) for c, i, n, rest in res if int(n) == 0 or "REFUSED" in rest]
    report("smwrites", len(res) == 2 * len(SM_TOGGLES) and not bad,
           "in play: %d switches written on the list%s" % (len(res) - len(bad), ", not: %s" % bad if bad else ""))
    res = re.findall(r"smtoggle (\d+) (\d+): (\d+) byte\(s\) written", paused)
    wrote = [(c, i) for c, i, n in res if int(n) > 0]
    report("smwrites", len(res) == len(SM_TOGGLES) and not wrote, "paused: %d switches, %d wrote" % (len(res), len(wrote)))


# ---- Super Mario World ----

SMW_STATES = ["harness-new-game-overworld", "harness-file1-overworld", "harness-overworld-yi2-beaten",
              "harness-overworld-yi2-midway", "harness-all-exits-overworld", "harness-all-exits-forest-overworld"]


def smw_reference(rom):
    sys.path.insert(0, os.path.join(REPO, "tools"))
    import smw_records as R
    r = R.Rom(open(rom, "rb").read())
    return R, sorted([l for l in R.levels(r) if l["has_exit"]], key=lambda l: l["order"])


def smw_levels(rom, data, out):
    R, ls = smw_reference(rom)
    want = ["smw level %02X map %d secret %d coins %d name%s" % (l["translevel"], l["map"], l["secret"], l["coins"], "".join(" %02X" % t for t in l["name_tiles"]))
            for l in ls]
    got = [x for x in harness(rom, out, ["smw levels"], "smwlevels").splitlines() if x.startswith("smw level")]
    first = next((i for i, (a, b) in enumerate(zip(want, got)) if a != b), None)
    report("smwlevels", want == got, "%d levels with an exit, in the list's order%s" % (
        len(got), "" if want == got else ": differs from smw_records.py at %s" % (first if first is not None else "the end")))


def smw_rows(rom, data, out):
    R, ls = smw_reference(rom)
    lines = []
    for s in SMW_STATES:
        lines += ["load %s/super-mario-world/%s.state" % (data, s), "wait 2", "dumpram " + s, "smw list " + s]
    text = harness(rom, out, lines, "smwrows")
    blocks = re.split(r"^smw list ", text, flags=re.M)[1:]
    for s, block in zip(SMW_STATES, blocks):
        got = [x for x in block.splitlines() if x.startswith("smw row")]
        got = [x.replace(" <", "") for x in got]
        saved, unsaved = R.load_progress(os.path.join(out, s + ".ram"), 1)
        want, last = [], None
        for l in ls:
            rec = R.record(l, saved, unsaved)
            if not rec["entered"]:
                continue
            if last is not None and l["map"] != last:
                want.append("smw row --")
            last = l["map"]
            want.append("smw row %02X exit %d secret %d coins %d" % (l["translevel"], rec["exit"], rec["secret_exit"],
                                                                     int(l["coins"] >= 5 and bool(rec.get("all_coins")))))
        report("smwrows", got == want, "%s: %d rows%s" % (s, len(got), "" if got == want else ", smw_records.py has %d: differ" % len(want)))


def smw_pattern(rom, data, out):
    s = "harness-new-game-overworld"
    harness(rom, out, ["load %s/super-mario-world/%s.state" % (data, s), "wait 2", "smw list page", "wait 1", "shot game"], "smwpattern",
            env={"RETRODS_SMW_LOOK": "pattern,black,1"})
    a, g = png(os.path.join(out, "page.png")), png(os.path.join(out, "game.png"))
    H, W = a.shape[:2]
    parts = {
        "left side": (a[0:H // 2, 0:16], g[0:H // 2, 0:16]),
        "right side": (a[0:H // 2, W - 8:W], g[0:H // 2, 248:256]),
    }
    for name, (x, y) in parts.items():
        d = (x != y).any(2)
        d[36 + 2:36 + 18] = False  # (SMW-7's arrow, more above: SMW_MAPS_Y + 2, 16 high, at the right)
        n = int(d.sum())
        report("smwpattern", n == 0, "%s: %d pixels differ from the game's picture" % (name, n))


def smw_status(rom, data, out):
    for s in ("harness-yi2-reserve-mushroom", "harness-yi2-midway-five-coins"):
        text = harness(rom, out, ["load %s/super-mario-world/%s.state" % (data, s), "wait 3", "dumpram st", "smw level page"], "smwstatus")
        m = re.search(r"lives (\d+) reserve (\d+) secret \d+ dragon (\d+) coins (\d+) score (\d+) time (\d+) run (\d+)", text)
        if not m:
            report("smwstatus", False, "%s: the harness printed no level page" % s)
            continue
        got = [int(v) for v in m.groups()]
        r = open(os.path.join(out, "st.ram"), "rb").read()
        want = [r[0x0DBE] + 1, r[0x0DC2], min(r[0x1422], 5), r[0x0DBF], (r[0x0F34] | r[0x0F35] << 8 | r[0x0F36] << 16) * 10,
                (r[0x0F31] % 10) * 100 + (r[0x0F32] % 10) * 10 + r[0x0F33] % 10, r[0x13E4]]
        report("smwstatus", got == want, "%s: lives, reserve, Dragon Coins, coins, score, time, run %s%s" % (
            s, got, "" if got == want else ", the memory says %s" % want))


def smw_bar(rom, data, out):
    s = "harness-yi2-midway-five-coins"
    harness(rom, out, ["load %s/super-mario-world/%s.state" % (data, s), "wait 3", "smw level page", "shot game"], "smwbar",
            env={"RETRODS_SMW_LOOK": "black,cream,0"})
    a, g = png(os.path.join(out, "page.png")), png(os.path.join(out, "game.png"))
    W = a.shape[1]
    pw = (W - 16) // 8 * 8          # (smw_level_layout: panels 8 in)
    bx, by = 8 + pw // 2 - 112, 184 + 24 + max(0, (a.shape[0] - 256) // 2)
    cream = a[by - 10, bx + 4]
    pa = a[by:by + 16, bx:bx + 224]
    pg = g[15:31, 16:240]          # the game's layer 3 rows 2 and 3 (its picture starts a line down)
    drawn = (pa != cream).any(2)
    drawn[:, (14 - 2) * 8:(18 - 2) * 8] = False   # (the reserve box: not on the page)
    n = int(((pa != pg).any(2) & drawn).sum())
    report("smwbar", n == 0 and drawn.sum() > 100, "%s: %d of the bar's %d pixels differ from the game's status bar" % (s, n, int(drawn.sum())))


def smw_strip(rom, data, out):
    sys.path.insert(0, os.path.join(REPO, "tools"))
    import smw_records as R
    rr = R.Rom(open(rom, "rb").read())
    s = "harness-yi2-start"
    text = harness(rom, out, ["load %s/super-mario-world/%s.state" % (data, s), "wait 3", "smw level page"], "smwstrip")
    m = re.search(r"room (-?[0-9A-F]+) screens (\d+) midway (-?\d+) goal (-?\d+)", text)
    if not m:
        report("smwstrip", False, "the harness printed no room")
        return
    room = int(m.group(1), 16)
    got = (room, int(m.group(2)), int(m.group(3)), int(m.group(4)))
    rm = R.parse_level(rr, room)
    want = (room, rm["screens"], rm["midway"][0][0] if rm["midway"] else -1,
            next((x for x, y in rm["goal_tape"]), -1))
    report("smwstrip", got == want and room == 0x106, "%s: room %X, %d screens, midway %d, goal %d%s" % (
        s, got[0], got[1], got[2], got[3], "" if got == want else "; smw_records.py: %s" % (want,)))


def smw_ends(rom, data, out):
    sys.path.insert(0, os.path.join(REPO, "tools"))
    import smw_records as R
    rr = R.Rom(open(rom, "rb").read())
    for s, room in (("harness-roy-castle-start", 0x20), ("harness-donut-secret-1-start", 0x0A)):
        text = harness(rom, out, ["load %s/super-mario-world/%s.state" % (data, s), "wait 3", "smw level page"], "smwends")
        m = re.search(r"room (-?[0-9A-F]+) screens", text)
        e = re.search(r"smw ends page: keyhole (-?\d+) sphere (-?\d+) switch (-?\d+) doors(.*)", text)
        if not m or not e:
            report("smwends", False, "%s: the harness printed no room" % s)
            continue
        rm = R.parse_level(rr, room)
        want = (room, rm["keyhole"][0][0] if rm["keyhole"] else -1, rm["sphere"][0][0] if rm["sphere"] else -1,
                rm["switch"][0][0] if rm["switch"] else -1, " ".join(("boss:" if b else "") + str(x) for x, y, b in rm["door"]))
        got = (int(m.group(1), 16), int(e.group(1)), int(e.group(2)), int(e.group(3)), e.group(4).strip())
        report("smwends", got == want and (got[1] >= 0 or got[4]), "%s: room %X, keyhole %d, sphere %d, switch %d, doors [%s]%s" % (
            s, got[0], got[1], got[2], got[3], got[4], "" if got == want else "; smw_records.py: %s" % (want,)))


def smw_paths(rom, data, out):
    """USA_PATHS (SMW-5) covers every level with an exit, and each level's
    `from` is the level the ROM's exits walk finds opening it, but where the
    walk is known not to follow the game (listed, with why)."""
    sys.path.insert(0, os.path.join(REPO, "tools"))
    import smw_records as R
    rr = R.Rom(open(rom, "rb").read())
    ls = R.levels(rr)
    R.set_order(rr, ls)
    edges = R.path_graph(rr)
    place = {l["translevel"]: R.tile_index(1 if l["map"] else 0, l["x"], l["y"]) for l in ls}
    R.exits_order(rr, ls, edges, place)
    byev = {}
    for l in ls:
        if l["event"] != 0xFF:
            byev[l["event"]] = l
            if l["secret"]:
                byev[l["event"] + 1] = l
    src = open(os.path.join(REPO, "src", "smw.c")).read()
    body = src[src.index("USA_PATHS[]"):]
    body = body[:body.index("};")]
    tab = [tuple(int(x, 0) for x in t) for t in
           re.findall(r"\{ (0x[0-9A-F]{2}), (-?\d), (\d), (0x[0-9A-F]{2}|0), (0x[0-9A-F]{2}|0) \}", body)]
    regions = dict((int(a, 16), int(b)) for a, b in re.findall(r"\{ 0x([0-9A-F]{2}), (\d) \}", src[src.index("USA_REGIONS[]"):]))
    known = {0x0D: "Butter Bridge 2: the walk doesn't reach it from Butter Bridge 1",
             0x43: "Forest of Illusion 4: the Forest Ghost House's normal exit, the walk finds Forest of Illusion 2",
             0x34: "Larry's Castle: two ways (Valley of Bowser 4, the Valley Ghost House's secret); the walk finds the second"}
    for t in (0x58, 0x54, 0x56, 0x59, 0x5A, 0x4E, 0x4F, 0x50, 0x51, 0x4C, 0x4B, 0x4A, 0x49):
        known[t] = "Star World and the Special Zone: by the Star Road's warps, which the walk doesn't follow"
    have = {t[0] for t in tab}
    missing = [l["translevel"] for l in ls if l["has_exit"] and l["translevel"] not in have]
    report("smwpaths", not missing, "%d levels laid out; missing %s" % (len(tab), [hex(m) for m in missing]))
    bad = []
    for tl, row, col, fr, jn in tab:
        l = next(x for x in ls if x["translevel"] == tl)
        ob = l.get("opened_by", "?")
        walk = 0 if ob is None else (byev[ob]["translevel"] if ob in byev else -1)
        if walk == fr or tl in known:
            continue
        if fr == 0 and walk > 0 and regions.get(walk) != regions.get(tl):
            continue  # (opened from another world: no path drawn into it)
        bad.append("%02X: table %s, walk %s" % (tl, hex(fr), hex(walk)))
    report("smwpaths", not bad, "each level's opener as the ROM's walk finds it, %d known differences%s" % (
        len(known), "; differ: " + ", ".join(bad) if bad else ""))


CHECKS = {
    "items": ("alttp", alttp_items), "dungeon": ("alttp", alttp_dungeon), "marker": ("alttp", alttp_marker),
    "pieces": ("alttp", alttp_pieces), "writes": ("alttp", alttp_writes),
    "smmap": ("sm", sm_map), "smpage": ("sm", sm_page), "smwrites": ("sm", sm_writes),
    "smwlevels": ("smw", smw_levels), "smwrows": ("smw", smw_rows), "smwpattern": ("smw", smw_pattern),
    "smwstatus": ("smw", smw_status), "smwstrip": ("smw", smw_strip), "smwbar": ("smw", smw_bar),
    "smwends": ("smw", smw_ends), "smwpaths": ("smw", smw_paths),
}


def main():
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--alttp", help="A Link to the Past (USA) ROM")
    ap.add_argument("--sm", help="Super Metroid (JU) ROM")
    ap.add_argument("--smw", help="Super Mario World (USA) ROM")
    ap.add_argument("--data", default=os.path.join(os.path.dirname(REPO), "test-data"))
    ap.add_argument("--out")
    ap.add_argument("--only", help="comma-separated: " + ",".join(CHECKS))
    a = ap.parse_args()
    for p in (HARNESS, CORE):
        if not os.path.exists(p):
            sys.exit("missing %s: run make tools (scripts/setup-host.sh once)" % p)
    out = a.out or tempfile.mkdtemp(prefix="check-games-")
    names = a.only.split(",") if a.only else list(CHECKS)
    for name in names:
        game, fn = CHECKS[name]
        rom = {"alttp": a.alttp, "sm": a.sm, "smw": a.smw}[game]
        if not rom:
            print("%-9s skip (no %s ROM given)" % (name, game))
            continue
        data = os.path.join(a.data, "a-link-to-the-past") if game == "alttp" else a.data
        try:
            fn(os.path.abspath(rom), data, os.path.join(out, name))
        except Exception as ex:   # a check that can't run counts as failed
            report(name, False, "could not run: %s" % ex)
    failed = sum(1 for _, ok in results if not ok)
    print("\n%d of %d checks passed" % (len(results) - failed, len(results)))
    if failed or a.out:
        print("harness output in", out)
    else:
        shutil.rmtree(out, ignore_errors=True)
    return 1 if failed or not results else 0


if __name__ == "__main__":
    sys.exit(main())
