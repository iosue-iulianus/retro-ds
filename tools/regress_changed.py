"""Which games a change touches, for tools/regress.py --changed.

A change is the difference between BASE (a commit) and the working tree,
untracked files included. Each changed file is one of:

- a game's own: its second screen's sources (src/smmap.c, game_sm.c ...),
  its rules page (docs/games/<game>.md), its cases (tests/regress/<game>.json),
  its approved pictures' hashes (tests/golden/<game>.json) and its own
  tools: that game (and for src/game_<x>.c, which holds its module's row
  with its line on Help's list, the case that pictures the list: HELP_CASES);
- something that can't change what the tests run (the wiki, the README, the
  changelog, other docs, Android-only code, the release scripts): nothing;
- the pause menu (MENU: src/pause_menu.c, #103): the cases that may open
  it, each game's fresh boot and its soak, short (menu_cases); it's drawn and
  driven between frames, apart from the loop (it's on UI too, so the
  theme check runs);
- a test tool no game runs (TOOLS: the update mock, the stand-in Xbox
  disc, the RetroAchievements mock): the cases that use it (#147);
- shared (SHARED: the app's own code every game runs, the Makefile, the
  suite's own tools): every game;
- a file on no list (#147): under src/ every game, as it's compiled into
  the app; a new tool under tools/ nothing, until it's given its cases
  (TOOLS). tools/suite_check.py warns about either, and doesn't fail.

select() returns (tags; the reasons; whether shared code changed, so every
game runs; the base). A tag is a game's, "menu" (menu_cases()), or a case
id or glob (a test tool's cases): what the change names. When every game
runs, the tags still say whose heavy cases run too (#147: a case marked
"heavy" runs in the heavy run, and in a branch's check only when the
change names it).
RetroDS's replacement for GBA DS's gcov map (regress_deps.py, in git
history): six games don't need one.
"""
import fnmatch
import glob
import json
import os
import re
import subprocess

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))

OWN = {
    "sm": ["src/smmap.[ch]", "src/game_sm.c", "docs/games/super-metroid.md", "tests/regress/sm.json", "tools/sm_map.py", "tools/checks_sm.py", "tools/harness_sm.c"],
    "alttp": ["src/alttp*.[ch]", "src/game_alttp.c", "docs/games/a-link-to-the-past.md", "tests/regress/alttp.json", "tools/alttp_*.py", "tools/checks_alttp.py", "tools/harness_alttp.c"],
    "smw": ["src/smw.[ch]", "src/game_smw.c", "docs/games/super-mario-world.md", "tests/regress/smw.json", "tools/smw_*.py", "tools/checks_smw.py", "tools/harness_smw.c"],
    "yi": ["src/yi.[ch]", "src/game_yi.c", "docs/games/yoshis-island.md", "tests/regress/yi.json", "tools/yi_*.py", "tools/checks_yi.py", "tools/harness_yi.c"],
    "ff6": ["src/ff6.[ch]", "src/game_ff6.c", "docs/games/final-fantasy-vi.md", "docs/games/ff6-*.md", "tests/regress/ff6.json", "tools/ff6_*.py", "tools/checks_ff6.py", "tools/harness_ff6.c"],
    "sotn": ["src/sotn.[ch]", "src/game_sotn.c", "src/disc.[ch]", "docs/games/symphony-of-the-night.md", "tests/regress/sotn.json", "tools/checks_sotn.py", "tools/harness_sotn.c"],
    "dc": ["src/game_dc.c", "src/emu_gl.[ch]", "src/retrodc_launch*.[ch]", "docs/games/dreamcast.md", "tests/regress/dc.json"],
}
# (RetroAchievements' cases are in smw's file's neighbour: its own sources pick smw's run, which has them)
OWN["smw"] += ["src/ra.c", "src/ra_game.[ch]", "tools/ra/*", "tools/checks_ra.py", "tools/harness_ra.c", "tests/regress/retroachievements.json"]
# (each game's approved pictures' hashes, #147: re-approving one runs that game.
# The app's own cases are filed under Super Mario World, their hashes with them)
for _tag in list(OWN):
    OWN[_tag].append("tests/golden/%s.json" % _tag)
OWN["smw"] += ["tests/golden/retroachievements.json", "tests/golden/app.json", "tools/checks_app.py"]

# test tools no game runs (#147): a change to one runs the cases that use
# it (ids or globs), not every game (a docs-and-tool change once ran all of
# them for 41 minutes). tools/suite_check.py fails when a pattern here
# matches no case.
TOOLS = {
    "tools/update_mock.py": ["app-update-*"],                    # check_games.py's updver
    "tools/xbox_disc.py": ["app-setup-xbox", "app-retrodx-*"],   # look.py's {xbox} folder
    "tools/ra_mock.py": ["ff6-ra-version"],                      # check_games.py's raversion (the theme check too: UI)
}

# what can't change what the suite runs
NO_EFFECT = ["wiki/*", "README.md", "CHANGELOG.md", "CLAUDE.md", "VERSION", "LICENSE", "android/*", "src/android.[ch]", "docs/*", "assets/brand/*",
             ".github/*", "scripts/build-android.sh", "scripts/build-local.sh", "scripts/install-duo.sh", "scripts/duo-*.sh",
             "tools/regress_changed.py", "tools/social_clip.py", "tools/i18n.py", "tools/make_*.py", "tools/embed_*.py", "tools/hooks/*",
             # (tools the suite doesn't run: by hand, for research or for the owner's mockups)
             "tools/explore_bits.py", "tools/sharkport.py", "tools/ramdiff.py", "tools/logo_transparent.py", "tools/mockups.py",
             "tools/suite_check.py",
             # (the VMU Pro's apps, built with its own SDK: tools/vmupro-link/build.sh; their shared sync code is SHARED, make test-vmu runs it)
             "tools/vmupro-link/*"]

# A game's second screen in a play session (src/game_<x>.c) ends with its
# module's row (src/modules.h, #14), which has its line on Help's Supported
# Games list: a change to one also runs the case that pictures the list
# (the list was src/library.c's, shared: every game ran)
HELP_ROWS = ["src/game_*.c"]
HELP_CASES = ["app-hints-follow-settings"]

# the pause menu (#103): drawn and driven between frames, apart from the
# loop (src/game.c and pause_menu.h, SHARED). A change to it alone runs
# menu_cases() with short soaks, and the theme check (it's on UI too): every
# game's cases took as long with short soaks as with whole ones, the
# number of cases is the time (the owner, Dec 13, 2026: the menu's cases)
MENU = ["src/pause_menu.c"]


def menu_cases():
    """the case ids a change to the pause menu runs: every case whose script
    may open it, and each game's fresh boot and soak, so each game runs with
    the changed menu. The menu opens on HOME (BACK on Android is HOME by
    then), a tap no second screen or quick bar takes, SELECT + START with
    menu_combo, and coming back to the foreground; the script alone can't
    tell which taps open it, so every case that touches the screens counts
    (more than need be, still far fewer than every case). Later: a "menu
    opened" log line, so each run records which cases open it, as their
    times are recorded."""
    out = []
    for path in sorted(glob.glob(os.path.join(ROOT, "tests", "regress", "*.json"))):
        for c in json.load(open(path))["cases"]:
            script = c.get("script", [])
            script = " ".join(script) if isinstance(script, list) else str(script)
            opens = (re.search(r"\bHOME\b", script) or re.search(r"\b(TAP|SWIPE|PINCH|PTR):", script) or
                     (re.search(r"\bSELECT\b", script) and re.search(r"\bSTART\b", script)) or
                     "menu_combo" in json.dumps(c) or re.search(r"\b(BACKGROUND|FOREGROUND)\b", script))
            if opens or c["id"].endswith(("-fresh-boot", "-soak")) or "soak" in c:
                out.append(c["id"])
    return out

# the folders whose every file must be on a list (tools/suite_check.py);
# anything else outside them (scripts/, tests/, third_party/...) not named
# above is shared
CHECKED = ("src/", "tools/")

# shared: what every game runs (the app's own code, the core's loader, the
# game list and menus), the build, and the suite's own tools. A change to
# one runs every game. Named one by one (#99): a new file goes on a game's
# OWN list, here or on NO_EFFECT, or tools/suite_check.py fails.
SHARED = ["Makefile",
          # the app
          "src/bezel.[ch]", "src/bezel_logo.c", "src/brand.h", "src/brand_data.c", "src/cheats.[ch]", "src/clip.[ch]", "src/clocks.[ch]",
          "src/cocoon.[ch]", "src/config.[ch]", "src/dumps_data.h", "src/emu.[ch]", "src/esde.[ch]", "src/folderpick.[ch]", "src/page.[ch]", "src/gamepage.[ch]", "src/gamesettings.[ch]", "src/font.[ch]",
          "src/fonts_data.[ch]", "src/game.[ch]", "src/pause_menu.h", "src/game_screens.h", "src/audiorate.[ch]", "src/haptics.[ch]", "src/hotkeys.[ch]", "src/http.[ch]", "src/i18n.[ch]", "src/i18n_data.[ch]",
          "src/icons.h", "src/icons_data.c", "src/image.c", "src/library.[ch]", "src/libretro.h", "src/logo.[ch]", "src/main.c",
          "src/menus.h", "src/menus_data.c", "src/menus_ra_data.c", "src/sound.[ch]", "src/sound_*.c", "assets/sounds/*", "tools/embed_sounds.py",
          "src/mapcap.[ch]", "src/mapper.[ch]", "src/modules.[ch]", "src/patch.[ch]", "src/paths.[ch]", "src/profiles.[ch]", "src/ra.h", "src/secret.[ch]", "src/sgdb.[ch]",
          "src/sgdb_ui.c", "src/sha256.[ch]", "src/json.[ch]", "src/retrodx.[ch]", "src/stb_image.h", "src/stb_image_write.h", "src/stb_truetype.h", "src/system.[ch]",
          "src/textfont.[ch]", "src/ui.[ch]", "src/update.[ch]", "src/version.[ch]", "src/vmucard.[ch]", "src/vmupro.[ch]", "src/vmusync.[ch]", "src/vmusync_page.[ch]", "src/wipe.[ch]", "src/retrodx_launch*.[ch]", "src/writes.h",
          # the harness, the test programs and the suite's tools
          "tools/retrods-harness.c", "tools/harness.h", "tools/png.c", "tools/test_esde.c", "tools/test_i18n.c", "tools/test_audiorate.c", "tools/test_version.c", "tools/test_vmu.c", "tools/vmupro-link/main/sync_proto.[ch]", "tools/androidtest/*",
          "tools/check_games.py", "tools/check_lib.py", "tools/duo_run.py", "tools/games.py", "tools/look.py", "tools/regress.py", "tools/replay.py",
          "tools/sheet.py", "tools/theme_check.py", "tools/lsan_keep.c", "tests/lsan.supp"]


# what the theme check (tools/theme_check.py) draws or runs: every UI page
# RetroDS draws (the game list, settings, the pause menu, RetroAchievements'
# notices and list, the cards) with their colours, fonts, icons and text,
# and the check itself. A pull request runs the theme check only when one of
# these changed (scripts/pr-check.sh, #96); --full and a release always.
UI = ["src/ui.[ch]", "src/library.c", "src/modules.[ch]", "src/game.c", "src/pause_menu.[ch]", "src/game_screens.h", "src/game_smw.c", "src/config.[ch]", "src/ra.[ch]",
      "src/sgdb_ui.c", "src/retrodx.c", "src/folderpick.c", "src/page.[ch]", "src/gamepage.[ch]", "src/gamesettings.c", "src/mapper.c", "src/hotkeys.c", "src/update.c", "src/main.c", "src/wipe.[ch]", "src/retrodx_launch*.[ch]",
      "src/font.[ch]", "src/textfont.[ch]", "src/fonts_data.[ch]", "src/icons.h", "src/icons_data.c", "src/brand.h", "src/brand_data.c",
      "src/menus.h", "src/menus_data.c", "src/menus_ra_data.c", "assets/menus/*", "tools/embed_menus.py",
      "src/i18n.[ch]", "src/i18n_data.[ch]", "assets/fonts/*", "assets/icons/*", "assets/i18n/*",
      "Makefile", "tools/theme_check.py", "tools/look.py", "tools/ra_mock.py", "tests/theme-known.json"]


def ui_changes(base=None):
    """the changed files the theme check draws (UI), since base: (files, base)"""
    base = base or default_base()
    return [f for f in changed_files(base) if match(f, UI)], base


# what the desktop Android build (tools/androidtest/build.sh) compiles as
# Android's: android.c's header, its stand-ins, the Java side, the Makefile
# (the build takes its link command from make), and every source with
# Android-only code in it (an #ifdef __ANDROID__, found by android_sources:
# library.c's Android rows, clip.c...). A pull request builds it only when
# one of these changed (scripts/pr-check.sh, #82); --full and a release
# always.
ANDROID = ["src/android.[ch]", "tools/androidtest/*", "android/*", "Makefile"]


def android_sources(base):
    """the sources with __ANDROID__ in them, in the working tree or at base
    (so a file whose Android code the branch took out counts too)"""
    found = set()
    src = os.path.join(ROOT, "src")
    for name in os.listdir(src):
        try:
            if "__ANDROID__" in open(os.path.join(src, name), errors="replace").read():
                found.add("src/" + name)
        except (IsADirectoryError, OSError):
            continue
    try:
        found |= set(git("grep", "-l", "__ANDROID__", base, "--", "src").replace(base + ":", "").split())
    except subprocess.CalledProcessError:
        pass  # (none at base: git grep exits 1)
    return found


def android_changes(base=None):
    """the changed files the desktop Android build compiles as Android's, since base: (files, base)"""
    base = base or default_base()
    marked = android_sources(base)
    return [f for f in changed_files(base) if match(f, ANDROID) or f in marked], base


def git(*args):
    return subprocess.run(["git", "-C", ROOT] + list(args), capture_output=True, text=True, check=True).stdout


def default_base():
    """where this branch left origin/retrods (HEAD itself on retrods: only uncommitted changes)"""
    for ref in ("origin/retrods", "retrods"):
        try:
            return git("merge-base", "HEAD", ref).strip()
        except subprocess.CalledProcessError:
            continue
    return "HEAD"


def changed_files(base):
    files = set(git("diff", "--name-only", base).split())
    files |= set(git("ls-files", "--others", "--exclude-standard").split())
    return sorted(files)


def match(path, pats):
    return any(fnmatch.fnmatch(path, p) for p in pats)


def select(base=None):
    base = base or default_base()
    tags, reasons, everything = place(changed_files(base))
    return tags, reasons, everything, base


def place(files):
    """(the tags these changed files name; the reasons; True when one is
    shared, so every game runs)"""
    tags, reasons, everything, menu = [], [], False, False
    for f in files:
        mine = [t for t, pats in OWN.items() if match(f, pats)]
        if mine:
            for t in mine:
                if t not in tags:
                    tags.append(t)
            reasons.append("%s: %s" % (f, " ".join(mine)))
            if match(f, HELP_ROWS):
                tags += [c for c in HELP_CASES if c not in tags]
        elif match(f, NO_EFFECT):
            reasons.append("%s: nothing to run" % f)
        elif match(f, MENU):
            menu = True
            reasons.append("%s: the pause menu: its cases, each game's fresh boot and soak" % f)
        elif f in TOOLS:
            tags += [p for p in TOOLS[f] if p not in tags]
            reasons.append("%s: a test tool, the cases that use it: %s" % (f, " ".join(TOOLS[f])))
        elif match(f, SHARED) or not f.startswith(CHECKED):
            everything = True
            reasons.append("%s: shared, every game" % f)
        elif f.startswith("tools/"):
            reasons.append("%s: a tool on no list (tools/regress_changed.py): nothing to run until it has its cases (TOOLS)" % f)
        else:
            everything = True
            reasons.append("%s: on no list (tools/regress_changed.py): compiled into the app, every game" % f)
    if menu:
        tags.append("menu")
    return tags, reasons, everything


if __name__ == "__main__":
    # regress_changed.py ui|android [BASE]: the UI files changed (the theme
    # check's), or the Android-side ones (the desktop Android build's), one
    # a line, exit 0; none: exit 1
    import sys
    if sys.argv[1:2] not in (["ui"], ["android"]):
        sys.exit("usage: regress_changed.py ui|android [BASE]")
    which = ui_changes if sys.argv[1] == "ui" else android_changes
    files, base = which(sys.argv[2] if len(sys.argv) > 2 else None)
    print("\n".join(files))
    sys.exit(0 if files else 1)
