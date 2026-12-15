#!/usr/bin/env python3
"""RetroDS's scenario suite: one set of cases for every game.

Each game's cases are data, in tests/regress/<game>.json. A case names the
rules it checks (docs/games/<game>.md: SM-10, YI-23 ...), says in words
what to expect, and is one of three kinds:

  app      the real app without a screen at the Duo's two screen sizes
           (tools/look.py), from a test state or a fresh boot, driven by an
           input script; its pictures compared with approved ones (goldens),
           its log and pictures with the case's checks
  harness  a harness script (build/host/retrods-harness), what its output
           must and must not say (as tools/ff6_cases.py's table)
  check    one of tools/check_games.py's checks by name: the comparisons
           with the games' own screens and the Python references

    tools/regress.py                   every case (scripts/check-games.sh runs this)
    tools/regress.py sm yi-*           one game's cases, case ids or globs
    tools/regress.py --list            the cases and the rules they check
    tools/regress.py --uncovered       the rules in docs/games/ no case checks
    tools/regress.py --changed [BASE]  only the games a change touches (since BASE:
                                       by default where this branch left
                                       origin/retrods, plus uncommitted changes)
    tools/regress.py --update CASE...  approve the cases' pictures as the goldens
                                       (look at them first: build/regress/index.html)
    tools/regress.py --prune           delete goldens no case uses any more

Options: --data DIR (test states and saves: $RETRODS_DATA, else
../test-data), --golden DIR (default DATA/golden), --report DIR (default
build/regress: index.html with every case's pictures), -j/--jobs N (cases
side by side, the longest first: the cores less one by default), --json FILE,
--timeout S, --no-stamp, --fast (leave out the cases marked slow).

States, saves and goldens are the games' data and live outside the repo.
A game whose ROM isn't here is skipped, and said so; a case whose state is
missing fails. Every run is deterministic (RETRODS_SYNC=1: logos, captures
and Yoshi's Island's art are made at the same ticks each time), so goldens
are compared exactly unless the case allows a tolerance.

A full run that passes on a clean tree writes build/verified/<commit>
(scripts/build-local.sh and install-duo.sh look for it). A commit that
changes nothing the suite runs (tools/regress_changed.py's list: a hook,
the wiki, the Android build scripts) carries the stamp of the last commit
the suite passed on, and a commit stamped in another worktree of the
repository is stamped here too (--carry-stamp, which scripts/verified.sh
calls).
docs/TESTING.md has the case format.
"""
import argparse
import fnmatch
import glob
import hashlib
import html
import json
import os
import random
import re
import shutil
import subprocess
import sys
import tempfile
import time
from concurrent.futures import ThreadPoolExecutor

try:
    from PIL import Image, ImageChops
except ImportError:
    sys.exit("regress.py needs Pillow (pip install --break-system-packages pillow)")

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import games  # noqa: E402
import look   # noqa: E402

ROOT = games.REPO
HARNESS = os.path.join(ROOT, "build", "host", "retrods-harness")
HARNESS_ASAN = os.path.join(ROOT, "build", "host", "retrods-harness-asan")
APP_ASAN = os.path.join(ROOT, "build", "asan", "retrods")
APP_LOCAL = os.path.join(ROOT, "build", "local", "retrods")   # make app-local: a case's "app": "local"
CORE = os.path.join(ROOT, "build", "host", "bsnes_libretro.so")
PSX_CORE = os.path.join(ROOT, "build", "host", "swanstation_libretro.so")
SCREENS = {"top": ((look.WIN[0] - look.TOP[0]) // 2, 0, look.TOP[0], look.TOP[1]),
           "bottom": ((look.WIN[0] - look.BOTTOM[0]) // 2, look.TOP[1], look.BOTTOM[0], look.BOTTOM[1])}
SAN_ERR = re.compile(r"(ERROR: AddressSanitizer[^\n]*|runtime error:[^\n]*|ERROR: LeakSanitizer[^\n]*)")


def load_cases(patterns=None):
    cases = []
    for path in sorted(glob.glob(os.path.join(ROOT, "tests", "regress", "*.json"))):
        spec = json.load(open(path))
        tag = spec["game"]
        for c in spec["cases"]:
            c = dict(c)
            c["game"] = tag
            c["kind"] = "check" if "check" in c else "harness" if "harness" in c else "app"
            cases.append(c)
    ids = [c["id"] for c in cases]
    dup = sorted({i for i in ids if ids.count(i) > 1})
    if dup:
        sys.exit("tests/regress: case ids used twice: %s" % " ".join(dup))
    if not patterns:
        return cases
    return [c for c in cases if any(p == c["game"] or fnmatch.fnmatch(c["id"], p) for p in patterns)]


def by_hand():
    """{rule: why}: rules a game's file lists as checked by hand or on the device only"""
    out = {}
    for path in sorted(glob.glob(os.path.join(ROOT, "tests", "regress", "*.json"))):
        out.update(json.load(open(path)).get("by_hand", {}))
    return out


def rules_of(tag):
    """[(id, title, retired)] from the game's page"""
    doc = os.path.join(ROOT, "docs", "games", games.GAMES[tag][3])
    out = []
    for m in re.finditer(r"^\*\*([A-Z0-9]+-\d+)\.(.*)$", open(doc, encoding="utf-8").read(), re.M):
        rest = m.group(2)
        t = re.match(r"\s*([^*]*)\*\*(.*)", rest)
        title, after = (t.group(1).strip().rstrip("."), t.group(2)) if t else ("", rest)
        out.append((m.group(1), title, "retired" in after[:60].lower()))
    return out


def hexrgb(s):
    s = s.lstrip("#")
    return (int(s[0:2], 16), int(s[2:4], 16), int(s[4:6], 16))


def pixels(img):
    return img.get_flattened_data() if hasattr(img, "get_flattened_data") else img.getdata()


def near(a, b, tol):
    return all(abs(x - y) <= tol for x, y in zip(a[:3], b[:3]))


def screen_of(window, name):
    x, y, w, h = SCREENS[name]
    return window.crop((x, y, x + w, y + h))


def region(run, spec):
    """a check's picture: {"shot": name, "screen": "top"|"bottom" (default the
    window), "rect": [x0, y0, x1, y1] on it (default all)}"""
    img = run["windows"][spec["shot"]]
    if spec.get("screen"):
        img = screen_of(img, spec["screen"])
    if spec.get("rect"):
        img = img.crop(tuple(spec["rect"]))
    return img


def cover_check(run, chk, tol):
    """A cover RetroDS draws over part of the game's picture stays on the
    thing it covers. The case ran twice, the second time with nothing drawn
    over the game (RETRODS_NO_COVERS=1): where the two pictures of the game's
    screen differ is the cover. "screen": the game's (top or bottom);
    "inside": the game's own things the cover is for, boxes [x0, y0, x1, y1]
    in the game's pixels (x1, y1 excluded); "picture": where the game's
    picture is on that screen [x, y, w, h] (default: the 4:3 box of the
    screen's height, centred) and "size" its pixels (default 256 x 224).
    Outside the boxes the cover may only lie over black (where the game shows
    nothing); "strict": not even there. "allow": how far past the boxes it
    may reach, in the game's pixels (default 0.5: the scaled picture's blended
    edge). Fails too when nothing differs: the cover wasn't up, so nothing
    was checked."""
    shot = chk["shot"]
    if shot not in run.get("uncovered", {}):
        return False, "no picture %s without the covers" % shot
    scr = chk.get("screen", "top")
    on, off = screen_of(run["windows"][shot], scr).convert("RGB"), screen_of(run["uncovered"][shot], scr).convert("RGB")
    gw, gh = chk.get("size", [256, 224])
    if chk.get("picture"):
        px, py, pw, ph = chk["picture"]
    else:
        ph = on.size[1]
        pw = ph * 4 // 3
        px, py = (on.size[0] - pw) // 2, 0
    kx, ky = pw / gw, ph / gh
    mask = ImageChops.difference(on, off).convert("L").point(lambda v: 255 if v > tol else 0)
    if not mask.getbbox():
        return False, "the picture is the same with and without the covers: no cover was up"
    whole = mask.getbbox()
    if not chk.get("strict"):
        # (over black the cover hides nothing)
        dark = off.convert("L").point(lambda v: 255 if v <= 8 else 0)
        mask = ImageChops.subtract(mask, dark)
    boxes = []
    for x0, y0, x1, y1 in chk["inside"]:
        box = (px + int(x0 * kx), py + int(y0 * ky), px + int(-(-x1 * kx // 1)), py + int(-(-y1 * ky // 1)))
        boxes.append(box)
        mask.paste(0, box)
    out = mask.getbbox()
    as_game = lambda b: "x %d to %d, y %d to %d" % ((b[0] - px) // kx, (b[2] - 1 - px) // kx, (b[1] - py) // ky, (b[3] - 1 - py) // ky)
    if not out:
        return True, "the cover (the game's %s) lies on what it covers and on black only" % as_game(whole)
    n = sum(1 for v in mask.getdata() if v)
    u = (min(b[0] for b in boxes), min(b[1] for b in boxes), max(b[2] for b in boxes), max(b[3] for b in boxes))
    sides, far = [], 0.0
    for name, d, k in (("above", u[1] - out[1], ky), ("below", out[3] - u[3], ky), ("left", u[0] - out[0], kx), ("right", out[2] - u[2], kx)):
        if d > 0:
            sides.append("%d px %s (%.1f of the game's)" % (d, name, d / k))
            far = max(far, d / k)
    if sides and far <= chk.get("allow", 0.5):
        return True, "the cover (the game's %s) lies on what it covers and on black, but for the scaled edge: %s" % (as_game(whole), ", ".join(sides))
    return False, "the cover hides %d pixels of the game's picture outside what it covers (the game's %s): %s" % (
        n, as_game(out), ", ".join(sides) or "between its boxes")


def check(run, chk):
    """(ok, what was seen)"""
    t = chk["type"]
    log = run["log"]
    if t == "log":
        ok = re.search(chk["match"], log, re.M) is not None
        return ok, "the log %s /%s/" % ("has" if ok else "lacks", chk["match"])
    if t == "no_log":
        m = re.search(chk["match"], log, re.M)
        return m is None, "the log has %r" % m.group(0) if m else "the log lacks /%s/" % chk["match"]
    if t == "report":
        # a bug report the run made (RetroDS/bug-reports/*.zip): "files": the
        # endings its files must have (and no others), "info": a regular
        # expression its -info.txt must hold, "replay": tools/replay.py must
        # end on the report's picture of the game
        import zipfile
        zips = run.get("reports", [])
        if len(zips) != 1:
            return False, "%d reports made (need one)" % len(zips)
        with zipfile.ZipFile(zips[0]) as z:
            names = z.namelist()
            info = next((z.read(n).decode(errors="replace") for n in names if n.endswith("-info.txt")), "")
        base = os.path.splitext(os.path.basename(zips[0]))[0]
        ends = sorted(n[len(base):] if n.startswith(base) else n for n in names)
        said = ["files %s" % " ".join(ends)]
        ok = True
        if "files" in chk and ends != sorted(chk["files"]):
            ok = False
            said.append("wanted %s" % " ".join(sorted(chk["files"])))
        if "info" in chk:
            hit = re.search(chk["info"], info, re.M | re.S) is not None
            ok = ok and hit
            said.append("its info %s /%s/" % ("has" if hit else "lacks", chk["info"]))
        if chk.get("replay"):
            import replay
            got = replay.run(zips[0], out=os.path.join(os.path.dirname(zips[0]), "replayed"), quiet=True)
            ok = ok and got["same"]
            said.append("replayed to the same picture (hash %s)" % got["hash"] if got["same"] else "the replay did NOT end on the report's picture")
        return ok, "; ".join(said)
    tol = chk.get("tol", 0)
    if t == "cover":
        return cover_check(run, chk, tol)
    if t in ("same", "differs"):
        ia, ib = region(run, chk["a"]), region(run, chk["b"])
        if ia.size != ib.size:
            return False, "the two pictures differ in size (%s, %s)" % (ia.size, ib.size)
        diff = ImageChops.difference(ia, ib)
        changed = sum(1 for p in pixels(diff) if max(p) > tol) / (ia.size[0] * ia.size[1])
        limit = chk.get("frac", 0.0 if t == "same" else 0.001)
        if t == "same":
            return changed <= limit, "%.3f%% of the pixels differ (allowed %.3f%%)" % (changed * 100, limit * 100)
        return changed > limit, "%.3f%% of the pixels differ (need over %.3f%%)" % (changed * 100, limit * 100)
    img = region(run, chk)
    if t in ("pixels", "not_pixels"):
        hits, seen = 0, []
        for x, y, c in chk["probes"]:
            px = img.getpixel((x, y))
            hit = near(px, hexrgb(c), tol)
            hits += hit
            seen.append("(%d,%d)=%02X%02X%02X%s" % (x, y, px[0], px[1], px[2], "" if hit else " not " + c))
        need = chk.get("min", len(chk["probes"]))
        if t == "pixels":
            return hits >= need, "%d of %d probes match (need %d): %s" % (hits, len(chk["probes"]), need, " ".join(seen))
        return hits == 0, "%d of %d probes match (need none): %s" % (hits, len(chk["probes"]), " ".join(seen))
    if t in ("uniform", "not_uniform"):
        want = hexrgb(chk["color"])
        px = list(pixels(img))
        frac = sum(1 for p in px if near(p, want, tol)) / max(1, len(px))
        need = chk.get("frac", 1.0)
        if t == "uniform":
            return frac >= need, "%.2f%% is %s (need %.2f%%)" % (frac * 100, chk["color"], need * 100)
        return frac < need, "%.2f%% is %s (need under %.2f%%)" % (frac * 100, chk["color"], need * 100)
    return False, "unknown check type %s" % t


def golden_path(args, case, shot):
    return os.path.join(args.golden, case["game"], case["id"], shot + ".png")


def compare_golden(case, args, shot, have, workdir):
    path = golden_path(args, case, shot)
    if not os.path.exists(path):
        return None, "no golden yet (look at the picture, then --update %s)" % case["id"]
    want = Image.open(path).convert("RGB")
    if want.size != have.size:
        return False, "size %s, the golden's %s" % (have.size, want.size)
    a, b = have, want
    if case.get("golden_mask"):   # rects left out: [x0, y0, x1, y1] on the window's picture
        a, b = a.copy(), b.copy()
        for box in case["golden_mask"]:
            for im in (a, b):
                im.paste((0, 0, 0), tuple(box))
    diff = ImageChops.difference(a, b)
    tol = case.get("golden_tol", 0)
    n = sum(1 for p in pixels(diff) if max(p) > tol)
    frac = n / (have.size[0] * have.size[1])
    limit = case.get("golden_frac", 0.0)
    where = ""
    if n:
        box = diff.convert("L").point(lambda v: 255 if v > tol else 0).getbbox()
        if box:
            where = ", in x %d-%d, y %d-%d of the window" % (box[0], box[2] - 1, box[1], box[3] - 1)
        if frac > limit:
            look.held(want, 0.5).save(os.path.join(workdir, shot + ".golden.png"))
            mark = diff.convert("L").point(lambda v: 255 if v > tol else 0).convert("RGB")
            look.held(mark, 0.5).save(os.path.join(workdir, shot + ".diff.png"))
    return frac <= limit, "%d pixels differ from the golden (%.4f%%, allowed %.4f%%%s)" % (n, frac * 100, limit * 100, where)


def logo_cache():
    """A folder of the games' logos and Yoshi's Island's glyph sheet as the
    app made them, kept between runs (each takes seconds to make), under a
    key of the sources and cores that make them: a change to those makes
    them again."""
    h = hashlib.sha1()
    for f in ("src/logo.c", "src/yi.c", "src/game_yi.c", "src/sotn.c", "src/disc.c", "src/profiles.c", "src/emu.c"):
        h.update(open(os.path.join(ROOT, f), "rb").read())
    for core in (CORE, PSX_CORE):
        if os.path.exists(core):
            st = os.stat(core)
            h.update(("%s %d %d" % (os.path.realpath(core), st.st_size, int(st.st_mtime))).encode())
    d = os.path.join(ROOT, "build", "regress-cache", h.hexdigest()[:12])
    os.makedirs(d, exist_ok=True)
    return d


SHORT_SOAK_TICKS = 300   # a short soak (#96): the same seeded script cut to this, about 30 s with the sanitizers (host)


def soak_script(case, rng, short=False):
    """seeded random taps (the second screen, wherever it is, and now and
    then the game's), swipes and pad presses for a soak: the app's own
    lines, a picture at the end. short: the same script's start
    (SHORT_SOAK_TICKS, or the case's "short_ticks"), enough for a crash or
    a detector firing; the whole soak with --soaks full"""
    s = case["soak"]
    ticks, lines, t = s.get("ticks", 3000), [], s.get("start", 30)
    if short:
        ticks = min(ticks, s.get("short_ticks", SHORT_SOAK_TICKS))
    buttons = s.get("buttons", ["A", "B", "X", "Y", "L", "R", "UP", "DOWN", "LEFT", "RIGHT", "START", "SELECT"])
    screens = s.get("screens", ["top", "top", "top", "bottom"])
    while t < ticks:
        r = rng.random()
        if r < 0.45:
            lines.append("%d TAP:%s:%.3f,%.3f" % (t, rng.choice(screens), rng.random(), rng.random()))
            t += rng.randint(3, 40)
        elif r < 0.55:
            sc = rng.choice(screens)
            lines.append("%d SWIPE:%s:%.3f,%.3f,%.3f,%.3f" % (t, sc, rng.random(), rng.random(), rng.random(), rng.random()))
            t += rng.randint(8, 40)
        else:
            hold = rng.randint(1, 12)
            lines.append("%d %s" % (t, rng.choice(buttons)))
            lines.append("%d -" % (t + hold))
            t += hold + rng.randint(1, 30)
    lines.append("%d -" % ticks)
    lines.append("%d SHOT:soak-end" % (ticks + 10))
    return lines


def run_app(case, args, workdir, res):
    tag = case["game"]
    script = list(case.get("script", []))
    env, app = {"RETRODS_DEBUG": "1"}, None
    if "soak" in case:
        short = args.soaks == "short"
        script += soak_script(case, random.Random(case["soak"].get("seed", 1)), short)
        res["notes"].append("short soak" if short else "full soak")
    if "soak" in case or case.get("sanitize"):
        # (the address and undefined-behaviour sanitizers' build: a read past
        # a buffer's end is a crash on the Duo and nothing at all here without
        # them: Symphony of the Night's fresh boot, issue #29)
        if os.path.exists(APP_ASAN):
            app = APP_ASAN
            env.update(ASAN_OPTIONS="detect_leaks=0", UBSAN_OPTIONS="print_stacktrace=1",
                       RETRODS_CORE=CORE, RETRODS_PSX_CORE=PSX_CORE)
            res["notes"].append("with the sanitizers")
        else:
            res["notes"].append("NO sanitizers (make app-asan)")
    if case.get("app") == "local":
        # (a local build's extras, RETRODS_LOCAL_BUILD: scripts/build-local.sh's
        # APK, make LOCAL=1; never CI's)
        if not os.path.exists(APP_LOCAL):
            res["error"] = "no %s (make app-local)" % APP_LOCAL
            return
        app = APP_LOCAL
        env.update(RETRODS_CORE=CORE, RETRODS_PSX_CORE=PSX_CORE)
    if case.get("ra_offline"):
        # (RetroAchievements offline: Super Metroid's set and badges, games.ra_offline_env; #84)
        ra = games.ra_offline_env(signed_out=case["ra_offline"] == "signed_out")
        if not ra:
            res["error"] = "no RetroAchievements test data (%s/retroachievements)" % games.data_dir()
            return
        env.update(ra)
    env.update(case.get("env", {}))
    state = case.get("state", "fresh")
    if state not in ("fresh", "list") and not games.state(tag, state):
        res["error"] = "no state %s in %s%s" % (state, games.game_data(tag), " (%s)" % case["made_by"] if case.get("made_by") else "")
        return
    cache = logo_cache()
    home = None
    if case.get("before"):
        # an earlier start of the app in the same RetroDS folder (its states
        # folder and the cores' cache carry over; its saves don't): what a
        # later start must not find again ("before": {"save", "state", "script"})
        b = case["before"]
        home = os.path.join(workdir, "home")
        look.run(tag, b.get("state", "fresh"), "\n".join(b.get("script", ["200 SHOT:before"])), out=os.path.join(workdir, "before"),
                 save=b.get("save"), settings=b.get("settings"), timeout=case.get("timeout", args.timeout), env_extra=env, logos=cache, home=home)
    # ("more_games": the other games' ROMs, where found, in the game list too, as the theme check's list has)
    # ("fill_games": N placeholder games too, look.run's: a list longer than the screen, #140)
    extra = [x for x in (games.rom(t) for t in ("sm", "alttp", "yi", "ff6") if t != tag) if x] if case.get("more_games") else None
    r = look.run(tag, state, "\n".join(script), out=workdir, settings=case.get("settings"), save=case.get("save"), raw=False,
                 timeout=case.get("timeout", args.timeout), env_extra=env, app=app, logos=cache,
                 every_frame=case.get("every_frame", False), home=home, extra_roms=extra,
                 fill_games=case.get("fill_games", 0))
    if home:
        shutil.rmtree(home, ignore_errors=True)
    res["log"] = r["log"]
    if r["code"] != 0:
        tail = [l for l in r["log"].strip().splitlines() if l.strip()][-2:]
        res["error"] = "the app exited %s: %s" % (r["code"], " / ".join(tail))
    san = SAN_ERR.search(r["log"])
    if san:
        res["error"] = (res["error"] + "; " if res["error"] else "") + san.group(1)
    m = re.search(r"script: (UNTIL\S*) NOT MET after \d+ ticks", r["log"])
    if m and not res["error"]:
        res["error"] = "the game never got there: %s" % m.group(0)
    if r["missing"] and not res["error"]:
        res["error"] = "no picture %s (the app stopped early)" % ", ".join(r["missing"])
    if res["error"]:
        return
    if any(c["type"] == "cover" for c in case.get("checks", [])):
        # (the same run with nothing drawn over the game's picture: cover_check)
        r2 = look.run(tag, state, "\n".join(script), out=os.path.join(workdir, "uncovered"), settings=case.get("settings"), save=case.get("save"), raw=False,
                      timeout=case.get("timeout", args.timeout), env_extra=dict(env, RETRODS_NO_COVERS="1"), app=app, logos=cache,
                      every_frame=case.get("every_frame", False))
        r["uncovered"] = r2["windows"]
    for chk in case.get("checks", []):
        try:
            ok, what = check(r, chk)
        except Exception as e:   # a bad check (a shot's name, a rect) is a failure, not a crash
            ok, what = False, "the check couldn't run: %s" % e
        res["checks"].append((chk.get("what", chk["type"]), ok, what))
    shots = case.get("golden", [n for n in r["windows"] if n != "soak-end"])
    for shot in shots:
        if shot not in r["windows"]:
            res["goldens"].append((shot, False, "no such picture in the run"))
            continue
        have = r["windows"][shot]
        if args.update:
            dst = golden_path(args, case, shot)
            os.makedirs(os.path.dirname(dst), exist_ok=True)
            have.save(dst)
            res["goldens"].append((shot, True, "approved"))
        else:
            res["goldens"].append((shot,) + compare_golden(case, args, shot, have, workdir))


def subst(s, case, workdir):
    return s.replace("{data}", games.game_data(case["game"])).replace("{alldata}", games.data_dir()).replace("{out}", workdir).replace("{repo}", ROOT)


def run_harness(case, args, workdir, res):
    tag = case["game"]
    rom = games.rom(tag)
    lines = [subst(l, case, workdir) for l in case["harness"]]
    for l in lines:
        m = re.match(r"load (\S+)", l)
        if m and not os.path.exists(m.group(1)):
            res["error"] = "no state %s%s" % (m.group(1), " (%s)" % case["made_by"] if case.get("made_by") else "")
            return
    script = os.path.join(workdir, "harness.txt")
    with open(script, "w") as f:
        f.write("\n".join(lines) + "\n")
    asan = case.get("sanitize") and os.path.exists(HARNESS_ASAN)
    if case.get("sanitize"):
        res["notes"].append("with the sanitizers" if asan else "NO sanitizers (make tools-asan)")
    core = PSX_CORE if games.GAMES[tag][5] == "psx" else CORE
    env = dict(os.environ, ASAN_OPTIONS="detect_leaks=0")
    if games.bios_dir():
        env["RETRODS_BIOS_DIR"] = games.bios_dir()
    if case.get("save"):
        env["RETRODS_SAVE"] = case["save"] if os.path.exists(case["save"]) else os.path.join(games.game_data(tag), case["save"])
    env.update({k: subst(v, case, workdir) for k, v in case.get("env", {}).items()})
    try:
        p = subprocess.run([HARNESS_ASAN if asan else HARNESS, core, rom, workdir, script], capture_output=True, text=True,
                           errors="replace", env=env, timeout=case.get("timeout", args.timeout))
    except subprocess.TimeoutExpired:
        res["error"] = "timed out after %d s" % case.get("timeout", args.timeout)
        return
    res["log"] = p.stdout + p.stderr
    san = SAN_ERR.search(res["log"])
    if p.returncode != 0 or san:
        res["error"] = "the harness exited %d%s" % (p.returncode, ": " + san.group(1) if san else "")
        return
    for e in case.get("expect_log", []):
        ok = re.search(e, res["log"], re.M) is not None
        res["checks"].append(("says /%s/" % e, ok, "shown" if ok else "not shown"))
    for e in case.get("never_log", []):
        m = re.search(e, res["log"], re.M)
        res["checks"].append(("never says /%s/" % e, m is None, "shown: %r" % m.group(0) if m else "not shown"))


def run_check(case, args, workdir, res):
    """one of check_games.py's checks, in a process of its own: its report
    lines are the case's checks"""
    cmd = [sys.executable, os.path.join(ROOT, "tools", "check_games.py"), "--only", case["check"], "--out", workdir, "--data", games.data_dir()]
    for tag, g in games.GAMES.items():
        r = games.rom(tag)
        if r:
            cmd += [g[6], r]
    env = dict(os.environ, RETRODS_SOAKS=args.soaks)   # (its soaks, ff6soak: short or full, #96)
    if "part" in case:
        # (a long check split into cases that run side by side, #106: "part": [k, n], its k-th share of n)
        env["RETRODS_CHECK_PART"] = "%d/%d" % tuple(case["part"])
    try:
        p = subprocess.run(cmd, capture_output=True, text=True, errors="replace", timeout=case.get("timeout", args.timeout), env=env)
    except subprocess.TimeoutExpired:
        res["error"] = "timed out after %d s" % case.get("timeout", args.timeout)
        return
    res["log"] = p.stdout + p.stderr
    n = 0
    for m in re.finditer(r"^(\S+)\s+(ok|FAIL)\s+(.*)$", p.stdout, re.M):
        if m.group(1) != case["check"]:
            continue
        only = case.get("only")   # (a check that covers several things: the lines this case is about)
        if only and not re.search(only, m.group(3)):
            continue
        n += 1
        res["checks"].append((m.group(3)[:200], m.group(2) == "ok", "ok" if m.group(2) == "ok" else "FAILED"))
    if not n:
        res["error"] = "check_games.py %s reported nothing%s" % (case["check"], ": " + p.stdout.strip().splitlines()[-1] if p.stdout.strip() else "")


def evaluate(case, args):
    workdir = os.path.join(args.work, case["id"])
    os.makedirs(workdir, exist_ok=True)
    t0 = time.time()
    res = {"case": case, "dir": workdir, "checks": [], "goldens": [], "error": None, "log": "", "notes": [], "skipped": None}
    tag = case["game"]
    need = [t for t in case.get("needs", [tag])]
    lacking = [t for t in need if not games.rom(t)]
    if lacking:
        res["skipped"] = "no %s ROM here" % ", ".join(lacking)
    else:
        try:
            {"app": run_app, "harness": run_harness, "check": run_check}[case["kind"]](case, args, workdir, res)
        except SystemExit as e:
            res["error"] = str(e)
        except Exception as e:
            res["error"] = "could not run: %s" % e
    res["secs"] = time.time() - t0
    res["ok"] = not res["error"] and all(c[1] for c in res["checks"]) and all(g[1] is not False for g in res["goldens"])
    res["missing"] = any(g[1] is None for g in res["goldens"])
    if args.verbose:
        print("%s %-34s %5.1fs" % ("skip" if res["skipped"] else "ok  " if res["ok"] and not res["missing"] else "new " if res["ok"] else "FAIL", case["id"], res["secs"]), flush=True)
    return res


def write_report(results, outdir):
    os.makedirs(outdir, exist_ok=True)
    rows = []
    for r in results:
        c = r["case"]
        cdir = os.path.join(outdir, c["id"])
        if os.path.exists(cdir):
            shutil.rmtree(cdir)
        if os.path.isdir(r["dir"]):
            shutil.copytree(r["dir"], cdir, ignore=shutil.ignore_patterns("*.bmp", "*.state", "*.ram", "*.vram", "*.srm", "*.sfc", "cache"))
        else:
            os.makedirs(cdir)
        with open(os.path.join(cdir, "log.txt"), "w") as f:
            f.write(r.get("log", ""))
        status = "skip" if r["skipped"] else "pass" if r["ok"] and not r["missing"] else "new" if r["ok"] else "FAIL"
        items = []
        if r["skipped"]:
            items.append("<li class=miss>skipped: %s</li>" % html.escape(r["skipped"]))
        if r["error"]:
            items.append("<li class=bad>%s</li>" % html.escape(r["error"]))
        for what, ok, seen in r["checks"]:
            items.append("<li class=%s>%s: %s</li>" % ("ok" if ok else "bad", html.escape(what), html.escape(seen)))
        pics = []
        for shot, ok, seen in r["goldens"]:
            cls = "ok" if ok else ("miss" if ok is None else "bad")
            items.append("<li class=%s>picture <b>%s</b>: %s</li>" % (cls, html.escape(shot), html.escape(seen)))
        for f in sorted(os.listdir(cdir)):
            if f.endswith(".png"):
                pics.append("<figure><a href='%s/%s'><img src='%s/%s'></a><figcaption>%s</figcaption></figure>" % (c["id"], f, c["id"], f, f[:-4]))
        rows.append((status, "<section class=%s><h2>%s <small>%s · %s · %s · %.1f s%s</small></h2><p><b>Expect:</b> %s</p><ul>%s</ul>%s<p><a href='%s/log.txt'>log</a></p></section>" % (
            status.lower(), html.escape(c["id"]), html.escape(games.GAMES[c["game"]][0]), " ".join(c.get("rules", [])), status, r["secs"],
            " · " + html.escape(", ".join(r["notes"])) if r["notes"] else "", html.escape(c.get("expect", "")), "".join(items), "".join(pics), c["id"])))
    order = {"FAIL": 0, "new": 1, "skip": 2, "pass": 3}
    rows.sort(key=lambda x: order[x[0]])
    fails = sum(1 for r in results if not r["ok"])
    page = """<!doctype html><meta charset=utf-8><title>RetroDS scenario suite</title>
<style>body{font:14px system-ui;margin:16px;background:#111;color:#ddd}section{border-top:1px solid #444;padding:8px 0}
.fail h2{color:#f66}.new h2{color:#fb5}.ok{color:#7c7}.bad{color:#f66}.miss{color:#fb5}img{max-width:360px;border:1px solid #444}
figure{display:inline-block;margin:4px;vertical-align:top}small{font-weight:normal;color:#999}a{color:#8bf}</style>
<h1>RetroDS scenario suite: %d of %d cases pass</h1>%s""" % (len(results) - fails, len(results), "".join(r[1] for r in rows))
    with open(os.path.join(outdir, "index.html"), "w") as f:
        f.write(page)


TIMES = os.path.join(ROOT, "build", "regress-times.json")   # each case's seconds in the last run that had it


def recorded_times(root=ROOT):
    """{case: seconds}: this worktree's last runs, with the cases it hasn't
    run taken from the repository's other worktrees (#99: a fresh worktree's
    first run ordered by the times measured elsewhere, not by guesses)"""
    out = {}
    for d in stamp_dirs(root):
        try:
            got = json.load(open(os.path.join(os.path.dirname(d), "regress-times.json")))
        except (OSError, ValueError):
            continue
        for k, v in got.items():
            out.setdefault(k, v)
    return out


def expected_secs(case, times=None):
    """how long a case should take: its last run's time (recorded_times),
    else a guess by its kind (a soak minutes, a check a minute or so, an app
    case less)"""
    if times is None:
        if not hasattr(expected_secs, "times"):
            expected_secs.times = recorded_times()
        times = expected_secs.times
    if time_key(case) in times:
        return times[time_key(case)]
    if time_key(case) != case["id"]:
        return 30
    return 300 if case.get("slow") else 90 if case["kind"] == "check" else 40


# the checks (tools/check_games.py) that are soaks: each reads RETRODS_SOAKS
# for its short and full lengths (tools/suite_check.py looks)
SOAK_CHECKS = ["ff6soak"]


def is_soak(case):
    return "soak" in case or case.get("check") in SOAK_CHECKS


def time_key(case):
    """a case's name in the times file: a short soak's apart from its whole run's"""
    return case["id"] + (":short" if is_soak(case) and SOAKS[0] == "short" else "")


SOAKS = ["full"]   # (this run's --soaks, for time_key)


def save_times(results):
    try:
        times = json.load(open(TIMES))   # (this worktree's own: the others' stay theirs)
    except (OSError, ValueError):
        times = {}
    times.update({time_key(r["case"]): round(r["secs"], 1) for r in results if not r["skipped"] and not r["error"]})
    try:
        os.makedirs(os.path.dirname(TIMES), exist_ok=True)
        with open(TIMES, "w") as f:
            json.dump(times, f, indent=0, sort_keys=True)
    except OSError:
        pass


def git(*a):
    return subprocess.run(["git", "-C", ROOT] + list(a), capture_output=True, text=True).stdout.strip()


def stamp_rank(scope):
    """how much of the suite a run's scope covered: 3 the whole suite, 2 the
    games a change touches, 1 a quick run (#106: --quick, or every game with
    short soaks: before a Duo build, not a pull request), 0 a hand-picked
    part or one without the slow cases"""
    if "without the slow cases" in scope or scope.startswith("partial"):
        return 0
    if scope.endswith(", quick") or scope.startswith("full, short soaks"):
        return 1
    return 3 if scope == "full" else 2 if scope.startswith("changed since") else 0


def stamp_kind(scope):
    """a stamp's kind (#106): "full" for what a pull request takes (the whole
    suite, or the games a change touches as scripts/pr-check.sh runs them),
    "quick" for a run that's enough for a Duo build, "partial" otherwise"""
    return {3: "full", 2: "full", 1: "quick"}.get(stamp_rank(scope), "partial")


def stamp_replaces(old, new):
    """a new passing run's stamp replaces the commit's old one unless the old
    covered more (a --fast or partial run after a full pass once took the
    full pass's stamp away, and scripts/verified.sh refused the commit)"""
    return stamp_rank(new) >= stamp_rank(old)


def write_stamp(results, scope, secs):
    """build/verified/<commit>: this commit's passing run (A8: the build and
    install scripts look for it). Only for a clean tree: a dirty one isn't a commit."""
    dirty = git("status", "--porcelain")
    head = git("rev-parse", "HEAD")
    if dirty:
        return "no stamp: the tree has uncommitted changes (commit, then run again)"
    d = os.path.join(ROOT, "build", "verified")
    os.makedirs(d, exist_ok=True)
    if os.path.exists(os.path.join(d, head)):
        try:
            old = json.load(open(os.path.join(d, head))).get("scope", "")
        except ValueError:
            old = ""
        if not stamp_replaces(old, scope):
            return "stamp kept: this commit already has a wider passing run (%s); this one was %s" % (old, scope)
    with open(os.path.join(d, head), "w") as f:
        json.dump({"commit": head, "when": time.strftime("%Y-%m-%d %H:%M:%S"), "scope": scope, "kind": stamp_kind(scope), "seconds": round(secs, 1),
                   "cases": [r["case"]["id"] for r in results if not r["skipped"]],
                   "skipped": {r["case"]["id"]: r["skipped"] for r in results if r["skipped"]}}, f, indent=1)
    return "stamp: build/verified/%s (%s; %s)" % (head[:10], stamp_kind(scope), scope)


def stamp_dirs(root=ROOT):
    """where a commit's stamp may be: this worktree's build/verified first,
    then the same folder in the repository's other worktrees. The suite's
    pass belongs to the commit, wherever it ran (the worktrees share the
    ROMs, the test data and the goldens beside them): after a fast-forward
    the commit verified in one worktree was "unverified" in the other."""
    dirs = [os.path.join(root, "build", "verified")]
    out = subprocess.run(["git", "-C", root, "worktree", "list", "--porcelain"], capture_output=True, text=True).stdout
    for line in out.split("\n"):
        d = os.path.join(line[9:], "build", "verified") if line.startswith("worktree ") else None
        if d and os.path.isdir(d) and os.path.realpath(d) not in [os.path.realpath(x) for x in dirs]:
            dirs.append(d)
    return dirs


def find_stamp(commit, dirs):
    """a commit's stamp among dirs: (path, its contents) of the widest run, the first folder's on a tie; (None, None)"""
    best = (None, None)
    for d in dirs:
        path = os.path.join(d, commit)
        if not os.path.exists(path):
            continue
        try:
            got = json.load(open(path))
        except ValueError:
            continue
        if best[0] is None or stamp_rank(got.get("scope", "")) > stamp_rank(best[1].get("scope", "")):
            best = (path, got)
    return best


def carry_stamp(root=ROOT):
    """Gives HEAD a stamp in this worktree when the suite's pass is already
    known for it, without a run:

    - the same commit was stamped in another worktree of the repository
      (stamp_dirs): its stamp is copied here, saying where it was found;
    - the commit changes nothing the suite runs (a hook, the wiki, the
      Android build scripts: regress_changed.py's NO_EFFECT), so it has no
      run of its own: it carries the stamp of the nearest ancestor that has
      one (in any worktree), when everything changed between that ancestor
      and HEAD is something the suite doesn't run. The copy says which
      commit the run was on.

    scripts/verified.sh refused such commits until a full run. Returns (the
    stamp's path or None, a line to print)."""
    import regress_changed

    def g(*a):
        return subprocess.run(["git", "-C", root] + list(a), capture_output=True, text=True).stdout.strip()

    d = os.path.join(root, "build", "verified")
    head = g("rev-parse", "HEAD")
    if not head:
        return None, "no stamp carried: not a git checkout"
    if os.path.exists(os.path.join(d, head)):
        return os.path.join(d, head), "stamp: this commit has its own"
    dirs = stamp_dirs(root)

    def keep(old, line):
        os.makedirs(d, exist_ok=True)
        with open(os.path.join(d, head), "w") as f:
            json.dump(old, f, indent=1)
        return os.path.join(d, head), line

    path, old = find_stamp(head, dirs[1:])
    if path:
        wt = os.path.dirname(os.path.dirname(os.path.dirname(path)))
        old["found_in"] = wt
        return keep(old, "stamp found in %s (%s): the suite passed on this commit there" % (os.path.basename(wt), old.get("scope", "")))
    best, why = None, "no stamp carried: no commit before this one has a stamp"
    for anc in g("rev-list", "-n", "300", "HEAD").split()[1:]:
        path, old = find_stamp(anc, dirs)
        if not path:
            continue
        files = [f for f in g("diff", "--name-only", "--no-renames", anc, head).split("\n") if f]
        if not regress_changed.runs_nothing(files):
            if not best:
                run = [f for f in files if not regress_changed.runs_nothing([f])]
                why = "no stamp carried: since %s (the last commit the suite passed on) %s changed, which the suite runs" % (
                    anc[:10], ", ".join(run[:4]) + (" and %d more" % (len(run) - 4) if len(run) > 4 else ""))
            break
        # (the nearest stamp, unless one further back, still with nothing run in between, was a wider run)
        if not best or stamp_rank(old.get("scope", "")) > stamp_rank(best[1].get("scope", "")):
            best = (anc, old, files)
    if not best:
        return None, why
    anc, old, files = best
    old.update({"commit": head, "carried_from": old.get("carried_from") or anc, "carried_when": time.strftime("%Y-%m-%d %H:%M:%S"), "carried_over": files})
    return keep(old, "stamp carried from %s (%s): nothing the suite runs changed since (%s)" % (
        old["carried_from"][:10], old.get("scope", ""), ", ".join(files) or "no file"))


def self_test_carry():
    """carry_stamp on a throwaway repository: (what, ok) for each check"""
    import regress_changed
    out = []
    for files, want in ((["tools/hooks/stop_check.py"], True), (["CLAUDE.md", "docs/TESTING.md", "wiki/Home.md"], True), ([], True),
                        (["src/ff6.c"], False), (["docs/games/final-fantasy-vi.md"], False), (["tests/regress/sm.json"], False),
                        (["tools/regress.py"], False), (["tools/hooks/stop_check.py", "Makefile"], False), (["scripts/verified.sh"], False)):
        out.append(("runs_nothing(%s) is %s" % (files, want), regress_changed.runs_nothing(files) == want))
    tmp = tempfile.mkdtemp(prefix="retrods-carry-")
    try:
        def g(*a):
            return subprocess.run(["git", "-C", tmp, "-c", "user.name=t", "-c", "user.email=t@t", "-c", "commit.gpgsign=false"] + list(a),
                                  capture_output=True, text=True).stdout.strip()

        def commit(path, text):
            os.makedirs(os.path.dirname(os.path.join(tmp, path)), exist_ok=True)
            with open(os.path.join(tmp, path), "w") as f:
                f.write(text)
            g("add", "-A")
            g("commit", "-q", "-m", path)
            return g("rev-parse", "HEAD")

        def stamp(c):
            return os.path.join(tmp, "build", "verified", c)

        g("init", "-q")
        with open(os.path.join(tmp, ".gitignore"), "w") as f:
            f.write("build/\n")
        a = commit("src/game.c", "1")
        os.makedirs(os.path.join(tmp, "build", "verified"))
        json.dump({"commit": a, "scope": "full", "cases": ["x"]}, open(stamp(a), "w"))
        b = commit("tools/hooks/stop_check.py", "1")
        path, _ = carry_stamp(tmp)
        got = json.load(open(stamp(b))) if os.path.exists(stamp(b)) else {}
        out.append(("a hook-only commit carries its parent's stamp", path == stamp(b) and got.get("carried_from") == a and got.get("commit") == b
                    and got.get("scope") == "full" and got.get("carried_over") == ["tools/hooks/stop_check.py"]))
        c = commit("CLAUDE.md", "1")
        path, _ = carry_stamp(tmp)
        got = json.load(open(stamp(c))) if os.path.exists(stamp(c)) else {}
        out.append(("a second such commit carries it on, naming the run's own commit", got.get("carried_from") == a and got.get("commit") == c))
        d = commit("src/game.c", "2")
        path, why = carry_stamp(tmp)
        out.append(("a commit that changes src/ carries nothing", path is None and not os.path.exists(stamp(d)) and "src/game.c" in why))
        e = commit("wiki/Home.md", "1")
        path, why = carry_stamp(tmp)
        out.append(("nor does a wiki commit on top of it (src/ changed since the last stamp)", path is None and not os.path.exists(stamp(e))))
        json.dump({"commit": e, "scope": "partial: sm", "cases": ["x"]}, open(stamp(e), "w"))
        f2 = commit("README.md", "1")
        carry_stamp(tmp)
        got = json.load(open(stamp(f2))) if os.path.exists(stamp(f2)) else {}
        out.append(("a carried stamp keeps its run's scope (a partial run stays partial)", got.get("scope") == "partial: sm"))
        json.dump({"commit": e, "scope": "full", "cases": ["x"]}, open(stamp(e), "w"))
        f3 = commit("wiki/Home.md", "2")
        carry_stamp(tmp)
        got = json.load(open(stamp(f3))) if os.path.exists(stamp(f3)) else {}
        out.append(("a wider run further back wins over a nearer, narrower one", got.get("scope") == "full" and got.get("carried_from") == e))
        h = commit("docs/games/super-metroid.md", "1")
        path, _ = carry_stamp(tmp)
        out.append(("a game's rules page carries nothing (the suite reads it)", path is None and not os.path.exists(stamp(h))))
        # another worktree of the same repository: the stamps are looked up across them
        json.dump({"commit": h, "scope": "full", "cases": ["x"]}, open(stamp(h), "w"))
        other = tmp + "-other"
        g("worktree", "add", "-q", other, h)
        path, _ = carry_stamp(other)
        mine = os.path.join(other, "build", "verified", h)
        got = json.load(open(mine)) if os.path.exists(mine) else {}
        out.append(("a commit stamped in one worktree is stamped in another (found, copied, saying where)",
                    path == mine and got.get("scope") == "full" and got.get("found_in") == tmp and "carried_from" not in got))
        subprocess.run(["git", "-C", other, "-c", "user.name=t", "-c", "user.email=t@t", "commit", "-q", "--allow-empty", "-m", "empty"], capture_output=True)
        with open(os.path.join(other, "CHANGELOG.md"), "w") as f:
            f.write("1")
        subprocess.run(["git", "-C", other, "add", "-A"], capture_output=True)
        subprocess.run(["git", "-C", other, "-c", "user.name=t", "-c", "user.email=t@t", "commit", "-q", "-m", "changelog"], capture_output=True)
        os.remove(mine)
        k = subprocess.run(["git", "-C", other, "rev-parse", "HEAD"], capture_output=True, text=True).stdout.strip()
        path, _ = carry_stamp(other)
        mine = os.path.join(other, "build", "verified", k)
        got = json.load(open(mine)) if os.path.exists(mine) else {}
        out.append(("a changelog commit there carries the stamp its ancestor has in the first worktree", got.get("carried_from") == h and got.get("commit") == k))
        with open(os.path.join(other, "src", "game.c"), "w") as f:
            f.write("3")
        subprocess.run(["git", "-C", other, "add", "-A"], capture_output=True)
        subprocess.run(["git", "-C", other, "-c", "user.name=t", "-c", "user.email=t@t", "commit", "-q", "-m", "src"], capture_output=True)
        path, _ = carry_stamp(other)
        out.append(("a src/ commit there finds and carries nothing", path is None))
    finally:
        shutil.rmtree(tmp, ignore_errors=True)
        shutil.rmtree(tmp + "-other", ignore_errors=True)
    return out


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("only", nargs="*", help="games' tags, case ids or globs")
    ap.add_argument("--data", default=None)
    ap.add_argument("--golden", default=None)
    ap.add_argument("--report", default=os.path.join(ROOT, "build", "regress"))
    ap.add_argument("--update", action="store_true", help="save the current pictures as the goldens")
    ap.add_argument("--list", action="store_true")
    ap.add_argument("--uncovered", action="store_true")
    ap.add_argument("--prune", action="store_true")
    ap.add_argument("--changed", nargs="?", const="auto", metavar="BASE")
    ap.add_argument("--fast", action="store_true", help="leave out the cases marked slow")
    ap.add_argument("--soaks", choices=("short", "full"), default=None,
                    help="the soaks whole, or their first seconds (default: short for a --changed run of some games, full otherwise)")
    ap.add_argument("--quick", action="store_true",
                    help="short soaks whatever the scope; its stamp is marked quick: enough for a Duo build, not a pull request (#106)")
    ap.add_argument("-j", "--jobs", dest="j", type=int, default=max(1, (os.cpu_count() or 2) - 1),
                    help="cases run side by side (default: the cores less one; 1: one after another)")
    ap.add_argument("--timeout", type=int, default=600)
    ap.add_argument("--json", metavar="FILE")
    ap.add_argument("--no-stamp", action="store_true")
    ap.add_argument("-v", "--verbose", action="store_true", help="print each case as it ends")
    ap.add_argument("--self-test", action="store_true", help="check the runner's own rules (the stamp's) and stop")
    ap.add_argument("--carry-stamp", action="store_true", help="give this commit its stamp from another worktree, or the stamp of the last commit the suite passed on if nothing the suite runs changed since (scripts/verified.sh does this)")
    args = ap.parse_args()
    if args.self_test:
        want = [("full", "full, without the slow cases", False), ("full", "partial: sm", False), ("full", "changed since abc: sm", False),
                ("changed since abc: sm", "partial: sm", False), ("changed since abc: sm", "full", True), ("partial: sm", "full", True),
                ("full", "full", True), ("", "partial: sm", True), ("full, without the slow cases", "changed since abc: sm", True),
                ("changed since abc: sm, short soaks", "changed since abc: sm", True), ("full", "changed since abc: sm, short soaks", False),
                ("changed since abc: sm, short soaks", "full", True),
                # (#106: a quick stamp never takes a full one's place, and a full run replaces it)
                ("full", "full, short soaks, quick", False), ("changed since abc: sm, short soaks", "full, short soaks, quick", False),
                ("full, short soaks, quick", "changed since abc: sm, short soaks", True), ("full, short soaks, quick", "full", True),
                ("partial: sm", "full, short soaks, quick", True), ("full, short soaks, quick", "full, without the slow cases", False)]
        kinds = [("full", "full"), ("changed since abc: sm, short soaks", "full"), ("full, short soaks, quick", "quick"),
                 ("changed since abc: sm, short soaks, quick", "quick"), ("full, short soaks", "quick"), ("partial: sm", "partial"),
                 ("full, without the slow cases", "partial")]
        bad_kinds = [(sc, k) for sc, k in kinds if stamp_kind(sc) != k]
        print("self-test: the stamp's kind, %d cases, %s" % (len(kinds), "ok" if not bad_kinds else "WRONG for %s" % bad_kinds))
        bad = [(o, n) for o, n, r in want if stamp_replaces(o, n) != r]
        print("self-test: the stamp's rule, %d cases, %s" % (len(want), "ok" if not bad else "WRONG for %s" % bad))
        carry = self_test_carry()
        wrong = [what for what, ok in carry if not ok]
        print("self-test: a stamp carried over commits the suite doesn't run and across worktrees, %d cases, %s" % (len(carry), "ok" if not wrong else "WRONG: %s" % "; ".join(wrong)))
        # (#103: the pause menu alone, every game with short soaks; with the loop or shared code, every game whole)
        import regress_changed
        places = [(["src/pause_menu.c"], ["menu"]), (["src/smmap.c", "src/pause_menu.c"], ["sm", "menu"]), (["src/pause_menu.c", "src/game.c"], None),
                  (["src/pause_menu.h"], None), (["src/game.c"], None), (["src/smmap.c"], ["sm"]), (["src/pause_menu.c", "README.md"], ["menu"])]
        misplaced = [(f, regress_changed.place(f)[0]) for f, t in places if regress_changed.place(f)[0] != t]
        # (the menu's cases: one opening it, and each game's fresh boot and soak)
        mc = regress_changed.menu_cases()
        need = ["app-haptics-pause-menu"] + ["%s-fresh-boot" % g for g in regress_changed.OWN] + ["%s-soak" % g for g in regress_changed.OWN if g != "ff6"] + ["ff6-check-soak"]
        misplaced += [("menu_cases()", "without %s" % i) for i in need if i not in mc]
        print("self-test: which games a change runs, %d cases, %s" % (len(places) + len(need), "ok" if not misplaced else "WRONG for %s" % misplaced))
        wrong += ["placed %s as %s" % m for m in misplaced]
        hook = subprocess.run([sys.executable, os.path.join(ROOT, "tools", "hooks", "stop_check.py"), "--self-test"], capture_output=True, text=True)
        print((hook.stdout + hook.stderr).strip())
        return 1 if bad or bad_kinds or wrong or hook.returncode else 0
    if args.carry_stamp:
        path, line = carry_stamp()
        print(line)
        return 0 if path else 1
    if args.data:
        os.environ["RETRODS_DATA"] = os.path.abspath(args.data)
    args.golden = os.path.abspath(args.golden or os.path.join(games.data_dir(), "golden"))
    scope = "full"
    if args.changed:
        import regress_changed
        tags, reasons, base = regress_changed.select(None if args.changed == "auto" else args.changed)
        print("changed since %s:" % base[:10])
        for r in reasons:
            print("  " + r)
        print("games: %s\n" % ("all (shared code changed)" if tags is None else " ".join(tags) or "none"))
        if tags is not None:
            if not tags:
                print("Nothing to run: no change touches a game.")
                tags = ["-"]
            # ("menu": the pause menu's cases, #103)
            args.only = (args.only or []) + [t for t in tags if t != "menu"] + (regress_changed.menu_cases() if "menu" in tags else [])
            scope = "changed since %s: %s" % (base[:10], " ".join(tags))
    elif args.only:
        scope = "partial: " + " ".join(args.only)
    if args.quick:
        args.soaks = "short"   # (#106: every game's soaks short too, before a Duo build)
    if args.soaks is None:
        # (#96: a pull request touching some games runs their soaks' first
        # seconds; every game, --full and a release the whole soaks)
        args.soaks = "short" if scope.startswith("changed since") else "full"
    SOAKS[0] = args.soaks
    print("soaks: %s" % args.soaks)
    if args.soaks == "short":
        scope += ", short soaks"
    if args.quick:
        scope += ", quick"
    if args.fast:
        scope = ("full" if scope == "full" else scope) + ", without the slow cases"
    cases = load_cases(args.only)
    if args.fast:
        cases = [c for c in cases if not c.get("slow")]
    if args.prune:
        want = set()
        for c in load_cases():
            want.add(os.path.join(args.golden, c["game"], c["id"]))
        gone = [d for d in glob.glob(os.path.join(args.golden, "*", "*")) if os.path.isdir(d) and d not in want]
        for d in gone:
            shutil.rmtree(d)
            print("removed", os.path.relpath(d, args.golden))
        print("%d unused goldens' folders removed" % len(gone))
        return 0
    if args.uncovered:
        allc, hand, n = load_cases(), by_hand(), 0
        covered = set()
        for c in allc:
            covered |= set(c.get("rules", []))
        handed = []
        for tag, g in games.GAMES.items():
            for rid, title, retired in rules_of(tag):
                if retired:
                    continue
                if rid in covered:
                    continue
                if rid in hand:
                    handed.append((rid, title, hand[rid]))
                    continue
                print("%-9s %-44s %s" % (rid, title[:44], g[3]))
                n += 1
        print("%d rules without a case" % n)
        if handed:
            print("\nChecked by hand or on the device only (tests/regress/*.json, by_hand):")
            for rid, title, why in handed:
                print("%-9s %-44s %s" % (rid, title[:44], why))
        fresh = [tag for tag in games.GAMES if not any(c["game"] == tag and c.get("fresh_boot") for c in allc)]
        if fresh:
            print("\nGames without a fresh-boot case: %s" % " ".join(fresh))
        return 0
    if args.list:
        for c in cases:
            print("%-34s %-8s %-7s %s  [%s]" % (c["id"], c["game"], c["kind"], c.get("expect", "")[:70], " ".join(c.get("rules", []))))
        print("%d cases" % len(cases))
        return 0
    if not cases:
        if args.changed:
            return 0
        sys.exit("no cases match %s" % " ".join(args.only))
    if args.update and not args.only:
        sys.exit("--update needs the cases to approve (a game, case ids or a glob), after looking at their pictures")
    for need, how in ((look.APP, "make"), (HARNESS, "make tools")):
        if not os.path.exists(need):
            sys.exit("%s not found: run %s (scripts/setup-host.sh once)" % (need, how))
    args.work = tempfile.mkdtemp(prefix="retrods-regress-")
    t0 = time.time()
    # the longest cases first (#94): in the cases' order a soak started last
    # kept the run going on one core for minutes; the report keeps their order
    order = sorted(range(len(cases)), key=lambda i: -expected_secs(cases[i]))
    with ThreadPoolExecutor(max_workers=args.j) as pool:
        done = dict(zip(order, pool.map(lambda i: evaluate(cases[i], args), order)))
    results = [done[i] for i in range(len(cases))]
    secs = time.time() - t0
    save_times(results)
    write_report(results, args.report)
    if args.json:
        json.dump([{"id": r["case"]["id"], "game": r["case"]["game"], "rules": r["case"].get("rules", []), "ok": r["ok"], "skipped": r["skipped"],
                    "error": r["error"], "secs": round(r["secs"], 1), "checks": [{"what": a, "ok": b, "seen": c} for a, b, c in r["checks"]],
                    "goldens": [{"shot": a, "ok": b, "seen": c} for a, b, c in r["goldens"]]} for r in results], open(args.json, "w"), indent=1)
    fails = [r for r in results if not r["ok"]]
    new = [r for r in results if r["ok"] and r["missing"]]
    skipped = [r for r in results if r["skipped"]]
    for r in results:
        c = r["case"]
        mark = "skip" if r["skipped"] else "ok  " if r["ok"] and not r["missing"] else "new " if r["ok"] else "FAIL"
        print("%s %-34s %5.1fs  %s%s" % (mark, c["id"], r["secs"], " ".join(c.get("rules", [])), "  (" + ", ".join(r["notes"]) + ")" if r["notes"] else ""))
        if r["skipped"]:
            print("       %s" % r["skipped"])
        if r["error"]:
            print("       %s" % r["error"])
        for what, ok, seen in r["checks"]:
            if not ok:
                print("       %s: %s" % (what, seen))
        for shot, ok, seen in r["goldens"]:
            if ok is not True:
                print("       picture %s: %s" % (shot, seen))
    shutil.rmtree(args.work, ignore_errors=True)
    print("\n%d of %d cases pass%s%s%s in %.0f s (host). Report: %s" % (
        len(results) - len(fails), len(results), " (goldens approved)" if args.update else "",
        ", %d with pictures not approved yet" % len(new) if new else "", ", %d skipped" % len(skipped) if skipped else "",
        secs, os.path.join(args.report, "index.html")))
    if not fails and not new and not args.update and not args.no_stamp:
        print(write_stamp(results, scope, secs))
    return 1 if fails or new else 0


if __name__ == "__main__":
    sys.exit(main())
