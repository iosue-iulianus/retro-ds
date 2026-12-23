"""The kit's self-test in real games (tools/ramkit.py selftest): addresses
RetroDS already reads, found again with nothing but the kit.

Each search is written as a player would ask it ("what is 0 while paused and
the same whenever I play?"), over snapshots the kit takes itself, from
power-on or from a test state made in the harness (never the owner's). It
passes when RetroDS's address is among at most `most` found, and that address
is still what RetroDS's source says (`src`: a file and a pattern in it).

Two on the Dreamcast stand apart: RetroDS reads none of its games' memory
(the VMU's screen comes from the core), so there the kit finds the product
number RetroDS reads from the disc, and a menu's cursor nobody had looked
up, which has to pass by moving on the screen when it's written.

code_checks: the kit's second part, which code and what it means (#213).

Not in the suite: it needs the games, and nothing RetroDS ships depends on
it. Run it when tools/ramkit.py changes.
"""
import concurrent.futures
import os
import re
import time

import numpy as np
from PIL import Image

import ramkit as K
import ramkit_data as D
import ramkit_pics as P

# one run of the harness each: (game, state, script)
RUNS = {
    "sm": ("sm", "crateria-ship",
           "wait 5; snap p1; wait 60; snap p2; hold START 6; snap s1; wait 300; snap m1; wait 40; snap m2; hold START 10; wait 300; snap p3; "
           "hold LEFT 40; wait 40; snap p4; hold START 10; wait 300; snap m3; hold START 10; wait 300; snap p5; "
           "hold LEFT 30; wait 40; snap p6; wait 30; snap p7; hold RIGHT 40; wait 40; snap p8; hold A 12; snap p9; wait 90; snap p10"),
    "smw": ("smw", "harness-yi2-start",
            "wait 5; snap a; hold RIGHT 80; wait 30; snap b; hold LEFT 30; wait 30; snap c; hold RIGHT 200; wait 60; snap d; tap START; wait 90; snap z1; "
            "wait 20; snap z2; tap START; wait 90; snap e; tap START; wait 90; snap z3; tap START; wait 90; snap f"),
    "alttp": ("alttp", "harness-lw-day-outside",
              "wait 5; snap a; wait 30; snap b; hold DOWN 25; snap c; hold UP 20; snap d; hold DOWN 10; snap e; hold LEFT 12; snap f; hold RIGHT 20; snap g; hold LEFT 8; snap h"),
    # (from power-on: START through the title, a new file, its name, to Richter's prologue, which comes up paused)
    "sotn": ("sotn", "fresh",
             "wait 600; " + "tap START; wait 48; " * 40 + "wait 30; hold B 4; wait 120; hold B 4; wait 120; hold B 4; wait 120; hold START 4; wait 200; hold B 4; wait 300; "
             "hold START 4; wait 100; " + "tap START; wait 78; " * 30 + "snap p1; wait 60; snap p2; tap START; wait 60; snap r1; wait 30; snap r2; hold LEFT 30; wait 5; snap l1; "
             "hold LEFT 30; wait 5; snap l2; hold RIGHT 20; wait 5; snap r3; tap START; wait 60; snap p3; tap START; wait 60; snap r4; "
             "hold B 10; snap j1; wait 5; snap j2; wait 80; snap r5; hold B 4; snap j3; wait 80; snap r6"),
    # (the message closed, the status screen opened, its top row chosen: ITEM, MAP, FILE, FILE, MAP, EXIT, FILE)
    "dc": ("dc", "code-veronica/cell-first-room",
           "wait 5; hold X 6; wait 120; hold START 6; wait 120; hold B 6; wait 300; hold B 6; wait 60; snap m0; hold LEFT 8; wait 40; snap m1; hold LEFT 8; wait 40; snap m2; "
           "wait 40; snap m3; hold RIGHT 8; wait 40; snap m4; hold LEFT 8; wait 40; hold LEFT 8; wait 40; snap m5; hold RIGHT 8; wait 40; snap m6"),
}


def moves(names, how, size):
    return lambda snap: K.track_moves(snap(names), how.split(), size, size if snap(names)[0].aligned() else 1)


def held(names, want, size=1, offset=0):
    return lambda snap: K.track_values(snap(names), want, size, 1, offset)


def both(*searches):
    return lambda snap: np.array(sorted(set.intersection(*(set(s(snap).tolist()) for s in searches))), np.int64)


def on_off(on, off, size=1):
    return lambda snap: K.diff(snap(on), snap(off), size, "unchanged", size if snap(on)[0].aligned() else 1)


# (what, run, address, source: file and pattern, at most how many found, the search)
FINDS = [
    # (the whole picture's memory differs on the map: 482 found. Of those, what had changed already as START was let go, the map not yet up)
    ("Super Metroid: paused or playing", "sm", 0x7E0998, ("src/smmap.c", r"wram\[0x0998\]"), 40,
     both(on_off("m1 m2 m3", "p1 p2 p3 p4 p5 p6 p7 p8 p9 p10"), on_off("s1", "p1 p2 p3 p4 p5 p6 p7 p8 p9 p10"))),
    ("Super Metroid: Samus's place across", "sm", 0x7E0AF6, ("src/smmap.c", r"0x0AF6"), 30,
     moves("p2 p3 p4 p5 p6 p7 p8 p9 p10", "same down same down same up same same", 2)),
    ("Super Mario World: paused", "smw", 0x7E13D4, ("src/smw.c", r"RAM_PAUSED 0x13D4"), 20, on_off("z1 z2 z3", "a b c d e f")),
    ("Super Mario World: the score (shown x 10)", "smw", 0x7E0F34, ("src/smw.c", r"RAM_SCORE 0x0F34"), 5, held("a b c d", [0, 0, 0, 20])),
    ("Super Mario World: Mario's place across", "smw", 0x7E0094, ("src/smw.c", r"wram\[0x94\] \| wram\[0x95\]"), 20,
     moves("a b c d z1 z2", "up down up same same", 2)),
    ("Super Mario World: the timer's tens", "smw", 0x7E0F32, ("src/smw.c", r"RAM_TIME 0x0F31"), 20, None),
    ("A Link to the Past: Link's place down", "alttp", 0x7E0020, ("src/alttp.c", r"R_LINK_Y 0x0020"), 60,
     moves("a b c d e f g h", "same up down up same same same", 2)),
    ("A Link to the Past: Link's place across", "alttp", 0x7E0022, ("src/alttp.c", r"R_LINK_X 0x0022"), 60,
     moves("a b c d e f g h", "same same same same down up same", 2)),
    ("Symphony of the Night: the engine's step (paused)", "sotn", 0x8003C9A4, ("src/sotn.c", r"ENGINE_STEP 0x8003C9A4"), 60,
     on_off("p1 p2 p3", "r1 r2 l1 l2 r3 r4 r5", 4)),
    ("Symphony of the Night: the player's place across", "sotn", 0x800973F0, ("src/sotn.c", r"PLAYER_X 0x800973F0"), 20,
     moves("r1 r2 l1 l2 r3 p3 r4 r5", "same down down up same same same", 4)),
    ("Symphony of the Night: the player's place down", "sotn", 0x800973F4, ("src/sotn.c", r"PLAYER_Y 0x800973F4"), 20,
     moves("r1 r2 l1 l2 r3 r4 j1 j2 r5 j3 r6", "same same same same same down down up down up", 4)),
    ("Dreamcast: the disc's product number", "dc", 0x8C008040, ("src/disc.c", r"head\[0x40 \+ i\]"), 5, "product"),
    ("Code: Veronica: the status screen's cursor", "dc", 0x8C327CBC, None, 1, held("m0 m1 m2 m3 m4 m5 m6", [3, 2, 1, 1, 2, 0, 1], offset=None)),
]

# (what, run, the snapshot it starts from, address, what's written, where on the picture it must show: x0, y0, x1, y1)
PROOFS = [
    ("Super Mario World: lives, 99 shown", "smw", "a", 0x7E0DBE, b"\x62", (0, 8, 80, 40)),
    ("Super Mario World: the score", "smw", "a", 0x7E0F34, b"\x39\x30", (160, 8, 256, 40)),
    ("Symphony of the Night: paused", "sotn", "r2", 0x8003C9A4, b"\x70\0\0\0", None),
    ("Code: Veronica: the cursor on FILE", "dc", "m0", 0x8C327CBC, b"\x01", (90, 40, 330, 100)),
]


def code_checks(out):
    """the second part (#213) on Super Mario World, each (what, right?, what was found): who takes a life, from
    where; a layer and the sprites put together against the picture; its saves' check sum; its sprites' slots"""
    game = K.Game("smw", "harness-yi2-start")
    folder = os.path.join(out, "smw-code")
    if not os.path.exists(os.path.join(K.REPO, "build", "host", "bsnes-watch_libretro.so")):
        print("skipped who: the watched core isn't built (scripts/build-cores.sh watch)")
    else:
        labels = K.Labels("")
        _, hits = K.watched_run(game, "wait 5; hold RIGHT 300; hold RIGHT+B 60; wait 200", folder, [K.parse_where("7E0DBE", labels)])
        r = K.reader(game, labels)
        got = [("%06X" % h.pc, r.text(r.ins(h.pc)), old, new, "%06X" % r.stack(h.pc, h.stack)[0]) for h, old, new in K.C.values_of(hits)]
        yield "Super Mario World: which code takes a life", got == [("00D0D8", "dec $0DBE", 4, 3, "00C569")], got
    game.run(K.script_lines("wait 5; hold RIGHT 200; snap b"), folder)
    base = os.path.join(folder, "b")
    con = P.Console(base + ".state", np.fromfile(base + ".vram", np.uint8))
    shot, rgb = np.array(Image.open(base + ".png").convert("RGB")), K.rgb15(con.colours)
    for what, idx, least in (("a layer whole, from its table", P.window(con, 1, P.layer(con, 1), 256, 224), 0.95), ("the sprites", P.sprites(con), 0.99)):
        same, has = P.same_as_screen(idx, rgb[idx], shot)
        yield "Super Mario World: " + what, has > 300 and same >= least * has, "%d of %d pixels as on the screen" % (same, has)
    saves = [K.games.state("smw", n) for n in ("harness-saves.srm", "harness-saves-all-exits-placed.srm")]
    if all(saves):
        found = [s.text() for s in D.find_sums([open(s, "rb").read()[:143] for s in saves])]
        yield "Super Mario World: how a file is checked (tools/smw_save.py)", found[:1] == ["+8D = 5A5A - sum8 +00:+8D"], found[:2]
    s = K.Snap(base + ".ram")
    rows = D.slot_rows(s, K.index_of, [K.Label(0x7E14C8, 1, "status", count=12), K.Label(0x7E009E, 1, "number", count=12)])
    yield "Super Mario World: its sprites' slots", 0 < len(rows) < 12 and all(v[0] <= 12 for _, v in rows), rows


def run(out, jobs, only):
    t0, fails, lines = time.time(), 0, []
    names = [n for n in RUNS if not only or n in only]
    games = {}
    for n in list(names):
        try:
            games[n] = K.Game(*RUNS[n][:2])
        except K.KitError as e:
            print("skipped %s: %s" % (n, e))
            names.remove(n)
    cache, logs = {}, {}

    def shoot(n):
        logs[n] = games[n].run(K.script_lines(RUNS[n][2]), os.path.join(out, n))

    with concurrent.futures.ThreadPoolExecutor(jobs) as pool:
        list(pool.map(shoot, names))
        for what, n, addr, src, most, search in FINDS:
            if n not in names:
                continue

            def snap(which, n=n):
                paths = [os.path.join(out, n, w + ".ram") for w in which.split()]
                for p in paths:
                    if p not in cache:
                        cache[p] = K.Snap(p)
                return [cache[p] for p in paths]
            note = ""
            if src and not re.search(src[1], open(os.path.join(K.REPO, src[0])).read()):
                note = "%s no longer says %s; " % src
            if search == "product":
                code = re.search(r"^ROM (\S+)", logs[n], re.M)[1]   # (what RetroDS read from the disc)
                s = snap("m0")
                hits = K.find_bytes(s[0], code.encode())
            elif search is None:   # the tens digit: 9, 9, 8, 8 as shown, then it stands still while paused
                s = snap("a b c d z1 z2")
                hits = K.track_values(s, [9, 9, 8, 8, 8, 8])
            else:
                hits = search(snap)
                s = snap(RUNS[n][2].split("snap ")[1].split(";")[0])
            here = K.index_of(s[0], addr) in set(int(h) for h in hits)
            ok = here and len(hits) <= most and not note
            fails += not ok
            print("%s %-52s %s among %d found%s" % ("ok  " if ok else "FAIL", what, "%06X" % addr, len(hits), "" if ok else "  (%s%s, at most %d)" % (note, "there" if here else "not there", most)))

        def prove(p):
            what, n, start, addr, data, where = p
            g = K.Game(games[n].rom, os.path.join(out, n, start + ".state"))
            pic = os.path.join(out, "prove-%s-%06X.png" % (n, addr))
            got = K.cmd_prove(g, [(addr, data, False)], pic, after="wait 30")
            _, count, box, _, note = got[-1]
            return p, pic, count, box, note
        for (what, n, _, addr, _, where), pic, count, box, note in pool.map(prove, [p for p in PROOFS if p[1] in names]):
            ok = count > 0 and (not where or (box[0] >= where[0] and box[1] >= where[1] and box[2] <= where[2] and box[3] <= where[3]))
            fails += not ok
            print("%s %-52s %06X written: %s, box %s: %s" % ("ok  " if ok else "FAIL", what, addr, note, box, pic))
    for what, ok, found in code_checks(out) if "smw" in names else []:
        fails += not ok
        print("%s %-52s %s" % ("ok  " if ok else "FAIL", what, found))
    print("ramkit selftest: %s, %.0f s (host)" % ("ok" if not fails else "%d failed" % fails, time.time() - t0))
    return 1 if fails else 0
