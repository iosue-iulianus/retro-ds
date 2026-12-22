"""Super Mario World's checks (tools/check_games.py runs them), in a file of
their own so that a change here runs their own cases, not every game's
(tools/regress_changed.py, #215).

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
import os
import re
import sys

from check_lib import REPO, harness, png, report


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
    "smwlevels": ("smw", smw_levels),
    "smwrows": ("smw", smw_rows),
    "smwpattern": ("smw", smw_pattern),
    "smwstatus": ("smw", smw_status),
    "smwstrip": ("smw", smw_strip),
    "smwbar": ("smw", smw_bar),
    "smwends": ("smw", smw_ends),
    "smwpaths": ("smw", smw_paths),
}
