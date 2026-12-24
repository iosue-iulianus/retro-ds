"""A PlayStation or Dreamcast disc for the mapping kit (#226), read where the
owner keeps it: its files, and the program it boots with the address that
program runs at. Nothing is written anywhere. (The app's own reader is
src/disc.c; this one gives the same codes.)

A .cue with its .bin, a .gdi with its tracks, or a plain .iso. Not a .chd or a
.pbp: those are packed, and the kit only looks."""
import os
import re
import struct
import zlib


class DiscError(Exception):
    pass


class Track:
    def __init__(self, path, start, sector, skip, offset=0):
        self.path, self.start, self.sector, self.skip, self.offset = path, start, sector, skip, offset
        self.count = max(0, os.path.getsize(path) - offset) // sector if os.path.exists(path) else 0


def _cue_tracks(path):
    """the first data track of a .cue: (file, sector's size, where its 2048 bytes begin)"""
    folder, file, out = os.path.dirname(os.path.abspath(path)), None, []
    for line in open(path, errors="replace"):
        m = re.match(r'\s*FILE\s+(?:"([^"]+)"|(\S+))', line)
        if m:
            file = os.path.join(folder, m[1] or m[2])
        m = re.match(r"\s*TRACK\s+\d+\s+(\S+)", line)
        if m and file and not out:
            kind = m[1].upper()
            sizes = {"MODE2/2352": (2352, 24), "MODE1/2352": (2352, 16), "MODE1/2048": (2048, 0), "MODE2/2336": (2336, 8)}
            if kind in sizes:
                out.append(Track(file, 0, *sizes[kind]))
    return out


def _gdi_tracks(path):
    """a .gdi's data tracks: track, start, type (4: data), sector's size, file, offset"""
    folder, out = os.path.dirname(os.path.abspath(path)), []
    for line in open(path, errors="replace"):
        m = re.match(r'\s*(\d+)\s+(\d+)\s+(\d+)\s+(\d+)\s+(?:"([^"]+)"|(\S+))\s+(\d+)', line)
        if m and int(m[3]) == 4 and int(m[4]) in (2352, 2048):
            out.append(Track(os.path.join(folder, m[5] or m[6]), int(m[2]), int(m[4]), 16 if int(m[4]) == 2352 else 0, int(m[7])))
    return out


class Disc:
    def __init__(self, path):
        self.path = path
        ext = path.rsplit(".", 1)[-1].lower()
        if not os.path.exists(path):
            raise DiscError("no disc %s" % path)
        if ext == "cue":
            self.tracks, self.first = _cue_tracks(path), 0
        elif ext == "gdi":
            # (the game is in the high-density area, from sector 45000)
            self.tracks = [t for t in _gdi_tracks(path) if t.start >= 45000]
            self.first = self.tracks[0].start if self.tracks else 0
        elif ext == "iso":
            self.tracks, self.first = [Track(path, 0, 2048, 0)], 0
        else:
            raise DiscError("%s: the kit reads a .cue, a .gdi or an .iso (a .chd or .pbp is packed: point it at the disc it was made from)" % path)
        self.tracks = [t for t in self.tracks if t.count]
        if not self.tracks:
            raise DiscError("%s: no data track found beside it" % path)
        self.dreamcast = ext == "gdi"
        self._files = None

    def sector(self, lba, count=1):
        """count sectors' 2048 bytes each, from sector lba of the disc"""
        out = bytearray()
        for n in range(lba, lba + count):
            t = next((t for t in self.tracks if t.start <= n < t.start + t.count), None)
            if t is None:
                raise DiscError("%s: sector %d is in none of its data tracks" % (self.path, n))
            with open(t.path, "rb") as f:
                f.seek(t.offset + (n - t.start) * t.sector + t.skip)
                out += f.read(2048)
        return bytes(out)

    def _directory(self, lba, size, prefix, out, depth=0):
        data = self.sector(lba, (size + 2047) // 2048)
        at = 0
        while at < size:
            n = data[at]
            if n < 34:   # (the rest of this sector is empty)
                at = (at // 2048 + 1) * 2048
                continue
            where, length = struct.unpack_from("<I", data, at + 2)[0], struct.unpack_from("<I", data, at + 10)[0]
            name = data[at + 33:at + 33 + data[at + 32]]
            if name not in (b"\x00", b"\x01"):
                text = name.decode("latin-1").split(";")[0]
                if data[at + 25] & 2:
                    if depth < 8:
                        self._directory(where, length, prefix + text + "/", out, depth + 1)
                else:
                    out.append((prefix + text, where, length))
            at += n

    def files(self):
        """[(path, sector, size)] of every file, as the disc's own table lists them"""
        if self._files is None:
            pvd = self.sector(self.first + 16)
            if pvd[0] != 1 or pvd[1:6] != b"CD001":
                raise DiscError("%s: no table of files where one should be" % self.path)
            root = pvd[156:190]
            self._pvd, self._files = pvd, []
            self._directory(struct.unpack_from("<I", root, 2)[0], struct.unpack_from("<I", root, 10)[0], "", self._files)
        return self._files

    def find(self, path):
        want = path.replace("\\", "/").strip("/").upper()
        for f in self.files():
            if f[0].upper() == want:
                return f
        raise DiscError("%s: no file %s on it" % (self.path, path))

    def read(self, path, most=None):
        """a file's bytes (most: only its beginning)"""
        _, lba, size = self.find(path)
        if most is not None:
            size = min(size, most)
        return self.sector(lba, (size + 2047) // 2048)[:size]

    def header(self):
        """a Dreamcast disc's first 256 bytes (IP.BIN's)"""
        head = self.sector(self.first)[:256]
        if head[:15] != b"SEGA SEGAKATANA":
            raise DiscError("%s: not a Dreamcast disc's header" % self.path)
        return head

    def code(self):
        """the game's code, as src/disc.c's disc_code gives it: "SLUS-00067", "T-1204N" """
        if self.dreamcast:
            head = self.header()
            code = "".join(chr(c) for c in head[0x40:0x4A] if chr(c).isalnum() and c < 128 or c == 0x2D) or "%08X" % zlib.crc32(head)
            n = head[0x2B] - 0x30 if 0x31 <= head[0x2B] <= 0x39 and head[0x2C] == 0x2F else 1
            return "%s-%d" % (code[:10], n) if n > 1 else code
        boot = self._psx_boot_name()
        name = re.split(r"[\\:/]", boot)[-1] if boot else ""
        code = name.replace(".", "").replace("_", "-").upper()
        if len(code) >= 6 and "-" in code and code != "PSXEXE":
            return code
        self.files()
        return "%08X" % zlib.crc32(self._pvd)

    def _psx_boot_name(self):
        try:
            cnf = self.read("SYSTEM.CNF", 2048).decode("latin-1")
        except DiscError:
            return ""
        m = re.search(r"^\s*BOOT\s*=\s*(?:cdrom:)?\\*([^\s;]+)", cnf, re.M)
        return m[1] if m else ""

    def boot(self):
        """the program the disc boots: a Program"""
        if self.dreamcast:
            name = self.header()[0x60:0x70].decode("latin-1").strip() or "1ST_READ.BIN"
            # (the console's own start-up code puts it at 8C010000 and runs it from there)
            return Program(name, 0x8C010000, self.read(name), 0x8C010000)
        name = self._psx_boot_name() or "PSX.EXE"
        raw = self.read(name)
        if raw[:8] != b"PS-X EXE":
            raise DiscError("%s: %s has no PlayStation program's header" % (self.path, name))
        pc, gp, at, size = struct.unpack_from("<4I", raw, 0x10)
        return Program(name, at, raw[0x800:0x800 + size], pc, gp)


class Program:
    """a program of the disc: its name there, its address in memory, its bytes, where it starts"""

    def __init__(self, name, addr, data, entry=None, gp=0):
        self.name, self.addr, self.data, self.entry, self.gp = name, addr, data, entry, gp
