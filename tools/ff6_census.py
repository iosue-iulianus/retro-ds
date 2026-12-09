#!/usr/bin/env python3
"""Final Fantasy VI: the census. The game used as its own tester (FF6-2,
FF6-3): every formation the ROM holds is started in the harness and played
by seeded random taps and pad presses (`ff6 soak`) with the detectors on,
so what a person who knows the game would have to look for is listed by
the game itself.

    ff6_census.py state ROM [--data DIR] [--active]
        makes the state every formation starts from: a strong party
        (level 99, 9999 HP, every spell, an esper) on a map with random
        battles, through the game's own Continue (as tools/ff6_cases.py's):
        test-data/final-fantasy-vi/census-walk.state

    ff6_census.py formations ROM [--only 0x1B0,0x20-0x2F] [--frames 1500]
            [--out DIR] [-j N] [--state NAME] [--active] [--seed N] [--asan]
        each formation: `ff6 fight F front`, then FRAMES of soak with the
        cover's episodes recorded (`ff6 episodes`) and the game's own text
        compared with RetroDS's every frame. DIR/results.json holds what
        happened; DIR/logs/ each run's output; DIR/pics/ each episode's
        picture. --active: Config's battle mode Active (the state
        census-walk-active, made by `state ROM --active`; default Wait)

    ff6_census.py report DIR [--md]
        what the runs say: formations that didn't start or killed the
        party, failures, and every episode (a run of frames in which the
        party's list didn't cover the game screen's windows) by kind

    ff6_census.py sheet DIR OUT.png [--kind KIND] [--max N]
        the episodes' pictures on one page (one of each kind and formation)

Episode kinds (named from what the game is doing, by the disassembly; an
episode that fits none is `unexplained`: a bug or a question):
    start      the battle fading in: nothing is covered till the game's
               windows are recognized (FF6-2)
    dialogue   the game's battle dialogue window ($64D5: OpenDlgWindow)
    end        the battle over: no enemy left (or the party's), the game
               closes its windows (main.asm: every menu forced closed)
    nobody     the game's party window names nobody (its lines, $64D6, all
               empty): the battles the game plays the characters in
               (InitCharMenuOrder: CHAR_AI_FLAG_HIDE_NAMES), or an empty
               list: nothing to recognize, so nothing is covered
    between    under half a second more than the 40 frames' grace, while a
               window waits to open or close (menu states 01, 02, 04, 40,
               or the menu closing): the game holds its windows half way
               while it is busy with an attack's animation

    ff6_census.py scripts DISASM ROM [--json FILE]
        the monsters' AI scripts (the disassembly's ai_script.asm) read for
        every command that stages something beyond an attack (dlg,
        battle_event, change_battle, monsters entering and leaving,
        end_battle, recruit_gau, end_veldt, target_on / off, hide_piranha,
        kefka_head, kefka_death, chars_run_left / right, invincible_on /
        off, set_status): which monster, in which formations (the ROM's
        table), under which of the script's conditions (its if_ lines)

    ff6_census.py stage DISASM ROM [--out DIR] [--max N] [-j N]
        every monster whose script stages something, in up to N (2) of its
        formations: soaked, the monsters' HP taken down by the harness to
        a half, a tenth and 1 on the way (a script's "HP below" moments
        and last words), and which of its staging commands were reached
        (the battle graphics script's commands seen); DIR/stage.json

Everything here is the harness's: forced battles and pokes never reach the
app.
"""
import argparse
import json
import os
import re
import subprocess
import sys
from concurrent.futures import ThreadPoolExecutor

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(HERE)
sys.path.insert(0, HERE)
import ff6_cases as F  # noqa: E402

HARNESS = os.path.join(REPO, "build", "host", "retrods-harness")
HARNESS_ASAN = os.path.join(REPO, "build", "host", "retrods-harness-asan")
CORE = os.path.join(REPO, "build", "host", "bsnes_libretro.so")
STATE = "census-walk"
PARTY = ["party=terra,locke,edgar,sabin", "level=99", "hp=terra:9999/9999", "hp=locke:9999/9999", "hp=edgar:9999/9999", "hp=sabin:9999/9999",
         "mp=terra:999/999", "mp=locke:999/999", "mp=edgar:999/999", "mp=sabin:999/999", "spells=all", "espers=all", "esper=terra:0", "blitzes=all",
         "config=window,wait,gauge"]
FORMATIONS = 576


def rom_bytes(rom):
    d = open(rom, "rb").read()
    return d[512:] if len(d) % 1024 == 512 else d


def at(d, addr):
    """a HiROM address ($C0 0000 on) as an offset"""
    return addr & 0x3FFFFF


def game_text(b):
    out = ""
    for c in b:
        if 0x80 <= c <= 0x99:
            out += chr(65 + c - 0x80)
        elif 0x9A <= c <= 0xB3:
            out += chr(97 + c - 0x9A)
        elif 0xB4 <= c <= 0xBD:
            out += chr(48 + c - 0xB4)
        else:
            out += {0xFF: " ", 0xC5: ".", 0xC4: "-", 0xC3: "'", 0xBE: "!", 0xBF: "?", 0xC0: "/", 0xC1: ":"}.get(c, "*")
    return out.strip()


def monster_name(d, n):
    return game_text(d[at(d, 0xCFC050) + 10 * n: at(d, 0xCFC050) + 10 * n + 10])


def formation(d, f):
    """a formation's monsters (numbers), from the ROM's table at CF/6200: 15
    bytes; byte 1 the places used, bytes 2 to 7 the monsters' low bytes, byte
    14 their ninth bits"""
    b = d[at(d, 0xCF6200) + 15 * f: at(d, 0xCF6200) + 15 * f + 15]
    return [b[2 + i] | ((b[14] >> i & 1) << 8) for i in range(6) if b[1] >> i & 1]


def run(cmd, env=None, timeout=900):
    return subprocess.run(cmd, capture_output=True, text=True, env=dict(os.environ, **(env or {})), timeout=timeout)


def make_state(rom, data, active=False):
    """the census's starting state: the party's save through Continue
    (active: Config's battle mode Active, the state census-walk-active)"""
    o = "/tmp/ff6-census-state"
    os.makedirs(o, exist_ok=True)
    base = os.path.join(data, F.GAME, F.BASE[0])
    srm = os.path.join(o, "census.srm")
    party = [p.replace("config=window,wait,gauge", "config=window,active,gauge") for p in PARTY] if active else PARTY
    r = run([sys.executable, os.path.join(HERE, "ff6_save.py"), base, srm, "slot=%d" % F.BASE[1], "chars=%s:%d" % (base, F.BASE[2])] + party)
    if r.returncode:
        sys.exit("the save: " + (r.stdout + r.stderr).strip())
    path = os.path.join(data, F.GAME, STATE + ("-active" if active else "") + ".state")
    if os.path.exists(path):
        os.chmod(path, 0o644)
    script = os.path.join(o, "make.txt")
    with open(script, "w") as f:
        f.write("\n".join(F.CONTINUE + ["ff6 part", "save " + path]) + "\n")
    r = run([HARNESS, CORE, rom, o, script], env={"RETRODS_SAVE": srm})
    ok = r.returncode == 0 and os.path.exists(path)
    print("%s: %s" % (path, "made" if ok else "FAILED: " + (r.stdout + r.stderr)[-300:]))
    return 0 if ok else 1


EPISODE = re.compile(
    r"ff6 episode (\d+): formation (\w+) frames (\d+)-(\d+) \((\d+)\) (.*?) \| reasons start (\d+) dialogue (\d+) unseen (\d+) blank (\d+), a menu open (\d+) \| "
    r"first: valid (\d) dlg (\d) menu (\w\w) (\w\w) open (\d+) closing (\d+) page (\S+) gfx (\w+):(\w\w) \| "
    r"middle \(frame (\d+)\): valid (\d) dlg (\d) menu (\w\w) (\w\w) (\w\w) (\w\w) open (\d+) closing (\d+) page (\S+) gfx (\w+):(\w\w) \| picture (\S+)")


def parse(text):
    """a run's output as a record"""
    rec = {"episodes": [], "fails": re.findall(r"ff6 soak FAIL \(frame (\d+)\): (.*)", text)}
    m = re.search(r"ff6 fight \S+ \S*: a battle after (\d+) frames; type (\d+), monsters ((?:\w{4} ?)+)", text)
    rec["started"] = m is not None
    if m:
        rec["type"] = int(m.group(2))
        rec["monsters"] = [int(x, 16) for x in m.group(3).split() if x != "FFFF"]
    m = re.search(r"ff6 soak: (\d+) frames, (\d+) taps \((\d+) taken, (\d+) dropped before their last press\), (\d+) pad presses, (\d+) failures(; the battle ended)?", text)
    if m:
        rec.update(frames=int(m.group(1)), taps=int(m.group(2)), taken=int(m.group(3)), pads=int(m.group(5)), failures=int(m.group(6)), ended=bool(m.group(7)))
    m = re.search(r"ff6 cover: the party's list on the game screen (\d+) of (\d+) frames; the picture looked at (\d+) times, (\d+) searches of the whole strip, ([\d.]+) ms", text)
    if m:
        rec.update(covered=int(m.group(1)), look_ms=float(m.group(5)))
    m = re.search(r"ff6 text: the game's windows in video memory against RetroDS's, (\d+) frames: the party (\d+), the commands (\d+), the enemies (\d+), the open list (\d+)", text)
    if m:
        rec["text"] = [int(m.group(k)) for k in (2, 3, 4, 5)]
    m = re.search(r"ff6 part: (\w+)", text)
    rec["part_after"] = m.group(1) if m else None
    m = re.search(r"census party: hp ((?:\d+ ?)+)", text)
    if m:
        rec["hp_after"] = [int(x) for x in m.group(1).split()]
    for m in EPISODE.finditer(text):
        g = m.groups()
        rec["episodes"].append(dict(
            n=int(g[0]), formation=int(g[1], 16), first=int(g[2]), last=int(g[3]), frames=int(g[4]), how=g[5], start=int(g[6]), dialogue=int(g[7]), unseen=int(g[8]),
            blank=int(g[9]), menu_open=int(g[10]), f_valid=int(g[11]), f_dlg=int(g[12]), f_menu=g[13] + " " + g[14], f_open=int(g[15]), f_closing=int(g[16]), f_page=g[17],
            f_gfx=g[19], m_frame=int(g[20]), m_valid=int(g[21]), m_dlg=int(g[22]), m_menu=" ".join(g[23:27]), m_open=int(g[27]), m_closing=int(g[28]), m_page=g[29],
            m_gfx=g[31], picture=os.path.basename(g[32]) if g[32] != "-" else None))
    rec["gfx"] = sorted(set(re.findall(r"ff6 gfx \(frame \d+\): (\w\w \w\w)", text)))
    san = re.search(r"(ERROR: AddressSanitizer[^\n]*|runtime error:[^\n]*)", text)
    if san:
        rec["sanitizer"] = san.group(1)
    return rec


def kind(ep, rec):
    """what an episode is, by what the game was doing (see the top)"""
    if ep["dialogue"] and ep["dialogue"] >= ep["unseen"]:
        return "dialogue"
    if ep["blank"] * 2 >= ep["unseen"] and ep["unseen"] > 60:
        return "nobody"
    if ep["start"] and ep["first"] < 400 and not ep["dialogue"]:
        return "start"
    if ep["how"] == "the battle ended":
        return "end"
    if ep["blank"] * 2 >= ep["unseen"] and ep["unseen"]:
        return "nobody"
    if ep["unseen"] <= 30 and (ep["m_menu"][:2] in ("01", "02", "04", "40") or ep["m_closing"] or ep["f_menu"][:2] in ("01", "02", "04", "40")):
        return "between"
    return "unexplained"


def one(f, a, d, worker):
    o = os.path.join(a.out, "work", "w%d" % worker)
    os.makedirs(o, exist_ok=True)
    state = F.state_path(a.data, a.state) if not os.path.isabs(a.state) else a.state
    if not os.path.exists(state):
        state = os.path.join(a.data, F.GAME, a.state + ".state")
    lines = ["load " + state, "wait 5", "ff6 episodes f%03X" % f, "ff6 fight 0x%X front" % f]
    lines += ["ff6 soak %d %d" % (a.frames, a.seed + f), "ff6 part", "peek 7E2EB5 2", "peek 7E2ED5 2", "peek 7E2EF5 2", "peek 7E2F15 2"]
    script = os.path.join(o, "f%03X.txt" % f)
    with open(script, "w") as fh:
        fh.write("\n".join(lines) + "\n")
    harness = HARNESS_ASAN if a.asan else HARNESS
    try:
        r = run([harness, CORE, a.rom, o, script], env={"ASAN_OPTIONS": "detect_leaks=0"}, timeout=600)
        text, code = r.stdout + r.stderr, r.returncode
    except subprocess.TimeoutExpired:
        text, code = "TIMEOUT", -9
    hp = re.findall(r"peek 7E2E[BDF]5: (\w\w) (\w\w)|peek 7E2F15: (\w\w) (\w\w)", text)
    if hp:
        text += "\ncensus party: hp %s\n" % " ".join(str(int((x[1] or x[3]) + (x[0] or x[2]), 16)) for x in hp)
    with open(os.path.join(a.out, "logs", "f%03X.log" % f), "w") as fh:
        fh.write(text)
    rec = parse(text)
    rec.update(formation=f, exit=code, table=formation(d, f), names=[monster_name(d, n) for n in formation(d, f)])
    for ep in rec["episodes"]:
        ep["kind"] = kind(ep, rec)
        if ep["picture"]:
            src = os.path.join(o, ep["picture"])
            if os.path.exists(src):
                os.replace(src, os.path.join(a.out, "pics", ep["picture"]))
    return rec


def formations(a):
    d = rom_bytes(a.rom)
    todo = []
    for part in (a.only.split(",") if a.only else ["0-%d" % (FORMATIONS - 1)]):
        lo, _, hi = part.partition("-")
        todo += list(range(int(lo, 0), int(hi or lo, 0) + 1))
    for sub in ("logs", "pics", "work"):
        os.makedirs(os.path.join(a.out, sub), exist_ok=True)
    results = {}
    path = os.path.join(a.out, "results.json")
    if os.path.exists(path) and a.only:
        results = {int(k): v for k, v in json.load(open(path)).items()}   # (a part run again: the rest kept)
    free = list(range(a.j))

    def work(f):
        w = free.pop()
        try:
            return one(f, a, d, w)
        finally:
            free.append(w)

    with ThreadPoolExecutor(max_workers=a.j) as pool:
        for n, rec in enumerate(pool.map(work, todo)):
            results[rec["formation"]] = rec
            if a.verbose or n % 48 == 47:
                print("%d of %d: formation %03X %s" % (n + 1, len(todo), rec["formation"], "started" if rec["started"] else "DID NOT START"), flush=True)
    with open(path, "w") as fh:
        json.dump({str(k): results[k] for k in sorted(results)}, fh, indent=1)
    print("%s: %d formations" % (path, len(results)))
    return report(a)


def load(out):
    return {int(k): v for k, v in json.load(open(os.path.join(out, "results.json"))).items()}


def report(a):
    res = load(a.out)
    empty = [f for f, r in res.items() if not r["table"]]
    not_started = [f for f, r in res.items() if r["table"] and not r["started"]]
    killed = [f for f, r in res.items() if r.get("hp_after") and not any(r["hp_after"])]
    failed = [(f, r["fails"]) for f, r in res.items() if r["fails"]]
    crashed = [f for f, r in res.items() if r["started"] and "frames" not in r]
    kinds = {}
    for f, r in sorted(res.items()):
        for ep in r["episodes"]:
            ep["kind"] = kind(ep, r)   # (by the rules as they are now, whenever the run was made)
            kinds.setdefault(ep["kind"], []).append((f, ep))
    ran = [r for r in res.values() if "frames" in r]
    frames = sum(r["frames"] for r in ran)
    covered = sum(r.get("covered", 0) for r in ran)
    print("%d formations: %d with no monster in the table, %d started and soaked (%d frames, the party's list on %d of them: %.1f%%), %d ended within the soak" % (
        len(res), len(empty), len(ran), frames, covered, 100.0 * covered / max(1, frames), sum(1 for r in ran if r.get("ended"))))
    print("recognition: %.3f ms a frame (host, mean)" % (sum(r.get("look_ms", 0) * r["frames"] for r in ran) / max(1, frames)))
    print("didn't start (%d): %s" % (len(not_started), " ".join("%03X" % f for f in not_started)))
    print("started, the soak didn't finish (%d): %s" % (len(crashed), " ".join("%03X" % f for f in crashed)))
    print("the party dead at the end (%d): %s" % (len(killed), " ".join("%03X" % f for f in killed)))
    print("soak failures (%d formations):" % len(failed))
    seen = {}
    for f, fails in failed:
        for frame, what in fails:
            key = re.sub(r"\d+", "N", what)[:90]
            seen.setdefault(key, []).append((f, frame, what))
    for key, v in sorted(seen.items(), key=lambda kv: -len(kv[1])):
        print("  %3d x %s   (first: formation %03X frame %s: %s)" % (len(v), key, v[0][0], v[0][1], v[0][2][:160]))
    text = [sum(r["text"][k] for r in ran if "text" in r) for k in range(4)]
    print("the game's text against RetroDS's: the party %d, the commands %d, the enemies %d, the open list %d differences that held" % tuple(text))
    print("episodes (the party's list off the game screen):")
    for k, v in sorted(kinds.items()):
        lens = sorted(ep["frames"] for _, ep in v)
        print("  %-12s %4d in %3d formations, %d to %d frames (median %d)" % (k, len(v), len(set(f for f, _ in v)), lens[0], lens[-1], lens[len(lens) // 2]))
    for f, ep in kinds.get("unexplained", [])[:a.max if hasattr(a, "max") and a.max else 60]:
        print("    %03X %-22s frames %d-%d (%d) %s | start %d dlg %d unseen %d menu open %d | first menu %s page %s | middle menu %s open %d closing %d page %s gfx %s | %s" % (
            f, "/".join(res[f]["names"])[:22], ep["first"], ep["last"], ep["frames"], ep["how"], ep["start"], ep["dialogue"], ep["unseen"], ep["menu_open"],
            ep["f_menu"], ep["f_page"], ep["m_menu"], ep["m_open"], ep["m_closing"], ep["m_page"], ep["m_gfx"], ep["picture"]))
    return 0


def sheet(a):
    from PIL import Image, ImageDraw
    res = load(a.out)
    tiles = []
    for f, r in sorted(res.items()):
        for ep in r["episodes"]:
            ep["kind"] = kind(ep, r)
            if a.kind and ep["kind"] != a.kind:
                continue
            p = os.path.join(a.out, "pics", ep["picture"] or "-")
            if os.path.exists(p):
                tiles.append((f, r, ep, p))
    tiles = tiles[:a.max or 400]
    if not tiles:
        print("no episode pictures")
        return 1
    cols = 6
    rows = (len(tiles) + cols - 1) // cols
    img = Image.new("RGB", (cols * 260, rows * 250), (32, 32, 32))
    dr = ImageDraw.Draw(img)
    for n, (f, r, ep, p) in enumerate(tiles):
        x, y = (n % cols) * 260 + 2, (n // cols) * 250
        dr.text((x, y), "%03X %s" % (f, "/".join(r["names"])[:34]), fill=(255, 255, 0))
        dr.text((x, y + 11), "%s %d-%d (%d) menu %s" % (ep["kind"], ep["first"], ep["last"], ep["frames"], ep["m_menu"][:5]), fill=(200, 200, 200))
        img.paste(Image.open(p).convert("RGB").resize((256, 224)), (x, y + 24))
    img.save(a.png)
    print("%s: %d episodes" % (a.png, len(tiles)))
    return 0


# ---- the monsters' AI scripts (the disassembly's src/battle/ai_script.asm)

# the commands that stage something (the handoff's list): what a player sees
# beyond attacks. (kill / show / hide / restore_monsters are the
# disassembly's names for _op_monster_entry_exit)
STAGING = ["dlg", "battle_event", "change_battle", "kill_monsters", "kill_monsters_wait", "show_monsters", "hide_monsters", "restore_monsters", "end_battle",
           "recruit_gau", "end_veldt", "target_on", "target_off", "hide_piranha", "kefka_head", "kefka_death", "chars_run_left", "chars_run_right",
           "invincible_on", "invincible_off", "set_status"]


def monster_enum(disasm):
    """the disassembly's names for the monsters, in the ROM's order"""
    names, on = [], False
    for line in open(os.path.join(disasm, "src", "common", "const.inc"), errors="replace"):
        t = line.split(";")[0].strip()
        if t == ".enum MONSTER":
            on = True
        elif on and t == ".endenum":
            break
        elif on and t:
            names.append(t.split()[0])
    return names


def ai_scripts(disasm):
    """every monster's script as its staging commands: {NAME: [(part, [the
    if_ lines it stands under], command, arguments, the comment after it)]},
    part "turn" (the script it runs on its turns) or "hit" (its
    retaliation: run when something is done to it)"""
    out, name, part, conds, in_block, last = {}, None, "turn", [], False, None
    for raw in open(os.path.join(disasm, "src", "battle", "ai_script.asm"), errors="replace"):
        line = raw.rstrip("\n")
        t = line.split(";")[0].strip()
        if not t:
            c = line.strip()
            if c.startswith(";") and last is not None and not c.startswith("; ---"):
                last[4] = (last[4] + " " + c[1:].strip()).strip()   # (a dlg's words, in the comment under it)
            continue
        w = t.replace(",", " ").split()
        if w[0] == "ai_script" and len(w) > 1:
            name, part, conds, in_block, last = w[1], "turn", [], False, None
            out[name] = []
            continue
        if name is None:
            continue
        if w[0].startswith("if_") or w[0] == "IF_NEVER":
            if in_block:
                conds, in_block = [], False
            conds.append(t)
        elif w[0] == "end_if":
            conds, in_block = [], False
        elif w[0] == "end":
            part, conds, in_block = "hit", [], False
        elif w[0] == "end_retal":
            conds, in_block = [], False
        else:
            in_block = True
            if w[0] in STAGING:
                last = [part, list(conds), w[0], " ".join(w[1:]), ""]
                out[name].append(last)
                continue
        last = None
    return out


def scripts(a):
    disasm, rom = a.args[0], a.args[1]
    d = rom_bytes(rom)
    names = monster_enum(disasm)
    sc = ai_scripts(disasm)
    where = {}
    for f in range(FORMATIONS):
        for n in formation(d, f):
            where.setdefault(n, []).append(f)
    rows = []
    for i, nm in enumerate(names[:384]):
        cmds = sc.get(nm, [])
        if cmds:
            rows.append(dict(monster=i, label=nm, name=monster_name(d, i), formations=sorted(set(where.get(i, []))), commands=[
                dict(part=c[0], when=c[1], command=c[2], args=c[3], words=c[4]) for c in cmds]))
    if a.json:
        with open(a.json, "w") as fh:
            json.dump(rows, fh, indent=1)
    count = {}
    for r in rows:
        for c in r["commands"]:
            count[c["command"]] = count.get(c["command"], 0) + 1
    print("%d of %d monsters' scripts stage something: %s" % (len(rows), len(sc), ", ".join("%s %d" % kv for kv in sorted(count.items(), key=lambda kv: -kv[1]))))
    print("%d of them are in no formation: %s" % (sum(1 for r in rows if not r["formations"]), " ".join(r["label"] for r in rows if not r["formations"])))
    for r in rows:
        print("\n%03X %s (%s): formations %s" % (r["monster"], r["name"] or "(no name)", r["label"], " ".join("%03X" % f for f in r["formations"]) or "none"))
        for c in r["commands"]:
            print("    %-4s %-18s %-28s %s%s" % (c["part"], c["command"], c["args"][:28], "; ".join(c["when"]) or "always", ("   \"%s\"" % c["words"][:70]) if c["words"] else ""))
    return 0


def battle_events(disasm):
    """the disassembly's names for the battle event scripts, by number"""
    names, on = {}, False
    for line in open(os.path.join(disasm, "src", "btlgfx", "battle_event_script.inc"), errors="replace"):
        m = re.match(r"\s+(\w+)\s*;\s*=\s*(\d+)", line)
        if m:
            names[m.group(1)] = int(m.group(2))
    return names


def stage_one(mon, f, a, worker):
    """one scripted monster's formation, staged: soaked, with the harness's
    help for its script's conditions (the monsters' HP taken to a half, a
    tenth and 1, for "HP below" moments and last words; time for timers)"""
    o = os.path.join(a.out, "work", "w%d" % worker)
    os.makedirs(o, exist_ok=True)
    state = os.path.join(a.data, F.GAME, STATE + ".state")
    tag = "s%03X-%03X" % (mon, f)
    lines = ["load " + state, "wait 5", "ff6 episodes " + tag, "ff6 fight 0x%X front" % f, "ff6 soak 900 %d" % (a.seed + f),
             "ff6 monhp 50", "ff6 soak 600 %d" % (a.seed + f + 1), "ff6 monhp 10", "ff6 soak 600 %d" % (a.seed + f + 2),
             "ff6 monhp 1", "ff6 soak 1800 %d" % (a.seed + f + 3), "ff6 part"]
    script = os.path.join(o, tag + ".txt")
    with open(script, "w") as fh:
        fh.write("\n".join(lines) + "\n")
    try:
        r = run([HARNESS, CORE, a.rom, o, script], timeout=900)
        text, code = r.stdout + r.stderr, r.returncode
    except subprocess.TimeoutExpired:
        text, code = "TIMEOUT", -9
    with open(os.path.join(a.out, "logs", tag + ".log"), "w") as fh:
        fh.write(text)
    rec = parse(text)
    rec.update(formation=f, monster=mon, exit=code)
    rec["fails"] = re.findall(r"ff6 soak FAIL \(frame (\d+)\): (.*)", text)
    for ep in rec["episodes"]:
        ep["kind"] = kind(ep, rec)
        if ep["picture"] and os.path.exists(os.path.join(o, ep["picture"])):
            os.replace(os.path.join(o, ep["picture"]), os.path.join(a.out, "pics", ep["picture"]))
    return rec


def stage(a):
    """every monster whose script stages something, in a formation of its
    own, with what was reached: the dialogue and battle events by the
    battle graphics script's commands seen ("ff6 gfx": 10 a monster's
    words with their number, 0F a battle event with its, 12 the battle
    changed, 13 monsters entering or leaving), the rest by what the run
    shows (the battle ended)"""
    disasm, a.rom = a.args[0], os.path.abspath(a.args[1])
    d = rom_bytes(a.rom)
    names = monster_enum(disasm)
    sc = ai_scripts(disasm)
    events = battle_events(disasm)
    where = {}
    for f in range(FORMATIONS):
        for n in formation(d, f):
            where.setdefault(n, []).append(f)
    todo = []
    for i, nm in enumerate(names[:384]):
        if sc.get(nm) and where.get(i):
            if a.only and i not in [int(x, 0) for x in a.only.split(",")]:
                continue   # (--only: these monsters)
            for f in sorted(set(where[i]))[:a.max or 2]:   # (its first formations: the same script runs in each)
                todo.append((i, f))
    for sub in ("logs", "pics", "work"):
        os.makedirs(os.path.join(a.out, sub), exist_ok=True)
    free = list(range(a.j))

    def work(t):
        w = free.pop()
        try:
            return stage_one(t[0], t[1], a, w)
        finally:
            free.append(w)

    with ThreadPoolExecutor(max_workers=a.j) as pool:
        recs = list(pool.map(work, todo))
    by = {}
    for r in recs:
        by.setdefault(r["monster"], []).append(r)
    rows, reached, total = [], 0, 0
    for i, nm in enumerate(names[:384]):
        cmds = sc.get(nm)
        if not cmds:
            continue
        runs = by.get(i, [])
        gfx = set(g for r in runs for g in r.get("gfx", []))
        ended = any(r.get("ended") or r.get("part_after") not in (None, "battle") for r in runs)
        out = []
        for part, when, cmd, args, words in cmds:
            got = None
            if cmd == "dlg":
                n = int(args.split()[0].replace("$", ""), 16)
                got = ("10 %02X" % (n & 0xFF)) in gfx
            elif cmd == "battle_event":
                got = args.split()[0] in events and ("0F %02X" % events[args.split()[0]]) in gfx
            elif cmd in ("kill_monsters", "kill_monsters_wait", "show_monsters", "hide_monsters", "restore_monsters"):
                got = any(g.startswith("13 ") for g in gfx)
            elif cmd == "change_battle":
                got = any(g.startswith("12 ") for g in gfx)
            elif cmd == "end_battle":
                got = ended
            total += got is not None
            reached += bool(got)
            out.append(dict(part=part, when=when, command=cmd, args=args, words=words, reached=got))
        rows.append(dict(monster=i, label=nm, name=monster_name(d, i), formations=sorted(set(where.get(i, []))), ran=[r["formation"] for r in runs],
                         commands=out, gfx=sorted(gfx), fails=[x for r in runs for x in r["fails"]],
                         episodes=[dict(formation=r["formation"], **{k: ep[k] for k in ("kind", "first", "last", "frames", "picture", "m_menu", "m_gfx")}) for r in runs for ep in r["episodes"]]))
    with open(os.path.join(a.out, "stage.json"), "w") as fh:
        json.dump(rows, fh, indent=1)
    print("%d scripted monsters, %d runs; of %d staging commands that can be told from a run, %d were reached" % (len(rows), len(recs), total, reached))
    kinds = {}
    for r in rows:
        for ep in r["episodes"]:
            kinds[ep["kind"]] = kinds.get(ep["kind"], 0) + 1
    print("episodes: %s" % ", ".join("%s %d" % kv for kv in sorted(kinds.items())))
    nf = sum(1 for r in rows if r["fails"])
    print("soak failures in %d monsters' runs" % nf)
    for r in rows:
        miss = [c for c in r["commands"] if c["reached"] is False]
        print("%03X %-10s formations run %s: %d of %d reached%s%s" % (
            r["monster"], r["name"] or r["label"], " ".join("%03X" % f for f in r["ran"]) or ("none: in no formation" if not r["formations"] else "not run"),
            sum(1 for c in r["commands"] if c["reached"]), sum(1 for c in r["commands"] if c["reached"] is not None),
            "; not reached: " + "; ".join("%s %s (%s)" % (c["command"], c["args"][:18], "; ".join(c["when"])[:60] or "always") for c in miss[:3]) if miss else "",
            "; FAILED: " + r["fails"][0][1][:100] if r["fails"] else ""))
    return 0


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("what", choices=["state", "formations", "report", "sheet", "scripts", "stage"])
    ap.add_argument("args", nargs="*")
    ap.add_argument("--data", default=os.path.join(os.path.dirname(REPO), "test-data"))
    ap.add_argument("--only")
    ap.add_argument("--frames", type=int, default=1500)
    ap.add_argument("--out", default="/tmp/ff6-census")
    ap.add_argument("-j", type=int, default=max(2, (os.cpu_count() or 2) - 2))
    ap.add_argument("--state", default=STATE)
    ap.add_argument("--active", action="store_true")
    ap.add_argument("--asan", action="store_true")
    ap.add_argument("--seed", type=int, default=1000)
    ap.add_argument("--kind")
    ap.add_argument("--max", type=int, default=0)
    ap.add_argument("--md", action="store_true")
    ap.add_argument("--json", help="scripts: write the list here too")
    ap.add_argument("-v", "--verbose", action="store_true")
    a = ap.parse_args()
    if a.what == "state":
        return make_state(os.path.abspath(a.args[0]), a.data, a.active)
    if a.what == "formations":
        a.rom = os.path.abspath(a.args[0])
        if a.active and a.state == STATE:
            a.state = STATE + "-active"
        return formations(a)
    if a.what == "scripts":
        return scripts(a)
    if a.what == "stage":
        return stage(a)
    if a.what == "report":
        a.out = a.args[0] if a.args else a.out
        return report(a)
    a.out, a.png = a.args[0], a.args[1]
    return sheet(a)


if __name__ == "__main__":
    sys.exit(main())
