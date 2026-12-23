# RetroDS: notes for Claude sessions

## What it is

**These games don't need new art. Everything on the second screen comes
from the game itself.** (RetroDS's core, in the owner's words: the line
under the README's logo.)

RetroDS ("your favourite classics, with the second screen they never had.
Not a Nintendo DS emulator.") is a libretro frontend for Super Nintendo
(bsnes) and PlayStation (SwanStation) games on dual-screen Android
handhelds: built for the **Retroid Pocket Duo**, the AYN Thor too, with a
Linux desktop build to develop on. One screen shows the game; the other a
second screen RetroDS draws from the game's cartridge or disc and its
memory, or its logo. It runs the real, unmodified game: a save goes back
onto the real cartridge or memory card. The owner (Joshua) decides what gets
built and tests on the device: nothing counts as working until it has run on
the Duo.

The detail is in docs, read when a task needs them:

| Read | Before |
|---|---|
| `docs/games/<game>.md` | touching that game: its rules, exceptions, addresses, data |
| `wiki/Philosophy.md`, `docs/SCOPE.md` | judging whether something fits; which games, what's next |
| `docs/DECISIONS.md` | proposing a design or reopening a choice: the owner's decisions, dated, with reasons |
| `docs/ARCHITECTURE.md` | working in code you don't know: the cores, a map of `src/`, building, names |
| `docs/ARCHITECTURE.md`, Adding or changing a game | adding a game or changing what one draws or does: its module (`src/modules.h`), where to look for what |
| `docs/MAPPING.md` | finding where a game keeps something, which code uses an address and what its values mean: the kit (`tools/ramkit.py`), proving it, naming it |
| `docs/TESTING.md` | writing a case or a check: the suite, `look`, the theme check, pr-check, the harness |
| `docs/DEVICE.md` | a session's first Duo build: build, install, Duo runs, adb, what went wrong before |
| `docs/RELEASING.md` | a release, the updater, release notes |
| `docs/MENUS.md`, `docs/ANDROID.md`, `docs/I18N.md` | a menu or setting; Android-side code; a player-facing string |

## Work by issues

- **Open work is GitHub issues, on the board:** `scripts/status.sh`, then
  `gh issue view N -R iosue-iulianus/retro-ds --comments`. What's still to
  do goes in an issue, never a handoff file; what was learned, in
  `../findings.md` (outside the repository: it can name the owner's files),
  dated, tagged **host** or **device**.
- **One issue, one session, one branch, one worktree:**
  `scripts/issue-start.sh N` makes `<slug>-issue-N` from the latest
  `origin/retrods` and `../retrods-<slug>-issue-N`. Never work in a worktree
  another session is using: they overwrite each other's builds.
- **Branches and commits:** `retrods` is the main line, protected; `main`
  and `dev` mirror GBA DS and are never committed to; `upstream` (GBA DS) is
  for reference only, RetroDS no longer follows it. Commits are small, one
  idea each, with the session's attribution trailers; pushed history is
  never rewritten.
- **The pull request:** `scripts/pr-check.sh`, push, `gh pr create --base
  retrods` with the template, pr-check's **Host:** line and "Fixes #N" (in a
  commit message it would close the issue as the commit reached `retrods`).

## Working here

```sh
scripts/setup-host.sh                  # once: SDL2 into deps/, the cores, app, harness
make -j"$(nproc)" && make tools        # build/host/retrods, retrods-harness
scripts/look.sh GAME STATE SCRIPT      # both screens at the Duo's sizes, or a frame sheet
scripts/check-games.sh sm 'yi-map-*'   # the cases you're touching (a game's tag, ids, globs)
tools/theme_check.py --pages NAME      # the theme check on the UI pages you changed
scripts/build-local.sh && scripts/install-duo.sh    # the APK onto the Duo, from a clean tree, backed up first
scripts/duo-run.sh GAME STATE SCRIPT   # the same script inside the app on the Duo
scripts/pr-check.sh                    # the one check, once, before the pull request (5 minutes at most)
scripts/heavy-run.sh status            # the heavy run's last result on retrods (it runs after each merge)
python3 tools/i18n.py all              # after a player-facing string was added, changed or moved to another file
```

**Before anything reaches the owner,** in this order (the owner, Dec 8,
2026: "far too many single changes > test on the Duo > that didn't work >
fix > test again"). The owner is asked only for what a person must judge.

1. **Rule first** (`docs/games/<game>.md`, in the player's terms), then the
   code, then a case (`tests/regress/<game>.json`) saying in words what
   should be seen.
2. **Look:** `scripts/look.sh` on each scenario the change touches; open the
   pictures at full size. For a change to what's drawn, the pull request
   says which pictures were looked at.
3. **A design choice goes to the owner before the build,** as lettered
   mockups from the real code (`tools/mockups.py`), each question leading
   with one recommendation.
4. **Build and install** with the two scripts, once the set the owner asked
   for is done: they ask only for a clean tree, and wait on no suite run.
5. **Run it on the Duo yourself** (`scripts/duo-run.sh`) and open the
   device's own pictures: Android has shown a different picture from the PC.
6. **Then the owner:** one build, with a checklist (kept outside the
   repository) of what only a person can judge. A place no run has reached
   is yours to reach in the harness.
7. **What the owner finds** comes back as a bug report
   (`scripts/duo-reports.sh`) that `tools/replay.py` makes a case. A fix's
   case fails without it and passes with it (`scripts/prove-fix.sh`).

**A session just does:** build, run `look`, the suite and the harness,
commit on its branch, keep its issue's card current, run its own scripts on
the Duo while RetroDS isn't in front.

**The owner's, each time, in their own words:** a push, a pull request, a
merge ("merge #N"; a general go-ahead isn't one), a release, anything posted
publicly (nothing on GitHub names another project's issues, pull requests or
people: GitHub's link there can't be removed), a design pick, a new
dependency, a new exception to Philosophy, new process, forcing past a
check, anything touching the owner's states, saves or settings.

## Rules, with their reasons

- **Check a request against Philosophy, and say so.** If it conflicts, say
  with which principle and suggest what fits; if the owner still wants it,
  it's a written exception in the game's page. Principle 2 (the real game,
  the console's saves) has none.
- **Stay within the game's own design:** its own screens, laid out for
  touch, drawn by RetroDS from its own data and art (found in the
  disassembly and the ROM, not by playing), matching the game's own pixel
  for pixel (a test checks). An invented presentation was built and taken
  out: "beyond the design of the original game".
- **Read freely, write rarely.** A write to the live game is only for
  something the player chose, as the game's own menu would, listed in the
  game's page, between frames, through `emu_apply` (it refuses addresses off
  the game's list; a test checks). Pressing the game's buttons is better.
  Cores are patched only to read, games never, and a save's bytes never
  change: it has to load on the console.
- **The game screen is the game:** it changes only where the second screen
  takes something over, listed in the game's page (a `cover` check). **When
  unsure, show less** (the logo, the last good picture) and say what you
  couldn't do: wrong is worse than nothing new.
- **One check per pull request, on the whole PC:** while working, the cases
  you're touching; `scripts/pr-check.sh` once, before the pull request (a
  game's own files run that game; shared code the short set: the app's
  cases and each game's fresh boot; the cores, `emu.c` and the suite's own
  parts every game: `docs/TESTING.md`),
  under 5 minutes on an idle PC (when it's over, its slowest cases get
  `"heavy": true`: no new rule is added instead); the heavy run (`--full`:
  whole soaks, the whole theme check) on `retrods` after a merge
  (`scripts/heavy-run.sh`, in the background: nobody waits on it, and a
  case that fails there too doesn't fail a branch) and before a release. No Duo build waits on the suite. Anything serial says
  why. (Measured Dec 14, 2026: 2 hours of checks for each hour of work, the
  whole suite 5.1 times an issue, and no regression caught outside a
  branch's own area.)
- **Everything is in the suite:** `tools/suite_check.py` fails when a game
  or a page RetroDS draws is outside it, and warns about a file under
  `src/` or `tools/` on none of its lists.
  Every game has a fresh-boot case: a crash on every fresh start once
  shipped because all tests resumed from states.
- **A new UI page or component isn't done until it's in the theme check and
  passes** (`tools/theme_check.py`). It fails what's hard to read: text
  under 3:1, icons under 2:1 (the owner's floors, not WCAG's 4.5:1), a
  selected item that can't be told apart, a colour outside the theme.
- **Don't work round a check** (the build scripts' clean tree, the
  install's backup, the hook blocking a raw `adb install` or Gradle):
  instructions drift in long sessions, checks don't. If one is wrong, fix
  the check. (A stamp on every Duo build and a notes file were checks too:
  forced 58 times and `touch`ed 15 in a week, they were taken out, #147.)
- **The owner's states and saves are never lost, or used for tests.** Back
  up before an install; never suggest an uninstall (Android deletes the
  states with the app); never delete in `../test-data/`.
- **Never committed** (CI's `no-game-data` checks): ROMs, discs, BIOS files,
  states, saves, cores, game art, keys, tokens: the repository is public. A
  player's secrets never reach a log or a command line. ROMs are where the
  owner puts them: ask, don't search other drives.
- **Conventions:** readable over clever; no new dependencies; no em dashes;
  player-facing text in sentence case, US spelling (`CONTRIBUTING.md`,
  Style); results tagged **host** or **device**; layouts checked at the
  Thor's sizes too (the owner has none).

## Decisions not to reopen (the owner's; the rest in `docs/DECISIONS.md`)

1. **Core:** `emu.c` is written against the libretro API; the core is a
   swappable `.so`. Releases ship bsnes and SwanStation (GPLv3); Snes9x
   never (its licence isn't GPL-compatible).
2. **Core copies, not instances:** bsnes keeps its state in globals, so each
   running game (the live one, the hidden copy, the logo's) is its own
   loaded copy of the core. Never `fork()` on Android: the child keeps one
   thread and can deadlock.
3. **Game identity:** Super Nintendo, the CRC32 of the ROM with any 512-byte
   copier header stripped (file size % 1024 == 512); PlayStation, the disc's
   serial from `SYSTEM.CNF`.
4. **Second screens** are drawn from the game's ROM and RAM, assembled from
   its pictures, read from video memory, its own screen moved over, or the
   logo: whichever fits. Capture (`mapcap.c`) stays, used by no game. No
   renderer patches (one exception: `retrods_hide`).
5. **The picture's size is a runtime value:** 256x224, 512 wide in hi-res,
   239 lines with overscan, the PlayStation's own. Nothing assumes one.

Also: RetroAchievements casual only; RetroDS's own games only (no launcher,
DS tab or ports catalogue); no romhack support; no bezel; never claim "no
second emulator" (a hidden copy makes art); next is v2.0: Final Fantasy VI
and the redesign.

## Facts the code depends on

- **A snapshot of the live game for another copy** uses
  `emu_state_save_live` with the next frame's keys.
- **States are RASTATE with the blocks `SDSC` / `SDSX`,** named for SNES DS
  on purpose, as the signing key is: old states load, builds install over
  old ones.
- **On Android `ui_*` draws are recorded and played back later:** a texture
  colour or alpha mod set round one call never reaches the picture; pass it
  through the op.
- **`swap` says which screen has the game;** `top_screen` only which display
  is physically on top. SNES addresses are written as the CPU sees them
  (`7E0998`).
- **adb is Windows'** (`adb.exe`, from WSL); the Duo's port changes when
  wireless debugging restarts.

## Pitfalls

- **A save appears beside the owner's ROM:** the app run by hand without
  `--save_dir`. Pass it, in a scratch folder; `look` and the suite do.
- **`build/host/patches` is gone:** `--data-dir` moves it and writes
  `build/host/data-folder.cfg`. Put both back.
- **Fine on the PC, crashes on the Duo:** a read past a buffer does nothing
  on the PC. Run under the sanitizers (`make app-asan`), from a fresh boot.
- **The i18n check fails:** a string was added, changed or moved to another
  file. `python3 tools/i18n.py all`, commit what it changes. (The template
  names files, not lines: moving code within a file changes nothing.)
- **`git add -A` takes the `deps` link:** add files by name.
