#!/usr/bin/env python3
"""Bakes RetroDX's launch animation (#130) into src/retrodx_launch_data.c.

    tools/make_retrodx_launch.py                  the data, from assets/brand/retrodx-*.png
    tools/make_retrodx_launch.py --from SHOWCASE  first the two paint layers again, from the
                                                  owner's full-size art (RetroDX.png,
                                                  RetroDX-paint-only.png,
                                                  RetroDX-beta-paint-only.png in SHOWCASE)
    tools/make_retrodx_launch.py --check          also check/strokes.png in build/: each
                                                  stroke a colour, brighter further along

The motion was decided on the owner's mockup (the workspace's
ui-mockups/retrodx-launch/: make.py, paint.py); this is its stroke split,
moved here so the app draws the same thing in C (src/retrodx_launch.c).

Everything is laid out in the Duo's top screen (1920 x 1080), the logo at
its full size in the middle: the app scales that frame to the screen it
draws on. What's baked:

- the logo (assets/brand/retrods-logo.png) at its full size there;
- the paint (the RetroDX paint and "beta" under DX, made one layer), its
  colour and how opaque it is, cropped to where there is any;
- a map of the same crop: for each painted pixel, which stroke or drip it
  belongs to and how far along it is (px, a little ragged: the soft leading
  edge's jag), so a stroke is sprayed on by a mask growing along it;
- each stroke's path (where the nozzle is at a distance along it) and
  width, for the mist; each drip's stroke and length.

The paint layers in assets/brand/ are the owner's art moved onto the clean
logo (the transform that takes RetroDX.png's red RETRO onto the logo's,
per axis) and onto that frame, "beta" made smaller and centred under DX
(the owner, Dec 13, 2026): --from makes them again.

Needs Pillow, numpy and scipy (scipy for the stroke split only).
"""
import argparse
import io
import math
import os

import numpy as np
from PIL import Image

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
LOGO = os.path.join(ROOT, "assets", "brand", "retrods-logo.png")
PAINT = os.path.join(ROOT, "assets", "brand", "retrodx-paint.png")
BETA = os.path.join(ROOT, "assets", "brand", "retrodx-beta.png")
OUT = os.path.join(ROOT, "src", "retrodx_launch_data.c")

W, H = 1920, 1080
BETA_SCALE = 0.60   # "beta" under DX, smaller (the owner, Dec 13, 2026)
BETA_TOP = 1095     # its top on the art's canvas (DX's bodies end about 1100)
JAG = 7.0           # how ragged a stroke's leading edge is (px)
PATH_N = 32         # points along each stroke's path
D_OFF = 64          # distances stored from -64 px, in quarter pixels
VIS = 0.003         # paint at least this opaque is drawn

# the strokes in the order they're sprayed (src/retrodx_launch.c has their times)
ORDER = ["underline", "X \\", "X /", "D stem", "D bowl", "DX's X \\", "DX's X /",
         "b stem", "b bowl", "e", "t stem", "t bar", "a bowl", "a stem"]


# ---- the paint layers from the owner's full-size art (--from) ----

def red(a):
    return (a[..., 0] > 150) & (a[..., 1] < 80) & (a[..., 2] < 80) & (a[..., 3] > 128)


def retro_bounds(a, max_x, max_y):
    m = red(a)
    m[max_y:] = False
    m[:, max_x:] = False
    ys, xs = np.nonzero(m)
    return xs.min(), xs.max(), ys.min(), ys.max()


def bbox(path, th=76, x0=0):
    al = np.array(Image.open(path))[..., 3] > th
    al[:, :x0] = False
    ys, xs = np.nonzero(al)
    return xs.min(), ys.min(), xs.max(), ys.max()


def layers_from(showcase):
    """the paint and beta layers moved onto the frame, as assets/brand/ keeps them"""
    tagged = os.path.join(showcase, "RetroDX.png")
    paint = os.path.join(showcase, "RetroDX-paint-only.png")
    beta = os.path.join(showcase, "RetroDX-beta-paint-only.png")
    # the art's canvas -> the clean logo's pixels, from RETRO's bounds
    a = retro_bounds(np.array(Image.open(LOGO).convert("RGBA")), 1280, 540)
    b = retro_bounds(np.array(Image.open(tagged).convert("RGBA")), 1420, 960)
    sx, sy = (b[1] - b[0]) / (a[1] - a[0]), (b[3] - b[2]) / (a[3] - a[2])
    ox, oy = b[0] - a[0] * sx, b[2] - a[2] * sy
    # beta's move on the canvas: centred under DX's letters, its top at BETA_TOP
    bx0, by0, bx1, by1 = bbox(beta)
    dx0, _, dx1, _ = bbox(paint, 128, 1980)
    bsrc, bdst = ((bx0 + bx1) / 2, by0), ((dx0 + dx1) / 2, BETA_TOP)
    # the whole tag (logo, paint, beta) centred on the frame, about 1660 px wide
    boxes = [(8, 9, 1818, 724)]
    canv = [bbox(paint)]
    x0, y0, x1, y1 = bbox(beta)
    canv.append((bdst[0] + BETA_SCALE * (x0 - bsrc[0]), bdst[1] + BETA_SCALE * (y0 - bsrc[1]),
                 bdst[0] + BETA_SCALE * (x1 - bsrc[0]), bdst[1] + BETA_SCALE * (y1 - bsrc[1])))
    for x0, y0, x1, y1 in canv:
        boxes.append(((x0 - ox) / sx, (y0 - oy) / sy, (x1 - ox) / sx, (y1 - oy) / sy))
    u0, v0 = min(q[0] for q in boxes), min(q[1] for q in boxes)
    u1, v1 = max(q[2] for q in boxes), max(q[3] for q in boxes)
    k = min(1660 / (u1 - u0), 940 / (v1 - v0))
    tx, ty = W / 2 - k * (u0 + u1) / 2, H / 2 - k * (v0 + v1) / 2

    def moved(path, move=None, scale=1.0):
        im = Image.open(path).convert("RGBA").convert("RGBa")
        (sx_, sy_), (tx_, ty_) = move or ((0, 0), (0, 0))
        ax, bx = sx / k / scale, (ox - sx * tx / k - tx_) / scale + sx_
        ay, by = sy / k / scale, (oy - sy * ty / k - ty_) / scale + sy_
        out = im.transform((W, H), Image.AFFINE, (ax, 0, bx, 0, ay, by), resample=Image.BICUBIC)
        return out.convert("RGBA")

    moved(paint).save(PAINT, optimize=True)
    moved(beta, (bsrc, bdst), BETA_SCALE).save(BETA, optimize=True)
    with open(os.path.join(ROOT, "assets", "brand", "retrodx-place.txt"), "w") as f:
        f.write("%.6f %.3f %.3f\n" % (k, tx, ty))
    print("paint layers:", PAINT, BETA)


def place():
    """the logo's scale and top left on the frame (written by --from)"""
    with open(os.path.join(ROOT, "assets", "brand", "retrodx-place.txt")) as f:
        k, tx, ty = (float(v) for v in f.read().split())
    return k, tx, ty


def layer(path):
    """alpha (0..1) and premultiplied colour (0..1), full frame"""
    a = np.asarray(Image.open(path).convert("RGBA").convert("RGBa"), np.float32) / 255
    return np.clip(a[..., 3], 0, 1), np.clip(a[..., :3], 0, 1)


# ---- the strokes (the mockup's paint.py) ----

ON = 0.5     # paint at least this opaque is the stroke's body
DRIP_W = 8   # an opening of this radius keeps the bodies and drops the drips


def disk(r):
    y, x = np.ogrid[-r:r + 1, -r:r + 1]
    return x * x + y * y <= r * r


class Stroke:
    def __init__(self, name, body):
        self.name = name
        self.body = body
        self.idx = None
        self.d = None
        self.L = 0.0
        self.hw = 10.0
        self.drips = []


class Line(Stroke):
    """a straight stroke: its centre line, travelled the way of `toward`"""
    def __init__(self, name, body, toward):
        super().__init__(name, body)
        ys, xs = np.nonzero(body)
        P = np.stack([xs, ys], 1).astype(float)
        self.c = P.mean(0)
        _, _, vt = np.linalg.svd(P - self.c, full_matrices=False)
        d = vt[0]
        if d @ np.asarray(toward, float) < 0:
            d = -d
        self.dir = d
        self.nrm = np.array([-d[1], d[0]])
        t = (P - self.c) @ d
        self.t0, self.L = t.min(), t.max() - t.min()
        self.hw = np.percentile(np.abs((P - self.c) @ self.nrm), 90)

    def dist(self, xs, ys):
        return (np.stack([xs, ys], 1) - self.c) @ self.dir - self.t0

    def perp(self, xs, ys):
        return np.abs((np.stack([xs, ys], 1) - self.c) @ self.nrm)

    def pos(self, s):
        p = self.c + self.dir * (self.t0 + s)
        return float(p[0]), float(p[1])


class Arc(Stroke):
    """a curved stroke around `centre`, from angle `a0` (radians, image axes),
    clockwise on screen (sgn 1) or anticlockwise (sgn -1)"""
    def __init__(self, name, body, centre, a0, sgn):
        super().__init__(name, body)
        self.cc, self.a0, self.sgn = np.asarray(centre, float), a0, sgn
        ys, xs = np.nonzero(body)
        u = self.turn(xs, ys)
        r = np.hypot(xs - self.cc[0], ys - self.cc[1])
        self.u0 = u.min()
        self.R = float(np.median(r))
        self.L = (u.max() - self.u0) * self.R
        bins = np.linspace(u.min(), u.max(), 25)
        k = np.clip(np.digitize(u, bins) - 1, 0, len(bins) - 2)
        self.bu = (bins[:-1] + bins[1:]) / 2
        self.br = np.array([np.median(r[k == i]) if (k == i).any() else self.R for i in range(len(bins) - 1)])
        self.hw = float(np.median([np.percentile(np.abs(r[k == i] - self.br[i]), 90)
                                   for i in range(len(bins) - 1) if (k == i).sum() > 20]))

    def turn(self, xs, ys):
        a = np.arctan2(ys - self.cc[1], xs - self.cc[0])
        return np.mod(self.sgn * (a - self.a0), 2 * math.pi)

    def dist(self, xs, ys):
        return (self.turn(xs, ys) - self.u0) * self.R

    def pos(self, s):
        u = self.u0 + s / self.R
        r = np.interp(u, self.bu, self.br)
        a = self.a0 + self.sgn * u
        return float(self.cc[0] + r * math.cos(a)), float(self.cc[1] + r * math.sin(a))


def bodies_and_drips(A):
    """the paint's bodies (opened: no drips), and its drips: opaque, thin, tall,
    hanging from a body"""
    from scipy import ndimage as nd
    on = A > ON
    body = nd.binary_opening(on, disk(DRIP_W))
    near = nd.binary_dilation(body, disk(3))
    rest = (A > 0.45) & ~near
    lab, n = nd.label(rest)
    drips = []
    soft = (A > 0.04) & ~body
    for i, sl in enumerate(nd.find_objects(lab), 1):
        h, w = sl[0].stop - sl[0].start, sl[1].stop - sl[1].start
        m = lab[sl] == i
        if h < 8 or h < 1.6 * w or A[sl][m].mean() < 0.5:
            continue
        ys, xs = np.nonzero(m)
        top = sl[0].start
        xc = int(round(xs[ys == ys.min()].mean())) + sl[1].start
        if not body[max(0, top - 10):top, max(0, xc - 3):xc + 4].any():
            continue
        full = np.zeros_like(on)
        full[sl] = m
        drips.append(nd.binary_dilation(full, disk(2)) & soft)
    return body, drips


def counter_split(mask, side):
    """a letter with a closed counter (D, b, a): its stem (beyond the counter's
    `side` edge), its bowl (the rest), and the counter's centre"""
    from scipy import ndimage as nd
    filled = nd.binary_fill_holes(nd.binary_closing(mask, disk(3)))
    counter = filled & ~nd.binary_closing(mask, disk(3))
    lab, n = nd.label(counter)
    if n > 1:
        sizes = nd.sum(counter, lab, range(1, n + 1))
        counter = lab == (1 + int(np.argmax(sizes)))
    ys, xs = np.nonzero(counter)
    cy, cx = ys.mean(), xs.mean()
    rows = np.unique(ys)
    ex = np.array([(xs[ys == y].min() if side == "left" else xs[ys == y].max()) for y in rows])
    a, b = np.polyfit(rows, ex, 1)
    my, mx = np.nonzero(mask)
    edge = a * my + b
    stem_px = (mx < edge) if side == "left" else (mx > edge)
    stem = np.zeros_like(mask)
    stem[my[stem_px], mx[stem_px]] = True
    return stem, mask & ~stem, (cx, cy)


def x_strokes(name, mask):
    """an X: "\\" first, from the top left, then "/" from the top right; the
    first takes where they cross"""
    ys, xs = np.nonzero(mask)
    cx, cy = xs.mean(), ys.mean()
    dx, dy = xs - cx, ys - cy
    far = np.hypot(dx, dy) > 0.2 * max(np.ptp(xs), np.ptp(ys)) / 2
    m1 = np.zeros_like(mask)
    m2 = np.zeros_like(mask)
    s1 = far & (dx * dy > 0)
    s2 = far & (dx * dy < 0)
    m1[ys[s1], xs[s1]] = True
    m2[ys[s2], xs[s2]] = True
    a = Line(name + " \\", m1, (1, 1))
    b = Line(name + " /", m2, (-1, 1))
    p1, p2 = a.perp(xs, ys), b.perp(xs, ys)
    in1 = (p1 <= a.hw * 1.15) | (p1 < p2)
    m1 = np.zeros_like(mask)
    m2 = np.zeros_like(mask)
    m1[ys[in1], xs[in1]] = True
    m2[ys[~in1], xs[~in1]] = True
    a.body, b.body = m1, m2
    return [a, b]


def t_strokes(mask):
    """t: its stem top down, then its bar left to right"""
    ys, xs = np.nonzero(mask)
    rows = np.arange(ys.min(), ys.max() + 1)
    width = np.array([(ys == y).sum() for y in rows])
    upper = rows < ys.min() + 0.55 * np.ptp(ys)
    wide = rows[(width > 1.7 * np.median(width)) & upper]
    bar_rows = np.zeros(mask.shape[0], bool)
    bar_rows[wide] = True
    stem = Line("t stem", mask & ~bar_rows[:, None], (0, 1))
    far = stem.perp(xs, ys) > stem.hw * 1.1
    bar_px = bar_rows[ys] & far
    bar = np.zeros_like(mask)
    bar[ys[bar_px], xs[bar_px]] = True
    return [Line("t stem", mask & ~bar, (0, 1)), Line("t bar", bar, (1, 0))]


def assign(A, strokes, drips):
    """every visible paint pixel to the stroke whose body is nearest; drips to
    the stroke they hang from"""
    from scipy import ndimage as nd
    owner = np.zeros(A.shape, np.int16)
    for i, s in enumerate(strokes, 1):
        owner[s.body & (owner == 0)] = i
    _, (iy, ix) = nd.distance_transform_edt(owner == 0, return_indices=True)
    near = owner[iy, ix]
    drip_any = np.zeros(A.shape, bool)
    for dm in drips:
        drip_any |= dm
    vis = A > VIS
    for i, s in enumerate(strokes, 1):
        ys, xs = np.nonzero(vis & (near == i) & ~drip_any)
        s.idx = (ys, xs)
        s.d = s.dist(xs, ys).astype(np.float32)
    for dm in drips:
        ys, xs = np.nonzero(dm)
        top = ys.min()
        k = int(np.bincount(near[ys[ys <= top + 2], xs[ys <= top + 2]]).argmax())
        strokes[k - 1].drips.append(((ys, xs), float(top), float(ys.max())))


def build(A, BA):
    """the strokes, in ORDER"""
    from scipy import ndimage as nd

    def four(mask):
        lab, n = nd.label(mask)
        sizes = nd.sum(mask, lab, range(1, n + 1))
        keep = [i + 1 for i in np.argsort(sizes)[::-1][:4]]
        keep.sort(key=lambda i: np.nonzero(lab == i)[1].mean())   # left to right
        return [lab == i for i in keep]

    body, drips = bodies_and_drips(A)
    under, bigx, dee, smallx = four(body)
    strokes = [Line("underline", under, (1, 0))]
    strokes += x_strokes("X", bigx)
    stem, bowl, cc = counter_split(dee, "left")
    strokes += [Line("D stem", stem, (0, 1)), Arc("D bowl", bowl, cc, math.pi, 1)]
    strokes += x_strokes("DX's X", smallx)
    assign(A, strokes, list(drips))

    bb, bdrips = bodies_and_drips(BA)
    b, e, t, a = four(bb)
    stem, bowl, cc = counter_split(b, "left")
    betas = [Line("b stem", stem, (0, 1)), Arc("b bowl", bowl, cc, math.pi, 1)]
    ys, xs = np.nonzero(e)
    betas.append(Arc("e", e, (xs.mean(), ys.mean()), math.radians(30), -1))
    betas += t_strokes(t)
    stem, bowl, cc = counter_split(a, "right")
    betas += [Arc("a bowl", bowl, cc, math.radians(-10), -1), Line("a stem", stem, (0, 1))]
    assign(BA, betas, list(bdrips))
    out = strokes + betas
    assert [s.name for s in out] == ORDER, [s.name for s in out]
    return out


# ---- the data ----

def png_bytes(img):
    b = io.BytesIO()
    img.save(b, "PNG", optimize=True)
    return b.getvalue()


def c_array(name, data):
    lines = ["static const unsigned char %s[%d] = {" % (name, len(data))]
    for i in range(0, len(data), 24):
        lines.append("\t" + ",".join(str(v) for v in data[i:i + 24]) + ",")
    lines.append("};")
    return "\n".join(lines)


def bake(check):
    from scipy import ndimage as nd
    k, tx, ty = place()
    A, C = layer(PAINT)
    BA, BC = layer(BETA)
    # one layer: where both are painted, beta on top
    A_all = BA + A * (1 - BA)
    C_all = BC + C * (1 - BA[..., None])
    strokes = build(A, BA)

    # a ragged edge: smooth noise on every pixel's distance (the mockup's, seeded alike)
    rng = np.random.default_rng(7)
    noise = nd.gaussian_filter(rng.standard_normal((H, W)).astype(np.float32), 5)
    noise = noise / noise.std() * JAG

    seg = np.zeros((H, W), np.int32)       # 1-based: strokes, then drips
    dist = np.zeros((H, W), np.float32)
    best = np.zeros((H, W), np.float32)    # (where paint and beta overlap: the more opaque one's)
    drips = []
    for i, s in enumerate(strokes):
        lay = BA if i >= 7 else A
        ys, xs = s.idx
        mine = lay[ys, xs] > best[ys, xs]
        ys, xs = ys[mine], xs[mine]
        seg[ys, xs] = i + 1
        dist[ys, xs] = s.d[mine] + noise[ys, xs]
        best[ys, xs] = lay[ys, xs]
        for (dys, dxs), top, bot in s.drips:
            drips.append((i, top, bot, dys, dxs))
    for j, (i, top, bot, dys, dxs) in enumerate(drips):
        seg[dys, dxs] = len(strokes) + j + 1
        dist[dys, dxs] = dys - top
    assert len(strokes) + len(drips) < 256

    vis = (A_all > VIS) & (seg > 0)
    ys, xs = np.nonzero(vis)
    x0, y0, x1, y1 = xs.min(), ys.min(), xs.max() + 1, ys.max() + 1
    a = A_all[y0:y1, x0:x1] * vis[y0:y1, x0:x1]
    col = np.where(a[..., None] > 0, C_all[y0:y1, x0:x1] / np.maximum(a[..., None], 1e-6), 0)
    paint = np.dstack([np.clip(col * 255 + 0.5, 0, 255), np.clip(a * 255 + 0.5, 0, 255)]).astype(np.uint8)
    q = np.clip(np.round((dist[y0:y1, x0:x1] + D_OFF) * 4), 0, 65535).astype(np.uint32)
    q[~vis[y0:y1, x0:x1]] = 0
    sid = np.where(vis[y0:y1, x0:x1], seg[y0:y1, x0:x1], 0).astype(np.uint8)
    smap = np.dstack([sid, (q >> 8).astype(np.uint8), (q & 255).astype(np.uint8)])
    green = (C_all[A_all > 0.9] / A_all[A_all > 0.9][:, None]).mean(0) * 255

    logo = Image.open(LOGO).convert("RGBA")
    lw, lh = round(logo.width * k), round(logo.height * k)
    logo_png = png_bytes(logo.resize((lw, lh), Image.LANCZOS))
    paint_png = png_bytes(Image.fromarray(paint, "RGBA"))
    map_png = png_bytes(Image.fromarray(smap, "RGB"))

    segs = []
    for s in strokes:
        pts = [s.pos(v) for v in np.linspace(0, s.L, PATH_N)]
        path = ", ".join("{ %.1ff, %.1ff }" % (px - x0, py - y0) for px, py in pts)
        segs.append("\t{ RDX_STROKE, 0, %.1ff, %.1ff, { %s } }, /* %s */" % (s.L, s.hw, path, s.name))
    for i, top, bot, _, _ in drips:
        segs.append("\t{ RDX_DRIP, %d, %.1ff, 0, { { 0 } } }, /* a drip from %s */" % (i, bot - top, strokes[i].name))

    text = "\n".join([
        "/* Generated by tools/make_retrodx_launch.py - do not edit. RetroDX's launch",
        " * animation (#130): the logo, the paint, its stroke map, the strokes. */",
        '#include "retrodx_launch_data.h"',
        "",
        c_array("logo_png", logo_png),
        c_array("paint_png", paint_png),
        c_array("map_png", map_png),
        "",
        "const RdxImage rdxLogo = { logo_png, sizeof logo_png, %d, %d, %d, %d };" % (round(tx), round(ty), lw, lh),
        "const RdxImage rdxPaint = { paint_png, sizeof paint_png, %d, %d, %d, %d };" % (x0, y0, x1 - x0, y1 - y0),
        "const RdxImage rdxMap = { map_png, sizeof map_png, %d, %d, %d, %d };" % (x0, y0, x1 - x0, y1 - y0),
        "const unsigned char rdxGreen[3] = { %d, %d, %d };" % tuple(int(v) for v in green),
        "const RdxSeg rdxSegs[RDX_SEGS] = {",
        *segs,
        "};",
        "",
    ])
    with open(OUT, "w") as f:
        f.write(text)
    hdr = os.path.join(ROOT, "src", "retrodx_launch_data.h")
    with open(hdr) as f:
        h = f.read()
    import re
    want = "#define RDX_SEGS %d" % (len(strokes) + len(drips))
    if want not in h:
        with open(hdr, "w") as f:
            f.write(re.sub(r"#define RDX_SEGS \d+", want, h))
    print("%s: logo %d, paint %d, map %d bytes; %d strokes, %d drips; paint at %d,%d %dx%d"
          % (OUT, len(logo_png), len(paint_png), len(map_png), len(strokes), len(drips), x0, y0, x1 - x0, y1 - y0))

    if check:
        out = np.zeros((H, W, 3))
        pal = [(255, 80, 80), (80, 255, 80), (80, 140, 255), (255, 220, 60), (255, 80, 255), (60, 230, 230), (255, 150, 40)]
        for j, s in enumerate(strokes):
            m = seg == j + 1
            out[m] = np.array(pal[j % len(pal)]) * (0.25 + 0.75 * np.clip(dist[m] / max(s.L, 1), 0, 1))[:, None]
        out[seg > len(strokes)] = (255, 255, 255)
        os.makedirs(os.path.join(ROOT, "build"), exist_ok=True)
        p = os.path.join(ROOT, "build", "retrodx-strokes.png")
        Image.fromarray(out.astype(np.uint8)).save(p)
        print(p)


if __name__ == "__main__":
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("--from", dest="showcase", help="make the paint layers again from the owner's art in this folder")
    ap.add_argument("--check", action="store_true", help="build/retrodx-strokes.png: the stroke split")
    args = ap.parse_args()
    if args.showcase:
        layers_from(args.showcase)
    bake(args.check)
