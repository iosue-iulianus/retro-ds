"""Which games a change touches, for tools/regress.py --changed.

A change is the difference between BASE (a commit) and the working tree,
untracked files included. Each changed file is one of:

- a game's own: its second screen's sources (src/smmap.c, game_sm.c ...),
  its rules page (docs/games/<game>.md), its cases (tests/regress/<game>.json)
  and its own tools: that game;
- something that can't change what the tests run (the wiki, the README, the
  changelog, other docs, Android-only code, the release scripts): nothing;
- anything else (shared code, the Makefile, the test tools themselves):
  every game.

select() returns (tags, or None for every game; the reasons; the base).
RetroDS's replacement for GBA DS's gcov map (regress_deps.py, in git
history): six games don't need one.
"""
import fnmatch
import os
import subprocess

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))

OWN = {
    "sm": ["src/smmap.[ch]", "src/game_sm.c", "docs/games/super-metroid.md", "tests/regress/sm.json", "tools/sm_map.py"],
    "alttp": ["src/alttp*.[ch]", "src/game_alttp.c", "docs/games/a-link-to-the-past.md", "tests/regress/alttp.json", "tools/alttp_*.py"],
    "smw": ["src/smw.[ch]", "src/game_smw.c", "docs/games/super-mario-world.md", "tests/regress/smw.json", "tools/smw_*.py"],
    "yi": ["src/yi.[ch]", "src/game_yi.c", "docs/games/yoshis-island.md", "tests/regress/yi.json", "tools/yi_*.py"],
    "ff6": ["src/ff6.[ch]", "src/game_ff6.c", "docs/games/final-fantasy-vi.md", "docs/games/ff6-*.md", "tests/regress/ff6.json", "tools/ff6_*.py"],
    "sotn": ["src/sotn.[ch]", "src/game_sotn.c", "src/disc.[ch]", "docs/games/symphony-of-the-night.md", "tests/regress/sotn.json"],
}
# (RetroAchievements' cases are in smw's file's neighbour: its own sources pick smw's run, which has them)
OWN["smw"] += ["src/ra.c", "src/ra_game.[ch]", "tools/ra/*", "tools/ra_mock.py", "tests/regress/retroachievements.json"]

# what can't change what the suite runs
NO_EFFECT = ["wiki/*", "README.md", "CHANGELOG.md", "CLAUDE.md", "VERSION", "LICENSE", "android/*", "src/android.[ch]", "docs/*", "assets/brand/*",
             ".github/*", "scripts/build-android.sh", "scripts/build-local.sh", "scripts/install-duo.sh", "scripts/duo-*.sh", "dist/*",
             "tools/regress_changed.py", "tools/social_clip.py", "tools/i18n.py", "tools/make_*.py", "tools/embed_*.py", "tools/hooks/*", "po/*", "i18n/*"]


# what the theme check (tools/theme_check.py) draws or runs: every UI page
# RetroDS draws (the game list, settings, the pause menu, RetroAchievements'
# notices and list, the cards) with their colours, fonts, icons and text,
# and the check itself. A pull request runs the theme check only when one of
# these changed (scripts/pr-check.sh, #96); --full and a release always.
UI = ["src/ui.[ch]", "src/library.c", "src/game.c", "src/game_screens.h", "src/game_smw.c", "src/config.[ch]", "src/ra.[ch]",
      "src/sgdb_ui.c", "src/folderpick.c", "src/mapper.c", "src/hotkeys.c", "src/update.c", "src/main.c",
      "src/font.[ch]", "src/textfont.[ch]", "src/fonts_data.[ch]", "src/icons.h", "src/icons_data.c", "src/brand.h", "src/brand_data.c",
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


def runs_nothing(files):
    """True when none of these changed files can change what the suite runs:
    each is on the NO_EFFECT list and is no game's own (a game's rules page
    is under docs/ but the suite reads it, so OWN wins, as in select())"""
    return all(match(f, NO_EFFECT) and not any(match(f, pats) for pats in OWN.values()) for f in files)


def select(base=None):
    base = base or default_base()
    tags, reasons, everything = [], [], False
    for f in changed_files(base):
        mine = [t for t, pats in OWN.items() if match(f, pats)]
        if mine:
            for t in mine:
                if t not in tags:
                    tags.append(t)
            reasons.append("%s: %s" % (f, " ".join(mine)))
        elif match(f, NO_EFFECT):
            reasons.append("%s: nothing to run" % f)
        else:
            everything = True
            reasons.append("%s: shared, every game" % f)
    return (None if everything else tags), reasons, base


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
