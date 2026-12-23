"""The mapping kit's pictures (#213): a background or the sprites put back
together as the Super Nintendo does, from a snapshot's state: its video
memory, its colours, its picture registers and its list of sprites.
tools/ramkit.py layer and sprites; `tiles` shows the pieces."""
import struct

import numpy as np

# bsnes's fast picture unit as its state holds it (ppu-fast/serialization.cpp): the registers just before video
# memory, the colours and the 128 sprites just after it
_BG = "<4?I2?3?HHB?HHB2B"
_IO = "<?BHH??B?BBHB?HH4?" "BB" "??I8H" "4B" + _BG[1:] * 4 + "4?I2?3?BBHB??4B" "4?III7?4?H"
IO_SIZE = struct.calcsize(_IO)
_OBJ = np.dtype([("x", "<u2"), ("y", "u1"), ("tile", "u1"), ("table", "u1"), ("vflip", "u1"), ("hflip", "u1"), ("priority", "u1"), ("palette", "u1"), ("large", "u1")])
SIZES = [((8, 8), (16, 16)), ((8, 8), (32, 32)), ((8, 8), (64, 64)), ((16, 16), (32, 32)), ((16, 16), (64, 64)), ((32, 32), (64, 64)), ((16, 32), (32, 64)), ((16, 32), (32, 32))]
# each mode's layers: the bits of a tile's colours, and the first colour of layer n when they aren't shared
BITS = {0: (2, 2, 2, 2), 1: (4, 4, 2), 2: (4, 4), 3: (8, 4), 4: (8, 2), 5: (4, 2), 6: (4,)}


class PicError(Exception):
    pass


class Console:
    """the picture unit in a state the harness saved"""

    def __init__(self, state, vram):
        d = open(state, "rb").read() if isinstance(state, str) else bytes(state)
        p = d.find(vram.tobytes())
        if p < IO_SIZE or p + 65536 + 512 + 128 * _OBJ.itemsize > len(d):
            raise PicError("the state wasn't saved with this .vram (use `snap`)")
        self.vram = np.frombuffer(d, "<u2", 32768, p)
        self.bytes = np.frombuffer(d, np.uint8, 65536, p)
        self.colours = np.frombuffer(d, "<u2", 256, p + 65536)
        self.sprites = np.frombuffer(d, _OBJ, 128, p + 65536 + 512)
        v = struct.unpack(_IO, d[p - IO_SIZE:p])
        self.mode = v[6]
        self.mode7 = v[21:32]
        self.layers = []
        n = len(struct.unpack(_BG, bytes(struct.calcsize(_BG))))
        at = 19 + 2 + 11 + 4   # (the registers, the mosaic, mode 7, the windows)
        for k in range(4):
            b = v[at + k * n:at + (k + 1) * n]
            self.layers.append(dict(zip(("above", "below", "mosaic", "tiles", "map", "size", "large", "x", "y", "kind"), b[7:17])))
        o = v[at + 4 * n:]
        self.obj = {"above": o[7], "sizes": o[10], "gap": o[11], "tiles": o[12]}

    def told(self, n):
        g = self.layers[n - 1]
        if self.mode == 7:
            return "layer 1, mode 7"
        return "layer %d, mode %d: %d colours, its table at video memory %04X (%d x %d tiles%s), its tiles from %04X, scrolled to %d,%d%s" % (
            n, self.mode, 1 << BITS[self.mode][n - 1], g["map"] * 2, 64 if g["size"] & 1 else 32, 64 if g["size"] & 2 else 32, " of 16 x 16" if g["large"] else "",
            g["tiles"] * 2, g["x"], g["y"], "" if g["above"] or g["below"] else ", not shown now")


def tile_pixels(data, bits):
    """[tiles, 8, 8] of colour numbers"""
    size = 8 * bits
    n = len(data) // size
    t = np.frombuffer(bytes(data[:n * size]), np.uint8).reshape(n, bits // 2, 8, 2)
    out = np.zeros((n, 8, 8), np.uint8)
    for pair in range(bits // 2):
        for k in range(2):
            out |= np.unpackbits(t[:, pair, :, k:k + 1], axis=2) << (2 * pair + k)
    return out


def draw_words(words, tiles, first, bits, large=False, base=0):
    """a table of the console's words ([rows, columns]) as colour numbers and what's see-through:
    tiles: every tile's pixels, first: the number of the table's tile 0 in them"""
    rows, cols = words.shape
    cell = 16 if large else 8
    out = np.zeros((rows * cell, cols * cell), np.uint8)
    for r in range(rows):
        for c in range(cols):
            w = int(words[r, c])
            pic = np.zeros((cell, cell), np.uint8)
            for ty in range(cell // 8):
                for tx in range(cell // 8):
                    k = ((w & 0x3FF) + tx + 16 * ty & 0x3FF) + first
                    pic[8 * ty:8 * ty + 8, 8 * tx:8 * tx + 8] = tiles[k % len(tiles)]
            if w & 0x8000:
                pic = pic[::-1]
            if w & 0x4000:
                pic = pic[:, ::-1]
            pal = (w >> 10 & 7) << bits if bits < 8 else 0
            out[r * cell:(r + 1) * cell, c * cell:(c + 1) * cell] = np.where(pic, pic + pal + base, 0)
    return out


def layer(con, n, words=None, bits=None):
    """layer n whole, as colour numbers (0: see-through); words: another table with its tiles"""
    if con.mode == 7:
        w = con.bytes.reshape(-1, 2)
        t = w[:, 1].reshape(256, 8, 8)
        return t[w[:16384, 0].reshape(128, 128)].swapaxes(1, 2).reshape(1024, 1024)
    if n > len(BITS[con.mode]):
        raise PicError("mode %d has %d layers" % (con.mode, len(BITS[con.mode])))
    g, bits = con.layers[n - 1], bits or BITS[con.mode][n - 1]
    if words is None:
        wide, tall = g["size"] & 1, g["size"] >> 1 & 1
        words = np.zeros((32 << tall, 32 << wide), np.uint16)
        for q in range((1 + tall) * (1 + wide)):
            row, col = (q >> 1, q & 1) if wide else (q, 0)
            at = g["map"] + 0x400 * q
            words[32 * row:32 * row + 32, 32 * col:32 * col + 32] = con.vram[(at + np.arange(1024)) & 0x7FFF].reshape(32, 32)
    return draw_words(words, tile_pixels(con.bytes, bits), g["tiles"] * 2 // (8 * bits), bits, bool(g["large"]), 32 * (n - 1) if con.mode == 0 else 0)


def window(con, n, pic, width, height):
    """the part of a layer the screen shows"""
    g = con.layers[n - 1]
    ys = (np.arange(height) + g["y"] + 1) % pic.shape[0]   # (the first line drawn is 1)
    xs = (np.arange(width) + g["x"]) % pic.shape[1]
    return pic[ys][:, xs]


def sprite(con, s):
    """a sprite's colour numbers"""
    w, h = SIZES[con.obj["sizes"]][int(s["large"])]
    tiles = tile_pixels(con.bytes, 4)
    out = np.zeros((h, w), np.uint8)
    base = con.obj["tiles"] * 2 // 32
    for ty in range(h // 8):
        for tx in range(w // 8):
            t = (int(s["tile"]) + 16 * ty & 0xF0) | (int(s["tile"]) + tx & 0x0F)
            k = base + t + (0x100 * (1 + con.obj["gap"]) if s["table"] else 0)
            out[8 * ty:8 * ty + 8, 8 * tx:8 * tx + 8] = tiles[k % len(tiles)]
    if s["vflip"]:
        out = out[::-1]
    if s["hflip"]:
        out = out[:, ::-1]
    return np.where(out, out + 128 + 16 * int(s["palette"]), 0)


def places(con):
    """[(number, x, y, its sprite)] of those on the screen"""
    out = []
    for n, s in enumerate(con.sprites):
        w, h = SIZES[con.obj["sizes"]][int(s["large"])]
        x, y = int(s["x"]) - (512 if s["x"] >= 256 else 0), int(s["y"]) - 1   # (kept a line late)
        if y + h > 256:
            y -= 256
        if x + w > 0 and x < 256 and y < 224 and y + h > 0:
            out.append((n, x, y, s))
    return out


def sprites(con, only=None, width=256, height=240):
    """the sprites where they stand, the first in front, as colour numbers"""
    out = np.zeros((height, width), np.uint8)
    for n, x, y, s in reversed(places(con)):
        if only is not None and n not in only:
            continue
        pic = sprite(con, s)
        for py in range(pic.shape[0]):
            if 0 <= y + py < height:
                for px in range(pic.shape[1]):
                    if pic[py, px] and 0 <= x + px < width:
                        out[y + py, x + px] = pic[py, px]
    return out


def same_as_screen(idx, rgb, shot):
    """of the pixels it has, how many the screen shows the same (the rest is behind something, or blended)"""
    h, w = min(idx.shape[0], shot.shape[0]), min(idx.shape[1], shot.shape[1])
    has = idx[:h, :w] != 0
    same = (rgb[:h, :w] == shot[:h, :w]).all(axis=2) & has
    return int(same.sum()), int(has.sum())
