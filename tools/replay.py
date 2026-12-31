#!/usr/bin/env python3
"""replay: play a RetroDS bug report back in the desktop app, and make it a test.

    tools/replay.py REPORT.zip [--out DIR]
    tools/replay.py REPORT.zip --case ID      also add it to the suite

A bug report (the pause menu's Submit a Bug Report, or scripts/duo-reports.sh
--now) holds the game about ten seconds before (GAME-DATE-rewound.state, with
the second screen as it was), and GAME-DATE-replay.txt: from that moment, by
turn of the play loop, the buttons as the player pressed them, every touch
on either screen, the settings and screens' sizes they were made with, the
keys the game got, and a hash of the game's picture at the end.

This turns it into an input script for the desktop app (LOAD the state, the
buttons a turn, the touches at theirs, HASH and a picture at the end), runs
it through look (the Duo's two screens), and checks the replay ends on the
same picture of the game as the report: the emulator is deterministic, so if
it doesn't, something that mattered wasn't recorded (the keys the game got
in the replay are compared with the report's, to say where they part).

Out (build/replay/NAME/, or --out): script.txt, end.png (both screens as
the replay ended), report-screens.png (as the Duo had them, if the report
has its picture), both.png (the two side by side), verdict.txt.

--case ID   writes the report as a regression case: its state copied to
            ../test-data/<game>/report-ID.state, the case added to
            tests/regress/<game>.json with the player's note as what to
            expect (edit it: say what should be seen once it's fixed). A
            fixed bug's report becomes its test; approve its picture with
            tools/regress.py --update ID when the picture is right.
--rule R    the rule(s) the case checks (comma-separated)

Exits 0 when the replay reached the report's picture, 1 when not.
"""
# serial: one report is one run of the app
import argparse
import json
import os
import re
import shutil
import sys
import zipfile

from PIL import Image

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import games  # noqa: E402
import look   # noqa: E402

BUTTONS = ["A", "B", "X", "Y", "START", "SELECT", "HOME", "L", "R", "L2", "R2", "L3", "UP", "DOWN", "LEFT", "RIGHT"]   # ui.h's B_* order
# the settings a replay runs with: what changes the pictures or what happens
SETTINGS = {"scale", "map_scale", "shader", "swap", "screen_gap_mm", "overlays", "overlay_style", "bezel_logo", "frame_buffer"}
GAME_PREFIXES = ("sm_", "alttp_", "smw_", "yi_", "sotn_", "ff6_")
CODES = {"D63ED5F8": "sm", "CD1C51F4": "alttprr", "SLUS-00067": "sotn"}


def buttons(mask):
    names = [n for i, n in enumerate(BUTTONS) if mask >> i & 1]
    return "+".join(names) if names else "-"


def parse(text):
    r = {"set": {}, "b": [], "p": [], "k": [], "menu": 0, "lost": 0}
    for line in text.splitlines():
        p = line.split()
        if not p or p[0].startswith("#"):
            continue
        if p[0] == "set":
            k, v = line[4:].split("=", 1)
            r["set"][k] = v
        elif p[0] == "b":
            r["b"].append((int(p[1]), int(p[2], 16)))
        elif p[0] == "k":
            r["k"].append((int(p[1]), int(p[2], 16)))
        elif p[0] == "p":
            r["p"].append((int(p[1]), int(p[2]), int(p[3]), int(p[4]), int(p[5]), float(p[6])))
        elif p[0] == "end":
            r["end"] = (int(p[1]), p[2])
        elif p[0] == "game":
            r["code"], r["name"] = p[1], line.split(" ", 2)[2]
        elif p[0] in ("menu", "lost", "frame_buffer", "game_screen", "cheats"):
            r[p[0]] = int(p[1])
        else:
            r[p[0]] = " ".join(p[1:])
    return r


def script_of(r):
    """the report as the app's script lines: turn t of the report is tick t + 1 (the state is loaded before the first)"""
    lines = []
    for t, mask in r["b"]:
        lines.append((t + 1, 0, buttons(mask)))
    for t, kind, screen, x, y, span in r["p"]:
        lines.append((t + 1, 1, "PTR:%d,%d,%d,%d,%.1f" % (kind, screen, x, y, span)))
    end = r["end"][0] + 1
    lines.append((end, 2, "HASH"))
    lines.append((end, 3, "SHOT:end"))
    lines.sort(key=lambda l: (l[0], l[1]))
    return ["%d %s" % (t, w) for t, _, w in lines]


def tag_of(r):
    if r["code"] in CODES:
        return CODES[r["code"]]
    t = games.tag_of(r["name"] + (".cue" if r.get("system") == "psx" else ".sfc"))
    if t:
        return t
    for tag, g in games.GAMES.items():   # (by the name's start, as the owner's files are named)
        if any(os.path.basename(p).split("*")[0].split("(")[0].strip().lower() in r["name"].lower() for p in g[1]):
            return tag
    return None


def settings_of(r):
    s = {k: v for k, v in r["set"].items() if k in SETTINGS or k.startswith(GAME_PREFIXES)}
    s["frame_buffer"] = str(r.get("frame_buffer", 0))
    s["replay_start"] = "1"
    return s


def run(zip_path, out=None, quiet=False):
    name = os.path.splitext(os.path.basename(zip_path))[0]
    out = os.path.abspath(out or os.path.join(games.REPO, "build", "replay", name))
    os.makedirs(out, exist_ok=True)
    with zipfile.ZipFile(zip_path) as z:
        z.extractall(out)
    rp = [f for f in os.listdir(out) if f.endswith("-replay.txt")]
    if not rp and os.path.basename(zip_path).startswith("RetroDS-"):
        raise SystemExit("replay: %s is a report of the app, made on the game list (Settings > System): no game ran, so there is nothing to play back. Its -info.txt has the note, the settings and the log; its -screens.png the screens." % zip_path)
    if not rp:
        raise SystemExit("replay: %s has no -replay.txt (a report from before the toolchain's recorder: play its -keys.txt in the harness)" % zip_path)
    r = parse(open(os.path.join(out, rp[0])).read())
    tag = tag_of(r)
    if not tag:
        raise SystemExit("replay: don't know the game %s (%s): tools/games.py" % (r["name"], r["code"]))
    notes = []
    if r.get("screens") != "%dx%d,%dx%d" % (look.TOP[0], look.TOP[1], look.BOTTOM[0], look.BOTTOM[1]):
        notes.append("the report's screens were %s, not the Duo's: touches may land elsewhere" % r.get("screens"))
    if r["menu"]:
        notes.append("RetroDS's menu was open during the report's seconds: what was done in it isn't replayed")
    if r["lost"]:
        notes.append("the report's log didn't reach back to its state (a long time in a menu, or very many touches): not replayable")
    if r.get("cheats"):
        notes.append("%d cheat(s) were on: not replayed" % r["cheats"])
    lines = script_of(r)
    with open(os.path.join(out, "script.txt"), "w") as f:
        f.write("\n".join(lines) + "\n")
    state = os.path.join(out, r["state"])
    res = look.run(tag, state, "\n".join(lines), out=os.path.join(out, "run"), settings=settings_of(r), env_extra={"RETRODS_DEBUG": "1"})
    log = res["log"]
    m = re.search(r"script: picture hash ([0-9a-f]{8})", log)
    got = m.group(1) if m else None
    same = got == r["end"][1]
    verdict = ["report: %s" % os.path.basename(zip_path), "game: %s (%s), %d turns, %d button change(s), %d touch event(s)" % (
        games.GAMES[tag][0], r["code"], r["end"][0], len(r["b"]), len(r["p"]))]
    info = [f for f in os.listdir(out) if f.endswith("-info.txt")]
    note = ""
    if info:
        t = open(os.path.join(out, info[0]), errors="replace").read()
        m2 = re.search(r"== Note from the player\n(.*?)\n(?:\n|==)", t, re.S)
        note = m2.group(1).strip() if m2 else ""
    if note:
        verdict.append("the player's note: " + note)
    verdict += ["note: " + n for n in notes]
    if same:
        verdict.append("REPLAYED: the replay ends on the report's picture of the game (hash %s)" % got)
    else:
        verdict.append("NOT THE SAME: the replay's picture hash is %s, the report's %s" % (got, r["end"][1]))
        # where the keys the game got part: the report's against the replay's (the debug log's key lines)
        mine = [int(k, 16) for k in re.findall(r"frame \d+: game keys ([0-9a-f]+)", log)]
        theirs = [k for _, k in r["k"]]
        if theirs and theirs[0] == 0:
            theirs = theirs[1:]
        i = next((i for i, (a, b) in enumerate(zip(mine, theirs)) if a != b), min(len(mine), len(theirs)))
        if mine == theirs:
            verdict.append("  the game got the same keys in the same order (%d changes): the difference is in when, or in what the report doesn't hold (the second screen's state at the start, a setting)" % len(mine))
        else:
            verdict.append("  the keys the game got part at change %d: the replay's %s, the report's %s" % (
                i, " ".join("%x" % k for k in mine[max(0, i - 2):i + 3]), " ".join("%x" % k for k in theirs[max(0, i - 2):i + 3])))
    pics = []
    if "end" in res["windows"]:
        look.held(res["windows"]["end"], 0.5).save(os.path.join(out, "end.png"))
        pics.append(("the replay", look.held(res["windows"]["end"], 0.5)))
        verdict.append("picture: " + os.path.join(out, "end.png"))
    sc = [f for f in os.listdir(out) if f.endswith("-screens.png")]
    if sc:
        import duo_run
        w = duo_run.window_of(Image.open(os.path.join(out, sc[0])).convert("RGB"))
        look.held(w, 0.5).save(os.path.join(out, "report-screens.png"))
        pics.insert(0, ("the report", look.held(w, 0.5)))
    if len(pics) == 2:
        both = Image.new("RGB", (pics[0][1].width + pics[1][1].width + 8, pics[0][1].height), (90, 90, 96))
        both.paste(pics[0][1], (0, 0))
        both.paste(pics[1][1], (pics[0][1].width + 8, 0))
        both.save(os.path.join(out, "both.png"))
        verdict.append("the report's screens | the replay's: " + os.path.join(out, "both.png"))
    with open(os.path.join(out, "verdict.txt"), "w") as f:
        f.write("\n".join(verdict) + "\n")
    if not quiet:
        print("\n".join(verdict))
    return {"same": same, "tag": tag, "report": r, "lines": lines, "state": state, "note": note, "out": out, "hash": r["end"][1]}


def add_case(res, case_id, rules):
    tag = res["tag"]
    dst = os.path.join(games.game_data(tag), "report-%s.state" % case_id)
    os.makedirs(os.path.dirname(dst), exist_ok=True)
    shutil.copy(res["state"], dst)
    os.chmod(dst, 0o444)
    path = os.path.join(games.REPO, "tests", "regress", "%s.json" % tag)
    spec = json.load(open(path))
    if any(c["id"] == case_id for c in spec["cases"]):
        raise SystemExit("replay: tests/regress/%s.json already has a case %s" % (tag, case_id))
    s = settings_of(res["report"])
    spec["cases"].append({
        "id": case_id, "rules": rules, "from_report": True,
        "expect": "From a bug report%s. EDIT: say what should be seen at the end once it's fixed." % (
            ' (the player\'s note: "%s")' % res["note"] if res["note"] else ""),
        "state": "report-%s" % case_id, "settings": s, "script": res["lines"],
        "checks": [{"type": "log", "what": "the replay ends on the report's picture of the game", "match": "script: picture hash %s" % res["hash"]}]})
    with open(path, "w") as f:
        f.write(json.dumps(spec, indent=1, ensure_ascii=False) + "\n")
    print("case %s added to tests/regress/%s.json (state: %s). Edit its expect; once the bug is fixed the picture hash will change: "
          "replace the hash check with what should be seen, and approve the picture (tools/regress.py --update %s)." % (case_id, tag, dst, case_id))


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("report")
    ap.add_argument("--out")
    ap.add_argument("--case")
    ap.add_argument("--rule", default="")
    a = ap.parse_args()
    res = run(a.report, a.out)
    if a.case:
        add_case(res, a.case, [x for x in a.rule.split(",") if x])
    return 0 if res["same"] else 1


if __name__ == "__main__":
    sys.exit(main())
