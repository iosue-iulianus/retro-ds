"""Mr. Driller's checks (tools/check_games.py runs them), in a file of their
own so that a change here runs their own cases (tools/regress_changed.py, #215).

Mr. Driller (docs/games/mr-driller.md; test-data/dreamcast/mr-driller):
  drillown    DRILL-1, 6, 11: the part of the shaft that is in the game's
              picture, drawn as the second screen draws the rows above it, is
              the game's own picture: in each mode, five levels, blocks
              falling, joining and popping
  drillstep   DRILL-2: digging down in the app, straight on: on every
              frame the depth strip's lines stand in one row over both screens
              (but a step apart for a single frame now and then: the page's
              Known limits)
  drilltitle  DRILL-8: the title's backdrop, as the second screen draws it
              round the VMU, is the game's own title wherever its logo, its
              ring and its lettering aren't over it
  drillfade   DRILL-8: into a run from the menu: the ring until the game's
              picture is black, and the shaft coming in from it as light as
              the picture, frame for frame
"""
import glob
import os
import re
from concurrent.futures import ThreadPoolExecutor

import numpy as np
from PIL import Image

import check_lib
from check_lib import REPO, png, report

DC_CORE = os.path.join(os.path.dirname(REPO), "cores", "flycast", "build-host", "flycast_libretro.so")
STATES = "dreamcast/mr-driller"


def drill_own(rom, data, out):
    """DRILL-1, 6, 11"""
    def one(state):
        lines = ["load " + os.path.join(data, STATES, state + ".state"), "wait 24"]
        for i in range(4):
            lines += ["drill own ours%d" % i, "shot game%d" % i, "wait %d" % (7 + 6 * i)]
        text = check_lib.harness(rom, out + "/" + state, lines, "own", core=DC_CORE)
        same = []
        for i in range(4):
            if not os.path.exists("%s/%s/ours%d.png" % (out, state, i)):
                return state, None, text[-300:]
            game, ours = (png("%s/%s/%s%d.png" % (out, state, n, i)).astype(int)[:400, 10:460] for n in ("game", "ours"))   # (below: the lives over the shaft)
            same.append((np.abs(game - ours).max(-1) <= 24).mean() * 100)
        return state, sorted(same), text
    states = ["run-begun", "level-2-falling", "level-4", "level-6-falling", "level-7-falling", "2500-ft", "time-attack", "survival"]
    with ThreadPoolExecutor(4) as pool:
        for state, same, _ in pool.map(one, states):
            # (the driller is a hundredth of it; a frame that came late, one of the four)
            report("drillown", same is not None and same[1] >= 95.5, "%s: %s of the shaft as the game's own picture" % (state, "/".join("%.1f%%" % s for s in same) if same else "nothing drawn: none"))


def drill_title(rom, data, out):
    """DRILL-8"""
    lines = ["wait 900"] + [x for k in ("START", "B", "START") for x in ("hold %s 8" % k, "wait 110")] + ["wait 60"]
    for i in range(8):   # (its balls pass: each pixel as in one of eight moments)
        lines += ["shot game%d" % i, "wait 37"]
    check_lib.harness(rom, out, lines + ["drill title ours"], "title", core=DC_CORE)
    ours = png(out + "/ours.png").astype(int)
    off = np.min([np.abs(png("%s/game%d.png" % (out, i)).astype(int) - ours).max(-1) for i in range(8)], 0)
    sides = np.ones(off.shape, bool)
    sides[20:160, 55:560] = sides[60:425, 100:540] = sides[425:450, 90:550] = False   # (the logo, the ring, the lettering)
    same = (off[sides] <= 24).mean() * 100
    report("drilltitle", same >= 99.5, "%.2f%% of the title's backdrop as the game's own" % same)


def lines_of(column):
    """where the strip's black lines are in a column of pixels: their middles"""
    dark = np.where(column.max(-1) < 40)[0]
    return [(g[0] + g[-1]) / 2 for g in np.split(dark, np.where(np.diff(dark) > 1)[0] + 1) if 2 <= len(g) <= 9]


def drill_step(rom, data, out):
    """DRILL-2"""
    import look
    dig = "".join("%d DOWN+B; %d DOWN; " % (t, t + 4) for t in range(20, 180, 8))
    look.run("drill", os.path.join(data, STATES, "level-2-falling.state"), dig + "".join("%d SHOT:f%03d; " % (t, t) for t in range(30, 180)), out=out, raw=True)
    pictures = sorted(glob.glob(out + "/f*.bmp"))
    ratio = look.ppi(look.TOP) / look.ppi(look.BOTTOM) * 2   # (the upper screen's pixels to one of the game's picture)
    seen = moved = 0
    apart, last = [], None
    for f in pictures:
        a = np.asarray(Image.open(f).convert("RGB")).astype(int)
        low = [(y + 0.5) / 2 for y in lines_of(a[1080:2040, 320 + 484 * 2])]
        up = [(y + 0.5 - 1080) / ratio for y in lines_of(a[:1080, round(960 + (484 - 320) * ratio)])]
        if not low or not up:
            continue
        seen += 1
        moved += last is not None and abs(low[0] % 40 - last) > 1
        last = low[0] % 40
        off = abs((up[-1] - low[0] + 20) % 40 - 20)
        if off > 1.2:
            apart.append((int(re.search(r"f(\d+)", os.path.basename(f))[1]), off))
        os.remove(f)
    # (a step the game's memory never showed between two frames: one frame, one step of 5 lines, never two in a row)
    ok = len(apart) <= seen * 0.04 and all(off < 6.5 for _, off in apart) and all(b[0] - a[0] > 1 for a, b in zip(apart, apart[1:]))
    report("drillstep", seen > 100 and moved > 20 and ok, "%d frames, the shaft moving in %d: %s" % (seen, moved, "both screens in step in all" if not apart else "apart at " + ", ".join("%d by %.0f" % x for x in apart[:9])))


def drill_fade(rom, data, out):
    """DRILL-8"""
    import look
    look.run("drill", os.path.join(data, STATES, "mode-select.state"), "98 B; 104 -; 200 B; 206 -; " + "".join("%d SHOT:f%03d; " % (t, t) for t in range(206, 256)), out=out, raw=True)
    up, low = [], []
    for f in sorted(glob.glob(out + "/f*.bmp")):
        a = np.asarray(Image.open(f).convert("RGB")).astype(float)
        up.append(a[:1080, 600:1300].mean())
        low.append(a[1080:2040, 500:1400].mean())
        os.remove(f)
    up, low = np.array(up) / up[-1], np.array(low) / low[-1]
    first = int(np.argmax(up < 0.02))   # (the ring gone)
    off = np.abs(up - low)[first:]
    # (a frame that came early or late is a step of the fade off, 0.05, and never two in a row: the page's Known limits)
    step = off > 0.03
    ok = first > 0 and low[first] < 0.02 and low[0] > 0.1 and off.max() < 0.06 and not (step[1:] & step[:-1]).any()
    report("drillfade", ok, "%d frames: black above from %d, when the game's is %.2f; then %.3f apart at most, a step in %d" % (len(up), first, low[first], off.max(), step.sum()))


CHECKS = {
    "drillown": ("drill", drill_own),
    "drilltitle": ("drill", drill_title),
    "drillfade": ("drill", drill_fade),
    "drillstep": ("drill", drill_step),
}
