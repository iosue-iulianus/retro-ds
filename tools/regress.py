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
    tools/regress.py --changed [BASE]  what a change touches (since BASE: by default
                                       where this branch left origin/retrods, plus
                                       uncommitted changes), with short soaks: a
                                       game's own files that game, shared code the
                                       short set (the app's, the game page's and
                                       RetroAchievements' cases, each game's fresh
                                       boot, #215), the cores and the suite's own
                                       parts every game but the cases marked
                                       "heavy", a test tool its cases, docs nothing
    tools/regress.py --update CASE...  approve the cases' pictures as the goldens
                                       (look at them first: build/regress/index.html)
    tools/regress.py --prune           take cases that are gone out of the goldens' files
    tools/regress.py --import-goldens [CASE...]
                                       bring pictures approved the old way (a folder
                                       a case, DATA/golden) across, as they are

Goldens by hash (#147): an approved picture is kept in a store outside the
repository, named by the hash of its pixels (DATA/golden-store/ab/abcd....png),
and its hash in tests/golden/<cases file>.json, in the repository: {case:
{picture: hash}}. So a branch's approvals travel with the branch, merge
like any file and show in its pull request, and can't fail another branch
(one shared folder changed in place did). Nothing is ever taken out of the
store: a hash no branch names any more costs a file.

Options: --data DIR (test states and saves: $RETRODS_DATA, else
../test-data), --store DIR (default DATA/golden-store), --report DIR (default
build/regress: index.html with every case's pictures), -j/--jobs N (cases
side by side, the longest first: the cores less one by default), --json FILE,
--timeout S, --fast (leave out the cases marked heavy), --soaks short|full.

A case marked "heavy": true (the soaks, the longest checks) runs in the
heavy run (every case: no --changed), by name, and in a --changed run only
when the change names it: its game's own files, the pause menu's cases, a
test tool's. That keeps a pull request's check inside its budget
(scripts/pr-check.sh, docs/TESTING.md).

States, saves and the goldens' pictures are the games' data and live
outside the repo; a picture's hash is a fingerprint, and is in it.
A game whose ROM isn't here is skipped, and said so; a case whose state is
missing fails. Every run is deterministic (RETRODS_SYNC=1: logos, captures
and Yoshi's Island's art are made at the same ticks each time), so goldens
are compared exactly unless the case allows a tolerance.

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
DC_CORE = os.path.join(ROOT, "build", "host", "flycast_libretro.so")   # (#171: Dreamcast games)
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
            c["file"] = os.path.basename(path)   # (its goldens' hashes: tests/golden/<the same name>)
            c["kind"] = "check" if "check" in c else "harness" if "harness" in c else "app"
            cases.append(c)
    ids = [c["id"] for c in cases]
    dup = sorted({i for i in ids if ids.count(i) > 1})
    if dup:
        sys.exit("tests/regress: case ids used twice: %s" % " ".join(dup))
    if not patterns:
        return cases
    return [c for c in cases if named_by(c, patterns)]


def named_by(case, patterns):
    """a case is named by a game's tag, its id or a glob of ids"""
    return any(p == case["game"] or fnmatch.fnmatch(case["id"], p) for p in patterns)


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


def memory_check(run, chk):
    """the app's resident memory after each game it closed (main.c's
    log_memory, #166): taken a round at a time ("per_round" closes, every
    game once: their sizes differ), each round's lowest. After the first
    "settle" rounds (caches filling) the median of the last five rounds may
    be no more than "allow_mb" over the first settled round's: memory that
    keeps growing with every game opened fails, one high or low round at the
    end doesn't decide it (#209)"""
    mb = [float(x) for x in re.findall(r"^memory: ([\d.]+) MB resident after \d+ game", run["log"], re.M)]
    per, settle, allow = chk["per_round"], chk.get("settle", 3), chk["allow_mb"]
    rounds = [min(mb[i:i + per]) for i in range(0, len(mb) - per + 1, per)]
    last = 5
    if len(rounds) < settle + 1 + last:
        return False, "%d games closed, %d whole rounds (need %d)" % (len(mb), len(rounds), settle + 1 + last)
    end = sorted(rounds[-last:])[last // 2]
    rise = end - rounds[settle]
    peak = max(rounds[settle:]) - rounds[settle]
    return rise <= allow, "%d games closed in %d rounds: round %d's lowest %.1f MB, the last %d's median %.1f MB, %+.1f MB (allowed %.1f; the highest %+.1f); each round's: %s" % (
        len(mb), len(rounds), settle + 1, rounds[settle], last, end, rise, allow, peak, " ".join("%.0f" % x for x in rounds))


def run_ahead_check(run, chk):
    """Run-ahead (#135) changes the game's screen only. The case ran twice,
    the second time with run_ahead at "frames" (default 2): in every picture
    (or "shots") the second screen ("second": top or bottom) is pixel for
    pixel the first run's. "game": "leads" (default): the game's screen
    differs in at least one of them, or nothing ran ahead and nothing was
    checked; "same": it doesn't in any (the game holds the real frame
    there: its page says where)."""
    if "ahead" not in run:
        return False, "no second run with run-ahead"
    second = chk.get("second", "top")
    game = "bottom" if second == "top" else "top"
    shots = chk.get("shots", [n for n in run["windows"] if n != "soak-end"])
    bad, led = [], []
    for shot in shots:
        if shot not in run["ahead"] or shot not in run["windows"]:
            return False, "no picture %s in both runs" % shot
        a, b = run["windows"][shot].convert("RGB"), run["ahead"][shot].convert("RGB")
        if ImageChops.difference(screen_of(a, second), screen_of(b, second)).getbbox():
            bad.append(shot)
        if ImageChops.difference(screen_of(a, game), screen_of(b, game)).getbbox():
            led.append(shot)
    n = chk.get("frames", 2)
    if bad:
        return False, "the second screen differs with run-ahead %d in %s" % (n, ", ".join(bad))
    if chk.get("game", "leads") == "same":
        if led:
            return False, "the game's screen differs with run-ahead %d in %s (it should hold the real frame there)" % (n, ", ".join(led))
        return True, "both screens the same with run-ahead %d in %d picture(s): the game's screen holds the real frame" % (n, len(shots))
    if not led:
        return False, "the game's screen is the same with run-ahead %d in every picture: nothing ran ahead, so nothing was checked" % n
    return True, "the second screen the same with run-ahead %d in %d picture(s); the game's screen ahead in %s" % (n, len(shots), ", ".join(led))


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
    if t == "memory":
        return memory_check(run, chk)
    tol = chk.get("tol", 0)
    if t == "cover":
        return cover_check(run, chk, tol)
    if t == "run_ahead":
        return run_ahead_check(run, chk)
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


GOLDENS = os.path.join(ROOT, "tests", "golden")   # the approved pictures' hashes: a file for each cases file


def picture_hash(img):
    """a picture's fingerprint: the SHA-256 of its size and RGB pixels (not
    of its PNG file: the same pixels written by another Pillow are the same
    picture)"""
    img = img.convert("RGB")
    h = hashlib.sha256(("%dx%d:" % img.size).encode())
    h.update(img.tobytes())
    return h.hexdigest()


def golden_hashes(name, cache={}):
    """{case: {picture: hash}}: the approved pictures of a cases file
    (tests/golden/<name>); none yet: {}"""
    if name not in cache:
        try:
            cache[name] = json.load(open(os.path.join(GOLDENS, name)))
        except FileNotFoundError:
            cache[name] = {}
    return cache[name]


def write_goldens(changed, drop=()):
    """changed: {cases file: {case: {picture: hash}}}: each case's entry is
    replaced whole (a picture the case no longer takes goes with it); drop:
    (cases file, case) to take out. One picture a line, sorted, so two
    branches' approvals merge like any text and the same case approved
    twice is a plain conflict."""
    names = set(changed) | {f for f, _ in drop}
    for name in sorted(names):
        path = os.path.join(GOLDENS, name)
        try:
            have = json.load(open(path))
        except FileNotFoundError:
            have = {}
        have.update(changed.get(name, {}))
        for f, cid in drop:
            if f == name:
                have.pop(cid, None)
        os.makedirs(GOLDENS, exist_ok=True)
        with open(path, "w") as f:
            json.dump(have, f, indent=1, sort_keys=True)
            f.write("\n")
        golden_hashes(name).clear()
        golden_hashes(name).update(have)


def store_path(args, digest):
    return os.path.join(args.store, digest[:2], digest + ".png")


def store_put(args, digest, img=None, src=None):
    """keep a picture in the store under its hash (img, or the file src as
    it is). Never replaced: the same hash is the same picture. Written
    under a name of its own, then renamed: sessions share the store."""
    dst = store_path(args, digest)
    if os.path.exists(dst):
        return
    os.makedirs(os.path.dirname(dst), exist_ok=True)
    fd, tmp = tempfile.mkstemp(prefix=".", suffix=".png", dir=os.path.dirname(dst))
    os.close(fd)
    if src:
        shutil.copyfile(src, tmp)
    else:
        img.save(tmp, "PNG")
    os.chmod(tmp, 0o644)
    os.replace(tmp, dst)


def import_goldens(args, cases):
    """pictures approved the old way (OLD/<game>/<case>/<picture>.png, one
    folder shared by every worktree and changed in place) into the store and
    the hash files, as they are. The old folder is only read. For the move
    itself (#147), and for a branch cut before it: once it has retrods in,
    it brings across the cases it approved there."""
    got, n, where = {}, 0, []
    for c in cases:
        pngs = sorted(glob.glob(os.path.join(args.old_goldens, c["game"], c["id"], "*.png")))
        if not pngs:
            continue
        entry = {}
        for p in pngs:
            digest = picture_hash(Image.open(p))
            store_put(args, digest, src=p)
            entry[os.path.basename(p)[:-4]] = digest
            n += 1
        got.setdefault(c["file"], {})[c["id"]] = entry
        where.append(c["id"])
    write_goldens(got)
    print("%d pictures of %d cases brought across from %s: their hashes in tests/golden/ (%s), the pictures in %s" % (
        n, len(where), args.old_goldens, " ".join(sorted(got)) or "none", args.store))
    return 0


def compare_golden(case, args, shot, have, workdir):
    digest = golden_hashes(case["file"]).get(case["id"], {}).get(shot)
    if not digest:
        return None, "no golden yet (look at the picture, then --update %s)" % case["id"]
    if picture_hash(have) == digest:
        return True, "the same as the golden (%s)" % digest[:12]
    path = store_path(args, digest)
    if not os.path.exists(path):
        return False, "not the golden (%s), and its picture isn't in the store here (%s): nothing to compare with" % (digest[:12], args.store)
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
    for f in ("src/logo.c", "src/yi.c", "src/game_yi.c", "src/folders.c", "src/sotn.c", "src/disc.c", "src/profiles.c", "src/emu.c"):
        h.update(open(os.path.join(ROOT, f), "rb").read())
    for core in (CORE, PSX_CORE, DC_CORE):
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


# "Close game" in the pause menu's last box, and again to confirm (the
# bottom screen's fractions; a game opened from the list: app-game-switch)
CLOSE_GAME = "TAP:bottom:0.62,0.74"


def switch_script(case, n, dc=0):
    """the game-switch case's lines (#166): from the game list, each of its
    n games in turn started (X: A opens a game's page, #170), played "play" ticks, and closed through the
    pause menu's Close game (asked, then confirmed), the next one chosen
    (RIGHT); then back to the first (LEFT) for the next of "rounds" rounds.
    dc: how many of them are Dreamcast games, in a tab of their own after the
    others' (#194): R1 there, and R1 round to the first.
    The app logs its memory after each close (main.c's log_memory)."""
    s = case["switch"]
    lines, first = ["60 -"], n - dc
    for r in range(s.get("rounds", 40)):
        for i in range(n):
            # (the list's ticks are what's slow here: the PC's software renderer at the Duo's sizes)
            lines += ["+2 X", "+4 -", "+%d HOME" % s.get("play", 120), "+4 -", "+20 " + CLOSE_GAME, "+10 " + CLOSE_GAME, "+30 -"]
            if i < n - 1:
                lines += ["+2 R" if i == first - 1 else "+2 RIGHT", "+4 -"]
        if dc:
            lines += ["+2 LEFT", "+4 -"] * (dc - 1) + ["+2 R", "+4 -"]
        lines += ["+2 LEFT", "+4 -"] * (first - 1)
    return lines + ["+10 SHOT:switch-end"]


def before_files(case, b, home, out):
    """what a case's first run left, made ready for its second (#170, a game's page):
    "gallery": a screenshot (the first run's picture of both screens) and a stand-in clip (the PC
    can't record one) with its picture, the game's frame as the first run saved it with a state;
    "clips": more stand-in clips, each with its place in the video and its picture's size (#306);
    "touch": every file in the states folder given that time (seconds since 1970), so the dates
    the page shows are the same every run (with RETRODS_NOW in the case's env)."""
    st = os.path.join(home, "states")
    if b.get("gallery"):
        base = os.path.splitext(os.path.basename(games.rom(case["game"])))[0]
        shots = sorted(f for f in os.listdir(out) if f.endswith(".png"))
        frames = sorted(f for f in os.listdir(st) if f.endswith(".state.png"))
        if shots and frames:
            pics = os.path.join(home, "art", "clips")
            for d in (os.path.join(st, "screenshots"), os.path.join(st, "clips"), pics):
                os.makedirs(d, exist_ok=True)
            shutil.copy(os.path.join(out, shots[0]), os.path.join(st, "screenshots", base + "-20261201-153000.png"))
            clip = base + "-20261201-154500.mp4"
            with open(os.path.join(st, "clips", clip), "wb") as f:
                f.write(b"a stand-in for a clip\n")
            shutil.copy(os.path.join(st, frames[0]), os.path.join(pics, clip + ".png"))
            with open(os.path.join(pics, "lengths.cfg"), "w") as f:
                f.write("%s = 30\n" % clip)
            # "clips": [its place as lengths.cfg notes it, its picture's width, height], newest first
            for i, (place, w, h) in enumerate(b.get("clips", [])):
                name = base + "-20261130-1200%02d.mp4" % i
                path = os.path.join(st, "clips", name)
                with open(path, "wb") as f:
                    f.write(b"a stand-in for a clip\n")
                os.utime(path, (1796000000 - i * 60,) * 2)
                Image.open(os.path.join(st, frames[0])).convert("RGB").resize((w, h)).save(os.path.join(pics, name + ".png"))
                with open(os.path.join(pics, "lengths.cfg"), "a") as f:
                    f.write("%s = %s\n" % (name, place))
    if b.get("touch"):
        for root, _, files in os.walk(st):
            for f in files:
                os.utime(os.path.join(root, f), (b["touch"], b["touch"]))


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
            env.update(games.sanitizer_env(), RETRODS_CORE=CORE, RETRODS_PSX_CORE=PSX_CORE, RETRODS_DC_CORE=DC_CORE)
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
        env.update(RETRODS_CORE=CORE, RETRODS_PSX_CORE=PSX_CORE, RETRODS_DC_CORE=DC_CORE)
    if case.get("ra_offline"):
        # (RetroAchievements offline: Super Metroid's set and badges, games.ra_offline_env; #84)
        ra = games.ra_offline_env(signed_out=case["ra_offline"] == "signed_out")
        if not ra:
            res["error"] = "no RetroAchievements test data (%s/retroachievements)" % games.data_dir()
            return
        env.update(ra)
    env.update({k: subst(v, case, workdir) for k, v in case.get("env", {}).items()})
    state = case.get("state", "fresh")
    if state not in ("fresh", "list") and not games.state(tag, state):
        res["error"] = "no state %s in %s%s" % (state, games.game_data(tag), " (%s)" % case["made_by"] if case.get("made_by") else "")
        return
    # ("form": "chd": the game's disc as a .chd, games.form's, made from the
    # disc the first time; an earlier start, "before", is on the disc itself:
    # what was kept with one form found again with the other, #195)
    disc = None
    if case.get("form"):
        disc = games.form(tag, case["form"])
        if not disc:
            res["error"] = "no .%s of %s's disc (chdman makes it into %s/formats)" % (case["form"], tag, games.game_data(tag))
            return
    # ("no_logo_cache": the logos made in the run itself, not an earlier run's)
    cache = None if case.get("no_logo_cache") else logo_cache()
    home = None
    if case.get("before"):
        # an earlier start of the app in the same RetroDS folder (its states
        # folder and the cores' cache carry over; its saves don't): what a
        # later start must not find again ("before": {"save", "state", "script"})
        b = case["before"]
        home = os.path.join(workdir, "home")
        look.run(tag, b.get("state", "fresh"), "\n".join(b.get("script", ["200 SHOT:before"])), out=os.path.join(workdir, "before"),
                 save=b.get("save"), settings=b.get("settings"), timeout=case.get("timeout", args.timeout), env_extra=env, logos=cache, home=home, fill_discs=case.get("fill_discs"),
                 list_games=case.get("list_games"))
        before_files(case, b, home, os.path.join(workdir, "before"))
    # ("test_rom": the game is a made-up Super Nintendo ROM of that file name, a game RetroDS doesn't know,
    # and "test_logo" a made-up logo for it, the player's "own" or a "scraped" one; "test_patch": a made-up
    # patch beside the game's ROM, "title" or "stops": look.run's, #208)
    # ("more_games": the other games' ROMs, where found, in the game list too, as the theme check's list has)
    # ("fill_games": N placeholder games too, look.run's: a list longer than the screen, #140)
    # ("all": every game whose ROM or disc is here, the game-switch case's)
    others = [t for t in games.GAMES if t != tag] if case.get("more_games") == "all" else ("sm", "alttp", "yi", "ff6")
    extra = [x for x in (games.rom(t) for t in others if t != tag) if x] if case.get("more_games") else None
    if "switch" in case:
        script += switch_script(case, 1 + len(extra or []), sum(1 for t in others if t.startswith("dc") and games.rom(t)))
        res["notes"].append("%d games, %d rounds" % (1 + len(extra or []), case["switch"].get("rounds", 40)))
    # ("mock": "update": tools/update_mock.py answering as GitHub with a newer release, the
    # theme check's, "mock_notes" its release notes; "paced": at the game's own speed, for what
    # comes from another thread)
    settings, srv = dict(case.get("settings") or {}), None
    if case.get("mock") == "update":
        import theme_check
        srv, more = theme_check.start_mock("update", workdir, subst(case["mock_notes"], case, workdir) if case.get("mock_notes") else None)
        settings.update(more)
    if case.get("mock") == "no-answer":
        # (nothing on the network answers: a curl of this run's own, first in
        # its PATH, that reads what it's sent, then fails as the real one does
        # with no connection, #192)
        curl = os.path.join(workdir, "bin", "curl")
        os.makedirs(os.path.dirname(curl), exist_ok=True)
        with open(curl, "w") as f:
            f.write("#!/bin/sh\ncat >/dev/null\necho 'curl: (6) Could not resolve host' >&2\nprintf 000\nexit 6\n")
        os.chmod(curl, 0o755)
        env = dict(env, PATH=os.path.dirname(curl) + os.pathsep + os.environ["PATH"])
    try:
        r = look.run(tag, state, "\n".join(script), out=workdir, settings=settings, save=case.get("save"), raw=False,
                     timeout=case.get("timeout", args.timeout), env_extra=env, app=app, logos=cache,
                     every_frame=case.get("every_frame", False), home=home, extra_roms=extra,
                     fill_games=case.get("fill_games", 0), paced=case.get("paced", False), folders=case.get("folders"), disc=disc,
                     fill_discs=case.get("fill_discs"),
                     test_rom=case.get("test_rom"), test_logo=case.get("test_logo"), test_patch=case.get("test_patch"),
                     made_files=case.get("made_files"), list_games=case.get("list_games"))
    finally:
        if srv:
            srv.terminate()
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
        if chk["type"] == "run_ahead":
            # (the same run with frames run ahead: run_ahead_check)
            r3 = look.run(tag, state, "\n".join(script), out=os.path.join(workdir, "ahead"), settings=dict(case.get("settings") or {}, run_ahead=chk.get("frames", 2)),
                          save=case.get("save"), raw=False, timeout=case.get("timeout", args.timeout), env_extra=env, app=app, logos=cache,
                          every_frame=case.get("every_frame", False))
            r["ahead"] = r3["windows"]
            break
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
            digest = picture_hash(have)
            store_put(args, digest, img=have.convert("RGB"))
            same = golden_hashes(case["file"]).get(case["id"], {}).get(shot) == digest
            res["approved"][shot] = digest   # (written to tests/golden/ once every case has run: main)
            res["goldens"].append((shot, True, "approved (%s%s)" % (digest[:12], ", as before" if same else "")))
        else:
            res["goldens"].append((shot,) + compare_golden(case, args, shot, have, workdir))
    if not args.update:
        gone = [s for s in golden_hashes(case["file"]).get(case["id"], {}) if s not in shots]
        if gone:
            res["notes"].append("golden no longer taken: %s (--update drops it)" % ", ".join(gone))


def limit(case, args):
    """a harness or check case's time limit, seconds (an app case's is
    look.run's): RETRODS_TIMEOUT_SCALE times as long in the heavy run after
    a merge, which stands still while a pull request's check has the PC"""
    return int(case.get("timeout", args.timeout) * float(os.environ.get("RETRODS_TIMEOUT_SCALE", 1)))


def subst(s, case, workdir):
    return s.replace("{data}", games.game_data(case["game"])).replace("{alldata}", games.data_dir()).replace("{out}", workdir).replace("{repo}", ROOT)


def run_harness(case, args, workdir, res):
    tag = case["game"]
    rom = games.rom(tag)
    lines = [subst(l, case, workdir) for l in case["harness"]]
    for l in lines:
        m = re.match(r"load (\S+)", l)
        # (a state the script saves itself, in {out}, comes later)
        if m and not m.group(1).startswith(workdir + os.sep) and not os.path.exists(m.group(1)):
            res["error"] = "no state %s%s" % (m.group(1), " (%s)" % case["made_by"] if case.get("made_by") else "")
            return
    script = os.path.join(workdir, "harness.txt")
    with open(script, "w") as f:
        f.write("\n".join(lines) + "\n")
    asan = case.get("sanitize") and os.path.exists(HARNESS_ASAN)
    if case.get("sanitize"):
        res["notes"].append("with the sanitizers" if asan else "NO sanitizers (make tools-asan)")
    core = {"psx": PSX_CORE, "dreamcast": DC_CORE}.get(games.GAMES[tag][5], CORE)
    env = dict(os.environ, **games.sanitizer_env())
    if games.bios_dir():
        env["RETRODS_BIOS_DIR"] = games.bios_dir()
    if case.get("save"):
        env["RETRODS_SAVE"] = case["save"] if os.path.exists(case["save"]) else os.path.join(games.game_data(tag), case["save"])
    env.update({k: subst(v, case, workdir) for k, v in case.get("env", {}).items()})
    try:
        p = subprocess.run([HARNESS_ASAN if asan else HARNESS, core, rom, workdir, script], capture_output=True, text=True,
                           errors="replace", env=env, timeout=limit(case, args))
    except subprocess.TimeoutExpired:
        res["error"] = "timed out after %d s" % limit(case, args)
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
        p = subprocess.run(cmd, capture_output=True, text=True, errors="replace", timeout=limit(case, args), env=env)
    except subprocess.TimeoutExpired:
        res["error"] = "timed out after %d s" % limit(case, args)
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
    res = {"case": case, "dir": workdir, "checks": [], "goldens": [], "approved": {}, "error": None, "log": "", "notes": [], "skipped": None}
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
    for d in worktree_builds(root):
        try:
            got = json.load(open(os.path.join(d, "regress-times.json")))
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
    return 300 if case.get("heavy") else 90 if case["kind"] == "check" else 40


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


def worktree_builds(root=ROOT):
    """this worktree's build folder, then those of the repository's other
    worktrees (they share the ROMs and the test data beside them)"""
    dirs = [os.path.join(root, "build")]
    out = subprocess.run(["git", "-C", root, "worktree", "list", "--porcelain"], capture_output=True, text=True).stdout
    for line in out.split("\n"):
        d = os.path.join(line[9:], "build") if line.startswith("worktree ") else None
        if d and os.path.isdir(d) and os.path.realpath(d) not in [os.path.realpath(x) for x in dirs]:
            dirs.append(d)
    return dirs


def games_line(tags, scope):
    """what a --changed run runs, in a line (scripts/pr-check.sh reads it: suite_scope)"""
    if scope == "all":
        return "games: all%s" % (" (the heavy cases too of: %s)" % " ".join(tags) if tags else "")
    if scope == "short":
        return "games: the short set%s" % (" and %s" % " ".join(tags) if tags else "")
    return "games: %s" % (" ".join(tags) or "none")


def self_test():
    """the runner's own rules: which cases a change runs"""
    import regress_changed as rc
    # (what the change names, and the scope)
    places = [
        # a game's own files, a game's module row with its line on Help's list (#14)
        (["src/smmap.c"], ["sm"], ""), (["tools/checks_ff6.py", "tools/harness_yi.c"], ["ff6", "yi"], ""), (["tests/golden/sm.json"], ["sm"], ""),
        (["src/game_yi.c"], ["yi", "app-hints-follow-settings"], ""),
        # one a second game uses: both
        (["src/disc.c"], ["sotn", "drill", "cv", "ccr", "dc", "ra"], ""), (["src/game_sm.c"], ["sm", "alttp", "app-hints-follow-settings"], ""),
        # shared code: the short set (#215), with a game's own file that game too; a new source is compiled in
        (["src/game.c"], [], "short"), (["src/library.c", "src/modules.c", "Makefile"], [], "short"), (["src/ff6.c", "src/game.c"], ["ff6"], "short"),
        (["src/ra.c"], [], "short"), (["src/new_file.c"], [], "short"), (["src/i18n_data.c", "assets/i18n/retrods.pot", "assets/i18n/fr.po"], [], "short"),
        # what every game's cases stand on: every game, beside anything else
        (["src/emu.c"], [], "all"), (["scripts/cores/bsnes-memory.patch"], [], "all"), (["scripts/build-cores.sh", "src/game.c"], [], "all"),
        (["tools/regress.py"], [], "all"), (["tools/retrods-harness.c"], [], "all"), (["tools/check_lib.py", "tools/check_games.py"], [], "all"),
        (["src/emu.h", "src/library.c", "src/yi.c"], ["yi"], "all"), (["new_folder/file"], [], "all"),
        # a case file that is no game's: its own cases
        (["tests/regress/app.json", "tests/golden/app.json"], ["app"], ""), (["tests/regress/gamepage.json"], ["gamepage"], ""),
        (["tools/ra/smw-check.json"], ["ra"], ""), (["tests/regress/app.json", "src/sotn.c"], ["app", "sotn"], ""), (["tests/regress/app.json", "src/ui.c"], ["app"], "short"),
        # the pause menu alone (#103), with a game's own, with shared code
        (["src/pause_menu.c"], ["menu"], ""), (["src/smmap.c", "src/pause_menu.c"], ["sm", "menu"], ""), (["src/pause_menu.c", "README.md"], ["menu"], ""),
        (["src/pause_menu.c", "src/game.c"], ["menu"], "short"), (["src/pause_menu.h"], [], "short"),
        # a test tool runs the cases that use it (#147), a new one nothing
        (["tools/update_mock.py", "docs/RELEASING.md"], ["app-update-*"], ""), (["tools/dc_disc.py"], ["app-list-discs-*", "app-sgdb-no-answer", "dc-set-*", "dc-re2*", "ra-disc*", "ra-hash"], ""), (["src/discset.c"], ["dc"], ""), (["tools/xbox_disc.py", "src/smmap.c"], ["app-setup-xbox", "app-retrodx-*", "sm"], ""),
        (["tools/theme_check.py"], ["app-update-*"], ""), (["tools/new_tool.py"], [], ""),
        # what can't change what a case runs
        (["docs/TESTING.md", "CLAUDE.md", "CONTRIBUTING.md", "wiki/Home.md"], [], ""), (["assets/i18n/retrods.pot", "assets/i18n/de.po"], [], ""),
        (["scripts/heavy-run.sh", "scripts/issue-start.sh", "scripts/status.sh", "scripts/pr-check.sh"], [], "")]
    wrong = ["%s: %s" % (f, rc.place(f)[::2]) for f, t, s in places if rc.place(f)[::2] != (t, s)]
    print("self-test: what a change names, %d cases, %s" % (len(places), "ok" if not wrong else "WRONG for %s" % wrong))
    # (which cases those are, of the suite's own)
    cases = load_cases()
    ids = {c["id"] for c in cases}
    light = {c["id"] for c in cases if not c.get("heavy")}
    of = {}
    for c in cases:
        of.setdefault(c["file"], set()).add(c["id"])
    boots = {"%s-fresh-boot" % g for g in rc.OWN}
    short = ((of["app.json"] | of["gamepage.json"] | of["retroachievements.json"]) & light) | boots | set(rc.SHORT_CASES)
    runs = [("the short set", [], "short", short), ("the short set and a game", ["ff6"], "short", short | of["ff6.json"]),
            ("every game", [], "all", light), ("every game, one's heavy cases", ["sm"], "all", light | of["sm.json"]),
            ("a game with none of the app's", ["yi"], "", of["yi.json"]), ("the app's", ["app"], "", of["app.json"] & light),
            ("the game page's", ["gamepage"], "", of["gamepage.json"] & light), ("RetroAchievements'", ["ra"], "", of["retroachievements.json"] & light),
            ("a test tool's", ["app-update-*"], "", {i for i in ids if i.startswith("app-update-")}), ("nothing", [], "", set())]
    odd = ["%s: %s" % (what, " ".join(sorted(rc.chosen(cases, t, s) ^ want)[:8])) for what, t, s, want in runs if rc.chosen(cases, t, s) != want]
    # (a game's own file whole, its soak with it; never the app's heavy cases filed under it; the menu's cases with each game's soak)
    smw = rc.chosen(cases, ["smw"], "")
    odd += ["smw: without %s" % i for i in sorted(of["smw.json"] - smw)] + ["smw: with %s" % i for i in sorted(smw & (of["app.json"] - light))]
    soaks = {"%s-soak" % g for g in rc.OWN if g != "ff6"} | {"ff6-check-soak"}
    odd += ["the menu's: without %s" % i for i in sorted(({"app-haptics-pause-menu"} | boots | soaks) - rc.chosen(cases, ["menu"], "short"))]
    odd += ["no such case: %s" % i for i in sorted((boots | soaks | set(rc.SHORT_CASES)) - ids)]
    odd += ["on SHORT_CASES and heavy: %s" % i for i in rc.SHORT_CASES if i in ids - light]
    print("self-test: which cases that runs, %d cases, %s" % (len(runs) + 5, "ok" if not odd else "WRONG for %s" % odd))
    return 1 if wrong or odd else 0


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("only", nargs="*", help="games' tags, case ids or globs")
    ap.add_argument("--data", default=None)
    ap.add_argument("--store", default=None, help="the approved pictures, named by hash (default DATA/golden-store)")
    ap.add_argument("--import-goldens", action="store_true", help="bring the cases' pictures approved the old way across, as they are")
    ap.add_argument("--old-goldens", default=None, metavar="DIR", help="where --import-goldens reads (default DATA/golden)")
    ap.add_argument("--report", default=os.path.join(ROOT, "build", "regress"))
    ap.add_argument("--update", action="store_true", help="save the current pictures as the goldens")
    ap.add_argument("--list", action="store_true")
    ap.add_argument("--uncovered", action="store_true")
    ap.add_argument("--prune", action="store_true")
    ap.add_argument("--changed", nargs="?", const="auto", metavar="BASE")
    ap.add_argument("--fast", action="store_true", help="leave out the cases marked heavy")
    ap.add_argument("--soaks", choices=("short", "full"), default=None,
                    help="the soaks whole, or their first seconds (default: short for a --changed run, full otherwise)")
    ap.add_argument("-j", "--jobs", dest="j", type=int, default=max(1, (os.cpu_count() or 2) - 1),
                    help="cases run side by side (default: the cores less one; 1: one after another)")
    ap.add_argument("--timeout", type=int, default=600)
    ap.add_argument("--json", metavar="FILE")
    ap.add_argument("-v", "--verbose", action="store_true", help="print each case as it ends")
    ap.add_argument("--self-test", action="store_true", help="check the runner's own rules (which games a change runs) and stop")
    args = ap.parse_args()
    if args.self_test:
        return self_test()
    if args.data:
        os.environ["RETRODS_DATA"] = os.path.abspath(args.data)
    args.store = os.path.abspath(args.store or os.path.join(games.data_dir(), "golden-store"))
    args.old_goldens = os.path.abspath(args.old_goldens or os.path.join(games.data_dir(), "golden"))
    run = None   # (a --changed run's case ids)
    if args.changed:
        import regress_changed
        tags, reasons, scope, base = regress_changed.select(None if args.changed == "auto" else args.changed)
        print("changed since %s:" % base[:10])
        for r in reasons:
            print("  " + r)
        run = regress_changed.chosen(load_cases(), tags, scope)
        print(games_line(tags, scope) + "\n")
        if not tags and not scope:
            print("Nothing to run: no change touches a game.")
    if args.soaks is None:
        # (a branch's check runs each soak's first seconds, #96; every case, by hand or the heavy run, the whole soaks)
        args.soaks = "short" if args.changed else "full"
    SOAKS[0] = args.soaks
    print("soaks: %s" % args.soaks)
    cases = load_cases(args.only)
    if run is not None:
        # (with cases named beside --changed: both)
        cases = [c for c in load_cases() if c["id"] in run or (args.only and named_by(c, args.only))]
        if scope:
            ids = {c["id"] for c in cases}
            left = [c for c in load_cases() if c["id"] not in ids]
            print("left to the heavy run: %d cases, %d of them marked heavy" % (len(left), len([c for c in left if c.get("heavy")])))
    if args.fast:
        cases = [c for c in cases if not c.get("heavy")]
    if args.prune:
        # (the hash files only: nothing is ever taken out of the store, other branches may name it)
        want = {(c["file"], c["id"]) for c in load_cases()}
        gone = []
        for path in sorted(glob.glob(os.path.join(GOLDENS, "*.json"))):
            name = os.path.basename(path)
            gone += [(name, cid) for cid in golden_hashes(name) if (name, cid) not in want]
        write_goldens({}, drop=gone)
        for name, cid in gone:
            print("removed %s from tests/golden/%s" % (cid, name))
        print("%d cases that are gone taken out of the goldens' files" % len(gone))
        return 0
    if args.import_goldens:
        return import_goldens(args, cases)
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
    for c in cases:
        golden_hashes(c["file"])   # (read before the cases run side by side)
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
    if args.update:
        approved = {}
        for r in results:
            if r["approved"] and not r["error"]:
                approved.setdefault(r["case"]["file"], {})[r["case"]["id"]] = r["approved"]
        write_goldens(approved)
        if approved:
            print("approved: %s changed (commit it with the change; the pictures are in %s)" % (
                ", ".join("tests/golden/" + n for n in sorted(approved)), args.store))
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
    return 1 if fails or new else 0


if __name__ == "__main__":
    sys.exit(main())
