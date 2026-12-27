"""Made-up Dreamcast discs for the game list's cases (#192): a folder of N, as
.gdi (a folder each, with its three tracks) or .chd (chdman's, from the .gdi).
Nothing of a real game's: a header with a made-up product number, "T0001N"
(six letters, as many real ones are), and no program. Beside them a .zip with
no game in it, and for the third disc a patch, by its name.

And a game on more than one disc (#259, set_disc): the same product number on
each, "GD-ROM1/2" and "GD-ROM2/2" in their headers as a real set's, and a
small program of our own that asks the console's drive what's in it, over and
over, and reads the header of a disc that's put in: what a game does while it
waits for its second disc. It keeps what it found at DRIVE."""
import os
import struct
import subprocess
import tempfile
import zipfile
from concurrent.futures import ThreadPoolExecutor

SHEET = "3\n1 0 4 2352 track01.bin 0\n2 450 0 2352 track02.raw 0\n3 45000 4 2352 track03.bin 0\n"


def sector(data):
    return b"\0" + b"\xff" * 10 + b"\0" + b"\0\2\0\1" + data.ljust(2048, b"\0") + b"\0" * 288


def header(i, disc=1, of=1):
    h = bytearray(b" " * 256)
    for at, text in ((0, "SEGA SEGAKATANA"), (0x20, "0000 GD-ROM%d/%d" % (disc, of)), (0x40, "T%04dN" % i), (0x4A, "V1.000"), (0x50, "20261227"),
                     (0x60, "1ST_READ.BIN"), (0x80, "TEST DISC %d" % i)):
        h[at:at + len(text)] = text.encode()
    return bytes(h)


def gdi(folder, name, i):
    os.makedirs(folder, exist_ok=True)
    for f, data in (("track01.bin", sector(b"")), ("track02.raw", b"\0" * 2352), ("track03.bin", sector(header(i)) + sector(b"") * 3)):
        with open(os.path.join(folder, f), "wb") as out:
            out.write(data)
    sheet = os.path.join(folder, name + ".gdi")
    with open(sheet, "w") as out:
        out.write(SHEET)
    return sheet


def make(folder, form, n):
    """the folder made, with n discs ("gdi" or "chd"); left as it is when it's there (a case's second start)"""
    if os.path.isdir(folder):
        return
    os.makedirs(folder)
    names = ["Test disc %03d (USA)" % (i + 1) for i in range(n)]
    if form == "gdi":
        for i, name in enumerate(names):
            gdi(os.path.join(folder, name), name, i + 1)
    else:
        with tempfile.TemporaryDirectory() as tmp:
            def chd(i):
                sheet = gdi(os.path.join(tmp, names[i]), names[i], i + 1)
                subprocess.run(["chdman", "createcd", "-np", "1", "-i", sheet, "-o", os.path.join(folder, names[i] + ".chd")], check=True, capture_output=True)
            with ThreadPoolExecutor(4) as ex:
                list(ex.map(chd, range(n)))
    third = os.path.join(folder, names[2], names[2]) if form == "gdi" else os.path.join(folder, names[2])
    with open(third + ".ips", "wb") as f:
        f.write(b"PATCHEOF")
    with zipfile.ZipFile(os.path.join(folder, "Not a game.zip"), "w") as z:
        z.writestr("readme.txt", "No game in here (RetroDS's test).\n")


# ---- a set of discs, with a program ----

# What the program keeps, from here in the console's memory: +0 is 1 with a
# disc read (0 while the drive has none, or is open), +4 how many discs it has
# read, +8 its turns, +0x10 the drive's state and the kind of disc, +0x100 the
# header read (the disc's number of its set at +0x12B)
DRIVE = 0x8C020000


def program():
    """the program, for the SH4, as it stands at 0x300 of the disc's first sectors (the console starts it there)"""
    code, labels, jumps, words = [], {}, [], []

    def op(x):
        code.append(x)

    def const(r, value):   # mov.l @(d,PC),Rn: the value from the table after the code
        words.append((len(code), value & 0xFFFFFFFF))
        op(0xD000 | r << 8)

    def imm(r, v):
        op(0xE000 | r << 8 | v & 0xFF)

    def jump(kind, to):    # bt 0x8900, bf 0x8B00, bra 0xA000 (its slot a nop)
        jumps.append((len(code), kind, to))
        op(kind)
        if kind == 0xA000:
            op(0x0009)

    def drive_call(function):   # the BIOS's drive routine: r6 = 0, r7 the function; what it says in r0
        imm(6, 0)
        imm(7, function)
        const(0, 0x8C0000BC)
        op(0x6002)              # mov.l @r0,r0
        op(0x400B)              # jsr @r0
        op(0x0009)

    def command(n):             # asked for, then waited for: r0 is 2 when it's done
        imm(4, n)
        drive_call(0)
        op(0x6B03)              # mov r0,r11: the request's number
        labels["wait%d" % n] = len(code)
        drive_call(2)           # (the drive's work done)
        op(0x64B3)              # mov r11,r4
        const(5, DRIVE + 0x20)
        drive_call(1)
        op(0x8801)              # cmp/eq #1,r0: still at it
        jump(0x8900, "wait%d" % n)

    const(15, 0x8C00F400)
    const(8, DRIVE)
    imm(0, 0)
    op(0x2802)                  # mov.l r0,@r8
    op(0x1801)                  # mov.l r0,@(4,r8)
    op(0x1802)                  # mov.l r0,@(8,r8)
    labels["turn"] = len(code)
    op(0x5082)                  # mov.l @(8,r8),r0
    op(0x7001)                  # add #1,r0
    op(0x1802)
    drive_call(2)
    const(4, DRIVE + 0x10)
    drive_call(4)               # what's in the drive
    op(0x5084)                  # mov.l @(0x10,r8),r0
    op(0x8806)                  # cmp/eq #6,r0: open
    jump(0x8900, "none")
    op(0x8807)                  # no disc
    jump(0x8900, "none")
    op(0x8800)                  # busy
    jump(0x8900, "none")
    op(0x6082)                  # mov.l @r8,r0
    op(0x8801)                  # (read already)
    jump(0x8900, "turn")
    imm(5, 0)
    command(0x18)               # the drive told to look at its disc again
    op(0x8802)
    jump(0x8B00, "turn")
    for k, v in enumerate((45150, 1, DRIVE + 0x100, 0)):   # its first sector
        const(0, v)
        op(0x180C + k)          # mov.l r0,@(0x30 + 4k,r8)
    const(5, DRIVE + 0x30)
    command(0x10)
    op(0x8802)
    jump(0x8B00, "turn")
    imm(0, 1)
    op(0x2802)
    op(0x5081)
    op(0x7001)
    op(0x1801)
    jump(0xA000, "turn")
    labels["none"] = len(code)
    imm(0, 0)
    op(0x2802)
    jump(0xA000, "turn")
    if len(code) % 2:
        op(0x0009)
    for at, kind, to in jumps:
        d = labels[to] - at - 2
        if kind == 0xA000:
            code[at] = kind | d & 0xFFF
        else:
            assert -128 <= d < 128, to
            code[at] = kind | d & 0xFF
    table = []
    for at, v in words:
        if v not in table:
            table.append(v)
        d = (len(code) + 2 * table.index(v) - (at + 2 & ~1)) // 2
        assert 0 <= d < 256
        code[at] |= d
    return struct.pack("<%dH" % len(code), *code) + struct.pack("<%dI" % len(table), *table)


def data_track(i, disc, of):
    """a disc's third track: its header and the program, and the one file the console looks for before it starts it"""
    def rec(name, lba, size, flags):
        r = bytearray(33 + len(name) + (len(name) % 2 == 0))
        r[0], r[25], r[28], r[32] = len(r), flags, 1, len(name)
        for at, v in ((2, lba), (10, size)):   # (each number both ways round)
            struct.pack_into("<I", r, at, v)
            struct.pack_into(">I", r, at + 4, v)
        r[33:33 + len(name)] = name
        return bytes(r)

    first = 45000
    start = (header(i, disc, of).ljust(0x300, b"\0") + program()).ljust(16 * 2048, b"\0")
    table = bytearray(2048)
    table[0:7] = b"\x01CD001\x01"
    table[156:190] = rec(b"\0", first + 18, 2048, 2)
    files = rec(b"\0", first + 18, 2048, 2) + rec(b"\1", first + 18, 2048, 2) + rec(b"1ST_READ.BIN;1", first + 19, 2048, 0)
    all_ = start + bytes(table) + b"\xffCD001\x01".ljust(2048, b"\0") + files.ljust(2048, b"\0") + b"\0" * 2048 * 5
    return b"".join(sector(all_[k:k + 2048]) for k in range(0, len(all_), 2048))


def set_disc(folder, name, i, disc, of, form="gdi"):
    """disc `disc` of `of` of made-up game i, as folder/name.gdi (its tracks named after it, so a set's can share a folder) or .chd"""
    os.makedirs(folder, exist_ok=True)
    if form == "chd":
        with tempfile.TemporaryDirectory() as tmp:
            sheet = set_disc(tmp, name, i, disc, of)
            out = os.path.join(folder, name + ".chd")
            subprocess.run(["chdman", "createcd", "-np", "1", "-i", sheet, "-o", out], check=True, capture_output=True)
            return out
    tracks = (("track01.bin", sector(b"") * 300), ("track02.raw", b"\0" * 2352 * 300), ("track03.bin", data_track(i, disc, of)))
    for f, data in tracks:
        with open(os.path.join(folder, "%s %s" % (name, f)), "wb") as out:
            out.write(data)
    sheet = os.path.join(folder, name + ".gdi")
    with open(sheet, "w") as out:
        out.write('3\n1 0 4 2352 "%s track01.bin" 0\n2 450 0 2352 "%s track02.raw" 0\n3 45000 4 2352 "%s track03.bin" 0\n' % (name, name, name))
    return sheet
