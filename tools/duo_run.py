#!/usr/bin/env python3
"""duo-run: run an input script inside RetroDS on the Duo, over adb, and
bring back what it showed.

    scripts/duo-run.sh GAME STATE [SCRIPT] [--out DIR] [--set key=value ...]
    scripts/duo-run.sh sm crateria-ship "60 TAP:top:0.78,0.93; 120 SHOT:samus"
    scripts/duo-run.sh ff6 device:slot3 "300 SHOT:battle" --device-save
    scripts/duo-run.sh sotn fresh tests/look/sotn-boot.txt --host

The same script as scripts/look.sh takes (docs/TESTING.md has its lines):
keys and touches are put in inside the app, at exact frames, not through
`adb shell input`. STATE is a test state's name here (pushed for the run),
"fresh", "list" (no game: the app at its game list), or "device:slotN" /
"device:auto": the state in that slot on the
Duo, read where it is and never written.

What a run does:
 1. stops unless a device is connected and RetroDS isn't the app in front;
 2. wakes the Duo if it's asleep (and puts it back to sleep at the end),
    notes the media volume, mutes it, and puts it back at the end; for a
    run longer than the screen's timeout, lengthens it, and puts it back;
 3. notes every file of the owner's (RetroDS/states, RetroDS's settings,
    the saves beside the ROMs: name, size, time);
 4. pushes the script (and the state) into RetroDS/test-run/, with a
    .testrun file: RetroDS reads it once at its next start and runs the
    game with states, saves, settings and logos in RetroDS/test-run/, not
    the owner's (the owner's save beside the ROM isn't even copied, unless
    --device-save copies it into the run's folder first);
 5. starts RetroDS, waits for the script's QUIT, and closes it;
 6. pulls each SHOT (both displays' pictures, from the app itself) and the
    log, and writes the pictures as look does (the Duo as held);
 7. checks the owner's files are as they were (and says so loudly if not);
 8. prints the frame times the log has for the run, tagged device, and the
    app's memory (dumpsys meminfo's TOTAL PSS) read every minute of it:
    memory.csv and memory.png, its curve (#166).

--host         run the script on the PC too, and write each picture beside
               the PC's (NAME.vs-host.png: the Duo's left, the PC's right)
--save FILE    a battery save for the run (pushed into the run's folder)
--device-save  the owner's own save for the game, copied into the run's folder
--form chd     the game's disc as a .chd on the Duo (its own name, that ending), not the disc itself
--test-rom NAME.sfc   the game is the made-up ROM RetroDS doesn't know (tools/test_rom.py, #208),
               pushed under that name into the run's folder; GAME is then only the run's tag
--test-logo    a made-up logo for it, as the player's own (in the run's folder too)
--set k=v      a setting for the run (run_ahead is 0 unless given: the pictures and
               frame times are the real frame's; run_ahead=default leaves the app's: 2 on the Duo)
--env RETRODS_NAME=value   a variable for the run (a .testrun line), as a
               case's "env" ("RETRODS_TEST_RETRODX=1<tab>1000": NFL 2K5's start with a
               stand-in, never the RetroDX on the Duo, #277)
--cards DIR    made-up VMU cards for VMU Manager (#207): the folder pushed to the run's in/cards,
               which --env names as {cards} ("RETRODS_VMUSYNC=duo={cards}/duo;pro=none;data={cards}")
--soak MIN     no script: the game's soak (its case in tests/regress, the
               same seeded taps, swipes and presses) for MIN minutes, from
               STATE (#166: a long run for the memory curve)
--timeout S    how long to wait for the script to end (default: from its length)
--keep         leave RetroDS/test-run on the Duo afterwards (for a look)
--sgdb-art     the game list with the owner's SteamGridDB art (#98): its
               pictures and looks copied on the Duo into the run's folder
               with the games' disc and cartridge pictures (#267)
               (read there, never written), SteamGridDB on with a stand-in
               key (nothing is downloaded: every game's art is there)
--ra-offline   RetroAchievements offline, as the PC's cases (#84): Super
               Metroid's set and badges pushed into the run's folder, the
               app answering the server itself (nothing sent, the owner's
               account untouched); --ra-signed-out with the sign-in refused

Out: build/duo-run/GAME-STATE/ (or --out): NAME.png, NAME.raw.png (the
app's own stacked picture), retrods.log, report.txt, memory.csv, memory.png.
"""
# serial: one Duo, and RetroDS runs one game at a time on it
import argparse
import fnmatch
import os
import re
import subprocess
import sys
import time

from PIL import Image

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import games  # noqa: E402
import test_rom  # noqa: E402
import look   # noqa: E402

ADB = os.environ.get("ADB", "/mnt/c/ProgramData/chocolatey/bin/adb.exe")
PKG = "io.github.iosue_iulianus.retrods"
HOME = "/storage/emulated/0/RetroDS"
RUN = HOME + "/test-run"
ROMS = "/storage/emulated/0/ROMs"
BAND = 24   # clip.h's CLIP_BAND: between the two screens in the app's stacked picture


def die(msg, code=1):
    print("duo-run: " + msg, file=sys.stderr)
    sys.exit(code)


class Duo:
    def __init__(self):
        out = subprocess.run([ADB, "devices"], capture_output=True, text=True).stdout.replace("\r", "")
        serial = os.environ.get("RETRODS_DUO")
        if not serial:
            for line in out.splitlines()[1:]:
                p = line.split()
                if len(p) == 2 and p[1] == "device" and ":" in p[0]:
                    serial = p[0]
                    break
        if not serial:
            die("no device (adb.exe devices; the Duo's wireless debugging port changes: adb.exe mdns services)")
        self.serial = serial

    def adb(self, *args, check=False):
        r = subprocess.run([ADB, "-s", self.serial] + list(args), capture_output=True, text=True, errors="replace")
        if check and r.returncode != 0:
            die("adb %s failed: %s" % (" ".join(args[:2]), (r.stdout + r.stderr).strip()[-300:]))
        return (r.stdout + r.stderr).replace("\r", "")

    def sh(self, cmd, check=False):
        return self.adb("shell", cmd, check=check)

    def front(self):
        return self.sh('dumpsys activity activities | grep -E "ResumedActivity:"')

    def retrods_in_front(self):
        return PKG in self.front()

    def running(self):
        return self.sh("pidof " + PKG).strip() != ""

    def asleep(self):
        return "mWakefulness=Asleep" in self.sh("dumpsys power | grep mWakefulness=") or "mWakefulness=Dozing" in self.sh("dumpsys power | grep mWakefulness=")

    def wake(self):
        """screens on (RetroDS waits for its two displays): True if they are"""
        self.sh("input keyevent KEYCODE_WAKEUP")
        time.sleep(1.5)
        self.sh("wm dismiss-keyguard")
        return not self.asleep()

    def sleep(self):
        self.sh("input keyevent KEYCODE_SLEEP")

    def pss_kb(self):
        """the app's memory now: dumpsys meminfo's TOTAL PSS, KB (None if it isn't running)"""
        m = re.search(r"TOTAL PSS:\s+(\d+)", self.sh("dumpsys meminfo " + PKG))
        return int(m.group(1)) if m else None

    def screen_timeout(self):
        """the screen's timeout, ms (Settings > Display), or None"""
        v = self.sh("settings get system screen_off_timeout").strip()
        return int(v) if v.isdigit() else None

    def set_screen_timeout(self, ms):
        self.sh("settings put system screen_off_timeout %d" % ms)

    def battery(self):
        m = re.search(r"level: (\d+)", self.sh("dumpsys battery"))
        return int(m.group(1)) if m else 100

    def volume(self):
        m = re.search(r"getStreamVolume\(3\) -> (\d+)", self.sh("cmd audio get-stream-volume 3"))
        return int(m.group(1)) if m else None

    def set_volume(self, v):
        # (cmd audio, not cmd media_session: on the Duo's Android 16 the
        # media session's --set 0 left the stream muted, and its --set 6
        # afterwards read back 0: the owner's volume wasn't put back, #166)
        self.sh("cmd audio set-volume 3 %d" % v)

    def fingerprint(self):
        """the owner's files: {path: (size, time)} (not the run's folder, the logs or the cores' cache)"""
        cmd = ("find %s/states %s -maxdepth 2 -type f ! -path '*/cache/*' ! -path '*/logos/*' -exec stat -c '%%s %%Y %%n' {} + 2>/dev/null; "
               "find %s -maxdepth 1 -type f ! -name retrods.log ! -name launch.log ! -name .testrun -exec stat -c '%%s %%Y %%n' {} + 2>/dev/null") % (HOME, ROMS, HOME)
        fp = {}
        for line in self.sh(cmd).splitlines():
            p = line.split(" ", 2)
            if len(p) == 3 and p[0].isdigit():
                fp[p[2]] = (int(p[0]), int(p[1]))
        return fp

    def push(self, local, remote):
        r = subprocess.run([ADB, "-s", self.serial, "push", wsl_path(local), remote], capture_output=True, text=True)
        if r.returncode != 0:
            die("couldn't push %s: %s" % (local, (r.stdout + r.stderr).strip()[-300:]))

    def pull(self, remote, local):
        r = subprocess.run([ADB, "-s", self.serial, "pull", remote, wsl_path(local)], capture_output=True, text=True)
        return r.returncode == 0


def wsl_path(p):
    """adb.exe is Windows': a path it can open"""
    p = os.path.abspath(p)
    if ADB.endswith(".exe"):
        r = subprocess.run(["wslpath", "-w", p], capture_output=True, text=True)
        if r.returncode == 0:
            return r.stdout.strip()
    return p


def device_rom(duo, tag, form=None):
    listing = duo.sh("find %s -maxdepth 3 -type f 2>/dev/null" % ROMS).splitlines()
    if form:
        # (the game's disc in another form on the Duo, --form chd: the disc's own name with that ending, #195)
        for pat in games.GAMES[tag][1]:
            base = os.path.splitext(os.path.basename(pat))[0] + "." + form
            for f in listing:
                if fnmatch.fnmatch(os.path.basename(f), base):
                    return f
        return None
    for pat in games.GAMES[tag][1]:
        base = os.path.basename(pat)
        for f in listing:
            if fnmatch.fnmatch(os.path.basename(f), base):
                return f
    # (a disc kept as one file, #40, #195: the Duo's Symphony of the Night and its Dreamcast games are .chd; a state loads with any of them)
    for pat in games.GAMES[tag][1]:
        base, ext = os.path.splitext(os.path.basename(pat))
        if ext not in (".cue", ".gdi"):
            continue
        for f in listing:
            if any(fnmatch.fnmatch(os.path.basename(f), base + e) for e in (".chd", ".pbp")):
                return f
    return None


def window_of(stacked):
    """the app's stacked picture (the top screen, a band, the bottom one, each centred) as look's window picture"""
    top, bottom = look.TOP, look.BOTTOM
    win = Image.new("RGB", look.WIN)
    w = stacked.width
    win.paste(stacked.crop(((w - top[0]) // 2, 0, (w + top[0]) // 2, top[1])), ((look.WIN[0] - top[0]) // 2, 0))
    y = top[1] + BAND
    win.paste(stacked.crop(((w - bottom[0]) // 2, y, (w + bottom[0]) // 2, y + bottom[1])), ((look.WIN[0] - bottom[0]) // 2, top[1]))
    return win


def frame_report(log):
    """the run's frame lines from the log: (text lines, worst numbers)"""
    out = []
    rows = re.findall(r"frame (\d+): last 5 s: ([\d.]+) fps, (\d+) audio underrun\(s\), (\d+) slow frame\(s\).*?per frame: emulating ([\d.]+) ms, drawing ([\d.]+) ms", log)
    stalls = re.findall(r"frame (\d+): stall: (\d+) ms between frames", log)
    if rows:
        fps = [float(r[1]) for r in rows]
        emu = [float(r[4]) for r in rows]
        draw = [float(r[5]) for r in rows]
        out.append("frames (device): %d five-second windows; fps %.1f to %.1f (mean %.1f); emulating %.2f ms a frame (worst window %.2f); drawing %.2f ms (worst %.2f); %d audio underrun(s), %d slow frame(s)" % (
            len(rows), min(fps), max(fps), sum(fps) / len(fps), sum(emu) / len(emu), max(emu), sum(draw) / len(draw), max(draw),
            sum(int(r[2]) for r in rows), sum(int(r[3]) for r in rows)))
    else:
        out.append("frames (device): the run was shorter than one five-second window: no frame line")
    if stalls:
        out.append("stalls (device): %d over 100 ms, the longest %s ms (at frames %s)" % (len(stalls), max(int(s[1]) for s in stalls), ", ".join(s[0] for s in stalls[:8])))
    return out


MEMORY_EVERY = 60   # seconds between two readings of the app's memory


def memory_report(samples, out, title):
    """the run's memory readings, (seconds, PSS KB): memory.csv, memory.png
    (the curve) and the report's lines, tagged device"""
    if not samples:
        return ["memory (device): no reading (the run was too short, or the app wasn't running)"]
    with open(os.path.join(out, "memory.csv"), "w") as f:
        f.write("seconds,pss_kb\n" + "".join("%d,%d\n" % s for s in samples))
    mb = [k / 1024 for _, k in samples]
    lines = ["memory (device): PSS %.0f MB at the first reading, %.0f MB at the last, %.0f to %.0f MB, %d readings a minute apart; %s" % (
        mb[0], mb[-1], min(mb), max(mb), len(mb), memory_trend(samples))]
    memory_chart(samples, os.path.join(out, "memory.png"), title)
    lines.append("memory curve: " + os.path.join(out, "memory.png"))
    return lines


def memory_trend(samples):
    """the readings after the first 5 minutes (the game, its art and caches
    loaded) as a straight line's slope, MB an hour: one reading can be
    20 MB off the next as Android trims, the trend is what grows"""
    late = [(t / 3600, k / 1024) for t, k in samples if t >= 300]
    if len(late) < 5:
        return "too short for a trend (5 readings after the first 5 minutes)"
    n = len(late)
    mx, my = sum(x for x, _ in late) / n, sum(y for _, y in late) / n
    slope = sum((x - mx) * (y - my) for x, y in late) / sum((x - mx) ** 2 for x, _ in late)
    return "after the first 5 minutes the trend is %+.1f MB an hour (%d readings)" % (slope, n)


def memory_chart(samples, path, title):
    """the curve: PSS in MB by minute, one thin line on a light grid"""
    from PIL import ImageDraw, ImageFont
    W, H, L, R, T, B = 1200, 720, 120, 40, 140, 90
    img = Image.new("RGB", (W, H), "#ffffff")
    d = ImageDraw.Draw(img)
    try:
        font = ImageFont.truetype(os.path.join(games.REPO, "assets", "fonts", "Barlow-500-Medium.ttf"), 26)
        big = ImageFont.truetype(os.path.join(games.REPO, "assets", "fonts", "Barlow-700-Bold.ttf"), 34)
    except OSError:
        font = big = ImageFont.load_default()
    mins = [t / 60 for t, _ in samples]
    mb = [k / 1024 for _, k in samples]
    x1 = max(1.0, mins[-1])
    lo, hi = min(mb), max(mb)
    if hi - lo < 40:   # (at least 40 MB tall: a megabyte's wobble doesn't read as growth)
        lo, hi = (lo + hi) / 2 - 20, (lo + hi) / 2 + 20
    step = next(s for s in (1, 2, 5, 10, 20, 25, 50, 100, 200, 500) if (hi - lo) / s <= 6 or s == 500)
    y0, y1 = (int(lo // step) - 1) * step, (int(hi // step) + 2) * step
    y0 = max(0, y0)
    px = lambda m: L + (W - L - R) * m / x1
    py = lambda v: H - B - (H - T - B) * (v - y0) / (y1 - y0)
    v = y0
    while v <= y1 + 1e-9:
        d.line([(L, py(v)), (W - R, py(v))], fill="#e6e6e6", width=1)
        d.text((L - 12, py(v)), "%g" % v, fill="#555555", font=font, anchor="rm")
        v += step
    xstep = next(s for s in (1, 2, 5, 10, 15, 30, 60) if x1 / s <= 8 or s == 60)
    m = 0
    while m <= x1 + 1e-9:
        d.text((px(m), H - B + 14), "%d" % m, fill="#555555", font=font, anchor="mt")
        m += xstep
    d.line([(L, H - B), (W - R, H - B)], fill="#999999", width=2)
    d.line([(px(a), py(b)) for a, b in zip(mins, mb)], fill="#257de0", width=4, joint="curve")
    for a, b in zip(mins, mb):
        d.ellipse([px(a) - 5, py(b) - 5, px(a) + 5, py(b) + 5], fill="#257de0", outline="#ffffff", width=2)
    d.text((L, 30), title, fill="#222222", font=big)
    d.text((L, 72), "RetroDS's memory (dumpsys meminfo TOTAL PSS, MB) by minute of the run", fill="#555555", font=font)
    d.text(((L + W - R) / 2, H - 34), "minutes", fill="#555555", font=font, anchor="mm")
    img.save(path)


def soak_lines(tag, minutes):
    """the game's soak case's input (tests/regress: the same seeded script
    the suite runs), long enough for MINUTES at 60 frames a second"""
    import random
    import regress
    case = next((c for c in regress.load_cases() if c["game"] == tag and "soak" in c), None)
    if not case:
        die("no soak case for %s in tests/regress" % tag)
    case = dict(case, soak=dict(case["soak"], ticks=int(minutes * 60 * 60)))
    lines = regress.soak_script(case, random.Random(case["soak"].get("seed", 1)))
    # (its pad presses only: over half an hour the taps reach RetroDS's own
    # controls, the pause menu, a bug report, Close RetroDS, and the run ends
    # early; the second screen still follows the game)
    lines = [l for l in lines if "TAP:" not in l and "SWIPE:" not in l]
    return "\n".join(lines + ["+30 QUIT"])


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("game")
    ap.add_argument("state", nargs="?", default="fresh")
    ap.add_argument("script", nargs="?", default="")
    ap.add_argument("--out")
    ap.add_argument("--set", action="append", default=[], metavar="key=value")
    ap.add_argument("--cards")
    ap.add_argument("--env", action="append", default=[], metavar="RETRODS_NAME=value")
    ap.add_argument("--save")
    ap.add_argument("--device-save", action="store_true")
    ap.add_argument("--form", metavar="chd")
    ap.add_argument("--test-rom", metavar="NAME.sfc")
    ap.add_argument("--test-logo", action="store_true")
    ap.add_argument("--host", action="store_true")
    ap.add_argument("--timeout", type=int)
    ap.add_argument("--soak", type=float, metavar="MIN")
    ap.add_argument("--keep", action="store_true")
    ap.add_argument("--sgdb-art", action="store_true")
    ap.add_argument("--ra-offline", action="store_true")
    ap.add_argument("--ra-signed-out", action="store_true")
    a = ap.parse_args()
    tag = games.tag_of(a.game)
    if tag not in games.GAMES:
        die("GAME is one of: " + " ".join(games.GAMES))
    out = os.path.abspath(a.out or os.path.join(games.REPO, "build", "duo-run", "%s-%s" % (tag, a.state.replace(":", "-"))))
    os.makedirs(out, exist_ok=True)

    script = open(a.script).read() if os.path.exists(a.script) else a.script
    if a.soak:
        script = soak_lines(tag, a.soak)
    lines, shots, sheets = look.parse_script(script, tag, out)
    if not shots and not sheets:
        last = max([t for t, _ in lines] + [0])
        shots["look"] = os.path.join(out, "look.bmp")
        lines.append((max(120, last + 30), "SHOT:" + shots["look"]))
    if not any(w == "QUIT" for _, w in lines):
        lines.append((max(t for t, _ in lines) + 30, "QUIT"))
    lines.sort(key=lambda x: (x[0], x[1].startswith("SHOT"), x[1] == "QUIT"))
    # each picture's place on the Duo (the app writes a .png itself: both displays)
    remote = {}
    dev_lines = []
    for t, w in lines:
        if w.startswith("SHOT:"):
            name = os.path.splitext(os.path.basename(w[5:]))[0]
            remote[name] = "%s/out/%s.png" % (RUN, name)
            w = "SHOT:" + remote[name]
        elif w.startswith("LOAD:"):
            die("LOAD: isn't carried to the Duo yet: start from the state instead")
        dev_lines.append((t, w))
    if any(len(w) > 150 for _, w in dev_lines):
        die("a script line is too long for the app (150 characters)")

    duo = Duo()
    if duo.retrods_in_front():
        die("RetroDS is open on the Duo (the owner may be playing): not running", 2)
    if duo.running():
        duo.sh("am force-stop " + PKG)   # (a cached one in the background: it saved as it left)
    rom = "%s/in/%s" % (RUN, a.test_rom) if a.test_rom else device_rom(duo, tag, a.form)
    if not rom:
        die("no %s ROM%s under %s on the Duo" % (games.GAMES[tag][0], " as a .%s" % a.form if a.form else "", ROMS))
    base = os.path.splitext(os.path.basename(rom))[0]

    if duo.battery() < 15:
        die("the Duo's battery is under 15%: not running")
    was_asleep = duo.asleep()
    if was_asleep and not duo.wake():
        die("the Duo is asleep and didn't wake (locked?)")
    vol = duo.volume()
    screen_off = duo.screen_timeout()
    before = duo.fingerprint()
    report = ["duo-run %s %s on %s, %s" % (tag, a.state, duo.serial, time.strftime("%Y-%m-%d %H:%M:%S"))]
    ok = True
    try:
        if vol:
            duo.set_volume(0)
        duo.sh("rm -rf '%s' && mkdir -p '%s/states' '%s/saves' '%s/out' '%s/in'" % (RUN, RUN, RUN, RUN, RUN), check=True)
        spath = os.path.join(out, "script.txt")
        with open(spath, "w") as f:
            f.write("".join("%d %s\n" % (t, w) for t, w in dev_lines))
        duo.push(spath, RUN + "/script.txt")
        if a.test_rom:
            duo.push(test_rom.write(os.path.join(out, "test-rom.sfc")), rom)
            if a.test_logo:
                duo.sh("mkdir -p '%s/logos'" % RUN, check=True)
                duo.push(test_rom.logo(os.path.join(out, "test-logo.png")), "%s/logos/%s.png" % (RUN, test_rom.code()))
        args = ["--state-dir=%s/states" % RUN, "--save_dir=%s/saves" % RUN, "--asset_dir=" + RUN, "--input-script=%s/script.txt" % RUN,
                "--quick_bar_hint=0", "--auto_load=0", "--audio_auto=0",   # (a picture's stall dries the sound queue: its notice kept out of the next pictures)
                "--update_check=0"]   # (the game list's update notice would take the script's presses: a test build was offered its own release, and a script started the download)
        if a.test_rom:
            args.append("--patch_dir=%s/patches" % RUN)   # (the app makes a patches folder for each game it starts: not among the owner's)
        if a.sgdb_art:
            duo.sh("mkdir -p '%s/states/steamgriddb' && cd '%s/states/steamgriddb' && for d in *; do [ -d \"$d\" ] || continue; "
                   "mkdir -p '%s/states/steamgriddb/'\"$d\"; for f in art.cfg look.cfg hero.png hero.jpg hero.webp logo.png logo.webp; do "
                   "[ -f \"$d/$f\" ] && cp \"$d/$f\" '%s/states/steamgriddb/'\"$d/$f\"; done; done; true" % (RUN, HOME, RUN, RUN), check=True)
            # (the art as RetroDS keeps it since 2.1, #271; the line above is for a Duo whose own
            # hasn't been moved yet: the app moves the run's copy. The picker's thumbnails aren't needed)
            duo.sh("[ -d '%s/art' ] && cp -r '%s/art' '%s/art' && rm -rf '%s'/art/*/*/thumbs; true" % (HOME, HOME, RUN, RUN), check=True)
            args += ["--steamgriddb=1", "--steamgriddb_key=offlinetestkey1"]
        # (run_ahead: none unless the run says so, as look's and the suite's runs: the Duo's pictures
        # and frame times stay the real frame's, to hold against the PC's and against earlier runs)
        if not any(s.split("=", 1)[0] == "run_ahead" for s in a.set):
            args.append("--run_ahead=0")
        # (open_on: a run starts in the game list, as look's; the console menu's own say open_on=consoles, #269)
        if not any(s.split("=", 1)[0] == "open_on" for s in a.set):
            args.append("--open_on=games")
        for s in a.set:
            if s == "run_ahead=default":
                continue   # (the app's own default: 2 frames on the Duo, #188)
            args.append("--" + s)
        if a.state.startswith("device:"):
            st = "%s/states/%s.%s.state" % (HOME, base, a.state[7:])
            if st not in before:
                die("no %s on the Duo" % st)
            args.append("--load-state=" + st)
        elif a.state not in ("fresh", "list"):
            st = games.state(tag, a.state)
            if not st:
                die("no state %s in %s" % (a.state, games.game_data(tag)))
            duo.push(st, RUN + "/in/start.state")
            args.append("--load-state=%s/in/start.state" % RUN)
        if a.save:
            src = a.save if os.path.exists(a.save) else os.path.join(games.game_data(tag), a.save)
            duo.push(src, "%s/saves/%s.srm" % (RUN, base))
        elif a.device_save:
            duo.sh("cp '%s/%s.srm' '%s/saves/%s.srm'" % (os.path.dirname(rom), base, RUN, base))
        if a.state != "list":   # ("list": no game started, the app at its game list)
            args.append(rom)
        if a.ra_offline or a.ra_signed_out:
            # (RetroAchievements offline: games.ra_offline_env's set and
            # badges, pushed; the variables as .testrun lines, main.c)
            ra = games.ra_offline_env(signed_out=a.ra_signed_out)
            if not ra:
                die("no RetroAchievements test data (%s/retroachievements)" % games.data_dir())
            duo.push(ra["RETRODS_RA_OFFLINE"], RUN + "/in/ra-set.json")
            duo.push(ra["RETRODS_RA_BADGES"], RUN + "/in/")   # (the folder: in/badges)
            ra["RETRODS_RA_OFFLINE"] = RUN + "/in/ra-set.json"
            ra["RETRODS_RA_BADGES"] = RUN + "/in/badges"
            args += ["%s=%s" % kv for kv in ra.items()]
        if a.cards:
            duo.push(os.path.join(a.cards, "."), RUN + "/in/cards")
        for kv in a.env:
            kv = kv.replace("{cards}", RUN + "/in/cards")
            if not kv.startswith("RETRODS_") or "=" not in kv or " " in kv:
                die("--env %s: RETRODS_NAME=value, no spaces" % kv)
            args.append(kv)
        tr = os.path.join(out, "testrun.txt")
        with open(tr, "w") as f:
            f.write("\n".join(args) + "\n")
        duo.push(tr, HOME + "/.testrun")

        last = max(t for t, _ in dev_lines)
        timeout = a.timeout or int(last / 50) + 90
        if screen_off and timeout * 1000 > screen_off:
            # (a run longer than the screen's timeout: the script's input is
            # the app's own, not a touch, and the Duo put the screen off 5
            # minutes into a soak, the app in the background. Put back at the end)
            duo.set_screen_timeout((timeout + 600) * 1000)
        t0 = time.time()
        duo.sh("am start -n %s/.LauncherActivity" % PKG)
        started = ended = False
        samples, sampled = [], None   # (the app's memory every minute: memory_report)
        while time.time() - t0 < timeout:
            time.sleep(2)
            if not started:
                started = duo.sh("ls '%s/.testrun' 2>/dev/null" % HOME).strip() == ""
                if started:
                    sampled = time.time()
                continue
            if time.time() - sampled >= MEMORY_EVERY:
                sampled += MEMORY_EVERY
                k = duo.pss_kb()
                if k:
                    samples.append((int(sampled - t0), k))
            # (a run at the game list goes on after a game it started closes, #170: a game's page
            # shows what the game left; it ends with the script's QUIT, which closes RetroDS)
            log = "" if a.state == "list" else duo.sh("grep -c 'leaving game' '%s/retrods.log'" % HOME).strip()
            if log not in ("", "0") or not duo.running():
                ended = True
                break
        secs = time.time() - t0
        time.sleep(1.5)   # (the state it saves as it leaves, into the run's folder)
        duo.sh("am force-stop " + PKG)
        duo.sh("rm -f '%s/.testrun'" % HOME)
        if not started:
            ok = False
            report.append("FAILED: RetroDS didn't take the run (does this build know .testrun? install the branch's)")
        elif not ended:
            ok = False
            report.append("FAILED: the script didn't end in %d s (stopped)" % timeout)
        else:
            report.append("ran %.0f s on the Duo (device)" % secs)

        duo.pull(HOME + "/retrods.log", os.path.join(out, "retrods.log"))
        log = open(os.path.join(out, "retrods.log"), errors="replace").read() if os.path.exists(os.path.join(out, "retrods.log")) else ""
        if "test run:" not in log:
            ok = False
            report.append("FAILED: the log has no test run line")
        windows = {}
        for name, r in remote.items():
            raw = os.path.join(out, name + ".raw.png")
            if os.path.exists(raw):
                os.remove(raw)
            if duo.pull(r, raw) and os.path.exists(raw):
                windows[name] = window_of(Image.open(raw).convert("RGB"))
            else:
                ok = False
                report.append("FAILED: no picture %s" % name)
        for name, bmp in shots.items():
            if name in windows:
                look.held(windows[name], 0.5).save(os.path.join(out, name + ".png"))
                report.append("picture: " + os.path.join(out, name + ".png"))
        for name, frames in sheets.items():
            got = [(k, windows[os.path.splitext(os.path.basename(b))[0]]) for k, b in frames if os.path.splitext(os.path.basename(b))[0] in windows]
            if got:
                look.sheet(got).save(os.path.join(out, name + ".png"))
                report.append("sheet: " + os.path.join(out, name + ".png"))
                for k, b in frames:
                    raw = os.path.join(out, os.path.splitext(os.path.basename(b))[0] + ".raw.png")
                    if os.path.exists(raw):
                        os.remove(raw)
        for l in re.findall(r"^script: .*$", log, re.M):
            if "shot " not in l:
                report.append(l)
        if "NOT MET" in log:
            ok = False
        # a script's REPORT: the run's own bug reports (in the run's folder), for tools/replay.py
        for z in duo.sh("ls -1 '%s/bug-reports' 2>/dev/null" % RUN).split("\n"):
            z = z.strip()
            if z.endswith(".zip") and duo.pull("%s/bug-reports/%s" % (RUN, z), os.path.join(out, z)):
                report.append("bug report: %s (tools/replay.py plays it back here)" % os.path.join(out, z))
        report += frame_report(log)
        went, left = log.find("going to the background"), log.find("leaving game")
        if went >= 0 and (left < 0 or went < left):
            # (the game paused before its script ended: what the run measured after is a paused app's)
            at = re.findall(r"^frame (\d+):", log[:went], re.M)
            ok = False
            report.append("FAILED: RetroDS went to the background during the run%s (the screen off?)" % (" after frame %s" % at[-1] if at else ""))
        report += memory_report(samples, out, "%s, %s, %s" % (games.GAMES[tag][0], a.state if not a.soak else "soak %g min from %s" % (a.soak, a.state), time.strftime("%b %d, %Y")))
        if a.host and windows:
            h = look.run(tag, a.state if not a.state.startswith("device:") else "fresh", script, out=os.path.join(out, "host"), settings=dict(s.split("=", 1) for s in a.set), save=a.save, disc=games.form(tag, a.form) if a.form else None, test_rom=a.test_rom, test_logo="own" if a.test_logo else None,
                         env_extra=dict(kv.split("=", 1) for kv in a.env))  # (the PC's run with the run's variables too)
            for name in shots:
                if name in windows and name in h["windows"]:
                    d, p = look.held(windows[name], 0.5), look.held(h["windows"][name], 0.5)
                    both = Image.new("RGB", (d.width + p.width + 8, d.height), (90, 90, 96))
                    both.paste(d, (0, 0))
                    both.paste(p, (d.width + 8, 0))
                    both.save(os.path.join(out, name + ".vs-host.png"))
                    report.append("device | host: " + os.path.join(out, name + ".vs-host.png"))
        if not a.keep:
            duo.sh("rm -rf '%s'" % RUN)
    finally:
        if vol:
            duo.set_volume(vol)
        if screen_off and duo.screen_timeout() != screen_off:
            duo.set_screen_timeout(screen_off)
        duo.sh("rm -f '%s/.testrun'" % HOME)
        after = duo.fingerprint()
        changed = sorted(p for p in set(before) | set(after) if before.get(p) != after.get(p) and "/test-run/" not in p)
        if changed:
            ok = False
            report.append("THE OWNER'S FILES CHANGED DURING THE RUN (restore from ../test-data/duo-backups if needed):")
            report += ["  %s: %s -> %s" % (p, before.get(p), after.get(p)) for p in changed]
        else:
            report.append("the owner's files: %d checked, none changed; media volume back at %s, screen timeout at %s s" % (
                len(before), duo.volume(), duo.screen_timeout() // 1000 if duo.screen_timeout() else "?"))
        if vol is not None and duo.volume() != vol:
            ok = False
            report.append("THE MEDIA VOLUME ISN'T BACK: %s, it was %s" % (duo.volume(), vol))
        if duo.running():
            duo.sh("am force-stop " + PKG)
        report.append("RetroDS is closed on the Duo" if not duo.running() else "RetroDS is STILL RUNNING on the Duo")
        if was_asleep:
            duo.sleep()
            report.append("the Duo was asleep: woken for the run, asleep again")
        with open(os.path.join(out, "report.txt"), "w") as f:
            f.write("\n".join(report) + "\n")
        print("\n".join(report))
    return 0 if ok else 1


if __name__ == "__main__":
    sys.exit(main())
