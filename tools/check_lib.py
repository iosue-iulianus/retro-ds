"""What the games' checks share (tools/check_games.py runs them, each game's
in tools/checks_<game>.py): the harness run on a script, a check's report,
pictures as arrays. Every game's checks use it, so a change here runs every
game (tools/regress_changed.py, #215)."""
import os
import re
import subprocess
import sys

import numpy as np
from PIL import Image

# serial: a check at a time in each process; tools/check_games.py and tools/regress.py run them side by side
REPO = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
HARNESS = os.path.join(REPO, "build", "host", "retrods-harness")
CORE = os.path.join(REPO, "build", "host", "bsnes_libretro.so")
PSX_CORE = os.path.join(os.path.dirname(REPO), "cores", "swanstation", "build-host", "swanstation_libretro.so")
BIOS_DIR = os.path.dirname(REPO)   # scph5501.bin

results = []


def report(name, ok, detail):
    results.append((name, ok))
    print("%-9s %-4s %s" % (name, "ok" if ok else "FAIL", detail), flush=True)


def harness(rom, out, lines, tag, env=None, core=None):
    core = core or CORE   # (--core, read when called)
    os.makedirs(out, exist_ok=True)
    script = os.path.join(out, tag + ".txt")
    with open(script, "w") as f:
        f.write("\n".join(lines) + "\n")
    r = subprocess.run([HARNESS, core, rom, out, script], capture_output=True, text=True,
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


def check_part():
    """(k, n): this run's share of a check split into parts (RETRODS_CHECK_PART=k/n,
    tools/regress.py from a case's "part", #106): the rows whose index modulo n
    is k - 1; (1, 1) is the whole check"""
    m = re.fullmatch(r"(\d+)/(\d+)", os.environ.get("RETRODS_CHECK_PART", ""))
    if not m or not 1 <= int(m.group(1)) <= int(m.group(2)):
        return 1, 1
    return int(m.group(1)), int(m.group(2))
