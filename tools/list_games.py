#!/usr/bin/env python3
"""Made-up games for the game list's cases (#194, the tabs): files small
enough to make by the hundred, that RetroDS takes for a Super Nintendo's, a
PlayStation's or a Dreamcast's game by what little it reads of each. Nothing
of a real game's; none of them starts.

look.run's (and a case's) "list_games": {"snes": N, "psx": [NAMES], "dc": N}:
so many, or these. A number's names go through the alphabet: "A game 001",
"B game 002"... The PlayStation's and the Dreamcast's go in folders of the
run's own, which rom_dir_psx and rom_dir_dc are set to (with a "before" start,
the same files for both); the Super Nintendo's among the run's ROMs. All but the Dreamcast's are single-screen games: listed
with show_all=1.
"""
import os
import struct

import dc_disc


def names(v):
    return ["%s game %03d" % (chr(65 + i % 26), i + 1) for i in range(v)] if isinstance(v, int) else list(v)


def record(name, lba, size, flags):
    n = name if isinstance(name, bytes) else name.encode()
    r = bytearray(33 + len(n) + (len(n) + 1) % 2)
    r[0], r[32] = len(r), len(n)
    struct.pack_into("<I", r, 2, lba)
    struct.pack_into("<I", r, 10, size)
    r[25] = flags
    r[33:33 + len(n)] = n
    return bytes(r)


def psx(folder, name, serial):
    """a .cue and its .bin: an ISO 9660 volume whose one file, SYSTEM.CNF, names the serial"""
    cnf = ("BOOT = cdrom:\\SLUS_%s.%s;1\r\n" % (serial[:3], serial[3:])).encode()
    pvd = bytearray(2048)
    pvd[0:7] = b"\1CD001\1"
    root = record(b"\0", 18, 2048, 2)
    pvd[156:156 + len(root)] = root
    listing = (record(b"\0", 18, 2048, 2) + record(b"\1", 18, 2048, 2) + record("SYSTEM.CNF;1", 19, len(cnf), 0)).ljust(2048, b"\0")
    os.makedirs(folder, exist_ok=True)
    with open(os.path.join(folder, name + ".bin"), "wb") as f:
        for data in [b""] * 16 + [bytes(pvd), b"", listing, cnf]:
            f.write(dc_disc.sector(data))
    with open(os.path.join(folder, name + ".cue"), "w") as f:
        f.write('FILE "%s.bin" BINARY\n  TRACK 01 MODE1/2352\n    INDEX 01 00:00:00\n' % name)


def make(romdir, folder, want):
    """the files made; the settings that point at them"""
    out = {}
    for i, n in enumerate(names(want.get("snes", 0))):
        with open(os.path.join(romdir, n + ".sfc"), "wb") as f:
            f.write(b"RetroDS list game %04d\n" % i * 64)
    for i, n in enumerate(names(want.get("psx", 0))):
        out["rom_dir_psx"] = os.path.join(folder, "psx")
        psx(out["rom_dir_psx"], n, "9%04d" % i)
    for i, n in enumerate(names(want.get("dc", 0))):
        out["rom_dir_dc"] = os.path.join(folder, "dc")
        dc_disc.gdi(os.path.join(out["rom_dir_dc"], n), n, "T9%03dN" % i)
    return out
