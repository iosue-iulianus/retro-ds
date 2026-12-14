#!/usr/bin/env python3
"""A stand-in Xbox disc image for the tests (#128): an .xiso holding only
what RetroDS reads to find NFL 2K5, its XDVDFS volume and root directory
and a default.xbe's header and certificate (the title ID, the title).
No game data: a few KB, made when a test needs it.

    tools/xbox_disc.py OUT.xiso [TITLE_ID_HEX [TITLE]]

look.py makes one for a run whose settings have rom_dir_xbox={xbox}.
"""
import struct
import sys

SECTOR = 2048
MAGIC = b"MICROSOFT*XBOX*MEDIA"
NFL2K5 = (0x53450030, "ESPN NFL 2K5")


def make(path, title_id=NFL2K5[0], title=NFL2K5[1]):
    img = bytearray(SECTOR * 36)
    # the volume descriptor (sector 32): the root directory's sector and size, the magic at both ends
    vd = 32 * SECTOR
    img[vd:vd + 20] = MAGIC
    struct.pack_into("<II", img, vd + 20, 33, SECTOR)
    img[vd + 0x7EC:vd + 0x7EC + 20] = MAGIC
    # the root directory (sector 33): one entry, default.xbe at sector 34, no links
    d = 33 * SECTOR
    name = b"default.xbe"
    img[d:d + SECTOR] = b"\xff" * SECTOR
    struct.pack_into("<HHIIBB", img, d, 0, 0, 34, 2 * SECTOR, 0x20, len(name))
    img[d + 14:d + 14 + len(name)] = name
    # default.xbe (sector 34): "XBEH", the base address, the certificate's address
    x = 34 * SECTOR
    base = 0x10000
    img[x:x + 4] = b"XBEH"
    struct.pack_into("<I", img, x + 0x104, base)
    struct.pack_into("<I", img, x + 0x118, base + 0x200)
    c = x + 0x200
    struct.pack_into("<III", img, c, 0x1D0, 0, title_id)
    t = title.encode("utf-16-le")[:80]
    img[c + 12:c + 12 + len(t)] = t
    with open(path, "wb") as f:
        f.write(img)


if __name__ == "__main__":
    if len(sys.argv) < 2:
        raise SystemExit(__doc__)
    make(sys.argv[1], int(sys.argv[2], 16) if len(sys.argv) > 2 else NFL2K5[0], sys.argv[3] if len(sys.argv) > 3 else NFL2K5[1])
