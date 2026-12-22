"""RetroAchievements' checks (tools/check_games.py runs them), in a file of
their own so that a change here runs their own cases, not every game's
(tools/regress_changed.py, #215).

RetroAchievements (src/ra_game.c; any of the SNES ROMs, and --sotn: the
PlayStation core and BIOS beside the repo, ../cores, ../scph5501.bin):
  rahash     each game's hash as this script works it out on its own:
             rcheevos' (rhash): MD5 of the ROM without a copier header; of a
             disc's boot program's name and the program (rc_hash_psx)
  ramap      SMW: memory as the achievements address it against the
             game's (work RAM below and above $8000, bank $7F, save RAM,
             the end of the map); SotN: its RAM, the scratchpad as zeros
  raunlock   rcheevos' client on an offline server with RetroDS's own
             check sets (tools/ra/*-check.json): each achievement unlocks
             on the frame after its memory changes, none before; SotN's
             also from the game's room count between two states
  raset      the real sets (test-data/retroachievements, fetched Dec 3,
             2026), offline: every official achievement loaded, none
             disabled (each address inside the map), and between the test
             states exactly the unlocks the states' memory gives (Super
             Metroid's energy tank and Super Missiles, A Link to the
             Past's Bombos; none for the others)
"""
import os
import re

import check_lib as lib
from check_lib import BIOS_DIR, PSX_CORE, REPO, harness, report


SOTN_HASH = "bf7e0e90d8e8d5738c7332bc6af666da"  # SotN (USA): rcheevos v12.5.0's own rc_hash_psx, Dec 3, 2026


def ra_snes_hash(rom):
    """rcheevos' SNES hash: MD5 of the ROM without a 512-byte copier header."""
    import hashlib
    import zipfile
    if rom.lower().endswith(".zip"):
        with zipfile.ZipFile(rom) as z:
            b = z.read(z.namelist()[0])
    else:
        b = open(rom, "rb").read()
    if len(b) % 1024 == 512:
        b = b[512:]
    return hashlib.md5(b).hexdigest()


def ra_psx_hash(cue):
    """rcheevos' rc_hash_psx, worked out here from the disc: the cue's first
    data track, ISO 9660's root, SYSTEM.CNF's BOOT line, then MD5 of the boot
    file's name and its PS-X EXE size (+ the 2048-byte header) of data."""
    import hashlib
    text = open(cue).read()
    m = re.search(r'FILE\s+"([^"]+)"[^\n]*\n\s*TRACK\s+\d+\s+MODE2/2352', text)
    f = open(os.path.join(os.path.dirname(cue), m.group(1)), "rb")

    def sector(lba):
        f.seek(lba * 2352 + 24)
        return f.read(2048)

    def find(lba, size, name):
        for k in range(0, size, 2048):
            sec, at = sector(lba + k // 2048), 0
            while at < 2048 and sec[at]:
                n = sec[at + 32]
                if sec[at + 33:at + 33 + n].decode("latin-1").split(";")[0].upper() == name.upper():
                    return int.from_bytes(sec[at + 2:at + 6], "little"), int.from_bytes(sec[at + 10:at + 14], "little")
                at += sec[at]
        return None

    pvd = sector(16)
    root = (int.from_bytes(pvd[158:162], "little"), int.from_bytes(pvd[166:170], "little"))
    cnf = find(*root, "SYSTEM.CNF")
    boot = re.search(rb"^BOOT\s*=\s*(?:cdrom:)?\\*([^\s;]+)", sector(cnf[0]), re.M).group(1).decode()
    where = root
    for part in boot.split("\\"):
        where = find(*where, part)
    first = sector(where[0])
    size = int.from_bytes(first[28:32], "little") + 2048 if first[:7] == b"PS-X EX" else where[1]
    data = b"".join(sector(where[0] + i) for i in range((size + 2047) // 2048))[:size]
    return hashlib.md5(boot.encode() + data).hexdigest()


def ra_hash(roms, data, out):
    for tag, rom in roms:
        if tag == "sotn":
            if not os.path.exists(PSX_CORE):
                report("rahash", False, "no PlayStation core at %s" % PSX_CORE)
                continue
            want = ra_psx_hash(rom)
            got = harness(rom, out, ["ra hash"], "hash-" + tag, core=PSX_CORE, env={"RETRODS_BIOS_DIR": BIOS_DIR})
            known = " (rcheevos' own: %s)" % ("same" if want == SOTN_HASH else "DIFFERENT, " + SOTN_HASH)
        else:
            want, known = ra_snes_hash(rom), ""
            got = harness(rom, out, ["ra hash"], "hash-" + tag)
        m = re.search(r"ra hash (\S+)", got)
        h = m.group(1) if m else "?"
        report("rahash", h == want and (tag != "sotn" or want == SOTN_HASH), "%s: %s, this script %s%s" % (tag, h, want, known))


def peeks(text, cmd):
    return {int(a, 16): bytes.fromhex(b.split("(")[0]) for a, b in re.findall(cmd + r" ([0-9A-F]+):((?: [0-9A-F]{2})*)", text)}


SMW_SAVE = "harness-saves.srm"


def ra_map_smw(rom, data, out):
    """SMW: RetroAchievements' addresses against the game's own: work RAM at 0
    ($7E0000 on, $7F0000 from $10000), save RAM from $20000."""
    smw = os.path.join(data, "super-mario-world")
    srm = open(os.path.join(smw, SMW_SAVE), "rb").read()
    wram = [0x0000, 0x0DBF, 0x7FF0, 0x8000, 0xC800, 0xFFF8, 0x10000, 0x1837B, 0x1FFF0]
    sram = [0x00, 0x14, 0x20, len(srm) - 16]
    # (the save first: a state brings its own save RAM)
    lines = ["ra peek %X 16" % (0x20000 + o) for o in sram]
    lines += ["ra peek %X 16" % (0x20000 + len(srm)), "ra peek 9FFF8 16"]
    lines += ["load " + os.path.join(smw, "harness-yi2-midway-five-coins.state"), "wait 2"]
    for a in wram:
        lines += ["peek %06X 16" % (0x7E0000 + a), "ra peek %X 16" % a]
    text = harness(rom, out, lines, "map", env={"RETRODS_SAVE": os.path.join(smw, SMW_SAVE)})
    game, ra = peeks(text, "\npeek"), peeks(text, "ra peek")
    bad = ["$%X" % a for a in wram if ra.get(a) != game.get(0x7E0000 + a) or len(ra.get(a, b"")) != 16]
    report("ramap", not bad, "work RAM, %d places (to $1FFFF, bank $7F at $10000)%s" % (len(wram), ": differ at " + ", ".join(bad) if bad else ""))
    bad = ["$%X" % o for o in sram if ra.get(0x20000 + o) != srm[o:o + 16]]
    past = ra.get(0x20000 + len(srm)) == bytes(16)
    end = "8 past the map" in re.search(r"ra peek 09FFF8:[^\n]*", text).group(0)
    report("ramap", not bad and past and end, "save RAM at $20000 as the .srm%s; past its %d bytes zeros %s; the map ends at $A0000 %s" % (
        ": differs at " + ", ".join(bad) if bad else "", len(srm), "yes" if past else "NO", "yes" if end else "NO"))


def unlocks(text):
    return [(int(i), int(f)) for i, f in re.findall(r"ra: unlocked (\d+) .* at frame (\d+)", text)]


def ra_unlock_smw(rom, data, out):
    """SMW's check set: each region's achievement unlocks the frame after its
    byte is written (none before), and Five coins from the game's own coin
    count between two states."""
    smw = os.path.join(data, "super-mario-world")
    lines = ["load " + os.path.join(smw, "harness-yi2-start.state"),
             "ra load " + os.path.join(REPO, "tools", "ra", "smw-check.json"), "wait 10", "frame",
             "poke 7E0DBF 1 5A", "wait 2", "poke 7EC800 1 5A", "wait 2", "poke 7FFFF0 1 5A", "wait 2",
             "sram 14 5A", "wait 2", "poke 7EFFFF 1 5A", "poke 7F0000 1 A5", "wait 2",
             "load " + os.path.join(smw, "harness-yi2-start.state"), "wait 2",
             "load " + os.path.join(smw, "harness-yi2-midway-five-coins.state"), "wait 2", "ra list"]
    text = harness(rom, out, lines, "unlock", env={"RETRODS_SAVE": os.path.join(smw, SMW_SAVE)})
    start = int(re.search(r"frame (\d+)", text).group(1))
    got = unlocks(text)
    want = [(1, start + 1), (2, start + 3), (3, start + 5), (4, start + 7), (5, start + 9)]
    coins = [f for i, f in got if i == 6]
    ok = got[:5] == want and len(got) == 6 and coins and coins[0] > want[-1][1]
    report("raunlock", ok, "smw: %s (want %s, then 6 after the five-coin state)%s" % (
        got, want, "" if "ra: load: ok" in text else "; the set didn't load"))


def ra_sotn(cue, data, out):
    if not os.path.exists(PSX_CORE):
        report("ramap", False, "no PlayStation core at %s" % PSX_CORE)
        return
    sotn = os.path.join(data, "symphony-of-the-night")
    env = {"RETRODS_BIOS_DIR": BIOS_DIR}
    places = [0x0, 0x1000, 0x3C760, 0x974A0, 0x100000, 0x1FFFF0]
    lines = ["load " + os.path.join(sotn, "duo-auto-2026-11-25-first-save.state"), "wait 2"]
    for a in places:
        lines += ["peek %08X 16" % (0x80000000 + a), "ra peek %X 16" % a]
    lines += ["ra peek 200000 16", "ra peek 2003F8 16"]
    text = harness(cue, os.path.join(out, "map"), lines, "map", env=env, core=PSX_CORE)
    game, ra = peeks(text, "\npeek"), peeks(text, "ra peek")
    bad = ["$%X" % a for a in places if ra.get(a) != game.get(0x80000000 + a) or len(ra.get(a, b"")) != 16]
    pad = ra.get(0x200000) == bytes(16) and "8 past the map" in text
    report("ramap", not bad and pad, "sotn: RAM at %d places%s; the scratchpad zeros to $2003FF %s" % (
        len(places), ": differ at " + ", ".join(bad) if bad else "", "yes" if pad else "NO"))
    lines = ["load " + os.path.join(sotn, "duo-auto-2026-11-25-first-save.state"),
             "ra load " + os.path.join(REPO, "tools", "ra", "sotn-check.json"), "wait 5", "frame",
             "poke 80001000 1 5A", "wait 2", "poke 801FFFF0 1 5A", "wait 2",
             "poke 80100000 1 78", "poke 80100001 1 56", "poke 80100002 1 34", "poke 80100003 1 12", "wait 2",
             "load " + os.path.join(sotn, "duo-auto-2026-11-25-86rooms.state"), "wait 2", "ra list"]
    text = harness(cue, os.path.join(out, "unlock"), lines, "unlock", env=env, core=PSX_CORE)
    start = int(re.search(r"frame (\d+)", text).group(1))
    got = unlocks(text)
    want = [(1, start + 1), (2, start + 3), (3, start + 5)]
    ok = got[:3] == want and len(got) == 4 and got[3][0] == 4 and "game completed" in text
    report("raunlock", ok, "sotn: %s (want %s, then 4 from the room count)" % (got, want))


# the real sets' runs: the states in order (180 frames each) and the unlocks
# expected between them (ids; the server's own "Warning" entries aside)
RA_SETS = {
    "smw": ("super-mario-world", ["harness-new-game-overworld", "harness-yi2-start", "harness-yi2-midway-five-coins",
                                  "harness-overworld-yi2-beaten", "harness-roy-castle-start", "harness-all-exits-overworld"],
            "harness-saves.srm", set()),
    "sm": ("super-metroid", ["crateria-ship", "duo-auto-2026-11-21", "duo-auto-2026-11-22-0236"], None,
           {647, 1825}),  # Revitalizing (an energy tank: 99 to 199), I'm Super (Super Missiles: 0 to 5)
    "alttp": ("a-link-to-the-past", ["harness-opening-rain-outside", "harness-castle-house", "harness-pendants-outside",
                                     "harness-eastern-palace-entrance", "harness-dw-pyramid-free"], "harness-pendants.srm",
              {2355}),  # Ring of Fire: Bombos ($7EF347), read above $8000
    "sotn": ("symphony-of-the-night", ["duo-auto-2026-11-25-first-save", "duo-auto-2026-11-25-86rooms"], None, set()),
}


def ra_set(roms, data, out):
    import json
    for tag, rom in roms:
        folder, states, save, want = RA_SETS[tag]
        path = os.path.join(data, "retroachievements", tag + "-2026-12-03.json")
        if not os.path.exists(path):
            print("%-9s skip (no %s)" % ("raset", path))
            continue
        sets = json.load(open(path))["Sets"]
        official = sum(1 for st in sets for a in st["Achievements"] if a["Flags"] == 3 and a["ID"] < 101000001)
        lines = ["ra load " + path]
        for st in states:
            lines += ["load " + os.path.join(data, folder, st + ".state"), "wait 180"]
        lines.append("ra list")
        env = {"RETRODS_SAVE": os.path.join(data, folder, save)} if save else {}
        core = lib.CORE
        if tag == "sotn":
            env["RETRODS_BIOS_DIR"], core = BIOS_DIR, PSX_CORE
        text = harness(rom, os.path.join(out, tag), lines, "set", env=env, core=core)
        listed = [(int(i), st) for i, st in re.findall(r'^ra: (\d+) ".*" (inactive|active|unlocked|disabled)', text, re.M)]
        listed = [x for x in listed if x[0] < 101000001]
        disabled = [i for i, st in listed if st == "disabled"]
        got = {i for i, _ in unlocks(text) if i < 101000001}
        ok = "ra: load: ok" in text and len(listed) == official and not disabled and got == want
        report("raset", ok, "%s: %d of %d official loaded, %d disabled, unlocked %s (want %s)" % (
            tag, len(listed), official, len(disabled), sorted(got), sorted(want)))


CHECKS = {
    "rahash": ("ra", ra_hash),
    "ramap": ("smw", ra_map_smw),
    "raunlock": ("smw", ra_unlock_smw),
    "raset": ("ra", ra_set),
}
