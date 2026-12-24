#!/usr/bin/env python3
"""Donkey Kong Country 2 (USA, either version): make a test battery save
(2 KB, as a real cartridge's), its file's sums right so the game takes it
(tools/labels/006364DB.txt, file_1).

    tools/dkc2_save.py OUT.srm MAP SPOT [SPOT=STATE ...] [--rooms ..] [--coins ..]
                       [--kremkoins N] [--dk N] [--tolls MAP ..] ...

MAP SPOT      hex: the map the game starts on and the spot the Kongs stand on
              (1 41: Gangplank Galleon, Pirate Panic; 0 0: the island)
SPOT=STATE    1 reached, 2 beaten by Diddy, 3 by Dixie (each world's first
              level is always reached, as in the game)
--rooms       hex: the bonus rooms won (6F 70: Pirate Panic's)
--coins       hex: the levels whose DK Coin is taken
--tolls       the maps whose Klubba is paid (2 to 6)
--dixie       Dixie leads
--players     0 one, 1 a team, 2 a contest (both players the same)
"""
import argparse

RECORD = 0x14E
SECOND = 0x14E          # from the first player's record to the other's
FIRST_SPOTS = (0x00, 0x10, 0x1B, 0x28, 0x34, 0x41, 0x50, 0x5B)


def record(map_, spot, states, rooms=(), coins=(), beaten=(), paths=(), kremkoins=0, dk=0, percent=0, minutes=0, tolls=(), dixie=False):
    m = bytearray(RECORD)

    def word(at, v):
        m[at], m[at + 1] = v & 255, v >> 8 & 255

    def bits(at, numbers):
        for n in numbers:
            m[at + n // 8] |= 1 << n % 8

    word(0, minutes * 3600 & 0xFFFF)
    word(2, minutes * 3600 >> 16)
    m[4], m[5], m[6], m[7] = percent, kremkoins, dk, 0x13
    word(9, 0x0200)     # (a game has begun)
    for s, v in {**{s: 1 for s in FIRST_SPOTS}, **states}.items():
        m[0x0D + s // 4] |= v << s % 4 * 2
    bits(0x2D, paths)
    bits(0x4D, rooms)
    bits(0x6D, coins)
    bits(0x8D, beaten)
    word(0xAD, map_)
    word(0xAF, spot)
    m[0xB3] = int(dixie)
    m[0xB4 + 0x28] = sum(1 << t for t in tolls)
    return bytes(m)


def save(*a, players=0, **k):
    f = bytearray(0x2A8)
    f[4], f[5] = 0x52, players
    f[6:6 + RECORD] = record(*a, **k)
    if players == 2:
        f[6 + SECOND:6 + 2 * SECOND] = f[6:6 + RECORD]
    s = x = 0
    for i in range(6, 0x2A2, 2):
        v = f[i] | f[i + 1] << 8
        s, x = (s + v) & 0xFFFF, x ^ v
    f[0:4] = bytes([s & 255, s >> 8, x & 255, x >> 8])
    m = bytearray(0x800)
    m[8:8 + len(f)] = f
    return bytes(m)


if __name__ == "__main__":
    def hexa(s):
        return int(s, 16)
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("out")
    ap.add_argument("map", type=hexa)
    ap.add_argument("spot", type=hexa)
    ap.add_argument("states", nargs="*", metavar="SPOT=STATE")
    for name in ("rooms", "coins", "beaten", "paths"):
        ap.add_argument("--" + name, nargs="+", type=hexa, default=[])
    ap.add_argument("--tolls", nargs="+", type=int, default=[])
    for name in ("kremkoins", "dk", "percent", "minutes", "players"):
        ap.add_argument("--" + name, type=int, default=0)
    ap.add_argument("--dixie", action="store_true")
    a = ap.parse_args()
    with open(a.out, "wb") as f:
        f.write(save(a.map, a.spot, dict((hexa(x) for x in s.split("=")) for s in a.states), a.rooms, a.coins, a.beaten, a.paths, a.kremkoins, a.dk,
                     a.percent, a.minutes, a.tolls, a.dixie, players=a.players))
