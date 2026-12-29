"""The self-test of the mapping kit's second part (#213), on made-up data, as
tools/ramkit.py test runs it: the disassembler, what a watched run says, the
records, the slots, the playing and the pictures; and a cartridge of a few
instructions of our own, run in the harness when it's built."""
import os
import re
import struct

import numpy as np

import ramkit_code as C
import ramkit_data as D
import ramkit_pics as P

# each instruction's length with A, X and Y 8 bits, sixteen a row, from the processor's own manual
LENGTHS = ("2222222212113334" "2222222213113334" "3242222212113334" "2222222213113334" "1222322212113334" "2222322213114334" "1232222212113334" "2222222213113334"
           "2232222212113334" "2222222213113334" "2222222212113334" "2222222213113334" "2222222212113334" "2222222213113334" "2222222212113334" "2222322213113334")


def cartridge():
    """32 KB: counts at 0010, takes a word of a table by it to 0012, and writes 7EFC31 from a routine called far"""
    rom = bytearray(0x8000)
    rom[0:0x10] = bytes.fromhex("78 18 FB C2 30 A2 FF 1F 9A E2 20 20 20 80 80 FB")   # the start; 800B: jsr 8020, bra 800B
    rom[0x20:0x3C] = bytes.fromhex("C2 20 EE 10 00 AD 10 00 29 03 00 0A AA BD 80 80 8D 12 00 22 40 80 00 E2 20 60 EA EA")
    rom[0x40:0x48] = bytes.fromhex("A9 34 12 8F 31 FC 7E 6B")
    rom[0x50] = 0x40
    rom[0x80:0x88] = struct.pack("<4H", 0x1111, 0x2222, 0x3333, 0x4444)
    rom[0x90:0x92] = b"\x20\x80"   # (a pointer to 8020)
    rom[0x7FC0:0x7FD5] = b"RAMKIT SELF-TEST     "
    rom[0x7FD5:0x7FDC] = bytes([0x20, 0, 5, 0, 1, 0, 0])
    rom[0x7FE4:0x8000] = struct.pack("<14H", *([0x8050] * 12 + [0x8000, 0x8050]))
    s = sum(rom) + 2 * 0xFF & 0xFFFF
    rom[0x7FDC:0x7FE0] = struct.pack("<HH", s ^ 0xFFFF, s)
    return bytes(rom)


def trace_of(codes, uses=(), dmas=()):
    c, u, d = np.zeros(len(codes), C.CODE), np.zeros(len(uses), C.USE), np.zeros(len(dmas), C.DMA)
    for k, (pc, seen) in enumerate(codes):
        c[k]["pc"], c[k]["seen"], c[k]["runs"] = pc, seen, 1
    for k, (pc, at, what, space, data) in enumerate(uses):
        u[k] = (pc, at, 1, 0, 0, what, space, data, data)
    for k, v in enumerate(dmas):
        d[k] = v
    return C.Trace(c, u, d)


def console(mode=1):
    """a state with one tile used by layer 1's table, turned over in its second place, and one sprite"""
    vram = np.zeros(65536, np.uint8)
    vram[32] = 0x80        # tile 1's corner: colour 1
    words = vram.view("<u2")
    words[0x1000] = 1 | 2 << 10
    words[0x1000 + 0x400 + 33] = 1 | 0xC000   # (the second screen across, row 1, column 1)
    vram[0x4000 + 32 * 0x12:0x4000 + 32 * 0x12 + 1] = 0x01   # sprite tile 12: its last column, colour 1
    vram[0xFFF0] = 1       # (so no other place in the state is the same)
    bg = [0] * 7 + [1, 0, 0, 0, 0x1000, 1, 0, 3, 7, 1, 0, 0]
    io = [0, 15, 0, 0, 0, 0, mode] + [0] * 12 + [1, 0] + [0] * 11 + [0] * 4 + bg + [0] * 19 * 3 + [0] * 7 + [1, 0, 0, 0, 0, 0x2000, 0, 0, 0, 0, 0, 0, 0] + [0] * 7 + [0] * 12
    sprites = np.zeros(128, P._OBJ)
    sprites["y"] = 240
    sprites[5] = (100, 51, 0x02, 0, 0, 1, 0, 3, 1)
    colours = np.arange(256, dtype="<u2")
    state = b"RASTATE" + bytes(500) + struct.pack(P._IO, *io) + vram.tobytes() + colours.tobytes() + sprites.tobytes() + bytes(50)
    return P.Console(state, vram)


def run(K, check, tmp):
    # the instructions
    got = "".join(str(1 + {"m": 1, "x": 1}.get(C.MODES[m][1], C.MODES[m][1])) for _, m in C.OPS)
    check("each instruction's length", [(hex(i), g, w) for i, (g, w) in enumerate(zip(got, LENGTHS)) if g != w], [])
    rom = cartridge()
    cart = C.Cart(data=rom)
    check("a LoROM's bytes", [cart.offset(a) for a in (0x008000, 0x80FFFF, 0x000100, 0x7E8000)], [0, 0x7FFF, None, None])
    check("with a copier's header", C.Cart(data=bytes(512) + rom).rom == rom, True)
    hi = bytearray(0x20000)
    hi[0xFFD5], hi[0xFFFD] = 0x31, 0x80
    hi[0xFFDC:0xFFE0] = struct.pack("<HH", 0xFFFF, 0)
    hi = C.Cart(data=hi)
    check("a HiROM's bytes", (hi.kind, [hi.offset(a) for a in (0xC01234, 0x808000, 0x006000, 0x411234)], hi.address(0x11234)), ("hirom", [0x1234, 0x8000, None, 0x11234], 0xC11234))
    A8X8, A8X16, A16X16 = C.A8 | C.X8, C.A8 | C.X16, C.A16 | C.X16
    lb = K.Labels("", tmp).read("7E0010 2 count\n7E0012 2 taken\n008080 2x4 words\n008040 0 far\n7E0100 2x3 kind\n7E0120 2x3 across\n")
    t = trace_of([(0x00800B, A8X16), (0x008020, A8X16), (0x008022, A16X16), (0x00802D, A16X16), (0x008033, A16X16), (0x008040, A16X16)],
                 [(0x00800B, 0x008020, C.RUN, 0, 0x20), (0x008033, 0x008040, C.RUN, 0, 0x22), (0x00802D, 0x84, C.READ, 1, 0x33), (0x00802D, 0x86, C.READ, 1, 0x44),
                  (0x008022, 0x10, C.WRITE, 3, 5), (0x008025, 0x10, C.READ, 3, 5)])
    r = C.Reader(cart, t, lb)
    code = r.routine(0x008020)
    check("a routine to its end, the sizes followed where it wasn't seen", [r.text(code[p]) for p in sorted(code)],
          ["rep #$20", "inc count", "lda count", "and #$0003", "asl a", "tax", "lda words,x", "sta taken", "jsl far", "sep #$20", "rts"])
    check("where a routine begins", (r.entry_of(0x008033), r.entry_of(0x00800B)), (0x008020, None))
    check("what wasn't run is marked", [line.split()[-1] for line in r.listing(code)][:4], ["x1", "x1", "?", "?"])
    seen, unseen, pointers = r.callers(0x008020)
    check("callers", (seen, unseen, [a for a, _ in pointers]), ([(0x00800B, "jsr", 1)], [], [0x008090]))
    check("callers not seen run", C.Reader(cart, trace_of([(0x008020, A8X16)]), lb).callers(0x008020)[1], [(0x00800B, "jsr")])
    check("the tables a routine reads", [(i.pc, base, offs) for i, base, offs in r.tables(code)], [(0x00802D, 0x008080, [0x84, 0x86])])
    check("who called, from the stack", r.stack(0x008040, bytes.fromhex("36 80 00 0D 80 FF FF")), [0x008033, 0x00800B])
    check("a branch back", r.text(C.decode(cart.bytes, 0x00800E, True, True)), "bra $00800B")
    check("a name past an array's first", (r.name(0x7E0102), r.name(0x000102), r.name(0x7E0106)), ("kind+2", "kind+2", ""))
    # runs kept together
    path = os.path.join(tmp, "code", "x.npz")
    t.keep(path)
    whole = trace_of([(0x008020, A8X8)], [(0x008022, 0x10, C.WRITE, 3, 9)]).keep(path)
    check("two runs as one", (len(whole.code), int(whole.code["runs"][whole.at[0x008020]]), whole.flags(0x008020), int(whole.of([0x008022])["count"][0])), (6, 2, (True, None), 2))
    # the watch's lines
    w = os.path.join(tmp, "watch.txt")
    open(w, "w").write("# x\n" + "".join("3 10 w c 008022 wram 7E%04X %06X %02X %02X 0000 0001 0002 1FFD 0000 00 10 0 000000 %s\n" % (a, a, o, n, "00" * 32) for a, o, n in ((0x11, 1, 2), (0x10, 0xFF, 0))))
    check("two bytes written as one", [(h.address, o, n) for h, o, n in C.values_of(C.read_watch(w), 2)], [(0x7E0010, 0x1FF, 0x200)])

    # arrays with a count, written back; a table of their slots
    check("a count in the names", (lb.named("kind").size, lb.named("kind").each, K.Labels("", tmp).read(lb.text()).text() == lb.text()), (6, 2, True))
    m = bytearray(0x20000)
    m[0x100:0x106], m[0x120:0x126] = struct.pack("<3H", 9, 0, 7), struct.pack("<3H", 500, 1, 600)
    s = K.Snap("s.ram", m)
    check("slots", D.slot_rows(s, K.index_of, [lb.named("kind"), lb.named("across")]), [(0, [9, 500]), (4, [7, 600])])

    # a record's sums: found in three, one of them changed and put right
    recs = []
    for seed in range(3):
        b = bytearray(np.random.RandomState(seed).randint(0, 256, 80, np.uint8).tobytes())
        sums = D.read_sums(["sums +02 = sum16 +04:+50; +00 = xor16 +04:+50"])
        recs.append(D.put_right(b, sums) or b)
    found = [x.text() for x in D.find_sums(recs)]
    check("sums found", [x for x in ("+02 = sum16 +04:+50", "+00 = xor16 +04:+50") if x not in found], [])
    recs[0][0x20] ^= 0x55
    check("a change makes them wrong", [x.of(recs[0]) == x.held(recs[0]) for x in sums], [False, False])
    D.put_right(recs[0], sums)
    check("put right", [x.of(recs[0]) == x.held(recs[0]) for x in sums], [True, True])
    other = D.read_sums(["sums +4E = 5A5A - sum8 +00:+4E"])[0]
    b = bytearray(range(80))
    D.put_right(b, [other])
    check("a sum taken from a number", (b[0x4E] | b[0x4F] << 8, other.text()), (0x5A5A - sum(range(78)) & 0xFFFF, "+4E = 5A5A - sum8 +00:+4E"))
    check("where records differ", D.differ([b"abcdef", b"abXYeZ"]), [(2, 4), (5, 6)])

    # playing: along a line with a pit at 100 to 110, which only a jump begun just before it gets over
    def play(todo, lots):
        out = []
        for way, lot in zip(todo, lots):
            res = []
            for presses in lot:
                x, seen, dead = way.state, [], False
                for keys, frames in presses:
                    for _ in range(1 if keys == "JUMP" else frames):
                        x += 25 if keys == "JUMP" else 1 if keys == "RIGHT" else -1
                        dead = dead or 100 <= x <= 110
                    seen.append((None if dead else x, (x // 4, 0), x))
                res.append(seen)
            out.append(res)
        return out
    best = D.explore(play, D.Way(0, (0, 0), [], 0, 0), ["RIGHT", "JUMP", "LEFT"], 200, 4, lambda ways: next((w for w in ways if w.score >= 400), None), say=lambda _: None)
    x = 0
    for keys, frames in best.presses:
        x += {"JUMP": 25, "RIGHT": frames, "LEFT": -frames}[keys]
    check("reach: past the pit, and its presses lead there", (best.score >= 400, x == best.score), (True, True))

    # pictures: layer 1 from its table (two screens across), a tile turned over, and a sprite turned round
    con = console()
    pic = P.layer(con, 1)
    ys, xs = np.nonzero(pic)
    check("a layer from its table", (pic.shape, sorted(zip(ys.tolist(), xs.tolist(), pic[ys, xs].tolist()))), ((256, 512), [(0, 0, 33), (15, 256 + 15, 1)]))
    at = P.window(con, 1, pic, 256, 224)
    check("the part the screen shows", (at.shape, int(at[0, 0]), int(at[15 - 2, 0])), ((224, 256), 0, 0))
    words = np.array([[0, 1 | 0x4000]], np.uint16)
    check("a table from elsewhere", np.argwhere(P.layer(con, 1, words)).tolist(), [[0, 15]])
    sp = P.sprites(con)
    check("a sprite where it stands, its second row of tiles, turned round", (np.argwhere(sp).tolist(), sp.max()), ([[58, 108]], 128 + 48 + 1))

    # a harness older than what it was compiled from is said, with the source (#228)
    root = os.path.join(tmp, "old")
    harness = os.path.join(root, "build", "host", "retrods-harness")
    for f, when in ((harness, 100), ("tools/harness_a.c", 50), ("src/a.h", 50), ("src/other.c", 200)):
        f = os.path.join(root, f)
        os.makedirs(os.path.dirname(f), exist_ok=True)
        open(f, "w").close()
        os.utime(f, (when, when))
    os.makedirs(os.path.join(root, "build", "host", "harness", "tools"))
    open(os.path.join(root, "build", "host", "harness", "tools", "harness_a.d"), "w").write("build/host/harness/tools/harness_a.o: tools/harness_a.c \\\n src/a.h\nsrc/a.h:\n")
    check("a harness as new as its sources", K.harness_old(harness, root), "")
    os.utime(os.path.join(root, "src", "a.h"), (150, 150))
    check("a harness older than a header it has", K.harness_old(harness, root), "src/a.h")

    # our own cartridge in the harness: a write that goes nowhere stops it; the watch, on the watched core
    if not os.path.exists(K.HARNESS) or not os.path.exists(os.path.join(K.REPO, "build", "host", "bsnes_libretro.so")):
        return "the harness isn't built: its part left out"
    old = K.harness_old()
    if old:
        return "the harness is older than %s (make tools): its part left out" % old
    path = os.path.join(tmp, "own.sfc")
    open(path, "wb").write(rom)
    game = K.Game(path)   # (serial: five runs of a second each, on a cartridge of 32 KB)
    log = game.run(["wait 30", "poke 7E0200 2 1234", "peek 7E0200 2", "peek 7EFC31 2"], os.path.join(tmp, "own"))
    check("a poke of work RAM, and the cartridge running", re.findall(r"^peek .*$", log, re.M), ["peek 7E0200: 34 12", "peek 7EFC31: 34 12"])
    try:
        game.run(["wait 2", "poke FC31 1 05"], os.path.join(tmp, "own"))
        check("a poke of an address that isn't work RAM", "taken", "refused")
    except K.KitError as e:
        check("a poke of an address that isn't work RAM says so", "poke FC31: FAILED" in str(e), True)
    if not os.path.exists(os.path.join(K.REPO, "build", "host", "bsnes-watch_libretro.so")):
        return "the watched core isn't built (scripts/build-cores.sh watch): its part left out"
    lb = K.Labels("", tmp).read("7E0012 2 taken\n")
    out = os.path.join(tmp, "own2")
    log = game.run(["wait 30", "trace on", "watch 7E0012,2=w 7EFC31=w", "wait 1", "trace all"], out, watched=True)
    hits = C.values_of(C.read_watch(os.path.join(out, "watch.txt")), 2)
    r = C.Reader(cart, C.Trace.read(os.path.join(out, "all.trace")), lb)
    check("the watch: who wrote it, what", (sorted({(h.pc, n) for h, _, n in hits if h.address == 0x7E0012}), {h.pc for h, _, _ in hits if h.address == 0x7EFC31}),
          ([(0x008030, v) for v in (0x1111, 0x2222, 0x3333, 0x4444)], {0x008043}))
    check("the watch: who called", {tuple(r.stack(h.pc, h.stack)) for h, _, _ in hits if h.address == 0x7EFC31}, {(0x008033, 0x00800B)})
    check("the trace: its table", [offs for _, _, offs in r.tables(r.routine(0x008020))], [list(range(0x80, 0x88))])
    n, wrong, _ = K.same_play("own", path, None, os.path.join(tmp, "same"))
    check("the watched core plays the same", (n > 1000, wrong), (True, 0))
    return ""
