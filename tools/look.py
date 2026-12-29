#!/usr/bin/env python3
"""look: run the real app without a screen, at the Duo's two screen sizes,
and write pictures of both screens as the player holds them.

    tools/look.py GAME STATE [SCRIPT] [--out DIR] [--set key=value ...]
    scripts/look.sh sm crateria-ship "60 TAP:top:0.78,0.93; 90 SHOT:samus"
    scripts/look.sh yi harness-1-1-run "1 START; 2 SHEET:pause,90,3"
    scripts/look.sh sotn fresh tests/look/sotn-boot.txt

GAME   a tag (tools/games.py: sm alttp smw yi ff6 sotn) or a ROM / .cue path
STATE  a test state's name in ../test-data/<game>/ (or a path), "fresh":
       power on with no state (and no save, unless --save), or "list": no
       game started, the app at its game list (GAME's ROM the one in it)
SCRIPT the app's input script: a file, or lines given inline with ';'
       between them; none: one picture after 120 ticks. Each line is
       "TICK WHAT", TICK counted in the app's loop turns (one a game frame,
       while no menu is open) from the start, or "+N": N after the line
       before. WHAT:
         A, B+UP, START ... -   buttons held from then on (- lets go)
         TAP:top:x,y            a tap on the top or bottom screen, at
         TAP:bottom:x,y         fractions of that screen (also SWIPE:top:
                                x0,y0,x1,y1 and PINCH:top:x,y,span0,span1)
         SHOT:name              a picture of both screens: OUT/name.png
         SHEET:name,TO,STEP     a frame sheet: a picture every STEP ticks
                                from this line's tick to TO, on one page
                                (animations, transitions): OUT/name.png
         LOAD:state             another state, by name or path
         QUIT                   (added after the last line)

--set key=value   a setting for the run, as retrods.cfg has it (swap=0,
                  yi_cover=0 ...): the variants for mockups (A5)
--save FILE       a battery save (or memory card) for the run, by name in
                  the game's test data or a path; copied, never written back
--out DIR         where the pictures go (default build/look/GAME-STATE)
--scale F         the pictures' scale (default 0.5 of the Duo's pixels)
--screen both|top|bottom   what a sheet's tiles show (default both)
--raw             keep the window's picture as the app drew it too (.bmp)
--every-frame     draw every frame, as on the device (by default only the
                  frames a picture or a touch needs: quicker, same pictures)
--paced           at the game's own speed (60 a second)
--desc TEXT       what the picture should show, printed back with the
                  paths: write what you saw beside it (the notes file)

The pictures show the Duo as held: the top screen (1920x1080, 5.5") above
the bottom (1280x960, 4.5") at their real sizes, the 25 mm between them.
Each run has its own scratch folders: nothing of the owner's is read but
the ROM, the state and the save named, and nothing is written beside them.

After a change: run look on the scenarios it touches, open the pictures,
and write down what you expected and what you saw. Not done until that's
written.
"""
import argparse
import glob
import os
import re
import shutil
import subprocess
import sys
import tempfile
import time

from PIL import Image, ImageDraw

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import games  # noqa: E402

REPO = games.REPO
APP = os.path.join(REPO, "build", "host", "retrods")

# The Retroid Pocket Duo: the top screen, the bottom one, their diagonals
# in inches, the gap between their pictures in mm (android.c, ui.c)
TOP = (1920, 1080, 5.5)
BOTTOM = (1280, 960, 4.5)
GAP_MM = 25
WIN = (max(TOP[0], BOTTOM[0]), TOP[1] + BOTTOM[1])


def titles(folder):
    """the title logos and Yoshi's Island's glyph sheet under an art folder (src/folders.h), as <system>/<CODE>/<file>"""
    return sorted(os.path.relpath(f, folder) for p in ("title*.png", "yi-glyphs.png") for f in glob.glob(os.path.join(folder, "*", "*", p)))


def disc_tracks(path):
    """a disc sheet's track files, by name: a .cue's FILE lines, a .gdi's
    fifth column (in quotes when the name has spaces)"""
    low = path.lower()
    if low.endswith(".cue"):
        return re.findall(r'FILE\s+"([^"]+)"', open(path, errors="replace").read())
    if low.endswith(".gdi"):
        return [a or b for a, b in re.findall(r'^[ \t]*\d+[ \t]+\d+[ \t]+\d+[ \t]+\d+[ \t]+(?:"([^"]+)"|(\S+))', open(path, errors="replace").read(), re.M)]
    return []


def ppi(s):
    return (s[0] ** 2 + s[1] ** 2) ** 0.5 / s[2]


def split(window):
    """the window's picture as the app drew it: (top, bottom) at their own pixels"""
    top = window.crop(((WIN[0] - TOP[0]) // 2, 0, (WIN[0] + TOP[0]) // 2, TOP[1]))
    bottom = window.crop(((WIN[0] - BOTTOM[0]) // 2, TOP[1], (WIN[0] + BOTTOM[0]) // 2, TOP[1] + BOTTOM[1]))
    return top, bottom


def held(window, scale=0.5):
    """both screens as the player holds the Duo: the bottom screen at the
    top one's pixels an inch, the gap between them, on black"""
    top, bottom = split(window)
    k = ppi(TOP) / ppi(BOTTOM)
    bw, bh = round(BOTTOM[0] * k), round(BOTTOM[1] * k)
    gap = round(GAP_MM / 25.4 * ppi(TOP))
    pic = Image.new("RGB", (TOP[0], TOP[1] + gap + bh), (24, 24, 28))
    pic.paste(top, (0, 0))
    pic.paste(bottom.resize((bw, bh), Image.LANCZOS), ((TOP[0] - bw) // 2, TOP[1] + gap))
    if scale != 1:
        pic = pic.resize((round(pic.width * scale), round(pic.height * scale)), Image.LANCZOS)
    return pic


def sheet(frames, screen="both", cols=None, tile_w=None):
    """frames: [(tick, window picture)]: one page, the tick under each tile"""
    n = len(frames)
    if screen == "both":
        tiles = [held(w, 1) for _, w in frames]
    else:
        tiles = [split(w)[0 if screen == "top" else 1] for _, w in frames]
    cols = cols or (4 if n <= 8 else 6 if n <= 36 else 8)
    tile_w = tile_w or (1920 // cols)
    th = round(tiles[0].height * tile_w / tiles[0].width)
    rows = (n + cols - 1) // cols
    label = 14
    page = Image.new("RGB", (cols * (tile_w + 4) + 4, rows * (th + label + 4) + 4), (60, 60, 66))
    d = ImageDraw.Draw(page)
    for i, ((tick, _), t) in enumerate(zip(frames, tiles)):
        x, y = 4 + (i % cols) * (tile_w + 4), 4 + (i // cols) * (th + label + 4)
        page.paste(t.resize((tile_w, th), Image.LANCZOS), (x, y))
        d.text((x + 2, y + th + 1), "tick %d" % tick, fill=(255, 255, 255))
    return page


def parse_script(text, tag, out):
    """the script's lines as (tick, what), SHOT / SHEET / LOAD worked out:
    returns (lines for the app, {name: bmp path}, {name: [(tick, bmp path)]})"""
    lines, shots, sheets = [], {}, {}
    last = 0
    for raw in re.split(r"[;\n]", text):
        raw = raw.split("#")[0].strip()
        if not raw:
            continue
        parts = raw.split(None, 1)
        if len(parts) != 2:
            raise SystemExit("script line %r: TICK WHAT" % raw)
        t, what = parts[0], parts[1].strip()
        tick = last + int(t[1:]) if t.startswith("+") else int(t)
        last = tick
        if what.startswith("SHOT:"):
            name = what[5:]
            if name.endswith(".bmp") or name.endswith(".png"):
                name = name[:-4]
            path = os.path.join(out, os.path.basename(name) + ".bmp")
            shots[os.path.basename(name)] = path
            lines.append((tick, "SHOT:" + path))
        elif what.startswith("SHEET:"):
            a = what[6:].split(",")
            if len(a) != 3:
                raise SystemExit("script line %r: SHEET:name,TO,STEP" % raw)
            name, to, step = a[0], int(a[1]), max(1, int(a[2]))
            frames = []
            for k in range(tick, to + 1, step):
                path = os.path.join(out, "%s-%06d.bmp" % (name, k))
                frames.append((k, path))
                lines.append((k, "SHOT:" + path))
            sheets[name] = frames
            last = to
        elif what.startswith("LOAD:"):
            st = games.state(tag, what[5:]) if tag else (os.path.abspath(what[5:]) if os.path.exists(what[5:]) else None)
            if not st:
                raise SystemExit("script line %r: no such state" % raw)
            lines.append((tick, "LOAD:" + st))
        else:
            lines.append((tick, what))
    return lines, shots, sheets


def run(game, state="fresh", script="", out=None, settings=None, save=None, scale=0.5, screen="both", raw=False,
        every_frame=False, paced=False, timeout=600, keep_work=False, env_extra=None, app=None, logos=None, home=None,
        extra_roms=None, fill_games=0, folders=None, disc=None, fill_discs=None, test_rom=None, test_logo=None,
        test_patch=None, made_files=None, list_games=None):
    """Runs the app; returns {"shots": {name: png}, "sheets": {name: png},
    "windows": {name: PIL window picture}, "log": text, "secs": s, "work": dir, "code": exit status}.
    test_rom: the run's game is a made-up Super Nintendo ROM of that file
    name, a game RetroDS doesn't know (tools/test_rom.py, #208), made in the
    run's own folder: the game started, or with state "list" one more in the
    list. test_logo: a made-up logo for it too, the player's "own" (logos/
    in RetroDS's folder, named by its code) or a "scraped" one (named after
    the ROM in a folder of the run's, which logo_folder is set to), or one
    with nothing to see: "blank" where an older version kept those it made
    (states/logos, moved to art/ as the app starts), "own-blank" as the player's own.
    list_games: made-up games of each system for the list, tools/list_games.py's (#194).
    made_files: {"PATH": N}: N empty files in the run's own folder, each %d of
    PATH the file's number from 1; env_extra's "{work}" is that folder (#260).
    test_patch: a made-up patch beside the run's link to the ROM, the game
    as a changed copy (the ROM itself isn't touched): "title" (one harmless
    byte) or "stops" (no title screen, so no logo): test_rom.patch."""
    tag = games.tag_of(game)
    rom = games.rom(tag) if tag in games.GAMES and not os.path.exists(game) else os.path.abspath(game)
    if disc:
        rom = disc   # (the game's disc in another form, its .chd: games.form, #195; states and data stay the tag's)
    made = test_rom and state != "list"   # (the made-up ROM is the game started: no ROM of the owner's is read)
    if not made and (not rom or not os.path.exists(rom)):
        raise SystemExit("no ROM for %s (tools/games.py lists where they're looked for)" % game)
    out = os.path.abspath(out or os.path.join(REPO, "build", "look", "%s-%s" % (tag or "game", os.path.splitext(os.path.basename(state))[0])))
    os.makedirs(out, exist_ok=True)
    if os.path.exists(script):
        script = open(script).read()
    lines, shots, sheets = parse_script(script, tag, out)
    if not shots and not sheets:
        last = max([t for t, _ in lines] + [0])
        shots["look"] = os.path.join(out, "look.bmp")
        lines.append((max(120, last + 30), "SHOT:" + shots["look"]))
    if not any(w == "QUIT" for _, w in lines):
        lines.append((max(t for t, _ in lines) + 1, "QUIT"))
    lines.sort(key=lambda x: (x[0], x[1].startswith("SHOT"), x[1] == "QUIT"))

    work = tempfile.mkdtemp(prefix="look-")
    # (home: RetroDS's folder from an earlier run, kept by the caller, for
    # what a second start finds there: its states folder, the cores' cache;
    # the saves folder is new each run, so a save is there only if given)
    own_home = home is None
    home = home or os.path.join(work, "home")
    saves = os.path.join(work, "saves")
    os.makedirs(os.path.join(home, "bios"), exist_ok=True)
    os.makedirs(saves)
    open(os.path.join(work, "retrods.cfg"), "w").close()   # (not the owner's ~/.config/retrods)
    bios = games.bios_dir()
    if bios and not os.path.exists(os.path.join(home, "bios", "scph5501.bin")):
        os.symlink(os.path.join(bios, "scph5501.bin"), os.path.join(home, "bios", "scph5501.bin"))
    # the ROM (or the disc's sheet and its tracks) linked into a folder of
    # the run's own: the app carries a save beside the ROM over into its
    # save folder, and the owner's are beside theirs
    romdir = os.path.join(work, "rom")
    os.makedirs(romdir)
    names = [] if made else [os.path.basename(rom)] + disc_tracks(rom)
    for n in names:
        os.symlink(os.path.join(os.path.dirname(rom), n), os.path.join(romdir, n))
    if test_patch:
        import test_rom as made_up
        made_up.patch(os.path.join(romdir, os.path.splitext(os.path.basename(rom))[0] + ".ips"), test_patch)
    if test_rom:
        import test_rom as made_up
        made_up.write(os.path.join(romdir, test_rom))
        if made:
            rom = os.path.join(romdir, test_rom)
        if test_logo == "own":
            os.makedirs(os.path.join(home, "logos"), exist_ok=True)
            made_up.logo(os.path.join(home, "logos", made_up.code() + ".png"))
        elif test_logo in ("blank", "own-blank"):
            into = os.path.join(home, "logos") if test_logo == "own-blank" else os.path.join(home, "states", "logos")
            os.makedirs(into, exist_ok=True)
            made_up.blank_logo(os.path.join(into, made_up.code() + ".png"))
        elif test_logo == "scraped":
            os.makedirs(os.path.join(work, "scraped-logos"))
            made_up.logo(os.path.join(work, "scraped-logos", os.path.splitext(test_rom)[0].split(" (")[0] + ".png"))
            settings = dict(settings or {}, logo_folder=os.path.join(work, "scraped-logos"))
    # (extra_roms: more games in the run's ROM folder, for a game list with
    # more than one: tools/theme_check.py)
    # A disc with tracks gets a folder of its own (the list looks in
    # folders): two discs' tracks often have the same names (a .gdi's
    # track03.bin), and one disc's sheet would read the other's (#175)
    for k, x in enumerate(extra_roms or []):
        xs = [os.path.basename(x)] + disc_tracks(x)
        into = romdir
        if len(xs) > 1:
            into = os.path.join(romdir, "disc-%d" % (k + 1))
            os.makedirs(into, exist_ok=True)
        for n in xs:
            if not os.path.lexists(os.path.join(into, n)):
                os.symlink(os.path.join(os.path.dirname(x), n), os.path.join(into, n))
    # (fill_games: that many placeholder games too, small files no game
    # knows, "Test game 01"...: a list long enough to run under the
    # dock, #140. Listed with show_all=1, as "Single screen only")
    for i in range(fill_games):
        with open(os.path.join(romdir, "Test game %02d.sfc" % (i + 1)), "wb") as f:
            f.write(b"RetroDS test game %02d\n" % (i + 1) * 64)
    # (folders: more folders beside the run's ROM folder, {name: [tags]}: each
    # with those games' ROMs or discs linked in, a disc in a folder of its
    # own; a setting names one as "{work}/name": a system's own games
    # folder, chosen or the one beside the Super Nintendo's, #196)
    for name, tags in (folders or {}).items():
        os.makedirs(os.path.join(work, name), exist_ok=True)
        for t in tags:
            x = games.rom(t)
            if not x:
                raise SystemExit("no ROM for %s (tools/games.py lists where they're looked for)" % t)
            xs = [os.path.basename(x)] + disc_tracks(x)
            into = os.path.join(work, name, t) if len(xs) > 1 else os.path.join(work, name)
            os.makedirs(into, exist_ok=True)
            for n in xs:
                os.symlink(os.path.join(os.path.dirname(x), n), os.path.join(into, n))
    # (fill_discs: {"form": "gdi" or "chd", "n": N}: made-up Dreamcast discs
    # in the Dreamcast folder chosen, dc_disc.py's. With a home kept by the
    # caller they stay beside it, so a second start finds the same files, #192)
    if fill_discs:
        import dc_disc
        discs = os.path.join(work if own_home else os.path.dirname(home), "made-discs")
        if "sets" in fill_discs:
            # (games on more than one disc, with cards and states: dc_disc.make_sets, #259)
            dc_disc.make_sets(discs, fill_discs["sets"], os.path.join(home, "states"))
        else:
            dc_disc.make(discs, fill_discs["form"], fill_discs["n"])
        settings = dict(settings or {}, rom_dir_dc=discs)
    if list_games:
        import list_games as listed
        settings = dict(settings or {}, **listed.make(romdir, os.path.join(work if own_home else os.path.dirname(home), "listed"), list_games))   # (kept as fill_discs' are)
    rom = os.path.join(romdir, os.path.basename(rom))
    if save:
        src = save if os.path.exists(save) else os.path.join(games.game_data(tag), save)
        if not os.path.exists(src):
            raise SystemExit("no save %s" % save)
        shutil.copy(src, os.path.join(saves, os.path.splitext(os.path.basename(rom))[0] + ".srm"))
    if logos and not titles(os.path.join(home, "art")) and not os.path.isdir(os.path.join(home, "states", "logos")):
        # (the games' logos and Yoshi's Island's glyph sheet as an earlier
        # run made them: seconds each, the same every time)
        for f in titles(logos):
            os.makedirs(os.path.dirname(os.path.join(home, "art", f)), exist_ok=True)
            shutil.copy(os.path.join(logos, f), os.path.join(home, "art", f))
    spath = os.path.join(work, "script.txt")
    with open(spath, "w") as f:
        for t, w in lines:
            f.write("%d %s\n" % (t, w))
    # (audio_auto: with no real sound device the queue "runs dry" by the
    # machine's timing, and its notice came up over one run in four)
    # (update_check: the game list asks GitHub for the latest release as it
    # opens; a test doesn't go on the network unless its settings say so)
    cmd = [app or APP, "--save_dir=" + saves, "--quick_bar_hint=0", "--audio_auto=0", "--update_check=0", "--screen_gap_mm=%d" % GAP_MM, "--input-script=" + spath]
    # (run_ahead: the app's default is 2 frames on the Duo and the Thor (Off elsewhere, #188), which shows the game's screen
    # two frames on; a test's pictures are of the real frame unless its
    # settings say otherwise. "run_ahead": None leaves the app's own default)
    # (open_on: a test starts in the game list; the console menu's own say "consoles")
    settings = dict({"run_ahead": 0, "open_on": "games"}, **(settings or {}))
    for k, v in settings.items():
        if v is None:
            continue
        if v == "{xbox}":
            # (the run's own Xbox games folder, with a stand-in NFL 2K5 disc: tools/xbox_disc.py, #128)
            import xbox_disc
            v = os.path.join(work, "xbox")
            os.makedirs(v, exist_ok=True)
            xbox_disc.make(os.path.join(v, "ESPN NFL 2K5 (USA).xiso"))
        if isinstance(v, str) and v.startswith("{work}/"):
            v = os.path.join(work, v[len("{work}/"):])
        cmd.append("--%s=%s" % (k, v))
    if state == "list":
        # (no game started: the app opens at its game list, with this run's
        # ROM folder holding the one game)
        cmd.append("--rom-dir=" + romdir)
    else:
        if state != "fresh":
            st = games.state(tag, state) if tag else (os.path.abspath(state) if os.path.exists(state) else None)
            if not st:
                raise SystemExit("no state %s (in %s)" % (state, games.game_data(tag) if tag else "."))
            cmd.append("--load-state=" + st)
        cmd.append(rom)
    env = dict(os.environ, SDL_VIDEODRIVER="offscreen", SDL_AUDIODRIVER="dummy", SDL_RENDER_DRIVER="software",
               RETRODS_SCREENS="%dx%d,%dx%d" % (TOP[0], TOP[1], BOTTOM[0], BOTTOM[1]), RETRODS_WINDOW="%dx%d" % WIN,
               RETRODS_SYNC="1", RETRODS_CONFIG=os.path.join(work, "retrods.cfg"), RETRODS_HOME=home, TZ="EST5")
    if not paced:
        env["RETRODS_NOPACE"] = "1"
    if not every_frame:
        env["RETRODS_DRAW_SHOTS_ONLY"] = "1"
    for pattern, count in (made_files or {}).items():
        for i in range(1, count + 1):
            f = os.path.join(work, pattern.replace("%d", str(i)))
            os.makedirs(os.path.dirname(f), exist_ok=True)
            open(f, "w").close()
    env.update({k: v.replace("{work}", work) if isinstance(v, str) else v for k, v in (env_extra or {}).items()})
    t0 = time.time()
    try:
        # (RETRODS_TIMEOUT_SCALE: the heavy run's, scripts/heavy-run.sh: at low
        # priority it stands still while a pull request's check has the PC)
        timeout = int(timeout * float(os.environ.get("RETRODS_TIMEOUT_SCALE", 1)))
        p = subprocess.run(cmd, env=env, capture_output=True, text=True, errors="replace", timeout=timeout)
        log, code = p.stdout + p.stderr, p.returncode
    except subprocess.TimeoutExpired as ex:
        # (the app logs to stderr: its log up to the time limit, for what it got to)
        log = "".join((o or b"").decode(errors="replace") if isinstance(o, bytes) else (o or "") for o in (ex.stdout, ex.stderr)) + "\nlook: timed out after %d s\n" % timeout
        code = -1
    secs = time.time() - t0
    if fill_discs and "sets" in fill_discs:
        log += dc_disc.report(discs, fill_discs["sets"], os.path.join(home, "states"))
    with open(os.path.join(out, "retrods.log"), "w") as f:
        f.write(log)
    res = {"shots": {}, "sheets": {}, "windows": {}, "log": log, "secs": secs, "work": work, "code": code, "out": out, "missing": [], "reports": []}
    # (the bug reports the run made, kept beside its pictures: tools/replay.py plays one back)
    made_reports = os.path.join(home, "bug-reports")
    for z in sorted(os.listdir(made_reports)) if os.path.isdir(made_reports) else []:
        if z.endswith(".zip"):
            shutil.copy(os.path.join(made_reports, z), os.path.join(out, z))
            res["reports"].append(os.path.join(out, z))
    for name, bmp in shots.items():
        if not os.path.exists(bmp):
            res["missing"].append(name)
            continue
        w = Image.open(bmp).convert("RGB")
        res["windows"][name] = w
        png = os.path.join(out, name + ".png")
        held(w, scale).save(png)
        res["shots"][name] = png
        if not raw:
            os.remove(bmp)
    for name, frames in sheets.items():
        got = [(k, Image.open(b).convert("RGB")) for k, b in frames if os.path.exists(b)]
        if len(got) != len(frames):
            res["missing"].append(name)
        if got:
            png = os.path.join(out, name + ".png")
            sheet(got, screen).save(png)
            res["sheets"][name] = png
            res["windows"][name] = got[-1][1]
        if not raw:
            for _, b in frames:
                if os.path.exists(b):
                    os.remove(b)
    made = os.path.join(home, "art")
    if logos and code == 0:
        for f in titles(made):
            if not os.path.exists(os.path.join(logos, f)):
                # (a name of this run's own: the suite's cases are threads of one
                # process, so two of them making the same logo shared a name by
                # the process id, and the second's rename found no file, #147)
                os.makedirs(os.path.dirname(os.path.join(logos, f)), exist_ok=True)
                fd, tmp = tempfile.mkstemp(prefix="." + os.path.basename(f) + ".", dir=os.path.dirname(os.path.join(logos, f)))
                os.close(fd)
                shutil.copy(os.path.join(made, f), tmp)
                os.replace(tmp, os.path.join(logos, f))
    if not keep_work:
        shutil.rmtree(work, ignore_errors=True)
    return res


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("game")
    ap.add_argument("state", nargs="?", default="fresh")
    ap.add_argument("script", nargs="?", default="")
    ap.add_argument("--out")
    ap.add_argument("--set", action="append", default=[], metavar="key=value")
    ap.add_argument("--save")
    ap.add_argument("--scale", type=float, default=0.5)
    ap.add_argument("--screen", choices=("both", "top", "bottom"), default="both")
    ap.add_argument("--raw", action="store_true")
    ap.add_argument("--every-frame", action="store_true")
    ap.add_argument("--paced", action="store_true")
    ap.add_argument("--desc")
    ap.add_argument("--timeout", type=int, default=600)
    a = ap.parse_args()
    if not os.path.exists(APP):
        sys.exit("no %s: run make (scripts/setup-host.sh once)" % APP)
    settings = dict(s.split("=", 1) for s in a.set)
    r = run(a.game, a.state, a.script, a.out, settings, a.save, a.scale, a.screen, a.raw, a.every_frame, a.paced, a.timeout)
    for name, png in list(r["shots"].items()) + list(r["sheets"].items()):
        print(png)
    for name in r["missing"]:
        print("look: no picture %s (the app stopped early? %s/retrods.log)" % (name, r["out"]))
    if a.desc:
        print("expected: " + a.desc)
    print("look: %.1f s (host); now open the pictures, and write what you expected and what you saw" % r["secs"])
    return 1 if r["missing"] or r["code"] != 0 else 0


if __name__ == "__main__":
    sys.exit(main())
