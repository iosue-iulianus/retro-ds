#!/usr/bin/env python3
"""The mapping kit (#46): find where a game keeps something, and prove it.
How to map a game with it, step by step: docs/MAPPING.md.

Take snapshots (the harness does it: tools/retrods-harness.c):
  ramkit.py run GAME [STATE] SCRIPT -o DIR     GAME: a tag (tools/games.py) or a
        ROM or disc's path; STATE: a test state's name or path, or "fresh";
        SCRIPT: the harness's lines, a file or inline with ';', and
        `snap NAME`: NAME.ram, NAME.vram, NAME.png and NAME.state

Find it, in snapshots (.ram work RAM; .srm a battery save; .vram video
memory; anything else as plain bytes from 0):
  ramkit.py diff --on A.ram B.ram --off C.ram D.ram    the same in every --on,
        different in every --off (--unchanged: the --off agree with each
        other; --changed: they don't)
  ramkit.py bits A.ram B.ram C.ram             bits only ever set along the series
  ramkit.py find FILE (--u8|--u16|--u32 N | --ascii S | --text S | --hex BYTES)
        --text: letters stored as any numbers in alphabet order (a game's own
        font); --step 2: every other byte (a tilemap's words)
  ramkit.py track A.ram B.ram C.ram --values 5,4,3 [--offset N|any] [--bcd]
        what held those values in turn (--offset any: each off by the same
        amount, as lives stored one less than shown)
  ramkit.py track A.ram B.ram C.ram --moves up,same,down
        what went up, stayed, went down (also: changed, any)
  ramkit.py first GAME [STATE] SCRIPT ADDR[,LEN]... [--to HEX]
        the first frame of SCRIPT where the address changes (or is HEX)

Prove it (in the harness only; nothing here writes to a player's game):
  ramkit.py prove GAME [STATE] ADDR=HEX... [--before SCRIPT] [--after SCRIPT]
        [--hold] -o PIC.png
        runs on without the write and with it, and puts the two pictures side
        by side, a row for each line of --after ("wait 30"). HEX's length is
        the size: 05 a byte, 0005 two. --hold writes it again every frame.
        "sram+OFFSET=HEX": the battery save's memory

Names (tools/labels/CODE.txt: a file for each version of a game, by its
ROM's CRC32 or its disc's code). Every command prints them; any ADDR may be
one:
  ramkit.py labels [CODE]                      a file's names, or every file
  ramkit.py carry OLD_DIR NEW_DIR [--write]    another version's addresses: the
        same script's snapshots of both, each name matched by its values.
        Where the other version played out differently a snapshot doesn't
        fit: it says which, for which names, and goes by the others. A name
        it can't tell apart is said and not written

The same states on another version of the game (a state loads only in its own):
  ramkit.py presses STATE                      every press and wait from
        power-on to a state the kit made, from the script.txt beside it and
        beside the state that one loaded, and so on: a script for `run`
  ramkit.py remake GAME STATE... -o DIR [--late N [--long 250]] [-j JOBS]
        the same presses in GAME: DIR/NAME.ram, .vram, .png and .state each,
        for `carry` and `prove`. --late: N more frames after every press
        followed by a wait of --long frames or more (a screen loading), for
        a version that takes N longer to load one

Which code, and what it means (Super Nintendo; scripts/build-cores.sh watch, once):
  ramkit.py who GAME [STATE] SCRIPT WHERE... [--reads] [--before SCRIPT] [--all]
        the instructions that write (--reads: or read) it while SCRIPT runs:
        the frames, the values, who called. WHERE: an address, a name,
        sram+0016, rom+0123, vram+0500 or cgram+0100, with ,LEN if more than
        its name says. --before: played first, unwatched. --all: every time
  ramkit.py trace GAME [STATE] SCRIPT           only play it and keep what ran
  ramkit.py uses GAME WHERE... [--routines]     every instruction that touched
        it, in all the runs `who` and `trace` have kept (build/ramkit/code/)
  ramkit.py code GAME WHERE [--around N] [--m 8|16 --x 8|16]
        the routine an instruction is in, disassembled with the names; its
        lines say how often each ran, what it read or wrote, `?` if not run
  ramkit.py callers GAME WHERE                  what calls it: seen, or only
        written in the ROM (it may be data), or kept in a table of pointers
  ramkit.py tables GAME WHERE [--len N]         the ROM its routine reads
  ramkit.py dma GAME [WHERE]                    what DMA put there, from where
  ramkit.py watched [GAME...]                   the watched core plays as the
        normal one: every frame's memory, video memory and picture

On the PlayStation and the Dreamcast (scripts/build-cores.sh watch swanstation,
or flycast, once) `who` and `watched GAME` are the same, and each instruction
comes with the file of the disc it's from. WHERE: work RAM only. What the
console's other chips write is named too.

Pictures:
  ramkit.py tiles FILE.vram -o PIC.png [--bpp 2|4|8] [--at HEX] [--count N]
        [--palette N|all] [--state FILE.state | --pal FILE.ram:ADDR]
        Super Nintendo tiles, with the palettes the console held (from the
        state saved with the snapshot) or a copy in the game's memory
  ramkit.py tiles FILE.vram -o PIC.png [--rect X,Y,W,H] [--bpp 4|8 --clut X,Y]
        PlayStation video memory, in its own colours or by a palette in it

  ramkit.py test        the self-test on made-up memory (no games)
  ramkit.py selftest    addresses RetroDS already reads, found again with the
        kit in the owner's games (docs/MAPPING.md, "The self-test")

Common: --size 1|2|4, --range START:END (hex), --max N (lines, 40), --game
CODE (whose names; else the snapshots' folder says, from its log.txt),
--unaligned (PlayStation, Dreamcast: values at any address).
Everything the kit writes is the game's (memory, pictures, states): it
stays out of the repository. tools/labels/ holds addresses and names only.
"""
import argparse
import glob
import concurrent.futures
import os
import re
import shutil
import struct
import subprocess
import sys
import tempfile
import zlib

import numpy as np
from PIL import Image, ImageDraw

import games
import ramkit_code as C
import ramkit_ghidra
import ramkit_more
import ramkit_watch

REPO = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
LABELS = os.path.join(REPO, "tools", "labels")
HARNESS = os.path.join(REPO, "build", "host", "retrods-harness")
CORES = {"snes": "bsnes", "psx": "swanstation", "dreamcast": "flycast"}
DTYPE = {1: "<u1", 2: "<u2", 4: "<u4"}


class KitError(Exception):
    pass


# ---- the consoles' addresses: src/system.c's table, not a second one ----

def read_systems(path=os.path.join(REPO, "src", "system.c")):
    """{key: (ramBase, ramMask, [extensions])} from system.c's table"""
    src = open(path).read()
    exts = {m[1]: re.findall(r'"(\w+)"', m[2]) for m in re.finditer(r"(\w+)\[\] = \{([^}]*)\}", src)}
    out = {}
    for block in re.split(r"\n\t\[SYS_", src)[1:]:
        got = {k: re.search(r"\.%s = ([^,\n]+)" % k, block) for k in ("key", "ramBase", "ramMask", "exts")}
        if all(got.values()):
            out[got["key"][1].strip('"')] = (int(got["ramBase"][1], 16), int(got["ramMask"][1], 16), exts.get(got["exts"][1], []))
    if not out:
        raise KitError("no console found in %s: has its table changed?" % path)
    return out


SYSTEMS = read_systems()


def system_of_rom(path):
    ext = path.rsplit(".", 1)[-1].lower()
    for key, (_, _, exts) in SYSTEMS.items():
        if ext in exts:
            return key
    raise KitError("%s isn't a game RetroDS plays" % path)


# ---- snapshots ----

class Snap:
    """a file of memory: its bytes, and the address its first byte has"""

    def __init__(self, path, data=None, system=None):
        self.path = path
        self.name = os.path.splitext(os.path.basename(path))[0]
        if data is None and not os.path.exists(path):
            raise KitError("no snapshot %s" % path)
        self.b = np.fromfile(path, np.uint8) if data is None else np.frombuffer(bytes(data), np.uint8)
        self.base, self.prefix, self.system = 0, "", None
        ext = path.rsplit(".", 1)[-1].lower()
        if ext == "ram":
            for key, (base, mask, _) in SYSTEMS.items():
                if len(self.b) == mask + 1 and system in (None, key):
                    self.base, self.system = base, key
            if self.system is None:
                raise KitError("%s: %d bytes is no console's work RAM (src/system.c)" % (path, len(self.b)))
        elif ext == "srm":
            self.prefix = "sram+"
        elif ext == "vram":
            self.prefix = "vram+"

    def aligned(self):
        return self.system in ("psx", "dreamcast")


def addr_text(snap, index):
    return "%s%0*X" % (snap.prefix, 4 if snap.prefix else 6, snap.base + int(index))


def index_of(snap, addr):
    """an address (a mirror too) as a place in the snapshot, or None"""
    if snap.system == "snes" and addr < 0x2000:
        addr += snap.base   # (the first 8 KB, as a bank's own: 0998)
    elif snap.system in ("psx", "dreamcast"):
        addr = snap.base + (addr & SYSTEMS[snap.system][1])
    i = addr - snap.base
    return i if 0 <= i < len(snap.b) else None


def load(paths, system=None):
    snaps = [Snap(p, system=system) for p in paths]
    for s in snaps[1:]:
        if len(s.b) != len(snaps[0].b) or s.prefix != snaps[0].prefix:
            raise KitError("%s and %s aren't the same kind of snapshot" % (snaps[0].path, s.path))
    return snaps


def values(snap, size, step=1):
    """the value at every address (little-endian), every step bytes"""
    if size == 1:
        return snap.b[::step]
    n = len(snap.b) - size + 1
    if step == size:
        return snap.b[:len(snap.b) // size * size].view(DTYPE[size])
    out = np.zeros(n, DTYPE[size])
    for k in range(size):
        out |= snap.b[k:n + k].astype(DTYPE[size]) << np.array(8 * k, DTYPE[size])
    return out[::step]


def parse_range(s):
    if not s:
        return None
    try:
        a, b = s.split(":")
        return int(a, 16), int(b, 16)
    except ValueError:
        raise KitError("--range is START:END, hex: %s" % s)


def in_range(snap, hits, rng):
    """indices inside a START:END range of addresses"""
    if not rng:
        return hits
    a = hits + snap.base
    return hits[(a >= rng[0]) & (a < rng[1])]


# ---- finding ----

def diff(on, off, size=1, mode=None, step=1):
    vs, ws = [values(s, size, step) for s in on], [values(s, size, step) for s in off]
    ok = np.ones(len(vs[0]), bool)
    for v in vs[1:]:
        ok &= v == vs[0]
    for w in ws:
        ok &= w != vs[0]
    same = np.ones(len(vs[0]), bool)
    for w in ws[1:]:
        same &= w == ws[0]
    if mode == "unchanged":
        ok &= same
    elif mode == "changed":
        ok &= ~same
    return np.nonzero(ok)[0] * step


def bits(snaps, size=1, step=1):
    vs = [values(s, size, step) for s in snaps]
    ok = vs[0] != vs[-1]
    for a, b in zip(vs, vs[1:]):
        ok &= (a & b) == a
    return np.nonzero(ok)[0] * step


def to_bcd(n):
    return int(str(n), 16)


def track_values(snaps, want, size=1, step=1, offset=0, bcd=False):
    """where the snapshots hold want's values in turn, each plus offset (None: any one amount)"""
    if len(want) != len(snaps):
        raise KitError("%d snapshots and %d values: one each" % (len(snaps), len(want)))
    top = 1 << (8 * size)
    if bcd:
        want = [to_bcd(w) for w in want]
    vs = [values(s, size, step).astype(np.int64) for s in snaps]
    if offset is None:
        d = vs[0] - want[0]
        ok = np.ones(len(d), bool)
        for v, w in zip(vs[1:], want[1:]):
            ok &= v - w == d
    else:
        ok = np.ones(len(vs[0]), bool)
        for v, w in zip(vs, want):
            ok &= v == (w + offset) % top
    return np.nonzero(ok)[0] * step


MOVES = {"up": lambda a, b: b > a, "down": lambda a, b: b < a, "same": lambda a, b: a == b,
         "changed": lambda a, b: a != b, "any": lambda a, b: np.ones(len(a), bool)}


def track_moves(snaps, moves, size=1, step=1):
    if len(moves) != len(snaps) - 1:
        raise KitError("%d snapshots have %d moves between them, not %d" % (len(snaps), len(snaps) - 1, len(moves)))
    vs = [values(s, size, step) for s in snaps]
    ok = np.ones(len(vs[0]), bool)
    for m, a, b in zip(moves, vs, vs[1:]):
        if m not in MOVES:
            raise KitError("a move is one of %s, not %s" % (", ".join(MOVES), m))
        ok &= MOVES[m](a, b)
    return np.nonzero(ok)[0] * step


def find_bytes(snap, pat, align=1):
    data, out, p = snap.b.tobytes(), [], -1
    while True:
        p = data.find(pat, p + 1)
        if p < 0:
            return np.array(out, np.int64)
        if p % align == 0:
            out.append(p)


def find_text(snap, text, step=1):
    """text in a font of the game's own: each letter some number plus its place
    in the alphabet (capitals and small letters apart, digits too); anything
    else in the text matches any byte. [(index, what 'A', 'a' or '0' is)]"""
    groups = {}
    for i, ch in enumerate(text):
        for first in ("A", "a", "0"):
            if first <= ch <= chr(ord(first) + (9 if first == "0" else 25)):
                groups.setdefault(first, []).append((i * step, ord(ch) - ord(first)))
    if sum(len(set(v for _, v in g)) - 1 for g in groups.values()) < 2:
        raise KitError("too little to go on: at least three different letters of one case")
    b = snap.b.astype(np.int16)
    n = len(b) - (len(text) - 1) * step
    ok = np.ones(max(n, 0), bool)
    for g in groups.values():
        i0, v0 = g[0]
        zero = b[i0:i0 + n] - v0
        ok &= zero >= 0
        for i, v in g[1:]:
            ok &= b[i:i + n] - v == zero
    hits = np.nonzero(ok)[0]
    return [(int(h), {k: int(b[h + g[0][0]] - g[0][1]) for k, g in groups.items()}) for h in hits]


# ---- names ----

class Label:
    """each: a value's size; count: how many there are in a row (an array, a slot each: `2x26`), 0 for one"""

    def __init__(self, addr, size, name, what="", how=None, sram=False, count=0):
        self.addr, self.size, self.name, self.what, self.how, self.sram = addr, size * max(count, 1), name, what, how or [], sram
        self.each, self.count = size, count

    def proven(self):
        """False while its notes say "not proven": taken from someone's map or list, or carried from another version"""
        return not any("not proven" in h for h in self.how)

    def text(self):
        a = ("sram+%04X" if self.sram else "%06X") % self.addr
        lines = ["%s %d%s %s%s" % (a, self.each, "x%d" % self.count if self.count else "", self.name, "  " + self.what if self.what else "")]
        return "\n".join(lines + ["    " + h for h in self.how])


class Labels:
    """a game version's file: `ADDR SIZE NAME  what it is` (SIZE 2x26: 26 of 2
    bytes; a routine's: 0), then indented lines saying how it was found and
    proven (`sums ...`: a record's check sums, ramkit_data.py); '#' a comment ("# title: the game's")"""

    def __init__(self, code, folder=None):
        self.code, self.title, self.all = code, "", []
        self.path = os.path.join(folder or LABELS, "%s.txt" % code)
        if code and os.path.exists(self.path):
            self.read(open(self.path).read())

    def read(self, text):
        for n, line in enumerate(text.splitlines(), 1):
            if line.startswith("# title:"):
                self.title = line[8:].strip()
            elif not line.strip() or line.startswith("#"):
                continue
            elif line[0] in " \t":
                if not self.all:
                    raise KitError("%s:%d: how, before any address" % (self.path, n))
                self.all[-1].how.append(line.strip())
            else:
                m = re.match(r"(sram\+)?([0-9A-Fa-f]+)\s+(\d+)(?:x(\d+))?\s+(\S+)\s*(.*)$", line)
                if not m:
                    raise KitError("%s:%d: not `ADDR SIZE NAME  what`: %s" % (self.path, n, line))
                if self.named(m[5]):
                    raise KitError("%s:%d: %s is there twice" % (self.path, n, m[5]))
                self.all.append(Label(int(m[2], 16), int(m[3]), m[5], m[6].strip(), sram=bool(m[1]), count=int(m[4] or 0)))
        return self

    def named(self, name):
        return next((x for x in self.all if x.name == name), None)

    def at(self, snap, index):
        """the name of a place in a snapshot, "" for none"""
        if snap.prefix not in ("", "sram+"):
            return ""
        for x in self.all:
            if x.sram == bool(snap.prefix):
                i = index_of(snap, x.addr)
                if i is not None and i <= index < i + x.size:
                    return x.name + ("+%X" % (index - i) if index > i else "")
        return ""

    def text(self):
        return "\n".join(["# title: %s" % self.title, ""] + [x.text() for x in self.all]) + "\n"


def code_of(paths, game=None):
    """whose names: --game's code, else what the harness said of the ROM in the snapshots' log.txt"""
    if game:
        return game
    for p in paths:
        log = os.path.join(p if os.path.isdir(p) else os.path.dirname(os.path.abspath(p)), "log.txt")
        if os.path.exists(log):
            m = re.search(r"^ROM (\S+) ", open(log, errors="replace").read(), re.M)
            if m:
                return m[1]
    return ""


# ---- running the harness ----

def harness_old(harness=HARNESS, root=REPO):
    """the source the built harness is older than, or "" (#228): what it was compiled from is in the
    .d files the compiler wrote beside its objects; a harness_*.c without one was never compiled in"""
    built = os.path.getmtime(harness)
    sources = set(glob.glob(os.path.join(root, "tools", "harness_*.c")))
    for d in glob.glob(os.path.join(os.path.dirname(harness), "harness", "**", "*.d"), recursive=True):
        words = open(d).read().replace("\\\n", " ").split()
        sources.update(os.path.join(root, w) for w in words if not w.endswith(":"))
    newer = sorted(s for s in sources if os.path.exists(s) and os.path.getmtime(s) > built)
    return os.path.relpath(newer[0], root) if newer else ""


class Game:
    def __init__(self, name, state=None):
        tag = games.tag_of(name) if not os.path.exists(name) else None
        self.rom = name if os.path.exists(name) else games.rom(tag) if tag else None
        if not self.rom:
            raise KitError("no game %s: a tag of tools/games.py with its ROM here, or a path" % name)
        self.rom = os.path.abspath(self.rom)
        self.system = system_of_rom(self.rom)
        self.state = None
        if state and state != "fresh":
            tag = tag or games.tag_of(self.rom)
            self.state = os.path.abspath(state) if os.path.exists(state) else games.state(tag, state) if tag else None
            if not self.state:
                raise KitError("no state %s" % state)

    def run(self, lines, out, save=None, timeout=1800, watched=False):
        """the harness's lines from the state; its log kept as OUT/log.txt and returned"""
        core = os.path.join(REPO, "build", "host", CORES[self.system] + ("-watch" if watched else "") + "_libretro.so")
        for f in (HARNESS, core):
            if not os.path.exists(f):
                raise KitError("%s isn't built (make tools; scripts/build-cores.sh %s)" % (f, "watch " + CORES[self.system] if watched else "link"))
        old = harness_old()
        if old:
            raise KitError("%s is older than %s: it isn't used (make tools)" % (HARNESS, old))
        out = os.path.abspath(out)
        if out.startswith(REPO + os.sep) and not out.startswith(os.path.join(REPO, "build") + os.sep):
            raise KitError("%s is in the repository: a game's memory and pictures stay out of it (build/ or elsewhere)" % out)
        os.makedirs(out, exist_ok=True)
        script = os.path.join(out, "script.txt")
        with open(script, "w") as f:
            f.write("\n".join((["# save " + os.path.abspath(save)] if save else []) +
                              (["load " + self.state] if self.state else []) + list(lines)) + "\n")
        env = dict(os.environ, RETRODS_BIOS_DIR=games.BESIDE)
        env.pop("RETRODS_SAVE", None)
        if save:
            env["RETRODS_SAVE"] = os.path.abspath(save)
        r = subprocess.run([HARNESS, core, self.rom, out, script], env=env, stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
                           text=True, errors="replace", timeout=timeout)
        open(os.path.join(out, "log.txt"), "w").write(r.stdout)
        for name in os.listdir(out):   # (the core's copies, 3 to 38 MB each, and the ROM's)
            p = os.path.join(out, name)
            if re.match(r"(core-.*|rom-[0-9A-F]{8}\..*)$", name):
                shutil.rmtree(p) if os.path.isdir(p) and not os.path.islink(p) else os.remove(p)
        bad = re.findall(r"^(?:unknown (?:command|key).*|load .*: FAILED|.*TIMED OUT.*|(?:poke|watch:?|trace:?) .*FAILED.*|sram .*: no such byte)$", r.stdout, re.M)
        if r.returncode or bad:
            raise KitError("the harness: %s (exit %d; %s/log.txt)" % ("; ".join(bad) or "failed", r.returncode, out))
        return r.stdout


def script_lines(text):
    """a script's lines: a file's, or inline with ';'; `snap NAME` spelled out"""
    if text and os.path.exists(text):
        raw = open(text).read().splitlines()
    else:
        raw = (text or "").split(";")
    out = []
    for line in raw:
        line = line.split("#")[0].strip()
        m = re.match(r"((?:[ab] )?)snap (\S+)$", line)
        if m:
            out += ["%s%s %s" % (m[1], c, m[2]) for c in ("dumpram", "dumpvram", "shot", "save")]
        elif line:
            out.append(line)
    return out


def frames_of(lines):
    """the script a frame at a time: [(line, the frame's own command)], a line that can't be split whole"""
    out = []
    for line in lines:
        w = line.split()
        if w[0] == "wait":
            out += [(line, "wait 1")] * int(w[1])
        elif w[0] == "hold":
            out += [(line, "hold %s 1" % w[1])] * int(w[2])
        elif w[0] == "tap":
            for _ in range(int(w[2]) if len(w) > 2 else 1):
                out += [(line, "hold %s 1" % w[1])] * 3 + [(line, "wait 1")] * 9
        else:
            out.append((line, line))
    return out


LOOKS = ("shot", "save", "dumpram", "dumpvram", "peek", "srampeek")   # (they change nothing in the game)


def presses(state):
    """(the lines from power-on to a state the kit made, the battery save it began with or None):
    its folder's script as far as the state, after the same for the state that script loaded"""
    folder, name = os.path.split(os.path.abspath(state[:-6] if state.endswith(".state") else state))
    path = next((p for p in (os.path.join(folder, f) for f in (name + ".script", "script.txt")) if os.path.exists(p)), None)
    if not path:
        raise KitError("%s: no script beside it, so it isn't known how it was reached (the kit's own states only)" % state)
    out, save = [], None
    for line in (x.strip() for x in open(path)):
        w = line.split()
        if line.startswith("# save "):
            save = line[7:]
        elif not line or line[0] == "#":
            continue
        elif w[0] == "load" and line != "load step":
            before, was = presses(line[5:].strip())
            out, save = out + before, save or was
        elif line == "save " + name:
            return out, save
        elif w[0] not in LOOKS or line == "save step":   # (reach's, each loaded again: that moves bsnes on a little, so it's part of the way there)
            out.append(line)
    raise KitError("%s: no `save %s` there: another run has been made in that folder since" % (path, name))


def later(lines, more, long=250):
    """the same presses for a version that loads slower: `more` frames after each press followed by a long wait"""
    out, pressed = [], False
    for line in lines:
        w = line.split()
        out.append(line)
        if w[0] == "wait" and int(w[1]) >= long and pressed:
            out.append("wait %d" % more)
        pressed = w[0] in ("tap", "hold")
    return out


def names_of(states):
    """a name for each state: its path below the folder they share, without a last `end`"""
    full = [os.path.abspath(s[:-6] if s.endswith(".state") else s) for s in states]
    top = os.path.commonpath([os.path.dirname(f) for f in full])
    names = [re.sub(r"(?<=.)_end$", "", os.path.relpath(f, top).replace(os.sep, "_")) for f in full]
    if len(set(names)) < len(names):
        raise KitError("two of the states would have the same name: %s" % ", ".join(sorted(set(n for n in names if names.count(n) > 1))))
    return names


def cmd_remake(rom, states, out, more=0, long=250, jobs=4):
    """yields (name, how many of its lines write to the game, what went wrong or None) as each is done"""
    todo = [(name,) + presses(s) for name, s in zip(names_of(states), states)]

    def one(name, lines, save):
        run = os.path.join(out, name + ".run")
        try:
            log = Game(rom).run((later(lines, more, long) if more else lines) + script_lines("snap " + name), run, save)
            for ext in ("ram", "vram", "png", "state"):
                if os.path.exists(os.path.join(run, "%s.%s" % (name, ext))):
                    os.replace(os.path.join(run, "%s.%s" % (name, ext)), os.path.join(out, "%s.%s" % (name, ext)))
            os.replace(os.path.join(run, "script.txt"), os.path.join(out, name + ".script"))
            open(os.path.join(out, "log.txt"), "w").write(log)   # (whose names: code_of)
            shutil.rmtree(run)
            return None
        except KitError as e:
            return str(e)
    with concurrent.futures.ThreadPoolExecutor(jobs) as pool:
        runs = [(name, sum(x.split()[0] in ("poke", "sram") for x in lines), pool.submit(one, name, lines, save)) for name, lines, save in todo]
        for name, writes, f in runs:
            yield name, writes, f.result()


def parse_addr(text, labels=None, system=None):
    """(address, size or None) of hex, or a name in the labels"""
    x = labels.named(text) if labels else None
    if x:
        return x.addr, x.each
    try:
        a = int(text, 16)
    except ValueError:
        raise KitError("%s is neither an address (hex) nor a name%s" % (text, " in " + labels.path if labels else ""))
    if system == "snes" and a < 0x2000:
        a += SYSTEMS["snes"][0]
    return a, None


def first_changes(log, steps, wanted, to=None):
    """from the peeks of a run, a frame each: [(address, frame, the script's line, before, after)] or None for the frame"""
    seen = {}
    for m in re.finditer(r"^peek ([0-9A-F]+): (.*)$", log, re.M):
        seen.setdefault(int(m[1], 16), []).append(bytes.fromhex(m[2].replace(" ", "")))
    out = []
    for addr, _ in wanted:
        vs = seen.get(addr, [])
        hit = None
        for k in range(1, len(vs)):
            if (vs[k] != vs[k - 1]) if to is None else (vs[k][:len(to)] == to and vs[k - 1][:len(to)] != to):
                hit = (addr, k, steps[k - 1][0], vs[k - 1], vs[k])
                break
        out.append(hit or (addr, None, "", vs[0] if vs else b"", vs[-1] if vs else b""))
    return out


def cmd_first(game, script, wanted, out, to=None, save=None):
    """The issue asked for bisecting; every frame is looked at in one run
    instead: no slower than a bisection's first step, and still right for
    a value that changes and changes back."""
    steps = frames_of(script_lines(script))
    peeks = ["peek %X %d" % (a, n) for a, n in wanted]
    lines = list(peeks)
    for _, one in steps:
        lines += [one] + peeks
    return first_changes(game.run(lines, out, save=save), steps, wanted, to)


# ---- proving ----

def poke_lines(addr, data, sram=False):
    if sram:
        return ["sram %X %02X" % (addr + i, b) for i, b in enumerate(data)]
    out, i = [], 0
    while i < len(data):
        n = 2 if len(data) - i >= 2 else 1
        out.append("poke %X %d %0*X" % (addr + i, n, 2 * n, int.from_bytes(data[i:i + n], "little")))
        i += n
    return out


def changed_box(a, b, but=None):
    """the pixels two pictures differ in, not counting those `but` marks: (how many, their box, the mask)"""
    if a.shape != b.shape:
        return a.shape[0] * a.shape[1], (0, 0, max(a.shape[1], b.shape[1]), max(a.shape[0], b.shape[0])), None
    d = (a != b).any(axis=2)
    if but is not None:
        d &= ~but
    ys, xs = np.nonzero(d)
    if not len(ys):
        return 0, None, d
    return len(ys), (int(xs.min()), int(ys.min()), int(xs.max()) + 1, int(ys.max()) + 1), d


def side_by_side(rows, path, title):
    """rows of (what was run, without's picture, with's picture, the note, the box)"""
    head, cap = 34, 16
    h = sum(max(a.height, b.height) + cap for _, a, b, _, _ in rows) + head
    w = max(a.width + b.width for _, a, b, _, _ in rows) + 24
    w = max(w, 620)
    pic = Image.new("RGB", (w, h + 8), (40, 40, 46))
    d = ImageDraw.Draw(pic)
    d.text((8, 4), title, fill=(255, 220, 90))
    half = max(a.width for _, a, _, _, _ in rows) + 16
    d.text((8, 18), "without the write", fill=(200, 200, 200))
    d.text((half, 18), "with it", fill=(200, 200, 200))
    y = head
    for what, a, b, note, box in rows:
        d.text((8, y), "after %s: %s" % (what, note), fill=(170, 200, 255))
        y += cap
        pic.paste(a, (8, y))
        pic.paste(b, (half, y))
        if box:
            for x in (8, half):
                d.rectangle((x + box[0] - 1, y + box[1] - 1, x + box[2], y + box[3]), outline=(255, 80, 80))
        y += max(a.height, b.height)
    os.makedirs(os.path.dirname(os.path.abspath(path)), exist_ok=True)
    pic.save(path)


def cmd_prove(game, writes, path, before="", after="wait 30", hold=False, save=None, keep=None):
    """writes: [(addr, bytes, sram)]. The same run untouched, untouched again, and with the write:
    what two untouched runs differ in isn't the write's. (Flycast doesn't repeat
    itself exactly, and not the same way each time: four more untouched there.)
    [(line, pixels changed by the write, their box, {addr: (without, with) after it})]"""
    if os.path.abspath(path).startswith(REPO + os.sep) and not os.path.abspath(path).startswith(os.path.join(REPO, "build") + os.sep):
        raise KitError("%s is in the repository: a game's pictures stay out of it" % path)
    tmp = keep or tempfile.mkdtemp(prefix="ramkit-")
    pokes = [p for a, b, s in writes for p in poke_lines(a, b, s)]
    peeks = ["peek %X %d" % (a, len(b)) for a, b, s in writes if not s]
    runs, afters = {}, script_lines(after)

    def go(kind):
        lines = script_lines(before) + (pokes if kind == "with" else [])
        for n, line in enumerate(afters):
            for _, one in frames_of([line]):
                lines += [one] + (pokes if hold and kind == "with" else [])
            lines += ["shot s%d" % n] + peeks
        out = os.path.join(tmp, kind)
        log = game.run(lines, out, save=save)
        got = [bytes.fromhex(m.replace(" ", "")) for m in re.findall(r"^peek [0-9A-F]+: (.*)$", log, re.M)]
        runs[kind] = ([Image.open(os.path.join(out, "s%d.png" % n)).convert("RGB") for n in range(len(afters))], got)

    again = ["again%d" % k for k in range(4 if game.system == "dreamcast" else 1)]
    for kind in ["without", "with"] + again:
        go(kind)
    result, rows = [], []
    for n, line in enumerate(afters):
        a, b = runs["without"][0][n], runs["with"][0][n]
        noise = np.zeros((a.height, a.width), bool)
        for k in again:
            d = changed_box(np.array(a), np.array(runs[k][0][n]))[2]
            noise |= d if d is not None else True
        count, box, _ = changed_box(np.array(a), np.array(b), noise)
        held, k = {}, 0
        for addr, data, s in writes:
            if not s:
                i = n * len(peeks) + k
                held[addr] = (runs["without"][1][i], runs["with"][1][i])
                k += 1
        note = "%d pixels differ" % count + ("" if not noise.any() else " (%d more differ by themselves)" % int(noise.sum()))
        for addr, (x, y) in held.items():
            note += "; %06X is %s / %s" % (addr, x.hex(" ").upper(), y.hex(" ").upper())
        rows.append((line, a, b, note, box))
        result.append((line, count, box, held, note))
    title = ", ".join("%s%06X = %s" % ("sram+" if s else "", a, b.hex(" ").upper()) for a, b, s in writes) + (" (written every frame)" if hold else "")
    side_by_side(rows, path, title)
    if not keep:
        shutil.rmtree(tmp)
    return result


# ---- which code (tools/ramkit_code.py) ----

def parse_where(text, labels):
    """(space, address, how many bytes, the harness's words for it): 7E0575, a name, sram+0016...; ,LEN"""
    word, _, n = text.partition(",")
    x = labels.named(word)
    if x:
        space, at, size = ("sram" if x.sram else "bus"), x.addr, max(x.size, 1)
    else:
        space, plus, at = word.rpartition("+")
        space, size = space or "bus", 1
        if space not in C.SPACES[:3] + C.SPACES[4:] or not re.fullmatch("[0-9A-Fa-f]+", at):
            raise KitError("%s: not an address, a name%s, or sram+, rom+, vram+ or cgram+ and a place" % (text, " in " + labels.path))
        at = int(at, 16)
        if space == "bus" and at < 0x2000:
            at += 0x7E0000
    size = int(n, 0) if n else size
    return space, at, size, "%s%X,%d" % ("" if space == "bus" else space + "+", at, size)


def code_store(rom):
    return os.path.join(REPO, "build", "ramkit", "code", game_code(rom) + ".npz")


def reader(game, labels):
    trace = C.Trace.load(code_store(game.rom))
    if not len(trace.code):
        raise KitError("nothing has been watched of this game yet (ramkit.py trace, or who)")
    return C.Reader(C.Cart(game.rom), trace, labels)


def watched_run(game, script, out, where=(), what="w", before="", save=None):
    """plays it on the watched core, keeps what ran, and gives the watch's lines"""
    lines = script_lines(before) + ["trace on"] + (["watch " + " ".join("%s=%s" % (w[3], what) for w in where)] if where else [])
    log = game.run(lines + script_lines(script) + ["trace all"], out, save, watched=True)
    path = os.path.join(out, "all.trace")
    C.Trace.read(path).keep(code_store(game.rom))
    os.remove(path)
    return log, C.read_watch(os.path.join(out, "watch.txt")) if where else []


def bus_uses(trace, space, at, n):
    """the uses of a place given as the processor sees it, or in its space"""
    if space == "bus" and at >> 17 == 0x7E0000 >> 17:
        return trace.users(3, at - 0x7E0000, n)
    return trace.users(C.SPACES.index(space), at, n)


def same_play(name, rom, state, out):
    """the normal core and the watched one, listening to everything: [the frames compared, how many differ, the first]"""
    game = Game(rom, state)
    if not game.state:   # (at power-on memory is random, as the console's: both go on from a few frames later)
        game.run(["wait 5", "save start"], os.path.join(out, "start"))
        game = Game(rom, os.path.join(out, "start", "start.state"))
    play = ["sigs 5 -", "sigs 120 RIGHT", "sigs 60 RIGHT+B", "sigs 60 LEFT+A", "sigs 60 UP", "sigs 60 DOWN+Y"] + ["sigs 6 START", "sigs 200 -"] * 4 + ["sigs 100 RIGHT"]
    got = []
    for watched, first in ((False, []), (True, ["watch 7E0000,131072=rwx", "trace on"])):
        log = game.run(first + play, os.path.join(out, "watched" if watched else "normal"), watched=watched)
        got.append(re.findall(r"^sig (\d+: .*)$", log, re.M))
    bad = [n for n, (a, b) in enumerate(zip(*got)) if a != b] + [0] * (len(got[0]) != len(got[1]))
    return len(got[0]), len(bad), bad[0] if bad else None


# ---- another version of the game ----

def carry(old, new, labels):
    """old, new: [Snap] of the same script on two versions. For each name:
    (label, how it stands, [candidate addresses, the likeliest first], [the snapshots that don't fit], sure enough to write).
    A version can play out differently, so an address needs a name's values in
    more than half of the snapshots, two different ones among them. Then some
    address fits by chance too, so a name is only said to have moved to the
    one that fits everywhere, or as far as another name moved."""
    found, enough = [], len(old) // 2 + 1
    for x in labels.all:
        if x.sram or index_of(old[0], x.addr) is None:
            continue
        i = index_of(old[0], x.addr)
        want = [s.b[i:i + x.each].tobytes() for s in old]
        n = len(new[0].b) - x.each + 1
        score, kinds = np.zeros(n, np.uint16), np.zeros(n, np.uint16)
        for value in sorted(set(want)):
            some = np.zeros(n, bool)
            for s in (s for s, w in zip(new, want) if w == value):
                ok = np.ones(n, bool)
                for k in range(x.each):
                    ok &= s.b[k:n + k] == value[k]
                score += ok
                some |= ok
            kinds += some
        here = int(score[i])   # (how many fit where it was)
        score[(kinds < 2) | (score < enough)] = 0
        best = np.nonzero(score == score.max())[0] if score.any() else []
        found.append((x, i, want, score, here, sorted((int(h) for h in best), key=lambda h: (abs(h - i), h))))
    # names mostly move together, or not at all: how many of them each distance would do for
    shifts = {}
    for _, i, _, _, _, hits in found:
        for h in hits[:50]:
            shifts[h - i] = shifts.get(h - i, 0) + 1
    out = []
    for x, i, want, score, here, hits in found:
        whole = bool(hits) and int(score[hits[0]]) == len(old)
        near = [d for d in set(shifts) | {0} if (d == 0 or shifts[d] > 1) and 0 <= i + d < len(score) and score[i + d]]
        at = i + max(near, key=lambda d: (shifts.get(d, 0), int(score[i + d]), -abs(d))) if near else None
        sure = True
        if at is not None and (int(score[at]) == len(old) or not whole):
            how, hits = "the same address" if at == i else "moved", [at] + [h for h in hits if h != at and score[h] == score[at]]
        elif whole and at is None and len(hits) == 1 and here < enough:
            how = "moved"
        elif here >= enough and not score[i] and not whole:
            how, hits, sure = "never changes in %s: not told apart" % ("these snapshots" if len(set(want)) < 2 else "the snapshots that fit"), [i], False
        elif hits:
            how, hits, sure = "not told apart", hits + [i] * (here >= enough), False
        else:
            how = "nowhere: no address has its values"
        off = [s.name for s, w in zip(new, want) if s.b[hits[0]:hits[0] + x.each].tobytes() != w] if hits else []
        out.append((x, how, hits, off, sure))
    return out


# ---- pictures of video memory ----

def rgb15(words):
    w = np.asarray(words, np.uint16)
    five = np.stack([w & 31, (w >> 5) & 31, (w >> 10) & 31], axis=-1).astype(np.uint8)
    return (five << 3) | (five >> 2)


def state_cgram(state, vram):
    """the 256 colours the console held: a bsnes state has them right after
    video memory (ppu-fast's serialize), which the snapshot's .vram finds"""
    d = open(state, "rb").read()
    if d[:7] != b"RASTATE":
        raise KitError("%s: not a state the harness saved" % state)
    p = d.find(vram.tobytes())
    if p < 0 or p + 65536 + 512 > len(d):
        raise KitError("%s wasn't saved with this .vram (use `snap`)" % state)
    return np.frombuffer(d, np.uint16, 256, p + 65536)


def snes_tiles(data, bpp):
    """[tiles, 8, 8] of colour numbers from the console's planar tiles"""
    size = 8 * bpp
    n = len(data) // size
    t = np.asarray(data[:n * size], np.uint8).reshape(n, bpp // 2, 8, 2)
    out = np.zeros((n, 8, 8), np.uint8)
    for pair in range(bpp // 2):
        for k in range(2):
            out |= np.unpackbits(t[:, pair, :, k:k + 1], axis=2) << (2 * pair + k)
    return out


def sheet(tiles, cols):
    rows = (len(tiles) + cols - 1) // cols
    full = np.zeros((rows * cols, 8, 8), np.uint8)
    full[:len(tiles)] = tiles
    return full.reshape(rows, cols, 8, 8).swapaxes(1, 2).reshape(rows * 8, cols * 8)


def draw_snes(vram, colours, bpp=4, at=0, count=None, palette="all", cols=16):
    data = vram[at:]
    tiles = snes_tiles(data, bpp)[:count]
    idx = sheet(tiles, cols)
    per = 1 << bpp
    if colours is None:
        ramp = np.linspace(0, 255, per).astype(np.uint8)
        return np.repeat(ramp[idx][..., None], 3, axis=2)
    pals = range(256 // per) if palette == "all" else [int(palette)]
    rgb = rgb15(colours)
    pics = []
    for p in pals:
        if (p + 1) * per > 256:
            raise KitError("palette %d: with %d colours each there are %d" % (p, per, 256 // per))
        pics += [rgb[p * per:(p + 1) * per][idx], np.full((idx.shape[0], 4, 3), 90, np.uint8)]
    return np.concatenate(pics[:-1], axis=1)


def draw_psx(vram, rect=None, bpp=16, clut=None):
    px = vram.view(np.uint16).reshape(512, 1024)
    x, y, w, h = rect or (0, 0, 1024, 512)
    part = px[y:y + h, x:x + w]
    if bpp == 16:
        return rgb15(part)
    if not clut:
        raise KitError("--bpp %d needs --clut X,Y, the palette's place in video memory" % bpp)
    b = np.ascontiguousarray(part).view(np.uint8).reshape(part.shape[0], -1)
    idx = b if bpp == 8 else np.stack([b & 15, b >> 4], axis=2).reshape(b.shape[0], -1)
    return rgb15(px[clut[1], clut[0]:clut[0] + (1 << bpp)])[idx]


# ---- printing ----

def show(hits, snaps, labels, size, most, extra=None):
    print("%d address%s (size %d)" % (len(hits), "" if len(hits) == 1 else "es", size))
    for n, i in enumerate(hits[:most]):
        i = int(i)
        vals = " ".join("%0*X" % (2 * size, int.from_bytes(s.b[i:i + size].tobytes(), "little")) for s in snaps)
        print(("%s  %s  %s%s" % (addr_text(snaps[0], i), vals, extra[n] + "  " if extra else "", labels.at(snaps[0], i))).rstrip())
    if len(hits) > most:
        print("... %d more (--max)" % (len(hits) - most))


def show_who(r, hits, where, every, most):
    """the watch's lines, an instruction at a time: how often, when, the values, who called"""
    size = max(w[2] for w in where)
    by = {}
    for h, old, new in C.values_of(hits, size):
        by.setdefault((h.who, h.pc if h.who == "c" else 0, h.what, h.space, h.offset), []).append((h, old, new))
    if not by:
        print("nothing did")
    lines = []
    for (who, pc, what, space, at), got in sorted(by.items(), key=lambda kv: (kv[0][3:], kv[1][0][0].frame)):
        h = got[0][0]
        i = r.ins(pc) if who == "c" else None
        place = "%06X" % h.address if space in ("wram", "bus", "rom") else "%s+%04X" % (space, h.offset)
        name = r.name(h.address) if space == "wram" else ""
        changed = [(g, o, n) for g, o, n in got if o != n]
        print("%s%s  %s %s  %s" % (place, " " + name if name else "", {"r": "read by", "w": "written by", "x": "run"}[what], "%06X" % pc if who == "c" else {"d": "DMA", "h": "HDMA"}[who],
                                   r.text(i) if i else "from %06X" % h.source))
        frames = [g.frame for g, _, _ in got]
        told = "    %d time%s, frame%s %s" % (len(got), "s" * (len(got) > 1), "s" * (len(set(frames)) > 1), span(frames))
        if what == "w":
            told += "; %d changed it" % len(changed) if len(changed) < len(got) else ""
            seen = collections_order((o, n) for _, o, n in changed)
            told += ": " + ", ".join("%X to %X" % v for v in seen[:8]) + (" and %d more" % (len(seen) - 8) if len(seen) > 8 else "") if seen else ""
        else:
            seen = collections_order(n for _, _, n in got)
            told += ": " + ", ".join("%X" % v for v in seen[:8]) + (" ..." if len(seen) > 8 else "")
        print(told)
        for chain in collections_order(tuple(r.stack(g.pc, g.stack)) for g, _, _ in got if g.who == "c")[:3]:
            if chain:
                print("    called from " + " < ".join("%06X%s" % (c, " (" + r.name(r.ins(c).target() or 0) + ")" if r.ins(c).target() and r.name(r.ins(c).target()) else "") for c in chain[:6]))
        if every:
            for g, o, n in got[:most]:
                lines.append("frame %d line %d  %06X  %X to %X  A=%04X X=%04X Y=%04X D=%04X B=%02X" % (g.frame, g.line, g.pc, o, n, g.a, g.x, g.y, g.d, g.b))
    if lines:
        print("\n" + "\n".join(sorted(lines, key=lambda t: tuple(int(v) for v in re.findall(r"\d+", t)[:2]))[:most]))


def collections_order(them):
    """each once, in the order they came"""
    return list(dict.fromkeys(them))


def span(frames):
    f = sorted(set(frames))
    if len(f) <= 6:
        return ", ".join(map(str, f))
    return "%d to %d%s" % (f[0], f[-1], "" if len(f) == f[-1] - f[0] + 1 else " (%d of them)" % len(f))


def show_uses(r, word, where, routines):
    space, at, n, _ = where
    u = bus_uses(r.trace, space, at, n)
    if space == "bus" and at >> 17 != 0x3F:
        off = r.cart.offset(at)
        u = r.trace.users(1, off, n) if off is not None else u
    print("%s: %d instructions" % (word, len(set(u["pc"].tolist()))))
    groups = {}
    for pc in sorted(set(u["pc"].tolist())):
        groups.setdefault(r.entry_of(pc) if routines else None, []).append(pc)
    for entry, pcs in sorted(groups.items(), key=lambda kv: kv[0] or 0):
        if routines:
            print("  in %s" % ("%06X %s" % (entry, r.name(entry)) if entry is not None else "no routine seen called"))
        for pc in pcs:
            mine = u[u["pc"] == pc]
            what = "/".join(w for k, w in ((C.READ, "reads"), (C.WRITE, "writes")) if (mine["what"] == k).any())
            i = r.ins(pc)
            print("  %06X  %-32s %-12s x%d" % (pc, r.text(i) if i else "", what, mine["count"].max()))


def show_dma(r, where):
    d = r.trace.dmas
    if where:
        space, at, n, _ = where
        k = 3 if space == "bus" else C.SPACES.index(space)
        at = at & 0x1FFFF if space == "bus" else at
        d = d[(d["space"] == k) & (d["to"] < at + n) & (d["to"] + d["len"] > at)]
    for x in d[np.argsort(d[["space", "to", "from"]], order=["space", "to", "from"])]:
        a, off = int(x["from"]), r.cart.offset(int(x["from"]))
        print("%s+%04X %5d bytes from %06X%s%s  by %06X" % (C.SPACES[x["space"]], x["to"], x["len"], C.home(a), " (rom+%06X)" % off if off is not None else " " + r.name(a) if r.name(a) else "",
                                                            ", one byte over and over" if x["fixed"] else "", x["pc"]))


def show_code(r, cmd, at, a):
    m, x = a.m == 8, a.x == 8
    entry = at if at in r.entries or at not in r.trace.at else r.entry_of(at)
    if cmd == "code" and a.around:
        code, pcs = {}, sorted(p for p in r.trace.at if at - 4 * a.around <= p <= at + 4 * a.around)
        k = pcs.index(at) if at in pcs else 0
        code = {p: r.ins(p) for p in pcs[max(0, k - a.around):k + a.around + 1]}
        print("\n".join(r.listing(code, (at,))))
        return
    if entry is None:
        entry = at
        print("(where its routine begins wasn't seen: from here on)")
    if cmd == "callers":
        seen, unseen, pointers = r.callers(entry)
        print("%06X %s" % (entry, r.name(entry)))
        for pc, how, n in seen:
            e = r.entry_of(pc)
            print("  %-4s at %06X, %d times%s" % (how, pc, n, ", in %06X %s" % (e, r.name(e)) if e is not None else ""))
        for pc, how in unseen[:a.len]:
            print("  %-4s written at %06X, not seen run" % (how, pc))
        for pc, size in pointers[:a.len]:
            print("  %d bytes the same as its address at %06X%s" % (size, pc, "" if size == 3 else " (its bank's)"))
        return
    code = r.routine(entry, m, x)
    if cmd == "code":
        print("\n".join(r.listing(code, (at,))))
        return
    for i, base, offs in r.tables(code):
        start = base if base is not None and r.cart.offset(base) is not None else r.cart.address(offs[0], i.pc >> 16)
        off = r.cart.offset(start)
        print("%06X  %-28s %s: %d byte%s read, %s" % (i.pc, r.text(i), "table at %06X (rom+%06X)" % (start, off), len(offs), "s" * (len(offs) > 1),
                                                     "%+d to %+d of it" % (offs[0] - off, offs[-1] - off)))
        print("    " + r.cart.rom[off:off + a.len].hex(" ").upper())


# ---- the self-test on made-up memory ----

def self_test():
    fails = []

    def check(what, got, want):
        if got != want:
            fails.append("%s: got %s, wanted %s" % (what, repr(got)[:400], repr(want)[:400]))

    def mem(size=0x20000, **at):
        b = bytearray(size)
        for k, v in at.items():
            a = int(k[1:], 16)
            b[a:a + len(v)] = v
        return b

    tmp = tempfile.mkdtemp(prefix="ramkit-test-")
    try:
        check("the consoles, from system.c", {k: v[:2] for k, v in SYSTEMS.items()},
              {"snes": (0x7E0000, 0x1FFFF), "psx": (0x80000000, 0x1FFFFF), "dreamcast": (0x8C000000, 0xFFFFFF)})
        check("a disc's console", (system_of_rom("a.cue"), system_of_rom("b.GDI"), system_of_rom("c.smc")), ("psx", "dreamcast", "snes"))

        def snap(name, **at):
            return Snap(name + ".ram", mem(**at))

        def text(snaps, hits):
            return [addr_text(snaps[0], h) for h in hits]
        # a flag 1 while on and 0 while off; a counter still while on, moving while off; noise
        on = [snap("on%d" % n, _100=b"\x01\x05", _102=bytes([n])) for n in (1, 2)]
        off = [snap("off%d" % n, _100=bytes([0, c]), _102=bytes([n])) for n, c in ((3, 6), (4, 7))]
        check("diff", text(on, diff(on, off)), ["7E0100", "7E0101"])
        check("diff --unchanged", text(on, diff(on, off, mode="unchanged")), ["7E0100"])
        check("diff --changed", text(on, diff(on, off, mode="changed")), ["7E0101"])
        check("diff, two bytes", text(on, diff(on, off, 2)), ["7E00FF", "7E0100"])
        check("--range", text(on, in_range(on[0], diff(on, off), (0x7E0101, 0x7E0200))), ["7E0101"])
        s = [snap("s%d" % n, _200=bytes([g, l])) for n, (g, l) in enumerate(((1, 3), (3, 1), (7, 1)))]
        check("bits", text(s, bits(s)), ["7E0200"])
        # lives 5, 4, 3 shown: stored as shown, one less, in BCD (12, 11, 10), and a 16-bit value across an odd address
        t = [snap("t%d" % n, _300=bytes([v, v - 1, to_bcd(v + 7)]), _311=struct.pack("<H", 1000 + v), _320=b"\x09") for n, v in enumerate((5, 4, 3))]
        check("track values", text(t, track_values(t, [5, 4, 3])), ["7E0300"])
        check("track values, one less", text(t, track_values(t, [5, 4, 3], offset=-1)), ["7E0301"])
        check("track values, any offset", text(t, track_values(t, [5, 4, 3], offset=None)), ["7E0300", "7E0301", "7E0302", "7E0311"])
        check("track values, BCD", text(t, track_values(t, [12, 11, 10], bcd=True)), ["7E0302"])
        check("track values, two bytes at an odd address", text(t, track_values(t, [1005, 1004, 1003], 2)), ["7E0311"])
        check("track moves", text(t, track_moves(t, ["down", "down"])), ["7E0300", "7E0301", "7E0302", "7E0311"])
        check("track moves: nothing up", text(t, track_moves(t, ["up", "any"])), [])
        f = snap("f", _400=b"HELLO", _500=bytes([0x20 + ord(c) - 65 for c in "HELLO"]),
                 _600=bytes(x for c in "HELLO" for x in (0x80 + ord(c) - 65, 0x24)), _701=struct.pack("<I", 0x12345678))
        check("find ascii", find_bytes(f, b"HELLO").tolist(), [0x400])
        check("find text in a font of the game's own", find_text(f, "HELLO"), [(0x400, {"A": 65}), (0x500, {"A": 0x20})])
        check("find text in a tilemap's words", find_text(f, "HELLO", 2), [(0x600, {"A": 0x80})])
        check("find four bytes, aligned or not", (find_bytes(f, struct.pack("<I", 0x12345678)).tolist(), find_bytes(f, struct.pack("<I", 0x12345678), 4).tolist()), ([0x701], []))
        for size, step in ((1, 1), (2, 1), (2, 2), (4, 1), (4, 4)):
            r = Snap("r.bin", bytes(np.random.RandomState(1).randint(0, 256, 4096, np.uint8)))
            want = [int.from_bytes(r.b[i:i + size].tobytes(), "little") for i in range(0, 4096 - size + 1, step)]
            check("values size %d step %d" % (size, step), values(r, size, step).tolist(), want)
        check("a .srm's addresses", addr_text(Snap("x.srm", bytes(2048)), 0x12), "sram+0012")
        psx = Snap("p.ram", mem(0x200000))
        check("a PlayStation address and its mirrors", [index_of(psx, a) for a in (0x8003C734, 0x0003C734, 0xA003C734)], [0x3C734] * 3)
        check("a Super Nintendo address in bank 0", index_of(f, 0x0998), 0x998)
        check("off the end", index_of(f, 0x800000), None)

        # names: read, written back, found by address, taken as an address
        lb = Labels("", tmp).read("# title: A game\n\n7E0300 1 lives  as shown\n    track 5, 4, 3\n0100 2 flag\nsram+0010 1 saved\n")
        check("labels written back", Labels("", tmp).read(lb.text()).text(), lb.text())
        check("labels: how", lb.named("lives").how, ["track 5, 4, 3"])
        check("labels at an address", (lb.at(f, 0x300), lb.at(f, 0x101), lb.at(f, 0x102), lb.at(Snap("x.srm", bytes(2048)), 0x10)), ("lives", "flag+1", "", "saved"))
        check("a name as an address", parse_addr("lives", lb), (0x7E0300, 1))
        for bad in ("7E0300 lives", "    how first", "0 1 a\n1 1 a"):
            try:
                Labels("", tmp).read(bad)
                fails.append("labels: %r was taken" % bad)
            except KitError:
                pass
        with open(os.path.join(tmp, "log.txt"), "w") as g:
            g.write("[core] x\nROM D63ED5F8 (as played D63ED5F8), 256x224\n")
        check("whose snapshots", code_of([os.path.join(tmp, "a.ram")]), "D63ED5F8")

        # scripts
        check("snap", script_lines("wait 2; snap a # x"), ["wait 2", "dumpram a", "dumpvram a", "shot a", "save a"])
        steps = frames_of(["wait 2", "hold A 1", "tap B", "shot x"])
        check("a frame at a time", [s for _, s in steps], ["wait 1"] * 2 + ["hold A 1"] + ["hold B 1"] * 3 + ["wait 1"] * 9 + ["shot x"])
        log = "".join("peek 7E0010: %02X 00\n" % v for v in (5, 5, 5, 4, 5, 5))
        check("the first change, though it changes back", first_changes(log, steps, [(0x7E0010, 2)]), [(0x7E0010, 3, "hold A 1", b"\x05\x00", b"\x04\x00")])
        check("the first frame it is a value", first_changes(log, steps, [(0x7E0010, 2)], b"\x05")[0][1], 4)
        check("never", first_changes(log, steps, [(0x7E0010, 2)], b"\x09")[0][1], None)
        check("a write's lines", poke_lines(0x10, b"\x01\x02\x03"), ["poke 10 2 0201", "poke 12 1 03"])
        check("a save's write", poke_lines(0x10, b"\x01\x02", True), ["sram 10 01", "sram 11 02"])
        a, b = np.zeros((4, 4, 3), np.uint8), np.zeros((4, 4, 3), np.uint8)
        b[1, 2], b[3, 3] = 9, 9
        check("what a write changed", changed_box(a, b)[:2], (2, (2, 1, 4, 4)))
        but = np.zeros((4, 4), bool)
        but[3, 3] = True
        check("but for what changes by itself", changed_box(a, b, but)[:2], (1, (2, 1, 3, 2)))

        # another version: lives moved by 0x20 with coins; mode where it was; a name that never changes; one gone
        lb = Labels("", tmp).read("7E0300 1 lives\n7E0304 1 coins\n7E0100 1 mode\n7E0500 1 still\n7E0600 1 gone\n")
        o = [snap("o%d" % n, _300=bytes([l]), _304=bytes([c]), _100=bytes([m]), _600=bytes([200 + n])) for n, (l, c, m) in enumerate(((5, 1, 7), (4, 2, 8), (3, 9, 7)))]
        w = [snap("w%d" % n, _320=bytes([l]), _324=bytes([c]), _100=bytes([m]), _301=bytes([l])) for n, (l, c, m) in enumerate(((5, 1, 7), (4, 2, 8), (3, 9, 7)))]
        got = {x.name: (how.split(":")[0], hits[:1]) for x, how, hits, _, _ in carry(o, w, lb)}
        check("carry", got, {"lives": ("moved", [0x320]), "coins": ("moved", [0x324]), "mode": ("the same address", [0x100]),
                             "still": ("never changes in these snapshots", [0x500]), "gone": ("nowhere", [])})

        # the same with a fourth and a fifth snapshot, the fifth gone another way (its coins and mode
        # differ, its lives don't): the names keep their addresses, and it says which one didn't fit
        o += [snap("o%d" % n, _300=bytes([l]), _304=bytes([c]), _100=bytes([m]), _600=bytes([200 + n])) for n, (l, c, m) in ((3, (2, 5, 9)), (4, (1, 6, 7)))]
        w += [snap("w%d" % n, _320=bytes([l]), _324=bytes([c]), _100=bytes([m]), _301=bytes([l])) for n, (l, c, m) in ((3, (2, 5, 9)), (4, (1, 77, 88)))]
        got = {x.name: (how.split(":")[0], hits[:1], off) for x, how, hits, off, _ in carry(o, w, lb)}
        check("carry, a snapshot that went another way", got,
              {"lives": ("moved", [0x320], []), "coins": ("moved", [0x324], ["w4"]), "mode": ("the same address", [0x100], ["w4"]),
               "still": ("never changes in these snapshots", [0x500], []), "gone": ("nowhere", [], [])})
        # what's left once it's out has one value: not found, however many fit
        z = [[snap("%s%d" % (k, n), _100=bytes([v])) for n, v in enumerate(vs)] for k, vs in (("p", (0, 0, 0, 5)), ("q", (0, 0, 0, 6)))]
        check("carry, only the one that differs told it apart", [(how, hits, off) for x, how, hits, off, _ in carry(z[0], z[1], Labels("", tmp).read("7E0100 1 mode\n"))],
              [("never changes in the snapshots that fit: not told apart", [0x100], ["q3"])])

        # one that fits a snapshot more by chance, nowhere near where another name went: where it was, not there
        z = [[snap("%s%d" % (k, n), _100=bytes([v]), _9000=bytes([c])) for n, (v, c) in enumerate(vs)]
             for k, vs in (("p", ((1, 0), (2, 0), (1, 0), (3, 0), (4, 0), (5, 0))), ("q", ((1, 1), (2, 2), (1, 1), (3, 3), (9, 4), (9, 0))))]
        check("carry, a chance address", [(how, hits, off) for x, how, hits, off, _ in carry(z[0], z[1], Labels("", tmp).read("7E0100 1 mode\n"))],
              [("the same address", [0x100], ["q4", "q5"])])

        # everything moved by 0x20 and one snapshot gone another way; two of the names have a copy each, further
        # off and the same way apart, that the drift missed: the distance the most names agree on
        lb = Labels("", tmp).read("".join("7E%04X 1 n%d\n" % (0x100 + 4 * k, k) for k in range(5)))
        z = [[snap("%s%d" % (k, n), **dict([("_%X" % (0x100 + d + 4 * j), bytes([(n + 1) * (j + 1) + (99 if k == "q" and n == 3 and j != 4 else 0)])) for j in range(5)] +
                                           [("_%X" % (0x9000 + 4 * j), bytes([(n + 1) * (j + 1)])) for j in range(2)])) for n in range(4)] for k, d in (("p", 0), ("q", 0x20))]
        check("carry, copies", [(how, hits[0], off, sure) for x, how, hits, off, sure in carry(z[0], z[1], lb)][2:],
              [("moved", 0x120 + 4 * j, ["q3"] if j != 4 else [], True) for j in (2, 3, 4)])
        check("carry, copies that fit better: said, not written", [(how, sure) for x, how, hits, off, sure in carry(z[0], z[1], lb)][:2], [("not told apart", False)] * 2)

        # a state's presses, through the state it was made from; one with nothing beside it; a folder used again
        for folder, lines in (("a", "# save /x/game.srm\nwait 900\ntap START\nshot t\nsave one\nwait 5\nsave two\n"),
                              ("b", "load %s/a/one.state\nwait 300\npoke 7E0010 1 05\nwait 300\npeek 7E0010 1\nsave end\nwait 9\n" % tmp)):
            os.makedirs(os.path.join(tmp, folder))
            open(os.path.join(tmp, folder, "script.txt"), "w").write(lines)
        check("presses", presses(os.path.join(tmp, "b", "end.state")), (["wait 900", "tap START", "wait 300", "poke 7E0010 1 05", "wait 300"], "/x/game.srm"))
        for bad in ("a/three.state", "c/end.state"):
            try:
                presses(os.path.join(tmp, bad))
                fails.append("presses: %s was taken" % bad)
            except KitError:
                pass
        check("a version that loads slower", later(["wait 900", "tap START", "wait 300", "wait 300", "tap A", "wait 20"], 14),
              ["wait 900", "tap START", "wait 300", "wait 14", "wait 300", "tap A", "wait 20"])
        check("the states' names", (names_of(["x/a/end.state", "x/b/c.state"]), names_of(["x/end.state"])), (["a", "b_c"], ["end"]))

        # pictures: a tile whose rows are colour 1, 2, 4, 8..., and a palette held in a state after video memory
        tile = bytearray(32)
        tile[0], tile[3], tile[20], tile[23] = 0x80, 0x40, 0x20, 0x10   # row 0 plane 0; row 1 plane 1; row 2 plane 2; row 3 plane 3
        t4 = snes_tiles(np.frombuffer(bytes(tile), np.uint8), 4)
        check("a tile's planes", (t4[0, 0, 0], t4[0, 1, 1], t4[0, 2, 2], t4[0, 3, 3], int(t4.sum())), (1, 2, 4, 8, 15))
        vram = np.random.RandomState(2).randint(0, 256, 65536, np.uint8)
        cg = np.arange(256, dtype=np.uint16) * 97
        st = os.path.join(tmp, "a.state")
        with open(st, "wb") as g:
            g.write(b"RASTATE\x01MEM " + bytes(99) + vram.tobytes() + cg.tobytes() + bytes(64))
        check("the colours from a state", state_cgram(st, vram).tolist(), cg.tolist())
        check("a colour", rgb15([0x7C1F]).tolist(), [[255, 0, 255]])
        check("a sheet's size", draw_snes(vram, cg, 4, 0, 64, "all").shape, (32, 16 * 128 + 15 * 4, 3))
        pv = np.zeros(1024 * 512, np.uint16)
        pv[1024 * 10:1024 * 10 + 16] = np.arange(16)
        pv[0] = 0x4321
        import ramkit_checks
        left_out = ramkit_checks.run(sys.modules[__name__], check, tmp)
        no_ghidra = ramkit_ghidra.checks(sys.modules[__name__], check, tmp)
        no_watch = ramkit_watch.checks(sys.modules[__name__], check, tmp)
        left_out = "; ".join(x for x in (left_out, no_ghidra, no_watch) if x)
        check("a PlayStation picture by its palette", draw_psx(pv.view(np.uint8), (0, 0, 1, 1), 4, (0, 10))[0].tolist(), rgb15([1, 2, 3, 4]).tolist())
    finally:
        shutil.rmtree(tmp)
    for f in fails:
        print("FAIL", f)
    print("ramkit self-test: %s%s" % ("ok" if not fails else "%d failed" % len(fails), " (%s)" % left_out if left_out else ""))
    return 1 if fails else 0


# ---- the command line ----

def build_parser():
    ap = argparse.ArgumentParser(description="Find where a game keeps something, and prove it (docs/MAPPING.md).",
                                 formatter_class=argparse.RawDescriptionHelpFormatter, epilog=__doc__.split("\n\n", 1)[1].replace("Pictures:\n", ramkit_more.HELP + ramkit_ghidra.HELP + "Pictures:\n" + ramkit_more.PICTURES))
    sub = ap.add_subparsers(dest="cmd", required=True)

    def cmd(name, *kinds):
        p = sub.add_parser(name)
        if "snaps" in kinds:
            p.add_argument("--size", type=int, choices=(1, 2, 4), default=1)
            p.add_argument("--range", default="")
            p.add_argument("--max", type=int, default=40)
            p.add_argument("--unaligned", action="store_true")
        p.add_argument("--game", dest="code", default="")
        return p

    p = cmd("run")
    p.add_argument("what", nargs="+", metavar="GAME [STATE] SCRIPT")
    p.add_argument("-o", "--out", required=True)
    p.add_argument("--save", help="a battery save (.srm) to start with")
    p = cmd("diff", "snaps")
    p.add_argument("--on", nargs="+", required=True)
    p.add_argument("--off", nargs="+", required=True)
    g = p.add_mutually_exclusive_group()
    g.add_argument("--changed", dest="mode", action="store_const", const="changed")
    g.add_argument("--unchanged", dest="mode", action="store_const", const="unchanged")
    p = cmd("bits", "snaps")
    p.add_argument("snaps", nargs="+")
    p = cmd("track", "snaps")
    p.add_argument("snaps", nargs="+")
    g = p.add_mutually_exclusive_group(required=True)
    g.add_argument("--values")
    g.add_argument("--moves")
    p.add_argument("--offset", default="0")
    p.add_argument("--bcd", action="store_true")
    p = cmd("find", "snaps")
    p.add_argument("snap")
    g = p.add_mutually_exclusive_group(required=True)
    for k in ("u8", "u16", "u32", "ascii", "text", "hex"):
        g.add_argument("--" + k)
    p.add_argument("--step", type=int, default=1)
    p = cmd("first")
    p.add_argument("what", nargs="+", metavar="GAME [STATE] SCRIPT ADDR[,LEN]...")
    p.add_argument("--to")
    p.add_argument("--save")
    p = cmd("prove")
    p.add_argument("what", nargs="+", metavar="GAME [STATE] ADDR=HEX...")
    p.add_argument("--before", default="")
    p.add_argument("--after", default="wait 30")
    p.add_argument("--hold", action="store_true")
    p.add_argument("--save")
    p.add_argument("-o", "--out", required=True)
    p = cmd("labels")
    p.add_argument("which", nargs="?")
    p = cmd("carry")
    p.add_argument("old")
    p.add_argument("new")
    p.add_argument("--write", action="store_true")
    p = cmd("presses")
    p.add_argument("state")
    p = cmd("remake")
    p.add_argument("game")
    p.add_argument("states", nargs="+")
    p.add_argument("-o", "--out", required=True)
    p.add_argument("--late", type=int, default=0)
    p.add_argument("--long", type=int, default=250)
    p.add_argument("-j", "--jobs", type=int, default=max(1, (os.cpu_count() or 2) - 1))
    ramkit_more.parsers(cmd)
    ramkit_ghidra.parsers(cmd)
    p = cmd("who")
    p.add_argument("what", nargs="+", metavar="GAME [STATE] SCRIPT WHERE...")
    p.add_argument("--reads", action="store_true")
    p.add_argument("--runs", action="store_true")
    p.add_argument("--before", default="")
    p.add_argument("--all", action="store_true")
    p.add_argument("--max", type=int, default=60)
    p.add_argument("--save")
    p.add_argument("-o", "--out")
    p = cmd("trace")
    p.add_argument("what", nargs="+", metavar="GAME [STATE] SCRIPT")
    p.add_argument("--save")
    p.add_argument("-o", "--out")
    p = cmd("uses")
    p.add_argument("rom", metavar="GAME")
    p.add_argument("where", nargs="+")
    p.add_argument("--routines", action="store_true")
    p.add_argument("--view")
    for name in ("code", "callers", "tables"):
        p = cmd(name)
        p.add_argument("rom", metavar="GAME")
        p.add_argument("where")
        p.add_argument("--around", type=int, default=0)
        p.add_argument("--m", type=int, choices=(8, 16), default=8)
        p.add_argument("--x", type=int, choices=(8, 16), default=8)
        p.add_argument("--len", type=int, default=32)
        p.add_argument("--asm", action="store_true")
        p.add_argument("--view")
    p = cmd("dma")
    p.add_argument("rom", metavar="GAME")
    p.add_argument("where", nargs="?")
    p = cmd("watched")
    p.add_argument("games", nargs="*")
    p = cmd("tiles")
    p.add_argument("vram")
    p.add_argument("-o", "--out", required=True)
    p.add_argument("--bpp", type=int, choices=(2, 4, 8, 16))
    p.add_argument("--at", default="0")
    p.add_argument("--count", type=int)
    p.add_argument("--palette", default="all")
    p.add_argument("--cols", type=int, default=16)
    p.add_argument("--scale", type=int, default=2)
    p.add_argument("--state")
    p.add_argument("--pal")
    p.add_argument("--rect")
    p.add_argument("--clut")
    sub.add_parser("test")
    p = sub.add_parser("selftest")
    p.add_argument("-o", "--out", default=os.path.join(REPO, "build", "ramkit", "selftest"))
    p.add_argument("-j", "--jobs", type=int, default=max(1, (os.cpu_count() or 2) - 1))
    p.add_argument("only", nargs="*")
    return ap


def split_state(what, least):
    """GAME [STATE] the rest: the state is there when the second word names one"""
    if len(what) < least:
        raise KitError("too few arguments: GAME [STATE] ...")
    game, rest = what[0], what[1:]
    if len(what) > least:
        word = rest[0]
        try:
            return Game(game, word), rest[1:]
        except KitError:
            if "=" not in word and ";" not in word and " " not in word.strip() and not re.fullmatch(r"[0-9A-Fa-f,]+", word):
                raise
    return Game(game), rest


def game_code(path):
    """a ROM's code (its CRC32) without running it; a disc's is known once it has run"""
    if system_of_rom(path) != "snes":
        return ""
    d = open(path, "rb").read()
    return "%08X" % zlib.crc32(d[512:] if len(d) % 1024 == 512 else d)


def names_for(game, code=""):
    """the names of a game about to run (a disc's: its harness says its code)"""
    if not code:
        code = game_code(game.rom)
    if not code:
        with tempfile.TemporaryDirectory(prefix="ramkit-") as t:
            game_only = Game(game.rom)
            game_only.run([], t)
            code = code_of([t])
    return Labels(code)


def main(argv=None):
    a = build_parser().parse_args(argv)
    if a.cmd == "test":
        return self_test()
    if a.cmd == "selftest":
        import ramkit_selftest
        return ramkit_selftest.run(a.out, a.jobs, a.only)

    if a.cmd == "run":
        game, rest = split_state(a.what, 2)
        if len(rest) != 1:
            raise KitError("one script: a file, or inline with ';'")
        log = game.run(script_lines(rest[0]), a.out, a.save)
        print(re.sub(r"(?m)^(?!ROM |peek |until|frame ).*\n?", "", log), end="")
        print("snapshots in %s" % a.out)
        return 0

    if a.cmd in ("diff", "bits", "track", "find"):
        paths = a.on + a.off if a.cmd == "diff" else [a.snap] if a.cmd == "find" else a.snaps
        snaps = load(paths)
        labels, rng = Labels(code_of(paths, a.code)), parse_range(a.range)
        step = a.size if snaps[0].aligned() and not a.unaligned else 1
        extra = None
        if a.cmd == "diff":
            hits = diff(snaps[:len(a.on)], snaps[len(a.on):], a.size, a.mode, step)
        elif a.cmd == "bits":
            hits = bits(snaps, a.size, step)
        elif a.cmd == "track" and a.values:
            hits = track_values(snaps, [int(v, 0) for v in a.values.split(",")], a.size, step, None if a.offset == "any" else int(a.offset), a.bcd)
        elif a.cmd == "track":
            hits = track_moves(snaps, a.moves.split(","), a.size, step)
        else:
            s = snaps[0]
            kind = next(k for k in ("u8", "u16", "u32", "ascii", "text", "hex") if getattr(a, k) is not None)
            v = getattr(a, kind)
            if kind[0] == "u":
                a.size = int(kind[1:]) // 8
                hits = find_bytes(s, int(v, 0).to_bytes(a.size, "little"), a.size if s.aligned() and not a.unaligned else 1)
            elif kind == "text":
                got = find_text(s, v, a.step)
                hits, extra = np.array([h for h, _ in got], np.int64), dict((h, " ".join("'%s' is %02X" % x for x in z.items())) for h, z in got)
            else:
                pat = v.encode("latin-1") if kind == "ascii" else bytes.fromhex(v)
                hits = find_bytes(s, pat)
        hits = in_range(snaps[0], hits, rng)
        show(hits, snaps, labels, a.size, a.max, [extra[int(h)] for h in hits] if extra else None)
        return 0

    if a.cmd == "first":
        game, rest = split_state(a.what, 3)
        labels = names_for(game, a.code)
        wanted = []
        for w in rest[1:]:
            name, _, n = w.partition(",")
            addr, size = parse_addr(name, labels, game.system)
            wanted.append((addr, int(n) if n else size or 1))
        with tempfile.TemporaryDirectory(prefix="ramkit-") as t:
            got = cmd_first(game, rest[0], wanted, t, bytes.fromhex(a.to)[::-1] if a.to else None, a.save)
        for addr, frame, line, was, now in got:
            name = next((" " + x.name for x in labels.all if x.addr == addr and not x.sram), "")
            if frame is None:
                print("%06X%s: %s in all of the script" % (addr, name, ("never %s" % a.to) if a.to else "still %s" % was.hex(" ").upper()))
            else:
                print("%06X%s: frame %d (`%s`), %s to %s" % (addr, name, frame, line, was.hex(" ").upper(), now.hex(" ").upper()))
        return 0

    if a.cmd == "prove":
        k = next((i for i, w in enumerate(a.what) if "=" in w), None)
        if k not in (1, 2) or any("=" not in w for w in a.what[k:]):
            raise KitError("prove GAME [STATE] ADDR=HEX...")
        game = Game(a.what[0], a.what[1] if k == 2 else None)
        labels = names_for(game, a.code)
        writes = []
        for w in a.what[k:]:
            where, v = w.split("=")
            if len(v) % 2 or not re.fullmatch("[0-9A-Fa-f]+", v):
                raise KitError("%s: a value is hex, two digits a byte" % w)
            x = labels.named(where)
            sram = where.startswith("sram+") or bool(x and x.sram)
            addr = int(where[5:], 16) if where.startswith("sram+") else parse_addr(where, labels, game.system)[0]
            writes.append((addr, bytes.fromhex(v)[::-1], sram))
        for line, _, box, _, note in cmd_prove(game, writes, a.out, a.before, a.after, a.hold, a.save):
            print("after %s: %s%s" % (line, note, ", in x %d to %d, y %d to %d" % (box[0], box[2], box[1], box[3]) if box else ""))
        print(a.out)
        return 0

    if a.cmd in ramkit_more.NAMES:
        return ramkit_more.run(sys.modules[__name__], a)
    if a.cmd in ramkit_ghidra.NAMES:
        return ramkit_ghidra.run(sys.modules[__name__], a)

    if a.cmd in ("who", "trace"):
        game, rest = split_state(a.what, 3 if a.cmd == "who" else 2)
        if a.cmd == "trace" and len(rest) != 1:
            raise KitError("one script: a file, or inline with ';'")
        if game.system != "snes":
            if a.cmd == "trace":
                raise KitError("trace is the Super Nintendo's: a disc's program is read with Ghidra (ramkit.py ghidra)")
            return ramkit_watch.who(sys.modules[__name__], a, game, rest)
        labels = Labels(a.code or game_code(game.rom))
        where = [parse_where(w, labels) for w in rest[1:]]
        with tempfile.TemporaryDirectory(prefix="ramkit-") as t:
            log, hits = watched_run(game, rest[0], a.out or t, where, "w" + "r" * getattr(a, "reads", 0) + "x" * getattr(a, "runs", 0), getattr(a, "before", ""), a.save)
        print(re.sub(r"(?m)^(?!peek |until |trace |watch).*\n?", "", log), end="")
        if a.cmd == "who":
            show_who(reader(game, labels), hits, where, a.all, a.max)
        return 0

    if a.cmd in ("uses", "code", "callers", "tables", "dma"):
        game = Game(a.rom)
        if game.system != "snes":
            if a.cmd not in ("uses", "code", "callers"):
                raise KitError("%s is the Super Nintendo's so far: a disc's game has code, callers and uses" % a.cmd)
            return ramkit_ghidra.run(sys.modules[__name__], a, game)
        labels = Labels(a.code or game_code(game.rom))
        r = reader(game, labels)
        if a.cmd == "uses":
            for w in a.where:
                show_uses(r, w, parse_where(w, labels), a.routines)
        elif a.cmd == "dma":
            show_dma(r, parse_where(a.where, labels) if a.where else None)
        else:
            show_code(r, a.cmd, parse_where(a.where, labels)[1], a)
        return 0

    if a.cmd == "watched":
        bad = 0
        for tag in [t for t in a.games if Game(t).system != "snes"]:
            a.games.remove(tag)
            with tempfile.TemporaryDirectory(prefix="ramkit-") as t:
                for what, n, wrong, first in ramkit_watch.same_play(sys.modules[__name__], Game(tag), t):
                    bad += bool(wrong) or not n
                    print("%-6s %s: %s" % (tag, what, "%d frames, memory, video memory and picture the same" % n if not wrong else "DIFFERENT in %d of %d frames, the first %d" % (wrong, n, first)), flush=True)
            if not a.games:
                return 1 if bad else 0
        tags = a.games or [t for t in games.GAMES if games.GAMES[t][5] == "snes" and games.rom(t)]

        def both(tag):
            with tempfile.TemporaryDirectory(prefix="ramkit-") as t:
                return same_play(tag, tag if os.path.exists(tag) else games.rom(tag), None, t)
        with concurrent.futures.ThreadPoolExecutor(os.cpu_count()) as pool:
            all_of = list(zip(tags, pool.map(both, tags)))
        for tag, (n, wrong, first) in all_of:
            bad += bool(wrong)
            print("%-6s %s" % (tag, "%d frames, memory, video memory and picture the same" % n if not wrong else "DIFFERENT in %d of %d frames, the first %d" % (wrong, n, first)), flush=True)
        return 1 if bad else 0

    if a.cmd == "labels":
        for f in sorted(os.listdir(LABELS)) if os.path.isdir(LABELS) else []:
            code = f[:-4]
            if f.endswith(".txt") and a.which in (None, code):
                x = Labels(code)
                print("%s  %s, %d names" % (code, x.title, len(x.all)) if not a.which else x.text(), end="\n" if not a.which else "")
        return 0

    if a.cmd == "carry":
        both = sorted(set(f for f in os.listdir(a.old) if f.endswith(".ram")) & set(os.listdir(a.new)))
        if len(both) < 2:
            raise KitError("at least two .ram snapshots of the same names in both folders")
        old, new = load([os.path.join(a.old, f) for f in both]), load([os.path.join(a.new, f) for f in both])
        labels, code = Labels(code_of([a.old], a.code)), code_of([a.new])
        if not labels.all:
            raise KitError("no names for %s in %s" % (labels.code or "the old version", LABELS))
        out = Labels(code)
        astray, unsure = {}, []
        for x, how, hits, off, sure in carry(old, new, labels):
            print("%-24s %06X  %s%s%s" % (x.name, x.addr, how, ": " + " ".join(addr_text(new[0], h) for h in hits[:6]) + (" ... (%d)" % len(hits) if len(hits) > 6 else "") if hits else "",
                                          "  (in %d of %d snapshots)" % (len(both) - len(off), len(both)) if off else ""))
            for s in off:
                astray.setdefault(s, []).append(x.name)
            if not sure or not hits:
                unsure.append(x.name)
            if hits and sure and not out.named(x.name):
                out.all.append(Label(new[0].base + hits[0], x.each, x.name, x.what, count=x.count, how=["carried from %s (%s%s), not proven here yet" % (labels.code, how, ", in %d of %d snapshots" % (len(both) - len(off), len(both)) if off else "")]))
        if astray:
            print("\nSnapshots that don't fit (the other version played out differently there, or keeps something else):")
            for s in sorted(astray, key=lambda s: (-len(astray[s]), s)):
                print("  %-22s %d name%s: %s" % (s, len(astray[s]), "s" * (len(astray[s]) > 1), ", ".join(astray[s])))
        if a.write:
            if not code or code == labels.code:
                raise KitError("the new snapshots' log.txt doesn't name another version")
            with open(out.path, "w") as f:
                f.write(out.text())
            print(out.path + ("; not in it: " + ", ".join(n for n in unsure if not out.named(n)) if any(not out.named(n) for n in unsure) else ""))
        return 0

    if a.cmd == "presses":
        lines, save = presses(a.state)
        print("\n".join((["# save " + save] if save else []) + lines))
        return 0

    if a.cmd == "remake":
        failed = 0
        for name, writes, wrong in cmd_remake(a.game, a.states, a.out, a.late, a.long, a.jobs):
            failed += bool(wrong)
            print("%-22s %s" % (name, wrong or "made" + (" (its script writes to the game %d times, at the first version's addresses)" % writes if writes else "")), flush=True)
        print("%d of %d in %s" % (len(a.states) - failed, len(a.states), a.out))
        return 1 if failed else 0

    if a.cmd == "tiles":
        v = np.fromfile(a.vram, np.uint8)
        if len(v) == 65536:
            colours = None
            if a.pal:
                path, _, addr = a.pal.rpartition(":")
                s = Snap(path)
                i = index_of(s, int(addr, 16))
                raw = s.b[i:i + 512]
                colours = np.zeros(256, np.uint16)
                colours[:len(raw) // 2] = np.frombuffer(raw.tobytes()[:len(raw) // 2 * 2], np.uint16)
            else:
                st = a.state or a.vram[:-5] + ".state"
                if a.state or os.path.exists(st):
                    colours = state_cgram(st, v)
                else:
                    print("no %s: drawn in greys (--state, --pal)" % st)
            px = draw_snes(v, colours, a.bpp or 4, int(a.at, 16), a.count, a.palette, a.cols)
        elif len(v) == 1024 * 512 * 2:
            nums = lambda s: tuple(int(n) for n in s.split(",")) if s else None
            px = draw_psx(v, nums(a.rect), a.bpp or 16, nums(a.clut))
        else:
            raise KitError("%s: neither the Super Nintendo's video memory nor the PlayStation's (Flycast gives none)" % a.vram)
        im = Image.fromarray(np.ascontiguousarray(px), "RGB")
        im.resize((im.width * a.scale, im.height * a.scale), Image.NEAREST).save(a.out)
        print("%s (%d x %d)" % (a.out, im.width, im.height))
        return 0


if __name__ == "__main__":
    try:
        sys.exit(main())
    except KitError as e:
        print("ramkit: %s" % e, file=sys.stderr)
        sys.exit(2)
    except BrokenPipeError:   # (its output cut short: `| head`)
        os.dup2(os.open(os.devnull, os.O_WRONLY), sys.stdout.fileno())
        sys.exit(1)
