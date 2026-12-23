"""The mapping kit's commands of #213's second list, as tools/ramkit.py calls
them: record and sums, slots, reach, layer and sprites. K is ramkit.py
itself; the work is in ramkit_data.py and ramkit_pics.py."""
import concurrent.futures
import os
import re
import shutil

import numpy as np
from PIL import Image

import ramkit_data as D
import ramkit_pics as P

HELP = """Saves and arrays:
  ramkit.py record FILE.srm WHERE [--set +0E=65...] [-o OUT.srm] [--like NAME]
        a file's record, and whether its check sums are right (a name's
        `sums` line says how they're made; --like: another name's). --set:
        changed, its sums put right, in a new file
  ramkit.py record A.srm B.srm... WHERE         where the records differ
  ramkit.py sums A.srm B.srm... WHERE...        finds how it's checked: at
        least two different records of one shape (from as many files or
        places); prints the `sums` line
  ramkit.py slots FILE.ram [NAME...] [--rows]   arrays as a table, a row a
        slot, where the first isn't 0 (--rows: all). NAME: an array's (its
        SIZE 2x26: 26 of 2 bytes), or 7E14C8,1x12; none: all those as long
        as the first

Getting there:
  ramkit.py reach GAME [STATE] (--up|--down) WHERE [--until ADDR=HEX...]
        [--while ADDR=HEX[:MASK]...] [--cells N] [--also WHERE,N]
        [--moves RIGHT,RIGHT+B...] [--rounds N] -o DIR
        presses buttons at random from the state, going on from where the
        address got furthest (a cell is N of it, and N of --also's); a try
        ends when a --while no longer holds. DIR/end.* and its presses

"""
PICTURES = """  ramkit.py layer FILE.state N -o PIC.png [--screen] [--map FILE:ADDR --cols N --rows N]
        background N whole, from its table; --map: from a table elsewhere,
        in work RAM. Says how much of it the snapshot's picture shows the same
  ramkit.py sprites FILE.state -o PIC.png [--only 3,4...] [--list]
        the sprites put together, where they stand
"""
NAMES = ("record", "sums", "slots", "reach", "layer", "sprites")


def parsers(cmd):
    p = cmd("record")
    p.add_argument("what", nargs="+", metavar="FILE... WHERE")
    p.add_argument("--set", nargs="+", default=[])
    p.add_argument("--like")
    p.add_argument("-o", "--out")
    p = cmd("sums")
    p.add_argument("what", nargs="+", metavar="FILE... WHERE...")
    p = cmd("slots")
    p.add_argument("snap")
    p.add_argument("names", nargs="*")
    p.add_argument("--rows", action="store_true")
    p = cmd("reach")
    p.add_argument("what", nargs="+", metavar="GAME [STATE]")
    g = p.add_mutually_exclusive_group(required=True)
    g.add_argument("--up")
    g.add_argument("--down")
    p.add_argument("--until", nargs="+", default=[])
    p.add_argument("--while", dest="hold", nargs="+", default=[])
    p.add_argument("--cells", type=int, default=16)
    p.add_argument("--also", default="")
    p.add_argument("--moves", default="RIGHT,RIGHT,RIGHT+B,RIGHT+Y,RIGHT+Y,RIGHT+Y+B,RIGHT+Y+B,RIGHT+A,LEFT,LEFT+Y+B,B,-,DOWN,UP,A")
    p.add_argument("--rounds", type=int, default=100)
    p.add_argument("--longest", type=int, default=64)
    p.add_argument("--seed", type=int, default=1)
    p.add_argument("--save")
    p.add_argument("-j", "--jobs", type=int, default=max(1, (os.cpu_count() or 2) - 1))
    p.add_argument("-o", "--out", required=True)
    p = cmd("layer")
    p.add_argument("state")
    p.add_argument("layer", type=int, choices=(1, 2, 3, 4))
    p.add_argument("-o", "--out", required=True)
    p.add_argument("--screen", action="store_true")
    p.add_argument("--map")
    p.add_argument("--cols", type=int, default=32)
    p.add_argument("--rows", type=int, default=28)
    p.add_argument("--bpp", type=int, choices=(2, 4, 8))
    p.add_argument("--scale", type=int, default=2)
    p = cmd("sprites")
    p.add_argument("state")
    p.add_argument("-o", "--out", required=True)
    p.add_argument("--only")
    p.add_argument("--list", action="store_true")
    p.add_argument("--scale", type=int, default=2)


def outside(K, path):
    if os.path.abspath(path).startswith(K.REPO + os.sep) and not os.path.abspath(path).startswith(os.path.join(K.REPO, "build") + os.sep):
        raise K.KitError("%s is in the repository: what's the game's stays out of it" % path)


def run(K, a):
    try:
        return globals()["cmd_" + a.cmd](K, a) or 0
    except (ValueError, P.PicError) as e:
        raise K.KitError(str(e))


def cmd_record(K, a):
    files = [w for w in a.what if os.path.exists(w)]
    labels = K.Labels(K.code_of(files, a.code))
    where = [K.parse_where(w if w.startswith("sram+") or labels.named(w.split(",")[0]) else "sram+" + w, labels) for w in a.what if w not in files]
    if not files or not where or (a.cmd == "record" and len(where) != 1):
        raise K.KitError("%s FILE... WHERE: sram+0008,278 or a name (--game CODE: whose names)" % a.cmd)
    got = [("%s %s" % (os.path.basename(f), w[3].split(",")[0]), bytearray(open(f, "rb").read()[w[1]:w[1] + w[2]])) for f in files for w in where]
    if a.cmd == "sums":
        found = D.find_sums([b for _, b in got])
        for s in found[:12]:
            print("sums " + s.text())
        print("%d way%s to make a check sum hold%s in all %d records" % (len(found), "s" * (len(found) != 1), "s" * (len(found) == 1), len(got)))
        return 0
    x = labels.named(a.like or a.what[-1].split(",")[0])
    sums = D.read_sums(x.how) if x else []
    if a.set:
        if len(files) != 1 or not a.out:
            raise K.KitError("--set changes one file, into another (-o)")
        outside(K, a.out)
        whole, b = bytearray(open(files[0], "rb").read()), got[0][1]
        for change in a.set:
            m = re.fullmatch(r"\+([0-9A-Fa-f]+)=((?:[0-9A-Fa-f]{2})+)", change)
            if not m or int(m[1], 16) + len(m[2]) // 2 > len(b):
                raise K.KitError("%s: not +PLACE=HEX, two digits a byte, in the record" % change)
            b[int(m[1], 16):int(m[1], 16) + len(m[2]) // 2] = bytes.fromhex(m[2])[::-1]
        D.put_right(b, sums)
        whole[where[0][1]:where[0][1] + len(b)] = b
        with open(a.out, "wb") as f:
            f.write(whole)
        print("%s: %s changed%s" % (a.out, ", ".join(a.set), ", its sums put right" if sums else
                                    "; no check sum is known for it (a name's `sums` line, --like): it may not load"))
    for name, b in got:
        print("%s, %d bytes%s" % (name, len(b), "".join("; +%02X is %04X, %s" % (s.at, s.held(b), "right" if s.of(b) == s.held(b) else "WRONG (%04X)" % s.of(b)) for s in sums)))
    if len(got) == 1:
        b = got[0][1]
        for i in range(0, len(b), 16):
            print("  +%03X  %s" % (i, b[i:i + 16].hex(" ").upper()))
        return 0
    for i, j in D.differ([b for _, b in got]):
        print("  +%03X  %s" % (i, " | ".join(b[i:j].hex(" ").upper() for _, b in got)))
    return 0


cmd_sums = cmd_record


def here(K, labels, word):
    """an array that has no name yet: 7E14C8,1x12"""
    m = re.fullmatch(r"([0-9A-Fa-f]+),(\d)x(\d+)", word)
    return K.Label(K.parse_addr(m[1], None, "snes")[0], int(m[2]), m[1], count=int(m[3])) if m else None


def cmd_slots(K, a):
    s = K.Snap(a.snap)
    labels = K.Labels(K.code_of([a.snap], a.code))
    them = [labels.named(n) or here(K, labels, n) for n in a.names] or [x for x in labels.all if x.count]
    if None in them or not them or not all(x.count for x in them):
        raise K.KitError("no arrays of these names in %s (SIZE 2x26: 26 of 2 bytes)" % labels.path)
    if not a.names:
        them = [x for x in them if x.count == them[0].count]
    rows = [["+%02X" % off] + ["%0*X" % (2 * x.each, v) for x, v in zip(them, vals)] for off, vals in D.slot_rows(s, K.index_of, them, a.rows)]
    head = ["slot"] + [x.name for x in them]
    wide = [max(len(r[k]) for r in rows + [head]) for k in range(len(head))]
    for r in [head] + rows:
        print("  ".join(v.rjust(n) for v, n in zip(r, wide)))


def picture(K, a, idx, seen, con, base):
    rgb = K.rgb15(con.colours)
    shot = np.array(Image.open(base + ".png").convert("RGB")) if os.path.exists(base + ".png") else None
    if shot is not None and seen is not None and shot.shape[1] == 256:
        same, has = P.same_as_screen(seen, rgb[seen], shot)
        print("the picture shows %d of its %d pixels there the same (%d%%)" % (same, has, 100 * same // max(has, 1)))
    outside(K, a.out)
    out = np.where((idx != 0)[..., None], rgb[idx], np.uint8(40)).astype(np.uint8)
    im = Image.fromarray(np.ascontiguousarray(out), "RGB")
    im.resize((im.width * a.scale, im.height * a.scale), Image.NEAREST).save(a.out)
    print("%s (%d x %d)" % (a.out, im.width, im.height))


def console(a):
    base = a.state[:-6] if a.state.endswith(".state") else a.state
    return base, P.Console(base + ".state", np.fromfile(base + ".vram", np.uint8))


def cmd_layer(K, a):
    base, con = console(a)
    words = None
    if a.map:
        path, _, at = a.map.rpartition(":")
        s = K.Snap(path)
        i = K.index_of(s, int(at, 16))
        if i is None or i + 2 * a.cols * a.rows > len(s.b):
            raise K.KitError("%s isn't in %s, or not all of the table is" % (at, path))
        words = np.frombuffer(s.b[i:i + 2 * a.cols * a.rows].tobytes(), "<u2").reshape(a.rows, a.cols)
    print(con.told(a.layer))
    idx = P.layer(con, a.layer, words, a.bpp)
    seen = P.window(con, a.layer, idx, 256, 224) if con.mode != 7 and not a.map else None
    picture(K, a, seen if a.screen and seen is not None else idx, seen, con, base)


def cmd_sprites(K, a):
    base, con = console(a)
    idx = P.sprites(con, [int(n) for n in a.only.split(",")] if a.only else None)
    for n, x, y, s in P.places(con) if a.list else []:
        w, h = P.SIZES[con.obj["sizes"]][int(s["large"])]
        k = int(s["tile"]) + (0x100 * (1 + con.obj["gap"]) if s["table"] else 0)
        print("sprite %3d at %4d,%4d  %2d x %2d  tile at video memory %04X  palette %d%s%s" % (
            n, x, y, w, h, (con.obj["tiles"] * 2 + 32 * k) & 0xFFFF, 8 + s["palette"], "  mirrored" * bool(s["hflip"]), "  upside down" * bool(s["vflip"])))
    picture(K, a, idx, idx, con, base)


def cmd_reach(K, a):
    outside(K, a.out)
    game = K.Game(*a.what[:2])
    given = game.state
    labels = K.names_for(game, a.code)

    def cond(text):
        where, _, v = text.partition("=")
        v, _, mask = v.partition(":")
        size = max(1, len(v) // 2)
        return K.parse_addr(where, labels, game.system)[0], size, int(v, 16), int(mask, 16) if mask else (1 << 8 * size) - 1

    def number(text, least):
        where, _, n = text.partition(",")
        at, size = K.parse_addr(where, labels, game.system)
        return at, min(size or least, 4), int(n or 16)
    goal, also = number(a.up or a.down, 2), number(a.also, 2) if a.also else None
    holds, until = [cond(c) for c in a.hold], [cond(c) for c in a.until]
    looks = ["peek %X %d" % x[:2] for x in [goal] + ([also] if also else []) + holds + until]
    reached = []

    def read(log):
        """[(the score or None, the cell, whether it's there)] of each look in a log"""
        v = [int.from_bytes(bytes.fromhex(x.replace(" ", "")), "little") for x in re.findall(r"^peek [0-9A-F]+: (.*)$", log, re.M)]
        out, k = [], 2 if also else 1
        for i in range(0, len(v), len(looks)):
            w = v[i:i + len(looks)]
            fits = [w[k + n] & c[3] == c[2] & c[3] for n, c in enumerate(holds + until)]
            met = bool(until) and all(fits[len(holds):])
            cell = (w[0] // a.cells, w[1] // also[2] if also else 0)
            out.append(((1 if a.up else -1) * w[0] if met or all(fits[:len(holds)]) else None, cell, met))
        return out

    work, count = os.path.join(os.path.abspath(a.out), "tries"), [0]
    first = os.path.join(work, "start")
    score, cell, _ = read(game.run(["wait 1", "save start"] + looks, first, a.save))[0]
    if score is None:
        raise K.KitError("a --while doesn't hold where it starts")
    game.state = None   # (each try loads its own)

    def one(k, way, lot):
        out = os.path.join(work, "%05d" % k)
        lines = []
        for t, presses in enumerate(lot):
            lines.append("load " + way.state)
            for p, (keys, frames) in enumerate(presses):
                lines += ["hold %s %d" % (keys, frames), "save t%d_%d" % (t, p), "load t%d_%d" % (t, p)] + looks
        got, res = iter(read(game.run(lines, out))), []
        for t, presses in enumerate(lot):
            seen = []
            for p in range(len(presses)):
                score, cell, met = next(got)
                seen.append((score, cell, os.path.join(out, "t%d_%d.state" % (t, p))))
                reached.extend([seen[-1][2]] * met)
            res.append(seen)
        return res

    def play(todo, lots):
        count[0] += len(todo)
        with concurrent.futures.ThreadPoolExecutor(a.jobs) as pool:
            return list(pool.map(one, range(count[0], count[0] + len(todo)), todo, lots))
    try:
        best = D.explore(play, D.Way(score, cell, [], 0, os.path.join(first, "start.state")), a.moves.split(","), a.rounds, a.jobs,
                         lambda ways: next((w for w in ways if w.state in reached), None), a.seed, longest=a.longest)
        # (played again whole, from the state given: what's kept is a run that `presses` can say. A state
        # taken and loaded after each press, as in the tries: neither leaves bsnes quite where it was)
        game.state = given
        score, _, met = read(game.run(["wait 1", "save step", "load step"] + [x for p in best.presses for x in ("hold %s %d" % p, "save step", "load step")] + looks + K.script_lines("snap end"), a.out, a.save))[0]
        os.remove(os.path.join(a.out, "step.state"))
        print("%s in %d frames, %d presses: %s/end.state" % ("there" if met else "as far as %X" % abs(score) if score is not None else "LOST: played again it went another way", best.frames, len(best.presses), a.out))
        return 0 if met or not until else 1
    finally:
        shutil.rmtree(work, ignore_errors=True)
