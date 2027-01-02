"""Which cases a change runs, for tools/regress.py --changed.

A change is the difference between BASE (a commit) and the working tree,
untracked files included. Each changed file is one of:

- a game's own (OWN): its second screen's sources (src/smmap.c, game_sm.c
  ...), its rules page (docs/games/<game>.md), its cases
  (tests/regress/<game>.json), its approved pictures' hashes
  (tests/golden/<game>.json), its checks and harness commands
  (tools/checks_<x>.py, harness_<x>.c, #215) and its own tools: that game
  (and for src/game_<x>.c, which holds its module's row with its line on
  Help's list, the case that pictures the list: HELP_CASES);
- shared code (SHARED: the app's own code every game runs, the Makefile):
  the short set (#215), which has the app's own cases, the game page's,
  RetroAchievements' and each game's fresh boot (SHORT), and SHORT_CASES;
- what every game's cases stand on (EVERY: the cores, src/emu.c, the
  suite's own shared parts): every game;
- a case file that is no game's, its hashes, and the checks only its cases
  use (GROUPS: the app's, the game page's, RetroAchievements'): its cases;
- the pause menu (MENU: src/pause_menu.c, #103): the cases that may open
  it, each game's fresh boot and its soak, short (menu_cases); it's drawn and
  driven between frames, apart from the loop (it's on UI too, so the
  theme check runs);
- a test tool no game runs (TOOLS: the update mock, the stand-in Xbox
  disc, the RetroAchievements mock): the cases that use it (#147);
- something that can't change what a case runs (NO_EFFECT: the wiki, the
  docs, the translations' sources, Android-only code, scripts the suite
  doesn't use): nothing;
- a file on no list (#147): under src/ the short set, as it's compiled into
  the app; a new tool under tools/ nothing, until it's given its cases
  (TOOLS); anywhere else every game. tools/suite_check.py warns about the
  first two, and doesn't fail.

select() returns (tags; the reasons; the scope: "all", "short" or ""; the
base), and chosen() the cases of those. A tag is a game's, a group's,
"menu" (menu_cases()), or a case id or glob (a test tool's cases): what the
change names. A case marked "heavy" (#147) runs in the heavy run, and in a
branch's check only when the change names it: its own game, the pause
menu, a test tool. The heavy run, after each merge, runs every case,
whatever is left out here.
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

# (a file a second game uses is on both lists, #215: src/disc.[ch] reads the
# Dreamcast's product numbers as well as the PlayStation's discs, and has
# RetroAchievements' hash of one, GROUPS; game_alttp.c makes its textures
# with game_sm.c's native_texture)
OWN = {
    "sm": ["src/smmap.[ch]", "src/game_sm.c", "docs/games/super-metroid.md", "tests/regress/sm.json", "tools/sm_map.py", "tools/checks_sm.py", "tools/harness_sm.c"],
    "alttp": ["src/alttp*.[ch]", "src/game_alttp.c", "src/game_sm.c", "docs/games/a-link-to-the-past.md", "tests/regress/alttp.json", "tools/alttp_*.py", "tools/checks_alttp.py", "tools/harness_alttp.c"],
    "smw": ["src/smw.[ch]", "src/game_smw.c", "docs/games/super-mario-world.md", "tests/regress/smw.json", "tools/smw_*.py", "tools/checks_smw.py", "tools/harness_smw.c"],
    "dkc": ["src/dkc.[ch]", "src/game_dkc.c", "docs/games/donkey-kong-country.md", "tests/regress/dkc.json", "tools/dkc_*.py", "tools/checks_dkc.py", "tools/harness_dkc.c"],
    "dkc2": ["src/dkc2.[ch]", "src/dkcart.[ch]", "src/game_dkc2.c", "docs/games/donkey-kong-country-2.md", "tests/regress/dkc2.json", "tools/dkc2_*.py", "tools/checks_dkc2.py", "tools/checks_dkc.py", "tools/harness_dkc2.c"],
    "dkc3": ["src/dkc3.[ch]", "src/dkcart.[ch]", "src/game_dkc3.c", "docs/games/donkey-kong-country-3.md", "tests/regress/dkc3.json", "tools/dkc3_*.py", "tools/checks_dkc3.py", "tools/checks_dkc.py", "tools/checks_dkc2.py", "tools/harness_dkc3.c"],
    "mmx": ["src/mmx.[ch]", "src/game_mmx.c", "docs/games/mega-man-x.md", "tests/regress/mmx.json", "tools/checks_mmx.py", "tools/harness_mmx.c"],
    "yi": ["src/yi.[ch]", "src/game_yi.c", "docs/games/yoshis-island.md", "tests/regress/yi.json", "tools/yi_*.py", "tools/checks_yi.py", "tools/harness_yi.c"],
    "ff6": ["src/ff6.[ch]", "src/game_ff6.c", "docs/games/final-fantasy-vi.md", "docs/games/ff6-*.md", "tests/regress/ff6.json", "tools/ff6_*.py", "tools/checks_ff6.py", "tools/harness_ff6.c"],
    "sotn": ["src/sotn.[ch]", "src/game_sotn.c", "src/disc.[ch]", "docs/games/symphony-of-the-night.md", "tests/regress/sotn.json", "tools/checks_sotn.py", "tools/harness_sotn.c"],
    "drill": ["src/drill.[ch]", "src/game_drill.c", "src/game_dc.c", "src/disc.[ch]", "docs/games/mr-driller.md", "tests/regress/drill.json", "tools/checks_drill.py", "tools/harness_drill.c"],
    "cv": ["src/recv.[ch]", "src/recv_page.[ch]", "src/game_recv.c", "src/game_dc.c", "src/disc.[ch]", "docs/games/code-veronica.md", "tests/regress/cv.json", "tools/checks_recv.py", "tools/harness_recv.c"],
    "ccr": ["src/chuchu.[ch]", "src/chuchu_art.[ch]", "src/game_chuchu.c", "src/game_dc.c", "src/disc.[ch]", "docs/games/chuchu-rocket.md", "tests/regress/ccr.json"],
    "dc": ["src/game_dc.c", "src/emu_gl.[ch]", "src/disc.[ch]", "src/discset.[ch]", "src/discpick.[ch]", "src/startvoice.[ch]", "src/sap.[ch]", "docs/games/dreamcast.md", "tests/regress/dc.json"],
}
# (each game's approved pictures' hashes, #147: re-approving one runs that game)
for _tag in list(OWN):
    OWN[_tag].append("tests/golden/%s.json" % _tag)

# the case files that are no game's (#215), with what only their cases use:
# {name: (its case file, the files that run it)}. A change to one runs that
# file's cases, not a game's and not the short set. Their heavy cases stay
# the heavy run's: app-game-switch alone is about 10 minutes
GROUPS = {
    "app": ("app.json", ["tests/regress/app.json", "tests/golden/app.json", "tests/data/*", "tools/checks_app.py"]),
    "gamepage": ("gamepage.json", ["tests/regress/gamepage.json", "tests/golden/gamepage.json"]),
    "ra": ("retroachievements.json", ["tests/regress/retroachievements.json", "tests/golden/retroachievements.json", "tools/ra/*",
                                      "tools/checks_ra.py", "tools/harness_ra.c", "src/disc.[ch]"]),
}

# the short set, what a change to shared code runs (the owner, Dec 22, 2026,
# #215): these groups' cases and each game's fresh boot, with every case of
# a game the change names. 42 of the 45 merges before it ran every game, 7
# to 18 minutes. What it gives up: a deep break in one game that its fresh
# boot doesn't show is seen in the heavy run, about 30 minutes after the merge
SHORT = ["app", "gamepage", "ra"]

# with the quickest light case that catches each thing shared code does for
# a game that none of those showed, by a fault planted in src/game.c (the
# owner, Dec 22, 2026)
SHORT_CASES = ["ff6-touch-outside-battle",    # touches reach a game's second screen
               "yi-paused",                   # what the second screen takes over is covered on the game screen
               "yi-world-tab-and-level"]      # a state brings its second screen back

# test tools no game runs (#147): a change to one runs the cases that use
# it (ids or globs), not every game (a docs-and-tool change once ran all of
# them for 41 minutes). tools/suite_check.py fails when a pattern here
# matches no case.
TOOLS = {
    "tools/update_mock.py": ["app-update-*"],                    # checks_app.py's updver
    "tools/dc_disc.py": ["app-list-discs-*", "app-sgdb-no-answer", "dc-set-*", "dc-re2*", "ra-disc*", "ra-hash"],   # look.py's fill_discs, checks_ra.py
    "tools/ra_hash_ref.c": ["ra-hash"],                          # checks_ra.py's rahash
    "tools/list_games.py": ["app-tabs-*", "app-consoles-*"],   # look.py's list_games
    "tools/gamepic_check.c": ["app-disc-pictures"], "tools/con3d_check.c": ["app-console-start", "app-console-xbox-start"],
    "tools/make_launchbox.py": ["app-disc-pictures"], "tools/make_consoles.py": ["app-console-*", "app-blow*"], "assets/launchbox.table": ["app-disc-pictures"], 
    **{"assets/consoles/" + f: ["app-console-*"] for f in ("CREDITS.md", "dreamcast.con", "light.con", "loft.con", "playstation.con", "super-nintendo-us.con", "xbox-prototype.con")},
    "assets/consoles/vmu.con": ["dc-vmu-manager*", "app-console-*"],   # (VMU Manager's; built in with the consoles)
    "tools/vmupro_mock.py": ["dc-vmu-network"],                 # checks_app.py's vmupronet
    "tools/xbox_disc.py": ["app-setup-xbox", "app-retrodx-*"],   # look.py's {xbox} folder
    "tools/test_rom.py": ["app-unknown-snes-*", "alttp-patched-no-logo"],   # look.py's made-up ROM, logo and patch
    "tools/ra_mock.py": ["ff6-ra-version", "ra-disc*"],          # checks_ff6.py's raversion, checks_ra.py's radisc (the theme check too: UI)
    "tools/theme_check.py": ["app-update-*"],                    # its stand-in update server (regress.py's "mock"; the theme check itself: UI)
    "tools/replay.py": ["app-bug-report-pause-menu"],            # regress.py's "replay": the report made a case
}

# what can't change what a case runs
NO_EFFECT = ["wiki/*", "README.md", "CHANGELOG.md", "CLAUDE.md", "CONTRIBUTING.md", "VERSION", "LICENSE", ".gitignore", "android/*", "src/android.[ch]", "docs/*",
             ".github/*",
             # (the translations' and the art's sources: what's compiled in is generated from them, src/i18n_data.c, crt_data.c, menus_data.c ...)
             "third_party/crt-shaders/*", "assets/i18n/*", "assets/brand/*", "assets/menus/*", "assets/icons/*", "assets/fonts/*", "assets/overlays/*", "assets/sounds/*",
             "scripts/build-android.sh", "scripts/build-local.sh", "scripts/install-duo.sh", "scripts/duo-*.sh", "scripts/ci/*",
             "scripts/heavy-run.sh", "scripts/issue-start.sh", "scripts/issue-names.sh", "scripts/status.sh", "scripts/look.sh", "scripts/prove-fix.sh", "scripts/setup-host.sh",
             # (the check itself: it calls the suite, and has its own self-test)
             "scripts/pr-check.sh",
             "tools/regress_changed.py", "tools/social_clip.py", "tools/i18n.py", "tools/make_*.py", "tools/embed_*.py", "tools/sap_check.c", "tools/test_sap.py", "tools/hooks/*",
             # (tools the suite doesn't run: by hand, for research, on the Duo or for the owner's mockups)
             "tools/ramkit*.py", "tools/ghidra/*", "tools/labels/*", "tools/harness_watch.c", "tools/harness_watch_disc.c", "scripts/cores/*-watch.patch", "tools/sharkport.py", "tools/logo_transparent.py", "tools/mockups.py", "tools/sheet.py", "tools/duo_run.py",
             "tools/suite_check.py", "tools/mic_check.py", "tests/regress/unfix/*",
             # (the theme check's: it isn't the suite's, UI says when it's run)
             "tests/theme-known.json",
             # (what pr-check runs apart from the suite, each time: the make test-* programs; and the desktop Android build, ANDROID)
             "tools/test_*.c", "tools/androidtest/*",
             # (the VMU Pro's apps, built with its own SDK: tools/vmupro-link/build.sh; make test-vmu runs their shared sync code)
             "tools/vmupro-link/*"]

# A game's second screen in a play session (src/game_<x>.c) ends with its
# module's row (src/modules.h, #14), which has its line on Help's Supported
# Games list: a change to one also runs the case that pictures the list
# (the list was src/library.c's, shared)
HELP_ROWS = ["src/game_*.c"]
HELP_CASES = ["app-hints-follow-settings"]

# the pause menu (#103): drawn and driven between frames, apart from the
# loop (src/game.c and pause_menu.h, SHARED). A change to it runs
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
# a file outside them (scripts/, tests/, third_party/...) named on no list
# runs every game
CHECKED = ("src/", "tools/")

# what still runs every game (#215), and why: each game's cases stand on
# it in a way its fresh boot alone can't show
EVERY = [
    # the cores: a patch or a pin can change what one address of one game reads
    "scripts/build-cores.sh", "scripts/cores/*",
    # the loader, and every read, write, state and copy of a game goes through it
    "src/emu.[ch]", "src/libretro.h",
    # built into the app and the harness (the PlayStation's discs, the logos, RetroAchievements), and changed only for a new version
    "third_party/*",
    # the suite's own shared parts: a mistake in one can pass a case that should fail, in any game's file
    "tools/regress.py", "tools/check_games.py", "tools/check_lib.py", "tools/look.py", "tools/games.py", "scripts/check-games.sh",
    "tools/retrods-harness.c", "tools/harness.h", "tools/png.c", "tools/lsan_keep.c", "tests/lsan.supp"]

# shared: the app's own code, what every game runs in. A change to one runs
# the short set (#215). Named one by one (#99): a new file goes on a game's
# OWN list, here or on NO_EFFECT, or tools/suite_check.py warns.
SHARED = ["Makefile",
          "src/bezel.[ch]", "src/bezel_logo.c", "src/blow.[ch]", "src/brand.h", "src/brand_data.c", "src/cheats.[ch]", "src/clip.[ch]", "src/clocks.[ch]", "src/con3d.[ch]", "src/con3d_data.[ch]", "src/console_launch.[ch]", "src/console_pose.[ch]", "src/consoles.[ch]", "src/conlogo.[ch]", "src/conmenu.[ch]", "src/crt.[ch]", "src/crt_data.c",
          "src/cocoon.[ch]", "src/config.[ch]", "src/dumps_data.h", "src/esde.[ch]", "src/folders.[ch]", "src/folderpick.[ch]", "src/page.[ch]", "src/scroll.[ch]", "src/gamepage.[ch]", "src/gamepic.[ch]", "src/gamesettings.[ch]", "src/font.[ch]",
          "src/fonts_data.[ch]", "src/game.[ch]", "src/pause_menu.h", "src/game_screens.h", "src/audiorate.[ch]", "src/haptics.[ch]", "src/hotkeys.[ch]", "src/http.[ch]", "src/i18n.[ch]", "src/i18n_data.[ch]",
          "src/icons.h", "src/icons_data.c", "src/image.c", "src/library.[ch]", "src/logo.[ch]", "src/main.c",
          "src/menus.h", "src/menus_data.c", "src/menus_ra_data.c", "src/sound.[ch]", "src/sound_*.c",
          "src/mapcap.[ch]", "src/mapper.[ch]", "src/mic.[ch]", "src/netgate.[ch]", "src/modules.[ch]", "src/patch.[ch]", "src/paths.[ch]", "src/profiles.[ch]", "src/ra.[ch]", "src/ra_game.[ch]", "src/secret.[ch]", "src/sgdb.[ch]",
          "src/sgdb_ui.c", "src/sha256.[ch]", "src/json.[ch]", "src/retrodx.[ch]", "src/stb_image.h", "src/stb_image_write.h", "src/stb_truetype.h", "src/system.[ch]",
          "src/textfont.[ch]", "src/ui.[ch]", "src/update.[ch]", "src/version.[ch]", "src/vmucard.[ch]", "src/vmupro.[ch]", "src/vmusync.[ch]", "src/vmushow.[ch]", "src/vmusync_page.[ch]", "src/wipe.[ch]", "src/writes.h"]


# what the theme check (tools/theme_check.py) draws or runs: every UI page
# RetroDS draws (the game list, settings, the pause menu, RetroAchievements'
# notices and list, the cards) with their colours, fonts, icons and text,
# and the check itself. A pull request runs the theme check only when one of
# these changed (scripts/pr-check.sh, #96); --full and a release always.
UI = ["src/ui.[ch]", "src/library.c", "src/modules.[ch]", "src/game.c", "src/pause_menu.[ch]", "src/game_screens.h", "src/game_smw.c", "src/config.[ch]", "src/ra.[ch]",
      "src/sgdb_ui.c", "src/retrodx.c", "src/folderpick.c", "src/page.[ch]", "src/discpick.[ch]", "src/scroll.[ch]", "src/conmenu.[ch]", "src/conlogo.[ch]", "src/gamepage.[ch]", "src/gamesettings.c", "src/mapper.c", "src/hotkeys.c", "src/update.c", "src/main.c", "src/wipe.[ch]",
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


# the mapping kit's part that asks Ghidra (#226): its self-test runs Ghidra
# on two made-up discs, 50 seconds, so a pull request runs that part only
# when one of these changed (scripts/pr-check.sh); --full always
GHIDRA = ["tools/ramkit_ghidra.py", "tools/ramkit_disc.py", "tools/ghidra/*"]


def ghidra_changes(base=None):
    """the changed files of the kit's Ghidra part, since base: (files, base)"""
    base = base or default_base()
    return [f for f in changed_files(base) if match(f, GHIDRA)], base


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


def on_no_list(files):
    """of these, the files on none of the lists: outside CHECKED a change to one runs every game (place)"""
    lists = list(OWN.values()) + [pats for _, pats in GROUPS.values()] + [NO_EFFECT, MENU, list(TOOLS), EVERY, SHARED]
    return [f for f in files if not any(match(f, pats) for pats in lists)]


def match(path, pats):
    return any(fnmatch.fnmatch(path, p) for p in pats)


def select(base=None):
    base = base or default_base()
    tags, reasons, scope = place(changed_files(base))
    return tags, reasons, scope, base


def place(files):
    """(the tags these changed files name; the reasons; the scope: "all"
    when one runs every game, "short" when one runs the short set, "" when
    only what's named runs)"""
    tags, reasons, scopes, menu = [], [], set(), False
    for f in files:
        mine = [t for t, pats in OWN.items() if match(f, pats)] + [g for g, (_, pats) in GROUPS.items() if match(f, pats)]
        if mine:
            tags += [t for t in mine if t not in tags]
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
        elif match(f, EVERY):
            scopes.add("all")
            reasons.append("%s: every game's cases stand on it: every game" % f)
        elif match(f, SHARED):
            scopes.add("short")
            reasons.append("%s: shared, the short set" % f)
        elif f.startswith("tools/"):
            reasons.append("%s: a tool on no list (tools/regress_changed.py): nothing to run until it has its cases (TOOLS)" % f)
        elif f.startswith("src/"):
            scopes.add("short")
            reasons.append("%s: on no list (tools/regress_changed.py): compiled into the app, the short set" % f)
        else:
            scopes.add("all")
            reasons.append("%s: on no list (tools/regress_changed.py): every game" % f)
    if menu:
        tags.append("menu")
    return tags, reasons, "all" if "all" in scopes else "short" if scopes else ""


def chosen(cases, tags, scope):
    """the ids of the cases a change runs, of these (tools/regress.py's
    load_cases: id, game, file, heavy): what its tags name, with the short
    set or every case but the heavy ones"""
    menu = set(menu_cases()) if "menu" in tags else set()
    groups = set(tags) | (set(SHORT) if scope == "short" else set())
    files = {GROUPS[g][0] for g in groups if g in GROUPS}
    shared_files = {name for name, _ in GROUPS.values()}
    out = set()
    for c in cases:
        light = not c.get("heavy")
        if ((scope == "all" and light) or (c["file"] in files and light) or
                (scope == "short" and (c["id"] == c["game"] + "-fresh-boot" or c["id"] in SHORT_CASES)) or
                # (a game's: all of its own file, and what runs it in the app's, the game page's ...; those files' heavy cases are the app's)
                (c["game"] in tags and (light or c["file"] not in shared_files)) or
                c["id"] in menu or any(t not in OWN and t not in GROUPS and fnmatch.fnmatch(c["id"], t) for t in tags)):
            out.add(c["id"])
    return out


if __name__ == "__main__":
    # regress_changed.py ui|android|ghidra [BASE]: the UI files changed (the
    # theme check's), the Android-side ones (the desktop Android build's), or
    # the mapping kit's Ghidra part's, one a line, exit 0; none: exit 1
    import sys
    if sys.argv[1:2] not in (["ui"], ["android"], ["ghidra"]):
        sys.exit("usage: regress_changed.py ui|android|ghidra [BASE]")
    which = {"ui": ui_changes, "android": android_changes, "ghidra": ghidra_changes}[sys.argv[1]]
    files, base = which(sys.argv[2] if len(sys.argv) > 2 else None)
    print("\n".join(files))
    sys.exit(0 if files else 1)
