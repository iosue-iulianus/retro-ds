"""Super Metroid's checks (tools/check_games.py runs them), in a file of
their own so that a change here runs their own cases, not every game's
(tools/regress_changed.py, #215).

Super Metroid:
  smmap      the map as RetroDS draws it pixel for pixel as the game's pause
             screen (its frame and map; not the game's scroll arrows), and
             sm_map.py's reference too
  smpage     the equipment page as the game's but for its cursor
  smwrites   every item switch's writes on the game's list, twice; none
             while paused (SM-10's gate)
"""
import os
import re

from check_lib import REPO, harness, png, report, tool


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


CHECKS = {
    "smmap": ("sm", sm_map),
    "smpage": ("sm", sm_page),
    "smwrites": ("sm", sm_writes),
}
