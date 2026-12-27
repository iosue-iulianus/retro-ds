"""Made-up Dreamcast discs for the game list's cases (#192): a folder of N, as
.gdi (a folder each, with its three tracks) or .chd (chdman's, from the .gdi).
Nothing of a real game's: a header with a made-up product number, "T0001N"
(six letters, as many real ones are), and no program. Beside them a .zip with
no game in it, and for the third disc a patch, by its name."""
import os
import subprocess
import tempfile
import zipfile
from concurrent.futures import ThreadPoolExecutor

SHEET = "3\n1 0 4 2352 track01.bin 0\n2 450 0 2352 track02.raw 0\n3 45000 4 2352 track03.bin 0\n"


def sector(data):
    return b"\0" + b"\xff" * 10 + b"\0" + b"\0\2\0\1" + data.ljust(2048, b"\0") + b"\0" * 288


def header(i):
    h = bytearray(b" " * 256)
    for at, text in ((0, "SEGA SEGAKATANA"), (0x20, "0000 GD-ROM1/1"), (0x40, "T%04dN" % i), (0x50, "20261227"), (0x80, "TEST DISC %d" % i)):
        h[at:at + len(text)] = text.encode()
    return bytes(h)


def gdi(folder, name, i):
    os.makedirs(folder, exist_ok=True)
    for f, data in (("track01.bin", sector(b"")), ("track02.raw", b"\0" * 2352), ("track03.bin", sector(header(i)) + sector(b"") * 3)):
        with open(os.path.join(folder, f), "wb") as out:
            out.write(data)
    sheet = os.path.join(folder, name + ".gdi")
    with open(sheet, "w") as out:
        out.write(SHEET)
    return sheet


def make(folder, form, n):
    """the folder made, with n discs ("gdi" or "chd"); left as it is when it's there (a case's second start)"""
    if os.path.isdir(folder):
        return
    os.makedirs(folder)
    names = ["Test disc %03d (USA)" % (i + 1) for i in range(n)]
    if form == "gdi":
        for i, name in enumerate(names):
            gdi(os.path.join(folder, name), name, i + 1)
    else:
        with tempfile.TemporaryDirectory() as tmp:
            def chd(i):
                sheet = gdi(os.path.join(tmp, names[i]), names[i], i + 1)
                subprocess.run(["chdman", "createcd", "-np", "1", "-i", sheet, "-o", os.path.join(folder, names[i] + ".chd")], check=True, capture_output=True)
            with ThreadPoolExecutor(4) as ex:
                list(ex.map(chd, range(n)))
    third = os.path.join(folder, names[2], names[2]) if form == "gdi" else os.path.join(folder, names[2])
    with open(third + ".ips", "wb") as f:
        f.write(b"PATCHEOF")
    with zipfile.ZipFile(os.path.join(folder, "Not a game.zip"), "w") as z:
        z.writestr("readme.txt", "No game in here (RetroDS's test).\n")
