#!/usr/bin/env python3
"""Super Mario World (USA): every level's record, from the ROM and a save.

The reference for RetroDS's collection page (docs/games/super-mario-world.md).
Nothing here is a hand-written list of the game's levels: which levels there
are, their names, their map, whether they have a secret exit, Dragon Coins, a
3-up moon, 1-up checkpoints, a midway gate or a goal is all read from the ROM,
the way the game reads it.

    smw_records.py ROM                    the ROM's levels (no save)
    smw_records.py ROM SAVE.srm [FILE]    with file 1 to 3 of a battery save
    smw_records.py ROM DUMP.ram           with a work RAM dump (128 KB)
    ... --all       list levels not entered too (only levels with an exit to
                    record are ever listed)
    ... --strip     each level's rooms: size, midway, goal (the progress strip)
    ... --json      machine-readable

Where the game keeps it (USA; SMWDisX's names):
  OWL1TileData      $0C:F7DF  the overworld's layer 1 tiles, 2 x $400: the
                    main map, then the six submaps in one 32 x 32 grid. Each
                    half is four 16 x 16 quarters. Tiles $56 to $80 are level
                    tiles; the game numbers them 1, 2, 3... in this order
                    (CODE_04D7F2): that number is the translevel.
  events            $05:D608  translevel -> the event its normal exit sets
                    ($FF none); the secret exit sets the next one.
  LevelNames        $04:A0FC  translevel -> 2 bytes naming three pieces of
                    LevelNameStrings ($04:9AC5) through the tables at
                    $04:9C91, $04:9CCF, $04:9CED; layer 3 tile numbers (the
                    border draws them from its second page, + $100), the
                    last of a piece with bit 7 set.
  submap views      $04:9A0C  layer 1 scroll (x, y) of submaps 1 to 6.
  Layer1Ptrs        $05:E000  3 bytes a level (512); sprites $05:EC00 (bank 7)
  secondary exits   $05:F800  their destination level's low byte (512: the
                    exit's number, + $100 on a submap)
In RAM, saved (141 bytes from $1EA2, the save file):
  $1EA2 + translevel  bit 7 beaten, bit 6 midway passed (cleared when beaten),
                      bits 0-3 paths walked
  $1F02  events, 15 bytes, event n at byte n >> 3, bit $80 >> (n & 7)
  $1F27  switch palaces (green, yellow, blue, red), $1F2E exits found
In RAM, NOT saved (lost at power off, cleared at game over):
  $1F2F  all Dragon Coins of a level, $1F3C 1-up checkpoints, $1FEE moon:
         12 bytes each, translevel n at byte n >> 3, bit $80 >> (n & 7)
"""
import json
import sys

L1_TILES = 0x0CF7DF
EVENTS = 0x05D608
N_EVENTS = 0x5D
LEVEL_NAMES = 0x04A0FC
NAME_STRINGS = 0x049AC5
NAME_PARTS = (0x049C91, 0x049CCF, 0x049CED)
SUBMAP_VIEWS = 0x049A0C
LAYER1_PTRS = 0x05E000
SPRITE_PTRS = 0x05EC00
SEC_EXIT_LOW = 0x05F800
LEVEL_MODE_VERTICAL = 0x058417  # VerticalTable: checked in main()
NAME_WIDTH = 19     # the border draws a name's first 19 tiles (columns 11 to 29)

SAVE_SIZE = 143
RAM_SAVE = 0x1EA2
MAP_NAMES = ["main map", "Yoshi's Island", "Vanilla Dome", "Forest of Illusion",
             "Valley of Bowser", "Special", "Star World"]  # for this tool's printout only

# Layer 3 tile numbers of the border's font -> text, for this printout
FONT = {i: chr(65 + i) for i in range(26)}
FONT.update({0x1A: "!", 0x1B: ".", 0x1C: "-", 0x1D: ",", 0x1E: "?", 0x1F: " ",
             0x5A: "#", 0x5D: "'"})
FONT.update({0x64 + i: str(1 + i) for i in range(7)})
FONT.update({0x32: "IL", 0x33: "LU", 0x34: "SI", 0x35: "", 0x36: "", 0x37: "",
             0x38: "YE", 0x39: "LL", 0x3A: "OW", 0x3B: "", 0x3C: ""})


class Rom:
    def __init__(self, data):
        if len(data) % 1024 == 512:
            data = data[512:]
        self.d = data

    def off(self, a):
        return ((a >> 16) & 0x7F) * 0x8000 + (a & 0x7FFF)

    def b(self, a):
        return self.d[self.off(a)]

    def w(self, a):
        o = self.off(a)
        return self.d[o] | self.d[o + 1] << 8

    def bytes(self, a, n):
        o = self.off(a)
        return self.d[o:o + n]


def name_tiles(rom, translevel):
    """The level's name as the border draws it: layer 3 tile numbers."""
    v = rom.w(LEVEL_NAMES + translevel * 2)
    picks = ((v >> 8) & 0x1F, (v >> 4) & 0x0F, v & 0x0F)
    out = []
    for table, pick in zip(NAME_PARTS, picks):
        o = rom.w(table + pick * 2)
        while True:
            c = rom.b(NAME_STRINGS + o)
            out.append(c & 0x7F)
            if c & 0x80:
                break
            o += 1
    out = out[:NAME_WIDTH]
    while out and out[-1] == 0x1F:
        out.pop()
    return out


def name_text(tiles):
    return "".join(FONT.get(t, "<%02X>" % t) for t in tiles).strip()


def submap_of(rom, half, x, y):
    """Which map a tile is on: 0 the main map, else the submap whose view
    (the layer 1 scroll the game sets for it) has the tile nearest its middle."""
    if not half:
        return 0
    best, best_d = 0, None
    for n in range(6):
        vx = rom.w(SUBMAP_VIEWS + n * 4)
        vy = rom.w(SUBMAP_VIEWS + n * 4 + 2)
        vx -= 0x10000 if vx & 0x8000 else 0
        vy -= 0x10000 if vy & 0x8000 else 0
        d = abs(x * 16 + 8 - (vx + 128)) + abs(y * 16 + 8 - (vy + 112))
        if best_d is None or d < best_d:
            best, best_d = n + 1, d
    return best


def parse_level(rom, level):
    """One room (a level number, 0 to $1FF): what its data holds."""
    p = rom.bytes(LAYER1_PTRS + level * 3, 3)
    ptr = p[0] | p[1] << 8 | p[2] << 16
    head = rom.bytes(ptr, 5)
    screens = (head[0] & 0x1F) + 1
    mode = head[1] & 0x1F
    vertical = bool(rom.b(LEVEL_MODE_VERTICAL + mode) & 1)
    room = {"level": level, "screens": screens, "mode": mode, "vertical": vertical,
            "coins": [], "moon": [], "checkpoints": [], "midway": [], "goal_posts": [],
            "exits": {}, "secondary": False, "goal_tape": [], "secret_tape": [],
            "keyhole": [], "sphere": [], "boss": [], "switch": [], "door": []}
    a = ptr + 5
    screen = 0
    while rom.b(a) != 0xFF:
        b1, b2, b3 = rom.bytes(a, 3)
        a += 3
        obj = (b1 & 0x60) >> 1 | b2 >> 4
        if b1 & 0x80:
            screen += 1
        lo, hi = b1 & 0x0F, b2 & 0x0F       # as stored: y, x (horizontal)
        if obj == 0 and b3 == 0:            # screen exit: a fourth byte
            room["exits"][b1 & 0x1F] = rom.b(a)
            room["secondary"] = bool(b2 & 0x02)
            a += 1
            continue
        if obj == 0 and b3 == 1:            # screen jump
            screen = b1 & 0x1F
            continue
        if vertical:
            x = lo + (16 if b1 & 0x10 else 0)
            y = screen * 16 + hi
        else:
            x = screen * 16 + hi
            y = lo + (16 if b1 & 0x10 else 0)
        if obj == 0:
            if b3 == 0x41:
                room["coins"].append((x, y))
            elif b3 == 0x18:
                room["moon"].append((x, y))
            elif 0x19 <= b3 <= 0x1C:
                room["checkpoints"].append((x, y))
            elif b3 == 0x46:
                room["midway"].append((x, y))
            elif 0x8A <= b3 <= 0x8D:        # a switch palace's switch
                room["switch"].append((x, y))
            elif b3 in (0x47, 0x48, 0x49, 0x90):  # doors: the door, the P-door, the ghost house exit (its door 2 in), the boss door
                room["door"].append((x + (2 if b3 == 0x49 else 0), y, b3 == 0x90))
    # sprites: a header byte, then 3 bytes each, $FF ends
    s = 0x070000 | rom.w(SPRITE_PTRS + level * 2)
    s += 1
    while rom.b(s) != 0xFF:
        b1, b2, num = rom.bytes(s, 3)
        s += 3
        scr = (b2 & 0x0F) | (0x10 if b1 & 0x02 else 0)
        if vertical:
            x = (b2 >> 4) + (16 if b1 & 1 else 0)
            y = scr * 16 + (b1 >> 4)
        else:
            x = scr * 16 + (b2 >> 4)
            y = (b1 >> 4) + (16 if b1 & 1 else 0)
        extra = (b1 >> 2) & 3
        if num == 0x7B:
            room["secret_tape" if extra else "goal_tape"].append((x, y))
        elif num == 0x0E:
            room["keyhole"].append((x, y))
        elif num == 0x4A:
            room["sphere"].append((x, y))
        elif num in (0x29, 0xA9):           # a Koopaling, Reznor
            room["boss"].append((x, y))
    return room


def rooms_of(rom, level, cache):
    """The rooms a level reaches through its doors and pipes (the game adds
    $100 to a destination on a submap, so rooms stay in the level's half)."""
    seen, todo = [], [level]
    while todo:
        n = todo.pop(0)
        if n in seen or n in (0, 0x100):    # 0 / $100: the bonus game's room
            continue
        seen.append(n)
        if n not in cache:
            cache[n] = parse_level(rom, n)
        r = cache[n]
        for dest in r["exits"].values():
            if r["secondary"]:
                dest = rom.b(SEC_EXIT_LOW + (dest | (level & 0x100)))
            todo.append(dest | (level & 0x100))
    return [cache[n] for n in seen]


def levels(rom):
    tiles = rom.bytes(L1_TILES, 0x800)
    events = rom.bytes(EVENTS, N_EVENTS)
    out, n = [], 1
    for i, t in enumerate(tiles):
        if not 0x56 <= t < 0x81:
            continue
        local = i & 0x3FF
        q = local >> 8
        x = (local & 15) + 16 * (q & 1)
        y = ((local >> 4) & 15) + 16 * (q >> 1)
        ev = events[n] if n < len(events) else 0xFF
        out.append({"translevel": n, "level": n if n < 0x25 else n - 0x24 + 0x100,
                    "tile": t, "x": x, "y": y, "map": submap_of(rom, i >= 0x400, x, y),
                    "event": ev, "name_tiles": name_tiles(rom, n)})
        n += 1
    used = {l["event"] for l in out if l["event"] != 0xFF}
    cache = {}
    for l in out:
        l["name"] = name_text(l["name_tiles"])
        # tiles the overworld never enters as a level: Star Road and pipes
        l["warp"] = l["tile"] in (0x5A, 0x5B, 0x5F)
        l["secret"] = (not l["warp"] and l["event"] != 0xFF
                       and l["event"] + 1 not in used)
        rooms = [] if l["warp"] else rooms_of(rom, l["level"], cache)
        l["rooms"] = rooms
        # (a room that's a copy of another, its coins in the same places, is
        # counted once: the Ghost Houses' rooms that come round again,
        # Chocolate Island 1's and Gnarly's other versions of a room)
        kinds = {(r["screens"], tuple(sorted(r["coins"]))) for r in rooms}
        l["coins"] = sum(len(k[1]) for k in kinds)
        l["moon"] = any(r["moon"] for r in rooms)
        l["checkpoints"] = any(len(r["checkpoints"]) >= 4 for r in rooms)
        l["midway"] = any(r["midway"] for r in rooms)
        # an exit to record: an event, and something in its rooms that ends it
        # (Yoshi's House and Bowser's doors have an event but no ending)
        l["has_exit"] = l["event"] != 0xFF and any(
            r["goal_tape"] or r["secret_tape"] or r["keyhole"] or r["sphere"]
            or r["boss"] or r["switch"] for r in rooms)
    set_order(rom, out)
    return out


# ---- the list's order (SMW-5): along the overworld's own paths

WALK_FROM, WALK_TO = 0x049964, 0x0499AA      # 14 x (y, x, map): maps' edges
WARP_FROM_X, WARP_FROM_Y = 0x048431, 0x048467  # 27 pipes and stars
WARP_TO_X, WARP_TO_Y = 0x04849D, 0x0484D3
EVENT_PATHS = 0x04E359   # per event: the first of its path pieces (the next event's first ends them)
PATH_PIECES = 0x04DD8D   # 4 bytes a piece: its graphics' place, where on layer 2's tilemap
OPENED_EVENT = 0x04E8E4  # 44 tiles an event changes outright (a level opened: Iggy's castle, Donut Plains 1)
OPENED_KIND = 0x04E910   # bit 0: a path piece, else a layer 1 tile
OPENED_TILE = 0x04E93C   # the layer 1 tile's index
HARD_PATHS = 0x049078   # 5 pairs of translevels the game walks Mario between
FAR = (9, 9999)         # by its own list of steps, with no path tiles ($FF: a pipe)


def tile_index(half, x, y):
    return half * 0x400 + (x & 15) + ((y & 15) << 4) + ((x >> 4) << 8) + ((y >> 4) << 9)


def path_graph(rom):
    """The overworld as a graph of layer 1 tiles. An edge's cost is (stars,
    steps), compared in that order: a Star Road warp is the last way
    anywhere."""
    tiles = rom.bytes(L1_TILES, 0x800)

    def node(i):
        return 0 < tiles[i] < 0x87

    def near(half, x, y):
        best = None
        for dy in range(-2, 3):
            for dx in range(-2, 3):
                if 0 <= x + dx < 32 and 0 <= y + dy < 32 and node(tile_index(half, x + dx, y + dy)):
                    d = abs(dx) + abs(dy)
                    if best is None or d < best[0]:
                        best = (d, tile_index(half, x + dx, y + dy))
        return best[1] if best else None

    edges = {}

    def link(a, b, cost, both=True, kind="path"):
        if a is None or b is None:
            return
        edges.setdefault(a, []).append((b, cost, kind))
        if both:
            edges.setdefault(b, []).append((a, cost, kind))

    for half in (0, 1):
        for y in range(32):
            for x in range(32):
                i = tile_index(half, x, y)
                if not node(i):
                    continue
                for dx, dy in ((1, 0), (0, 1)):
                    if x + dx > 31 or y + dy > 31:
                        continue
                    j = tile_index(half, x + dx, y + dy)
                    if node(j):
                        link(i, j, (0, 1))
    for k in range(14):
        s, d = rom.bytes(WALK_FROM + k * 5, 5), rom.bytes(WALK_TO + k * 5, 5)
        link(near(1 if s[4] else 0, (s[2] | s[3] << 8) >> 4, (s[0] | s[1] << 8) >> 4),
             near(1 if d[4] else 0, (d[2] | d[3] << 8) >> 4, (d[0] | d[1] << 8) >> 4),
             (0, 1), kind="walk")
    for k in range(27):
        sx, sy = rom.w(WARP_FROM_X + k * 2), rom.w(WARP_FROM_Y + k * 2)
        dx, dy = rom.w(WARP_TO_X + k * 2), rom.w(WARP_TO_Y + k * 2)
        a = near(1 if sx >> 8 else 0, sx & 0xFF, sy)
        b = near(1 if dx >> 9 else 0, (dx & 0x1FF) >> 4, dy >> 4)
        if a is None or b is None:
            continue
        star = tiles[a] in (0x5A, 0x5F) or tiles[b] in (0x5A, 0x5F)
        link(a, b, (1, 1) if star else (0, 1), both=False, kind="star" if star else "pipe")
    # the hard-coded paths (Chocolate Island 3 to its fortress has no path
    # tiles between them, even with every event done)
    where, n = {}, 1
    for i, t in enumerate(tiles):
        if 0x56 <= t < 0x81:
            where[n] = i
            n += 1
    for k in range(0, 10, 2):
        a, b = rom.b(HARD_PATHS + k), rom.b(HARD_PATHS + k + 1)
        if a in where and b in where:
            link(where[a], where[b], (0, 4))
    return edges


def distances(edges, start, kinds=None):
    import heapq
    dist, heap = {}, [((0, 0), start)]
    while heap:
        d, i = heapq.heappop(heap)
        if i in dist:
            continue
        dist[i] = d
        for j, c, kind in edges.get(i, ()):
            if j not in dist and (kinds is None or kind in kinds):
                heapq.heappush(heap, (tuple(a + b for a, b in zip(d, c)), j))
    return dist


def set_order(rom, ls):
    """Gives every level with an exit its place: l["order"] = (map's place,
    place on the map). Maps come as the paths from Yoshi's House reach
    them, not counting a pocket (a level joined to no other on its map by
    plain paths: only a pipe leads there), so a pocket doesn't bring its
    whole map forward. On a map, the list starts at the nearest level that
    isn't a pocket and always goes on to the nearest level not yet listed,
    along the paths without stars; ties and levels no path reaches go by
    the paths' distance from Yoshi's House, then by place on the map."""
    edges = path_graph(rom)
    place = {l["translevel"]: tile_index(1 if l["map"] else 0, l["x"], l["y"]) for l in ls}
    home_tl = next(l["translevel"] for l in ls if l["event"] == 0)
    home = distances(edges, place[home_tl])

    def key_home(l):
        return (home.get(place[l["translevel"]], FAR), l["y"], l["x"])

    order = []
    for m in range(7):
        rows = [l for l in ls if l["map"] == m and l["has_exit"]]
        if not rows:
            continue
        left, main = list(rows), []
        while left:
            d = distances(edges, place[left[0]["translevel"]], kinds=("path",))
            g = [l for l in left if place[l["translevel"]] in d]
            if len(g) > 1:
                main += g
            left = [l for l in left if l not in g]
        chain = [min(main or rows, key=key_home)]
        left = [l for l in rows if l is not chain[0]]
        while left:
            d = distances(edges, place[chain[-1]["translevel"]], kinds=("path", "walk", "pipe"))
            left.sort(key=lambda l: (d.get(place[l["translevel"]], FAR), key_home(l)))
            chain.append(left.pop(0))
        order.append((key_home(chain[0]), m, chain))
    order.sort(key=lambda o: o[0])
    for mi, (_, m, chain) in enumerate(order):
        for li, l in enumerate(chain):
            l["order"] = (mi, li)
    for l in ls:
        l.setdefault("order", (99, l["translevel"]))
    # Then the order the game's exits open them in (the owner, Dec 2, 2026):
    # from Yoshi's House along the paths there from the start, each level's
    # normal exit before its secret one, a level's exits followed before the
    # next level's (depth first). Levels this doesn't reach (Star Roads, the
    # Special Zone) keep the order above, after the others.
    reached = exits_order(rom, ls, edges, place)
    rank = {l["translevel"]: i for i, l in enumerate(reached)}
    for l in ls:
        if l["translevel"] in rank:
            l["order"] = (0, rank[l["translevel"]])
        else:
            l["order"] = (1,) + tuple(l["order"])


def exits_order(rom, ls, edges, place):
    """The levels with an exit, in the order the game's exits open them."""
    reveal = {}   # tile index -> the events whose path pieces cover it
    for e in range(0x78):
        for idx in range(rom.w(EVENT_PATHS + e * 2), rom.w(EVENT_PATHS + e * 2 + 2)):
            src, dst = rom.w(PATH_PIECES + idx * 4), rom.w(PATH_PIECES + idx * 4 + 2)
            n = 2 if src >= 0x900 else 6       # 2 x 2 or 6 x 6 cells of 8 x 8
            for r in range(n):
                for c in range(n):
                    x = dst + r * 0x40 + c * 2
                    half, q = x >> 13, x & 0x1FFF
                    col = ((q & 0x3F) >> 1) + (32 if q & 0x800 else 0)
                    row = ((q & 0x7C0) >> 6) + (32 if q & 0x1000 else 0)
                    reveal.setdefault(tile_index(half, col >> 1, row >> 1), set()).add(e)
    opened = {}
    for k in range(44):
        if rom.b(OPENED_KIND + k) & 1:
            continue
        opened.setdefault(rom.b(OPENED_EVENT + k), []).append(rom.w(OPENED_TILE + k * 2))
    bytile = {place[l["translevel"]]: l for l in ls}

    def opens(start, ev):
        seen, todo, found = {start}, [start], []
        while todo:
            i = todo.pop(0)
            for j, _, kind in edges.get(i, ()):
                if j in seen or kind == "star":
                    continue
                seen.add(j)
                ok = ev in reveal.get(j, ()) or j not in reveal or kind in ("walk", "pipe")
                if j in bytile:
                    if ok or ev in reveal.get(i, ()) or i not in reveal:
                        found.append(bytile[j])
                    continue
                if ok:
                    todo.append(j)
        found += [bytile[t] for t in opened.get(ev, []) if t in bytile]
        return found

    home = next(l for l in ls if l["event"] == 0)
    out, seen = [], set()

    def visit(l, evs):
        if l["translevel"] in seen:
            return
        seen.add(l["translevel"])
        if l["has_exit"]:
            out.append(l)
        kids = []
        for ev in evs:
            for k in opens(place[l["translevel"]], ev):
                if k not in kids:
                    kids.append(k)
                    # (what opens it: the first exit found to; None: open from the start)
                    k.setdefault("opened_by", ev)
        for k in kids:
            visit(k, [k["event"]] + ([k["event"] + 1] if k["secret"] else []))

    home["opened_by"] = None
    visit(home, [None])
    return out


def load_progress(path, file_no):
    """(saved block as RAM $1EA2..., unsaved flags or None)."""
    d = open(path, "rb").read()
    if len(d) >= 0x20000:                       # a work RAM dump
        return d[RAM_SAVE:RAM_SAVE + 141], {
            "coins": d[0x1F2F:0x1F3B], "checkpoints": d[0x1F3C:0x1F48],
            "moon": d[0x1FEE:0x1FFA]}
    o = (file_no - 1) * SAVE_SIZE
    block = d[o:o + SAVE_SIZE]
    total = (sum(block[:141]) + (block[141] | block[142] << 8)) & 0xFFFF
    if total != 0x5A5A:
        raise SystemExit("file %d: empty or bad checksum" % file_no)
    return block[:141], None


def bit(table, n):
    return bool(table[n >> 3] & (0x80 >> (n & 7)))


def record(l, saved, unsaved):
    s = saved[l["translevel"]]
    ev = saved[0x60:0x6F]
    # (the Donut Ghost House: its way to Donut Plains 3 is its secret exit in
    # the game's data; the marks follow the play, as src/smw.c's swapped())
    sw = 1 if l["translevel"] == 0x04 and l["secret"] else 0
    r = {"beaten": bool(s & 0x80), "midway": bool(s & 0x40), "paths": s & 0x0F,
         "exit": l["event"] != 0xFF and bit(ev, l["event"] + sw),
         "secret_exit": l["secret"] and bit(ev, l["event"] + 1 - sw)}
    if unsaved:
        r["all_coins"] = bit(unsaved["coins"], l["translevel"])
        r["moon"] = bit(unsaved["moon"], l["translevel"])
        r["checkpoints"] = bit(unsaved["checkpoints"], l["translevel"])
    # what the game's own saved records say about having been there (the
    # collection page uses nothing else of the game's: SMW-3)
    r["entered"] = r["beaten"] or r["midway"] or r["exit"] or r["secret_exit"]
    # open on the map, not entered: the page's hint (SMW-3)
    ob = l.get("opened_by", "unknown")
    r["open"] = ob is None or (ob != "unknown" and bit(ev, ob))
    return r


def main():
    args = [a for a in sys.argv[1:] if not a.startswith("--")]
    flags = {a for a in sys.argv[1:] if a.startswith("--")}
    if not args:
        print(__doc__)
        return 2
    rom = Rom(open(args[0], "rb").read())
    assert rom.bytes(LEVEL_MODE_VERTICAL, 0x20)[0x0A] & 1, "VerticalTable moved?"
    ls = levels(rom)
    saved = unsaved = None
    if len(args) > 1:
        saved, unsaved = load_progress(args[1], int(args[2]) if len(args) > 2 else 1)
    for l in ls:
        l["record"] = record(l, saved, unsaved) if saved else None
    if "--json" in flags:
        json.dump({"levels": ls,
                   "exits": saved[0x8C] if saved else None,
                   "switches": list(saved[0x85:0x89]) if saved else None}, sys.stdout)
        return 0
    if saved:
        sw = saved[0x85:0x89]
        print("exits found %d; switch palaces green %d yellow %d blue %d red %d; "
              "submap %d, at %d, %d" % (
                  saved[0x8C], sw[0], sw[1], sw[2], sw[3], saved[0x6F],
                  saved[0x75] | saved[0x76] << 8, saved[0x77] | saved[0x78] << 8))
    for m in sorted(range(7), key=lambda m: min([l["order"] for l in ls if l["map"] == m])):
        rows = [l for l in ls if l["map"] == m and l["has_exit"]]
        if saved and "--all" not in flags:
            rows = [l for l in rows if l["record"]["entered"]]
        if not rows:
            continue
        print("== %s" % MAP_NAMES[m])
        for l in sorted(rows, key=lambda l: l["order"]):
            has = "%s%s%s%s" % ("S" if l["secret"] else "-",
                                "C" if l["coins"] >= 5 else "-",
                                "M" if l["moon"] else "-",
                                "1" if l["checkpoints"] else "-")
            line = "  %02X %03X ev %02X %s %-24s" % (
                l["translevel"], l["level"], l["event"], has, l["name"])
            r = l["record"]
            if r:
                line += " %s%s%s%s" % (
                    " beaten" if r["beaten"] else "", " midway" if r["midway"] else "",
                    " exit" if r["exit"] else "", " secret" if r["secret_exit"] else "")
                if unsaved:
                    line += "%s%s%s" % (
                        " coins" if r["all_coins"] else "", " moon" if r["moon"] else "",
                        " 1up" if r["checkpoints"] else "")
            print(line)
            if "--strip" in flags:
                for r in l["rooms"]:
                    end = ("tape %s" % r["goal_tape"] if r["goal_tape"] else "") + \
                          (" secret tape %s" % r["secret_tape"] if r["secret_tape"] else "") + \
                          (" keyhole %s" % r["keyhole"] if r["keyhole"] else "") + \
                          (" sphere %s" % r["sphere"] if r["sphere"] else "")
                    print("       room %03X %s %2d screens%s%s  %s" % (
                        r["level"], "vert " if r["vertical"] else "horiz", r["screens"],
                        " midway %s" % r["midway"] if r["midway"] else "",
                        " coins %d" % len(r["coins"]) if r["coins"] else "", end))
    return 0


if __name__ == "__main__":
    sys.exit(main())
