"""The mapping kit's records, slots and playing (#213): a save's records and
their check sums, a game's arrays as a table, and pressing buttons at random
to get somewhere. tools/ramkit.py record, sums, slots and reach."""
import os
import random
import re

import numpy as np

# ---- check sums ----
# written in a name's lines: `sums +02 = sum16 +04:+116; +00 = xor16 +04:+116`, or with a number it's taken
# from, `+8D = 5A5A - sum8 +00:+8D`, or added to, `+00 = 0001 + sum16 ...`. sum8: bytes, sum16: words; the
# sum is two bytes. The places are from the record's beginning, in hex.
_SUM = re.compile(r"\+([0-9A-Fa-f]+)\s*=\s*(?:([0-9A-Fa-f]{1,4})\s*([-+])\s*)?(sum8|sum16|xor16)\s*\+([0-9A-Fa-f]+):\+([0-9A-Fa-f]+)")


class Sum:
    def __init__(self, at, how, start, end, take=False, add=0):
        self.at, self.how, self.start, self.end, self.take, self.add = at, how, start, end, take, add

    def text(self):
        k = "%04X %s " % (self.add, "-" if self.take else "+") if self.add or self.take else ""
        return "+%02X = %s%s +%02X:+%02X" % (self.at, k, self.how, self.start, self.end)

    def of(self, b):
        part = np.frombuffer(bytes(b[self.start:self.end]), np.uint8 if self.how == "sum8" else "<u2")
        v = int(np.bitwise_xor.reduce(part)) if self.how == "xor16" else int(part.sum(dtype=np.uint64))
        return ((self.add - v) if self.take else (self.add + v)) & 0xFFFF

    def held(self, b):
        return b[self.at] | b[self.at + 1] << 8


def read_sums(lines):
    out = []
    for line in lines:
        if line.startswith("sums "):
            for part in line[5:].split(";"):
                m = _SUM.fullmatch(part.strip())
                if not m:
                    raise ValueError("not a check sum: %s" % part.strip())
                out.append(Sum(int(m[1], 16), m[4], int(m[5], 16), int(m[6], 16), m[3] == "-", int(m[2] or "0", 16)))
    return out


def put_right(b, sums):
    """a changed record's sums, right again (a sum may cover another: until none changes)"""
    for _ in range(len(sums) + 1):
        for s in sums:
            v = s.of(b)
            b[s.at], b[s.at + 1] = v & 0xFF, v >> 8
    if any(s.of(b) != s.held(b) for s in sums):
        raise ValueError("the sums cover each other: none can be right")


def find_sums(records, edge=16):
    """every sum all the records have: two bytes near one end that are the sum of the rest, or of all but a few bytes
    at the ends, taken from or added to one number, the same in all. [Sum], the widest first"""
    n = min(len(r) for r in records)
    r8 = np.stack([np.frombuffer(bytes(r[:n]), np.uint8) for r in records]).astype(np.int64)
    places = [p for p in range(n - 1) if p < edge or p >= n - edge]
    held = {p: r8[:, p] | r8[:, p + 1] << 8 for p in places}
    out = []
    for how in ("sum8", "sum16", "xor16"):
        for start in range(min(edge, n)):
            v = r8[:, start:]
            if how == "sum8":
                run, step = np.cumsum(v, axis=1), 1
            else:
                w = v[:, :v.shape[1] // 2 * 2]
                w = w[:, 0::2] | w[:, 1::2] << 8
                run, step = (np.cumsum(w, axis=1) if how == "sum16" else np.bitwise_xor.accumulate(w, axis=1)), 2
            for k in range(run.shape[1] - 1, -1, -1):
                end = start + step * (k + 1)
                if end < n - edge or end - start < 8:
                    break
                got = run[:, k] & 0xFFFF
                if len(set(got.tolist())) < 2:
                    continue
                for p in places:
                    if start <= p < end and start <= p + 1 < end:
                        continue
                    for take in (False, True):
                        k0 = (held[p] + got if take else held[p] - got) & 0xFFFF
                        if (k0 == k0[0]).all() and not (how == "xor16" and (take or k0[0])):
                            out.append(Sum(p, how, start, end, take, int(k0[0])))
    return sorted(out, key=lambda s: (s.start - s.end, s.at))


def differ(records):
    """[(from, to)] where records of one shape aren't the same"""
    n = min(len(b) for b in records)
    ok = [len({b[i] for b in records}) > 1 for i in range(n)] + [False]
    out, start = [], None
    for i, d in enumerate(ok):
        if d and start is None:
            start = i
        elif not d and start is not None:
            out.append((start, i))
            start = None
    return out


# ---- arrays ----

def slot_rows(snap, index_of, arrays, all_rows=False):
    """[(the slot's offset, [each array's value])] of the slots where anything is; arrays: labels with a count"""
    each, count = arrays[0].each, min(a.count for a in arrays)
    out = []
    for k in range(count):
        vals = []
        for a in arrays:
            i = index_of(snap, a.addr) + k * a.each
            vals.append(int.from_bytes(snap.b[i:i + a.each].tobytes(), "little"))
        if all_rows or vals[0]:
            out.append((k * each, vals))
    return out


# ---- playing ----

class Way:
    """a place got to: the presses from the start, and where they led"""

    def __init__(self, score, cell, presses, frames, state):
        self.score, self.cell, self.presses, self.frames, self.state, self.tried = score, cell, presses, frames, state, 0


def tries(rng, moves, count, longest):
    """a few presses in a row, of random lengths"""
    return [(rng.choice(moves), rng.choice((4, 8, 14, 22, 32, 46, 64))) for _ in range(count)] if longest >= 64 else \
           [(rng.choice(moves), rng.randint(4, longest)) for _ in range(count)]


def pick(ways, n, rng):
    """the ones to go on from: the furthest, but less the more they've been tried"""
    order = sorted(ways.values(), key=lambda w: -w.score)
    weigh = [1.0 / (1 + k) ** 0.8 / (1 + w.tried) for k, w in enumerate(order)]
    return rng.choices(order, weigh, k=n)


def explore(play, start, moves, rounds, jobs, done, seed=1, say=print, each=4, count=3, longest=64):
    """play(way, [[(keys, frames)]...]) gives for each try, after each press, (score or None when it went wrong, cell,
    state); keeps the shortest way to each cell and goes on from the furthest. The best Way."""
    rng = random.Random(seed)
    ways = {start.cell: start}
    best = start
    for r in range(rounds):
        todo = pick(ways, jobs, rng)
        lots = [[tries(rng, moves, count, longest) for _ in range(each)] for _ in todo]
        for way, lot, got in zip(todo, lots, play(todo, lots)):
            way.tried += 1
            for presses, seen in zip(lot, got):
                so_far = list(way.presses)
                for press, (score, cell, state) in zip(presses, seen):
                    if score is None:
                        break
                    so_far = so_far + [press]
                    frames = sum(f for _, f in so_far)
                    had = ways.get(cell)
                    if had is None or frames < had.frames:
                        ways[cell] = Way(score, cell, so_far, frames, state)
                        if had:
                            ways[cell].tried = had.tried
        top = max(ways.values(), key=lambda w: (w.score, -w.frames))
        best = top
        there = done(ways.values())
        if r % 5 == 4 or there:
            say("round %d: %d places, the furthest %d in %d frames" % (r + 1, len(ways), best.score, best.frames))
        if there:
            return there
    return best
