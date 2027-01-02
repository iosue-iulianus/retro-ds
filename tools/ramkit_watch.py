"""The mapping kit's `who` on a disc's console (#226), as tools/ramkit.py
calls it: which code wrote or read an address, when, with what values and who
called, and which of the disc's files that code came from. K is ramkit.py
itself; the lines are tools/harness_watch_disc.c's, from a core built to tell
(scripts/build-cores.sh watch swanstation, or flycast)."""
import collections
import concurrent.futures
import contextlib
import io
import mmap
import os
import random
import re
import tempfile

import numpy as np

import ramkit_disc as RD
import ramkit_ghidra as G

# (who moves memory without the processor)
CHANNELS = {"psx": ["the video decoder", "the video decoder", "the graphics chip", "the disc drive", "the sound chip", "the expansion port", "a cleared drawing list"],
            "dreamcast": ["the disc drive", "the sound chip", "the graphics chip", "the controllers and VMUs"]}
CALL = {"psx": 8, "dreamcast": 4}   # (a return address is this far past its call: the call, and the instruction after it)

Hit = collections.namedtuple("Hit", "frame what who pc address size old new channel source callers code")


def read_watch(path):
    """the watch's lines, each with the code round its instruction as it was then: (address, bytes) or None"""
    out, code = [], {}
    for line in open(path):
        w = line.split()
        if line[0] == "#":
            continue
        if w[0] == "code":
            code[int(w[1], 16)] = (int(w[2], 16), bytes.fromhex(w[3]))
            continue
        pc = int(w[3], 16)
        value = [None if v == "-" else int(v, 16) for v in w[6:8]]
        out.append(Hit(int(w[0]), w[1], w[2], pc, int(w[4], 16), int(w[5]), *value, int(w[8]), int(w[9], 16),
                       tuple(int(v, 16) for v in w[10].split(",")) if w[10] != "-" else (), code.get(pc) if w[2] != "u" else None))
    return out


# ---- an instruction that reads or writes, as written ----

REGS = "zero at v0 v1 a0 a1 a2 a3 t0 t1 t2 t3 t4 t5 t6 t7 s0 s1 s2 s3 s4 s5 s6 s7 t8 t9 k0 k1 gp sp s8 ra".split()
MOVES = {0x20: "lb", 0x21: "lh", 0x22: "lwl", 0x23: "lw", 0x24: "lbu", 0x25: "lhu", 0x26: "lwr", 0x28: "sb", 0x29: "sh", 0x2A: "swl", 0x2B: "sw", 0x2E: "swr", 0x32: "lwc2", 0x3A: "swc2"}


def at_pc(hit, n):
    """the n bytes at a hit's instruction, as a number"""
    if not hit.code:
        return None
    i = hit.pc - hit.code[0]
    return int.from_bytes(hit.code[1][i:i + n], "little") if 0 <= i <= len(hit.code[1]) - n else None


def mips_text(w):
    name = MOVES.get(w >> 26) if w is not None else None
    if not name:
        return ""
    far = (w & 0xFFFF) - ((w & 0x8000) << 1)
    reg = "$%d" % (w >> 16 & 31) if name.endswith("c2") else REGS[w >> 16 & 31]
    return "%s %s,%s0x%x(%s)" % (name, reg, "-" if far < 0 else "", abs(far), REGS[w >> 21 & 31])


# the Dreamcast's (two bytes each): the pattern (n, m registers, d a number), and how it's written; x a number times its size
SH4 = [("0n83", "pref @%(n)s"), ("0nC3", "movca.l r0,@%(n)s"), ("4n1B", "tas.b @%(n)s"),
       ("80nd", "mov.b r0,@(%(d1)s,%(n)s)"), ("81nd", "mov.w r0,@(%(d2)s,%(n)s)"), ("84nd", "mov.b @(%(d1)s,%(n)s),r0"), ("85nd", "mov.w @(%(d2)s,%(n)s),r0"),
       ("1nmd", "mov.l %(m)s,@(%(d4)s,%(n)s)"), ("5nmd", "mov.l @(%(d4)s,%(m)s),%(n)s"),
       ("FnmA", "fmov.s f%(m)s,@%(n)s"), ("FnmB", "fmov.s f%(m)s,@-%(n)s"), ("Fnm7", "fmov.s f%(m)s,@(r0,%(n)s)"),
       ("Fnm8", "fmov.s @%(m)s,f%(n)s"), ("Fnm9", "fmov.s @%(m)s+,f%(n)s"), ("Fnm6", "fmov.s @(r0,%(m)s),f%(n)s"),
       ("0nmF", "mac.l @%(m)s+,@%(n)s+"), ("4nmF", "mac.w @%(m)s+,@%(n)s+")]
for _k, _z in enumerate("bwl"):
    SH4 += [("2nm%d" % _k, "mov.%s %%(m)s,@%%(n)s" % _z), ("2nm%d" % (4 + _k), "mov.%s %%(m)s,@-%%(n)s" % _z), ("0nm%d" % (4 + _k), "mov.%s %%(m)s,@(r0,%%(n)s)" % _z),
            ("6nm%d" % _k, "mov.%s @%%(m)s,%%(n)s" % _z), ("6nm%d" % (4 + _k), "mov.%s @%%(m)s+,%%(n)s" % _z), ("0nm%X" % (12 + _k), "mov.%s @(r0,%%(m)s),%%(n)s" % _z),
            ("C%ddd" % _k, "mov.%s r0,@(%%(x%d)s,gbr)" % (_z, 1 << _k)), ("C%ddd" % (4 + _k), "mov.%s @(%%(x%d)s,gbr),r0" % (_z, 1 << _k))]


def sh4_text(w):
    if w is None:
        return ""
    word = "%04X" % w
    for pattern, form in SH4:
        if all(p == c or p.islower() for p, c in zip(pattern, word)):
            at = {p: int(c, 16) for p, c in zip(pattern, word) if p.islower()}
            far = int("".join(c for p, c in zip(pattern, word) if p == "d") or "0", 16)
            return form % dict({k: "r%d" % v for k, v in at.items() if k in "nm"}, **{"%s%d" % (k, z): "0x%x" % (far * z) for k in "dx" for z in (1, 2, 4)})
    # (the special registers' own: kept on the stack and taken back)
    if w >> 12 == 4 and w & 15 in (2, 3, 6, 7):
        name = {2: ["mach", "macl", "pr", "", "", "fpul", "fpscr"], 3: ["sr", "gbr", "vbr", "ssr", "spc"]}[w & 3]
        name = name[w >> 4 & 15] if w >> 4 & 15 < len(name) else ""
        op = {2: "sts.l", 3: "stc.l", 6: "lds.l", 7: "ldc.l"}[w & 15]
        return "%s %s,@-r%d" % (op, name or "a register", w >> 8 & 15) if w & 4 == 0 else "%s @r%d+,%s" % (op, w >> 8 & 15, name or "a register")
    return ""


def text_of(system, hit):
    return mips_text(at_pc(hit, 4)) if system == "psx" else sh4_text(at_pc(hit, 2))


# ---- which of the disc's files an instruction came from ----

class Parts:
    """Programs on a disc are loaded over each other, so an address says little without the file that was there.
    Each piece of code the watch kept is looked for on the disc"""

    def __init__(self, disc):
        self.disc, self.boot, self.done = disc, disc.boot(), {}

    def of(self, pc, at, piece):
        """["DRA.BIN"]: the file the instruction at pc is from, by the bytes round it (the first of them at `at`); more
        than one where they're alike as far as was kept; [] packed on the disc, or made in memory. In a file of more
        than 4 MB, which is many files in one, how far into it"""
        if (pc, piece) not in self.done:
            i, j = pc - self.boot.addr, pc - at
            mine = 0 <= i and self.boot.data[i:i + 32] == piece[j:j + 32]
            self.done[pc, piece] = [self.boot.name] if mine else self._search(piece, j)
        return self.done[pc, piece]

    def _search(self, piece, j):
        """looked for by 24 of the 128 bytes nearest the instruction (j bytes into the piece), twice: a sector's edge in
        the middle of them hides a file from one try. Of those found, the ones with the most of the piece the same:
        files share routines, and differ further on"""
        found, files, tries = {}, self.disc.files(), 0
        for k in range(max(j - 64, 0), min(j + 64, len(piece)) - 24, 24):
            probe = piece[k:k + 24]
            if len(set(probe)) < 8 or tries == 2:
                continue
            tries += 1
            for t in self.disc.tracks:
                with open(t.path, "rb") as f, mmap.mmap(f.fileno(), 0, access=mmap.ACCESS_READ) as m:
                    p, n = m.find(probe, t.offset), 0
                    while p >= 0 and n < 256:
                        sector, into = divmod(p - t.offset, t.sector)
                        lba, into, n = t.start + sector, into - t.skip, n + 1
                        for name, first, size in files:
                            if 0 <= into < 2048 and first <= lba < first + (size + 2047) // 2048:
                                found[name, (lba - first) * 2048 + into - k + j] = (first, size)
                        p = m.find(probe, p + 1)
        same = {}
        for (name, where), (first, size) in found.items():
            a, z = max(where - j, 0), min(where - j + len(piece), size)
            there = np.frombuffer(self.disc.sector(first + a // 2048, (z - 1) // 2048 - a // 2048 + 1), np.uint8)[a % 2048:][:z - a]
            like = there == np.frombuffer(piece, np.uint8)[a - where + j:][:z - a]
            near = like[max(where - 32 - a, 0):where + 32 - a]
            if near.all():
                same[name, where] = int(like.sum())
        best = [(name, where) for (name, where), n in same.items() if n == max(same.values())]
        big = {name for name, _, size in files if size > 4 << 20}
        return sorted(set("%s+%X" % x if x[0] in big else x[0] for x in best))


# ---- the answer ----

def name_at(names, a):
    for start, size, count, name in names:
        if start <= a < start + max(size, 1) * max(count, 1):
            return name + ("+%X" % (a - start) if a > start else "")
    return ""


def show_who(K, system, names, parts, where, hits, frames, every=False, most=60):
    """an instruction at a time, as the Super Nintendo's: how often, when, the values, who called; and the file it's in"""
    for a, n in where:
        if not any(h.address < a + n and a < h.address + h.size for h in hits):
            name = name_at(names, a)
            print("%08X%s  nothing did, in %s frames, each of them watched" % (a, " " + name if name else "", frames))
    by, lines = {}, []
    for h in hits:
        by.setdefault((h.size, h.what, h.who, h.pc if h.who != "d" else h.channel, h.code if h.who in "cs" else None), []).append(h)
    groups = []   # (an instruction that goes through a list is one answer, one that writes a few places is one for each)
    for got in by.values():
        places = sorted({h.address for h in got})
        groups += [got] if len(places) > 4 else [[h for h in got if h.address == a] for a in places]
    for got in sorted(groups, key=lambda g: (min(h.address for h in g), g[0].frame)):
        h = got[0]
        places = sorted({g.address for g in got})
        h = h._replace(address=places[0])
        name = name_at(names, h.address) + (" and %d more places, to %08X" % (len(places) - 1, places[-1]) if len(places) > 1 else "")
        if h.who in "cs":
            where = parts.of(h.pc, *h.code) if h.code else []
            who = "%08X  %s%s  (%s)" % (h.pc, text_of(system, h), ", through a store queue" if h.who == "s" else "", (" or ".join(where[:3]) + (" and %d more alike" % (len(where) - 3) if len(where) > 3 else "")) if where else
                                      "packed on the disc, or made in memory" if h.code else "the console's own program")
        elif h.who == "d":
            far = CHANNELS[system]
            who = "DMA, from %s" % (far[h.channel] if h.channel < len(far) else "channel %d" % h.channel)
        else:
            who = "something the core doesn't tell of: not by nobody, but it isn't known by what"
        print("%08X%s  %s %s" % (h.address, " " + name.strip() if name else "", "read by" if h.what == "r" else "written by", who))
        times = [g.frame for g in got]
        changed = [g for g in got if g.old != g.new]
        told = "    %d time%s, frame%s %s" % (len(got), "s" * (len(got) > 1), "s" * (len(set(times)) > 1), K.span(times))
        if h.old is None:
            told += ": %d bytes of it" % h.size
        elif h.what == "w":
            told += "; %d changed it" % len(changed) if len(changed) < len(got) else ""
            seen = K.collections_order((g.old, g.new) for g in changed)
            told += ": " + ", ".join("%X to %X" % v for v in seen[:8]) + (" and %d more" % (len(seen) - 8) if len(seen) > 8 else "") if seen else ""
        else:
            seen = K.collections_order(g.new for g in got)
            told += ": " + ", ".join("%X" % v for v in seen[:8]) + (" ..." if len(seen) > 8 else "")
        print(told)
        for chain in K.collections_order(g.callers for g in got if g.callers)[:3]:
            print("    called from " + " < ".join("%08X" % (ret - CALL[system]) for ret in chain[:6]))
        if every:
            lines += ["frame %d  %08X  %s to %s" % (g.frame, g.pc, *("-" if v is None else "%X" % v for v in (g.old, g.new))) for g in got]
    if lines:
        print("\n" + "\n".join(sorted(lines, key=lambda t: int(t.split()[1]))[:most]))


def same_play(K, game, out):
    """Two comparisons, every frame's memory, video memory and picture: the watched core with nothing asked of it against
    the normal one, and the watched core listening to all of memory against itself in the same mode with nobody
    listening. (That mode, the core's interpreter, isn't compared with the app's recompiler: the two aren't the same
    to the cycle, and work RAM differs in some frames while a disc loads. The Dreamcast's has only the second: its
    normal core runs on a thread of its own, and no two runs of that are the same.) [(what, frames, how many differ, the first)]"""
    base, mask, _ = K.SYSTEMS[game.system]
    play = ["sigs 900 -"] + ["sigs 6 START", "sigs 60 -"] * 8 + ["sigs 120 RIGHT", "sigs 60 RIGHT+B", "sigs 60 LEFT+A", "sigs 6 START", "sigs 60 -"]
    if game.system == "dreamcast":   # (its interpreter is some three times slower than the console, and slower still when all of it is told)
        play = ["sigs 200 -"] + ["sigs 6 START", "sigs 40 -"] * 3
    runs = {"quiet": (True, ["watch quiet"]), "listening": (True, ["watch %08X,%d=rw" % (base, mask + 1)])}
    if game.system == "psx":
        runs.update(normal=(False, []), unasked=(True, []))

    def one(name):
        watched, first = runs[name]
        return re.findall(r"^sig (\d+: .*)$", game.run(first + play, os.path.join(out, name), watched=watched), re.M)
    with concurrent.futures.ThreadPoolExecutor(len(runs)) as pool:
        got = dict(zip(runs, pool.map(one, runs)))
    told = []
    for what, a, b in (("built for the kit, as the normal core", "normal", "unasked"), ("listening, as itself in the same mode", "quiet", "listening")):
        if a not in got:
            continue
        bad = [n for n, (x, y) in enumerate(zip(got[a], got[b])) if x != y] + [0] * (len(got[a]) != len(got[b]))
        told.append((what, len(got[a]), len(bad), bad[0] if bad else None))
    return told


def parse_where(K, text, names, system):
    """as Ghidra's questions take it; an address without a length is as wide as its place allows (4, 2 or 1 bytes)"""
    addr, n = G.parse_where(K, text, names, system)
    if "," not in text and n == 1 and re.fullmatch(r"(0x)?[0-9A-Fa-f]+", text):
        n = 4 if addr % 4 == 0 else 2 if addr % 2 == 0 else 1
    return addr, n


def who(K, a, game, rest):
    if a.runs:
        raise K.KitError("--runs is the Super Nintendo's: a disc's core tells what was read and written, not what ran")
    try:
        disc = RD.Disc(game.rom)
        code = a.code or disc.code()
    except RD.DiscError as e:
        raise K.KitError(str(e))
    names = G.all_names(K.Labels(code), G.load_public(K, code))
    where = [parse_where(K, w, names, game.system) for w in rest[1:]]
    how = "rw" if a.reads else "w"
    lines = K.script_lines(a.before) + ["watch " + " ".join("%08X,%d=%s" % (*w, how) for w in where)] + K.script_lines(rest[0])
    with tempfile.TemporaryDirectory(prefix="ramkit-") as t:
        out = a.out or t
        log = game.run(lines, out, a.save, watched=True)
        hits = read_watch(os.path.join(out, "watch.txt"))
    print(re.sub(r"(?m)^(?!peek |until |watch).*\n?", "", log), end="")
    frames = re.search(r"^watch: (\d+) frames", log, re.M)
    if not frames or frames[1] == "0":
        raise K.KitError("no frame was watched: the script has to play some (wait 60)")
    show_who(K, game.system, names, Parts(disc), where, hits, frames[1], a.all, a.max)
    return 0


# ---- the self-test's part (tools/ramkit.py test) ----

# a start that makes its frame and goes round: it calls a routine that adds one to a counter at 80020100
OWN = [0x27BDFFE8, 0xAFBF0010, 0x0C004008, 0, 0x08004002, 0, 0, 0, 0x3C038002, 0x8C620100, 0, 0x24420001, 0xAC620100, 0x03E00008, 0, 0]


# the Dreamcast's: the start keeps pr and goes round: it calls a routine that adds one to a counter at 8C020100, and
# sends a store queue to 8C020200
OWN_SH4 = [0x2FE6, 0x4F22, 0xD306, 0x430B, 0x0009, 0xD406, 0xD506, 0xE60C, 0x2562, 0x2462, 0x0483, 0xE77F, 0x4710, 0x8BFD, 0xAFF2, 0x0009,
           0x0030, 0x8C01, 0x0200, 0xE002, 0x0038, 0xFF00, 0x000B, 0x0009,
           0xD103, 0x6012, 0x7001, 0x2102, 0x000B, 0x0009, 0x0009, 0x0009, 0x0100, 0x8C02]


def check_dreamcast(K, check, tmp):
    """what's left out, or "" """
    if not os.path.exists(os.path.join(K.REPO, "build", "host", "flycast-watch_libretro.so")):
        return "the watched Flycast isn't built (scripts/build-cores.sh watch flycast): its part left out"
    gdi = G.made_up_disc(tmp, "dcwatched", {"1ST_READ.BIN": b"".join(w.to_bytes(2, "little") for w in OWN_SH4).ljust(4096, b"\0")}, dreamcast=True)
    game = K.Game(gdi)
    game.run(["wait 5", "watch 8C020100,4=rw 8C020200,32 8C020300,4", "wait 1", "poke 8C020300 4 00000005", "wait 1"], os.path.join(tmp, "own5"), watched=True)
    hits = read_watch(os.path.join(tmp, "own5", "watch.txt"))
    check("the watched Flycast: who, what, who called (not one in a routine that never ends); not the script's own poke",
          {(h.what, h.who, h.pc, h.address, h.size, h.callers, sh4_text(at_pc(h, 2))) for h in hits},
          {("r", "c", 0x8C010032, 0x8C020100, 4, (0x8C01000A,), "mov.l @r1,r0"), ("w", "c", 0x8C010036, 0x8C020100, 4, (0x8C01000A,), "mov.l r0,@r1"),
           ("w", "s", 0x8C010014, 0x8C020200, 32, (), "pref @r4")})
    w = [h for h in hits if h.what == "w" and h.who == "c"]
    check("each value follows the last, on the Dreamcast", (len(w) > 1000, all(a.new == b.old and b.new == b.old + 1 for a, b in zip(w, w[1:]))), (True, True))
    return ""


def checks(K, check, tmp):
    return "; ".join(x for x in (check_playstation(K, check, tmp), check_dreamcast(K, check, tmp)) if x)


def check_playstation(K, check, tmp):
    """what's left out, or "" """
    code = b"".join(w.to_bytes(4, "little") for w in OWN)
    check("an instruction that writes, as written", (mips_text(0xAC62FF00), mips_text(0x8FBF0010), mips_text(0x24420001)), ("sw v0,-0x100(v1)", "lw ra,0x10(sp)", ""))
    check("and the Dreamcast's", [sh4_text(w) for w in (0x2102, 0x1F43, 0x5231, 0x8134, 0xC105, 0xF12B, 0x0483, 0x4F22, 0x4F26, 0x7001)],
          ["mov.l r0,@r1", "mov.l r4,@(0xc,r15)", "mov.l @(0x4,r3),r2", "mov.w r0,@(0x8,r3)", "mov.w r0,@(0xa,gbr)", "fmov.s fr2,@-r1", "pref @r4", "sts.l pr,@-r15", "lds.l @r15+,pr", ""])
    path = os.path.join(tmp, "watch.txt")
    near = bytes(64 - 0x30) + code + bytes(64)   # (64 bytes before the instruction at 80010030, and 64 from it on)
    open(path, "w").write("# a note\ncode 80010030 8000FFF0 %s\n3 w c 80010030 80020100 4 00000001 00000002 0 00000000 80010010\n"
                          "4 w d 80010000 80020100 4 00000002 000000FF 3 00000000 -\n5 w u 00000000 80020100 4 000000FF 00000007 0 00000000 -\n" % near[:128].hex())
    hits = read_watch(path)
    check("the watch's lines", [(h.frame, h.who, h.pc, h.old, h.new, h.channel, h.callers) for h in hits],
          [(3, "c", 0x80010030, 1, 2, 0, (0x80010010,)), (4, "d", 0x80010000, 2, 0xFF, 3, ()), (5, "u", 0, 0xFF, 7, 0, ())])
    check("the instruction of a line", mips_text(at_pc(hits[0], 4)), "sw v0,0x100(v1)")

    out = io.StringIO()
    one = hits[0]._replace(code=None)
    with contextlib.redirect_stdout(out):
        show_who(K, "psx", [(0x80020100, 4, 40, "items")], None, [(0x80020100, 160), (0x80030000, 4)], [one._replace(address=0x80020100 + 4 * i) for i in range(40)] + hits[1:2], "7")
    check("an instruction that goes through a list is one answer, and what nobody wrote is said", [l for l in out.getvalue().splitlines() if l[0] == "8"],
          ["80030000  nothing did, in 7 frames, each of them watched", "80020100 items and 39 more places, to 8002019C  written by 80010030    (the console's own program)",
           "80020100 items  written by DMA, from the disc drive"])

    # which file code is from: the program; a file, where a sector's edge cuts the bytes looked for; one of two that
    # share a routine and differ further on; two alike as far as was kept; none
    other = random.Random(4).randbytes(5000)
    exe = bytearray(0x800) + code.ljust(0x800, b"\0")
    exe[0:8] = b"PS-X EXE"
    for i, v in enumerate((0x80010000, 0, 0x80010000, 0x800)):
        exe[0x10 + 4 * i:0x14 + 4 * i] = v.to_bytes(4, "little")
    cue = G.made_up_disc(tmp, "watched", {"SYSTEM.CNF": b"BOOT = cdrom:\\SLUS_999.98;1\r\n", "SLUS_999.98": bytes(exe), "ST/ONE.BIN": other,
                                          "ST/TWO.BIN": other[:1200] + bytes(800), "ST/EDGE.BIN": other[4000:] + bytes(1048 - 12) + other[3000:3200]})
    parts = Parts(RD.Disc(cue))
    check("the file code is from", [parts.of(0x80010030, 0x80010000, code + bytes(64)), parts.of(0x80180000 + 1040, 0x80180000 + 40, other[40:2040]), parts.of(0x80180400, 0x80180200, other[0x200:0x480]),
                                    parts.of(0x80180000 + 3040, 0x80180000 + 3000, other[3000:3200]), parts.of(0x80180200, 0x80180100, random.Random(5).randbytes(512))],
          [["SLUS_999.98"], ["ST/ONE.BIN"], ["ST/ONE.BIN", "ST/TWO.BIN"], ["ST/EDGE.BIN", "ST/ONE.BIN"], []])

    if not os.path.exists(os.path.join(K.REPO, "build", "host", "swanstation-watch_libretro.so")) or not os.path.exists(K.HARNESS) or K.harness_old():
        return "the watched SwanStation isn't built (scripts/build-cores.sh watch swanstation): its part left out"
    if not any(f.lower().startswith("scph") for f in os.listdir(K.games.BESIDE)):
        return "no PlayStation BIOS beside the repository: the watched SwanStation's part left out"
    # (a disc of our own doesn't start, as on the console: the BIOS comes up, and its interrupt is sent to our code)
    game = K.Game(cue)
    start = ["wait 300"] + K.poke_lines(0x80010000, code) + K.poke_lines(0x80000080, (0x08004000).to_bytes(4, "little") + bytes(4)) + ["wait 2"]
    game.run(start + ["watch 80020100,4=rw 80020200,4", "wait 1", "poke 80020200 4 00000005", "wait 1"], os.path.join(tmp, "own3"), watched=True)
    hits = read_watch(os.path.join(tmp, "own3", "watch.txt"))
    check("the watched SwanStation: who, what, who called; not the script's own poke", {(h.what, h.pc, h.address, h.callers) for h in hits},
          {("r", 0x80010024, 0x80020100, (0x80010010,)), ("w", 0x80010030, 0x80020100, (0x80010010,))})
    w = [h for h in hits if h.what == "w"]
    check("each value follows the last", (len(w) > 1000, all(a.new == b.old and b.new == b.old + 1 for a, b in zip(w, w[1:]))), (True, True))
    out = os.path.join(tmp, "own4")
    try:
        game.run(start + ["watch 80020100,4", "watch fast", "wait 1", "wait 1"], out, watched=True)
        check("a core that tells nothing", "taken", "refused")
    except K.KitError as e:
        check("a core that tells nothing is a failure, not an answer", "fast mode, where it tells nothing: FAILED" in str(e), True)
    return ""
