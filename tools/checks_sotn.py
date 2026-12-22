"""Symphony of the Night's checks (tools/check_games.py runs them), in a file of
their own so that a change here runs their own cases, not every game's
(tools/regress_changed.py, #215).

Symphony of the Night:
  discs      Symphony of the Night's disc as a .chd and a .pbp (#40; made
             once into test-data/symphony-of-the-night/formats from the
             .cue: chdman, tools/make_pbp.py) against the .cue: the same
             code, boot program, logo and hash as RetroDS reads them
             (src/disc.c), and SwanStation's picture the same at frame 2400;
             then the Duo's state saved with the .cue loaded (emu.c's
             psx_state_for_disc: a state names its disc file) and the
             picture the same 120 frames on
"""
import os
import re
import shutil
import subprocess

from check_lib import BIOS_DIR, PSX_CORE, REPO, harness, png, report, tool


def disc_copies(cue, data):
    """SotN's .chd and .pbp beside the test data, made from the .cue the
    first time (the .chd needs chdman: without it, only the .pbp)"""
    fmt = os.path.join(data, "symphony-of-the-night", "formats")
    stem = os.path.splitext(os.path.basename(cue))[0]
    os.makedirs(fmt, exist_ok=True)
    copies = []
    chd = os.path.join(fmt, stem + ".chd")
    if not os.path.exists(chd) and shutil.which("chdman"):
        subprocess.run(["chdman", "createcd", "-i", cue, "-o", chd], capture_output=True)
    if os.path.exists(chd):
        copies.append(chd)
    else:
        print("%-9s skip .chd (no chdman to make one)" % "discs")
    for name, extra in ((stem + ".pbp", []), (stem + " (title image).pbp", ["--title-image"])):
        pbp = os.path.join(fmt, name)
        if not os.path.exists(pbp):
            code, text = tool(os.path.join(REPO, "tools", "make_pbp.py"), cue, pbp, "--id", "SLUS00067", *extra)
            if code:
                raise RuntimeError("make_pbp.py: " + text)
        copies.append(pbp)
    return copies


def discs(roms, data, out):
    cue = dict(roms).get("sotn")
    if not cue:
        print("%-9s skip (no --sotn)" % "discs")
        return
    if not os.path.exists(PSX_CORE):
        report("discs", False, "no PlayStation core at %s" % PSX_CORE)
        return

    state = os.path.join(data, "symphony-of-the-night", "duo-auto-2026-11-25-86rooms.state")

    def read(disc, tag):
        text = harness(disc, out, ["disc", "ra hash", "wait 2400", "shot " + tag,
                                   "load " + state, "wait 120", "shot " + tag + "-state"], tag, core=PSX_CORE,
                       env={"RETRODS_BIOS_DIR": BIOS_DIR})
        lines = [l for l in text.splitlines() if l.startswith(("disc ", "ra hash"))]
        lines.append("state " + ("loaded" if re.search(r"^load .*: ok$", text, re.M) else "NOT loaded"))
        pics = [png(os.path.join(out, tag + n + ".png")) for n in ("", "-state")]
        return lines, pics

    want, picture = read(cue, "cue")
    if len(want) != 5 or "(none)" in " ".join(want) or "NOT" in want[-1]:
        report("discs", False, "the .cue itself: %s" % "; ".join(want))
        return
    for i, disc in enumerate(disc_copies(cue, data)):
        got, pic = read(disc, "copy%d" % i)
        samePics = [p.shape == q.shape and (p == q).all() for p, q in zip(pic, picture)]
        same = got == want and all(samePics)
        report("discs", same, "%s: %s" % (os.path.basename(disc), "the same as the .cue, its state too" if same else
               "; ".join(g for g, w in zip(got + [""] * 5, want) if g != w) or
               "a different picture %s" % ("at frame 2400" if not samePics[0] else "after the state")))


CHECKS = {
    "discs": ("ra", discs),
}
