"""The mapping kit's commands for a disc's program (#226), as tools/ramkit.py
calls them: a PlayStation's or a Dreamcast's read in from the disc where the
owner keeps it, and Ghidra asked about it without its window. K is ramkit.py
itself; the disc's reader is ramkit_disc.py, the two scripts Ghidra runs are in
tools/ghidra/.

Ghidra is on the PC only (../toolchain/ghidra, its Java ../toolchain/jdk-ghidra;
or $RAMKIT_GHIDRA and $RAMKIT_GHIDRA_JAVA): nothing of it is in the
repository or the app. What it keeps of a game (build/ramkit/ghidra/CODE/) has
the program in it, so it stays out of the repository as the snapshots do."""
import concurrent.futures
import fcntl
import os
import random
import re
import struct
import subprocess
import tempfile
import time

import numpy as np

import ramkit_disc as RD
import ramkit_psyq

HELP = """Which code, on a disc (PlayStation, Dreamcast: Ghidra, docs/MAPPING.md step 6):
  ramkit.py disc GAME [FILE.ram...]            the disc's code and the program
        it boots, with its address; its files; with snapshots, which of its
        files are in memory there, and where (--all: those under half
        there too, and every file of a kind that looks alike)
  ramkit.py ghidra GAME [--also FILE@ADDR...] [--snap FILE.ram [--as NAME]]
        [--names LIST] [--psyq] [--redo]
        reads the disc's program in, for the three below (once: minutes).
        --also: another file of the disc, at its address. --snap: memory as
        a snapshot has it instead, whatever was loaded then (a view of its
        own, called NAME). --names: a public list of names and addresses,
        kept as unproven. --psyq (PlayStation): the names of Sony's library
        routines in the program the disc boots, unproven too. With none of
        them: what has been read in
  ramkit.py code GAME WHERE [--asm] [--view NAME]
        the routine at an address or a name as C (--asm: its instructions),
        with the names of tools/labels/; `>` the lines of the address asked
  ramkit.py callers GAME WHERE [--view NAME]    what calls it, where its
        address is kept, and what it calls
  ramkit.py uses GAME WHERE[,LEN]... [--routines] [--view NAME]
        every instruction with the address written in it: reads, writes,
        takes its address (--routines: counted by routine). A name ending
        in `?` isn't proven: someone's list said so, or the labels' note
        says "not proven"

"""
NAMES = ("ghidra", "disc")
LANGUAGE = {"psx": "MIPS:LE:32:default", "dreamcast": "SuperH4:LE:32:default"}
# (the console's memory: its work RAM from src/system.c, and the PlayStation's 1 KB of fast memory)
MORE_MEMORY = {"psx": [(0x1F800000, 0x400)], "dreamcast": []}
SCRIPTS = os.path.join(os.path.dirname(os.path.abspath(__file__)), "ghidra")
BESIDE = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))


def parsers(cmd):
    p = cmd("disc")
    p.add_argument("rom", metavar="GAME")
    p.add_argument("snaps", nargs="*")
    p.add_argument("--max", type=int, default=400)
    p.add_argument("--all", action="store_true")
    p = cmd("ghidra")
    p.add_argument("rom", metavar="GAME")
    p.add_argument("--also", nargs="+", default=[])
    p.add_argument("--snap")
    p.add_argument("--as", dest="view")
    p.add_argument("--names")
    p.add_argument("--psyq", action="store_true")
    p.add_argument("--redo", action="store_true")


def home():
    return os.environ.get("RAMKIT_GHIDRA") or os.path.join(BESIDE, "toolchain", "ghidra")


def java():
    return os.environ.get("RAMKIT_GHIDRA_JAVA") or os.path.join(BESIDE, "toolchain", "jdk-ghidra")


def installed():
    return os.path.exists(os.path.join(home(), "support", "analyzeHeadless")) and os.path.exists(os.path.join(java(), "bin", "java"))


ROOT = None   # (the self-test's own folder)


def folder(K, code):
    return os.path.join(ROOT or os.path.join(K.REPO, "build", "ramkit", "ghidra"), code)


def trouble(log):
    """the lines of Ghidra's that say it failed: a report that isn't a success, or a script of ours that broke.
    Not every ERROR: reading memory through, it tries data as code and says so of each ("Pcode error at ..."), and goes on"""
    return [l for l in log.splitlines() if re.match(r".*(REPORT: (?!.*succeeded).*(failed|Abort|rror)|Script .* not found|SCRIPT ERROR|REPORT SCRIPT ERROR)", l)]


def headless(K, where, args, timeout=7200):
    """Ghidra without its window on the game's folder: what it printed. One at a time for a game (its folder has a lock)"""
    if not installed():
        raise K.KitError("Ghidra isn't here: %s and its Java %s (docs/MAPPING.md, step 6)" % (home(), java()))
    os.makedirs(where, exist_ok=True)
    env = dict(os.environ, JAVA_HOME=java())
    with open(os.path.join(where, "lock"), "w") as lock:
        fcntl.flock(lock, fcntl.LOCK_EX)
        r = subprocess.run([os.path.join(home(), "support", "analyzeHeadless"), where, "kit"] + args +
                           ["-scriptPath", SCRIPTS, "-log", os.path.join(where, "ghidra.log"), "-scriptlog", os.path.join(where, "script.log")],
                           env=env, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True, errors="replace", timeout=timeout)
    open(os.path.join(where, "last.txt"), "w").write(r.stdout)
    bad = trouble(r.stdout)
    if r.returncode or bad:
        raise K.KitError("Ghidra: %s (%s)" % ("; ".join(b.strip()[:300] for b in bad[:3]) or "exit %d" % r.returncode, os.path.join(where, "last.txt")))
    return r.stdout


# ---- names: ours (tools/labels/), and a public list's ----

def read_public(text):
    """[(address, kind, name)] from a list of names as people publish them:
    `name = 0x8C010000; // type:func`, `8C010000 name`, `name 0x8C010000`.
    kind: f a routine, d data, ? not said"""
    out, seen = [], set()
    for line in text.splitlines():
        note = ""
        for mark in ("//", "#"):
            if mark in line:
                line, _, more = line.partition(mark)
                note += more
        m = re.match(r"\s*([A-Za-z_.$@][\w.$@]*)\s*[=:]?\s*(?:0x)?([0-9A-Fa-f]{8})\s*;?\s*$", line) or None
        if m:
            name, addr = m[1], m[2]
        else:
            m = re.match(r"\s*(?:0x)?([0-9A-Fa-f]{8})[\s:,]+(?:[A-Za-z]\s+)?([A-Za-z_.$@][\w.$@]*)\s*$", line)
            if not m:
                continue
            name, addr = m[2], m[1]
        kind = "f" if re.search(r"type:\s*func", note) else "d" if re.search(r"type:", note) else "?"
        if (addr.upper(), name) not in seen:
            seen.add((addr.upper(), name))
            out.append((int(addr, 16), kind, name))
    return out


def public_path(K, code):
    return os.path.join(folder(K, code), "public-names.txt")


def psyq_path(K, code):
    return os.path.join(folder(K, code), "psyq-names.txt")


def load_public(K, code):
    """the names that aren't ours: a list's, then the PsyQ libraries' where the list has none"""
    out, taken = [], set()
    for p in (public_path(K, code), psyq_path(K, code)):
        got = [(int(a, 16), k, n) for a, k, n in (l.split() for l in open(p) if l.strip() and not l.startswith("#"))] if os.path.exists(p) else []
        out += [x for x in got if x[0] not in taken]
        taken.update(x[0] for x in got)
    return out


def keep_names(path, source, names):
    os.makedirs(os.path.dirname(path), exist_ok=True)
    with open(path, "w") as f:
        f.write("# from %s: other people's names, none of them proven here\n" % source)
        f.write("".join("%08X %s %s\n" % x for x in names))


def name_libraries(K, game, disc, code):
    """Sony's library routines in the boot program, named by their signatures"""
    if game.system != "psx":
        raise K.KitError("--psyq is for a PlayStation disc: its libraries are Sony's")
    objects = ramkit_psyq.read(ramkit_psyq.home())
    if not objects:
        raise K.KitError("no PsyQ signatures in %s (docs/MAPPING.md, step 6)" % ramkit_psyq.home())
    boot = disc.boot()
    version, names, left = ramkit_psyq.match(boot.data, boot.addr, objects)
    got = [(a, "f", n) for a, n in names]
    keep_names(psyq_path(K, code), "the signatures of PsyQ %s" % version, got)
    print("%s: %s" % (boot.name, "%d library routines named, PsyQ %s (%d signatures left out: they fit in two places, or under two names); kept as unproven" % (len(got), version, left)
                      if got else "none of the PsyQ libraries' routines found"))
    return got


def shown(name, proven):
    return name if proven else name + "?"


def all_names(labels, public, files=None):
    """[(address, size, count, the name as shown)]: ours first, then the public
    list's where we have none. Size 0: a routine; -1: a name and no more.
    Only a label whose notes don't say "not proven" is shown without `?`.
    A label with a note `in FILE` is of a part of the program that isn't
    always loaded: left out where FILE isn't among files"""
    out, taken = [], set()
    for x in labels.all:
        part = [m[1].upper() for m in (re.fullmatch(r"in (\S+)", h) for h in x.how) if m]
        if not x.sram and (files is None or not part or any(f.upper() in part for f in files)):
            out.append((x.addr, x.each if x.size else 0, x.count, shown(x.name, x.proven())))
            taken.add(x.addr)
    for addr, kind, name in public:
        if addr not in taken:
            out.append((addr, 0 if kind == "f" else -1, 0, shown(name, False)))
            taken.add(addr)
    return out


def parse_where(K, text, names, system):
    """(address, length) of an address, or a name of ours or the list's (with or without its `?`)"""
    word, _, n = text.partition(",")
    found = [x for x in names if x[3].rstrip("?") == word.rstrip("?")]
    if found:
        addr, size, count = found[0][:3]
        length = max(size, 1) * max(count, 1)
    elif re.fullmatch(r"(0x)?[0-9A-Fa-f]{6,8}", word):
        addr, length = int(word, 16), 1
        base, mask, _ = K.SYSTEMS[system]
        if addr <= mask:
            addr += base
    else:
        raise K.KitError("%s: not an address, nor a name in the labels or the public list" % text)
    return addr, int(n, 0) if n else length


# ---- reading a program in ----

def views(K, code):
    d = folder(K, code)
    return sorted(f[:-5] for f in os.listdir(d) if f.endswith(".view")) if os.path.isdir(d) else []


def view_files(K, code, view):
    """[(a file of the disc, its address, its length, how much of it is there in percent)] of a view"""
    out = []
    for line in open(os.path.join(folder(K, code), view + ".view")):
        w = line.split()
        if len(w) >= 3 and w[0] != "routines" and re.fullmatch("[0-9A-F]{8}", w[1]):
            out.append((w[0], int(w[1], 16), int(w[2]), int(w[3]) if len(w) > 3 else 100))
    return [f for f in out if f[0] != "memory"]


def file_of(files, addr):
    """the file an address is in: where two lie over each other, the one more wholly there"""
    inside = [f for f in files if f[1] <= addr < f[1] + f[2]]
    return max(inside, key=lambda f: f[3])[0] if inside else ""


def pick_view(K, code, view):
    have = views(K, code)
    if view:
        if view not in have:
            raise K.KitError("no view %s of %s: %s" % (view, code, ", ".join(have) or "none read in yet (ramkit.py ghidra GAME)"))
        return view
    if "disc" in have or len(have) == 1:
        return "disc" if "disc" in have else have[0]
    raise K.KitError("%s: %s" % (code, "which view? --view " + " or ".join(have) if have else "not read in yet: ramkit.py ghidra GAME"))


def pieces_for(K, game, disc, also, snap):
    """[(name, address, bytes)], the first the one Ghidra is handed; and where the program starts"""
    boot = disc.boot()
    if snap:
        s = K.Snap(snap, system=game.system)
        if s.system != game.system:
            raise K.KitError("%s isn't this console's memory" % snap)
        i = K.index_of(s, boot.entry)
        same = i is not None and s.b[i:i + 64].tobytes() == boot.data[boot.entry - boot.addr:boot.entry - boot.addr + 64]
        return [("memory", s.base, s.b.tobytes())], boot.entry if same else None, boot.gp
    out = [(boot.name, boot.addr, boot.data)]
    for word in also:
        name, _, at = word.rpartition("@")
        if not name or not re.fullmatch("[0-9A-Fa-f]{8}", at):
            raise K.KitError("--also FILE@ADDR, the address 8 hex digits (ramkit.py disc GAME FILE.ram finds it): %s" % word)
        out.append((disc.find(name)[0], int(at, 16), disc.read(name)))
    out.sort(key=lambda p: p[1])
    for a, b in zip(out, out[1:]):
        if a[1] + len(a[2]) > b[1]:
            raise K.KitError("%s (to %08X) and %s (from %08X) would lie over each other: a view each (--snap), or one of them" % (a[0], a[1] + len(a[2]), b[0], b[1]))
    return out, boot.entry, boot.gp


def read_in(K, game, code, view, pieces, entry, gp, public, there=()):
    """hands the pieces to Ghidra as the view, and waits for it to read them through"""
    where = folder(K, code)
    base, mask, _ = K.SYSTEMS[game.system]
    with tempfile.TemporaryDirectory(prefix="ramkit-ghidra-") as t:
        lines = []
        for k, (name, addr, data) in enumerate(pieces):
            path = os.path.join(t, view if k == 0 else "piece%d" % k)
            open(path, "wb").write(data)
            safe = re.sub(r"[^\w.]", "_", name)
            lines.append("first %s" % safe if k == 0 else "block %s %08X %s" % (safe, addr, path))
        lines += ["ram %08X %X" % r for r in [(base, mask + 1)] + MORE_MEMORY[game.system]]
        lines += ["entry %08X" % entry] if entry is not None else []
        lines += ["gp %08X" % gp]
        lines += ["routine %08X" % a for a, kind, _ in public if kind == "f"]
        manifest = os.path.join(t, "manifest.txt")
        open(manifest, "w").write("\n".join(lines) + "\n")
        t0 = time.time()
        log = headless(K, where, ["-import", os.path.join(t, view), "-overwrite", "-loader", "BinaryLoader", "-loader-baseAddr", "0x%08X" % pieces[0][1],
                                  "-processor", LANGUAGE[game.system], "-preScript", "RamkitLoad.java", manifest, "pre", "-postScript", "RamkitLoad.java", manifest, "post"])
    m = re.search(r"RAMKIT routines (\d+) bytes (\d+) listed (\d+) loose (\d+)", log)
    if not m:
        raise K.KitError("Ghidra read it in and said nothing of what it found (%s)" % os.path.join(where, "last.txt"))
    with open(os.path.join(where, view + ".view"), "w") as f:
        f.write("".join("%s %08X %d\n" % (name, addr, len(data)) for name, addr, data in pieces))
        f.write("".join("%s %08X %d %d\n" % x for x in there))
        f.write("routines %s, %s bytes of code\n" % (m[1], m[2]))
    return int(m[1]), int(m[2]), time.time() - t0


def fits(K, game, code, view, public):
    """how many of a list's names are at a routine's start in a view, and how many inside one"""
    lines = ask(K, game, ["routines"], view, code)["routines"]
    spans = sorted((int(w[0], 16), int(w[1])) for w in (l.split() for l in lines))
    starts = set(a for a, _ in spans)
    first = np.array([a for a, _ in spans], np.int64)
    last = first + np.array([n for _, n in spans], np.int64)
    at = np.array([a for a, _, _ in public], np.int64)
    k = np.clip(np.searchsorted(first, at, "right") - 1, 0, len(first) - 1)
    within = (at > first[k]) & (at < last[k])
    return sum(int(a) in starts for a in at), int(within.sum())


def cmd_ghidra(K, a):
    game = K.Game(a.rom)
    if game.system not in LANGUAGE:
        raise K.KitError("Ghidra is for a disc's program: the Super Nintendo has `who` and `code` from what its core saw run")
    disc = RD.Disc(game.rom)
    code = disc.code()
    where = folder(K, code)
    if a.names:
        got = read_public(open(a.names, errors="replace").read())
        if not got:
            raise K.KitError("%s: no line of it is a name and an 8-digit address" % a.names)
        keep_names(public_path(K, code), os.path.abspath(a.names), got)
        print("%d names from %s, kept as unproven: shown with `?`" % (len(got), a.names))
    if a.psyq:
        got = name_libraries(K, game, disc, code) + (got if a.names else [])
    if a.names or a.psyq and got:
        if views(K, code) and not (a.snap or a.also or a.redo):
            # is it this version's list? A list for another has its names in the middle of routines
            v = pick_view(K, code, a.view if a.view in views(K, code) else None if "disc" in views(K, code) or len(views(K, code)) == 1 else views(K, code)[0])
            starts, inside = fits(K, game, code, v, got)
            print("in view %s, %d of them are where a routine starts, %d in the middle of one%s" % (
                v, starts, inside, ": the list may be for another version of the game" if inside > starts // 4 else ""))
    view = a.view or (os.path.splitext(os.path.basename(a.snap))[0] if a.snap else "disc")
    if not re.fullmatch(r"[\w.-]+", view):
        raise K.KitError("a view's name is letters, digits, - and _: %s" % view)
    have = views(K, code)
    if have and not a.redo and not a.also and (view in have or ((a.names or a.psyq) and not a.snap)):
        for v in have:
            print("%s, view %s:" % (code, v))
            print("".join("    " + l for l in open(os.path.join(where, v + ".view"))), end="")
        return 0
    pieces, entry, gp = pieces_for(K, game, disc, a.also, a.snap)
    there = [(path, addr, size, same * 100 // size) for addr, path, same, size in files_there(disc, K.Snap(a.snap, system=game.system))[0]] if a.snap else []
    n, total, took = read_in(K, game, code, view, pieces, entry, gp, load_public(K, code), there)
    for name, addr, data in pieces:
        print("%s at %08X, %d bytes" % (name, addr, len(data)))
    for path, addr, size, percent in there:
        print("    %s at %08X, %d%% of it there" % (path, addr, percent))
    print("%s, view %s: %d routines, %d bytes of code (%d seconds). Now: code, callers, uses" % (code, view, n, total, took))
    return 0


# ---- asking ----

def ask(K, game, asks, view=None, code=None, labels=None):
    """Ghidra's answers to lines of tools/ghidra/RamkitAsk.java's, as {the line: its answer's lines}"""
    code = code or RD.Disc(game.rom).code()
    view, where = pick_view(K, code, view), folder(K, code)
    names = all_names(labels or K.Labels(code), load_public(K, code), [f[0] for f in view_files(K, code, view)])
    with tempfile.TemporaryDirectory(prefix="ramkit-ghidra-") as t:
        files = [os.path.join(t, n) for n in ("names", "asks", "out")]
        open(files[0], "w").write("".join("%08X %d %d %s\n" % x for x in names))
        open(files[1], "w").write("\n".join(asks) + "\n")
        headless(K, where, ["-process", view, "-noanalysis", "-readOnly", "-postScript", "RamkitAsk.java"] + files, timeout=1800)
        if not os.path.exists(files[2]):
            raise K.KitError("Ghidra gave no answer (%s)" % os.path.join(where, "last.txt"))
        out, now = {}, None
        for line in open(files[2], errors="replace").read().splitlines():
            if line.startswith("== "):
                now = out.setdefault(line[3:], [])
            elif now is not None:
                now.append(line)
    return out


def cmd_ask(K, a, game):
    """code, callers and uses, for a game on a disc"""
    code = RD.Disc(game.rom).code()
    view = pick_view(K, code, getattr(a, "view", None))
    files = view_files(K, code, view)
    names = all_names(K.Labels(code), load_public(K, code), [f[0] for f in files])
    words = a.where if isinstance(a.where, list) else [a.where]
    asks = []
    for w in words:
        addr, length = parse_where(K, w, names, game.system)
        asks.append({"code": "code %08X %s" % (addr, "asm" if getattr(a, "asm", False) else "c"), "callers": "callers %08X" % addr,
                     "uses": "uses %08X %X" % (addr, length)}[a.cmd])
    got = ask(K, game, asks, view, code)
    bad = 0

    def place(f):
        """a line of Ghidra's (what, from, routine, how far in, instruction...) as text"""
        at = int(f[1], 16)
        inside = "%s%s" % (f[2], "+" + f[3] if f[3] not in ("", "0") else "") if f[2] else "(in no routine)" if f[4] else ""
        return "%-20s %s  %-26s %-16s %s" % (f[0], f[1], inside, file_of(files, at), f[4] or "(its address kept among data: a table?)")

    for w, q in zip(words, asks):
        lines = got.get(q, ["! no answer"])
        fields = [l.split("\t") for l in lines if "\t" in l]
        for line in lines:   # (a routine's own line, its C or its instructions, or why not)
            if "\t" not in line:
                bad += line.startswith("!")
                word = line.split()
                tag = file_of(files, int(word[2], 16)) if line.startswith("# ") and len(word) > 2 and re.fullmatch("[0-9A-F]{8}", word[2]) else ""
                others = [v for v in views(K, code) if v != view]
                print((line[2:] if line.startswith(("! ", "# ")) else line) + ("  (%s)" % tag if tag else "") +
                      ("  (view %s; there is also: --view %s)" % (view, ", ".join(others)) if line.startswith("!") and others else ""))
        if a.cmd == "uses":
            if not lines:
                print("%s: no instruction has this address written in it (one reached through a pointer, or counted from a table's start, wouldn't show)" % w)
            else:
                print("%s: %d place%s in the code" % (w, len(fields), "s" * (len(fields) != 1)))
            if getattr(a, "routines", False):
                by = {}
                for f in fields:
                    key = (int(f[1], 16) - int(f[3] or "0", 16), f[2]) if f[4] else (int(f[1], 16), "(data) " + f[2])
                    by.setdefault(key, {}).setdefault(f[0], []).append(f)
                for (at, name), kinds in sorted(by.items()):
                    print("  %08X  %-24s %-16s %s" % (at, name or "(in no routine)", file_of(files, at), ", ".join("%s %d" % (k, len(v)) for k, v in sorted(kinds.items()))))
                fields = []
            for f in fields:
                print("  " + place(f) + ("   (+%s)" % f[5] if f[5] != "0" else ""))
        elif a.cmd == "callers":
            if lines and not lines[0].startswith("!") and not any(f[0] != "calls" for f in fields):
                print("  nothing calls it by its address in the code: reached through a table or a pointer, or never")
            for f in fields:
                print("  %-20s %s  %-26s %s" % ("it calls", f[1], f[2], file_of(files, int(f[1], 16))) if f[0] == "calls" else
                      "  " + place([{"call": "called from", "jump": "jumped to from", "addr": "its address taken", "kept": "kept"}[f[0]]] + f[1:]))
    return 1 if bad else 0


# ---- the disc ----

def find_in(snap, data, least=32):
    """where a file's bytes are in a snapshot: [(index, how many of its bytes are the same there)], the best first.
    Looked for by the six stretches of it with the most different values in them, of 64 tried along it: a picture
    of 16 colours has no stretch with many (Symphony of the Night's F_MAP.BIN was missed for that). A stretch that
    is in memory in more than 64 places says nothing of where the file is"""
    whole, found = snap.b.tobytes(), {}
    spots = sorted(range(0, max(len(data) - least, 1), max(len(data) // 64, 4)), key=lambda at: -len(set(data[at:at + least])))[:6]
    for at in spots:
        probe = data[at:at + least]
        if len(probe) < least or len(set(probe)) < 3:
            continue
        hits, p = [], whole.find(probe)
        while p >= 0 and len(hits) <= 64:
            hits.append(p)
            p = whole.find(probe, p + 1)
        for p in hits if len(hits) <= 64 else []:
            if p - at >= 0:
                found[p - at] = 0
    mine = np.frombuffer(data, np.uint8)
    for i in found:
        there = snap.b[i:i + len(mine)]
        found[i] = int(np.count_nonzero(there == mine[:len(there)]))
    return sorted(found.items(), key=lambda f: -f[1])


def files_there(disc, snap, every=False):
    """the disc's files in a snapshot: ([(address, path, bytes the same, its size)], {one of them: how many alike were left out}).
    Files alike (a game's sound tables, say) all turn up where one of them is: the best of each place"""
    boot, got = disc.boot(), []
    for path, _, size in disc.files():
        if 256 <= size <= len(snap.b):
            data = boot.data if path.upper() == boot.name.upper() else disc.read(path)
            hits = find_in(snap, data)
            if hits and hits[0][1] * (5 if every else 2) >= len(data):
                got.append((snap.base + hits[0][0], path, hits[0][1], len(data)))
    kept, others = [], {}
    for hit in sorted(got, key=lambda g: (-g[2] / g[3], g[1])):
        over = [k for k in kept if min(k[0] + k[3], hit[0] + hit[3]) - max(k[0], hit[0]) > hit[3] // 2 and k[3] < 4 * hit[3]]
        if over and not every:
            others[over[0]] = others.get(over[0], 0) + 1
        else:
            kept.append(hit)
    return sorted(kept), others


def cmd_disc(K, a):
    game = K.Game(a.rom)
    if game.system not in LANGUAGE:
        raise K.KitError("%s isn't a disc" % game.rom)
    disc = RD.Disc(game.rom)
    boot = disc.boot()
    files = disc.files()
    print("%s: %d files; it boots %s, %d bytes at %08X, starting at %08X%s" % (disc.code(), len(files), boot.name, len(boot.data), boot.addr, boot.entry,
                                                                              ", gp %08X" % boot.gp if boot.gp else ""))
    if not a.snaps:
        for path, _, size in files[:a.max]:
            print("%10d  %s" % (size, path))
        if len(files) > a.max:
            print("... (%d more: --max)" % (len(files) - a.max))
        return 0
    for s in K.load(a.snaps, game.system):
        print("%s:" % s.path)
        kept, others = files_there(disc, s, a.all)
        for hit in kept:
            addr, path, same, size = hit
            print("    %08X to %08X  %-24s %3d%% of its %d bytes are there%s" % (addr, addr + size, path, same * 100 // size, size,
                                                                               "  (and %d like it: --all)" % others[hit] if hit in others else ""))
        if not kept:
            print("    none of the disc's files is there as it is on the disc (packed, or not loaded)")
    return 0


def run(K, a, game=None):
    try:
        return (cmd_ask(K, a, game) if game else globals()["cmd_" + a.cmd](K, a)) or 0
    except RD.DiscError as e:
        raise K.KitError(str(e))


# ---- the self-test's part (tools/ramkit.py test): made-up discs, and Ghidra on them where it's installed ----

def made_up_disc(folder, name, files, dreamcast=False):
    """a disc of our own: a table of files (one level of folders) and the files; a .cue with its .bin, or a .gdi"""
    def rec(name, lba, size, flags):
        r = bytearray(33 + len(name) + (len(name) % 2 == 0))
        r[0], r[25], r[28], r[32] = len(r), flags, 1, len(name)
        for at, n in ((2, lba), (10, size)):   # (each number both ways round, as on a real one)
            struct.pack_into("<I", r, at, n)
            struct.pack_into(">I", r, at + 4, n)
        r[33:33 + len(name)] = name
        return bytes(r)

    first = 45000 if dreamcast else 0
    dirs = sorted(set(p.split("/")[0] for p in files if "/" in p))
    at = {d: first + 19 + k for k, d in enumerate(dirs)}
    sectors, place = {}, first + 19 + len(dirs)
    where = {}
    for path, data in files.items():
        where[path] = place
        for k in range(0, max(len(data), 1), 2048):
            sectors[place] = data[k:k + 2048]
            place += 1
    for d in [""] + dirs:
        body = rec(b"\x00", at.get(d, first + 18), 2048, 2) + rec(b"\x01", first + 18, 2048, 2)
        body += b"".join(rec(x.encode(), at[x], 2048, 2) for x in dirs) if not d else b""
        for path, data in files.items():
            if path.rpartition("/")[0] == d:
                body += rec((path.rpartition("/")[2] + ";1").encode(), where[path], len(data), 0)
        sectors[at.get(d, first + 18)] = body
    pvd = bytearray(2048)
    pvd[0:7] = b"\x01CD001\x01"
    pvd[156:190] = rec(b"\x00", first + 18, 2048, 2)
    sectors[first + 16] = bytes(pvd)
    if dreamcast:
        head = bytearray(b" " * 256)
        head[0:16], head[0x20:0x2B], head[0x40:0x4A], head[0x60:0x70] = b"SEGA SEGAKATANA ", b"GD-ROM1/1  ", b"MK-99999  ", b"1ST_READ.BIN    "
        sectors[first] = bytes(head)
    skip = 16 if dreamcast else 24
    with open(os.path.join(folder, name + ".bin"), "wb") as f:
        for n in range(first, place):
            f.write(bytes(15) + bytes([1 if dreamcast else 2]) + bytes(skip - 16) + sectors.get(n, b"").ljust(2048, b"\0") + bytes(2352 - 2048 - skip))
    for track in ("none.bin", "none.raw") if dreamcast else ():   # (the two tracks before the game's: empty, but Flycast opens them)
        open(os.path.join(folder, track), "wb").write(bytes(2352))
    path = os.path.join(folder, name + (".gdi" if dreamcast else ".cue"))
    with open(path, "w") as f:
        f.write("3\n1 0 4 2352 none.bin 0\n2 450 0 2352 none.raw 0\n3 45000 4 2352 %s.bin 0\n" % name if dreamcast else
                'FILE "%s.bin" BINARY\n  TRACK 01 MODE2/2352\n    INDEX 01 00:00:00\n' % name)
    return path


# a start that calls a routine, which adds one to a counter kept at +10100: on the PlayStation's processor, and the Dreamcast's
MIPS = struct.pack("<15I", 0x27BDFFE8, 0xAFBF0010, 0x0C004008, 0, 0x8FBF0010, 0x27BD0018, 0x03E00008, 0,
                   0x3C038002, 0x8C620100, 0, 0x24420001, 0xAC620100, 0x03E00008, 0)
SH4 = struct.pack("<8HI", 0x4F22, 0xD003, 0x400B, 0x0009, 0x4F26, 0x000B, 0x0009, 0x0009, 0x8C010020) + bytes(12) + \
    struct.pack("<6HI", 0xD102, 0x6012, 0x7001, 0x2102, 0x000B, 0x0009, 0x8C020100)


def checks(K, check, tmp):
    """what's left out, or None"""
    global ROOT
    exe = bytearray(0x800) + MIPS.ljust(0x800, b"\0")
    exe[0:8] = b"PS-X EXE"
    struct.pack_into("<4I", exe, 0x10, 0x80010000, 0, 0x80010000, 0x800)
    other = bytes(range(256)) * 9
    psx = made_up_disc(tmp, "psx", {"SYSTEM.CNF": b"BOOT = cdrom:\\SLUS_999.99;1\r\nTCB = 4\r\n", "SLUS_999.99": bytes(exe), "BIN/OTHER.BIN": other})
    dc = made_up_disc(tmp, "dc", {"1ST_READ.BIN": SH4, "DATA/OTHER.BIN": other}, dreamcast=True)
    d, g = RD.Disc(psx), RD.Disc(dc)
    b = d.boot()
    check("a PlayStation disc's code and files", (d.code(), sorted(f[0] for f in d.files())), ("SLUS-99999", ["BIN/OTHER.BIN", "SLUS_999.99", "SYSTEM.CNF"]))
    check("the program it boots", (b.name, b.addr, b.entry, b.gp, b.data[:60]), ("SLUS_999.99", 0x80010000, 0x80010000, 0, MIPS))
    check("a file in a folder", d.read("bin/other.bin"), other)
    b = g.boot()
    check("a Dreamcast disc's code, and what it boots", (g.code(), b.name, b.addr, b.data), ("MK-99999", "1ST_READ.BIN", 0x8C010000, SH4))
    check("a file past the first sector", g.read("DATA/OTHER.BIN")[2040:2060], other[2040:2060])

    check("what counts as Ghidra failing", trouble("ERROR Pcode error at 80059cb0: Program does not contain referenced instruction: 80059cb4 (SleighInstructionPrototype)\n"
                                                   "INFO  REPORT: Import succeeded (HeadlessAnalyzer)\nERROR REPORT: Import failed for file: /x (HeadlessAnalyzer)\n"
                                                   "ERROR REPORT SCRIPT ERROR:  RamkitAsk.java : boom (HeadlessAnalyzer)\n"),
          ["ERROR REPORT: Import failed for file: /x (HeadlessAnalyzer)", "ERROR REPORT SCRIPT ERROR:  RamkitAsk.java : boom (HeadlessAnalyzer)"])
    ramkit_psyq.checks(check)
    check("lists of names as people publish them", read_public("start = 0x8C010000; // type:func\n# a note\n8C010020 add_one\ncounter 0x8c020100\nnot a line\n"),
          [(0x8C010000, "f", "start"), (0x8C010020, "?", "add_one"), (0x8C020100, "?", "counter")])
    labels = K.Labels("", tmp).read("80020100 4 counter  goes up\n    written, and the screen followed\n80010020 0 add_one\n    from a map, not proven yet\n"
                                    "80180000 0 stage_start\n    in ST/ONE.BIN\n")
    public = [(0x80010000, "f", "start"), (0x80010020, "f", "theirs"), (0x80020200, "?", "table")]
    check("names: ours proven, ours not, the list's", all_names(labels, public, ["SLUS_999.99"]),
          [(0x80020100, 4, 0, "counter"), (0x80010020, 0, 0, "add_one?"), (0x80010000, 0, 0, "start?"), (0x80020200, -1, 0, "table?")])
    check("a name of a part that isn't loaded", [n[3] for n in all_names(labels, [], ["ST/ONE.BIN"])], ["counter", "add_one?", "stage_start"])
    ram = bytearray(0x200000)
    ram[0x10000:0x10000 + len(MIPS)] = MIPS
    ram[0x80000:0x80000 + len(other)] = other
    ram[0x80010] ^= 0xFF
    path = os.path.join(tmp, "there.ram")
    open(path, "wb").write(ram)
    check("the disc's files in a snapshot", files_there(d, K.Snap(path))[0], [(0x80010000, "SLUS_999.99", 0x800, 0x800), (0x80080000, "BIN/OTHER.BIN", len(other) - 1, len(other))])
    # a picture of few colours, mostly one of them: still found
    picture = bytes(random.Random(5).choices((0x11, 0x1E, 0xE1, 0xEE), weights=(12, 1, 1, 1), k=4096))
    ram[0x1E0000:0x1E0000 + 4096] = picture
    open(path, "wb").write(ram)
    check("a file whose bytes are much alike", find_in(K.Snap(path), bytes(picture))[:1], [(0x1E0000, 4096)])

    if not installed() or os.environ.get("RAMKIT_NO_GHIDRA"):
        return "Ghidra %s: its part left out" % ("isn't here" if not installed() else "not asked (RAMKIT_NO_GHIDRA)")
    ROOT = os.path.join(tmp, "ghidra")

    def one(disc_path, base):
        game = K.Game(disc_path)
        disc = RD.Disc(disc_path)
        pieces, entry, gp = pieces_for(K, game, disc, [], None)
        read_in(K, game, disc.code(), "disc", pieces, entry, gp, [])
        names = K.Labels("", tmp).read("%08X 4 counter  goes up\n    written, and the screen followed\n%08X 0 add_one\n    from a map, not proven yet\n" % (base + 0x10100, base + 0x20))
        asks = ["uses %08X 4" % (base + 0x10100), "callers %08X" % (base + 0x20), "code %08X c" % (base + 0x24), "code %08X asm" % (base + 0x20)]
        return [ask(K, game, asks, "disc", disc.code(), names)[q] for q in asks]

    with concurrent.futures.ThreadPoolExecutor(2) as pool:
        both = list(pool.map(lambda x: one(*x), ((psx, 0x80010000), (dc, 0x8C010000))))
    for console, base, (uses, callers, c, asm) in zip(("PlayStation", "Dreamcast"), (0x80010000, 0x8C010000), both):
        f = [l.split("\t") for l in uses]
        check("Ghidra, %s: who uses the counter" % console, sorted((x[0], x[2]) for x in f if x[0] in ("reads", "writes")), [("reads", "add_one?"), ("writes", "add_one?")])
        f = [l.split("\t") for l in callers if "\t" in l]
        check("Ghidra, %s: who calls the routine" % console, [(x[0], x[1]) for x in f if x[0] == "call"], [("call", "%08X" % (base + (8 if console == "PlayStation" else 4)))])
        text = "\n".join(c)
        check("Ghidra, %s: the routine as C, with our names" % console, ("add_one?" in text, "counter = counter + 1" in text, "counter?" in text), (True, True, False))
        check("Ghidra, %s: its instructions" % console, (asm[0].split()[1], sum(l.startswith((" ", ">")) and len(l) > 9 and l[9] == " " for l in asm) >= 5), ("add_one?", True))
    ROOT = None
    return None
