"""The mapping kit's second step (#213): which code uses an address, and what
it does with it. For the Super Nintendo: its processor's instructions (the
65816), what a watched run of the game says of them, and the ROM read with
both. tools/ramkit.py has the commands, docs/MAPPING.md how to use them.

A watched run (tools/harness_watch.c, `scripts/build-cores.sh watch`) keeps
each instruction run, with the registers' sizes there, each byte it read and
wrote, each jump and each DMA. That is what makes the listing right: the
length of an instruction depends on the registers' sizes as it runs, which
the ROM alone doesn't say. What wasn't run is worked out from what was, and
marked `?`.
"""
import collections
import fcntl
import os
import re

import numpy as np

CODE = np.dtype([("pc", "<u4"), ("runs", "<u4"), ("first", "<u4"), ("offset", "<u4"), ("d", "<u2"), ("b", "u1"), ("seen", "u1"),
                 ("space", "u1"), ("op", "u1"), ("pad", "u1", 2)])
USE = np.dtype([("pc", "<u4"), ("at", "<u4"), ("count", "<u4"), ("first", "<u4"), ("last", "<u4"), ("what", "u1"), ("space", "u1"),
                ("data", "u1"), ("last_data", "u1")])
DMA = np.dtype([("pc", "<u4"), ("to", "<u4"), ("from", "<u4"), ("len", "<u4"), ("frame", "<u4"), ("space", "u1"), ("who", "u1"),
                ("fixed", "u1"), ("pad", "u1")])
READ, WRITE, RUN = 0, 1, 2
SPACES = ["bus", "rom", "sram", "wram", "vram", "cgram"]
A8, A16, X8, X16, MANY_D, MANY_B = 1, 2, 4, 8, 32, 64


# ---- the cartridge: which byte of the ROM an address is ----

class Cart:
    def __init__(self, path=None, data=None):
        d = open(path, "rb").read() if data is None else bytes(data)
        self.rom = d[512:] if len(d) % 1024 == 512 else d
        # (the header's place says how the ROM is laid out: its check sum and its opposite add up to FFFF)
        scores = {}
        for at, kind in ((0x7FC0, "lorom"), (0xFFC0, "hirom"), (0x40FFC0, "exhirom")):
            h = self.rom[at:at + 0x40]
            if len(h) == 0x40:
                sums = (h[0x1C] | h[0x1D] << 8) + (h[0x1E] | h[0x1F] << 8) == 0xFFFF
                scores[kind] = 4 * sums + (h[0x15] & 0x0F == {"lorom": 0, "hirom": 1, "exhirom": 5}[kind]) + (h[0x3D] >= 0x80)
        self.kind = max(scores, key=scores.get) if scores else "lorom"
        h = self.rom[{"lorom": 0x7FC0, "hirom": 0xFFC0, "exhirom": 0x40FFC0}[self.kind]:][:0x40]
        self.superfx = self.kind == "lorom" and len(h) == 0x40 and h[0x16] in (0x13, 0x14, 0x15, 0x1A)
        self.vectors = {h[i] | h[i + 1] << 8 for i in (0x24, 0x26, 0x28, 0x2A, 0x2E, 0x34, 0x38, 0x3A, 0x3C, 0x3E)} if len(h) == 0x40 else set()

    def offset(self, a):
        """the byte of the ROM an address is, or None"""
        bank, low = a >> 16 & 0xFF, a & 0xFFFF
        if bank in (0x7E, 0x7F):
            return None
        if self.superfx and 0x40 <= bank & 0x7F < 0x60:
            at = (bank & 0x1F) << 16 | low
        elif self.kind == "lorom":
            if low < 0x8000:
                return None
            at = (bank & 0x7F) << 15 | low & 0x7FFF
        else:
            if low < 0x8000 and bank & 0x40 == 0:
                return None
            at = (bank & 0x3F) << 16 | low
            if self.kind == "exhirom" and bank < 0x80:
                at |= 0x400000
        return self.mirror(at)

    def mirror(self, at):
        n = len(self.rom)
        if not n:
            return None
        if at >= n:   # (a ROM smaller than its place is seen again and again; one that isn't a power of two, its last part)
            whole = 1 << (n.bit_length() - 1)
            at = at % n if whole == n else whole + (at - whole) % (n - whole) if at & whole or at >= 2 * whole else at
        return at if at < n else None

    def address(self, off, like=0x80):
        """the address of a byte of the ROM, in the banks (80 and up, or 00) the code uses"""
        if self.kind == "lorom":
            return (off >> 15 | like & 0x80) << 16 | off & 0x7FFF | 0x8000
        return ((off >> 16 & 0x3F) | 0xC0) << 16 | off & 0xFFFF

    def byte(self, a):
        at = self.offset(a)
        return self.rom[at] if at is not None else None

    def bytes(self, a, n):
        """n bytes from an address, wrapping in its bank as the processor does; None off the ROM"""
        out = [self.byte(a & 0xFF0000 | a + i & 0xFFFF) for i in range(n)]
        return None if None in out else bytes(out)


def home(a):
    """work RAM's first 8 KB seen in a bank, as its own address in 7E"""
    return 0x7E0000 | a & 0x1FFF if a & 0x40E000 == 0 else a


# ---- the instructions ----

# a row of sixteen each: the name, and how it says what it works on
_OPS = """
brk.s ora.dxi cop.s ora.r tsb.d ora.d asl.d ora.dil php ora.m asl.a phd tsb.w ora.w asl.w ora.l
bpl.b ora.diy ora.di ora.riy trb.d ora.dx asl.dx ora.dily clc ora.wy inc.a tcs trb.w ora.wx asl.wx ora.lx
jsr.w and.dxi jsl.l and.r bit.d and.d rol.d and.dil plp and.m rol.a pld bit.w and.w rol.w and.l
bmi.b and.diy and.di and.riy bit.dx and.dx rol.dx and.dily sec and.wy dec.a tsc bit.wx and.wx rol.wx and.lx
rti eor.dxi wdm.s eor.r mvp.v eor.d lsr.d eor.dil pha eor.m lsr.a phk jmp.w eor.w lsr.w eor.l
bvc.b eor.diy eor.di eor.riy mvn.v eor.dx lsr.dx eor.dily cli eor.wy phy tcd jml.l eor.wx lsr.wx eor.lx
rts adc.dxi per.bl adc.r stz.d adc.d ror.d adc.dil pla adc.m ror.a rtl jmp.wi adc.w ror.w adc.l
bvs.b adc.diy adc.di adc.riy stz.dx adc.dx ror.dx adc.dily sei adc.wy ply tdc jmp.wxi adc.wx ror.wx adc.lx
bra.b sta.dxi brl.bl sta.r sty.d sta.d stx.d sta.dil dey bit.m txa phb sty.w sta.w stx.w sta.l
bcc.b sta.diy sta.di sta.riy sty.dx sta.dx stx.dy sta.dily tya sta.wy txs txy stz.w sta.wx stz.wx sta.lx
ldy.x lda.dxi ldx.x lda.r ldy.d lda.d ldx.d lda.dil tay lda.m tax plb ldy.w lda.w ldx.w lda.l
bcs.b lda.diy lda.di lda.riy ldy.dx lda.dx ldx.dy lda.dily clv lda.wy tsx tyx ldy.wx lda.wx ldx.wy lda.lx
cpy.x cmp.dxi rep.s cmp.r cpy.d cmp.d dec.d cmp.dil iny cmp.m dex wai cpy.w cmp.w dec.w cmp.l
bne.b cmp.diy cmp.di cmp.riy pei.di cmp.dx dec.dx cmp.dily cld cmp.wy phx stp jml.wil cmp.wx dec.wx cmp.lx
cpx.x sbc.dxi sep.s sbc.r cpx.d sbc.d inc.d sbc.dil inx sbc.m nop xba cpx.w sbc.w inc.w sbc.l
beq.b sbc.diy sbc.di sbc.riy pea.wv sbc.dx inc.dx sbc.dily sed sbc.wy plx xce jsr.wxi sbc.wx inc.wx sbc.lx
"""
OPS = [tuple(o.split(".")) if "." in o else (o, "") for o in _OPS.split()]
# how it's written, and its length but for the opcode (m, x: by the size of A, of X and Y)
MODES = {"": ("", 0), "a": ("a", 0), "s": ("#$%02X", 1), "m": ("#$%s", "m"), "x": ("#$%s", "x"), "d": ("%s", 1), "dx": ("%s,x", 1), "dy": ("%s,y", 1),
         "di": ("(%s)", 1), "dxi": ("(%s,x)", 1), "diy": ("(%s),y", 1), "dil": ("[%s]", 1), "dily": ("[%s],y", 1), "r": ("$%02X,s", 1), "riy": ("($%02X,s),y", 1),
         "w": ("%s", 2), "wx": ("%s,x", 2), "wy": ("%s,y", 2), "l": ("%s", 3), "lx": ("%s,x", 3), "wi": ("(%s)", 2), "wxi": ("(%s,x)", 2), "wil": ("[%s]", 2),
         "wv": ("#$%04X", 2), "b": ("%s", 1), "bl": ("%s", 2), "v": ("$%02X,$%02X", 2)}
CALLS, JUMPS, ENDS = ("jsr", "jsl"), ("jmp", "jml", "bra", "brl"), ("rts", "rtl", "rti", "stp", "brk")


class Ins:
    __slots__ = ("pc", "raw", "name", "mode", "value", "m", "x")

    def __init__(self, pc, raw, name, mode, value, m, x):
        self.pc, self.raw, self.name, self.mode, self.value, self.m, self.x = pc, raw, name, mode, value, m, x

    def next(self):
        return self.pc & 0xFF0000 | self.pc + len(self.raw) & 0xFFFF

    def target(self):
        """where a branch, a jump or a call written in it goes, or None"""
        if self.mode in ("b", "bl") and self.name != "per":
            bits = 8 if self.mode == "b" else 16
            return self.pc & 0xFF0000 | self.next() + self.value - (self.value >> bits - 1 << bits) & 0xFFFF
        if self.name in ("jsr", "jmp") and self.mode == "w":
            return self.pc & 0xFF0000 | self.value
        if self.name in ("jsl", "jml") and self.mode == "l":
            return self.value
        return None


def decode(get, pc, m, x):
    """the instruction at pc, with A (m) and X, Y (x) 8 bits or not; get(address, n) its bytes or None"""
    op = get(pc, 1)
    if op is None:
        return None
    name, mode = OPS[op[0]]
    n = MODES[mode][1]
    n = (1 if m else 2) if n == "m" else (1 if x else 2) if n == "x" else n
    raw = get(pc, 1 + n)
    return Ins(pc, raw, name, mode, int.from_bytes(raw[1:], "little"), m, x) if raw is not None else None


# ---- what the watched runs said ----

def join(old, new, keys, adds):
    """rows with the same keys made one: counts added, `first` the least"""
    both = np.concatenate([old, new])
    if not len(both):
        return both
    order = np.argsort(both[keys], order=keys, kind="stable")
    both = both[order]
    k = both[keys]
    start = np.concatenate([[True], k[1:] != k[:-1]])
    at = np.nonzero(start)[0]
    out = both[at].copy()
    for a in adds:
        out[a] = np.minimum(np.add.reduceat(both[a].astype(np.uint64), at), 0xFFFFFFFF)
    if "seen" in both.dtype.names:
        g = np.cumsum(start) - 1
        out["seen"] = np.bitwise_or.reduceat(both["seen"], at) | \
            np.where(np.bitwise_or.reduceat((both["d"] != out["d"][g]).astype(np.uint8), at), MANY_D, 0).astype(np.uint8) | \
            np.where(np.bitwise_or.reduceat((both["b"] != out["b"][g]).astype(np.uint8), at), MANY_B, 0).astype(np.uint8)
    return out


class Trace:
    def __init__(self, code=None, uses=None, dmas=None):
        self.code = np.zeros(0, CODE) if code is None else code
        self.uses = np.zeros(0, USE) if uses is None else uses
        self.dmas = np.zeros(0, DMA) if dmas is None else dmas
        self.index()

    def index(self):
        self.at = {int(p): i for i, p in enumerate(self.code["pc"])}

    @classmethod
    def read(cls, path):
        b = open(path, "rb").read()
        magic, *n = np.frombuffer(b, "<u4", 4).tolist()
        if magic != 0x31525452:
            raise ValueError("%s isn't a trace" % path)
        parts, p = [], 16
        for kind, k in zip((CODE, USE, DMA), n):
            parts.append(np.frombuffer(b, kind, k, p))
            p += k * kind.itemsize
        return cls(*parts)

    def add(self, other):
        self.code = join(self.code, other.code, ["pc"], ["runs"])
        self.uses = join(self.uses, other.uses, ["pc", "at", "what", "space"], ["count"])
        d = np.concatenate([self.dmas, other.dmas])
        d["frame"] = 0   # (which frame of which run says nothing here)
        d["pad"] = 0
        self.dmas = np.unique(d)
        self.index()
        return self

    # everything the watched runs of a game have said, kept in one file beside the snapshots
    @classmethod
    def load(cls, path):
        if not os.path.exists(path):
            return cls()
        with np.load(path) as z:
            return cls(z["code"], z["uses"], z["dmas"])

    def keep(self, path):
        """added to what's there already (two runs may end at once)"""
        os.makedirs(os.path.dirname(path), exist_ok=True)
        with open(path + ".lock", "w") as lock:
            fcntl.flock(lock, fcntl.LOCK_EX)
            whole = Trace.load(path).add(self)
            with open(path + ".new", "wb") as f:
                np.savez(f, code=whole.code, uses=whole.uses, dmas=whole.dmas)
            os.replace(path + ".new", path)
        return whole

    def flags(self, pc):
        """(A 8 bits, X 8 bits) as they were there, None where both or not run"""
        i = self.at.get(pc)
        if i is None:
            return None, None
        s = int(self.code["seen"][i])
        return tuple(None if s & a and s & b else bool(s & a) for a, b in ((A8, A16), (X8, X16)))

    def of(self, pcs, what=None, space=None):
        """the uses by these instructions"""
        ok = np.isin(self.uses["pc"], np.fromiter(pcs, np.uint32))
        if what is not None:
            ok &= self.uses["what"] == what
        if space is not None:
            ok &= self.uses["space"] == space
        return self.uses[ok]

    def users(self, space, at, n=1):
        u = self.uses
        return u[(u["what"] != RUN) & (u["space"] == space) & (u["at"] >= at) & (u["at"] < at + n)]


# ---- reading the ROM with it ----

class Reader:
    def __init__(self, cart, trace, labels=None):
        self.cart, self.trace = cart, trace
        self.names = {}
        self.arrays = []
        for x in labels.all if labels else []:
            if not x.sram:
                self.names[x.addr] = x.name
                self.arrays.append((x.addr, max(1, x.size), x.name))
        j = trace.uses[(trace.uses["what"] == RUN) & (trace.uses["space"] == 0)]
        vectors = np.fromiter(cart.vectors or [0xFFFFFFFF], np.uint32)
        self.jumps = j[~np.isin(j["at"], vectors)]   # (an interrupt that came as a jump ended)
        self.entries = set(int(a) for a in self.jumps["at"][np.isin(self.jumps["data"], (0x20, 0x22, 0xFC, 0x6C, 0x7C, 0xDC))])

    def name(self, a):
        """an address's name, or the name and how far into it"""
        a = home(a)
        for start, size, name in self.arrays:
            if start <= a < start + size:
                return name + ("+%X" % (a - start) if a > start else "")
        off = self.cart.offset(a) if self.names else None
        if off is not None:
            for start, name in self.names.items():
                if self.cart.offset(start) == off:
                    return name
        return ""

    def ins(self, pc, m=True, x=True):
        """the instruction at pc: the registers' sizes as seen there, else as given"""
        sm, sx = self.trace.flags(pc)
        return decode(self.cart.bytes, pc, m if sm is None else sm, x if sx is None else sx)

    def routine(self, entry, m=True, x=True, most=2000):
        """{pc: Ins} from an entry to its ends: branches followed, and jumps to nearby; not calls"""
        out, todo = {}, [(entry, m, x)]
        while todo and len(out) < most:
            pc, m, x = todo.pop()
            while pc not in out and len(out) < most:
                i = self.ins(pc, m, x)
                if i is None:
                    break
                out[pc] = i
                m, x = i.m, i.x
                if i.name in ("sep", "rep"):
                    m, x = (i.name == "sep" if i.value & 0x20 else m), (i.name == "sep" if i.value & 0x10 else x)
                t = i.target()
                if i.name in ENDS or (i.name in ("jmp", "jml") and t is None):
                    break
                if t is not None and i.name not in CALLS:
                    near = i.name not in ("jmp", "jml") or (min(out) - 0x200 <= t <= max(out) + 0x200 and (t not in self.entries or t in out))
                    if near:
                        todo.append((t, m, x))
                    if i.name in JUMPS:
                        break
                pc = i.next()
        return out

    def entry_of(self, pc):
        """where the routine an instruction is in begins: the nearest place called or jumped to that leads to it"""
        for e in sorted((e for e in self.entries if e >> 16 == pc >> 16 and pc - 0x1000 <= e <= pc), reverse=True)[:60]:
            if pc in self.routine(e):
                return e
        return None

    def where(self, i):
        """the address an instruction works on or works from (before X and Y are added), or None"""
        k = self.trace.at.get(i.pc)
        c = self.trace.code[k] if k is not None else None
        if i.mode in ("d", "dx", "dy", "di", "dxi", "diy", "dil", "dily"):
            return home((int(c["d"]) if c is not None and not c["seen"] & MANY_D else 0) + i.value & 0xFFFF)
        if i.mode in ("w", "wx", "wy") and i.name not in ("jsr", "jmp"):
            if i.value < 0x2000 and not (c is not None and int(c["b"]) & 0x7F in range(0x40, 0x7E)):
                return 0x7E0000 | i.value if c is None or int(c["b"]) != 0x7F else 0x7F0000 | i.value
            return home(int(c["b"]) << 16 | i.value) if c is not None and not c["seen"] & MANY_B else None
        if i.mode in ("l", "lx") and i.name not in ("jsl", "jml"):
            return home(i.value)
        if i.mode in ("wi", "wil"):
            return home(i.value)
        if i.mode == "wxi":
            return i.pc & 0xFF0000 | i.value
        return None

    def text(self, i):
        """an instruction as written, with names for numbers"""
        form = MODES[i.mode][0]
        t = i.target()
        if t is not None:
            return "%s %s" % (i.name, self.name(t) or "$%06X" % t)
        if i.mode == "v":
            return "%s $%02X,$%02X" % (i.name, i.value >> 8, i.value & 0xFF)
        if i.mode in ("m", "x"):
            return "%s %s" % (i.name, form % ("%0*X" % (2 * (len(i.raw) - 1), i.value)))
        if i.mode in ("s", "r", "riy", "wv"):
            return "%s %s" % (i.name, form % i.value)
        if i.mode in ("", "a"):
            return i.name + (" a" if i.mode else "")
        if i.name == "per":
            return "per $%04X" % (i.next() + i.value & 0xFFFF)
        a = self.where(i)
        return "%s %s" % (i.name, form % ((self.name(a) if a is not None else "") or "$%0*X" % (2 * (len(i.raw) - 1), i.value)))

    def places(self, u):
        """the bytes some uses touched, as ranges of addresses with names: "7E0D47-7E0D5B object_kind+2" """
        out = []
        for space in sorted(set(u["space"].tolist())):
            at = np.unique(u["at"][u["space"] == space])
            cut = np.nonzero(np.diff(at) > 8)[0]
            for a, b in zip(np.concatenate([[0], cut + 1]), np.concatenate([cut, [len(at) - 1]])):
                a, b = int(at[a]), int(at[b])
                fix = {3: lambda v: "%06X" % (0x7E0000 + v), 1: lambda v: "%06X" % self.cart.address(v), 0: lambda v: "%06X" % v}.get(space, lambda v: "%s+%04X" % (SPACES[space], v))
                name = self.name(0x7E0000 + a) if space == 3 else self.name(self.cart.address(a)) if space == 1 else ""
                out.append(fix(a) + ("-" + fix(b) if b > a else "") + (" " + name if name else ""))
        return out

    def listing(self, code, mark=()):
        """lines for {pc: Ins}: address, bytes, the instruction, then what the runs say of it"""
        out, last = [], None
        targets = {i.target() for i in code.values() if i.name not in CALLS} - {None}
        for pc in sorted(code):
            i = code[pc]
            if last is not None and pc != last:
                out.append("  ...")
            last = i.next()
            k = self.trace.at.get(pc)
            note = []
            if k is None:
                note.append("?")
            else:
                note.append("x%d" % self.trace.code["runs"][k])
                if i.mode in ("dx", "dy", "di", "dxi", "diy", "dil", "dily", "wx", "wy", "lx", "riy", "r") or self.where(i) is None and i.mode in ("w", "l"):
                    p = self.places(self.trace.of([pc], WRITE if i.name[:2] == "st" else READ))
                    ptr = [x for x in p if i.mode in ("di", "dil", "diy", "dily", "dxi") and x.startswith("%06X" % (self.where(i) or 0))]
                    p = [x for x in p if x not in ptr] or p
                    if p:
                        note.append(", ".join(p[:3]) + (" and %d more" % (len(p) - 3) if len(p) > 3 else ""))
                if i.mode in ("wi", "wxi", "wil") or i.name in ("rts", "rtl"):
                    to = self.goes(pc)
                    if to and (i.name not in ("rts", "rtl") or any(not self.returns(t) for t in to)):
                        note.append("to " + " ".join("%06X" % t for t in to[:8]) + (" and %d more" % (len(to) - 8) if len(to) > 8 else ""))
            name = self.names.get(pc)
            if name:
                out.append("%s:" % name)
            out.append(("%s%06X %s %-12s %-32s %s" % (">" if pc in mark else " ", pc, ":" if pc in targets else " ", i.raw.hex(" ").upper(), self.text(i), "; ".join(note))).rstrip())
        return out

    def goes(self, pc):
        return sorted(int(a) for a in self.jumps["at"][self.jumps["pc"] == pc])

    def returns(self, a):
        """is it just after a call? (else an RTS that got there was used as a jump)"""
        for back, ops in ((3, (0x20, 0xFC)), (4, (0x22,))):
            b = self.cart.byte(a & 0xFF0000 | a - back & 0xFFFF)
            if b in ops:
                return True
        return False

    def callers(self, entry):
        """(seen: [(pc, how, times)], written in the ROM but not seen run: [(pc, how)], as a pointer: [addresses])"""
        j = self.jumps[self.jumps["at"] == entry]
        seen = [(int(r["pc"]), OPS[int(r["data"])][0], int(r["count"])) for r in j]
        off, rom = self.cart.offset(entry), self.cart.rom
        if off is None:
            return seen, [], []
        low = (entry & 0xFFFF).to_bytes(2, "little")
        had, unseen, pointers = {p for p, _, _ in seen}, [], []
        for op in (0x20, 0x4C, 0x22, 0x5C):
            far = op in (0x22, 0x5C)
            p = -1
            while True:
                p = rom.find(bytes([op]) + low, p + 1)
                if p < 0 or p + 4 > len(rom):
                    break
                a = self.cart.address(p, entry >> 16)
                bank = rom[p + 3] if far else a >> 16
                if self.cart.offset(bank << 16 | entry & 0xFFFF) != off or any(self.cart.offset(h) == p for h in had):
                    continue
                unseen.append((a, OPS[op][0]))
        for size in (3, 2):
            p = -1
            while True:
                p = rom.find(low, p + 1)
                if p < 0 or p + 3 > len(rom):
                    break
                a = self.cart.address(p, entry >> 16)
                bank = rom[p + 2] if size == 3 else a >> 16
                if self.cart.offset(bank << 16 | entry & 0xFFFF) == off and rom[p - 1] not in (0x20, 0x4C, 0x22, 0x5C) and (p, 3) not in pointers:
                    pointers.append((p, size))
        return seen, unseen, [(self.cart.address(p, entry >> 16), size) for p, size in pointers]

    def stack(self, pc, raw):
        """who called, from the bytes on the stack: [the call's address], the nearest first"""
        out, k, bank = [], 0, pc >> 16
        while k + 1 < len(raw):
            w = raw[k] | raw[k + 1] << 8
            if k + 2 < len(raw):
                a = raw[k + 2] << 16 | w - 3 & 0xFFFF
                if a in self.trace.at and self.cart.byte(a) == 0x22:
                    out.append(a)
                    bank, k = a >> 16, k + 3
                    continue
            a = bank << 16 | w - 2 & 0xFFFF
            if a in self.trace.at and self.cart.byte(a) in (0x20, 0xFC):
                out.append(a)
                k += 2
                continue
            k += 1
        return out

    def tables(self, code):
        """what a routine reads from the ROM: [(Ins, the table's address or None, [offsets read])]"""
        out = []
        for pc in sorted(code):
            u = self.trace.of([pc], READ, 1)
            if len(u):
                base = self.where(code[pc]) if code[pc].mode in ("w", "wx", "wy", "l", "lx") else None
                out.append((code[pc], base, sorted(int(a) for a in u["at"])))
        return out


# ---- the watch's lines ----

Hit = collections.namedtuple("Hit", "frame line what who pc space address offset old data a x y s d b p e source stack")


def read_watch(path):
    out = []
    for line in open(path):
        if line[0] != "#":
            w = line.split()
            out.append(Hit(int(w[0]), int(w[1]), w[2], w[3], int(w[4], 16), w[5], int(w[6], 16), int(w[7], 16), int(w[8], 16), int(w[9], 16),
                           *(int(v, 16) for v in w[10:17]), int(w[17]), int(w[18], 16), bytes.fromhex(w[19])))
    return out


def values_of(hits, size=1):
    """a write of two bytes as one: [(Hit of the first, old, new)] (the processor writes the low byte first, but
    changes one in place (inc, asl...) the high byte first)"""
    out, i = [], 0
    while i < len(hits):
        a = hits[i]
        b = hits[i + 1] if i + 1 < len(hits) else None
        if b is not None and size > 1 and b.pc == a.pc and b.frame == a.frame and b.what == a.what and abs(b.address - a.address) == 1 and b.s == a.s and (b.a, b.x, b.y) == (a.a, a.x, a.y):
            lo, hi = (a, b) if a.address < b.address else (b, a)
            out.append((lo, lo.old | hi.old << 8, lo.data | hi.data << 8))
            i += 2
        else:
            out.append((a, a.old, a.data))
            i += 1
    return out
