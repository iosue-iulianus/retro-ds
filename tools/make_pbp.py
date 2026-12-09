#!/usr/bin/env python3
"""A PlayStation disc as a .pbp (the PSP's eboot), for testing src/disc.c (#40).

Makes a test copy of a disc from its .cue and .bin tracks in the layout
SwanStation (src/common/cd_image_pbp.cpp) and RetroDS read: no encryption,
the tracks' raw 2352-byte sectors in zlib blocks of 16. Test data only:
never shipped; its output is a copy of the player's own disc and stays
outside the repository (scripts/ci/no-game-data.sh refuses it).

    make_pbp.py CUE OUT.pbp [--id SLUS00067] [--title NAME] [--title-image]

--title-image puts the disc inside a PSTITLEIMG, as multi-disc eboots (and
pop-fe's single ones) have it, so the reader's first-disc path is tried.

The file: the PBP header (eight offsets); PARAM.SFO (BOOTABLE 1, CATEGORY
"ME", DISC_ID, TITLE: SwanStation checks the first two); DATA.PSAR: the
PSISOIMG0000 header, its table of contents at +0x800 (A0, A1, A2, then a
10-byte entry per track, times in BCD on the disc's clock: track 1's
pregap isn't in the file, the others' are), the data's place at +0xBFC,
the block table at +0x4000 (32 bytes a block: its place from the data's
start, its size; a block as big as 16 sectors is stored as it is), the
blocks from +0x100000.
"""
import argparse
import os
import re
import struct
import sys
import zlib

SECTOR = 2352
BLOCK_SECTORS = 16
BLOCK = SECTOR * BLOCK_SECTORS
BLOCKS_MAX = 32256
DATA_AT = 0x100000  # the blocks, from the PSISOIMG header
TITLE_IMAGE_AT = 0x8000  # the PSISOIMG inside a PSTITLEIMG


def msf_frames(s):
    m, sec, f = (int(x) for x in s.split(":"))
    return (m * 60 + sec) * 75 + f


def bcd(n):
    return (n // 10) << 4 | n % 10


def bcd_msf(frames):
    return bytes((bcd(frames // 4500), bcd(frames // 75 % 60), bcd(frames % 75)))


def read_cue(path):
    """The tracks: [file, number, audio, {index: frames into its file}]"""
    tracks, file = [], None
    for line in open(path, encoding="latin-1"):
        line = line.strip()
        m = re.match(r'FILE\s+"?(.*?)"?\s+\w+$', line, re.I)
        if m:
            file = os.path.join(os.path.dirname(path), m.group(1))
            continue
        m = re.match(r"TRACK\s+(\d+)\s+(\S+)", line, re.I)
        if m:
            mode = m.group(2).upper()
            if mode not in ("MODE2/2352", "MODE1/2352", "AUDIO"):
                sys.exit("make_pbp: track %s is %s: only 2352-byte sectors" % (m.group(1), mode))
            tracks.append([file, int(m.group(1)), mode == "AUDIO", {}])
            continue
        m = re.match(r"INDEX\s+(\d+)\s+(\S+)", line, re.I)
        if m and tracks:
            tracks[-1][3][int(m.group(1))] = msf_frames(m.group(2))
    if not tracks or tracks[0][2]:
        sys.exit("make_pbp: no data track first in " + path)
    return tracks


def sfo(entries):
    """PARAM.SFO from (key, value) pairs, keys in order"""
    keys, data, index = b"", b"", b""
    for key, value in entries:
        if isinstance(value, int):
            raw, fmt, size, room = struct.pack("<I", value), 0x0404, 4, 4
        else:
            raw = value.encode() + b"\0"
            fmt, size = 0x0204, len(raw)
            room = (size + 3) & ~3
            raw = raw.ljust(room, b"\0")
        index += struct.pack("<HHIII", len(keys), fmt, size, room, len(data))
        keys += key.encode() + b"\0"
        data += raw
    keys = keys.ljust((len(keys) + 3) & ~3, b"\0")
    keyAt = 20 + len(index)
    return struct.pack("<4sIIII", b"\0PSF", 0x0101, keyAt, keyAt + len(keys), len(entries)) + index + keys + data


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("cue")
    ap.add_argument("out")
    ap.add_argument("--id", default="SLUS00000", help="DISC_ID in PARAM.SFO")
    ap.add_argument("--title", default=None)
    ap.add_argument("--title-image", action="store_true")
    a = ap.parse_args()
    tracks = read_cue(a.cue)
    if tracks[0][3].get(0, 0) or tracks[0][3].get(1, 0):
        sys.exit("make_pbp: track 1 must start its file (INDEX 01 00:00:00)")

    # where each track's file starts in the sectors as stored (one after
    # another), and each track's pregap and data on the disc's clock (+150)
    files, at = [], 0
    for t in tracks:
        if not files or files[-1][0] != t[0]:
            files.append((t[0], at))
            at += os.path.getsize(t[0]) // SECTOR
    total = at
    starts = dict(files)
    toc = []
    for t in tracks:
        base = starts[t[0]]
        one = base + t[3][1]
        zero = base + t[3].get(0, t[3][1])
        if t[1] == 1:
            zero, one = -150, 0
        toc.append((0x01 if t[2] else 0x41, bcd(t[1]), bcd_msf(zero + 150), bcd_msf(one + 150)))
    if (total + BLOCK_SECTORS - 1) // BLOCK_SECTORS > BLOCKS_MAX:
        sys.exit("make_pbp: the disc is too big for one PSISOIMG")

    entry = lambda kind, point, pre, user: bytes((kind, 0, point)) + pre + b"\0" + user
    tocBytes = entry(0x41, 0xA0, b"\0\0\0", bytes((1, 0x20, 0)))
    tocBytes += entry(toc[-1][0], 0xA1, b"\0\0\0", bytes((bcd(len(tracks)), 0, 0)))
    tocBytes += entry(0x41, 0xA2, b"\0\0\0", bcd_msf(total + 150))
    for kind, point, pre, user in toc:
        tocBytes += entry(kind, point, pre, user)

    title = a.title or os.path.splitext(os.path.basename(a.cue))[0]
    param = sfo([("BOOTABLE", 1), ("CATEGORY", "ME"), ("DISC_ID", a.id), ("TITLE", title)])
    psarAt = (0x28 + len(param) + 15) & ~15
    isoAt = psarAt + (TITLE_IMAGE_AT if a.title_image else 0)
    header = struct.pack("<4sI8I", b"\0PBP", 0x10000, 0x28, *([psarAt] * 7))

    with open(a.out, "wb") as out:
        out.write(header + param)
        if a.title_image:
            out.seek(psarAt)
            out.write(b"PSTITLEIMG000000")
            out.seek(psarAt + 0x200)
            out.write(struct.pack("<I", TITLE_IMAGE_AT))
        out.seek(isoAt)
        out.write(b"PSISOIMG0000")
        out.seek(isoAt + 0x400)
        out.write(("_%s_%s" % (a.id[:4], a.id[4:])).encode())
        out.seek(isoAt + 0x800)
        out.write(tocBytes)
        out.seek(isoAt + 0xBFC)
        out.write(struct.pack("<I", DATA_AT))

        table, place = b"", 0
        out.seek(isoAt + DATA_AT)
        pending = b""
        sources = [open(f, "rb") for f, _ in files]
        try:
            def blocks():
                nonlocal pending
                for src in sources:
                    while True:
                        chunk = src.read(BLOCK - len(pending))
                        if not chunk:
                            break
                        pending += chunk
                        if len(pending) == BLOCK:
                            yield pending
                            pending = b""
                if pending:
                    yield pending.ljust(BLOCK, b"\0")

            for raw in blocks():
                z = zlib.compressobj(9, zlib.DEFLATED, -15)
                packed = z.compress(raw) + z.flush()
                if len(packed) >= BLOCK:
                    packed = raw
                out.write(packed)
                table += struct.pack("<IHH16sQ", place, len(packed), 1, b"\0" * 16, 0)
                place += len(packed)
        finally:
            for src in sources:
                src.close()
        out.seek(isoAt + 0x4000)
        out.write(table)
    print("%s: %d sectors, %d tracks, %d blocks" % (a.out, total, len(tracks), len(table) // 32))


if __name__ == "__main__":
    main()
