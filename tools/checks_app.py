"""The app's own checks (tools/check_games.py runs them), in a file of
their own so that a change here runs their own cases, not every game's
(tools/regress_changed.py, #215).

The app itself, whichever game it has (filed under Super Mario World):
  updver     the updater against tools/update_mock.py: a test build (a
             -suffix in VERSION) isn't offered the release it was made from;
             a beta (-beta.N, -rc.N) is offered its release (#159)
  updmarks   a newer release is offered, one marked a pre-release or a draft
             isn't, under the sanitizers (#281)
  statesnap  a state holding a block RetroDS no longer reads (SNAP) loads, both
             screens as from the state without it (#14)
  discpics   the disc and cartridge pictures made ready, and which game gets which (#267)
  startsaved the Game start animation saved by an older version, or since (#273)
  artmoved   states/ as versions before 2.1 left it, moved to art/ and cache/ (#271)
  gamecfg    Delete per-game settings deletes those, and nothing else (#271)
  vmupronet  VMU Manager with a VMU Pro on the network, slow or switched off
             halfway (tools/vmupro_mock.py), under the sanitizers (#290)
"""
import os
import re
import subprocess
import sys
import time

from check_lib import REPO, png, report
import games

# serial: a check at a time in each process; tools/check_games.py and tools/regress.py run them side by side


def update_version(rom, data, out):
    """the updater and a test build (VERSION with a -suffix, as 1.2.0-ff6):
    the app at its game list, asking tools/update_mock.py for the latest
    release. A release with the build's own numbers isn't newer (it was
    offered on the Duo each time the list opened); one with higher numbers
    is. For a release build the first is true anyway. A beta (2.0.0-beta.1,
    or -rc.1) is offered both: its own release too (#159)."""
    import zipfile
    sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
    import look
    import theme_check
    own = open(os.path.join(REPO, "VERSION")).read().strip()
    base = own.split("-")[0]
    nums = [int(x) for x in base.split(".")]
    higher = ".".join(str(n) for n in nums[:-1] + [nums[-1] + 1])
    os.makedirs(out, exist_ok=True)
    z = os.path.join(out, "release.zip")
    with zipfile.ZipFile(z, "w") as f:
        f.writestr("readme.txt", "a stand-in release")
    beta = re.match(r"(beta|rc)\.?(\d|$)", own.split("-", 1)[1]) is not None if "-" in own else False
    for ver, want in ((base, beta), (higher, True)):
        srv, port = theme_check.start_server([os.path.join(REPO, "tools", "update_mock.py"), "--zip", z, "--version", ver])
        try:
            r = look.run("smw", "list", "400 SHOT:list", out=os.path.join(out, "v" + ver), paced=True,
                         settings={"update_check": 1, "update_url": "http://127.0.0.1:%d/repos/iosue-iulianus/retro-ds/releases/latest" % port})
        finally:
            srv.terminate()
        m = re.search(r"update: latest release v%s \(this is %s\)(.*)" % (re.escape(ver), re.escape(own)), r["log"])
        newer = bool(m and ": newer" in m.group(1))
        report("updver", m is not None and newer == want, "this is %s, the latest release v%s: %s%s" % (
            own, ver, "no answer from the updater in the log" if not m else "newer" if newer else "not newer", "" if m and newer == want else " (wanted %s)" % ("newer" if want else "not newer")))



def update_marks(rom, data, out):
    """GitHub's marks on a release (#281): the app at its game list, asking
    tools/update_mock.py, is offered a newer release, and not the same one
    marked a pre-release or a draft. Under the sanitizers (make app-asan):
    the marks were read after the answer holding them was freed, which only
    they see."""
    from concurrent.futures import ThreadPoolExecutor
    sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
    import look
    import regress
    import theme_check
    asan = os.path.exists(regress.APP_ASAN)
    env = dict(games.sanitizer_env(), RETRODS_CORE=regress.CORE, RETRODS_PSX_CORE=regress.PSX_CORE, RETRODS_DC_CORE=regress.DC_CORE) if asan else None

    def one(mark):
        work = os.path.join(out, mark or "release")
        os.makedirs(work, exist_ok=True)
        srv, settings = theme_check.start_mock("update", work, more=["--" + mark] if mark else [])
        try:
            return look.run("smw", "list", "400 SHOT:list", out=work, paced=True, settings=settings, env_extra=env, app=regress.APP_ASAN if asan else None)
        finally:
            srv.terminate()
    marks = ("", "prerelease", "draft")
    with ThreadPoolExecutor(len(marks)) as pool:
        runs = list(pool.map(one, marks))
    for mark, r in zip(marks, runs):
        m = re.search(r"update: latest release v99\.0\.0 \(this is [^)]*\)(.*)", r["log"])
        offered = bool(m and re.match(r": newer, retrods-", m.group(1)))
        san = regress.SAN_ERR.search(r["log"])
        ok = m is not None and offered == (not mark) and not san and r["code"] == 0
        report("updmarks", ok, "a newer release%s: %s%s%s%s" % (
            " marked " + mark if mark else "", "no answer from the updater in the log" if not m else "offered" if offered else "not offered",
            "; " + san.group(1) if san else "", "" if r["code"] == 0 else "; the app exited %s" % r["code"], ", with the sanitizers" if asan else ", NO sanitizers (make app-asan)"))


def state_snap(rom, data, out):
    """A save state that holds a block RetroDS no longer reads still loads
    (issue #14: SNAP, a screen copied to the second screen, was GBA DS's and
    is neither written nor read now). The state as it is and a copy with a
    SNAP block of a whole screen in its RetroDS part (SDSX: "SDS2", the
    version, the game's code, then tagged sections), each loaded by the app:
    the same pictures of both screens, and the copy's part taken as this
    game's."""
    import struct
    sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
    import look
    src = games.state("smw", "harness-file1-overworld")
    raw = open(src, "rb").read() if src else b""
    if raw[:8] != b"RASTATE\x01":
        report("statesnap", False, "no state to start from (harness-file1-overworld, RetroDS's own format)")
        return
    blocks, at = [], 8
    while at + 8 <= len(raw):
        tag, sz = raw[at:at + 4], struct.unpack("<I", raw[at + 4:at + 8])[0]
        if tag == b"END ":
            break
        blocks.append((tag, raw[at + 8:at + 8 + sz]))
        at += 8 + ((sz + 7) & ~7)
    snap = b"SNAP" + struct.pack("<I", 256 * 224 * 4) + bytes(range(256)) * (224 * 4)
    extra = dict(blocks).get(b"SDSX") or b"SDS2" + struct.pack("<I", 1) + b"B19ED489"
    blocks = [b for b in blocks if b[0] != b"SDSX"] + [(b"SDSX", extra + snap)]
    made = b"RASTATE\x01"
    for tag, d in blocks + [(b"END ", b"")]:
        made += tag + struct.pack("<I", len(d)) + d + bytes(-len(d) % 8)
    os.makedirs(out, exist_ok=True)
    with_snap = os.path.join(out, "with-snap.state")
    with open(with_snap, "wb") as f:
        f.write(made)
    runs = {}
    for name, st in (("plain", src), ("snap", with_snap)):
        runs[name] = look.run(rom, st, "60 SHOT:loaded", out=os.path.join(out, name), env_extra={"RETRODS_DEBUG": "1"})
    same = all(os.path.exists(r["shots"]["loaded"]) for r in runs.values()) and \
        (png(runs["plain"]["shots"]["loaded"]) == png(runs["snap"]["shots"]["loaded"])).all()
    taken = "load state: the second screen from it" in runs["snap"]["log"]
    refused = re.search(r"load state: .*(not used|another game)|couldn't load", runs["snap"]["log"])
    report("statesnap", same and taken and not refused,
           "a state with a SNAP block of %d bytes: %s" % (len(snap) - 8, "loads, both screens as from the state without it" if same and taken and not refused else
                                                          "the pictures differ" if not same else "its RetroDS part wasn't taken as this game's" if not taken else "refused: " + refused.group(0)))


def start_saved(rom, data, out):
    """Game start animation as prefs.cfg has it (#273): a length or Off from before 2.1 is Random
    (here it picks the disc or cartridge), Off chosen since ("none") plays nothing, Wipe is the band."""
    sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
    import look
    kinds = {"random": "start: at random, the disc or cartridge", "nothing": None, "the band": "start: the band"}
    for saved, want in (("off", "random"), ("0.5", "random"), ("paced", "random"), ("none", "nothing"), ("wipe", "the band")):
        home = os.path.join(out, "home-" + saved)
        os.makedirs(os.path.join(home, "states"), exist_ok=True)
        with open(os.path.join(home, "states", "prefs.cfg"), "w") as f:
            f.write("game_start_animation = %s\n" % saved)
        r = look.run("smw", "list", "30 X; 31 -; 60 SHOT:start".replace("; ", "\n"), out=os.path.join(out, saved), home=home, settings={"game_start_animation_test": 1},
                     env_extra={"SDL_RENDER_DRIVER": "opengles2", "RETRODS_START_PICK": "disc"})
        got = next((k for k, line in kinds.items() if line and line in r["log"]), "nothing")
        started = re.search(r"start: .* loaded \d+ ms", r["log"]) is not None
        report("startsaved", got == want and started, "%s saved: %s plays%s" % (saved, got, "" if got == want else ", wanted " + want))


def disc_pictures(rom, data, out):
    """The scans made ready as the app does it (build/host/gamepic-check, src/gamepic.c), on made-up
    ones: a cartridge whose label has a grid on it, straight on, and in a photo with wide edges and the
    label a little off; tilted, or a picture of something else: none. A disc off the middle of its
    picture. And the table: a file's name the same way on both sides (tools/make_launchbox.py)."""
    import numpy as np
    from PIL import Image, ImageDraw
    sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
    import make_launchbox
    tool = os.path.join(REPO, "build", "host", "gamepic-check")
    os.makedirs(out, exist_ok=True)

    def ready(kind, name, im):
        src, dst = os.path.join(out, name + ".png"), os.path.join(out, name + ".bmp")
        im.save(src)
        said = subprocess.run([tool, kind, dst, src], capture_output=True, text=True).stdout
        return np.asarray(Image.open(dst).convert("RGB")).astype(int) if ": yes" in said else None

    def cartridge(w, h, edge, off):
        """grey, its label blue with a white line every tenth of it, on a see-through ground"""
        im = Image.new("RGBA", (w + edge * 2, h + edge * 2), (0, 0, 0, 0))
        d = ImageDraw.Draw(im)
        d.rectangle((edge, edge, edge + w - 1, edge + h - 1), fill=(150, 150, 152, 255))
        x0, x1, y0, y1 = edge + round(w * .1925) + off, edge + round(w * .8063) + off, edge, edge + round(h * .447) + off
        d.rectangle((x0, y0, x1, y1), fill=(30, 40, 160, 255))
        for k in range(1, 10):
            x = x0 + (x1 - x0) * k / 10
            d.line((x, y0, x, y1), fill=(255, 255, 255, 255), width=3)
        return im

    for name, im in (("straight on", cartridge(800, 508, 6, 0)), ("wide edges, the label off by 6", cartridge(793, 524, 90, 6))):
        a = ready("cart", "cart-%d" % im.width, im)
        if a is None:
            report("discpics", False, "a cartridge %s: not taken" % name)
            continue
        lines = [np.flatnonzero(a[y, :, 0] > 140) for y in (40, 235, 420)]
        at = [[int(g.mean()) for g in np.split(r, np.flatnonzero(np.diff(r) > 5) + 1)] for r in lines]
        want = [round(a.shape[1] * k / 10) for k in range(1, 10)]
        right = all(len(r) == 9 and max(abs(p - q) for p, q in zip(r, want)) <= 6 for r in at)
        grey = int((np.abs(a - 150).max(2) < 12).sum())
        report("discpics", right and grey < a.shape[0] * a.shape[1] // 100, "a cartridge %s: %s, %d pixels of the cartridge in the label" % (
            name, "the grid's lines straight and a tenth apart" if right else "the grid's lines at %s, not %s" % (at, want), grey))
    for name, im in (("tilted", cartridge(800, 508, 160, 0).rotate(20)), ("another shape", Image.new("RGBA", (800, 1100), (200, 0, 0, 255)))):
        report("discpics", ready("cart", "no-%d" % im.height, im) is None, "a cartridge, %s: none" % name)
    disc = Image.new("RGBA", (900, 860), (0, 0, 0, 0))
    d = ImageDraw.Draw(disc)
    d.ellipse((90, 40, 889, 839), fill=(200, 30, 30, 255))
    d.ellipse((430, 380, 549, 499), fill=(0, 0, 0, 0))
    a = ready("disc", "disc", disc)
    red = None if a is None else a[:, :, 0] > 120
    middle = None if a is None else [float(np.flatnonzero(red.any(axis=k)).mean()) for k in (0, 1)]
    report("discpics", a is not None and all(abs(m - 511.5) < 3 for m in middle) and red[512, 4:20].all() and red[4:20, 512].all(), "a disc off its picture's middle: its own middle at %s of 1024, out to the edge" % middle)

    names = {"snes": ["Legend of Zelda, The - A Link to the Past (USA).sfc", "Super Metroid (JU) [!].smc", "Donkey Kong Country 2 - Diddy's Kong Quest (USA) (En,Fr).sfc", "Final Fantasy III (USA) (Rev 1).sfc"],
             "psx": ["Castlevania - Symphony of the Night (USA).chd", "Castlevania - Symphony of the Night (Europe).cue"],
             "dreamcast": ["Resident Evil 2 v1.001 (2000)(Capcom)(NTSC)(US)(Disc 2 of 2)[!][Claire].gdi", "Soul Calibur v1.000 (1999)(Namco)(NTSC)(US)[!].gdi", "Nothing of the Kind (US).gdi"]}
    table = make_launchbox.table()
    for system, files in names.items():
        paths = ["/roms/%s/%s" % (system, f) for f in files]
        got = dict(x.split("\t") for x in subprocess.run([tool, "name"] + paths, capture_output=True, text=True).stdout.splitlines())
        for p, f in zip(paths, files):
            n, disc2 = make_launchbox.name(f), "(Disc 2" in f
            region = 1 if "(Europe" in f else 0
            want = (table.get((make_launchbox.key(system, n, 2), region)) if disc2 else None) or table.get((make_launchbox.key(system, n), region)) or "none"
            report("discpics", got.get(p) == want and (want == "none") == f.startswith("Nothing"), "%s: %s%s" % (f, got.get(p), "" if got.get(p) == want else ", wanted " + want))


def console_logos(rom, data, out):
    """The console menu's logos (#269, src/conlogo.c) from a stand-in for Wikimedia Commons, made-up
    pictures of the same shapes: what's asked for and when, what's kept, and that they're drawn."""
    import io
    import threading
    from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
    import numpy as np
    from PIL import Image, ImageDraw
    sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
    import look
    asked, missing = [], set()

    def picture(name):
        tall = "Dreamcast" in name
        im = Image.new("RGBA", (960, 720 if tall else 200), (0, 0, 0, 0))
        d = ImageDraw.Draw(im)
        if tall:
            d.ellipse((230, 0, 730, 500), fill=(234, 84, 4, 255))
            d.rectangle((0, 560, 959, 719), fill=(0, 0, 0, 255))
        else:
            d.rectangle((0, 0, 959, 199), fill=(0, 0, 0, 255) if "wordmark" in name else (252, 12, 24, 255))
        b = io.BytesIO()
        im.save(b, "PNG")
        return b.getvalue()

    class Handler(BaseHTTPRequestHandler):
        def do_GET(self):
            name = self.path.split("/")[-1].split("?")[0]
            asked.append(name)
            gone = any(m in name for m in missing)
            b = b"" if gone else picture(name)
            self.send_response(404 if gone else 200)
            self.send_header("Content-Length", str(len(b)))
            self.end_headers()
            self.wfile.write(b)

        def log_message(self, *a):
            pass

    srv = ThreadingHTTPServer(("127.0.0.1", 0), Handler)
    threading.Thread(target=srv.serve_forever, daemon=True).start()

    def start(name, home, games_=None, **settings):
        del asked[:]
        os.makedirs(os.path.join(out, home), exist_ok=True)
        # (paced: the answers come in the wall's time, not the script's)
        r = look.run("smw", "list", "240 SHOT:menu", out=os.path.join(out, name), home=os.path.join(out, home), paced=True, list_games=games_ or {"psx": ["Alpha"], "dc": 3},
                     settings=dict({"show_all": 1, "open_on": "consoles"}, **settings), env_extra={"SDL_RENDER_DRIVER": "opengles2", "RETRODS_CONLOGO_URL": "http://127.0.0.1:%d" % srv.server_port})
        return sorted(asked), np.asarray(r["windows"]["menu"].convert("RGB")).astype(int)

    try:
        first, a = start("first", "home")
        want = ["Dreamcast_logo_NTSC.svg", "PlayStation_wordmark_(1994-2009).svg", "Playstation_logo_colour.svg", "Super_Nintendo_Entertainment_System_logo.svg"]
        report("conlogos", first == want, "the first start asks for %s" % ", ".join(first))
        kept = sorted(f for f in os.listdir(os.path.join(out, "home", "art", "consoles")) if f.endswith(".png"))
        report("conlogos", kept == ["dreamcast.png", "psx-name.png", "psx-symbol.png", "snes.png"], "kept: %s" % ", ".join(kept))
        swirl = int((np.abs(a[1080:] - (234, 84, 4)).max(2) < 12).sum())
        report("conlogos", swirl > 3000, "the Dreamcast's mark on its tile: %d pixels of its orange" % swirl)
        again, b = start("again", "home")
        report("conlogos", not again and int((np.abs(b[1080:] - (234, 84, 4)).max(2) < 12).sum()) > 3000, "a second start asks for %s, and has them" % (again or "nothing"))
        missing.add("Dreamcast")
        gone, c = start("gone", "home-gone")
        later, _ = start("gone-again", "home-gone")
        report("conlogos", len(gone) == 4 and not later and not (np.abs(c[1080:] - (234, 84, 4)).max(2) < 12).any(), "one that isn't there: its name; the next start asks for %s" % (later or "nothing"))
        report("conlogos", not start("off", "home-off", launchbox=0)[0], "Disc and cartridge art off: nothing asked for")
        report("conlogos", not start("one", "home-one", {"snes": 2})[0], "one console: nothing asked for")
    finally:
        srv.shutdown()


def folder_files(top):
    """{path under top: its bytes} of every file there"""
    got = {}
    for root, _, names in os.walk(top):
        for f in names:
            p = os.path.join(root, f)
            with open(p, "rb") as h:
                got[os.path.relpath(p, top)] = h.read()
    return got


def put(top, files):
    for f, data in files.items():
        p = os.path.join(top, f)
        os.makedirs(os.path.dirname(p), exist_ok=True)
        with open(p, "wb") as h:
            h.write(data)


def art_moved(rom, data, out):
    """What versions before 2.1 kept in states/ moved to art/ and cache/ at the first start (#271,
    src/folders.c), on a made-up RetroDS folder with every kind of file they left: the new layout
    out, the save states and the rest byte for byte where they were. Then what can go wrong with
    it: a folder that can't be moved, a move cut short, an older version used again since."""
    import io
    import shutil
    import numpy as np
    from PIL import Image
    sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
    import look
    made = [0]

    def blob(what):
        """bytes of its own for each file"""
        made[0] += 1
        return ("%d %s\n" % (made[0], what)).encode() * 40

    def picture(color, w, h, band=None):
        """one color; band: its lower half another (a title logo of one color counts as blank)"""
        b = io.BytesIO()
        im = Image.new("RGBA", (w, h), color + (255,))
        if band:
            im.paste(band + (255,), (0, h // 2, w, h))
        im.save(b, "PNG")
        return b.getvalue()

    def picks(name):
        return ("# SteamGridDB art for this game (RetroDS): the game and pictures chosen\ngame = 7\nname = %s\nhero = 11\nlogo = 12\ntried = 1\n" % name).encode()

    SMW, HERO, LOGO, TITLE = "B19ED489", (200, 40, 120), (20, 220, 90), (90, 90, 250)
    smw = {"hero.png": picture(HERO, 960, 310), "logo.png": picture(LOGO, 400, 100), "art.cfg": picks("Super Mario World"), "look.cfg": b"# its look\nsteamgriddb_logo = centre\n"}
    # where each was, and where it goes
    moves = {"states/steamgriddb/%s/%s" % (SMW, f): ("art/snes/%s/%s" % (SMW, f), d) for f, d in smw.items()}
    for old, new in (("steamgriddb/%s/thumbs/h11.png" % SMW, "snes/%s/thumbs/h11.png" % SMW),
                     ("steamgriddb/SLUS-00067/hero.jpg", "psx/SLUS-00067/hero.jpg"), ("steamgriddb/SLUS-00067/art.cfg", "psx/SLUS-00067/art.cfg"),
                     ("steamgriddb/T1205N/look.cfg", "dreamcast/T1205N/look.cfg"), ("steamgriddb/MK-51052-2/art.cfg", "dreamcast/MK-51052-2/art.cfg"),
                     ("steamgriddb/HDR-0001/logo.webp", "dreamcast/HDR-0001/logo.webp"), ("steamgriddb/XBOX-53450030/art.cfg", "xbox/XBOX-53450030/art.cfg"),
                     ("logos/777AAC2F-r2.png", "snes/777AAC2F/title-r2.png"), ("logos/777AAC2F-r2-drop.png", "snes/777AAC2F/title-r2-drop.png"),
                     ("logos/D138F224-r5.png", "snes/D138F224/title-r5.png"), ("logos/D138F224-yi-glyphs.png", "snes/D138F224/yi-glyphs.png"),
                     ("logos/SLUS-00067.png", "psx/SLUS-00067/title.png"), ("logos/MK-51052-2.png", "dreamcast/MK-51052-2/title.png"),
                     ("clip-pictures/A game (USA)-20261201-154500.mp4.png", "clips/A game (USA)-20261201-154500.mp4.png"), ("clip-pictures/lengths.cfg", "clips/lengths.cfg"),
                     ("ra/badges/12345.png", "retroachievements/12345.png"), ("ra/badges/12345_lock.png", "retroachievements/12345_lock.png")):
        moves["states/" + old] = ("art/" + new, blob(old))
    moves["states/logos/%s-r3.png" % SMW] = ("art/snes/%s/title-r3.png" % SMW, picture(TITLE, 200, 60, HERO))
    for f in ("cache/rom-12345678.sfc", "cache/yi-A game-panels.png", "cache/core-z/A game.srm", "archives.cache", "load-times.cfg"):
        moves["states/" + f] = ("cache/" + f.replace("cache/", "", 1), blob(f))
    stays = {"states/A game (USA)" + x: blob(x) for x in (".auto.state", ".auto.state.png", ".quick.state", ".quick.state.ra", ".quick.state.undo", ".cfg", ".cheats", ".patches",
                                                          ".played", ".achievements", ".game.bmp", ".map.bmp", ".discs")}
    stays.update({"states/A game (USA).slot%d.state%s" % (i, x): blob("slot %d%s" % (i, x)) for i in range(10) for x in ("", ".png", ".ra", ".undo")})
    stays.update({"states/" + f: blob(f) for f in ("retrodx.cfg", "retrodx-installed.cfg", "retrodx-skip.cfg", "surprise.cfg", "vmu-sync/records.txt", "vmu-sync/backups/T1205N.A1.bin",
                                                   "retroarch/A game (USA).state.ra", "screenshots/A game (USA)-20261201-153000.png", "clips/A game (USA)-20261201-154500.mp4",
                                                   "steamgriddb/key.cfg", "ra/login.cfg", "something of the player's/notes.txt")})
    stays.update({"logos/%s.png" % x: blob(x) for x in ("777AAC2F", "SLUS-00067")})
    # (2.1's own, there before the move: a cartridge's label, a console's logo)
    stays.update({"art/snes/%s/label.jpg" % SMW: blob("label"), "art/consoles/snes.png": blob("console")})
    gone = {"states/" + f: blob(f) for f in ("update/retrods-v2.0.1-updater-android-update.apk", "retrodx/retrodx-dev-10.apk", "retrodx/retrodx-dev-11.apk", "retrodx/retrodx-dev-12.apk.part")}
    old = dict({f: d for f, (_, d) in moves.items()}, **stays)

    def start(name, home, **settings):
        """RetroDS at its list (Super Mario World chosen, its hero and logo from SteamGridDB): the log, both screens"""
        r = look.run("smw", "list", "90 SHOT:list", out=os.path.join(out, name), home=home,
                     settings=dict({"steamgriddb": 1, "steamgriddb_key": "offlinetestkey1", "launchbox": 0, "retroachievements": 0}, **settings))
        return r["log"], np.asarray(r["windows"]["list"].convert("RGB")).astype(int)

    def new_home(name, files):
        home = os.path.join(out, name)
        for root, dirs, _ in os.walk(home):
            for x in dirs:
                os.chmod(os.path.join(root, x), 0o755)
        shutil.rmtree(home, ignore_errors=True)
        put(home, files)
        return home

    def wrong(home, want, absent=()):
        """what isn't as wanted there"""
        got = folder_files(home)
        return ["%s %s" % (f, "missing" if f not in got else "changed") for f, d in want.items() if got.get(f) != d] + [f + " still there" for f in absent if f in got]

    def art_shown(pic):
        """the hero and the logo over it on the top screen"""
        return all(int((np.abs(pic[:1080] - c).max(2) < 30).sum()) > n for c, n in ((HERO, 200000), (LOGO, 5000)))

    def say(ok, what, bad):
        report("artmoved", ok and not bad, what + ("" if ok and not bad else ": " + ("; ".join(bad[:6]) or "no")))

    after = dict({new: d for new, d in moves.values()}, **stays)
    home = new_home("home", dict(old, **gone))
    log, moved = start("first", home)
    say(True, "%d files out of states/ to their new places, %d left as they were, %d old downloads deleted" % (len(moves), len(stays), len(gone)), wrong(home, after, list(moves) + list(gone)))
    left = sorted(d for d in ("steamgriddb", "logos", "clip-pictures", "ra", "cache", "update", "retrodx") if os.path.isdir(os.path.join(home, "states", d)))
    say(left == ["ra", "steamgriddb"], "the emptied folders gone (%s stay, for the desktop's sign-ins)" % ", ".join(left), [])
    say(all(os.path.exists(os.path.join(home, d, ".nomedia")) for d in ("art", "cache")), "art/ and cache/ kept out of Android's gallery", [])
    say(art_shown(moved) and "sgdb: GET" not in log and "logo: %s " % SMW not in log, "the player's art shown from there, nothing asked for or made again", [])
    log, again = start("again", home)
    say("folders:" not in log and (again == moved).all(), "a second start moves nothing and shows the same", wrong(home, after))

    # an older version used since: it fetched the art again, and made a clip and a logo
    theirs = {"states/steamgriddb/%s/art.cfg" % SMW: picks("Another"), "states/steamgriddb/%s/hero.jpg" % SMW: blob("their hero"), "states/logos/%s-r3.png" % SMW: blob("their logo"),
              "states/clip-pictures/lengths.cfg": blob("their lengths")}
    added = {"states/steamgriddb/SLUS-00594/art.cfg": ("art/psx/SLUS-00594/art.cfg", blob("new pick")), "states/clip-pictures/B.mp4.png": ("art/clips/B.mp4.png", blob("new clip"))}
    put(home, dict(theirs, **{f: d for f, (_, d) in added.items()}))
    log, back = start("older-since", home)
    say((back == moved).all(), "an older version used since: what's in art/ wins, its own left where it is, what's new moved",
        wrong(home, dict(after, **theirs, **{n: d for n, d in added.values()}), list(added)))

    # folders that can't be moved (one that can't be written can't change its parent)
    home = new_home("locked", old)
    locked = [os.path.join(home, "states", d) for d in ("steamgriddb/%s/thumbs" % SMW, "steamgriddb/SLUS-00067", "logos", "clip-pictures", "ra/badges", "cache")]
    for d in locked:
        os.chmod(d, 0o555)
    log, there = start("cant", home)
    kept = {f: d for f, (_, d) in moves.items() if any(os.path.join(home, f).startswith(d2 + "/") for d2 in locked) or f.startswith("states/steamgriddb/%s/" % SMW)}
    say("folders: can't move" in log and "sgdb: GET" not in log and "logo: %s " % SMW not in log and (there == moved).all(),
        "folders that can't be moved: %d files read where they are, whole, and the screens the same" % len(kept), wrong(home, dict(stays, **kept)))
    for d in locked:
        os.chmod(d, 0o755)
    log, there = start("cant-then", home)
    say((there == moved).all(), "moved at the next start that can", wrong(home, after, list(moves)))

    # a move cut short: half of a game's art over, its picks still to come
    half = dict(old)
    half["art/snes/%s/hero.png" % SMW] = half.pop("states/steamgriddb/%s/hero.png" % SMW)
    half["art/snes/%s/look.cfg" % SMW] = half.pop("states/steamgriddb/%s/look.cfg" % SMW)
    half["art/snes/%s/.moving" % SMW] = b""
    home = new_home("half", half)
    log, there = start("cut-short", home)
    say((there == moved).all(), "a move cut short goes on at the next start", wrong(home, after, list(moves) + ["art/snes/%s/.moving" % SMW]))

    # asset_dir set to the states folder: its logos/ are the player's own, its cache/ is the cache already
    home = new_home("shared", old)
    log, _ = start("shared-start", home, asset_dir=os.path.join(home, "states"))
    want = {f: d for f, d in old.items() if f.startswith(("states/logos/", "states/cache/"))}
    want.update({"states/" + n: d for n, d in moves.values() if "/title" not in n and "glyphs" not in n})
    say(True, "asset_dir the states folder: the player's own logos and the cache left alone", wrong(home, want))


def game_settings_deleted(rom, data, out):
    """Settings > System > Delete per-game settings (#271): every game's own file goes, and nothing else."""
    sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
    import look
    home = os.path.join(out, "home")
    games_ = {"states/%s.cfg" % g: b"scale = 2\n" for g in ("Super Mario World (USA)", "A game", "retrodx 2")}
    others = {"states/" + f: ("# %s\n" % f).encode() for f in ("prefs.cfg", "library.cfg", "hotkeys.cfg", "retrodx.cfg", "retrodx-installed.cfg", "retrodx-skip.cfg", "surprise.cfg",
                                                               "A game.slot0.state", "A game.played", "steamgriddb/key.cfg")}
    others["states/update.cfg"] = b"skip = 9.9.9\n"
    put(home, dict(games_, **others, **{"states/load-times.cfg": b"A game = 5\n"}))
    script = ["60 START", "+4 -", "+10 DOWN", "+4 -"] + ["+6 DOWN", "+4 -"] * 2 + ["+6 RIGHT", "+4 -", "+6 A", "+4 -"] + ["+10 DOWN", "+4 -"] * 5 + ["+10 RIGHT", "+4 -"] + \
        ["+10 SHOT:row", "+2 A", "+4 -", "+10 SHOT:asked", "+2 A", "+4 -", "+10 SHOT:done"]
    r = look.run("smw", "list", "\n".join(script), out=os.path.join(out, "run"), home=home)
    got = folder_files(home)
    said = re.search(r"settings: deleted (\d+) per-game", r["log"])
    left = [f for f in games_ if f in got]
    lost = [f for f in others if f not in got or (got[f] != others[f] and f != "states/update.cfg")]
    report("gamecfg", bool(said) and said.group(1) == str(len(games_)) and not left and not lost and b"skip = 9.9.9" in got.get("states/update.cfg", b"") and "cache/load-times.cfg" in got,
           "%s games' own settings deleted%s%s" % (said.group(1) if said else "no", ", left: " + ", ".join(left) if left else "", ", lost or changed: " + ", ".join(lost) if lost else ", RetroDX's files, the load times and the rest as they were"))


def vmu_pro_network(rom, data, out):
    """VMU Manager with a VMU Pro on the network (tools/vmupro_mock.py: its
    messages, as slow as the real one, one connection at a time), so
    src/vmupro.c and the job's thread run with something answering (#290);
    the other cases use a folder. At once, under the sanitizers (make app-asan):
      left     Sync, B with six of the eight cards still to go, the page
               opened again: it waits, saying so, and then reads the cards
               as the sync left them
      reading  B while the cards are being read, and the page opened again:
               the first reading stops, the second gets all of them
      gone     the VMU Pro is switched off halfway through its second card:
               the page says so, and no card on the Duo changes"""
    from concurrent.futures import ThreadPoolExecutor
    sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
    import dc_disc
    import look
    import regress
    import vmupro_mock
    asan = os.path.exists(regress.APP_ASAN)
    sync, again = ["+4 DOWN", "+4 -", "+8 A", "+4 -"], ["+4 B", "+4 -", "+20 SHOT:list", "+2 TAP:bottom:0.192,0.938"]
    runs = {
        "left": (8, {"write_s": 0.8}, ["60 -"] + sync + ["+10 -"] + again + ["+30 SHOT:waiting", "+400 SHOT:read"]),
        "reading": (5, {"answer_s": 0.15}, ["60 -"] + again + ["+500 SHOT:read"]),
        "gone": (4, {"write_s": 0.3, "gone_at_write": 2}, ["60 -"] + sync + ["+120 SHOT:gone"]),
    }

    def one(name):
        n, pro_is, script = runs[name]
        work = os.path.join(out, name)
        home = os.path.join(work, "home")
        sync_dir = os.path.join(home, "states", "vmu-sync")
        os.makedirs(sync_dir, exist_ok=True)
        sets = [{"name": "Card Test %d" % (k + 1), "i": 31 + k, "of": 1, "discs": [1], "cards": {"1": k % 3 + 1}} for k in range(n)]
        env = {"RETRODS_NOW": "1798603200", "TZ": "UTC", "RETRODS_VMUSYNC_GAME": "T0031N", "RETRODS_VMUSYNC": "network=1", "SDL_RENDER_DRIVER": "opengles2"}
        if asan:
            env.update(games.sanitizer_env(), RETRODS_CORE=regress.CORE, RETRODS_PSX_CORE=regress.PSX_CORE, RETRODS_DC_CORE=regress.DC_CORE)
        with vmupro_mock.VmuPro(os.path.join(home, "vmupro"), **pro_is) as pro:
            with open(os.path.join(sync_dir, "vmupro.txt"), "w") as f:
                f.write(pro.address + "\n")
            r = look.run("dc", "list", "\n".join(script), out=work, paced=True, home=home, fill_discs={"sets": sets}, env_extra=env,
                         settings={"save_dir": "", "game_start_animation": "off"}, app=regress.APP_ASAN if asan else None)
        there = 0
        for s in sets:
            card = os.path.join(pro.folder, "Dreamcast", "T%04dN" % s["i"], "T%04dN-1.vmu" % s["i"])
            if os.path.exists(card):
                there += open(card, "rb").read() == dc_disc.card(s["cards"]["1"])
        r["log"] += "\n".join(pro.log) + "\n"
        with open(os.path.join(work, "retrods.log"), "w") as f:
            f.write(r["log"])
        return r, there
    with ThreadPoolExecutor(len(runs)) as pool:
        got = dict(zip(runs, pool.map(one, runs)))

    def say(name, what, ok):
        report("vmupronet", bool(ok), "%s: %s" % (name, what))
    for name, (r, there) in got.items():
        log, n = r["log"], runs[name][0]
        san = regress.SAN_ERR.search(log)
        say(name, "ran to its end%s%s" % (", with the sanitizers" if asan else ", NO sanitizers (make app-asan)", "; " + san.group(1) if san else ""), r["code"] == 0 and not san and not r["missing"])
        say(name, "every card on the Duo as it was", len(re.findall(r"^made card: .*: as it was$", log, re.M)) == n)
    log, there = got["left"][0]["log"], got["left"][1]
    closed, done = log.find("vmusync: the page closed"), log.find("vmusync: the page was closed; its work is done, 8 of 8 card(s) written")
    opened, read = log.find("vmusync: the page,", closed), log.find("vmusync: the VMU Pro's cards", closed)
    say("left", "opened again before the sync was done, which wrote all 8 cards (%d right on the VMU Pro)" % there, 0 < closed < opened < done and there == 8)
    say("left", "it waited, saying so, then read the cards", 0 < log.find("vmusync: waiting for the page's earlier work", closed) < done < read and log.startswith("vmusync: the VMU Pro's cards read", read))
    say("left", "each as the sync wrote it: nothing left to copy", len(re.findall(r"^vmusync: T00\d\dN: the VMU Pro's 1 channel\(s\), at the sync: nothing$", log[read - 2000 if read > 2000 else 0:], re.M)) >= 8)
    log = got["reading"][0]["log"]
    stopped, read = log.find("vmusync: the page was closed; its reading stopped"), log.find("vmusync: the VMU Pro's cards read")
    say("reading", "the first reading stopped, then the second read the cards", 0 < stopped < read and len(re.findall(r"^vmusync: the VMU Pro's cards read", log, re.M)) == 1 and "cards not read" not in log)
    log, there = got["gone"][0]["log"], got["gone"][1]
    say("gone", "the page says so: 1 written, then no answer", re.search(r"^vmusync: 1 card\(s\) written to the VMU Pro: the VMU Pro stopped answering", log, re.M))
    say("gone", "the one it took is whole, and there's no other (%d)" % there, there == 1)


CHECKS = {
    "artmoved": ("smw", art_moved),
    "gamecfg": ("smw", game_settings_deleted),
    "conlogos": ("smw", console_logos),
    "discpics": ("smw", disc_pictures),
    "startsaved": ("smw", start_saved),
    "updver": ("smw", update_version),
    "updmarks": ("smw", update_marks),
    "statesnap": ("smw", state_snap),
    "vmupronet": ("smw", vmu_pro_network),
}
