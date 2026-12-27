#!/usr/bin/env python3
"""Donkey Kong Country 3 (USA): make a test battery save (2 KB, as a real
cartridge's), its file's sums right so the game takes it
(tools/labels/448EEC19.txt, file_1).

    tools/dkc3_save.py OUT.srm WORLD SPOT [PLACE=BITS ...] [--name NAME] [--bear N] ...

WORLD SPOT    the map the game starts on (0 the big one, 1 to 8 a world's) and
              the spot the Kongs stand on
PLACE=BITS    hex, a place of the table at 7E0632 (25 Lakeside Limbo, 1D
              Belcha's Barn): 1 reached, 2 beaten, 4 8 10 its bonus rooms won,
              20 its DK Coin, 40 beaten with Kiddy; added to what a new game has
--held        hex, the items held (7E0605); --given, those given away
--kiddy       Kiddy leads
--players     0 one, 1 a team, 2 a contest (both players the same)
"""
import argparse

RECORD = 0x142
FIRST = 0x05E3          # the memory kept whole, up to 06A2
PLACES = 0x0632
# what a new game has there: places reached, and the bonus rooms a level doesn't have
REACHED = (0x633, 0x67F, 0x635, 0x637, 0x68F, 0x657, 0x639, 0x648, 0x662, 0x667, 0x63B, 0x64A, 0x66D, 0x64B, 0x673, 0x676, 0x685, 0x64D, 0x67A, 0x641, 0x687, 0x67B)
OTHER = {0x612: 4, 0x613: 4, 0x615: 0x0C, 0x61B: 0x80, 0x621: 0x20, 0x625: 0x10, 0x630: 0x59, 0x631: 9, 0x6A2: 0x40}


def new_game():
    m = bytearray(0xC0)
    for a in REACHED:
        m[a - FIRST] |= 1
    for first, n, v in ((0x10, 13, 0x80), (0x1D, 8, 0x80), (0x4D, 16, 0x80), (3, 13, 0x80), (0x25, 40, 0x10)):
        for i in range(first, first + n):
            m[PLACES + i - FIRST] |= v
    m[PLACES + 0x4C - FIRST] |= 0x1C            # (Rocket Rush has no bonus rooms)
    for level in (0x31, 0x49, 0x4B):            # (these have three)
        m[PLACES + level - FIRST] &= ~0x10 & 255
    m[0x649 - FIRST] |= 0x84
    for a, v in OTHER.items():
        m[a - FIRST] |= v
    return m


def record(world, spot, places=None, name="DIXIE", bear=0, bonus=0, birds=0, dk=0, held=0, given=0, cogs=0, kiddy=False, minutes=0, french=False, both=True, rocks=0):
    r = bytearray(RECORD)

    def word(at, v):
        r[at], r[at + 1] = v & 255, v >> 8 & 255
    r[:len(name)] = name.encode()
    r[len(name) - 1] |= 0x80                    # (the last letter marked)
    word(0x0A, minutes * 3600 & 0xFFFF)
    word(0x0C, minutes * 3600 >> 16)
    word(0x0F, 0x4000 if both else 0)
    for at, v in ((0x13, bear), (0x15, bonus), (0x17, birds), (0x19, dk)):
        word(at, v)
    m = new_game()
    m[0x5E5 - FIRST], m[0x5E7 - FIRST] = world, spot
    m[0x5FB - FIRST] |= 0x21                    # (Wrinkly's first words said)
    m[0x5FF - FIRST] = rocks                    # (Krematoa's, blown up)
    m[0x603 - FIRST] = cogs
    for a, v in ((0x605, held), (0x607, given)):
        m[a - FIRST], m[a + 1 - FIRST] = v & 255, v >> 8
    for p, v in (places or {}).items():
        m[PLACES + p - FIRST] |= v
    r[0x1D:0x1D + len(m)] = m
    r[0xDD], r[0xDE] = int(kiddy), int(french)
    return bytes(r)


def save(*a, players=0, **k):
    f = bytearray(0x28A)
    f[4], f[5] = 0x52, players
    f[6:6 + RECORD] = record(*a, **k)
    if players == 2:
        f[6 + RECORD:6 + 2 * RECORD] = f[6:6 + RECORD]
    s = x = 0
    for i in range(6, len(f), 2):
        v = f[i] | f[i + 1] << 8
        s, x = (s + v) & 0xFFFF, x ^ v
    s = s or 1
    f[0:4] = bytes([s & 255, s >> 8, x & 255, x >> 8])
    m = bytearray(0x800)
    m[0x62:0x62 + len(f)] = f
    return bytes(m)


if __name__ == "__main__":
    def hexa(s):
        return int(s, 16)
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("out")
    ap.add_argument("world", type=int)
    ap.add_argument("spot", type=int)
    ap.add_argument("places", nargs="*", metavar="PLACE=BITS")
    ap.add_argument("--name", default="DIXIE")
    for n in ("bear", "bonus", "birds", "dk", "cogs", "minutes", "players", "rocks"):
        ap.add_argument("--" + n, type=int, default=0)
    for n in ("held", "given"):
        ap.add_argument("--" + n, type=hexa, default=0)
    ap.add_argument("--kiddy", action="store_true")
    ap.add_argument("--french", action="store_true")
    o = vars(ap.parse_args())
    out, w, s, p = o.pop("out"), o.pop("world"), o.pop("spot"), dict((hexa(v) for v in x.split("=")) for x in o.pop("places"))
    with open(out, "wb") as f:
        f.write(save(w, s, p, **o))
