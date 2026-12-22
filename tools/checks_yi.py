"""Yoshi's Island's checks (tools/check_games.py runs them), in a file of
their own so that a change here runs their own cases, not every game's
(tools/regress_changed.py, #215).

Yoshi's Island (docs/games/yoshis-island.md; test-data/yoshis-island):
  yisave     each file of three battery saves as RetroDS reads it, against
             the file read from the save's layout (its checksum, lives,
             level scores, items)
  yistate    what RetroDS reads of the game, against its memory read from
             the disassembly's names, in four states (levels, the map)
  yicheats   YI-18's codes on Baby Mario's bubble: crying and beeps gone as
             asked, the rest the same; cleared and given again (bsnes kept
             only the last code's undo)
  yiwindow   YI-21's reading of the game's window table: the frame before's,
             its line 0 the picture's line 8 (the door's star: all 210 lines)
  yikey      YI-21's boss key: phases 0 to 4 in order, the window in 2, the count
  yiwalk     YI-15: the D-pad's steps over the slots, the camera back 2 a frame
  yitabs     YI-20: UP onto the game's tabs, LEFT, A: World 2 to World 1
  yiitems    YI-23: START, RIGHT to the fifth of eleven items (the window
             scrolled), A: that item gone from the list, the game unpaused
  yicover    YI-14: the cover's paper the same with L held (its white arrow)
  yiart      YI-7: the glyph run (its pictures pass their checks), the
             player's panels, both pages drawn with them (about 15 s)
"""
import os
import re
import zlib

import numpy as np

import check_lib as lib
from check_lib import harness, png, report


YI = "yoshis-island"
YI_SAVES = ["duo-2026-12-06-2330.srm", "duo-2026-12-06-after-1-1.srm", "harness-file1-new.srm"]
YI_STATES = ["harness-1-1-run", "harness-1-1-bubble", "duo-2026-12-06-2330-slot0", "duo-2026-12-06-2330-auto"]


def yi_harness(rom, out, lines, tag, env=None):
    return harness(rom, out, lines, tag, env=env, core=lib.CORE)


def yi_save(rom, data, out):
    """each file of a battery save as RetroDS reads it, against the file read
    here from the save's layout (bank10 save_game: 104 bytes a file at $7C00,
    $7C68, $7CD0; lives the first word, the 72 level bytes from +3, the 27
    items from +$4B; bank08 save_file_checksum: $7777 less the sum of its 52
    words, at $7E70 + 2 x the file)"""
    for sv in YI_SAVES:
        path = os.path.join(data, YI, sv)
        raw = open(path, "rb").read()
        want = []
        for f in range(3):
            b = 0x7C00 + 0x68 * f
            words = sum(raw[b + 2 * i] | raw[b + 2 * i + 1] << 8 for i in range(52))
            used = ((0x7777 - words) & 0xFFFF) == (raw[0x7E70 + 2 * f] | raw[0x7E71 + 2 * f] << 8)
            want.append("yi save %d used %d lives %d scores %s items %s" % (
                f, used, raw[b] | raw[b + 1] << 8, " ".join("%02X" % x for x in raw[b + 3:b + 3 + 72]),
                " ".join("%02X" % x for x in raw[b + 0x4B:b + 0x4B + 27])))
        text = yi_harness(rom, os.path.join(out, sv), ["wait 2", "yi save"], "save", env={"RETRODS_SAVE": path})
        got = [x for x in text.splitlines() if x.startswith("yi save ")]
        report("yisave", got == want, "%s: %d files, %d used" % (sv, len(got), sum(" used 1 " in x for x in got)))


def yi_state_check(rom, data, out):
    """what RetroDS reads of the game, against its memory read here from the
    disassembly's names (ram_vars.asm: r_game_mode $0118, r_cur_world $0218
    (x 2), r_cur_stage $021A, r_cur_level_tile $1112, the file $030E (x 2),
    r_stars_amount $03B6 (x 10), red coins $03B4, flowers $03B8, lives $0379,
    coins $037B, items $0357; the eggs s_cur_egg_inv_size $701DF6 (x 2))"""
    for st in YI_STATES:
        o = os.path.join(out, st)
        text = yi_harness(rom, o, ["load %s/%s/%s.state" % (data, YI, st), "wait 1", "dumpram ram", "srampeek 1DF6 2", "yi state"], "state")
        w = open(os.path.join(o, "ram.ram"), "rb").read()
        r16 = lambda a: w[a] | w[a + 1] << 8
        eg = re.search(r"srampeek 001DF6: (\w\w) (\w\w)", text)
        eggs = min(6, int(eg.group(2) + eg.group(1), 16) // 2) if eg else -1
        want = "mode %02X world %d stage %d cursor %d file %d stars %d red %d flowers %d lives %d coins %d eggs %d pause %d items %s" % (
            w[0x118], (w[0x218] // 2) % 6, w[0x21A] % 72, w[0x1112] % 12, (w[0x30E] // 2) % 3, r16(0x3B6) // 10, r16(0x3B4), r16(0x3B8),
            r16(0x379), r16(0x37B), eggs, w[0xB0F], " ".join("%02X" % x for x in w[0x357:0x357 + 27]))
        m = re.search(r"^yi state (.*)$", text, re.M)
        got = re.sub(r" map \d level \d", "", m.group(1)) if m else ""
        report("yistate", got == want, "%s: %s" % (st, got[:60] if got == want else "got %s, want %s" % (got, want)))


def yi_sounds(text):
    """the sounds the game sent the sound chip, frame by frame ($7E0055,
    r_apu_io_2_mirror_prev: what handle_sound played this frame)"""
    c = {}
    for v in re.findall(r"^peek 7E0055: (\w\w)", text, re.M):
        if v != "00":
            c[v] = c.get(v, 0) + 1
    return c


def yi_cheats(rom, data, out):
    """YI-18's codes on Baby Mario's bubble (the test state: Yoshi hit in
    1-1, 600 frames till he's carried off): the crying ($44) and the
    countdown's beeps ($57, $58) gone as asked, the rest as it was (carried
    off, $3D, all the same); and the codes cleared and given again as the app
    does when a setting changes (bsnes kept only the last code's undo: the
    beeps came back broken, the game with them)"""
    # (Rev 1, CF98DDAA: the beeps' code 13 bytes on, as game_yi.c's yi_cheat_codes)
    with open(rom, "rb") as f:
        d = f.read()
    rev1 = "%08X" % (zlib.crc32(d[512:] if len(d) % 1024 == 512 else d) & 0xFFFFFFFF) == "CF98DDAA"
    b1, b2 = ("cheat 01c288=22?80", "cheat 01c289=d2?02") if rev1 else ("cheat 01c27b=22?80", "cheat 01c27c=d2?02")
    runs = {
        "none": [],
        "crying off": ["cheat 06c64c=d0?80"],
        "both off": ["cheat 06c64c=d0?80", b1, b2],
        "both off, then beeps on": ["cheat 06c64c=d0?80", b1, b2, "wait 30", "cheat off", "cheat 06c64c=d0?80"],
    }
    for name, codes in runs.items():
        lines = ["load %s/%s/harness-1-1-bubble.state" % (data, YI)] + codes + ["wait 1", "peek 7E0055 1"] * 600
        c = yi_sounds(yi_harness(rom, os.path.join(out, name.replace(" ", "-").replace(",", "")), lines, "cheats"))
        cry, beeps, gone = c.get("44", 0), c.get("57", 0) + c.get("58", 0), c.get("3D", 0)
        ok = gone == 1 and (cry == 0) == (name != "none") and (beeps == 0) == (name == "both off")
        report("yicheats", ok, "%s: crying %d, beeps %d, carried off %d" % (name, cry, beeps, gone))


def yi_win_table(path):
    """the window table the game set (YI-21): HDMA channel 5, indirect from
    $7E5B18 (a line count, a pointer into bank $7E), 4 bytes a line"""
    w = open(path, "rb").read()
    lines, p = [], 0x5B18
    while w[p]:
        c, ptr = w[p], w[p + 1] | w[p + 2] << 8
        for i in range(c & 0x7F):
            q = ptr + (4 * i if c & 0x80 else 0)
            lines.append(tuple(w[q:q + 4]))
        p += 3
    return lines


def yi_window(rom, data, out):
    """YI-21's reading of the game's window shape: the table read on the
    frame before is the picture's, its line 0 the picture's line 8 (the
    door's star in 1-1: the visible span of each line, against the picture)"""
    lines = ["load %s/%s/harness-1-1-run.state" % (data, YI), "tap A", "wait 30", "tap A", "wait 30",
             "poke 7E038E 2 0", "poke 7E038C 2 1", "poke 7E0118 1 0B", "wait 79", "dumpram t79", "wait 1", "shot p80"]
    yi_harness(rom, out, lines, "window")
    tab, pic = yi_win_table(os.path.join(out, "t79.ram")), png(os.path.join(out, "p80.png"))
    same = 0
    for k, v in enumerate(tab):
        xs = np.nonzero(pic[k + 8].sum(1))[0]
        got = (int(xs[0]), int(xs[-1])) if len(xs) else None
        same += got == ((v[0], v[1]) if v[0] <= v[1] else None)
    report("yiwindow", len(tab) == 210 and same == 210, "%d of %d lines of the star the same" % (same, len(tab)))


def yi_key(rom, data, out):
    """YI-21's boss key (sprite $14, put in a free slot of the Salvo fight's
    state as the boss's explosion does): its phases (wildcard 4, $7978 +
    the slot) 0 to 4 in order, the wipe's window on in phase 2, then the
    count ($31)"""
    lines = ["load %s/%s/duo-2026-12-06-2330-slot0.state" % (data, YI), "wait 1",
             "sram 13A0 14", "sram 13A1 00", "sram 0F40 02", "sram 0F41 00"]
    for _ in range(100):
        lines += ["wait 8", "srampeek 19B8 1", "peek 7E0118 1", "peek 7E094A 1"]
    text = yi_harness(rom, out, lines, "key")
    ph = [int(x, 16) for x in re.findall(r"^srampeek 0019B8: (\w\w)", text, re.M)]
    modes = re.findall(r"^peek 7E0118: (\w\w)", text, re.M)
    hd = [int(x, 16) for x in re.findall(r"^peek 7E094A: (\w\w)", text, re.M)]
    seen = []
    for i, p in enumerate(ph):
        if modes[i] != "0F":
            break
        if not seen or seen[-1] != p:
            seen.append(p)
    win2 = any(p == 2 and h & 0x20 for p, h in zip(ph, hd))
    report("yikey", seen == [0, 1, 2, 3, 4] and "31" in modes and win2,
           "phases %s, the window on in 2: %s, then the count: %s" % (seen, win2, "31" in modes))


def yi_walk(rom, data, out):
    """YI-15: the game's D-pad moves its cursor slot by slot (1-5 to 1-7 opened
    in World 1's state), and from 1-7 UP to 1-1 its camera ($7E006D, the map's
    Yoshi followed) goes all the way back, 2 pixels a frame"""
    lines = ["load %s/%s/duo-2026-12-06-2122-auto.state" % (data, YI), "wait 2",
             "poke 7E0313 1 05", "poke 7E0314 1 06", "poke 7E0315 1 07",
             "poke 7E0225 1 01", "poke 7E0226 1 01", "poke 7E0227 1 01", "poke 7E0228 1 80"]
    for _ in range(4):
        lines += ["tap RIGHT", "wait 12", "peek 7E1112 1"]
    lines += ["wait 90", "peek 7E006D 2", "tap UP"] + ["wait 1", "peek 7E006D 2"] * 120 + ["peek 7E1112 1"]
    text = yi_harness(rom, out, lines, "walk")
    cur = [int(x, 16) for x in re.findall(r"^peek 7E1112: (\w\w)", text, re.M)]
    cam = [int(b + a, 16) for a, b in re.findall(r"^peek 7E006D: (\w\w) (\w\w)", text, re.M)]
    steps = {cam[i] - cam[i + 1] for i in range(1, len(cam) - 1) if cam[i] != cam[i + 1]}  # (from after the press's 12 frames)
    report("yiwalk", cur == [3, 4, 5, 6, 0] and steps == {2} and cam[-1] < cam[0],
           "cursor %s, camera %d to %d by %s a frame" % (cur, cam[0], cam[-1], sorted(steps)))


def yi_tabs(rom, data, out):
    """YI-20: in World 2, UP from the top row onto the game's tabs ($7E1117:
    the world x 2 + 2), LEFT to World 1, A: the game's world World 1"""
    lines = ["load %s/%s/duo-2026-12-06-2330-auto.state" % (data, YI), "wait 2", "peek 7E0218 1"]
    for k in ("UP", "LEFT", "A"):
        lines += ["tap " + k, "wait 8", "peek 7E1117 1"]
    lines += ["wait 120", "peek 7E0218 1", "peek 7E0118 1"]
    text = yi_harness(rom, out, lines, "tabs")
    tab = [int(x, 16) for x in re.findall(r"^peek 7E1117: (\w\w)", text, re.M)]
    wld = [int(x, 16) for x in re.findall(r"^peek 7E0218: (\w\w)", text, re.M)]
    report("yitabs", tab[:2] == [4, 2] and wld == [2, 0], "tabs %s, world %d to %d" % (tab, wld[0] // 2 + 1, wld[-1] // 2 + 1))


def yi_items(rom, data, out):
    """YI-23: the presses a tap on an item makes, at RetroDS's pace (2 frames
    held, 6 apart): START pauses; RIGHT moves the ring, then the window of
    three ($0CF4 the box, $0CF5 the window); A uses the item: it leaves the
    game's list ($0357), the rest move up, and the game unpauses"""
    lines = ["load %s/%s/harness-1-1-items.state" % (data, YI), "wait 2", "peek 7E0357 11",
             "hold START 2", "wait 60", "peek 7E0B0F 1"]
    for _ in range(4):
        lines += ["hold RIGHT 2", "wait 6", "peek 7E0CF4 2"]
    lines += ["hold A 2", "wait 90", "peek 7E0357 11", "peek 7E0B0F 1"]
    text = yi_harness(rom, out, lines, "items")
    lists = re.findall(r"^peek 7E0357: (.*)$", text, re.M)
    pause = re.findall(r"^peek 7E0B0F: (\w\w)", text, re.M)
    win = re.findall(r"^peek 7E0CF4: (\w\w \w\w)", text, re.M)
    before, after = lists[0].split(), lists[1].split()
    gone = before[:4] + before[5:] + ["00"]
    report("yiitems", pause == ["13", "00"] and win == ["02 00", "03 00", "03 01", "03 02"] and after == gone,
           "paused %s, box and window %s, item 5 (%s) used: %s" % (pause[0], win, before[4], " ".join(after)))


def yi_cover(rom, data, out):
    """YI-14's cover's paper: the same colour with L held (the game's white
    arrow over the left roll the colour is taken from) as without"""
    lines = ["load %s/%s/duo-2026-12-06-2330-auto.state" % (data, YI), "wait 2", "yi cover plain"]
    lines += ["hold L 30", "yi cover held"]
    yi_harness(rom, out, lines, "cover")
    a, b = png(os.path.join(out, "plain.png")), png(os.path.join(out, "held.png"))
    pa, pb = tuple(a[100, 128]), tuple(b[100, 128])
    report("yicover", pa == pb and pa != (255, 255, 255), "the paper %s, with L held %s" % (pa, pb))


def yi_art(rom, data, out):
    """YI-7's art: the glyph run on a hidden copy (its pictures pass
    glyphs_check), the player's world panels from a state of the game, and
    the overworld and level pages drawn with them (full size, not blank)"""
    lines = ["load %s/%s/duo-2026-12-06-2122-auto.state" % (data, YI), "wait 2", "yi art", "yi map page",
             "load %s/%s/duo-2026-12-06-2330-slot0.state" % (data, YI), "wait 2", "yi level level"]
    text = yi_harness(rom, out, lines, "art")
    ok = "yi art: glyphs check out" in text and re.search(r"yi art: panels made", text) is not None
    pages = []
    for name in ("page", "level"):
        path = os.path.join(out, name + ".png")
        if not os.path.exists(path):
            pages.append("%s missing" % name)
            ok = False
            continue
        a = png(path)
        colors = len(np.unique(a.reshape(-1, 3)[::97], axis=0))
        # (the level page has fewer: no world panel in a level since Dec 7, 2026)
        good = a.shape[1] >= 1280 and colors > (20 if name == "page" else 12)
        ok = ok and good
        pages.append("%s %dx%d, %d colors" % (name, a.shape[1], a.shape[0], colors))
    t = re.search(r"yi art: glyphs made in (\d+) ms", text)
    report("yiart", ok, "glyphs %s (%s ms), panels %s; %s" % ("check out" if "glyphs check out" in text else "DON'T check out",
           t.group(1) if t else "?", "made" if "panels made" in text else "NOT made", ", ".join(pages)))


CHECKS = {
    "yisave": ("yi", yi_save),
    "yistate": ("yi", yi_state_check),
    "yicheats": ("yi", yi_cheats),
    "yiwindow": ("yi", yi_window),
    "yikey": ("yi", yi_key),
    "yiwalk": ("yi", yi_walk),
    "yitabs": ("yi", yi_tabs),
    "yiitems": ("yi", yi_items),
    "yicover": ("yi", yi_cover),
    "yiart": ("yi", yi_art),
}
