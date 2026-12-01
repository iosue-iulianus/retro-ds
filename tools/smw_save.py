#!/usr/bin/env python3
"""Test saves for Super Mario World (USA), for the harness.

Makes a battery save (2 KB) with one file at a chosen point of the game, from
a file the game itself made (a work RAM dump of a game in progress: its
$7E1EA2-$7E1F2E is the file as the game saves it). Only the fields named
change; the game's checksum is recomputed, so the file select takes it. Which
event an exit sets comes from the ROM (tools/smw_records.py), not a table
here. Test data only: never shipped, never written to a player's save.

    smw_save.py ROM RAM OUT.srm [file=N] [WHAT ...]

WHAT:
    beat=TL,TL...     these translevels (hex) beaten by their normal exit
    secret=TL,TL...   their secret exit found
    midway=TL,...     their midway gate passed (not beaten)
    switches=G,Y,B,R  the switch palaces' blocks (0 or 1 each)
    all               every exit of every level, every switch
    at=SUBMAP,X,Y     Mario's place on the overworld (hex pixels)

Save format (SMWDisX: CopyFromSaveBuffer, VerifySaveFile): file n (1 to 3) at
cartridge RAM (n - 1) x 143 and again at that + 429; 141 bytes, the game's
$1EA2-$1F2E, then a word that makes the bytes' sum plus it $5A5A. The Dragon
Coin, moon and 1-up checkpoint flags ($1F2F, $1FEE, $1F3C) are not in it.
"""
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import smw_records as R  # noqa: E402

SIZE = 143
DATA = 141
EVENTS = 0x60
SWITCHES = 0x85
EXITS = 0x8C


def set_event(block, n):
    block[EVENTS + (n >> 3)] |= 0x80 >> (n & 7)


def main():
    if len(sys.argv) < 4:
        print(__doc__)
        return 2
    rom = R.Rom(open(sys.argv[1], "rb").read())
    levels = {l["translevel"]: l for l in R.levels(rom)}
    ram = open(sys.argv[2], "rb").read()
    block = bytearray(ram[R.RAM_SAVE:R.RAM_SAVE + DATA])
    file_no = 1
    for arg in sys.argv[4:]:
        key, _, val = arg.partition("=")
        if key == "file":
            file_no = int(val)
        elif key == "all":
            for l in levels.values():
                # exits the game can't give (Yoshi's House, Bowser's doors)
                # are left alone: only levels with a goal in their data
                ends = any(r["goal_tape"] or r["secret_tape"] or r["keyhole"]
                           or r["sphere"] for r in l["rooms"])
                if l["warp"] or l["event"] == 0xFF:
                    continue
                if not ends and not ("CASTLE" in l["name"] or "FORTRESS" in l["name"]
                                     or "SWITCH" in l["name"]):
                    continue
                block[l["translevel"]] = (block[l["translevel"]] | 0x80) & ~0x40
                set_event(block, l["event"])
                if l["secret"]:
                    set_event(block, l["event"] + 1)
            block[SWITCHES:SWITCHES + 4] = b"\x01\x01\x01\x01"
        elif key in ("beat", "secret", "midway"):
            for t in val.split(","):
                l = levels[int(t, 16)]
                if key == "midway":
                    block[l["translevel"]] |= 0x40
                    continue
                block[l["translevel"]] = (block[l["translevel"]] | 0x80) & ~0x40
                set_event(block, l["event"] + (1 if key == "secret" else 0))
        elif key == "switches":
            block[SWITCHES:SWITCHES + 4] = bytes(int(v) for v in val.split(","))
        elif key == "at":
            sub, x, y = (int(v, 16) for v in val.split(","))
            block[0x6F] = sub
            block[0x75:0x79] = bytes([x & 255, x >> 8, y & 255, y >> 8])
            block[0x7D:0x81] = bytes([x >> 4 & 255, x >> 12, y >> 4 & 255, y >> 12])
        else:
            print("unknown: " + arg)
            return 2
    block[EXITS] = sum(bin(b).count("1") for b in block[EVENTS:EVENTS + 15])
    check = (0x5A5A - sum(block)) & 0xFFFF
    one = bytes(block) + bytes([check & 0xFF, check >> 8])
    srm = bytearray(0x800)
    if os.path.exists(sys.argv[3]):
        srm = bytearray(open(sys.argv[3], "rb").read())
    o = (file_no - 1) * SIZE
    srm[o:o + SIZE] = one
    srm[o + 3 * SIZE:o + 4 * SIZE] = one
    open(sys.argv[3], "wb").write(srm)
    print("file %d: %d exits" % (file_no, block[EXITS]))
    return 0


if __name__ == "__main__":
    sys.exit(main())
