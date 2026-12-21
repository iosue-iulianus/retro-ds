#!/usr/bin/env python3
"""Bakes RetroDC's start animation's art (issue #171) into
src/retrodc_launch_data.c, as tools/make_retrodx_launch.py does RetroDX's.

    tools/make_retrodc_launch.py            the data, from assets/brand/

The animation is the owner's approved mockup (the workspace's
ui-mockups/retrodc-logo/, the dot-trail take, Dec 18, 2026): RetroDS's logo
in the middle of the top screen, its boxed DS winding in on itself, an
orange dot drawing the two screens' boxes, RETRO filling with orange, D, C
and "beta" written in. Laid out on the Duo's top screen (1920 x 1080).

From assets/brand/retrods-logo.png (the logo: its RETRO and its boxed DS,
as the mockup cut them) and assets/brand/retrodc-paint.png (the finished
boxes, D, C and beta in orange, drawn once in the mockup's own lettering,
Barlow Condensed ExtraBold Italic, at the animation's size).

Out: the logo's two pieces and RETRO in orange; the paint and a map of it
(each pixel's piece, 1 to 5: the top box, the bottom box, D, C, beta, and
how far along it: round a box from where the dot starts it, across a
letter from its left); the dot's route as a line of points.
"""
import io
import math
import os

import numpy as np
from PIL import Image

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
LOGO = os.path.join(ROOT, "assets", "brand", "retrods-logo.png")
PAINT = os.path.join(ROOT, "assets", "brand", "retrodc-paint.png")
OUT = os.path.join(ROOT, "src", "retrodc_launch_data.c")
HDR = os.path.join(ROOT, "src", "retrodc_launch_data.h")

W, H = 1920, 1080
# the logo in the mockup's units: 892 x 367 (RETRO 622 wide, the boxes 270), 1040 px wide on the frame
K = 1040 / 892
LX, LY = 440.0, (H - 367 * K) / 2
DX = LX + 622 * K                      # the boxes' left edge
ORANGE = (0xF4, 0x7A, 0x20)
# the boxes, in the mockup's units (its SVG): x 8 to 262, the top one y 6 to 178, the bottom one 189 to 361, corners 26
X0, X1, T0, T1, U0, U1, R = 8, 262, 6, 178, 189, 361, 26
D_OFF = 16
ROUTE_N = 240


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


def cubic(p0, p1, p2, p3, n=200):
    t = np.linspace(0, 1, n)[:, None]
    return (1 - t) ** 3 * p0 + 3 * (1 - t) ** 2 * t * p1 + 3 * (1 - t) * t ** 2 * p2 + t ** 3 * p3


def box_path(y0, y1, n=40):
    """round a box clockwise from the left end of its top edge (where an SVG rect starts, and the dot)"""
    pts = [np.array([[X0 + R, y0], [X1 - R, y0]], float)]
    for cx, cy, a0 in ((X1 - R, y0 + R, -90), (X1 - R, y1 - R, 0), (X0 + R, y1 - R, 90), (X0 + R, y0 + R, 180)):
        a = np.radians(np.linspace(a0, a0 + 90, n))
        pts.append(np.stack([cx + R * np.cos(a), cy + R * np.sin(a)], 1))
    pts.append(np.array([[X0 + R, y0]], float))
    return np.concatenate(pts)


def dense(pts, step=0.25):
    """the same line with a point every `step` along it, and each point's distance from the start"""
    seg = np.hypot(*np.diff(pts, axis=0).T)
    keep = np.concatenate([[True], seg > 1e-9])
    pts = pts[keep]
    s = np.concatenate([[0], np.cumsum(np.hypot(*np.diff(pts, axis=0).T))])
    at = np.arange(0, s[-1], step)
    return np.stack([np.interp(at, s, pts[:, 0]), np.interp(at, s, pts[:, 1])], 1), at, s[-1]


def bake():
    logo = Image.open(LOGO).convert("RGBA")
    assert logo.size == (1826, 734), logo.size
    # the mockup's pieces, at twice its size: RETRO, and the boxed DS (drawn right after it)
    retro = logo.crop((0, 0, 1244, 734))
    ds = logo.crop((1286, 0, 1826, 734))
    rw, rh = round(622 * K), round(367 * K)
    dw = round(270 * K)
    retro = retro.resize((rw, rh), Image.LANCZOS)
    ds = ds.resize((dw, rh), Image.LANCZOS)
    a = np.array(retro)
    orange = a.copy()
    orange[..., 0], orange[..., 1], orange[..., 2] = ORANGE
    retro_orange = Image.fromarray(orange, "RGBA")

    paint_full = np.array(Image.open(PAINT).convert("RGBA"))
    assert paint_full.shape[:2] == (H, W)
    ys, xs = np.nonzero(paint_full[..., 3] > 0)
    x0, y0, x1, y1 = xs.min(), ys.min(), xs.max() + 1, ys.max() + 1
    paint = paint_full[y0:y1, x0:x1].copy()
    ph, pw = paint.shape[:2]
    # each pixel in the mockup's units
    py, px = np.mgrid[y0:y1, x0:x1]
    u = (px + 0.5 - DX) / K
    v = (py + 0.5 - LY) / K
    vis = paint[..., 3] > 0

    b1, s1, len1 = dense(box_path(T0, T1))
    b2, s2, len2 = dense(box_path(U0, U1))
    seg = np.zeros((ph, pw), np.uint8)
    dist = np.zeros((ph, pw), np.float32)

    def nearest(pts, s, mask):
        yy, xx = np.nonzero(mask)
        uu, vv = u[yy, xx], v[yy, xx]
        best = np.zeros(len(yy), np.float32)
        far = np.full(len(yy), 1e9, np.float32)
        for i in range(0, len(pts), 400):
            d = (uu[:, None] - pts[None, i:i + 400, 0]) ** 2 + (vv[:, None] - pts[None, i:i + 400, 1]) ** 2
            j = d.argmin(1)
            dm = d[np.arange(len(yy)), j]
            better = dm < far
            far[better] = dm[better]
            best[better] = s[i + j[better]]
        return yy, xx, best, np.sqrt(far)

    beta = vis & (v > U1 + 9)
    # a box's line is within 7 units of its path (and a breath of soft edge); what's further in is its letter
    ya, xa, sa, da = nearest(b1, s1, vis & ~beta)
    yb, xb, sb, db = nearest(b2, s2, vis & ~beta)
    line = np.minimum(da, db) <= 9.5
    first = line & (da <= db)
    second = line & (da > db)
    seg[ya[first], xa[first]] = 1
    dist[ya[first], xa[first]] = sa[first] * K
    seg[yb[second], xb[second]] = 2
    dist[yb[second], xb[second]] = sb[second] * K
    lens = [len1 * K, len2 * K]
    letter = np.zeros((ph, pw), bool)
    letter[ya[~line], xa[~line]] = True
    # a letter is written from its left
    for n, mask in ((3, letter & (v < (T1 + U0) / 2)), (4, letter & (v >= (T1 + U0) / 2)), (5, beta)):
        yy, xx = np.nonzero(mask)
        left = xx.min()
        seg[yy, xx] = n
        dist[yy, xx] = xx - left
        lens.append(float(xx.max() - left + 1))
    assert (seg[vis] > 0).all()
    q = np.clip(np.round((dist + D_OFF) * 4), 0, 65535).astype(np.uint32)
    q[~vis] = 0
    smap = np.dstack([seg, (q >> 8).astype(np.uint8), (q & 255).astype(np.uint8)])

    # the dot's route (the mockup's): out of the boxes' middle in a small loop to the top box's start, round it,
    # across to the bottom box's start, round it
    lead = cubic(np.array([135, 183.0]), np.array([190, 140.0]), np.array([120, 60.0]), np.array([X0 + R, T0], float))
    link = cubic(np.array([X0 + R, T0], float), np.array([X0 + R + 60, T0 + 40.0]), np.array([X0 + 40, U0 - 40.0]), np.array([X0 + R, U0], float))
    whole = np.concatenate([lead, box_path(T0, T1), link, box_path(U0, U1)])
    pts, at, total = dense(whole, 0.25)
    idx = np.linspace(0, len(pts) - 1, ROUTE_N).round().astype(int)
    route = [(DX + pts[i, 0] * K, LY + pts[i, 1] * K, at[i] * K) for i in idx]
    lead_len = dense(lead)[2] * K
    link_len = dense(link)[2] * K
    marks = (lead_len, lead_len + lens[0], lead_len + lens[0] + link_len, total * K)

    def image(name, cname, png, x, y, w, h):
        return "const RdcImage %s = { %s, sizeof %s, %d, %d, %d, %d };" % (name, cname, cname, x, y, w, h)

    retro_png, orange_png, ds_png = png_bytes(retro), png_bytes(retro_orange), png_bytes(ds)
    paint_png, map_png = png_bytes(Image.fromarray(paint, "RGBA")), png_bytes(Image.fromarray(smap, "RGB"))
    text = "\n".join([
        "/* Generated by tools/make_retrodc_launch.py - do not edit. RetroDC's start",
        " * animation (#171): the logo's pieces, the paint, its map, the dot's route. */",
        '#include "retrodc_launch_data.h"',
        "",
        c_array("retro_png", retro_png),
        c_array("orange_png", orange_png),
        c_array("ds_png", ds_png),
        c_array("paint_png", paint_png),
        c_array("map_png", map_png),
        "",
        image("rdcRetro", "retro_png", retro_png, round(LX), round(LY), rw, rh),
        image("rdcRetroOrange", "orange_png", orange_png, round(LX), round(LY), rw, rh),
        image("rdcDs", "ds_png", ds_png, round(DX), round(LY), dw, rh),
        image("rdcPaint", "paint_png", paint_png, x0, y0, pw, ph),
        image("rdcMap", "map_png", map_png, x0, y0, pw, ph),
        "const unsigned char rdcOrange[3] = { %d, %d, %d };" % ORANGE,
        "const float rdcLen[RDC_SEGS] = { %s };" % ", ".join("%.1ff" % v for v in lens),
        "const float rdcMarks[4] = { %s };" % ", ".join("%.1ff" % v for v in marks),
        "const float rdcRoute[RDC_ROUTE_N][3] = {",
        *["\t{ %.1ff, %.1ff, %.1ff }," % p for p in route],
        "};",
        "",
    ])
    with open(OUT, "w") as f:
        f.write(text)
    with open(HDR, "w") as f:
        f.write("""/* RetroDC's start animation's art (#171), baked by tools/make_retrodc_launch.py
 * into retrodc_launch_data.c. Laid out in the Duo's top screen (1920 x 1080,
 * RDC_FRAME_W x RDC_FRAME_H), the logo at its full size in the middle. */
#ifndef RETRODS_RETRODC_LAUNCH_DATA_H
#define RETRODS_RETRODC_LAUNCH_DATA_H

#include <stddef.h>

#define RDC_FRAME_W %d
#define RDC_FRAME_H %d
#define RDC_SEGS 5      /* the paint's pieces: the top box, the bottom box, D, C, beta */
#define RDC_ROUTE_N %d
#define RDC_D_OFF %d     /* the map's distances: (value / 4) - %d px */
#define RDC_UNIT %.5ff /* a unit of the mockup's drawing (its logo 892 x 367), in px */

/* a PNG and where it sits on the frame */
typedef struct {
	const unsigned char* png;
	size_t size;
	int x, y, w, h;
} RdcImage;

extern const RdcImage rdcRetro;       /* RETRO, the logo's red */
extern const RdcImage rdcRetroOrange; /* the same in RetroDC's orange */
extern const RdcImage rdcDs;          /* the boxed DS */
extern const RdcImage rdcPaint;       /* the boxes, D, C and beta in orange, finished */
extern const RdcImage rdcMap;         /* the same crop: red the piece (1-based, 0 none), green and blue its distance */
extern const unsigned char rdcOrange[3];
extern const float rdcLen[RDC_SEGS];  /* each piece's length: round a box, across a letter (px) */
/* the dot's route, x, y and how far along (px); and along it: where the top
 * box starts and ends, where the bottom box starts, the end */
extern const float rdcRoute[RDC_ROUTE_N][3];
extern const float rdcMarks[4];

#endif
""" % (W, H, ROUTE_N, D_OFF, D_OFF, K))
    print("%s: %d KB (RETRO %d, orange %d, DS %d, paint %d, map %d); the paint %dx%d at %d,%d; the route %.0f px, the boxes at %.0f to %.0f and %.0f to %.0f" % (
        os.path.relpath(OUT, ROOT), os.path.getsize(OUT) // 1024, len(retro_png) // 1024, len(orange_png) // 1024, len(ds_png) // 1024,
        len(paint_png) // 1024, len(map_png) // 1024, pw, ph, x0, y0, marks[3], marks[0], marks[1], marks[2], marks[3]))


if __name__ == "__main__":
    bake()
