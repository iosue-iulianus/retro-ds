"""The app's own checks (tools/check_games.py runs them), in a file of
their own so that a change here runs their own cases, not every game's
(tools/regress_changed.py, #215).

The app itself, whichever game it has (filed under Super Mario World):
  updver     the updater against tools/update_mock.py: a test build (a
             -suffix in VERSION) isn't offered the release it was made from;
             a beta (-beta.N, -rc.N) is offered its release (#159)
  statesnap  a state holding a block RetroDS no longer reads (SNAP) loads, both
             screens as from the state without it (#14)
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


CHECKS = {
    "updver": ("smw", update_version),
    "statesnap": ("smw", state_snap),
}
