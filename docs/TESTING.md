# Testing

How RetroDS is tested without the owner's hands: on the PC by the session
that made the change, then on the Duo by the same session, and only then by
the owner. The rules each game keeps are in [`docs/games/`](games/), one
page a game; the tests say which rules they check.

(GBA DS's testing notes, for its GBA games and its private fixtures, are in
git history: `git show 25d462c:docs/TESTING.md`.)

## Before anything reaches the owner

The owner: "far too many single changes > test on the Duo > that didn't
work > fix > test again". A session builds, tests on the PC, tests on the
Duo by itself, looks at the results and fixes, before the owner sees a
build. The owner picks designs up front from mockups and tests feel and
taste once, with a checklist. What they find comes back as a report that
replays on the PC and becomes a test. `CLAUDE.md` has these steps in
short; this is each in full, and the rest of the page the tools.

1. **Rule first** (`docs/games/<game>.md`), then the code, then a case
   (`tests/regress/<game>.json`) that says in words what should be seen.
2. **Look.** `scripts/look.sh GAME STATE SCRIPT` on every scenario the
   change touches: both screens at the Duo's sizes, or a frame sheet for
   anything that moves. Open the pictures at full size. For a change to
   what's drawn, the pull request says which pictures were looked at, and
   what was expected and seen.
3. **The cases you're touching,** while working: `scripts/check-games.sh
   sm 'yi-map-*'` (a game's tag, case ids or globs: seconds to two
   minutes), and `tools/theme_check.py --pages NAME` on the UI pages you
   changed. No Duo build waits on the suite (#147). **The one check,
   `scripts/pr-check.sh`, runs once, before the pull request,** after the
   owner's Duo feedback is in: 5 minutes at most ([below](#before-a-pull-request)).
   The heavy run (whole soaks, the whole theme check) follows the merge.
   A new picture
   is approved (`tools/regress.py --update ID`) only after it was looked
   at. A fix gets a case that fails without it: `scripts/prove-fix.sh
   COMMIT CASE`.
   **The theme check** (`tools/theme_check.py`, #86; `--pages` for the
   pages a branch changes, the whole of it in the heavy run): every UI page RetroDS draws, in all 14 Light/dark x Color
   combinations (one start per page, the colours switched live): the
   selected item told apart, no fixed colour outside the theme; a contact
   sheet per page in `build/themes/sheets/`. Whether the colours read well
   is judged by eye on that sheet, never by a contrast ratio (the owner,
   Dec 28, 2026, #278). **A new UI
   page or component isn't done until it's in the check (a run's script
   and its `MARKS` in `RUNS`) and passes**, its sheet looked at. Findings left
   for an issue to fix are in `tests/theme-known.json` (`--write-known #N`),
   only with the owner's word.
4. **Design choices** go to the owner before the build, as mockups from the
   real code: `tools/mockups.py NAME GAME STATE --vary key=a,b` into
   `../ui-mockups/`.
5. **Build and install** only through `scripts/build-local.sh` and
   `scripts/install-duo.sh`: they ask only for a clean tree (what's built
   is a commit); the install backs the owner's states up first and stops
   while RetroDS is in front.
6. **On the Duo, by the session:** `scripts/duo-run.sh GAME STATE SCRIPT`
   runs the same scripts inside the app (it wakes the Duo, mutes it, uses
   `RetroDS/test-run/` and never the owner's states, saves or settings,
   checks them before and after, and leaves RetroDS closed). Run the
   scenarios the change touches and read the pictures and the frame times
   (tagged device).
7. **Then the owner:** one build, with a checklist of what only a person
   can judge (feel, taste, anything the scripts can't see).
8. **What the owner finds** comes back as a bug report (Submit a bug
   report, the last row of the pause menu's System page; in a local build
   only, also Back + Select on the handheld (HOME + SELECT on the desktop),
   no note, while the hotkey button is the default: with another one set it
   does nothing; the game list's Settings > System has one
   for the app itself, with no game to replay; `scripts/duo-reports.sh`
   pulls them, `--now` makes
   one from here): `tools/replay.py REPORT.zip` plays it back on the PC and
   says whether it ends on the same picture; `--case ID` makes it a case,
   the owner's note its expectation. The fix isn't done until that case
   fails without it and passes with it.

The checks in the scripts (and the hook, if on) are there because
instructions drift in long sessions and checks don't. Don't work round
them; if one is wrong, say so and fix the check. (Until #147 the build and
install scripts also asked for the suite's pass on the very commit and a
notes file on the pictures: in a week they were forced past 58 times and
the notes file `touch`ed 15, so they were taken out. Looking at the
pictures is still the rule; no file can check it.)

## The pieces

| | |
|---|---|
| `scripts/check-games.sh` | builds, then runs the suite: every case, or the ones named |
| `scripts/pr-check.sh` | **the one check before a pull request**, once, after the owner's Duo feedback is in: the build, the translations, `suite_check`, and the suite on what the branch touches with short soaks ([the short set](#the-short-set-215) when shared code changed). Under 5 minutes on an idle PC; it prints its time and its Host: line. One at a time on the PC: a second waits its turn |
| `scripts/pr-check.sh --full` | **the heavy run**: every case with the whole soaks, the theme check in all 14 combinations, the desktop Android build. On `retrods` after a merge and before a release; nobody waits on it |
| `scripts/heavy-run.sh` | starts the heavy run in the main checkout after a merge, in the background, and keeps its result (`status`, `failed`); [below](#the-heavy-run) |
| `tools/regress.py` | the suite's runner |
| `tools/suite_check.py` | every game, file and page in the suite (#99): fails, naming what's missing, when a game has no cases or soak, or a page RetroDS draws is left out of the theme check; it warns about a file under `src/` or `tools/` on no list for `--changed` (until it's placed, a source runs the short set and a new tool nothing); `scripts/pr-check.sh` runs it on every pull request, in a second ([below](#adding-a-game-to-the-suite)) |
| `tests/regress/<game>.json` | the cases, as data: one file a game (`retroachievements.json` for those checks) |
| `tools/check_games.py` | the comparisons with the games' own screens and the Python references, each run by the suite as a `check` case; each game's in `tools/checks_<game>.py`, what they share in `tools/check_lib.py` |
| `scripts/look.sh`, `tools/look.py` | the real app without a screen at the Duo's two screen sizes: both screens in one picture, or a frame sheet |
| `tools/theme_check.py` | the theme check: every UI page in the 14 Light/dark x Color combinations (below); `tests/theme-known.json` the findings left for an issue |
| `tools/games.py` | the games' tags, where their ROMs are looked for, their test data and rule prefixes |
| `build/host/retrods-harness` | two copies of the core driven by a script (`tools/retrods-harness.c`; each game's own commands in `tools/harness_<game>.c`) |
| `../test-data/<game>/` | test states and saves (never in the repo) |
| `tests/golden/<cases file>.json` | the approved pictures' hashes, in the repository: `{case: {picture: hash}}`, a picture a line. A branch's approvals travel with it, merge like any file and show in its pull request |
| `../test-data/golden-store/` | the approved pictures themselves, each named by the hash of its pixels (never in the repo; shared by every worktree; nothing is ever taken out) |
| `build/regress/index.html` | the last run's report: every case, what it expected, its pictures |

## Running

```sh
scripts/check-games.sh sm 'yi-*'    # games' tags, case ids or globs: while working
scripts/check-games.sh --changed    # what this branch touches, short soaks: pr-check's suite
scripts/check-games.sh              # every case, the whole soaks: the heavy run's suite
scripts/check-games.sh --fast       # every case but the heavy ones

scripts/check-games.sh --list
scripts/check-games.sh --uncovered  # rules no case checks, those checked by hand, games without a fresh boot
tools/regress.py --update CASE...   # approve pictures as goldens, after looking at them: commit tests/golden/
```

**Goldens by hash (#147).** Approving a picture (`--update`) puts it in
the store beside the repository, named by the hash of its pixels, and
writes that hash to `tests/golden/<cases file>.json`: commit it with the
change. A run compares each picture's hash with the file's, and opens the
stored picture only to show what differs (or for a case with a
`golden_tol`, `golden_frac` or `golden_mask`). Two branches can approve
different pictures for one case without failing each other: each has its
own hash, both pictures are in the store, and merging the second branch
is a plain conflict on that picture's line, settled by running the case
and approving again. (Until Dec 15, 2026 the pictures were one folder,
`../test-data/golden/`, changed in place by whichever branch approved
first: 3 whole runs in a week failed on another branch's pictures.) That
folder is left as it was. **A branch cut before the move**, once it has
`retrods` in: `tools/regress.py --import-goldens CASE...` brings the
pictures it approved there across as they are, for the cases it names
(the ones it changed or added, nothing else); commit `tests/golden/`.
`--prune` takes cases that are gone out of the hash files.

Cases run side by side (`-j N`, the cores less one by default; each in a
folder of its own, the report in the cases' order). `--changed` picks the
games by `tools/regress_changed.py`: a game's own sources, rules page,
cases, checks and harness commands run that game; shared code
(`src/game.c`, `ui.c`, `library.c` ...) and the Makefile run [the short
set](#the-short-set-215); the cores' patches and pins, `src/emu.c` and the
suite's own shared parts run every game (`EVERY`, with why beside it); a
case file that is no game's (`GROUPS`: the app's, the game page's,
RetroAchievements') its own cases; a test tool no game runs (`TOOLS`: the
update mock, the stand-in Xbox disc, the RetroAchievements mock) the cases
that use it; the pause menu (`src/pause_menu.c`, #103) the cases that
may open it (their scripts press HOME, touch the screens or press SELECT
with START) and each game's fresh boot and soak (`menu_cases`, games:
`menu`); the wiki, the docs, the translations' sources (`.pot`, `.po`),
the Android build and the scripts the suite doesn't use run nothing. What a
change names adds up: shared code with a game's file runs the short set and
that game.
`--soaks short|full`: a soak's first seconds (300 ticks of the same
seeded script; FF6's battles a tenth as long), or the whole of it; short is
the default for a `--changed` run, full for every other.

**Heavy cases (#147).** A case marked `"heavy": true` runs in the heavy
run, by name, and in a `--changed` run only when the change names it: its
game's own files, the pause menu's cases, a test tool's. (The app's own
heavy cases, `app-game-switch` and its like, are filed under Super Mario
World but aren't its file's: a change to that game leaves them to the heavy
run too.) The soaks and FF6's longest checks have the mark; a fresh
boot never does (`tools/suite_check.py` fails on one: every check runs
the fresh boots).

**When each runs (#147):** a build goes to the Duo from a clean tree, with
no suite run asked for, then the session's own Duo run; the one check runs
once, before the pull request; the heavy run on `retrods` after the merge
and before a release. (The owner, Dec 11, 2026: the full run before every
Duo build, about 12 minutes when shared code changed, was mostly thrown
away; Dec 15: the quick one before every build was too. Measured, the
whole suite ran 5.1 times an issue, and by the sessions' accounts caught
no regression outside a branch's own area.)

A game whose ROM isn't here is skipped (and said so); a case whose state is
missing fails. ROMs are looked for in `$RETRODS_ROMS`, beside the repo, then
in the home folder, and nowhere else.

### The short set (#215)

What a change to shared code runs (the owner, Dec 22, 2026): the app's own
cases, the game page's, RetroAchievements', and `<game>-fresh-boot` for each
game, without the heavy ones, and three cases of a game's own
(`SHORT_CASES`: touches reach a second screen, covers are drawn on the game
screen, a state brings its second screen back; each the quickest that
failed on a fault planted there); 95 cases when it was made, of 274. Of the 45
merges before it, 42 had run every game, 7 to 18 minutes each. **What it
gives up:** a deep break in one game (its map, a menu page, a cover) from a
change to shared code shows in the heavy run, about 30 minutes after the
merge, not before the pull request; while working, run the game's own cases
(`scripts/check-games.sh sm`) when the change is likely to reach one.

## Before a pull request

`scripts/pr-check.sh` in the worktree, once, after the owner's Duo
feedback is in. What it runs:

- the scripts' self-tests, `tools/suite_check.py`, no game data in the
  branch, the desktop build, the mapping kit's self-test (it runs the
  harness, so it comes after the build and is left out when that fails,
  #228; it asks Ghidra, 50 seconds, only when the branch changes that part:
  `tools/regress_changed.py ghidra`), ES-DE's files, the sound queue's rate,
  the translations;
- **the suite, once**: `check-games.sh --changed`, what the branch touches
  (`tools/regress_changed.py` decides), with short soaks, and without the
  heavy cases the change doesn't name;
- **the desktop Android build** (`tools/androidtest/`) when the branch
  changes Android-side code (its `ANDROID` list and the sources with an
  `#ifdef __ANDROID__`, #82): "androidtest: skipped (no Android changes)"
  on the Host: line otherwise. It is built plain and under the sanitizers
  and **run for a moment** (`tools/androidtest/smoke.sh`, #120: the game
  list, Settings, a game, its pause menu, quit, with the GPU's renderer and
  the software one): a crash or a sanitizer's report fails the check. Only
  built, it crashed as the game list opened for days and nothing saw it.

Not the whole theme check: when the branch changes what the check draws
it says so, and the session runs `tools/theme_check.py --pages` on the
pages it changed. The pull request says which pictures were looked at.

`tools/suite_check.py` (#99) fails, naming what's missing, when a game or
a page RetroDS draws is outside the suite's patterns, and warns about a
file under `src/` or `tools/` on no list: a new game follows [Adding a game to the
suite](#adding-a-game-to-the-suite).

It prints the pull request template's **Host:** line, with what the suite
ran ("check-games, changed: sm ff6: ..., soaks: short", "check-games, the
short set: ..., 182 cases left to the heavy run" or "check-games, every
game: ...") and its time; paste it. `--no-games` only with the reason in the
pull request.

**One check at a time on the PC (#145).** A second `scripts/pr-check.sh`,
in any worktree, waits for the first to end (the wait isn't counted in its
time): two side by side took half as long again each, and soaks hit their
time limit. The heavy run doesn't take a turn.

### The budget

**The check takes under 5 minutes on an idle PC** (the owner, Dec 15,
2026), and prints its time beside the budget. When it's over on an idle
PC it lists its slowest cases: those get `"heavy": true` in
`tests/regress/<game>.json`, in that pull request or the next (not a fresh
boot). No new rule, list or option is added to bring the time down: the
mark is the one knob. A new picture of a page an existing case already
opens goes into that case, not a new one: the suite's time is its cases'.

## The heavy run

`scripts/pr-check.sh --full`: every case whatever changed, with the whole
soaks under the sanitizers, the theme check in all 14 combinations and
the desktop Android build. **Before a release** (#94), on the release
commit, always (`docs/RELEASING.md`).

**After each merge** (#147: the merge lands first, the heavy run follows):
`scripts/heavy-run.sh` starts it in the main checkout, on `retrods`, and
returns at once; the workspace's `/retrods-merge` does that once the merge
is pulled. Nobody waits on it: it runs in the background at low priority,
on half the threads, takes no turn among the pull requests' checks, and
has four times the time limits (it stands still while a check has the
PC). Merges close together share one run, on the newest commit: starting
it again stops the one going. Its result is kept in the main checkout's
`build/heavy-run/` (`result.txt`, `log.txt`):

```sh
scripts/heavy-run.sh status    # passed, FAILED (its cases, its log) or running; scripts/status.sh shows the same
scripts/heavy-run.sh failed    # the failing cases, one a line
```

**The heavy run excuses nothing (#210):** any failing case makes it FAILED,
with its cases listed, however many runs it has failed in. (It is
`pr-check.sh --full`, and it once read its own last result as a branch's
check does: a failure was said once, then "passed" from the next run on.)
Before anything else it links the built cores into its checkout
(`scripts/build-cores.sh link`), and when one isn't built it stops and
names it, rather than fail that console's cases one by one.

A failure doesn't stop anyone: `scripts/status.sh` (and `/retrods-status`)
says it, and a session or the coordinator files it. **A case that fails
on `retrods` too** isn't a branch's to fix: `scripts/pr-check.sh` reads the
kept result, reports the case as "fails on retrods too", and doesn't fail
the branch's check when those are its only failures (three sessions spent
3 to 16 minutes each on Dec 14, 2026 finding that out by hand).

**On the whole PC** (the owner, Dec 10, 2026): builds use
`make -j"$(nproc)"`, runners take `-j/--jobs` (the cores less one by
default), independent cases run side by side, the longest first. A day
was lost merging two pull requests while the suite ran on one core and
repeated itself. Anything that must run one thing at a time says why in a
`serial:` comment (`tools/duo_run.py`: one Duo).

## look

```sh
scripts/look.sh sm crateria-ship "60 TAP:top:0.78,0.93; 90 SHOT:samus"
scripts/look.sh yi harness-1-1-bubble "380 SHEET:toadies,500,8" --screen both
scripts/look.sh sotn fresh "5 UNTIL:8003C734=08,press=START,every=60,max=12000; +60 SHOT:files"
scripts/look.sh smw harness-all-exits-overworld --set smw_backdrop=black --set smw_panels=cream
```

`GAME STATE [SCRIPT]`: a game's tag, a state's name in its test data (or
`fresh`: power on with no state and no save), and the app's input script,
inline with `;` or a file. The pictures (in `build/look/`, or `--out`) show
the Duo as held: the top screen above the bottom at their real sizes, the
25 mm between them. `tools/look.py --help` has every option.

**The rule for every session: after a change, run `look` on the scenarios it
touches, open the pictures, and write down what you expected and what you
saw.** Not done until that's written. (Look at the full picture, not a
thumbnail: a notice across the game screen's bottom was once approved into
two goldens from a contact sheet.)

### Script lines

Each line is `TICK WHAT`. A tick is one turn of the app's loop: one game
frame while no menu is open. `+N` means N ticks after the line before.

| | |
|---|---|
| `A`, `B+UP`, `START`, `-` | buttons held from then on (`-` lets go; a button pressed twice needs one between) |
| `TAP:top:x,y` `TAP:bottom:x,y` | a tap on that screen, at fractions of it (0 to 1) |
| `SWIPE:top:x0,y0,x1,y1` | a swipe (down, four moves a tick apart, up) |
| `PINCH:top:x,y,span0,span1` | two fingers round a point, from one span to another |
| `PTR:kind,screen,x,y[,span]` | one recorded touch event in the screen's pixels (replays) |
| `SYSTEM_TEXT` | from here a note (a bug report's) is typed in the system's own text box, as without a script: on the Duo a run can then type into it with `adb shell input text` (a script's keys and `TEXT:` lines reach RetroDS's own boxes only) |
| `RA_NOTE` | a RetroAchievements notice for a test, and a log line saying which screen it is drawn on (`script: RA_NOTE: on screen N (the game's screen is M)`); `RA_NOTE:unlock`, `:game`, `:done`, `:note` each kind with the loaded set's data (below: the unlock is `RETRODS_RA_NOTE_ID`'s, else `RETRODS_RA_UNLOCKED`'s first; `:done` a subset's with `RETRODS_RA_NOTE_SET`, its id) |
| `THEME:light-teal` | Light/dark mode and Color for what's drawn from here, as Settings puts them to use, not kept (the theme check) |
| `SHOT:name` | a picture of both screens |
| `SHEET:name,TO,STEP` | (look, cases) a frame sheet: a picture every STEP ticks until TO, on one page |
| `LOAD:state` | load a state |
| `UNTIL:ADDR=VAL,...[,press=BUTTONS,every=N,max=N]` | wait until the game's memory has those bytes (CPU addresses, hex), every later line that much later; `press=` taps those buttons every N ticks meanwhile: a boot without counting frames |
| `PEEK:ADDR,N` | write N bytes of the game's memory to the log (`script: peek 7E0998: 08 00`) |
| `QUIT` | leave |

The same lines run on the Duo (`scripts/duo-run.sh`): touches name the
screen, not a place in a window.

**RetroAchievements offline** (#84): `RETRODS_RA_OFFLINE=SET.json` makes the
app answer RetroAchievements' server itself (`ra.c`: nothing is sent
anywhere): a made-up player signs in, the game's set is the file (the
server's achievementsets answer), `RETRODS_RA_UNLOCKED` (ids, most recent
first) are unlocked already, badges are read from `RETRODS_RA_BADGES` and
none downloaded; `RETRODS_RA_HOLD=1` keeps a notice up, fully in, for a
picture; `RETRODS_RA_SIGNED_OUT=1` refuses the sign-in. A case's
`"ra_offline": true` (or `"signed_out"`) and the theme check's runs use it
with Super Metroid's real set, its base set and Bonus subset
(`../test-data/retroachievements/sm-2026-12-03.json`, its badges in
`badges/`: `tools/games.py`'s `ra_offline_env`), on any game. The
achievements page logs its state (`ra: page: set 1 of 2 (Super Metroid),
all, sorted by set: 69 shown, 4620 selected`, `ra: page: 343 selected`)
for cases to check. On the Duo, `scripts/duo-run.sh ... --ra-offline` (or
`--ra-signed-out`) pushes the same set and badges into the run's folder and
sets the variables through `.testrun` (a line `RETRODS_NAME=value` there
sets that variable for the run): the owner's account isn't used.

**The pages with no controller or server on the PC** (#157):
`RETRODS_MAPPER_TEST=1` lets Map Buttons run with no controller (a script's
buttons are taken as a stand-in controller's: the D-pad a hat, the stick an
axis, the rest buttons; nothing is kept, the mapping is logged), and
`RETRODS_UPDATE_TEST=downloading` (or `installing`) shows an update found
(by the stand-in server) as downloading, half done, or installing:
nothing is downloaded. Never script Update now on the PC: the Linux updater
would unpack the release over the build. The update screen logs its
scrolls and actions (`updates: What's new scrolled to 270 of 900 (D-pad)`,
`updates: Later`), the folder picker where it opens and what's chosen
(`folder picker: chose ...`). A setting `touch_device` naming a path that
isn't there gives a run a touch panel (what the Duo shows: Skip this
button, "Tap to keep it as it is").

**Settings and Help growing out of the dock** (#170): only with
`game_start_animation_test` on in a scripted run (`app-dock-grow`), so
every other case's first picture after START or SELECT is the panel.

**Blow on the cartridge** (#268): with `game_start_animation_test` on, by its
code on a Super Nintendo game's page, or `RETRODS_BLOW=1` (the die falls
right; the rest still counts: played before, not twice in a day, not from a
frontend), and 3D to draw it with (`SDL_RENDER_DRIVER=opengles2`). The desktop
has no microphone: `RETRODS_BLOW_MIC` gives it a made-up one: `allowed`,
`asks` (the question answered yes) or `refuses`, then what it hears,
`blow@2` or `talk@0.5` (seconds after it opens). `app-blow*`; the listening
itself is `make test-mic`, its rules `tools/mic_check.py`.

## A case

```json
{"id": "sm-item-switch", "rules": ["SM-10"],
 "expect": "On the equipment page a tap on MORPHING BALL switches it off: its name greyed ...",
 "state": "duo-auto-latest",
 "script": ["60 TAP:top:0.78,0.93", "90 PEEK:7E09A2,2", "91 SHOT:on", "92 TAP:top:0.74,0.39", "120 PEEK:7E09A2,2", "121 SHOT:off"],
 "checks": [{"type": "log", "what": "on, then off, in the game's memory", "match": "peek 7E09A2: 04 00\\n(.*\\n)*.*peek 7E09A2: 00 00"}]}
```

Every case has an `id`, the `rules` it checks and `expect`: what should be
seen, in words (the report prints it beside the pictures, and it's what a
picture is judged against before it's approved). Then one of three kinds:

- **app** (the default): `state` (a name in the game's test data; left out:
  a fresh boot), `save`, `settings` (as `retrods.cfg`'s), `script`. With
  `"state": "list"`, `"more_games": true` puts the other games' ROMs, where
  found, in the game list too (#109: a list long enough to jump down);
  `"folders": {"dreamcast": ["dc"]}` makes more folders beside the run's ROM
  folder, each with those games linked in (a setting names one as
  `"{work}/dreamcast"`: a system's own games folder, #196);
  `"form": "chd"` runs the game's disc as a `.chd` (`games.form`: made by
  chdman from the disc the first time, into the game's test data,
  `formats/`; a `before` start stays on the disc itself, #195);
  `"test_rom": "NAME.sfc"` plays a made-up Super Nintendo ROM of that name,
  a game RetroDS doesn't know (`tools/test_rom.py`, #208), `"test_logo"`
  (`"own"` or `"scraped"`) with a made-up logo for it, `"blank"` with a
  blank one an older RetroDS made, `"own-blank"` with a blank one of the
  player's; `"test_patch"`
  (`"title"` or `"stops"`) puts a made-up patch beside the run's link to a
  real game's ROM; `"no_logo_cache": true` makes the logos in the run itself.
  `"fill_games": N` adds N placeholder games ("Test game 01"..., small
  files no game knows: listed with `show_all=1`), a list longer than the
  screen (#140: the dock over the games). A picture of the list logs where
  the selected game and the last row are against the dock (`list: ...`).
  `"list_games": {"snes": 5, "psx": ["Name (USA)"], "dc": 60}` makes games
  of each system for the list, so many or by name (`tools/list_games.py`,
  #194: the tabs, the letters down a long one).
  `"fill_discs": {"form": "gdi", "n": 300}` makes that many made-up
  Dreamcast discs (or `"chd"`, by chdman: a few) in the Dreamcast folder
  chosen, the same files for a `before` start and the case's own, so a
  case sees what the second start reads again (`tools/dc_disc.py`; the scan
  logs it: `library: read for it: ...`, #192).
  `"fill_discs": {"sets": [...]}` makes games on more than one disc
  instead, with VMU cards and states beside or under each disc's name
  (`dc_disc.make_sets` says how one is written), whose program keeps
  asking the drive what's in it (`PEEK:8C020124,8` is the header it read);
  after the run the log says which cards are as they were and where each
  made-up state is (`made card:`, `made state:`, #259). `"mock": "no-answer"`:
  nothing on the network answers (a `curl` of the run's own).
  `"made_files": {"games/Disc %d/Disc %d.gdi": 3}` makes empty files in the
  run's own folder (each `%d` the file's number), which `env` names as
  `{work}`, and `RETRODS_TEST_FOLDER_COUNT=snes|psx|dc|xbox` has the desktop's
  folder picker count that system's games (#260).
  `"mock": "update"` starts `tools/update_mock.py` answering as GitHub with
  a newer release (`"mock_notes"`: its release notes, a file, `{repo}/...`),
  and `"paced": true` runs at the game's own speed, for what another thread
  answers (#157). Each stand-in server takes a free port itself and says which
  on its first line (`theme_check.start_server`). A VMU Pro on the network is
  `tools/vmupro_mock.py`, each on a loopback address of its own, run by the
  check `vmupronet` (`dc-vmu-network`, #290). `env` takes `{repo}`, `{data}` and `{out}` as harness
  cases do. Every
  `SHOT` is compared with its golden, by hash, exactly (`golden`: only those names;
  `golden_tol`, `golden_frac`, `golden_mask` to allow for something). Its
  `checks`: `log` / `no_log` (a regular expression over the app's log:
  `^write ` is any write to the game), `same` / `differs` (two pictures or
  parts: `{"shot", "screen": "top"|"bottom", "rect"}`), `memory` (the
  game-switch case's, [Leaks and memory](#leaks-and-memory)), `pixels`,
  `uniform`, and `cover`: what RetroDS draws over a part of the game's
  picture (Super Metroid's mini-map rectangles, FF6's party list, Yoshi's
  Island's map cover) lies on the thing it's for and nowhere else. The case
  runs a second time with `RETRODS_NO_COVERS=1` (nothing drawn over the
  game); where the two pictures of the game's screen differ is the cover,
  and it must stay inside `inside` (the game's own things, boxes
  `[x0, y0, x1, y1]` in the game's pixels) or over black, where the game
  shows nothing (`"strict": true`: not there either; `allow`: the slack in
  game pixels, 0.5 for the scaled picture's blended edge). It says how far
  out the cover reaches on each side, in screen and game pixels, and fails
  when no cover was up. Every case that shows a cover gets one. And
  `run_ahead` (#135; look's, the suite's and duo-run's runs ask for none
  unless their settings give one, so their pictures are the real frame's;
  `"run_ahead": null` leaves the app's default, 2): the case runs a second
  time with `run_ahead` at
  `frames` (2); in every picture the second screen (`"second"`: top or
  bottom) must be pixel for pixel the first run's, and the game's screen
  ahead in at least one (`"game": "leads"`, or nothing was checked) or, in
  a place where the game holds the real frame, the same too (`"game":
  "same"`). `"soak": {"ticks": 2500, "seed": 7}` adds seeded random taps,
  swipes and pad presses, run under the address and undefined-behaviour
  sanitizers (`make app-asan`), leaks reported at exit ([Leaks and
  memory](#leaks-and-memory)). `"fresh_boot": true` marks the game's
  power-on case (every game has one); `"sanitize": true` runs a case under
  the sanitizers without a soak (the fresh boots do: a read past a buffer
  crashes on the Duo and does nothing here without them, issue #29). `"heavy": true` leaves it to the heavy run ([Heavy cases](#running)).
  `"switch": {"rounds": 30, "play": 120}` (with `"state": "list"` and
  `"more_games": "all"`, every game here in the list) opens each game from
  the list, plays it that many ticks, closes it through the pause menu and
  takes the next, round after round; the `memory` check reads the memory
  the app logs after each close ([Leaks and memory](#leaks-and-memory)).
- **harness**: `"harness": [lines]` (`{data}` the game's test data, `{out}`
  the case's folder), `expect_log` and `never_log` (regular expressions),
  `"sanitize": true` for the sanitizers' harness. A detector that prints a
  line when RetroDS's page and the game's own text or picture disagree fits
  here: `never_log` its line.
- **check**: `"check": "smmap"`: one of `tools/check_games.py`'s checks;
  each line it reports must be ok (`only`: a pattern for the lines this
  case is about). A new comparison written in Python goes there as a
  function, and into a case here. A long check over a table of rows can be
  split into cases that run side by side (#106): `"part": [k, n]` on each,
  k from 1 to n, and its function takes its share with `check_part()`
  (every n-th row from the k-th); `tools/suite_check.py` fails if a part is
  missing or the function doesn't take its share. FF6's staged battles run
  as `ff6-check-cases-1` to `5`, about 35 s each (one case, 263 s, set the
  check's length).

`"by_hand": {"RULE": "why"}` at the top of a game's file lists rules that
can't be checked on the PC (they're listed by `--uncovered`, apart).

**The Dreamcast's cases** (`scripts/check-games.sh dc`, `tests/regress/dc.json`):
every Dreamcast game has the same second screen, its VMU, so there's one tag,
`dc`, tested with Resident Evil Code: Veronica (USA), disc 1's `.gdi` in
`../dreamcast gdi/`; its states are in `../test-data/dreamcast/code-veronica/`.
The core is Flycast (`scripts/build-cores.sh`, linked as
`build/host/flycast_libretro.so`), which draws with the graphics chip, in a
context of its own; run-ahead and rewind are off. Cases about the list and
sets of discs use made-up discs (`fill_discs`, `tools/dc_disc.py`): no real
disc is needed to add one. Its page's rules: `docs/games/dreamcast.md`.

### Adding one

1. The rule first (`docs/games/<game>.md`), if it's new.
2. Find the scenario with `look`: the state, the script, the picture.
3. Write the case with what you expect, in words.
4. Run it (`tools/regress.py ID`), open `build/regress/index.html`, look at
   each picture at full size against `expect`.
5. `tools/regress.py --update ID`. Run it twice more: it must pass both.

A test state comes from the harness (`save`), from the app
(`HOME+R`), from the Duo (`scripts/install-duo.sh` backs the owner's up
into `../test-data/duo-backups/`), or from a bug report (`tools/replay.py`).

## Adding a game to the suite

The code side of a new game (its module: its row of the table, its hooks)
is [`docs/ARCHITECTURE.md`, Adding or changing a game](ARCHITECTURE.md#adding-or-changing-a-game).
This is the suite's side. A new game follows the suite's patterns from its first pull request: its
cases run side by side, `--changed` picks it from its own files, its soak
is short on a pull request and whole before a release, its pages are in
the theme check. `tools/suite_check.py` checks each step below and fails,
naming what's missing, so nothing depends on remembering them
(`scripts/pr-check.sh` runs it; `tools/suite_check.py test` makes each
failure on purpose and sees it found). Yoshi's Island as the example:

1. **The table.** Its row in `tools/games.py`'s `GAMES`: tag, name, ROM,
   test data folder, rules page, rule prefix, system (one of
   `src/system.c`'s), `check_games.py`'s option:
   `"yi": ("Yoshi's Island", ["Super Mario World 2*Yoshi*(USA).sfc"], "yoshis-island", "yoshis-island.md", "YI", "snes", "--yi")`.
2. **Its rules page**, `docs/games/yoshis-island.md`, each rule
   `**YI-1. Title.**` (a rules page with no game in the table fails).
3. **Help's Supported Games list** names it: its module's `helpTitle`
   and `help` (its row at the end of `src/game_yi.c`, listed in
   `src/modules.c`'s table). Each of the suite's games is on the list, and
   nothing else but the game another app plays (`src/library.c`'s
   `playedElsewhere`).
4. **Its files** on `tools/regress_changed.py`'s lists, so `--changed`
   runs it from them: `OWN["yi"]` has `src/yi.[ch]`, `src/game_yi.c`, the
   rules page, `tests/regress/yi.json`, `tools/yi_*.py`, its checks
   (`tools/checks_yi.py`, its table `CHECKS` taken up by
   `tools/check_games.py`) and its commands in the harness
   (`tools/harness_yi.c`, a `HarnessGame` listed in
   `tools/retrods-harness.c`; both optional). Every file
   under `src/` and `tools/` is on one list: a game's `OWN`, `SHARED`
   (the app's own code: a change to it runs [the short
   set](#the-short-set-215), so a game's fresh boot is named
   `<game>-fresh-boot`), `EVERY` (every game's cases stand on it),
   `GROUPS` (the app's cases' own and the like), `NO_EFFECT` (nothing a
   case runs) or `TOOLS` (a test tool: the cases that use it); the check
   warns about one that isn't. One a second game uses is on both games'
   lists (`src/disc.c`). A game's `src/game_<x>.c` is always its own; a change to it also runs the case that pictures Help's
   Supported Games list (`HELP_CASES`: its module's line is in that file).
5. **Its cases**, `tests/regress/yi.json` with `"game": "yi"`: every rule
   that isn't retired named by a case's `rules`, or on the file's
   `by_hand` with why (`YI-10`, `YI-24`); a fresh boot (`yi-fresh-boot`:
   `"fresh_boot": true`, `"sanitize": true`).
6. **Its page under a CRT shader**, `yi-shader-page` (#238): `"settings":
   {"shader": "crt-gdv-mini"}`, `"env": {"SDL_RENDER_DRIVER": "opengles2"}`,
   the page open, and two checks of the log: a `log` for
   `^shader: the second screen's page: 224 lines in ` (its own number) and a
   `no_log` for `is plain`, which the log says of a page that gives no lines
   (`docs/ARCHITECTURE.md`, Adding a game, step 3). No golden (each GPU
   rounds its own way), and not `"heavy"`, or no pull request would run it.
   A game no shader goes over is named in `suite_check.py`'s
   `NO_PAGE_SHADER` with why: the Dreamcast's VMU is the only one.
7. **Its soak**: `yi-soak`, `"soak": {"ticks": 2500, "seed": 7}`,
   `"heavy": true`. A branch's check runs its first 300 ticks (`short_ticks`
   to change that) when the branch changes the game's own files, the heavy run all of it, so `ticks` must be
   more than the short length. A soak written as a check
   (`tools/checks_ff6.py`'s `ff6soak`) reads `RETRODS_SOAKS` for its two
   lengths and is on `tools/regress.py`'s `SOAK_CHECKS`.
8. **Its pages.** A page RetroDS draws for it (a Settings tile, a pause
   menu page, a Help tab, an integration, a pause menu layout) is a run's
   page in `tools/theme_check.py`'s `RUNS`, described as the source names
   it ("Settings > NAME", "the NAME page", "Help: NAME", "Settings >
   Integrations, NAME chosen", "NAME:") with its `MARKS`. Its settings on
   the This game page are drawn by the same code as Super Mario World's
   (`pause-this-game`).
9. **Run it.** `scripts/check-games.sh yi` twice: it must pass both. Its
   cases' times are recorded (`build/regress-times.json`, read from every
   worktree) for the longest-first order; a case with none is a warning.
10. **On every core.** A new script or runner takes `-j/--jobs` (the cores
   less one by default) and builds with `make -j"$(nproc)"`; one that must
   run one thing at a time says why in a `serial:` comment
   (`tools/duo_run.py`: one Duo). The check warns about any other.

## The theme check

```sh
tools/theme_check.py                      # every page in all 14 combinations: about 5 minutes (host)
tools/theme_check.py --pages 'pause-*' --combos dark-red,light-teal
tools/theme_check.py --list               # the pages and what opens each
tools/theme_check.py test                 # its self-test
```

Every UI page RetroDS draws (the game list as a grid and as names,
Settings and each category, Help, the update notice, the pause menu in
Compact and Gallery with every tab, a confirmation in amber, the This
game / All games bar, cheats, the screenshot card, the app's notice,
RetroAchievements' notices and list) is opened by script through `look`,
once per page, and pictured in each combination of Light/dark mode
(`theme`) and Color (`accent`), switched live by the script's
`THEME:dark-red` line as Settings puts them to use (#87: one start per page,
not fourteen).
With `RETRODS_THEME_AUDIT` set the app writes, beside each picture, what
that frame drew that the theme decides (text, icons, keys, panels, fills,
with their rect and colour: `ui.c`'s `audit_add`), and the check measures
each against the picture's own pixels:

- **selected:** a selected (or amber) key's face differs from every plain
  key's on its screen (25 in CIELAB).
- **fixed colours:** a surface the same in light and dark, or a coloured
  one the same in all seven colours (the theme's own amber and the red of
  Close RetroDS aside).
- **the page is there:** each page names a piece of its text (`MARKS`); a
  page that didn't open, or a notice already gone, fails.

A run in a colour of its own (`"fixed_accent": "green"`: NFL 2K5's tile and
its start's pages, in RetroDX's green whatever the player's Color, the
owner's, #128) is pictured in that colour in each theme only; the
seven-colours rule then has nothing to compare.

**NFL 2K5 (#128) on the PC:** a setting `rom_dir_xbox={xbox}` gives the run
an Xbox folder of its own with a stand-in disc (`tools/xbox_disc.py`: only
what RetroDS reads, NFL 2K5's title ID, no game data). RetroDX isn't
there, so it's stood in for: `RETRODS_TEST_RETRODX="version installedAt"`
(`"0 0"`: not installed), `RETRODS_TEST_RETRODX_PLAYED=ms` closes it
so long after it came to the front (the closing, #277), `RETRODS_TEST_RETRODX_SETUP` its answer to the
setup (RetrodxBridge's fields joined by `|`; default applied, 3x),
`RETRODS_DEVICE="maker|model|chip"` the device, `RETRODS_TEST_XBOX_STYLE=1/0`
the Duo's controller style. Nothing is downloaded; every request is
logged (`retrodx: request ...`), and the `app-retrodx-*` cases check them.
A Duo run with `--env RETRODS_TEST_RETRODX=...` has the same stand-in: the RetroDX on
the Duo is never opened (without it, a started NFL 2K5 opens the real one).

The 14 pictures of each page, side by side, are in
`build/themes/sheets/<page>.png`, the findings in `build/themes/report.txt`.
Findings the owner left for an issue to fix are in
`tests/theme-known.json` under that issue: reported, not failing; any other
finding fails the run, and one no longer found is reported, to take off
the list. The whole check is the heavy run's (`scripts/pr-check.sh --full`, about 5 minutes); while working, `--pages NAME,NAME` runs the pages a branch changed in seconds (`--list` names them), and `scripts/pr-check.sh` says when the branch changes what the check draws (`tools/regress_changed.py`'s `UI` list). It needs Super Mario World
(USA); the other games, where found, fill the game list. The screenshot
card stands for the clip card (clips are Android only).

## The harness, and the app by hand

- The harness (`build/host/retrods-harness CORE ROM OUTDIR SCRIPT`, commands
  at the top of `tools/retrods-harness.c`, a game's own at the top of
  `tools/harness_<game>.c`) runs two copies of the core frame
  by frame: `load/save`, `wait`, `hold`, `tap`, `shot`, `peek`, `poke`,
  `dumpram`, `copy`, `mapcap` (a capture on copy B, timed), `bench`,
  `runahead` (#135: the real frame with run-ahead at 1 and 2 against
  none, memory, video memory, picture, every sample of sound and the
  state at the end; then the frames from a press to its picture). SNES
  addresses are written as the CPU sees them (`7E0998`). `RETRODS_SAVE`
  gives copy A a battery save (copied into OUTDIR first).
- Test states and saves live outside the repo, in
  `~/projects/snes-ds/test-data/<game>/` (Super Metroid:
  `crateria-ship.state`, playing at the ship, and
  `crateria-pause-map.state`; A Link to the Past: `harness-*`, made in the
  harness). Never delete them; copy new ones from the
  Duo there. The app loads one from a script line `TICK LOAD:path`, and
  `RETRODS_SCREENS=1920x1080,1280x960` (with `RETRODS_WINDOW=1920x2040`)
  stands in for the Duo's two screens.
- With no ROM arguments `scripts/check-games.sh` runs the suite (above);
  with ROMs named it runs the older checks alone, as below. `--core`
  picks the bsnes to run them with.
- **The second screens' regression check:** `scripts/check-games.sh
  --alttp ROM --sm ROM --ff6 ROM` (`tools/check_games.py`, about 30 s on the host;
  FF6's: the party screen against the game's menu, every battle command's
  menu and list, taps that act)
  builds the harness and compares both games' second screens with the
  games' own screens and the Python references: ALttP's items screen,
  dungeon map, Link's marker, the GPU map pieces (with the owner's seen
  record, `test-data/a-link-to-the-past/duo-seen-2026-11-23.alttp1`),
  the writes; Super Metroid's map, SAMUS page and item switches. Run it
  before merging anything that touches a second screen; `--only NAME`
  for one check, `--out DIR` to keep the pictures.
- **RetroAchievements without the server:** `check-games.sh --sotn CUE`
  (with any SNES ROM) runs `rahash` (each game's hash against this
  script's own rcheevos-style hash), `ramap` (memory as achievements
  address it against the game's) and `raunlock` (rcheevos' client on an
  offline server with RetroDS's check sets, `tools/ra/*-check.json`:
  each achievement unlocks the frame after its memory changes) and
  `raset` (the real sets, fetched once with the owner's account into
  `test-data/retroachievements/`: all loaded, none disabled, the expected
  unlocks between test states). The
  harness's `ra hash`, `ra peek`, `ra load PATCH`, `ra list` do the same
  by hand. Never real credentials or tokens in tests or logs.
- Finding where a game keeps something, from the harness's snapshots of
  memory: `tools/ramkit.py`, [`docs/MAPPING.md`](MAPPING.md).
- The app runs headless: `SDL_VIDEODRIVER=offscreen SDL_AUDIODRIVER=dummy
  SDL_RENDER_DRIVER=software RETRODS_WINDOW=1024x1536 build/host/retrods
  --rom-dir=DIR --state-dir=DIR --save_dir=DIR --quick_bar_hint=0
  --input-script=SCRIPT [ROM]` (script lines `TICK BUTTONS`, buttons `A B X
  Y START SELECT HOME L R L2 R2 L3`, `HOME+R` save state, `HOME+L` load,
  `L2` held rewinds; `TICK SHOT:file.bmp`, `TICK TAP:x,y` as fractions of
  the window, `TICK TEXT:words_with_underscores` typed and Enter, `TICK
  QUIT`; `TICK -` lets go of every button, so a button pressed twice needs
  one between). SteamGridDB on the desktop: `--steamgriddb=1` and a key in
  `<state_dir>/steamgriddb/key.cfg` (`key = ...`, mode 600; never commit
  it). **Always pass `--save_dir` in a scratch folder:**
  by default battery saves go beside the ROM, and a test once created a
  save file in the owner's ROM folder.
- Verify visual changes by rendering screenshots and looking at them before
  sending a build.
- Results that depend on where they were measured (fps, timings) are
  always tagged **host** or **device**.

## Why runs repeat exactly

`look` and the suite run the app with `RETRODS_SYNC=1`:

- logos, map captures and Yoshi's Island's art are made inline or waited
  for, not on threads that finish when they finish;
- the clock that slides, glides and blinks run on (`ui_clock`) goes on one
  game frame a tick, however fast the machine runs; anything else timed in
  the UI (a delay before something is sent, a value looked at again every
  few seconds) goes on it too (`ui_clock_ms`): on `SDL_GetTicks` a case
  passes on an idle PC and fails on a busy one (#141);
- bsnes's power-on memory isn't random;
- each run has scratch folders of its own (settings, states, saves, the ROM
  linked in: the app carries a save beside a ROM over into its save folder,
  so a "fresh" boot beside the owner's ROM wasn't).

They also run as fast as the machine goes and draw only the frames that
matter (the 120 ticks into each picture, and round each input): the second
screens' animations advance as they're drawn. `--every-frame` draws all of
them; `--paced` runs at the game's speed.

What this doesn't cover is what only the device has: real touch panels, two
displays' timing, 120 Hz, the sound, the heat. Those are the Duo runs.

## Leaks and memory

Issue #166. Three checks, on the PC and on the Duo:

**Leaks (host).** Every run under the sanitizers (the soaks, the fresh
boots, `"sanitize": true` cases, the harness's sanitized checks such as
FF6's) has LeakSanitizer on: memory still allocated at exit that nothing
points to is reported, with the stack that allocated it, and a leak from
RetroDS's own code fails the case. The options come from one place,
`tools/games.py`'s `sanitizer_env`. Two things make the reports usable:

- `tools/lsan_keep.c` (`build/host/lsan-keep.so`, built with `make
  app-asan` and `make tools-asan`) is preloaded into those runs. At exit the
  cores (closed with each game) and the GPU driver (closed by SDL) are
  unloaded, and a leak there reads `<unknown module>`; with it every
  library stays loaded, so each leak names its library. A core copy opened
  again loads a fresh copy of its file, so bsnes still starts from fresh
  globals.
- `tests/lsan.supp` lists the leaks that aren't RetroDS's, each with why:
  Mesa's software rasterizer and NVIDIA's WSL driver at start-up (the PC's
  only), bsnes keeping each cheat code. A RetroDS leak is fixed, never
  added there. To see every leak, suppressed or not:
  `RETRODS_LSAN_ALL=1 tools/regress.py sm-fresh-boot`; for a leak's whole
  stack through code built without frame pointers,
  `RETRODS_ASAN_OPTIONS=fast_unwind_on_malloc=0` (very slow: one case).

The survey that wrote the list (Dec 18, 2026, every game's fresh boot and
whole soak, nothing suppressed and nothing kept loaded): nothing from
RetroDS's code, SDL or SwanStation. With the libraries unloaded more shows
(Mesa's EGL and llvmpipe, about 82 KB at start-up), and **bsnes's cothread
stacks**: libco's `co_create`, 3 of 32 KB for each copy of the core loaded
(4 for Yoshi's Island's Super FX), which bsnes never freed as it was
unloaded. Since #209 it does (`scripts/cores/bsnes-threads.patch`, an
exception in `docs/DECISIONS.md`). LeakSanitizer can't see such a loss with
the core kept loaded: the game-switch case measures it as growth.

**Many games in a row (host).** `app-game-switch` (heavy, about 10
minutes on an idle PC, 25 on a busy one) starts at the game list with every game in it and opens each in
turn, plays it 2 seconds, closes it through the pause menu, 30 rounds of 7
games (210), at a quarter of the Duo's sizes: the PC's software renderer
draws the list slowly at full size, and the sizes don't change what is
kept. After each close the app logs `memory: N MB resident after K game(s)
closed` (`main.c`, on the Duo too); on the PC it first gives the memory
the game freed back to the system (`give_back_memory`), which glibc would
otherwise hold on to, about 200 MB of it. The `memory` check takes each
round's lowest (the games differ), lets 3 rounds settle (caches filling),
and fails when the median of the last five rounds is more than `allow_mb`
(20) over the fourth's: single rounds jump by several MB, and one at the
end doesn't decide it. It prints every round's, so a slow climb shows.
Measured Dec 22, 2026, four runs: +9.6, +13.7, +11.7 and +14.4 MB (the
highest single round +20.2). Before #209's fixes, with the Dreamcast in the
list, +97.5 MB. With 256 KB planted per game opened (Dec 18, 2026, by the
last round alone), +54.4 MB, a failure. What's left levels off: over 60 rounds (420
games) it was 177 MB at first, 180 to 187 MB from the 84th game on, and
181 MB at the last. It comes with the Dreamcast game (without it, +1.3 MB
over 40 rounds): memory that's free but shares its pages with something
small still in use, so the system can't have it back. What's in use
climbs by about 4 KB a game: mostly RetroDS's own cache of drawn text (the
pause menu's clock is a new one each minute), which holds 192 and then
drops the oldest. `app-game-switch-leaks` (heavy) is the same script, 3
rounds, under the sanitizers.

**Memory over time (device).** `scripts/duo-run.sh` reads the app's memory
every minute of a run (`dumpsys meminfo`, TOTAL PSS: what the app costs
the device, its shared pages divided among their users) and reports it
with the frame times: the first and last reading, the range, the change
after the first 5 minutes, and `memory.csv` and `memory.png`, the curve.
`--soak MIN` runs the game's soak case's pad presses for that long (its
taps left out: over half an hour they reach RetroDS's own controls, the
pause menu, a bug report and its share sheet, Close RetroDS). A run longer
than the Duo's screen timeout lengthens it and puts it back (5 minutes into
a soak the screen went off and the game paused), and a run whose app went
to the background fails:

```sh
scripts/duo-run.sh sm duo-auto-latest --soak 30     # a Super Nintendo game
scripts/duo-run.sh sotn duo-auto-2026-11-25-first-save --soak 30
```

A flat curve after the first minutes is the healthy one: PSS rises while
the game, its art and caches load, then moves a few MB either way as
Android trims and the game changes rooms.

## On the Duo

See [`docs/DEVICE.md`](DEVICE.md): `scripts/duo-run.sh` runs a script
inside the app on the Duo and pulls its pictures and frame times,
`scripts/duo-reports.sh` pulls bug reports, and `tools/replay.py` turns one
into a script and a case for the PC. A player makes one with Submit a bug
report: the last row of the pause menu's System page (the ten seconds
before the menu opened; what's pressed in the menu isn't in it), or, for
the app with no game running, Settings > System on the game list (the log,
the settings and the screens' picture: nothing to replay). Cases:
`app-bug-report-pause-menu` (its report is replayed by the `report` check)
and `app-bug-report-game-list` (`"state": "list"` starts the app at its
game list). Runs made by look, the suite and duo-run pass `--update_check=0`:
the game list asks GitHub for the latest release as it opens, and on the
Duo its notice took a script's presses (`app-update-test-build`, the check
`updver`, tests the updater itself against `tools/update_mock.py`).

Results that depend on where they were measured are tagged **host** or
**device**.
