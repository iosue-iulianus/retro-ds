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
    import socket
    import zipfile
    sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
    import look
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
        with socket.socket() as sk:
            sk.bind(("127.0.0.1", 0))
            port = sk.getsockname()[1]
        srv = subprocess.Popen([sys.executable, os.path.join(REPO, "tools", "update_mock.py"), "--zip", z, "--version", ver, "--port", str(port)],
                               stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True)
        try:
            for _ in range(50):
                try:
                    socket.create_connection(("127.0.0.1", port), timeout=0.2).close()
                    break
                except OSError:
                    time.sleep(0.1)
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


CHECKS = {
    "conlogos": ("smw", console_logos),
    "discpics": ("smw", disc_pictures),
    "startsaved": ("smw", start_saved),
    "updver": ("smw", update_version),
    "updmarks": ("smw", update_marks),
    "statesnap": ("smw", state_snap),
}
