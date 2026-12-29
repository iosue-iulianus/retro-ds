#!/usr/bin/env python3
"""Bakes the 3D consoles (#267) into assets/consoles/<name>.con, small enough to
ship and quick to load: from about 150 MB of models to a few MB for all three.

    tools/make_consoles.py --kit FOLDER     the folder with dreamcast.glb, playstation.glb
                                            and super-nintendo-us.glb (the workspace's
                                            ui-mockups/disc-start-267/kit)
    tools/make_consoles.py --xbox GLB --loft HDR
                                            the Xbox and the room its chrome reflects (#277): the
                                            workspace's system-3d-models/xbox_2000_prototype.glb and
                                            ui-mockups/xbox-model/source/hdr/photo_studio_loft_hall.hdr
    tools/make_consoles.py --vmu GLB        the VMU of VMU Manager (#207): the workspace's
                                            system-3d-models/dreamcast_vmu.glb
    tools/make_consoles.py --check          the baked files read back: their parts and sizes

The models are other people's (CC BY 4.0, CREDITS says whose), changed as the owner
approved them on Dec 27, 2026: the kit's README. They aren't in the repository; what's
baked from them is.

A file, little-endian: "RDSCON1\\0", then the length packed and unpacked of a zlib
block, the block, then the pictures as WebP. In the block:

    u32 parts, materials, pictures, vertices, indices, draws
    part      char name[16]; float pivot[3]        (turned and moved about its pivot)
    material  float color[4], rough, metal, coat, coatRough, specular, shade;
              i32 base, orm, normal, kind
              (a picture's number or -1; color in linear light; coat: a clear coat's strength;
              shade: how much of the orm's red, the corners' shade, counts; kind 1: the game's
              own picture goes here, 2: the power light, 3: the label's fold, 4: the Xbox's core, its
              normal picture the core lit, 5: worn metal, its normal picture WORN times too strong)
    draw      u32 part, material, first index, how many
    vertex    i16 pos[3] (of 32767 = 2 units, from its part's pivot), i16 0;
              i8 normal[4]; i8 tangent[4] (w: which way the bitangent goes); u16 uv[2]
              (of 65535 = 2 pictures; the Xbox's 4)
    index     u16

Everything is in the world's axes at rest: a console 2 across, its middle at 0, x right,
y up, z to the player.

light.con is the room they're lit by (the kit's room.f32: three.js's RoomEnvironment, MIT):
"RDSLIT1\0", u32 width, height, how many; that many pictures of the whole room, a row from
up to down, a column round from -z by x, RGBM (the color x alpha x 16, linear), each as a
surface of a roughness sees it: 0, 0.2, 0.4 ... 1.  loft.con is the Xbox's own, larger, of
roughness 0, 0.1 ... 0.6 and a matt surface, as a zlib block: "RDSLIT2\0", the same three, u32 its length packed.  Needs numpy and Pillow.
"""
import argparse
import io
import json
import os
import struct
import sys
import zlib

import numpy as np
from PIL import Image, ImageDraw, ImageFilter

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
OUT = os.path.join(ROOT, "assets", "consoles")
MAGIC = b"RDSCON1\0"
NAMES = ["dreamcast", "playstation", "super-nintendo-us"]
XBOX = "xbox-prototype"
PARTS = ["lid", "disc-spin", "power", "light", "cartridge"]   # (what moves; the rest is "body", but for "open" and "flap")
# the button that opens the lid or lifts the cartridge out: its node, and where it's one piece
# of a larger one, the box round it (low corner, high corner)
OPEN = {"dreamcast": ("Buttons_Case_0", None), "super-nintendo-us": ("snes_Elements12_Material_#958_0", None),
        "playstation": ("MainBody_LP_2_phong1_0", ((.58, .155, .335), (.86, .21, .615)))}
# the flap over the slot, which a cartridge pushes down: its node (it stands open there, against the slot's
# back), and its hinge along the top (up, to the player): where its face, domed as the case is there, is level
# with the slot's rim when it's shut (.2751 at its edges), as far from one edge as from the other
FLAP = {"super-nintendo-us": ("snes_Elements27_Material_#958_0", (.2709, -.2694))}
FLAP_LINES = .25    # the two lines molded on it, of their height: all of it stood out of the case
# It was painted for the slot's back, dark and with no light on it: painted again (flap_paint) from the strip of
# the case behind the slot, as long and as deep, and the dirt of its own paint, lightly, more of it at the seams.
# Where that strip is in the picture: u and v for each z and x, and at 0
STRIP = ((.2215, .2881), (.2225, .2690))
STRIP_AT = -.554       # the strip's z and the shut flap's, added (the other way round, or they show the same marks)
FLAP_PAINT = (1024, 256)
FLAP_DIRT, SEAM_DIRT, FLAP_ROUGH = .24, .26, .67
SPAN = 2.0          # a coordinate's reach from its part's pivot
SIZE = 2048         # the largest side of a picture
QUALITY = {"base": 82, "orm": 72, "normal": 82}
BLANK = {"base": None, "orm": (255, 200, 0), "normal": (128, 128, 255)}   # (None: the picture's own middle color)
# other people's pictures painted on a model where nothing shows them (left, top, right, bottom of the picture):
# a cartridge's old label under the game's, a sticker's shadow under the disc
HIDDEN = {"playstation": [(0, .59, .085, .73)], "super-nintendo-us": [(.806, .513, .957, .593), (.02, .56, .062, .69)]}

# a floor right under that button, lowered so there's room to press it: its node, the box round it, how far
FLOOR = {"super-nintendo-us": ("snes_Elements19_Material_#958_0", ((-.135, .16, .245), (.135, .17, .73)), .06),
         "playstation": ("MainBody_LP_1_phong1_0", ((.58, .155, .335), (.86, .165, .615)), .06)}

# The cartridge's contacts (#268: it's held up to be blown on): the model's board is a plain bar.
# From the cartridge's middle: how far it reaches to each side, its edge, how far in the contacts
# go, its front and its back; and the 23 of them, two darker as the real ones are worn.
BOARD = dict(half=.258, edge=-.3585, inner=-.292, front=-.0115, back=-.0255)
PIN = dict(count=23, first=-.2365, step=.0215, half=.0072, worn=(7, 15))


def linear(c):
    return tuple(round(((v / 255 + .055) / 1.055) ** 2.4, 4) for v in c)


def contacts(parts, materials, groups):
    """the board's front and edge, and the gold on both, on the cartridge"""
    part = next(i for i, (n, _) in enumerate(parts) if n == "cartridge")
    b = BOARD

    def plain(color, rough, metal):
        materials.append((*linear(color), 1, rough, metal, 0, 0, 1, 0, -1, -1, -1, 0))
        return len(materials) - 1

    def face(mat, x0, x1, up, near):
        """a piece of the front (up) or of the edge, a hair off the board (near)"""
        if up:
            pos = [(x0, b["edge"], b["front"] + near), (x1, b["edge"], b["front"] + near), (x1, b["inner"], b["front"] + near), (x0, b["inner"], b["front"] + near)]
        else:
            pos = [(x0, b["edge"] - near, b["back"]), (x1, b["edge"] - near, b["back"]), (x1, b["edge"] - near, b["front"] + near), (x0, b["edge"] - near, b["front"] + near)]
        nrm = np.repeat([(0., 0, 1) if up else (0., -1, 0)], 4, axis=0)
        groups.setdefault((part, mat), []).append((np.array(pos) + parts[part][1], nrm, np.zeros((4, 2)), np.array([(0, 1, 2), (0, 2, 3)])))

    board, gold, worn = plain((22, 74, 48), .55, 0), plain((250, 200, 96), .32, 1), plain((196, 146, 66), .45, 1)
    for up in (True, False):
        face(board, -b["half"], b["half"], up, 0)
        for i in range(PIN["count"]):
            c = PIN["first"] + i * PIN["step"]
            face(worn if i in PIN["worn"] else gold, c - PIN["half"], c + PIN["half"], up, .0008)


def read_glb(path):
    b = open(path, "rb").read()
    n = struct.unpack("<I", b[12:16])[0]
    return json.loads(b[20:20 + n]), b[28 + n:]


def accessor(j, blob, i):
    a = j["accessors"][i]
    v = j["bufferViews"][a["bufferView"]]
    kind = {5120: "i1", 5121: "u1", 5122: "<i2", 5123: "<u2", 5125: "<u4", 5126: "<f4"}[a["componentType"]]
    wide = {"SCALAR": 1, "VEC2": 2, "VEC3": 3, "VEC4": 4}[a["type"]]
    at = v.get("byteOffset", 0) + a.get("byteOffset", 0)
    size = np.dtype(kind).itemsize * wide
    step = v.get("byteStride", size)
    rows = np.frombuffer(blob, np.uint8, count=(a["count"] - 1) * step + size, offset=at)
    rows = np.lib.stride_tricks.as_strided(rows, (a["count"], size), (step, 1)).copy()
    out = rows.view(kind).reshape(a["count"], wide).astype(np.float64)
    if a.get("normalized"):
        out /= {"i1": 127, "u1": 255, "<i2": 32767, "<u2": 65535}[kind]
    return out


def matrix(node):
    if "matrix" in node:
        return np.array(node["matrix"], float).reshape(4, 4).T
    m = np.eye(4)
    x, y, z, w = node.get("rotation", (0, 0, 0, 1))
    m[:3, :3] = np.array([[1 - 2 * (y * y + z * z), 2 * (x * y - z * w), 2 * (x * z + y * w)],
                          [2 * (x * y + z * w), 1 - 2 * (x * x + z * z), 2 * (y * z - x * w)],
                          [2 * (x * z - y * w), 2 * (y * z + x * w), 1 - 2 * (x * x + y * y)]]) * np.array(node.get("scale", (1, 1, 1)))
    m[:3, 3] = node.get("translation", (0, 0, 0))
    return m


def tangents(pos, nrm, uv, idx):
    """each vertex's tangent and which way its bitangent goes, for the normal map"""
    t, bt = np.zeros_like(pos), np.zeros_like(pos)
    a, b, c = idx[:, 0], idx[:, 1], idx[:, 2]
    e1, e2, d1, d2 = pos[b] - pos[a], pos[c] - pos[a], uv[b] - uv[a], uv[c] - uv[a]
    det = d1[:, 0] * d2[:, 1] - d2[:, 0] * d1[:, 1]
    k = np.where(np.abs(det) > 1e-14, 1 / np.where(det == 0, 1, det), 0)[:, None]
    ft, fb = (e1 * d2[:, 1:] - e2 * d1[:, 1:]) * k, (e2 * d1[:, :1] - e1 * d2[:, :1]) * k
    for v in (a, b, c):
        np.add.at(t, v, ft)
        np.add.at(bt, v, fb)
    t -= nrm * (t * nrm).sum(1, keepdims=True)
    long = np.linalg.norm(t, axis=1, keepdims=True)
    other = np.cross(nrm, np.where(np.abs(nrm[:, :1]) < .9, [[1., 0, 0]], [[0, 1., 0]]))
    t = np.where(long > 1e-9, t / np.maximum(long, 1e-9), other / np.maximum(np.linalg.norm(other, axis=1, keepdims=True), 1e-9))
    # (a picture's v runs down, the normal map's green up)
    return t, np.where((np.cross(nrm, t) * -bt).sum(1) < 0, -1., 1.)


def only_used(im, tris, use, hidden):
    """the picture with every part no triangle has on it blank (what was taken off a model, a
    controller, a sticker, is still on its pictures), and the hidden places painted over"""
    small = 1024
    mask = Image.new("L", (small, small), 0)
    d = ImageDraw.Draw(mask)
    for t in tris:
        d.polygon([(float(u) * small, float(v) * small) for u, v in t], fill=255, outline=255)
    mask = mask.filter(ImageFilter.MaxFilter(9)).resize(im.size, Image.NEAREST)
    a = np.asarray(im)
    plain = BLANK[use] or tuple(int(c) for c in np.median(a[np.asarray(mask) > 0], axis=0))
    out = Image.new("RGB", im.size, plain)
    out.paste(im, (0, 0), mask)
    if use == "base":
        for x0, y0, x1, y1 in hidden:
            box = [round(x0 * im.width), round(y0 * im.height), round(x1 * im.width), round(y1 * im.height)]
            part = np.asarray(out.crop(box)).reshape(-1, 3)
            grey = part[(part.max(1).astype(int) - part.min(1)) < 24]
            out.paste(tuple(int(c) for c in np.median(grey if len(grey) else part, axis=0)), box)
    return out


def flap_paint(j, blob, material, at, uv, hinge):
    """the shut flap's top from above: across, and from its hinge to the player. at, uv: its face's corners"""
    def picture(tex):
        v = j["bufferViews"][j["images"][j["textures"][tex["index"]]["source"]]["bufferView"]]
        o = v.get("byteOffset", 0)
        return np.asarray(Image.open(io.BytesIO(blob[o:o + v["byteLength"]])).convert("RGB")).astype(float)

    def taken(im, u, v):
        h, w = im.shape[:2]
        return im[(v * h).astype(int) % h, (u * w).astype(int) % w]

    def soft(a, r):
        return np.asarray(Image.fromarray(np.uint8(np.clip(a * 128, 0, 255))).filter(ImageFilter.GaussianBlur(r))) / 128.

    m = j["materials"][material]
    base, orm = picture(m["pbrMetallicRoughness"]["baseColorTexture"]), picture(m["pbrMetallicRoughness"]["metallicRoughnessTexture"])
    w, h = FLAP_PAINT
    lo, hi = at.min(0), at.max(0)
    x, y = np.meshgrid(lo[0] + (hi[0] - lo[0]) * (np.arange(w) + .5) / w, hi[1] - (hi[1] - lo[1]) * (np.arange(h) + .5) / h)
    (du, u0), (dv, v0) = STRIP
    u, v = du * (STRIP_AT - (sum(hinge) - y)) + u0, dv * -x + v0
    case = taken(base, u, v) * (.7 + .3 * taken(orm, u, v)[..., :1] / 255)
    # its own paint, as a share of its middle grey: over 1 lighter, under 1 dirt
    to = np.linalg.lstsq(np.c_[at[:, :2], np.ones(len(at))], uv, rcond=None)[0]
    own = taken(base, *np.moveaxis(np.stack([x, y, np.ones_like(x)], -1) @ to, -1, 0))
    own = own / np.median(own, axis=(0, 1))
    dirt = np.clip(1.06 - own, 0, .5) * FLAP_DIRT
    # the seams: darkest at the edge, broken up by the same dirt
    edge = np.minimum(np.minimum(np.arange(w) + .5, w - np.arange(w) - .5)[None] * (hi[0] - lo[0]) / w, np.minimum(np.arange(h) + .5, h - np.arange(h) - .5)[:, None] * (hi[1] - lo[1]) / h)
    grain = own.mean(2) - soft(own.mean(2), 24)
    grain = np.clip(.55 - 2.2 * grain / max(grain.std() * 4, 1e-6), 0, 1.3)
    seam = np.exp(-edge / .011) * SEAM_DIRT * grain
    out = case * (1 - dirt) * (1 - seam[..., None] * np.array([.94, 1, 1.02]))
    return Image.fromarray(np.uint8(np.clip(np.round(out), 0, 255)))


def bake(kit, name):
    j, blob = read_glb(os.path.join(kit, name + ".glb"))
    # which parts of each picture are on something
    used = {}
    for m in j["meshes"]:
        for q in m["primitives"]:
            if "TEXCOORD_0" not in q["attributes"]:
                continue
            a = j["materials"][q["material"]]
            uv = accessor(j, blob, q["attributes"]["TEXCOORD_0"])
            t = uv[accessor(j, blob, q["indices"]).astype(int).reshape(-1, 3)] if "indices" in q else uv.reshape(-1, 3, 2)
            t = t - np.floor(t.min(axis=1, keepdims=True))
            t = np.concatenate([t] + [t - np.array(s) for s in ((1, 0), (0, 1), (1, 1)) if t.max() > 1])
            for x in (a["pbrMetallicRoughness"].get("baseColorTexture"), a["pbrMetallicRoughness"].get("metallicRoughnessTexture"), a.get("normalTexture")):
                if x:
                    used.setdefault(x["index"], []).extend(t)
    parts, materials, pictures, groups = [("body", np.zeros(3))], [], [], {}
    pics, mats = {}, {}

    def picture(tex, use):
        if not tex:
            return -1
        i = j["textures"][tex["index"]]["source"]
        if (i, use) not in pics:
            v = j["bufferViews"][j["images"][i]["bufferView"]]
            at = v.get("byteOffset", 0)
            im = Image.open(io.BytesIO(blob[at:at + v["byteLength"]])).convert("RGB")
            if max(im.size) > SIZE:
                im = im.resize([round(s * SIZE / max(im.size)) for s in im.size], Image.LANCZOS)
            im = only_used(im, used[tex["index"]], use, HIDDEN.get(name, []))
            o = io.BytesIO()
            im.save(o, "WEBP", quality=QUALITY[use], method=6)
            if o.getvalue() in pictures:
                pics[(i, use)] = pictures.index(o.getvalue())
            else:
                pics[(i, use)] = len(pictures)
                pictures.append(o.getvalue())
        return pics[(i, use)]

    def material(i, kind):
        if (i, kind) not in mats:
            m = j["materials"][i]
            p = m["pbrMetallicRoughness"]
            mats[(i, kind)] = len(materials)
            if kind == 2 and name == "dreamcast":   # (its picture is see-through there: plain, as the case round it)
                mats[(i, kind)] = len(materials)
                materials.append((.72, .71, .69, 1, .6, 0, .05, .04, 1, 0, -1, -1, -1, kind))
                return mats[(i, kind)]
            own = kind in (1, 3)   # (the grid the kit has for the game's picture isn't baked)
            more = m.get("extensions", {})
            coat = more.get("KHR_materials_clearcoat", {})
            materials.append((*p.get("baseColorFactor", (1, 1, 1, 1)), p.get("roughnessFactor", 1), p.get("metallicFactor", 1),
                              coat.get("clearcoatFactor", 0), coat.get("clearcoatRoughnessFactor", 0),
                              more.get("KHR_materials_specular", {}).get("specularFactor", 1),
                              m["occlusionTexture"].get("strength", 1) if "occlusionTexture" in m else 0,
                              -1 if own else picture(p.get("baseColorTexture"), "base"), picture(p.get("metallicRoughnessTexture"), "orm"),
                              picture(m.get("normalTexture"), "normal"), kind))
        return mats[(i, kind)]

    def flap(i, at, uv):
        """its own material: painted again, its place in the picture its place from above"""
        o = io.BytesIO()
        flap_paint(j, blob, i, at, uv, FLAP[name][1]).save(o, "WEBP", quality=88, method=6)
        pictures.append(o.getvalue())
        materials.append((1, 1, 1, 1, FLAP_ROUGH, 0, 0, 0, 1, 0, len(pictures) - 1, -1, -1, 0))
        return len(materials) - 1

    def opens(at):
        at = at.reshape(-1, 3)
        parts.append(("open", (at.min(0) + at.max(0)) / 2))
        return len(parts) - 1

    def walk(i, up, part, kind):
        node = j["nodes"][i]
        m = up @ matrix(node)
        called = node.get("name", "")
        if called in PARTS:
            parts.append((called, m[:3, 3].copy()))
            part = len(parts) - 1
        if name in FLAP and called == FLAP[name][0]:
            parts.append(("flap", np.array([0, *FLAP[name][1]])))
            part = len(parts) - 1
        kind = {"disc-face": 1, "label": 1, "label-fold": 3, "light": 2}.get(called, kind)
        if "mesh" in node:
            for q in j["meshes"][node["mesh"]]["primitives"]:
                pos = accessor(j, blob, q["attributes"]["POSITION"]) @ m[:3, :3].T + m[:3, 3]
                if name in FLOOR and called == FLOOR[name][0]:
                    _, (low, high), down = FLOOR[name]
                    pos[((pos > low) & (pos < high)).all(axis=1), 1] -= down
                if parts[part][0] == "flap":
                    face = pos[(np.abs(pos[:, 0]) > .4) & (pos[:, 2] > -.27)]      # (its face where there's no line on it)
                    high = np.unique(np.round(face[:, 1], 3))
                    bow = np.interp(pos[:, 1], high, [face[np.round(face[:, 1], 3) == h, 2].max() for h in high])
                    pos[:, 2] -= np.maximum(pos[:, 2] - bow, 0) * (1 - FLAP_LINES)
                turn = np.linalg.inv(m[:3, :3])
                nrm = accessor(j, blob, q["attributes"]["NORMAL"]) @ turn
                nrm /= np.maximum(np.linalg.norm(nrm, axis=1, keepdims=True), 1e-12)
                uv = accessor(j, blob, q["attributes"]["TEXCOORD_0"]) if "TEXCOORD_0" in q["attributes"] else np.zeros((len(pos), 2))
                idx = accessor(j, blob, q["indices"]).astype(int) if "indices" in q else np.arange(len(pos))[:, None]
                idx = idx.reshape(-1, 3)
                if np.linalg.det(m[:3, :3]) < 0:
                    idx = idx[:, ::-1]
                if parts[part][0] == "flap":
                    top = (nrm[:, 2] > .95) & (np.abs(pos[:, 2] - bow) < .001)
                    mats[(q["material"], "flap")] = flap(q["material"], pos[top], uv[top])
                    lo, hi = pos[top].min(0), pos[top].max(0)
                    uv = np.clip(np.stack([(pos[:, 0] - lo[0]) / (hi[0] - lo[0]), (hi[1] - pos[:, 1]) / (hi[1] - lo[1])], 1), .002, .998)
                uv = uv - np.floor(uv[idx].min(axis=(0, 1)))   # (a picture repeats: the same place, from 0 up)
                if kind in (1, 3):
                    uv[:, 1] = 1 - uv[:, 1]                    # (a game's picture is given top row first)
                node_of, box = OPEN[name]
                own = np.zeros(len(idx), bool)
                if called == node_of and part == 0:
                    own[:] = True if box is None else ((pos[idx] > box[0]) & (pos[idx] < box[1])).all(axis=(1, 2))
                for its, tri in ((opens(pos[idx[own]]) if own.any() else 0, idx[own]), (part, idx[~own])):
                    if len(tri):
                        keep, back = np.unique(tri, return_inverse=True)
                        groups.setdefault((its, mats[(q["material"], "flap")] if parts[its][0] == "flap" else material(q["material"], kind)), []).append((pos[keep], nrm[keep], uv[keep], back.reshape(-1, 3)))
        for k in node.get("children", []):
            walk(k, m, part, kind)

    for r in j["scenes"][j.get("scene", 0)]["nodes"]:
        walk(r, np.eye(4), 0, 0)
    if name == "super-nintendo-us":
        contacts(parts, materials, groups)
    return write(name, parts, materials, pictures, groups)


def write(name, parts, materials, pictures, groups, pictures_wide=2):
    """the file; pictures_wide: how many times a picture may repeat over a triangle"""
    verts, index, draws, first, tris = [], [], [], 0, 0
    for (part, mat), pieces in sorted(groups.items()):
        rows, tri = [], []
        base = 0
        for pos, nrm, uv, idx in pieces:
            if uv[idx].max() > pictures_wide:
                sys.exit("%s: a picture repeated past %d times (%.2f)" % (name, pictures_wide, uv.max()))
            t, w = tangents(pos, nrm, uv, idx)
            at = pos - parts[part][1]
            if np.abs(at).max() > SPAN:
                sys.exit("%s: a part reaches %.2f from its pivot, over %.1f" % (name, np.abs(at).max(), SPAN))
            v = np.zeros(len(pos), dtype=[("p", "<i2", 4), ("n", "i1", 4), ("t", "i1", 4), ("uv", "<u2", 2)])
            v["p"][:, :3] = np.round(at / SPAN * 32767)
            v["n"][:, :3] = np.round(nrm * 127)
            v["t"][:, :3] = np.round(t * 127)
            v["t"][:, 3] = w * 127
            v["uv"] = np.round(np.clip(uv / pictures_wide, 0, 1) * 65535)
            rows.append(v)
            tri.append(idx + base)
            base += len(pos)
        v, i = np.concatenate(rows), np.concatenate(tri)
        v, back = np.unique(v, return_inverse=True)      # (the same corner once)
        i = back.reshape(-1)[i]
        i = i[(i[:, 0] != i[:, 1]) & (i[:, 1] != i[:, 2]) & (i[:, 0] != i[:, 2])]
        draws.append((part, mat, tris * 3, len(i) * 3))
        verts.append(v)
        index.append(i + first)
        first += len(v)
        tris += len(i)
    v, i = np.concatenate(verts), np.concatenate(index).astype("<u2")
    if len(v) > 65535:
        sys.exit("%s: too many corners (%d)" % (name, len(v)))
    block = struct.pack("<6I", len(parts), len(materials), len(pictures), len(v), i.size, len(draws))
    block += b"".join(struct.pack("<16s3f", n.encode(), *p) for n, p in parts)
    block += b"".join(struct.pack("<10f4i", *m) for m in materials)
    block += b"".join(struct.pack("<4I", *d) for d in draws)
    block += v.tobytes() + i.tobytes()
    packed = zlib.compress(block, 9)
    with open(os.path.join(OUT, name + ".con"), "wb") as f:
        f.write(MAGIC + struct.pack("<2I", len(packed), len(block)) + packed)
        for p in pictures:
            f.write(struct.pack("<I", len(p)) + p)
    return {n: p for n, p in parts}


def light(kit):
    """the room as surfaces of each roughness see it (GGX, seen straight on)"""
    r = np.fromfile(os.path.join(kit, "room.f32"), "<f4").reshape(-1, 7).astype(np.float64)
    way, solid, col = r[:, :3], r[:, 3:4], r[:, 4:]
    w, h, levels = 64, 32, 6
    out = []
    a = (np.arange(w) + .5) / w * 2 * np.pi - np.pi
    b = (np.arange(h) + .5) / h * np.pi
    n = np.stack([np.sin(b)[:, None] * np.sin(a), np.repeat(np.cos(b)[:, None], w, 1), -np.sin(b)[:, None] * np.cos(a)], -1).reshape(-1, 3)
    for k in range(levels):
        rough = max(k / (levels - 1), .06)
        cos = np.clip(n @ way.T, 0, 1)
        if k == levels - 1:
            weight = cos                                       # (rough all over: as a matt surface)
        else:
            nh2 = (1 + cos) / 2                                # (the half way between: n is the eye's way too)
            a2 = rough ** 4
            weight = np.where(cos > 0, a2 / (nh2 * (a2 - 1) + 1) ** 2 * cos, 0)
        weight = weight * solid.T
        out.append(weight @ col / weight.sum(1, keepdims=True))
    px = np.concatenate(out)
    m = np.clip(np.ceil(np.maximum(px.max(1), 1e-4) / 16 * 255), 1, 255)
    rgbm = np.concatenate([np.clip(np.round(px / (m[:, None] / 255 * 16) * 255), 0, 255), m[:, None]], 1).astype(np.uint8)
    with open(os.path.join(OUT, "light.con"), "wb") as f:
        f.write(b"RDSLIT1\0" + struct.pack("<3I", w, h, levels) + rgbm.tobytes())


# ---- the Xbox (#277): the prototype shown in 2000, the chrome X. The slot, the wear on the
# chrome and the X in the core are ours, as the owner approved them on Dec 28, 2026 (the
# workspace's ui-mockups/xbox-model/source/x.html, whose numbers these are)
K = .105                                   # the model's units to ours: a console 2 across
XBOX_TOP = 6.542 * K                       # the arms' flat ends
SLOT = (6.49 * K, XBOX_TOP, 2 * K)         # the slot's middle, along the top right arm's end
XBOX_DISC = 3.1 * K                        # the disc's radius
WORN = 8                                   # the relief of the wear, so many times too strong in its picture (8 bits are few)
RELIEF, STEP = .05, 4                      # how strong it is, over how many of the picture's pixels


def as_webp(im, quality):
    o = io.BytesIO()
    im.convert("RGB").save(o, "WEBP", quality=quality, method=6)
    return o.getvalue()


SMUDGE_SIZE = 7   # pixels of 512: what's broader is a smudge
SMUDGES = .15    # how much of them is left (the owner on the Duo, Dec 29, 2026: .35 was still a bit much)


def without_smudges(g):
    """a roughness picture's broad cloudy patches taken out; the brushing and the scratches, finer, stay"""
    f = [np.fft.fftfreq(n) for n in g.shape]
    soft = np.exp(-2 * (np.pi * SMUDGE_SIZE) ** 2 * (f[0][:, None] ** 2 + f[1][None] ** 2))
    broad = np.fft.ifft2(np.fft.fft2(g) * soft).real       # (the picture repeats, and so does this)
    cloud = broad - np.median(broad)
    mottled = np.clip(np.abs(cloud) / (2 * cloud.std()), 0, 1)
    return np.median(broad) + cloud * SMUDGES + (g - broad) * (1 - .62 * (1 - SMUDGES) * mottled)


def wear(im, chrome):
    """the file's own wear (its roughness picture: brushing, scratches, a trace of its smudges),
    strong enough to see: how rough, and a slight relief"""
    g = without_smudges(np.asarray(im.convert("RGB"))[..., 1].astype(float))
    v = np.clip(g / 72 if chrome else (134 - g) / 86, 0, 1) ** (.9 if chrome else 1)
    low = .05 if chrome else .1
    rough = np.full(g.shape + (3,), 255.)
    rough[..., 1] = 255 * (low + (.42 - low) * v)
    slope = [(np.roll(v, -STEP // 2, axis) - np.roll(v, STEP // 2, axis)) * -RELIEF * WORN for axis in (1, 0)]
    n = np.stack([-slope[0], slope[1], np.ones_like(v)], -1)   # (the picture's rows run down, its green up)
    n /= np.linalg.norm(n, axis=2, keepdims=True)
    return [Image.fromarray(np.uint8(np.round(a))) for a in (rough, n * 127.5 + 127.5)]


def core(shine):
    """the core's face again, with the retail logo's X behind the file's lettering (the file has it
    upside down, as its corners take it): its color dark, how rough and metal, and lit"""
    size = 1024
    mask = np.asarray(shine.convert("RGB").resize((size, size), Image.LANCZOS))[..., 2].astype(float)
    mask = Image.fromarray(np.uint8(np.clip((mask - 20) / 190, 0, 1) * 255))
    yy, xx = np.mgrid[0:size, 0:size] + .5

    def at(x, y):
        return 512 + (x - 499) * 1.02, 512 - (y - 392) * 1.02

    def flip(a):
        return [(998 - q[0], q[1]) if len(q) == 2 else (998 - q[0], q[1], 998 - q[2], q[3]) for q in a]

    def filled(a):
        """a shape's mask: straight to a point, or bent past one to another"""
        pts = [at(*a[0])]
        for q in a[1:]:
            if len(q) == 2:
                pts.append(at(*q))
            else:
                p0, c, p1 = pts[-1], at(*q[:2]), at(*q[2:])
                pts += [tuple((1 - t) ** 2 * p0[i] + 2 * t * (1 - t) * c[i] + t * t * p1[i] for i in (0, 1)) for t in np.linspace(0, 1, 25)[1:]]
        big = Image.new("L", (size * 4, size * 4), 0)
        ImageDraw.Draw(big).polygon([(x * 4, y * 4) for x, y in pts], fill=255)
        return big.resize((size, size), Image.BOX)

    arm = [(499, 250), (797, 108), (690, 232, 590, 326), (590, 479), (540, 440, 499, 402)]
    leg = [(590, 356), (700, 515, 870, 673), (715, 585, 590, 479)]
    top = [(499, 250), (797, 108), (753, 155), (620, 225, 499, 272)]
    side = [(590, 340), (700, 500, 870, 673), (801, 630), (690, 490, 590, 356)]

    def paint(im, light, middle, dark, edge):
        def shape(a, x0, y0, x1, y1, c0, c1):
            (ax, ay), (bx, by) = at(x0, y0), at(x1, y1)
            t = np.clip(((xx - ax) * (bx - ax) + (yy - ay) * (by - ay)) / ((bx - ax) ** 2 + (by - ay) ** 2), 0, 1)[..., None]
            im.paste(Image.fromarray(np.uint8(np.round(np.array(c0) * (1 - t) + np.array(c1) * t))), (0, 0), filled(a))
        shape(flip(arm), 260, 160, 499, 430, light, middle)
        shape(arm, 520, 270, 640, 400, dark, light)
        shape(flip(leg), 420, 380, 250, 620, dark, light)
        shape(leg, 590, 380, 760, 620, dark, light)
        for a in (top, flip(top), side, flip(side)):
            shape(a, 499, 250, 499, 680, edge, edge)

    def letters(im, color, shadow=None):
        if shadow:
            soft = np.asarray(mask.filter(ImageFilter.GaussianBlur(4.5))) / 255.
            im.paste(shadow, (0, 0), Image.fromarray(np.uint8((1 - (1 - soft) ** 4) * 255)))
            im.paste(shadow, (0, 0), mask)
        im.paste(color, (0, 0), mask)

    dark = Image.new("RGB", (size, size), (18, 60, 0))
    paint(dark, (96, 150, 30), (70, 125, 24), (30, 88, 12), (120, 160, 90))
    letters(dark, (215, 222, 215), (6, 30, 0))
    d = np.hypot(xx - 512, yy - 512) / 512
    lit = Image.fromarray(np.uint8(np.round(np.stack([np.interp(d, (0, .55, 1), c) for c in ((0, 0, 8), (150, 120, 62), (28, 20, 0))], -1))))
    paint(lit, (112, 176, 8), (78, 146, 10), (12, 92, 10), (138, 190, 50))
    letters(lit, (255, 255, 255), (0, 52, 6))
    skin = Image.new("RGB", (size, size), (255, 40, 0))
    paint(skin, (255, 120, 0), (255, 120, 0), (255, 120, 0), (255, 70, 0))
    letters(skin, (255, 70, 120))
    return [im.resize((512, 512), Image.LANCZOS) for im in (dark, skin, lit)]


def xbox(path):
    j, blob = read_glb(path)

    def image(i):
        v = j["bufferViews"][j["images"][i]["bufferView"]]
        at = v.get("byteOffset", 0)
        return Image.open(io.BytesIO(blob[at:at + v["byteLength"]])).convert("RGB")

    pictures = [as_webp(im, q) for im, q in zip(wear(image(0), True) + wear(image(1), False) + core(image(3)), (94, 94, 94, 94, 90, 85, 90))]
    linear = [((v / 255 + .055) / 1.055) ** 2.4 for v in (0x8d, 0x90, 0x94)]
    chrome = (.86, .88, .9, 1)
    #            color, rough, metal, coat, coatRough, specular, shade; base, orm, normal, kind
    materials = [(*chrome, 1, 1, 0, 0, 1, 0, -1, 0, 1, 5),                  # the chrome
                 (*chrome, 1, 1, 0, 0, 1, 0, -1, 2, 3, 5),                  # the back and the vents
                 (0, 0, 0, 1, .5, 1, 0, 0, 1, 0, -1, -1, -1, 0),            # inside
                 (1, 1, 1, 1, 1, 1, 0, 0, 1, 0, 4, 5, 6, 4),                # the core
                 (0, 0, 0, 1, .5, .5, 0, 0, 1, 0, -1, -1, -1, 0),           # (the carbon behind the vents, black: its weave isn't seen)
                 (0, 0, 0, 1, 1, 0, 0, 0, 1, 0, -1, -1, -1, 0),             # the feet
                 (*linear, 1, .35, 1, 0, 0, 1, 0, -1, -1, -1, 0),           # the slot's lip
                 (.0006, .0006, .0006, 1, .6, 0, 0, 0, 1, 0, -1, -1, -1, 0),
                 (1, 1, 1, 1, .5, 0, .25, .3, 1, 0, -1, -1, -1, 1),         # the disc's face
                 (.62, .66, .64, 1, .18, 1, 0, 0, 1, 0, -1, -1, -1, 0)]     # its back and its rim
    parts = [("body", np.zeros(3)), ("light", np.zeros(3)), ("disc-spin", np.array(SLOT))]
    groups = {}
    for i, m in enumerate(j["meshes"]):
        q = m["primitives"][0]
        assert q["material"] == i
        pos, nrm, uv = (accessor(j, blob, q["attributes"][a]) for a in ("POSITION", "NORMAL", "TEXCOORD_0"))
        turn = np.array([[0, 0, -1], [0, 1, 0], [1, 0, 0]])                 # (its front looks along x)
        pos, nrm = pos @ turn.T * K, nrm @ turn.T
        idx = accessor(j, blob, q["indices"]).astype(int).reshape(-1, 3).ravel()
        uv = uv[idx] if i in (0, 1, 3) else np.zeros((len(idx), 2))
        uv = (uv.reshape(-1, 3, 2) - np.floor(uv.reshape(-1, 3, 2).min(1, keepdims=True))).reshape(-1, 2)
        # (a corner once for each place of the picture it has)
        rows, back = np.unique(np.concatenate([pos[idx], nrm[idx], uv], 1), axis=0, return_inverse=True)
        groups[(1 if i == 3 else 0, i)] = [(rows[:, :3], rows[:, 3:6], rows[:, 6:], back.reshape(-1, 3))]

    def box(mat, size, at):
        pos, nrm, idx = [], [], []
        for axis in range(3):
            for side in (-1, 1):
                a, b = (axis + 1) % 3, (axis + 2) % 3
                n = np.eye(3)[axis] * side
                first = len(pos)
                for s, t in ((-1, -1), (1, -1), (1, 1), (-1, 1)):
                    pos.append((n + np.eye(3)[a] * s + np.eye(3)[b] * t) * np.array(size) / 2 + at)
                    nrm.append(n)
                idx += [(first, first + 1, first + 2), (first, first + 2, first + 3)] if side > 0 else [(first, first + 2, first + 1), (first, first + 3, first + 2)]
        groups[(0, mat)] = [(np.array(pos), np.array(nrm), np.zeros((len(pos), 2)), np.array(idx))]

    x, y, z = SLOT
    box(6, (6.75 * K, .012, .1), (x, y + .004, z))
    box(7, (6.5 * K, .004, .032), (x, y + .0115, z))
    # the disc, lying flat as the others' do, its picture's top away from the player
    n, thick = 96, .012 * XBOX_DISC
    a = np.arange(n + 1) / n * 2 * np.pi
    ring = np.stack([np.sin(a), np.zeros(n + 1), -np.cos(a)], 1)
    quads = np.array([t for i in range(n) for t in ((i, i + 1, n + 2 + i), (i, n + 2 + i, n + 1 + i))])

    def band(mat, inner, outer, nrm, uv):
        """between two rings of the disc, its sides seen from where nrm points"""
        pos = np.concatenate([inner, outer])
        c = pos[quads[0]]
        way = np.dot(np.cross(c[1] - c[0], c[2] - c[0]), nrm[0]) > 0
        groups.setdefault((2, mat), []).append((pos + SLOT, nrm, uv, quads if way else quads[:, ::-1]))

    up = np.array([0, thick, 0])
    for mat, side in ((8, 1), (9, -1)):
        inner, outer = ring * XBOX_DISC * .127 + up * side, ring * XBOX_DISC + up * side
        flat = np.concatenate([ring * .127, ring])
        band(mat, inner, outer, np.repeat([[0., side, 0]], 2 * n + 2, 0), np.stack([flat[:, 0] / 2 + .5, flat[:, 2] / 2 + .5], 1))
    band(9, ring * XBOX_DISC + up, ring * XBOX_DISC - up, np.concatenate([ring, ring]), np.zeros((2 * n + 2, 2)))
    return write(XBOX, parts, materials, pictures, groups, 4)


def loft(path):
    """the hall the Xbox's chrome reflects: half its color, turned 240 degrees, 1.35 as bright"""
    b = open(path, "rb").read()
    at = b.index(b"\n\n") + 2
    end = b.index(b"\n", at)
    _, high, _, wide = b[at:end].split()
    high, wide, at = int(high), int(wide), end + 1
    px = np.zeros((high, wide, 4), np.uint8)
    for y in range(high):
        assert b[at] == 2 and b[at + 1] == 2, "not run-length coded"
        at += 4
        for c in range(4):
            x = 0
            while x < wide:
                n = b[at]
                if n > 128:
                    px[y, x:x + n - 128, c] = b[at + 1]
                    x, at = x + n - 128, at + 2
                else:
                    px[y, x:x + n, c] = np.frombuffer(b, np.uint8, n, at + 1)
                    x, at = x + n, at + 1 + n
    col = px[..., :3] * 2. ** (px[..., 3:].astype(int) - 136)
    col = (col + (col @ [.3, .59, .11])[..., None]) / 2 * 1.35
    w, h, levels = 512, 256, 8
    # how far each roughness blurs it, in radians: three.js's own steps (PMREMGenerator), in which
    # the look was approved (true GGX's long tails turn this chrome milky)
    blur = [.004] + list(np.interp([.1, .2, .3, .4, .5, .6], [.1, .21, .305, .4, .533, .667, .8], [.0135, .0625, .125, .215, .35, .446, .526]))
    r = np.radians(-240)
    out = []
    for k in range(levels):
        less = small = 1 if k < 2 else 2 if k == 2 else 4          # (rougher: a smaller room does)
        src = col.reshape(high // less, less, wide // less, less, 3).mean((1, 3)).astype(np.float32)
        sh, sw = src.shape[:2]
        # the picture's own ways: its middle column along x, z after it
        a, b2 = (np.arange(sw) + .5) / sw * 2 * np.pi, (np.arange(sh) + .5) / sh * np.pi
        way = np.stack([-np.sin(b2)[:, None] * np.cos(a), np.repeat(np.cos(b2)[:, None], sw, 1), -np.sin(b2)[:, None] * np.sin(a)], -1).astype(np.float32)
        ow, oh = w // small, h // small
        a, b1 = (np.arange(ow) + .5) / ow * 2 * np.pi, (np.arange(oh) + .5) / oh * np.pi
        got = np.zeros((oh, ow, 3), np.float32)
        for y in range(oh):
            x, z = -np.sin(a) * np.sin(b1[y]), np.cos(a) * np.sin(b1[y])
            n = np.stack([np.cos(r) * x + np.sin(r) * z, np.full(ow, np.cos(b1[y])), -np.sin(r) * x + np.cos(r) * z], 1).astype(np.float32)
            near = np.arange(sh) if k == levels - 1 else np.nonzero(np.abs(b2 - b1[y]) < max(4 * blur[k], 2 * np.pi / sh))[0]
            cos = np.clip(n @ way[near].reshape(-1, 3).T, 0 if k == levels - 1 else -1, 1)
            weight = cos if k == levels - 1 else np.exp((cos - 1) / blur[k] ** 2)   # (the last: as a matt surface)
            weight = weight * np.repeat(np.sin(b2[near]), sw).astype(np.float32)
            got[y] = weight @ src[near].reshape(-1, 3) / weight.sum(1, keepdims=True)
        m = np.clip(np.ceil(np.maximum(got.max(2, keepdims=True), 1e-4) / 16 * 255 / 8) * 8, 8, 255)
        px = np.concatenate([np.clip(np.round(got / (m / 255 * 16) * 255), 0, 255), m], 2).astype(np.uint8)
        out.append(np.diff(px, axis=1, prepend=np.uint8(0)).transpose(2, 0, 1).tobytes())
    packed = zlib.compress(b"".join(out), 9)
    with open(os.path.join(OUT, "loft.con"), "wb") as f:
        f.write(b"RDSLIT2\0" + struct.pack("<4I", w, h, levels, len(packed)) + packed)


# ---- the VMU (#207): not a console, the memory card with a screen, in VMU Manager
VMU = "vmu"
VMU_HIGH = 2                               # it's 2 high, standing, its face to the player
VMU_CAP = -.835                            # the file has its cap floating above it: down onto its ledges (the file's units)


def vmu_paint(im):
    """its picture without what its owner wrote on it: the battery's door plain where a strip of tape
    was, and the back's letters under the mirrored other side, which has the same holes"""
    a = im.copy()
    door = tuple(int(v) for v in np.median(np.asarray(im.crop((170, 300, 360, 380))).reshape(-1, 3), axis=0))
    ImageDraw.Draw(a).rounded_rectangle((147, 386, 379, 576), 15, fill=door)
    left = im.crop((109, 680, 211, 745)).transpose(Image.FLIP_LEFT_RIGHT)
    a.paste(left, (314, 680))
    return a


def vmu(path):
    j, blob = read_glb(path)
    v = j["bufferViews"][j["images"][0]["bufferView"]]
    at = v.get("byteOffset", 0)
    picture = vmu_paint(Image.open(io.BytesIO(blob[at:at + v["byteLength"]])).convert("RGB"))
    k = VMU_HIGH / (2.566 + VMU_CAP + 1.843)
    middle = np.array([-.017, (2.566 + VMU_CAP - 1.843) / 2, -.08])
    #            color, rough, metal, coat, coatRough, specular, shade; base, orm, normal, kind
    materials = [(1, 1, 1, 1, .52, 0, 0, 0, 1, 0, 0, -1, -1, 0),       # all of it, by its picture
                 (1, 1, 1, 1, .6, 0, .35, .12, 1, 0, -1, -1, -1, 1)]         # its screen, what's on it given
    parts, groups = [("body", np.zeros(3)), ("screen", np.zeros(3))], {}
    for mesh in j["meshes"]:
        q = mesh["primitives"][0]
        pos, nrm, uv = (accessor(j, blob, q["attributes"][a]) for a in ("POSITION", "NORMAL", "TEXCOORD_0"))
        idx = accessor(j, blob, q["indices"]).astype(int).reshape(-1, 3)
        pos[pos[:, 1] > 1.9, 1] += VMU_CAP
        glass = (uv[idx][..., 0] > .565).all(1) & (uv[idx][..., 0] < .853).all(1) & (uv[idx][..., 1] > .455).all(1) & (uv[idx][..., 1] < .7).all(1) & (np.ptp(uv[idx][..., 0], axis=1) > .2)
        for part, tri in ((0, idx[~glass]), (1, idx[glass])):
            if not len(tri):
                continue
            keep, back = np.unique(tri, return_inverse=True)
            p, t = pos[keep], uv[keep]
            if part:                                                         # (its own picture's corners: top row first)
                lo, hi = p.min(0), p.max(0)
                t = np.stack([(p[:, 0] - lo[0]) / (hi[0] - lo[0]), (hi[1] - p[:, 1]) / (hi[1] - lo[1])], 1)
                print("the screen: %.3f wide for 1 high" % ((hi[0] - lo[0]) / (hi[1] - lo[1])))
            groups.setdefault((part, part), []).append(((p - middle) * k, nrm[keep], t, back.reshape(-1, 3)))
    return write(VMU, parts, materials, [as_webp(picture, 92)], groups)


def check():
    total = 0
    for name in NAMES + [XBOX, VMU]:
        path = os.path.join(OUT, name + ".con")
        b = open(path, "rb").read()
        assert b[:8] == MAGIC, path
        small, large = struct.unpack("<2I", b[8:16])
        d = zlib.decompress(b[16:16 + small])
        assert len(d) == large, path
        parts, mats, pics, verts, idx, draws = struct.unpack("<6I", d[:24])
        assert len(d) == 24 + parts * 28 + mats * 56 + draws * 16 + verts * 20 + idx * 2, path
        names = [d[24 + k * 28:40 + k * 28].rstrip(b"\0").decode() for k in range(parts)]
        i = np.frombuffer(d, "<u2", idx, len(d) - idx * 2)
        assert i.max() < verts, path
        at, sizes = 16 + small, []
        for _ in range(pics):
            n = struct.unpack("<I", b[at:at + 4])[0]
            sizes.append("%dx%d %d KB" % (*Image.open(io.BytesIO(b[at + 4:at + 4 + n])).size, n // 1024))
            at += 4 + n
        assert at == len(b), path
        total += len(b)
        print("%s: %d KB, %d triangles, %d corners, %d draws; %s; pictures %s" % (name, len(b) // 1024, idx // 3, verts, draws, ", ".join(names), ", ".join(sizes)))
    print("all: %.1f MB" % (total / 1e6))


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--kit", metavar="FOLDER")
    ap.add_argument("--xbox", metavar="GLB")
    ap.add_argument("--loft", metavar="HDR")
    ap.add_argument("--vmu", metavar="GLB")
    ap.add_argument("--check", action="store_true")
    a = ap.parse_args()
    if not (a.kit or a.xbox or a.loft or a.vmu or a.check):
        ap.error("--kit FOLDER, --xbox GLB, --loft HDR, --vmu GLB, or --check")
    if a.kit:
        os.makedirs(OUT, exist_ok=True)
        for name in NAMES:
            bake(a.kit, name)
        light(a.kit)
    if a.xbox:
        xbox(a.xbox)
    if a.loft:
        loft(a.loft)
    if a.vmu:
        vmu(a.vmu)
    check()


if __name__ == "__main__":
    main()
