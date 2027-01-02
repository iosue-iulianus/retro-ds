"""The names of Sony's library routines in a PlayStation program (#226), for
the mapping kit: a game was linked with the PsyQ development kit's libraries,
whose code is the same in every game but for the addresses in it. The
signatures (each library object's bytes, those that vary left out, and the
routines in it) are someone else's and carry no license, so they stay on the
PC beside the repository (docs/MAPPING.md, step 6).

Only for the program the disc boots. In a stage's file the small ones fit
routines of the game's own: in Symphony of the Night one of 29 bytes was in
58 of 60 files, under five names."""
import collections
import glob
import json
import os
import re

import numpy as np

BESIDE = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
LEAST = 12   # (bytes that don't vary: a call of the console's own routines is 16, all of them fixed)

Object = collections.namedtuple("Object", "version name sig routines")


def home():
    return os.environ.get("RAMKIT_PSYQ") or os.path.join(BESIDE, "toolchain", "psyq-signatures")


def read(folder):
    """every object of every version: VERSION/LIBRARY.json, [{name, sig: "0A ?? ...", labels: [{name, offset}]}]"""
    out = []
    for path in sorted(glob.glob(os.path.join(folder, "[0-9]*", "*.json"))):
        version, library = path.split(os.sep)[-2:]
        for o in json.load(open(path)):
            sig = o.get("sig", "").split()
            # (loc_ and text_: places inside a routine, not routines)
            routines = [(x["offset"], x["name"]) for x in o.get("labels", []) if x["offset"] < len(sig) and not re.match("loc_|text_", x["name"])]
            if routines and sum(b != "??" for b in sig) >= LEAST:
                out.append(Object(version, "%s/%s" % (library[:-5], o["name"]), sig, routines))
    return out


def places(words, where, obj):
    """where an object is in the program (its words, and {a word: its places}), looked for by its rarest word"""
    n = len(obj.sig) // 4
    fixed = np.array([b != "??" for b in obj.sig[:4 * n]], bool)
    want = np.array([0 if b == "??" else int(b, 16) for b in obj.sig[:4 * n]], np.uint8).view("<u4")
    mask = (fixed * np.uint8(255)).view("<u4")
    best = None
    for k in np.nonzero(mask == 0xFFFFFFFF)[0].tolist():
        hits = where.get(int(want[k]))
        if hits is None:
            return []
        if best is None or len(hits) < len(best[1]):
            best = k, hits
    if best is None:
        return []
    return [4 * (p - best[0]) for p in best[1] if 0 <= p - best[0] <= len(words) - n and not ((words[p - best[0]:p - best[0] + n] ^ want) & mask).any()]


def match(data, base, objects):
    """(the version, [(address, name)], how many objects fit more than one place or name and were left out)"""
    words = np.frombuffer(data[:len(data) // 4 * 4], "<u4")
    where = collections.defaultdict(list)
    for i, w in enumerate(words.tolist()):
        where[w].append(i)
    by = collections.defaultdict(list)
    for o in objects:
        at = places(words, where, o)
        if at:
            by[o.version].append((o, at))
    if not by:
        return "", [], 0
    # the version most of the program's bytes are from: a game is built with one
    version = max(sorted(by), key=lambda v: sum(len(o.sig) for o, at in by[v] if len(at) == 1))
    left, taken, names = 0, [], {}
    for o, at in sorted(by[version], key=lambda x: -sum(b != "??" for b in x[0].sig)):
        # (two routines of the libraries can be the same but for the addresses in them: SsInit and SsInitHot)
        twins = [p for p, a in by[version] if p is not o and p.sig == o.sig and p.routines != o.routines]
        if len(at) != 1 or twins:
            left += 1
            continue
        if any(at[0] < z and at[0] + len(o.sig) > a for a, z in taken):
            continue
        taken.append((at[0], at[0] + len(o.sig)))
        for off, name in o.routines:
            names.setdefault(base + at[0] + off, name)
    return version, sorted(names.items()), left


def checks(check):
    def sig(data, *vary):
        return " ".join("??" if i in vary else "%02X" % b for i, b in enumerate(data))
    a, b, c = bytes(range(1, 33)), bytes(range(101, 125)), bytes(range(200, 216))
    objects = [Object("350", "LIB/A.OBJ", sig(a, 4, 5, 6).split(), [(0, "First"), (16, "Second")]), Object("350", "LIB/B.OBJ", sig(b).split(), [(0, "Twice")]),
               Object("350", "LIB/C.OBJ", sig(c, 0, 1).split(), [(0, "One")]), Object("350", "LIB/D.OBJ", sig(c, 0, 1).split(), [(0, "Other")]), Object("400", "LIB/B.OBJ", sig(b).split(), [(0, "Twice")])]
    data = bytes(8) + a[:4] + b"\x99\x98\x97" + a[7:] + bytes(8) + b + c + b + bytes(5)
    check("PsyQ's signatures: one place and one name, else left out", match(data, 0x80010000, objects), ("350", [(0x80010008, "First"), (0x80010018, "Second")], 3))
    check("PsyQ's signatures: none there", match(bytes(64), 0x80010000, objects), ("", [], 0))
