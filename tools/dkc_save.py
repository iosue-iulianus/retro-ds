#!/usr/bin/env python3
"""Donkey Kong Country (USA, any version): make a test battery save (2 KB,
as a real cartridge's), its records' sums right so the game takes it
(tools/labels/C946DCA0.txt, file_1).

    tools/dkc_save.py OUT.srm SPOT LEVEL=FLAGS ... [--players N] [--minutes N] [--percent N]
                      [--second SPOT LEVEL=FLAGS ...]

SPOT          the map's place the game starts on (hex: 17 Barrel Cannon Canyon)
LEVEL=FLAGS   hex: 01 beaten, 02 04 08 ... a bonus room found each, 80 Diddy
              in front as it was beaten (16=07: Jungle Hijinxs, both rooms)
--players     0 one, 1 a team, 2 a contest
--second      a contest's other player: a record of their own, right after
"""
import argparse

RECORD = 0x116
SECOND = 0x154   # from the first player's record to the other's


def record(spot, flags, players=0, minutes=0, percent=0):
    """one file's 0x116 bytes: two sums, "RARE", then the game's state"""
    m = bytearray(RECORD)
    m[4:8] = b"\x41\x52\x45\x52"
    m[8] = players
    m[11], m[12] = minutes & 255, minutes >> 8
    m[13], m[14] = spot, percent
    for level, f in flags.items():
        m[0x10 + level] = f
    m[0x115] = 1   # (the second Kong is with you)
    x = s = 0
    for i in range(4, RECORD, 2):
        v = m[i] | m[i + 1] << 8
        x ^= v
        s = (s + v) & 0xFFFF
    m[0:4] = bytes([x & 255, x >> 8, s & 255, s >> 8])
    return bytes(m)


def save(spot, flags, second=None, **more):
    m = bytearray(0x800)
    m[8:8 + RECORD] = record(spot, flags, **more)
    if second:
        m[8 + SECOND:8 + SECOND + RECORD] = record(*second, **more)
    return bytes(m)


if __name__ == "__main__":
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("out")
    ap.add_argument("spot", type=lambda s: int(s, 16))
    ap.add_argument("flags", nargs="*", metavar="LEVEL=FLAGS")
    ap.add_argument("--players", type=int, default=0)
    ap.add_argument("--minutes", type=int, default=0)
    ap.add_argument("--percent", type=int, default=0)
    ap.add_argument("--second", nargs="+", default=None, metavar="SPOT LEVEL=FLAGS")
    a = ap.parse_args()

    def levels(words):
        return dict((int(x, 16) for x in w.split("=")) for w in words)

    second = (int(a.second[0], 16), levels(a.second[1:])) if a.second else None
    with open(a.out, "wb") as f:
        f.write(save(a.spot, levels(a.flags), second, players=a.players, minutes=a.minutes, percent=a.percent))
