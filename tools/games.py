#!/usr/bin/env python3
"""The games RetroDS has a second screen for, as the test tools know them:
a short tag, the ROM or disc as the owner keeps it, its test data folder,
its rules page and the rules' prefix. One table for look.py, regress.py,
replay.py and the Duo scripts.

ROMs and discs are looked for in $RETRODS_ROMS (folders, ':' between),
then beside the repo, then in the home folder; never anywhere else. Test
states and saves: $RETRODS_DATA, else ../test-data beside the repo.

    tools/games.py            the table, and what was found
    tools/games.py sm         one game's ROM path (for shell scripts)
"""
import glob
import os
import sys

REPO = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
BESIDE = os.path.dirname(REPO)

# tag: (name, rom globs, test-data folder, docs/games page, rule prefix, system, check_games.py's option)
GAMES = {
    "sm": ("Super Metroid", ["Super Metroid*.smc", "Super Metroid*.sfc"], "super-metroid", "super-metroid.md", "SM", "snes", "--sm"),
    "alttp": ("A Link to the Past", ["Legend of Zelda*Link to the Past*(USA)*.sfc"], "a-link-to-the-past", "a-link-to-the-past.md", "ALTTP", "snes", "--alttp"),
    "smw": ("Super Mario World", ["Super Mario World (USA).sfc"], "super-mario-world", "super-mario-world.md", "SMW", "snes", "--smw"),
    "dkc": ("Donkey Kong Country", ["Donkey Kong Country (USA).sfc"], "donkey-kong-country", "donkey-kong-country.md", "DKC", "snes", "--dkc"),
    "dkc2": ("Donkey Kong Country 2", ["Donkey Kong Country 2*(USA) (En,Fr).sfc"], "donkey-kong-country-2", "donkey-kong-country-2.md", "DKC2", "snes", "--dkc2"),
    "dkc3": ("Donkey Kong Country 3", ["Donkey Kong Country 3*(USA) (En,Fr).sfc"], "donkey-kong-country-3", "donkey-kong-country-3.md", "DKC3", "snes", "--dkc3"),
    "mmx": ("Mega Man X", ["Mega Man X (USA).sfc", "Mega Man X (USA) (Rev 1).sfc"], "mega-man-x", "mega-man-x.md", "MMX", "snes", "--mmx"),
    "yi": ("Yoshi's Island", ["Super Mario World 2*Yoshi*(USA).sfc"], "yoshis-island", "yoshis-island.md", "YI", "snes", "--yi"),
    "ff6": ("Final Fantasy VI", ["Final Fantasy III (USA).sfc", "Final Fantasy III (USA) (Rev 1).sfc"], "final-fantasy-vi", "final-fantasy-vi.md", "FF6", "snes", "--ff6"),
    "sotn": ("Symphony of the Night", ["Castlevania - Symphony of the Night (USA)/*.cue", "Castlevania - Symphony of the Night (USA).cue"],
             "symphony-of-the-night", "symphony-of-the-night.md", "SOTN", "psx", "--sotn"),
    "cv": ("Resident Evil Code: Veronica", ["dreamcast gdi/Resident Evil - Code Veronica*/Resident Evil - Code Veronica*Disc 1*.gdi"],
           "dreamcast/code-veronica", "code-veronica.md", "CV", "dreamcast", "--cv"),
    "drill": ("Mr. Driller", ["dreamcast gdi/Mr Driller*/Mr Driller*.gdi"], "dreamcast/mr-driller", "mr-driller.md", "DRILL", "dreamcast", "--drill"),
    "ccr": ("ChuChu Rocket!", ["dreamcast gdi/ChuChu Rocket!*/ChuChu Rocket!*.gdi"],
            "dreamcast/chuchu-rocket", "chuchu-rocket.md", "CCR", "dreamcast", "--ccr"),
    # (every other Dreamcast game has the same second screen, its VMU: Code: Veronica is the one tested, before it's played)
    "dc": ("Dreamcast", ["dreamcast gdi/Resident Evil - Code Veronica*/Resident Evil - Code Veronica*Disc 1*.gdi"],
           "dreamcast", "dreamcast.md", "DC", "dreamcast", "--dc"),
}


def rom_dirs():
    dirs = [d for d in os.environ.get("RETRODS_ROMS", "").split(":") if d]
    return dirs + [BESIDE, os.path.expanduser("~")]


LSAN_SUPPRESSIONS = os.path.join(REPO, "tests", "lsan.supp")


def sanitizer_env():
    """the sanitizers' options for a run of the app or the harness built
    with them (make app-asan, tools-asan): leaks reported at exit (#166),
    but those tests/lsan.supp says aren't RetroDS's (SDL, the cores);
    undefined behaviour with its stack"""
    lsan = "print_suppressions=0"
    if os.path.exists(LSAN_SUPPRESSIONS) and not os.environ.get("RETRODS_LSAN_ALL"):
        lsan += ":suppressions=" + LSAN_SUPPRESSIONS
    # (RETRODS_ASAN_OPTIONS: more for one run, e.g. fast_unwind_on_malloc=0
    # for a leak's whole stack; RETRODS_LSAN_ALL=1: every leak, none suppressed)
    # (redzone=256: GCC 11's leak check takes a thread's variables that start 16
    # bytes into a page for an old glibc's, reads its own header as an address
    # and dies, "Tracer caught signal 11", a run in three on an idle PC (dc-soak,
    # Dec 31, 2026). With blocks this far apart none starts there.)
    asan = "detect_leaks=1:redzone=256:external_symbolizer_path=/usr/bin/addr2line"
    env = {"LSAN_OPTIONS": lsan, "UBSAN_OPTIONS": "print_stacktrace=1"}
    keep = os.path.join(REPO, "build", "host", "lsan-keep.so")
    if os.path.exists(keep):
        # (tools/lsan_keep.c: the cores and the GPU driver still loaded at
        # exit, so their leaks are named and tests/lsan.supp can match them;
        # preloaded ahead of the sanitizers' runtime, which it doesn't replace)
        env["LD_PRELOAD"] = keep
        asan += ":verify_asan_link_order=0"
    if os.environ.get("RETRODS_ASAN_OPTIONS"):
        asan += ":" + os.environ["RETRODS_ASAN_OPTIONS"]
    env["ASAN_OPTIONS"] = asan
    return env


def data_dir():
    return os.environ.get("RETRODS_DATA") or os.path.join(BESIDE, "test-data")


def rom(tag):
    """the game's ROM or .cue, or None when the owner hasn't one here"""
    for d in rom_dirs():
        for pat in GAMES[tag][1]:
            found = sorted(glob.glob(os.path.join(glob.escape(d), pat)))
            if found:
                return found[0]
    return None


def form(tag, ext="chd"):
    """the game's disc in another form: its .chd, in the game's test data
    (formats/, the disc's own name), made from the owner's disc the first
    time (chdman reads the disc where it is and writes only there, #40,
    #195). None without the disc, or without chdman to make it"""
    import shutil
    import subprocess
    disc = rom(tag)
    if not disc or ext != "chd":
        return None
    out = os.path.join(game_data(tag), "formats", os.path.splitext(os.path.basename(disc))[0] + ".chd")
    if not os.path.exists(out) and shutil.which("chdman"):
        os.makedirs(os.path.dirname(out), exist_ok=True)
        tmp = out + ".making-%d" % os.getpid()
        made = subprocess.run(["chdman", "createcd", "-i", disc, "-o", tmp], capture_output=True)
        if made.returncode == 0 and not os.path.exists(out):
            os.replace(tmp, out)
        elif os.path.exists(tmp):
            os.remove(tmp)
    return out if os.path.exists(out) else None


def game_data(tag):
    return os.path.join(data_dir(), GAMES[tag][2])


def tag_of(path_or_tag):
    """a tag as given, or the tag whose ROM this path is (None: not a known game)"""
    if path_or_tag in GAMES:
        return path_or_tag
    base = os.path.basename(path_or_tag)
    import fnmatch
    for tag, g in GAMES.items():
        if any(fnmatch.fnmatch(base, os.path.basename(p)) for p in g[1]):
            return tag
    return None


def state(tag, name):
    """a test state by name ("crateria-ship", with or without .state), or a path as it is"""
    if os.path.exists(name):
        return os.path.abspath(name)
    for cand in (name, name + ".state"):
        p = os.path.join(game_data(tag), cand)
        if os.path.exists(p):
            return p
    return None


# RetroAchievements offline for the tests (#84): Super Metroid's real set
# (its base set and the Bonus subset) and its badges, served by the app itself
# (ra.c's RETRODS_RA_OFFLINE: nothing is sent anywhere), with these unlocked
RA_UNLOCKED = "1824,1823,654,1827,1825,1852,647,344,343,1822,4620"


def ra_offline_env(unlocked=RA_UNLOCKED, signed_out=False, hold=True):
    """the environment for the app's offline RetroAchievements, or {} without the test data"""
    d = os.path.join(data_dir(), "retroachievements")
    st, badges = os.path.join(d, "sm-2026-12-03.json"), os.path.join(d, "badges")
    if not os.path.exists(st):
        return {}
    env = {"RETRODS_RA_OFFLINE": st, "RETRODS_RA_BADGES": badges, "RETRODS_RA_UNLOCKED": unlocked}
    if hold:
        env["RETRODS_RA_HOLD"] = "1"
    if signed_out:
        env["RETRODS_RA_SIGNED_OUT"] = "1"
    return env


def bios_dir():
    """the folder holding the PlayStation's scph5501.bin (the owner's, beside the repo)"""
    for d in rom_dirs():
        if os.path.exists(os.path.join(d, "scph5501.bin")):
            return d
    return None


if __name__ == "__main__":
    if len(sys.argv) > 1:
        r = rom(sys.argv[1]) if sys.argv[1] in GAMES else None
        if not r:
            sys.exit("no ROM for %s" % sys.argv[1])
        print(r)
    else:
        for tag, g in GAMES.items():
            print("%-6s %-22s %-6s %s" % (tag, g[0], g[4], rom(tag) or "(no ROM here)"))
