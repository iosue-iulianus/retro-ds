#!/usr/bin/env python3
"""Which picture of a printed disc or cartridge belongs to which game (#267): the table
RetroDS asks the LaunchBox Games Database's picture server with, assets/launchbox.table.
No pictures: a device fetches each of its games' once and keeps it (src/gamepic.c).

    tools/make_launchbox.py --metadata Metadata.zip   LaunchBox's public list
                                                      (gamesdb.launchbox-app.com/Metadata.zip, made daily)
    tools/make_launchbox.py --find "NAME.sfc"         what a file of that name gets (snes, psx, dreamcast or xbox
                                                      with --system)

A game is found by its file's name, as RetroDS's list has it: `name` below, the same in
src/gamepic.c. A row, sorted by its key: u64 key (FNV-1a of "system:name", "|2" after it for a
second disc that has a picture of its own), u8 what (bits 0 and 1: the release, 0 American, 1
European, 2 Japanese; bit 2: a .jpg; bit 3: its name starts "r2_"), the picture's name (a UUID's
16 bytes). Before them "RDSLBX1\\0" and u32 how many; all of it little-endian.
"""
import argparse
import collections
import os
import re
import struct
import sys
import unicodedata
import xml.etree.ElementTree as ET
import zipfile

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
OUT = os.path.join(ROOT, "assets", "launchbox.table")
MAGIC = b"RDSLBX1\0"
SYSTEMS = {"Super Nintendo Entertainment System": "snes", "Sony Playstation": "psx", "Sega Dreamcast": "dreamcast", "Microsoft Xbox": "xbox"}
XBOX = ("ESPN NFL 2K5",)   # (the Xbox games RetroDS starts, in RetroDX: #277)
REGION = {"North America": 0, "United States": 0, "Canada": 0, "World": 0, None: 0,
          "Europe": 1, "United Kingdom": 1, "Germany": 1, "France": 1, "Spain": 1, "Italy": 1, "Australia": 1, "Oceania": 1, "Sweden": 1, "The Netherlands": 1,
          "Russia": 1, "Japan": 2, "Korea": 2, "Asia": 2, "China": 2}
FIRST = ("North America", "United States", "Europe", "Japan")   # (before a country's own, or none said)
# the pictures of a set's discs, told apart by eye (the list doesn't say which is which)
DISCS = {("dreamcast", "Resident Evil 2", 1): "96bb44a7-dfac-4552-92b0-c60f6124884e.png",          # Leon
         ("dreamcast", "Resident Evil 2", 2): "54a2a891-b3c9-4467-a917-ff7f799316bc.png",          # Claire
         ("dreamcast", "Resident Evil Code: Veronica", 1): "464ec14a-a5ee-41d8-8240-a9f968960b27.png",
         ("dreamcast", "Resident Evil Code: Veronica", 2): "f88c3fd1-d28d-4ce8-980b-44ec88e2da6a.png",
         ("dreamcast", "Skies of Arcadia", 1): "00766ce0-4dd6-45ac-ae04-3888b5e1af14.png",
         ("dreamcast", "Skies of Arcadia", 2): "58694b44-66f4-4773-8eca-5e3f21eeab17.png"}


def name(s):
    """a game's name as both sides write it: no tags, no version, no accents, no articles, only letters and digits"""
    s = re.split(r"[(\[]", s, maxsplit=1)[0]
    s = re.sub(r"\s+v\d[\d.]*\s*$", "", s)
    s = s.replace("'", "").encode("utf-8")
    words = re.findall(rb"[a-z0-9]+", bytes(c for c in s.lower() if c < 128))
    return b"".join(w for w in words if w not in (b"the", b"a", b"an", b"and")).decode()


def key(system, n, disc=1):
    h = 0xcbf29ce484222325
    for c in ("%s:%s%s" % (system, n, "|%d" % disc if disc > 1 else "")).encode():
        h = (h ^ c) * 0x100000001b3 & 0xffffffffffffffff
    return h


def read(path):
    """each game of the systems: its names and its pictures"""
    games, names, pictures = {}, collections.defaultdict(list), collections.defaultdict(list)
    with zipfile.ZipFile(path).open("Metadata.xml") as f:
        it = ET.iterparse(f, events=("start", "end"))
        root = next(it)[1]
        for ev, e in it:
            if ev == "end" and e.tag in ("Game", "GameImage", "GameAlternateName"):
                d = {c.tag: c.text for c in e}
                i = d.get("DatabaseID")
                if e.tag == "Game" and d.get("Platform") in SYSTEMS and (d["Platform"] != "Microsoft Xbox" or d["Name"] in XBOX):
                    games[i] = SYSTEMS[d["Platform"]]
                    names[i].insert(0, d["Name"])
                elif e.tag == "GameAlternateName" and d.get("AlternateName"):
                    names[i].append(d["AlternateName"])
                elif e.tag == "GameImage" and d.get("Type") in ("Disc", "Cart - Front", "Fanart - Cart - Front"):
                    pictures[i].append((d["Type"], d.get("Region"), d["FileName"]))
                root.clear()
    return games, names, pictures


def best(system, pics, kept=()):
    """a picture for each release. A disc: a scan. A cartridge: the American one only (the label's slot is
    that console's), a photo before one put together by a fan; .png first (its outline is clear); of equals the
    one the table has (`kept`): LaunchBox's list has them in another order every day"""
    out = {}
    for region in (0, 1, 2):
        if system == "snes" and region:
            continue
        kinds = ("Cart - Front", "Fanart - Cart - Front") if system == "snes" else ("Disc",)
        those = [(f.endswith(".jpg"), kinds.index(t), r not in FIRST, f not in kept, k, f) for k, (t, r, f) in enumerate(pics)
                 if t in kinds and REGION.get(r, 0 if system != "snes" else -1) == region and re.fullmatch(r"(r2_)?[0-9a-f-]{36}\.(png|jpg)", f)]
        if those:
            out[region] = min(those)[-1]
    return out


def row(k, region, f):
    return struct.pack("<QB", k, region | (4 if f.endswith(".jpg") else 0) | (8 if f.startswith("r2_") else 0)) + bytes.fromhex(f.removeprefix("r2_")[:36].replace("-", ""))


def make(path):
    games, names, pictures = read(path)
    kept = set(table().values()) - {f for (_, _, disc), f in DISCS.items() if disc > 1}   # (a later disc's is that disc's alone)
    rows, taken = {}, {}
    for (system, n, disc), f in DISCS.items():
        rows[(key(system, name(n), disc), 0)] = f
    for rank in (0, 1):   # (every game's own name before anyone's other names)
        for i, system in games.items():
            found = best(system, pictures.get(i, []), kept)
            for n in names[i][:1] if rank == 0 else names[i][1:]:
                for v in {name(n), name("".join(c for c in unicodedata.normalize("NFD", n) if not unicodedata.combining(c)))}:
                    if len(v) < 2 or taken.setdefault((system, v), i) != i:
                        continue
                    for region, f in found.items():
                        rows.setdefault((key(system, v), region), f)
    data = b"".join(row(k, r, f) for (k, r), f in sorted(rows.items()))
    with open(OUT, "wb") as out:
        out.write(MAGIC + struct.pack("<I", len(rows)) + data)
    print("%d rows, %d KB; games with one: %s" % (len(rows), os.path.getsize(OUT) // 1024,
          ", ".join("%s %d of %d" % (s, sum(bool(best(s, pictures.get(i, []))) for i in games if games[i] == s), sum(g == s for g in games.values())) for s in SYSTEMS.values())))


def table():
    b = open(OUT, "rb").read()
    assert b[:8] == MAGIC and len(b) == 12 + 25 * struct.unpack("<I", b[8:12])[0]
    out = {}
    for at in range(12, len(b), 25):
        k, what = struct.unpack("<QB", b[at:at + 9])
        h = b[at + 9:at + 25].hex()
        out[(k, what & 3)] = ("r2_" if what & 8 else "") + "-".join((h[:8], h[8:12], h[12:16], h[16:20], h[20:])) + (".jpg" if what & 4 else ".png")
    return out


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--metadata")
    ap.add_argument("--find", nargs="*")
    ap.add_argument("--system", default="snes")
    a = ap.parse_args()
    if a.metadata:
        make(a.metadata)
    t = table()
    for f in a.find or []:
        n = name(os.path.basename(f))
        disc = re.search(r"\((?:Disc|Disk|CD) (\d)", f)
        print("%-60s %s %s" % (f, n, {r: t.get((key(a.system, n, int(disc[1]) if disc else 1), r)) or t.get((key(a.system, n), r)) for r in (0, 1, 2)}))


if __name__ == "__main__":
    main()
