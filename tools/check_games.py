#!/usr/bin/env python3
"""The second screens' regression check: every game's harness checks in one run.

Runs the harness (build/host/retrods-harness) on the test states and compares
what RetroDS draws with the game's own screens and with the Python
references, as each check in docs/games/*.md was first made. Run it before
merging a branch that touches a second screen (scripts/check-games.sh
builds the harness first).

    check_games.py --alttp ROM --sm ROM --smw ROM [--dkc ROM] [--dkc2 ROM] [--dkc3 ROM] [--mmx ROM] [--yi ROM] --ff6 ROM [--sotn CUE] [--core SO] [--data DIR] [--out DIR] [--only NAME,...] [-j N]

--data: the test states (default ../test-data beside the repo); --out: where
the harness writes (default a new folder in /tmp, removed when everything
passes). A game whose ROM isn't given is skipped. Exits 1 if any check
fails. -j/--jobs: checks run side by side, each in a process of its own
(the cores less one by default; the output in the same order as -j 1).

Each game's checks, and what each one compares, are in tools/checks_<game>.py
(checks_app.py: the app's own; checks_ra.py: RetroAchievements'), each with
its own table, CHECKS: a new check goes there and nowhere else. What they
share is tools/check_lib.py.
"""
import argparse
import os
import shutil
import sys
import tempfile

import check_lib as lib
import checks_alttp
import checks_app
import checks_dkc
import checks_dkc2
import checks_dkc3
import checks_mmx
import checks_ff6
import checks_ra
import checks_drill
import checks_recv
import checks_sm
import checks_smw
import checks_sotn
import checks_yi
from check_lib import HARNESS, REPO, report, results

# every game's: {name: (whose ROM it takes, its function)}
CHECKS = {}
for part in (checks_alttp, checks_sm, checks_smw, checks_dkc, checks_dkc2, checks_dkc3, checks_drill, checks_mmx, checks_ra, checks_recv, checks_sotn, checks_app, checks_yi, checks_ff6):
    CHECKS.update(part.CHECKS)

SOTN_JOB = "ra-sotn"   # (RetroAchievements on Symphony of the Night: ramap's and raunlock's, run once)


def run_one(name, a, out):
    """one check by name, as a serial run does it"""
    if name == SOTN_JOB:
        try:
            checks_ra.ra_sotn(os.path.abspath(a.sotn), a.data, os.path.join(out, "ra-sotn"))
        except Exception as ex:
            report("ramap", False, "sotn could not run: %s" % ex)
        return
    game, fn = CHECKS[name]
    if game == "ra":
        roms = [(t, os.path.abspath(r)) for t, r in (("alttp", a.alttp), ("sm", a.sm), ("smw", a.smw), ("sotn", a.sotn), ("dc", a.dc)) if r]
        try:
            fn(roms, a.data, os.path.join(out, name))
        except Exception as ex:
            report(name, False, "could not run: %s" % ex)
        return
    rom = {"alttp": a.alttp, "sm": a.sm, "smw": a.smw, "dkc": a.dkc, "dkc2": a.dkc2, "dkc3": a.dkc3, "mmx": a.mmx, "yi": a.yi, "ff6": a.ff6, "cv": a.cv, "drill": a.drill}[game]
    if not rom:
        print("%-9s skip (no %s ROM given)" % (name, game))
        return
    data = os.path.join(a.data, "a-link-to-the-past") if game == "alttp" else a.data
    try:
        fn(os.path.abspath(rom), data, os.path.join(out, name))
    except Exception as ex:   # a check that can't run counts as failed
        report(name, False, "could not run: %s" % ex)


def run_captured(job):
    """run_one in a worker process: (what it printed, what it reported)"""
    import io
    buf = io.StringIO()
    old = sys.stdout
    sys.stdout = buf
    del results[:]
    try:
        run_one(*job)
    except BaseException as ex:   # (whatever happens, the check is reported, not lost)
        report(job[0], False, "could not run: %s" % ex)
    finally:
        sys.stdout = old
    return buf.getvalue(), list(results)


def main():
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--alttp", help="A Link to the Past (USA) ROM")
    ap.add_argument("--sm", help="Super Metroid (JU) ROM")
    ap.add_argument("--smw", help="Super Mario World (USA) ROM")
    ap.add_argument("--dkc", help="Donkey Kong Country (USA) ROM (Rev 1 and Rev 2 beside it)")
    ap.add_argument("--dkc2", help="Donkey Kong Country 2 (USA) ROM (Rev 1 beside it)")
    ap.add_argument("--dkc3", help="Donkey Kong Country 3 (USA) ROM")
    ap.add_argument("--mmx", help="Mega Man X (USA) ROM (Rev 1 beside it)")
    ap.add_argument("--yi", help="Super Mario World 2: Yoshi's Island (USA) ROM")
    ap.add_argument("--core", help="the bsnes core (default build/host/bsnes_libretro.so)")
    ap.add_argument("--sotn", help="Castlevania: Symphony of the Night (USA) .cue (RetroAchievements checks)")
    ap.add_argument("--ff6", help="Final Fantasy III (USA) 1.0 ROM")
    ap.add_argument("--dc", help="a Dreamcast disc (.gdi): Resident Evil Code: Veronica (USA) disc 1")
    ap.add_argument("--cv", help="Resident Evil Code: Veronica (USA) disc 1 (.gdi), disc 2's folder beside its")
    ap.add_argument("--drill", help="Mr. Driller (USA) (.gdi)")
    ap.add_argument("--ccr", help="ChuChu Rocket! (USA) (.gdi)")
    ap.add_argument("--data", default=os.path.join(os.path.dirname(REPO), "test-data"))
    ap.add_argument("--out")
    ap.add_argument("--only", help="comma-separated: " + ",".join(CHECKS))
    ap.add_argument("-j", "--jobs", type=int, default=max(1, (os.cpu_count() or 2) - 1),
                    help="checks run side by side (default: the cores less one; 1: one after another)")
    a = ap.parse_args()
    if a.core:
        lib.CORE = os.path.abspath(a.core)
    for p in (HARNESS, lib.CORE):
        if not os.path.exists(p):
            sys.exit("missing %s: run make tools (scripts/setup-host.sh once)" % p)
    out = a.out or tempfile.mkdtemp(prefix="check-games-")
    names = a.only.split(",") if a.only else list(CHECKS)
    jobs = [(name, a, out) for name in names]
    if a.sotn and (not a.only or {"ramap", "raunlock"} & set(names)):
        jobs.append((SOTN_JOB, a, out))
    if a.jobs <= 1 or len(jobs) == 1:
        for job in jobs:
            run_one(*job)
    else:
        # each check in a process of its own (a fork: lib.CORE and the options as
        # set here), its own folder under out as before; what it prints and
        # reports kept and given out in the order a serial run has (#94)
        import multiprocessing
        from concurrent.futures import ProcessPoolExecutor
        with ProcessPoolExecutor(max_workers=a.jobs, mp_context=multiprocessing.get_context("fork")) as pool:
            for text, got in pool.map(run_captured, jobs):
                sys.stdout.write(text)
                sys.stdout.flush()
                results.extend(got)
    failed = sum(1 for _, ok in results if not ok)
    print("\n%d of %d checks passed" % (len(results) - failed, len(results)))
    if failed or a.out:
        print("harness output in", out)
    else:
        shutil.rmtree(out, ignore_errors=True)
    return 1 if failed or not results else 0


if __name__ == "__main__":
    sys.exit(main())
