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
import math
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
    for at, text in ((0, "SEGA SEGAKATANA"), (0x20, "0000 GD-ROM%d/%d" % (disc, of)), (0x40, i if isinstance(i, str) else "T%04dN" % i), (0x4A, "V1.000"), (0x50, "20261227"),
                     (0x60, "1ST_READ.BIN"), (0x80, "TEST DISC %s" % i)):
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


# ---- a voice of our own, as Resident Evil 2 keeps its (#263) ----

VOICE = "COMMON/SOUND/CORE/CORE17.SAP"
GROW = (230, 230, 230, 230, 307, 409, 512, 614)


def adpcm(samples):
    """samples as Yamaha's 4-bit ADPCM, the low half of each byte first; and what they come back as"""
    at, step, half, back = 0, 127, [], []
    for s in samples:
        d = s - at
        size = min(7, abs(d) * 4 // step)
        at = max(-32768, min(32767, at + (-1 if d < 0 else 1) * (step * (2 * size + 1) // 8)))
        step = max(127, min(24576, step * GROW[size] >> 8))
        half.append(size | (8 if d < 0 else 0))
        back.append(at)
    return bytes(a | b << 4 for a, b in zip(half[::2], half[1::2])), back


def voice(seconds=4.2, rate=22050):
    """(the file, what it's decoded to: left, right): two tones that swell and fade, a different one on each side"""
    n = int(seconds * rate) // 2 * 2
    file, sides = struct.pack("<II", 3, 0), []
    for hz in (220, 330):
        data, back = adpcm([int(9000 * math.sin(math.pi * k / n) * math.sin(2 * math.pi * hz * k / rate)) for k in range(n)])
        fmt = struct.pack("<HHIIHHHH", 0x20, 1, rate, rate // 2, 1, 4, 2, 0)
        body = b"WAVEfmt " + struct.pack("<I", len(fmt)) + fmt + b"data" + struct.pack("<I", len(data)) + data + b"\0" * (len(data) % 2)
        file += b"RIFF" + struct.pack("<I", len(body)) + body
        sides.append(back)
    return file, sides


def data_track(i, disc, of, far=None, boot=None):
    """a disc's third track: its header and the program, and the one file the console looks for before it starts it
    (far: (sector, size) of the voice's file, on a later track, in folders as the real one's; boot: that file's, on a later track too)"""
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
    files = rec(b"\0", first + 18, 2048, 2) + rec(b"\1", first + 18, 2048, 2) + rec(b"1ST_READ.BIN;1", *(boot or (first + 19, 2048)), 0)
    folders = b"\0" * 2048 * 4
    if far:
        parts = VOICE.split("/")
        files += rec(parts[0].encode(), first + 20, 2048, 2)
        inside = [rec(p.encode(), first + 21 + k, 2048, 2) for k, p in enumerate(parts[1:-1])] + [rec(parts[-1].encode() + b";1", far[0], far[1], 0)]
        folders = b"".join((rec(b"\0", first + 20 + k, 2048, 2) + rec(b"\1", first + 18, 2048, 2) + r).ljust(2048, b"\0") for k, r in enumerate(inside)).ljust(2048 * 4, b"\0")
    all_ = start + bytes(table) + b"\xffCD001\x01".ljust(2048, b"\0") + files.ljust(2048, b"\0") + b"\0" * 2048 + folders
    return b"".join(sector(all_[k:k + 2048]) for k in range(0, len(all_), 2048))


def set_disc(folder, name, i, disc, of, form="gdi", says=None, boot_last=False):
    """disc `disc` of `of` of made-up game i (a number, or a product number of its own, "T1205N"), as folder/name.gdi (its tracks named after it, so a set's can share a folder) or .chd;
    says: a voice's file, on a fifth track after one of sound, as the real disc has it on a later one;
    boot_last: the file the console starts there instead, as many real discs have it (for its hash, #298: it isn't a program)"""
    if boot_last:
        says = bytes(k * 7 & 255 for k in range(5000))   # (not a whole number of sectors)
    os.makedirs(folder, exist_ok=True)
    if form == "chd":
        with tempfile.TemporaryDirectory() as tmp:
            sheet = set_disc(tmp, name, i, disc, of, says=None if boot_last else says, boot_last=boot_last)
            out = os.path.join(folder, name + ".chd")
            subprocess.run(["chdman", "createcd", "-np", "1", "-i", sheet, "-o", out], check=True, capture_output=True)
            return out
    third = len(data_track(i, disc, of)) // 2352
    fourth, fifth = 45000 + third, 45000 + third + 301   # (a length that isn't a multiple of 4, as real ones)
    tracks = [("track01.bin", sector(b"") * 300), ("track02.raw", b"\0" * 2352 * 300), ("track03.bin", data_track(i, disc, of, **{"boot" if boot_last else "far": (fifth + 7, len(says)) if says else None}))]
    if says:
        tracks += [("track04.raw", b"\0" * 2352 * 301), ("track05.bin", b"".join(sector(d) for d in [b""] * 7 + [says[k:k + 2048] for k in range(0, len(says), 2048)]))]
    for f, data in tracks:
        with open(os.path.join(folder, "%s %s" % (name, f)), "wb") as out:
            out.write(data)
    sheet = os.path.join(folder, name + ".gdi")
    with open(sheet, "w") as out:
        out.write('%d\n' % len(tracks))
        out.write('1 0 4 2352 "%s track01.bin" 0\n2 450 0 2352 "%s track02.raw" 0\n3 45000 4 2352 "%s track03.bin" 0\n' % (name, name, name))
        if says:
            out.write('4 %d 0 2352 "%s track04.raw" 0\n5 %d 4 2352 "%s track05.bin" 0\n' % (fourth, name, fifth, name))
    return sheet


def card(saves):
    """a VMU card with this many made-up saves of two blocks, an icon of our own on each (a square in a square), dated Dec 1, 2026 on;
    or {"saves": 2, "day": 9}: from that many days later on"""
    day = 0
    if isinstance(saves, dict):
        saves, day = saves["saves"], saves.get("day", 0)
    c = bytearray(131072)
    root, fat, first = 255 * 512, 254 * 512, 253 * 512
    c[root:root + 16] = b"\x55" * 16
    for at, v in ((0x44, 255), (0x46, 254), (0x48, 1), (0x4A, 253), (0x4C, 13), (0x50, 200)):
        struct.pack_into("<H", c, root + at, v)
    for b in range(256):
        v = 0xFFFC if b < 241 else 0xFFFA if b in (241, 254, 255) else b - 1
        struct.pack_into("<H", c, fat + 2 * b, v)
    for k in range(saves):
        b, e = 199 - 2 * k, first + 32 * k
        struct.pack_into("<HH", c, fat + 2 * (b - 1), 0xFFFA, b - 1)
        c[e] = 0x33
        struct.pack_into("<H", c, e + 2, b)
        c[e + 4:e + 16] = b"TESTSAVE__%02d" % (k + 1)
        c[e + 16:e + 24] = bytes([0x20, 0x26, 0x12, int(str(day + k + 1), 16), 0x12, 0, 0, 0])
        struct.pack_into("<HH", c, e + 24, 2, 0)
        head = bytearray(b"Test save".ljust(16) + (b"A made-up save %d" % (k + 1)).ljust(32) + b"RETRODS TEST".ljust(16))
        head += struct.pack("<HHHHI", 1, 0, 0, 0, 0).ljust(0x20, b"\0") + struct.pack("<16H", 0xFC30, 0xFFFF, *[0xF000] * 14)
        head += b"".join((b"\0" * 4 + b"\x11" * 8 + b"\0" * 4 if 8 <= y < 24 else b"\0" * 16) for y in range(32))
        c[b * 512:b * 512 + 512], c[b * 512 - 512:b * 512 - 512 + len(head) - 512] = head[:512], head[512:]
    return bytes(c)


def set_name(s, disc):
    return "%s (USA) (Disc %d of %d)" % (s["name"], disc, s["of"]) if s["of"] > 1 else s["name"] + " (USA)"


def set_folder(folder, s, disc):
    return os.path.join(folder, set_name(s, disc)) if s.get("where", "each") == "each" else os.path.join(folder, s["name"])


def product(s):
    return s["i"] if isinstance(s["i"], str) else "T%04dN" % s["i"]


def backups_of(s, states):
    return os.path.join(states, "vmu-sync", "backups", product(s).replace("-", "") + "-1")


def made_cards(s, states):
    """a set's backups and its cards on the made-up VMU Pro: (path, its saves)"""
    i = product(s).replace("-", "")
    return [(os.path.join(backups_of(s, states), k + ".vmu"), v) for k, v in s.get("backups", {}).items()] + \
           [(os.path.join(os.path.dirname(states), "vmupro", "Dreamcast", i, "%s-%s.vmu" % (i, k)), v) for k, v in s.get("pro", {}).items()]


def make_sets(folder, sets, states):
    """a case's games on discs, in folder: each {"name", "i": the product number, "of", "discs": the ones that are there,
    "form", "where": "each" a folder of its own or "one" for all, "cards": {"1": how many saves disc 1's folder has on its
    card}, "states": {"2": ["slot3", "auto"]}: made-up files under that disc's own name in states, the later the newer,
    "settings": {"2": "shader = 1"}: that disc's own settings file, "colors": {"1": [220, 30, 30]}: its picture for the
    console's start (#267), a plain disc of that color, "backups": {"20261224-204500-duo-sync": 1}: its VMU card's backups
    under those names, with so many saves (#207), "pro": {"1": 2}: its cards' channels on a VMU Pro, in vmupro/ beside
    states, "locked": the backups' folder can't be written, "voice": 4.2: a voice of that many seconds on each (#263)}.
    Left as they are when they're there (a case's second start)."""
    if os.path.isdir(folder):
        return
    os.makedirs(folder)
    os.makedirs(states, exist_ok=True)
    when = 1798300000
    for s in sets:
        for d in s["discs"]:
            into = set_folder(folder, s, d)
            set_disc(into, set_name(s, d), s["i"], d, s["of"], s.get("form", "gdi"), voice(s["voice"])[0] if s.get("voice") else None)
            if str(d) in s.get("cards", {}):
                with open(os.path.join(into, product(s) + ".A1.bin"), "wb") as f:
                    f.write(card(s["cards"][str(d)]))
            if str(d) in s.get("settings", {}):
                with open(os.path.join(states, set_name(s, d) + ".cfg"), "w") as f:
                    f.write(s["settings"][str(d)] + "\n")
            if str(d) in s.get("colors", {}):
                from PIL import Image
                art = os.path.join(os.path.dirname(states), "art", "dreamcast", product(s) + ("-%d" % d if d > 1 else ""))
                os.makedirs(art, exist_ok=True)
                Image.new("RGBA", (1024, 1024), tuple(s["colors"][str(d)]) + (255,)).save(os.path.join(art, "disc.png"))
        for path, saves in made_cards(s, states):
            os.makedirs(os.path.dirname(path), exist_ok=True)
            with open(path, "wb") as f:
                f.write(card(saves))
        if s.get("locked"):
            os.chmod(backups_of(s, states), 0o555)
        for d in s["discs"]:
            for k in s.get("states", {}).get(str(d), []):
                when += 60
                path = os.path.join(states, "%s.%s.state" % (set_name(s, d), k))
                with open(path, "wb") as f:
                    f.write(("made up: disc %d, %s" % (d, k)).encode())
                os.utime(path, (when, when))


def report(folder, sets, states):
    """after a run, for its log: each made-up card as it was or not, and where each made-up state is now"""
    lines = []
    for s in sets:
        for d in s["discs"]:
            path = os.path.join(set_folder(folder, s, d), product(s) + ".A1.bin")
            was = s.get("cards", {}).get(str(d))
            if os.path.exists(path) or was is not None:
                now = open(path, "rb").read() if os.path.exists(path) else b""
                lines.append("made card: %s, disc %d: %s" % (s["name"], d, "new" if was is None else "as it was" if now == card(was) else "CHANGED"))
                same = [os.path.basename(p) for p, v in made_cards(s, states) if now == card(v)]
                if same and was is not None and now != card(was):
                    lines.append("made card: %s, disc %d: now %s, byte for byte" % (s["name"], d, " ".join(same)))
        have = {"disc %s's" % d: card(v) for d, v in s.get("cards", {}).items()}
        have.update({os.path.basename(p): card(v) for p, v in made_cards(s, states)})
        for path, v in made_cards(s, states):
            now = open(path, "rb").read() if os.path.exists(path) else None
            lines.append("made %s: %s" % (os.path.basename(path), "gone" if now is None else "as it was" if now == card(v) else "now " + " ".join([k for k, c in have.items() if c == now] or ["CHANGED"])))
        folder_b = backups_of(s, states)
        if os.path.isdir(folder_b):
            if s.get("locked"):
                os.chmod(folder_b, 0o755)
            for f in sorted(os.listdir(folder_b)):
                if f[:-4] not in s.get("backups", {}):
                    lines.append("new backup: %s: %s" % (f[16:-4], " ".join([k for k, c in have.items() if c == open(os.path.join(folder_b, f), "rb").read()] or ["another card"])))
    for f in sorted(os.listdir(states)) if os.path.isdir(states) else []:
        if f.endswith(".state"):
            with open(os.path.join(states, f), "rb") as h:
                b = h.read(64)
            if b.startswith(b"made up: "):
                lines.append("made state: %s is %s" % (b[9:].decode(), f))
    return "\n".join(lines) + "\n"
