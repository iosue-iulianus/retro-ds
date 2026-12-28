#!/usr/bin/env python3
"""A game's voice read from its disc and decoded (#263): a voice of our own,
encoded by tools/dc_disc.py, on a made-up disc's fifth track (.gdi and .chd,
where chdman is), read back by the app's own code (build/host/sap-check) and
compared sample for sample; and a disc without one. make test-sap runs it."""
import array
import os
import shutil
import subprocess
import sys
import tempfile

import dc_disc

CHECK = os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))), "build/host/sap-check")
results = []


def check(what, ok):
    results.append(ok)
    print("%s: %s" % ("ok" if ok else "FAIL", what))


def read(disc, out, name=dc_disc.VOICE):
    if os.path.exists(out):
        os.remove(out)
    r = subprocess.run([CHECK, disc, name, out], capture_output=True, text=True)
    if r.returncode or not os.path.exists(out):
        return r.stdout.strip() + r.stderr, None
    with open(out, "rb") as f:
        both = array.array("h", f.read())
    return r.stdout.strip(), (both[0::2].tolist(), both[1::2].tolist())


with tempfile.TemporaryDirectory() as tmp:
    out = os.path.join(tmp, "out.pcm")
    file, sides = dc_disc.voice(1.3)
    for form in ["gdi"] + (["chd"] if shutil.which("chdman") else []):
        disc = dc_disc.set_disc(os.path.join(tmp, form), "Test", "T1205N", 2, 2, form, says=file)
        said, got = read(disc, out)
        check(".%s: %s, each sample as it was encoded" % (form, said), got == (sides[0], sides[1]))
        check(".%s: the name in small letters" % form, read(disc, out, dc_disc.VOICE.lower())[1] is not None)
        check(".%s: a file that isn't there" % form, read(disc, out, dc_disc.VOICE + "X")[0] == "none")
        none = dc_disc.set_disc(os.path.join(tmp, form + "-none"), "Test", "T1205N", 1, 2, form)
        check(".%s: a disc without one" % form, read(none, out)[0] == "none")
print("%d of %d passed" % (sum(results), len(results)))
sys.exit(not all(results))
