#!/usr/bin/env python3
"""Yoshi's Island (USA 1.0): make a test battery save (32 KB, as a real
cartridge's) from a base one, the way the game's own save routine writes it
(yi-disasm bank10 save_game, bank08 save_file_checksum).

    tools/yi_save.py BASE.srm OUT.srm [file=1] [lives=N] [last=N]
                     [beat=W-L:SCORE,...] [items=ID,...]

Each save file is 104 bytes at $7C00 / $7C68 / $7CD0 (offsets into the
.srm): lives (word), the last level played if not beaten (byte), 72 level
bytes (6 worlds x 12: levels 1-8, the extra, the bonus and two slots the
game marks itself) with bit 7 set when beaten and the score in bits 0-6,
27 pause items, two settings bytes. Its backup is written too ($7D38 /
$7DA0 / $7E08), and both checksums ($7777 minus the sum of the file's 52
words, at $7E70 / $7E76 + 2 * index).

items: pause items in order (1 +10 star, 2 +20 star, 3 POW, 4 full egg,
5 magnifying glass, 6 star cloud, 7-9 green / blue / red melon)
beat: W-L with L 1-8, E (extra) or B (bonus), e.g. 1-1:100,1-2:87,1-E:60
"""
import struct
import sys

FILES = (0x7C00, 0x7C68, 0x7CD0)
BACKUPS = (0x7D38, 0x7DA0, 0x7E08)
SIZE = 104


def checksum(block):
    words = struct.unpack("<52H", block)
    return (0x7777 - sum(words)) & 0xFFFF


def main(argv):
    if len(argv) < 3:
        sys.exit(__doc__)
    data = bytearray(open(argv[1], "rb").read())
    assert len(data) == 0x8000, "a Yoshi's Island save is 32 KB"
    opts = dict(a.split("=", 1) for a in argv[3:])
    idx = int(opts.get("file", "1")) - 1
    base = FILES[idx]
    f = bytearray(data[base:base + SIZE])
    if "lives" in opts:
        f[0:2] = struct.pack("<H", int(opts["lives"]))
    if "last" in opts:
        f[2] = int(opts["last"], 0)
    if "items" in opts:
        ids = [int(v) for v in opts["items"].split(",")][:27]
        f[0x4B:0x4B + 27] = bytes(ids + [0] * (27 - len(ids)))
    for item in filter(None, opts.get("beat", "").split(",")):
        where, score = item.split(":")
        w, l = where.split("-")
        slot = {"E": 8, "B": 9}.get(l.upper(), None)
        slot = int(l) - 1 if slot is None else slot
        f[3 + (int(w) - 1) * 12 + slot] = 0x80 | min(int(score), 100)
    data[base:base + SIZE] = f
    data[BACKUPS[idx]:BACKUPS[idx] + SIZE] = f
    struct.pack_into("<H", data, 0x7E70 + 2 * idx, checksum(f))
    struct.pack_into("<H", data, 0x7E76 + 2 * idx, checksum(f))
    open(argv[2], "wb").write(data)


if __name__ == "__main__":
    main(sys.argv)
