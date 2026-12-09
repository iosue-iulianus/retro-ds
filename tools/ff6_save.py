#!/usr/bin/env python3
"""Test saves for Final Fantasy VI (Final Fantasy III, USA), for the harness.

Rewrites one slot of a battery save the game itself made (so where the party
stands and what has happened in the story stay the game's own), with a chosen
party and what it knows and carries, and recomputes the slot's checksum, so
the game's own Continue takes it. Test data only: never shipped, never
written to a player's save.

    ff6_save.py BASE.srm OUT.srm [slot=N] [chars=FILE.srm:SLOT] [WHAT ...]

slot=N              the slot rewritten (1 to 3; default 1), and the one
                    Continue's cursor starts on
chars=FILE:SLOT     the sixteen characters and their skills taken from
                    another save's slot first (a save with everyone in it),
                    the place and story left as BASE's

WHAT (names: terra locke cyan shadow edgar sabin celes strago relm setzer mog
gau gogo umaro, or a character number 0 to 15; numbers hex with 0x):
    party=A,B,C,D       the party, in battle order (- an empty place)
    backrow=A,B         in the back row (the rest in front)
    level=A:N           (or level=N for the whole party)
    hp=A:CUR/MAX  mp=A:CUR/MAX   (hp=A:MAX: both)
    name=A:Text         up to six letters
    commands=A:c,c,c,c  battle commands (fight item magic morph revert steal
                        capture swdtech throw tools blitz runic lore sketch
                        control slot rage leap mimic dance row def jump xmagic
                        gprain summon health shock possess magitek, - none)
    esper=A:N           the esper equipped (0 Ramuh ... 26; - none)
    equip=A:W,S,H,B     weapon, shield, helmet, armor (item numbers)
    relics=A:R,R        relics (item numbers)
    status=A:s,s        imp zombie petrify wound poison dark clear magitek float
                        (the statuses a save keeps); status=A: none
    spells=A:all|none|N,N...   (or spells=all: everyone)
    espers=all|none     the espers owned
    items=all|none|N:Q,N:Q...  the inventory in this order (all: items 0 to
                        254, 99 of each: a full list)
    rages=all|none|N    Gau's (N: the first N monsters)
    dances=MASK  lores=MASK  blitzes=MASK  swdtechs=MASK   (all, or hex bits)
    config=a,b...       short|window (command set), wait|active, gauge|nogauge,
                        memory|reset (cursor), speed=1..6, window=1..8
    font=RRGGBB         Config's font colour ($1D55)
    actor=A:N  graphic=A:N   a character record's actor and graphic bytes
    rom=PATH            the ROM (for guest=)
    guest=A:N           the game's own starting properties of actor N (its
                        CHAR_PROP table, ED/7CA0: 14 Banon, 15 Leo, 16 and 17
                        the Phantom Train's ghosts, 18 on the moogles) put in
                        character A's record: actor, graphic, name, commands,
                        equipment, as the game's event does when a guest
                        joins. Give level= and hp= after it
    gp=N

Save format (the disassembly, src/menu/save.asm): slot n at (n - 1) x $A00,
$A00 bytes: the game's $1600 to $1FFF as it is in memory; its last word
($1FFE) the sum of the $9FE bytes before it. $7FF0: the slot last saved;
$7FF8 to $7FFF: $E41B four times (a save with anything in it). The block
(notes/field-ram.txt): sixteen characters of 37 bytes at $1600 (actor,
graphic, name 6, level, HP, max HP, MP, max MP, experience 3, status 1,
status 4, commands 4, vigor, speed, stamina, magic power, esper, weapon,
shield, helmet, armor, relics 2); $1850 a byte each: shown $80, enabled
$40, back row $20, battle order $18, party 7; $1860 Gp; $1869 items 256,
$1969 how many; $1A69 espers (27 bits); $1A6D the party; $1A6E spells, 54 a
character for the first twelve ($FF: known); $1CF7 SwdTechs; $1D28 Blitzes;
$1D29 Lores (24 bits); $1D2C Rages (256 bits); $1D4C Dances; $1D4D, $1D4E
Config.
"""
import sys

SLOT = 0xA00
CHARS = ["terra", "locke", "cyan", "shadow", "edgar", "sabin", "celes", "strago", "relm", "setzer", "mog", "gau", "gogo", "umaro"]
CMDS = ["fight", "item", "magic", "morph", "revert", "steal", "capture", "swdtech", "throw", "tools", "blitz", "runic", "lore", "sketch",
        "control", "slot", "rage", "leap", "mimic", "dance", "row", "def", "jump", "xmagic", "gprain", "summon", "health", "shock",
        "possess", "magitek"]
STATUS1 = {"dark": 0x01, "zombie": 0x02, "poison": 0x04, "magitek": 0x08, "clear": 0x10, "imp": 0x20, "petrify": 0x40, "wound": 0x80}
STATUS4 = {"float": 0x80}
# offsets in the block (the game's address less $1600)
PARTY, GP, ITEMS, QTY, ESPERS, CUR_PARTY, SPELLS = 0x250, 0x260, 0x269, 0x369, 0x469, 0x46D, 0x46E
SWDTECH, BLITZ, LORES, RAGES, DANCES, CONFIG1, CONFIG2, SUM = 0x6F7, 0x728, 0x729, 0x72C, 0x74C, 0x74D, 0x74E, 0x9FE


def num(s):
    return int(s, 16) if s.lower().startswith("0x") else int(s)


def who(s):
    s = s.lower()
    return CHARS.index(s) if s in CHARS else num(s)


def text(s):
    out = []
    for c in s[:6]:
        if "A" <= c <= "Z":
            out.append(0x80 + ord(c) - 65)
        elif "a" <= c <= "z":
            out.append(0x9A + ord(c) - 97)
        elif "0" <= c <= "9":
            out.append(0xB4 + ord(c) - 48)
        else:
            out.append(0xFF)
    return bytes(out + [0xFF] * (6 - len(out)))


def mask(s, bits):
    return (1 << bits) - 1 if s == "all" else 0 if s == "none" else int(s, 16)


def checksum(block):
    return sum(block[:SUM]) & 0xFFFF


def main():
    if len(sys.argv) < 3:
        print(__doc__)
        return 2
    sram = bytearray(open(sys.argv[1], "rb").read())
    args = sys.argv[3:]
    slot = 1
    for a in args:
        if a.startswith("slot="):
            slot = int(a[5:])
    at = (slot - 1) * SLOT
    b = bytearray(sram[at:at + SLOT])
    if checksum(b) != (b[SUM] | b[SUM + 1] << 8):
        print("slot %d of %s isn't a save the game would take (its checksum is wrong)" % (slot, sys.argv[1]))
        return 1

    def c(i):   # a character's record
        return 37 * i

    def w16(o, v):
        b[o], b[o + 1] = v & 0xFF, v >> 8 & 0xFF

    party = [i for i in range(16) if b[PARTY + i] & 0x40 and (b[PARTY + i] & 7) == (b[CUR_PARTY] & 7 or 1)]
    rom = None
    for a in args:
        key, _, val = a.partition("=")
        name, _, rest = val.partition(":")
        if key == "slot":
            pass
        elif key == "chars":
            path, _, n = val.rpartition(":")
            other = open(path, "rb").read()
            o = (int(n) - 1) * SLOT
            ob = other[o:o + SLOT]
            b[0:PARTY + 16] = ob[0:PARTY + 16]                     # the characters and who's where
            b[ESPERS:ESPERS + 4] = ob[ESPERS:ESPERS + 4]
            b[SPELLS:DANCES + 1] = ob[SPELLS:DANCES + 1]           # spells, SwdTechs, Blitzes, Lores, Rages, Dances
            party = [i for i in range(16) if b[PARTY + i] & 0x40 and (b[PARTY + i] & 7) == 1]
        elif key == "party":
            party = [who(x) for x in val.split(",") if x != "-"]
            order = [x for x in val.split(",")]
            for i in range(16):
                b[PARTY + i] &= 0x60   # (enabled and row kept; out of every party)
            for k, x in enumerate(order):
                if x != "-":
                    i = who(x)
                    b[PARTY + i] = (b[PARTY + i] & 0x20) | 0xC0 | (k & 3) << 3 | 1
            b[CUR_PARTY] = 1
        elif key == "backrow":
            for i in party:
                b[PARTY + i] &= ~0x20 & 0xFF
            for x in val.split(","):
                if x:
                    b[PARTY + who(x)] |= 0x20
        elif key == "level":
            for i in ([who(name)] if rest else party):
                b[c(i) + 8] = num(rest or name)
        elif key in ("hp", "mp"):
            cur, _, mx = rest.partition("/")
            mx = mx or cur
            o = c(who(name)) + (9 if key == "hp" else 0xD)
            w16(o, num(cur))
            w16(o + 2, num(mx) & 0x3FFF)
        elif key == "name":
            b[c(who(name)) + 2:c(who(name)) + 8] = text(rest)
        elif key == "commands":
            for k, x in enumerate(rest.split(",")[:4]):
                b[c(who(name)) + 0x16 + k] = 0xFF if x == "-" else CMDS.index(x) if x in CMDS else num(x)
        elif key == "esper":
            b[c(who(name)) + 0x1E] = 0xFF if rest == "-" else num(rest)
        elif key == "equip":
            for k, x in enumerate(rest.split(",")[:4]):
                b[c(who(name)) + 0x1F + k] = num(x)
        elif key == "relics":
            for k, x in enumerate(rest.split(",")[:2]):
                b[c(who(name)) + 0x23 + k] = num(x)
        elif key == "status":
            i = who(name)
            b[c(i) + 0x14] = b[c(i) + 0x15] = 0
            for x in rest.split(","):
                if x:
                    b[c(i) + 0x14] |= STATUS1.get(x, 0)
                    b[c(i) + 0x15] |= STATUS4.get(x, 0)
        elif key == "spells":
            whom, what = ([who(name)], rest) if rest else (range(12), name)
            for i in whom:
                if i >= 12:
                    continue
                o = SPELLS + 54 * i
                if what in ("all", "none"):
                    b[o:o + 54] = bytes([0xFF if what == "all" else 0] * 54)
                else:
                    b[o:o + 54] = bytes(54)
                    for x in what.split(","):
                        b[o + num(x)] = 0xFF
        elif key == "espers":
            m = mask(val, 27)
            b[ESPERS:ESPERS + 4] = bytes([m & 0xFF, m >> 8 & 0xFF, m >> 16 & 0xFF, m >> 24 & 0xFF])
        elif key == "items":
            b[ITEMS:ITEMS + 256] = bytes([0xFF] * 256)
            b[QTY:QTY + 256] = bytes(256)
            pairs = [(i, 99) for i in range(255)] if val == "all" else [] if val == "none" else [tuple(num(y) for y in x.split(":")) for x in val.split(",")]
            for k, (item, q) in enumerate(pairs[:256]):
                b[ITEMS + k], b[QTY + k] = item, q
        elif key == "rages":
            n = 256 if val == "all" else 0 if val == "none" else num(val)
            for k in range(32):
                b[RAGES + k] = sum(1 << bit for bit in range(8) if k * 8 + bit < n)
            if val == "all":
                b[RAGES + 31] &= 0x7F   # (255 has no rage: the list's last place is never set)
        elif key == "dances":
            b[DANCES] = mask(val, 8)
        elif key == "lores":
            m = mask(val, 24)
            b[LORES:LORES + 3] = bytes([m & 0xFF, m >> 8 & 0xFF, m >> 16 & 0xFF])
        elif key == "blitzes":
            b[BLITZ] = mask(val, 8)
        elif key == "swdtechs":
            b[SWDTECH] = mask(val, 8)
        elif key == "config":
            for x in val.split(","):
                k, _, v = x.partition("=")
                if k in ("short", "window") and not v:
                    b[CONFIG1] = (b[CONFIG1] & 0x7F) | (0x80 if k == "short" else 0)
                elif k in ("wait", "active"):
                    b[CONFIG1] = (b[CONFIG1] & ~0x08 & 0xFF) | (0x08 if k == "wait" else 0)
                elif k in ("gauge", "nogauge"):
                    b[CONFIG2] = (b[CONFIG2] & 0x7F) | (0x80 if k == "nogauge" else 0)
                elif k in ("memory", "reset"):
                    b[CONFIG2] = (b[CONFIG2] & ~0x40 & 0xFF) | (0x40 if k == "memory" else 0)
                elif k == "speed":
                    b[CONFIG1] = (b[CONFIG1] & 0xF8) | (num(v) - 1 & 7)
                elif k == "window":
                    b[CONFIG2] = (b[CONFIG2] & 0xF0) | (num(v) - 1 & 7)
                else:
                    print("config: what is %s?" % x)
                    return 2
        elif key == "font":
            n = int(val, 16)
            w16(0x1D55 - 0x1600, (n >> 19 & 31) | (n >> 11 & 31) << 5 | (n >> 3 & 31) << 10)
        elif key == "actor":
            b[c(who(name))] = num(rest)
        elif key == "graphic":
            b[c(who(name)) + 1] = num(rest)
        elif key == "rom":
            rom = open(val, "rb").read()
            rom = rom[512:] if len(rom) % 1024 == 512 else rom
        elif key == "guest":
            if rom is None:
                print("guest= needs rom=PATH before it")
                return 2
            n, o = num(rest), c(who(name))
            prop = rom[0x2D7CA0 + 22 * n:0x2D7CA0 + 22 * n + 22]
            b[o] = n
            b[o + 1] = {14: 0x11, 15: 0x10, 16: 0x14, 17: 0x14}.get(n, 0x0A if n >= 18 else b[o + 1])   # (CHAR_GFX: Banon, Leo, the ghost, a moogle)
            b[o + 2:o + 8] = rom[0x0478C0 + 6 * n:0x0478C0 + 6 * n + 6]
            b[o + 0x16:o + 0x1A] = prop[2:6]
            b[o + 0x1E] = 0xFF
            b[o + 0x1F:o + 0x25] = prop[15:21]
            b[o + 0x14] = b[o + 0x15] = 0
        elif key == "gp":
            n = num(val)
            b[GP:GP + 3] = bytes([n & 0xFF, n >> 8 & 0xFF, n >> 16 & 0xFF])
        else:
            print("what is %s?" % a)
            return 2
    w16(SUM, checksum(b))
    sram[at:at + SLOT] = b
    sram[0x1FF0] = slot
    for o in range(0x1FF8, 0x2000, 2):
        sram[o], sram[o + 1] = 0x1B, 0xE4
    open(sys.argv[2], "wb").write(sram)
    names = []
    for k in range(4):
        for i in range(16):
            if b[PARTY + i] & 0x40 and (b[PARTY + i] & 7) == b[CUR_PARTY] and (b[PARTY + i] >> 3 & 3) == k:
                names.append("%s lv %d hp %d" % (CHARS[i] if i < len(CHARS) else "char %d" % i, b[c(i) + 8], b[c(i) + 9] | b[c(i) + 10] << 8))
    print("%s: slot %d, party %s; checksum %04X" % (sys.argv[2], slot, ", ".join(names), checksum(b)))
    return 0


if __name__ == "__main__":
    sys.exit(main())
