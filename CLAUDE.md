# RetroDS: notes for Claude sessions

RetroDS ("your favourite classics, with the second screen they never had.
Not a Nintendo DS emulator.") was SNES DS until Nov 24, 2026: a fork of
kyannon/gba-ds (GBA DS), now a libretro frontend for Super Nintendo
(bsnes) and PlayStation (SwanStation) games on dual-screen handhelds
(`docs/SCOPE.md`), built for the **Retroid Pocket Duo** on Android
16: bottom screen 4.5" 1280x960 (4:3), top screen 5.5" 1920x1080 (16:9),
both 120 Hz OLED, Qualcomm Q-7790, 8 GB RAM. The game runs on the bottom
screen; the top screen shows a second screen RetroDS draws itself from the
game's cartridge or disc and its memory (Super Metroid, A Link to the
Past, Super Mario World, Symphony of the Night), or the game's logo.

The owner (Joshua) decides what gets built and tests on the device.
Nothing counts as working until it has run on the Duo.

**Status:** M1 (SNES games on one screen) is merged: the emulator is the
libretro bsnes core and GBA DS's GBA-only features are gone. M2 and M3
are merged too (PRs #3 and #4, Nov 24, 2026, after the owner tried them
on the Duo). M2: Super Metroid's second screen,
the game on the screen closer to 4:3 (the Duo's bottom one), overlays
(the bezel) off by default. Its map and SAMUS page are drawn by RetroDS
itself from the ROM and RAM (`src/smmap.c`, the profile's `native`; no
hidden copy runs for Super Metroid): pixel-exact against the game's
pause screen (`tools/sm_map.py`, the harness's `smmap` and `smtoggle`),
scrolled smoothly on the GPU (drag, fling, glide), and tapping an item
on the SAMUS page switches it (the write exception, SM-10); the reserve
mode switch isn't done. M3: A Link to the Past's second screen (`docs/games/a-link-to-the-past.md`,
ALTTP-1 to 14), all drawn by RetroDS: the items screen (tap to select, a
write exception) with the zoom pane; X for the map: outdoors the world
assembled from the game's own ground layer as Link sees it (video RAM, a
core patch; the strips by area boundaries taken during the scroll),
the game's own clouds over the rest with a puffy edge, Link's sprite
walking, the world map's goal markers, pinch and tap zoom over the
whole top screen; in dungeons the dungeon map as the game draws it
(tiles decompressed from the ROM, its background black); the logo in
special areas, at game over and the menus; at the title the sword falls
from the top screen into the game's across the gap between the screens
(`screen_gap_mm`). `game.c`'s two drawn second screens are in
`game_sm.c` and `game_alttp.c` (PR #5). Merged into `retrods` since:
the rename to RetroDS (SCOPE.md 4), the owner's UI pass (`ui-own`: the
menus regrouped into Game / Screens / Look / Controls / Fast forward /
System, 4:3 or Pixel Perfect, big Save / Load with Undo, no quick bar)
and A Link to the Past's second round (`alttp-map-2`: the items sliding
over the map with the game's own sounds, the player's markers, the logo
where there's no map; ALTTP-15 to 17). Then the PlayStation (PR #6,
Nov 25, 2026; SCOPE.md step 1): SwanStation, with
`scripts/cores/swanstation-vram.patch` so the game's video memory can be
read; discs as `.cue` / `.bin` with the player's `scph5501.bin`; and
Symphony of the Night's second screen (`docs/games/symphony-of-the-night.md`,
SOTN-1 to 8): the castle map as the game draws it with a ROOMS pane, the
logo from the disc, and the game's own menu moved onto the second screen
and widened, worked with the game's buttons (no memory writes). v1.0.0,
the first public release, on Nov 25, 2026, then v1.0.1 (PRs #7 and #8:
the game list's supported-games filter, lists past 256 games);
then v1.0.2 (Nov 28), v1.1.0 (Dec 3, 2026: Super Mario World, video
clips, RetroAchievements on both systems, casual only), v1.1.1 (Dec 4:
SotN's crash on a fresh start, #29) and v1.2.0 (Dec 7: Yoshi's Island,
the glass menus and pause menu, SteamGridDB art); `CHANGELOG.md` has the
detail.
**Next: Final Fantasy VI** (this branch, `ff6`:
`docs/games/final-fantasy-vi.md`; for v1.3; audited against the
disassembly Dec 7 to 8, 2026: `docs/games/ff6-coverage.md` says what was
checked and how, `tools/ff6_cases.py` stages its battles, `tools/ff6_save.py`
makes their saves). Second screens stay
within the game's own design (the owner took out ALttP's grove panorama:
ALTTP-17, retired).
**Super Mario World** (PR #30, in v1.1.0; `docs/games/super-mario-world.md`): New Super Mario
Bros.' lower screen in the game's own pieces (`src/smw.c`, `game_smw.c`),
tried on the Duo through Dec 2, 2026: the collection page (the totals, a
panel for each world laid out as its paths, branches on rows of their own
once found, from `USA_PATHS`, the levels entered as the overworld's own
tiles, Mario on his), the level page (the progress strip with what ends the
room, Mario and Yoshi as the game draws them, this visit's Dragon Coins
with the run meter, the status at the game screen's size), the item falling
from the second screen into the game's (SMW-11, Select held back a moment)
and the game screen's status bar off on request (SMW-21, `retrods_hide`);
settings on the pause menu's This game page (SMW-20). Read from the ROM and
the game's memory; two hand tables (`USA_REGIONS`, `USA_PATHS`), checked
against the ROM's exits walk; `check-games.sh --smw`. Retired: the reserve
tap, boss hits, Yoshi's mouth (SMW-9, 19, 18).
Parked: the 120 Hz map judder (the bottom screen's present
blocks 6 to 8 ms at 120 Hz). `scripts/check-games.sh` checks Super
Metroid's, A Link to the Past's, Super Mario World's, Yoshi's Island's
and Final Fantasy VI's second screens and RetroAchievements (Symphony of the Night's second
screen: #15); `--core` picks the bsnes to run them with.
**Super Mario World 2: Yoshi's Island** (USA 1.0, branch `yoshis-island`,
Dec 6 to 7, 2026; `docs/games/yoshis-island.md`, YI-1 to 22): a Super FX
game, so bsnes's patch hands out the chip's battery RAM as the save (it
gave none). The second screen is put together from the game's own
pictures taken on a hidden core copy (YI-7: the glyph sheet once per ROM,
the player's world panels from a state of the game), `src/yi.c` and
`game_yi.c`: the overworld page (the world panel to tap, each level's
best run, RetroDS's own record beside the save, the items), the level
page (the pause screen's tally live), the game screen's panel covered by
the logo on the scroll, the game's wipes and fades carried onto the top
screen (the boss's from its HDMA window table), the Toadies carrying Baby
Mario up across both screens. Taps press the game's buttons (the D-pad
walks its cursor, its tabs change world): nothing is written to it. The
crying and beeps settings are cheat codes (YI-18), and bsnes's cheats had
a bug fixed in its patch (a code kept lost its undo).
Much of `src/` is
GBA DS's (the game list, menus, settings, Android glue); upstream's session
notes, with the detail on every inherited subsystem, are
`git show 3b452dc:CLAUDE.md` (GBA DS v1.5.6, the commit this fork starts
from).

## Philosophy

`wiki/Philosophy.md` is the player-facing statement (rewritten with the
owner, Nov 25, 2026, for more than one system): your favourite classics
with the second screen they never had. (1) The game screen is the game;
changed only where the second screen takes something over (SM's
mini-map covered, SotN's logo while its menu is up), listed. (2) Stay
within the game's own design: the game's screens, rearranged for touch at
most, in its own art; no RetroDS panels, fonts or icons, no invented
presentations (ALttP's grove panorama went); small touch marks listed;
whole-pixel scaling. (3) Useful at a glance and smooth; the logo or the
last good picture when unsure. (4) Touch the second screen (look, swipe
pages, switch items); play with the buttons, and where the buttons are
better they stay (SotN's menu); touch on the game screen opens RetroDS's
menu. (5) Read freely, write rarely: writes only for a player's choice,
as the game's own menu would, listed; better still press the game's
buttons (SotN: never written); cores patched only to read, games never.
(6) The best way per game: drawn from the game's data (SM, ALttP's items
and dungeons), assembled from what's been seen (ALttP's world), the
game's own drawing from video memory (SotN's map), the game's own screen
moved over (SotN's menu), the logo; each checked against the game. (7)
Keep it simple and testable. (8) Exceptions deliberate and written down.
The hidden copy's map capture (`mapcap.c`) is no longer in it: no game
uses it. (Custom asset mode, a design for user-supplied map pictures,
was never built and is gone: `git show 25d462c:docs/custom-assets.md`.) How sessions apply it:

- **Check requests against it, and say so.** If a request conflicts with
  a principle, say which and suggest something that fits; if the owner
  still wants it, write it as an exception in `docs/games/<game>.md`.
- **Rule first, then code.** A change to what a game shows starts with
  its rules in `docs/games/<game>.md`, in the player's terms; then the
  code, then the tests.
- **Writes to the live game** are listed per game and made between
  frames. RetroAchievements plays casual (softcore) only: hardcore is out
  of scope (the owner, Dec 3, 2026), so nothing is locked for it.
- **When unsure, show less,** and say what you couldn't do (changelog,
  release notes).
- **Keep changes small enough to test.** Every change ends with a test
  build and a short note of what to check on the device.

## Decisions already made (don't re-open without the owner)

1. **Core:** `emu.c` is written against the libretro API, not against a
   specific core; the core is a swappable `.so`. Releases ship **bsnes**
   for the Super Nintendo and **SwanStation** for the PlayStation (both
   GPLv3, compatible with this project's GPLv3-only licence). **Snes9x is
   for local prototyping only**: its licence is non-commercial and not
   GPL-compatible, so it is never distributed, committed or bundled.
2. **Core copies, not instances:** bsnes and snes9x keep their state in
   globals, so each running game (the live one, the hidden copy, the
   logo's) is a separately loaded copy of the core (`system.c`'s
   `coreCopies`: 3 for the Super Nintendo, 1 for the PlayStation). Android:
   bsnes built once and packed under three sonames (`libsnes_a.so`,
   `libsnes_b.so`, `libsnes_c.so`), SwanStation once (`libswanstation.so`),
   each `dlopen`ed. Linux host: the same `.so` copied to several paths.
   **Never `fork()` per capture on Android** (forking a
   multithreaded ART/SDL process keeps only the calling thread and can
   deadlock); fine for host experiments only.
3. **Game identity:** Super Nintendo: CRC32 of the ROM with any 512-byte
   copier header stripped (file size % 1024 == 512), not the internal
   header checksum. PlayStation: the disc's serial from its `SYSTEM.CNF`
   (`SLUS-00067`, `disc.c`).
4. **Second screens (updated Nov 25, 2026):** drawn natively from the
   game's ROM and RAM where that's best (Super Metroid's map and SAMUS
   page, A Link to the Past's items and dungeon maps, Super Mario World's
   pages), assembled from the
   live game's own pictures (A Link to the Past's overworld), the game's
   own drawing read from video memory (Symphony of the Night's map), the
   game's own screen moved over (Symphony of the Night's menu), the logo.
   Capture on the hidden copy stays in the code, used by no game. No renderer patches (GBA DS's
   `emu_hud_*`, `emu_hide_*`, `SpriteRule`); covering a piece of the game
   screen (Super Metroid's mini-map) is a frontend draw, listed per game.
   One exception, the owner's (Dec 2, 2026): RetroDS's bsnes patch has
   `retrods_hide` (`emu_hide`), which leaves layer 3 out of the picture's
   first lines and one sprite at a place, for Super Mario World's status
   bar when the player hides it (SMW-21; hidden by default since Dec 3,
   2026, the owner's call; the game itself untouched). And a fix (Dec 7,
   2026): bsnes's `Interface::cheats` lost a kept code's undo and
   on-state each time a code was added, so cleared cheats stayed in the
   game; the patch carries both over.
5. **Framebuffer size is a runtime value:** 256x224 normally, 512 wide in
   hi-res, 239 lines with overscan. Nothing new may assume a fixed size
   (`GBA_W` / `GBA_H` are being retired).

## Games

Shipped: **Super Metroid**, **A Link to the Past** and **Symphony of the
Night** (v1.0.0), **Super Mario World** (v1.1.0), **Yoshi's Island**
(v1.2.0). Next: **Final Fantasy VI** (v1.3). After it, the candidates in
`docs/SCOPE.md` section 4 (Tomba!, Donkey Kong Country 2, Legend of
Mana...); Chrono Trigger is out (on dual screens already, SCOPE.md 5).
Each game's rules are its `docs/games/<game>.md`. GBA DS's pages for the
GBA versions of ALttP and FF IV/V/VI, and its general rules (GEN-1 and on,
the rule format), are kept in `docs/reference/gba/` as references; other
GBA games' pages are in git history (`git show 3b452dc:docs/games/<game>.md`).

Chips: Yoshi's Island's Super FX works (bsnes; RetroDS's patch hands out
its battery RAM as the save). Super Mario Kart (DSP-1: bsnes needs the
firmware or HLE) is not a candidate.

## Conventions

- **Branches:** `retrods` is the main line (cut from `snes`, SNES DS's
  line, on Nov 24, 2026; `snes` stays as history). Work happens on topic
  branches cut from it, merged back when built and tried. `main` and `dev` mirror upstream and are never
  committed to.
- **Remotes:** `origin` is RetroDS's own repo (iosue-iulianus/retro-ds,
  public since v1.0.0, a standalone copy with GBA DS's history, not a GitHub fork);
  `retrods` is its default branch (the owner renamed the repo from
  snes-ds, Nov 24, 2026; the old URL redirects). `upstream` is GBA DS (kyannon/gba-ds):
  fetch from it to pick up fixes to shared code, never push there.
- **Names:** the app is RetroDS everywhere: binary `retrods`, `retrods.cfg`,
  `RETRODS_*` variables and macros, Android package and application ID
  `io.github.iosue_iulianus.retrods` (JNI names write its `_` as `_1`:
  `Java_io_github_iosue_1iulianus_retrods_...`), classes `RetroDsActivity` and
  `RetroDsHereActivity`, the "RetroDS" folder on Android. The logo and
  icon are the owner's (`assets/brand/source/`; `tools/logo_transparent.py`
  and `tools/make_brand.py --logo-only` for the app's banner,
  `tools/make_icon.py` for the launcher icon). Kept from SNES DS on purpose:
  the signing key (`~/.config/snes-ds-signing/`, alias `snesds`), the
  state blocks `SDSC` / `SDSX` (old states load), the bsnes patch's
  `snesds*` accessors, and the first-start copy from the "SNES DS" folder
  (`RetroDsActivity.importSnesDs`). GBA DS is named on purpose in the README's credits, this
  file, Philosophy, the changelog's opening, `docs/reference/gba/` and the
  APK's licence notice. Some comments inherited from GBA DS (version
  mentions, `src/profiles.c`'s mask tables) still describe GBA DS's games
  or say RetroDS where they meant GBA DS or SNES DS.
- **Commits:** small, one idea each, with the session's attribution
  trailers. Write long messages to a file and `git commit -F`. Never
  force-push, never rewrite pushed history.
- **Style:** readable over clever. **No em dashes** in docs, comments or
  commit messages (use a colon, a comma or parentheses). Player-facing text
  in plain sentence case.
- **ROMs, save states and cores:** never committed. The owner puts ROMs and
  states in their home directory (`~`) and says when they're
  there; don't search other drives for them. Cores are built in
  `../cores/` (beside the repo).
- **No new dependencies.** Images load with stb_image and libwebp, already
  in the tree; `.chd` discs with libchdr (#40, the owner's issue).

## Work by issues (Dec 8, 2026, #44)

The same workflow as hakux-ds: open work is GitHub issues, read live,
not handoff files or checklists kept by hand.

1. **Where a session starts:** `scripts/status.sh` (the main checkout
   against GitHub, every worktree with its branch and pull request, the
   build on the Duo and the last one installed from here, the project
   board's RetroDS cards in Next, In progress, Waiting on Duo and In
   review, `--all` for every product, the latest release), then the
   issue: `gh issue view N -R iosue-iulianus/retro-ds`. The board
   (GitHub project 1, "RetroDS + hakuX DS") is where the owner picks
   work (**Next**) and where an issue waits on the owner with the Duo
   (**Waiting on Duo**); there are no labels for either.
2. **One issue, one session, one branch and worktree:**
   `scripts/issue-start.sh N [slug]` makes `<slug>-issue-N` from the
   latest `origin/retrods` (not tracking it) and its worktree
   `../retrods-<slug>-issue-N` with `deps` and the cores
   (`build/host/*_libretro.so`, as `setup-host.sh` links them) linked
   (names:
   `scripts/issue-names.sh`); run again, it prints the worktree. Never
   work in a worktree another session is using.
3. **What was learned** goes in `../findings.md` (beside the repository,
   not public: it can name the owner's files and device), under a heading
   for its topic, each fact dated and tagged **host** or **device**. An
   issue points at the sections it needs; read those, not the whole file.
   What's still to do goes in an issue. No new handoff files: the older
   `../handoff-*.md` stay until their work is done, then move to
   `../handoffs-done/`.
4. **Before the pull request:** `scripts/pr-check.sh` in the worktree,
   once, after the owner's Duo feedback is in (before a Duo build,
   `--quick`: #106, a quick stamp isn't enough for the pull request), on
   a clean tree (the CI scripts' self-tests, `tools/suite_check.py`,
   no game data in the branch, the desktop build, the desktop Android
   build (`tools/androidtest/`, when Android-side code changed: #82), the
   translations, the suite, the theme check). `tools/suite_check.py` (#99)
   fails, naming what's missing, when a game, a file under `src/` or
   `tools/` or a page RetroDS draws is outside the suite's patterns: a new
   game follows `docs/TESTING.md`'s "Adding a game to the suite". The suite runs once (#94): `check-games.sh --changed`, the
   games the branch touches, or every game when shared code, the Makefile
   or the test tools changed (`tools/regress_changed.py` decides);
   `--full` for every case whatever changed. A run of the games a branch
   touches has short soaks (each soak's first seconds); every game and
   `--full` the whole soaks. The theme check runs when the branch changes
   what it draws (`regress_changed.py`'s `UI` list), always with `--full`
   (#96); the desktop Android build when it changes Android-side code
   (its `ANDROID` list and the sources with an `#ifdef __ANDROID__`),
   always with `--full` (#82): "androidtest: skipped (no Android
   changes)" on the Host: line otherwise. Its pass leaves the commit's
   stamp, which the stop hook and `scripts/verified.sh` take: no second run
   of the suite for the same commit. It prints the template's **Host:**
   line saying which suite and soaks ran ("check-games, changed: sm ff6:
   ..., soaks: short" or "check-games, full ..., soaks: full") and whether
   the theme check did ("themes: skipped (no UI changes)"); paste it. `--no-games` only with the reason in
   the pull request.
5. **Publish:** `git push -u origin <slug>-issue-N`, then `gh pr create
   --base retrods` with the template filled in and "Fixes #N" in the
   description (not in a commit message: that would close the issue the
   moment the commit reaches `retrods`). Comment on the issue with the
   pull request's link. Waiting on the Duo: move its card to **Waiting
   on Duo** on the board.
6. **The merge needs the owner's own words for it** ("merge #N"); a
   general go-ahead isn't one. Afterwards: `git -C ../gba-ds worktree
   remove ../retrods-<slug>-issue-N` and delete the local branch.

## Building

- Cores: `scripts/build-cores.sh` (bsnes and SwanStation at pinned
  commits with `scripts/cores/bsnes-memory.patch` and
  `scripts/cores/swanstation-vram.patch`, into `../cores`; `snes9x` also
  builds snes9x for local experiments; `android` builds both with the NDK).
- Desktop: `scripts/setup-host.sh` once (SDL2 into `deps/`, the cores, the
  app, the harness, and `build/host/bsnes_libretro.so` and
  `swanstation_libretro.so` linked to the cores),
  then `make` (`build/host/retrods`) and `make tools`
  (`build/host/retrods-harness`). Host builds run with the SDL in `deps/`
  (rpath). The app finds bsnes in `RETRODS_CORE`, else
  `bsnes_libretro.so` beside the program, and SwanStation in
  `RETRODS_PSX_CORE`, else `swanstation_libretro.so`, and copies each
  into `<state_dir>/cache/` once per core copy. PlayStation games need
  the player's `scph5501.bin` in `bios/` in the data folder
  (`RetroDS/bios` on Android).
- Android: `scripts/build-android.sh` (SDL2, the cores with the NDK, bsnes
  packed three times as `libsnes_{a,b,c}.so` with their own sonames by
  patchelf, SwanStation once as `libswanstation.so`, extracted to `nativeLibraryDir`, passed as `RETRODS_CORE_DIR`). It needs
  the SDK and NDK, so it runs on GitHub Actions
  (`.github/workflows/android.yml`: pushes to `retrods`, pull requests into
  it, "Run workflow"); release-signed with the repo's secrets (the key is
  in the owner's `~/.config/snes-ds-signing/`). Getting it onto the Duo:
  "The device loop" below.
- Platforms: Android and the Linux desktop only.

## The device loop (build here or on CI, install over wireless adb)

How a change gets onto the owner's Retroid Pocket Duo.

**Here (the usual way, since Dec 3, 2026):** `scripts/build-local.sh`
builds the APK as CI does (`scripts/build-android.sh`), signed with the
release key in `~/.config/snes-ds-signing/` (so it installs over a CI
build), its version code the one installed on the Duo; then
`scripts/install-duo.sh` (stops if RetroDS is in front; backs up the
owner's states and saves to `../test-data/duo-backups/<date-time>/`;
`adb install -r`). The tools sit beside the repo in `../toolchain/`:
`jdk` (a link to hakux-ds's JDK 21), `android-sdk` (RetroDS's own:
`platforms;android-34`, `build-tools;34.0.0`, fetched with hakux-ds's
`sdkmanager --sdk_root=...`), `android-ndk` (a link to the NDK r29 in
`../tww-spike/`), `gradle-8.10.2` (CI's Gradle, from
services.gradle.org). The first build also builds the cores for Android
into `../cores` (`scripts/build-cores.sh android`). The owner: local
builds and installs are the fast way to iterate on small fixes; CI stays
for pull requests and releases.

**On CI:**

1. **Push the branch.** An open pull request into `retrods` (or a push to
   `retrods`) runs `.github/workflows/android.yml` (the release-signed APK)
   and the i18n check, and a pull request the `no-game-data` check
   (`.github/workflows/checks.yml`). `retrods` is protected: `apk`,
   `i18n` and `no-game-data` must pass. The first two run on every pull
   request and skip themselves when the change can't affect them
   (`scripts/ci/needed.sh`, its `changes` jobs; a skipped job passes).
   `no-game-data` (`scripts/ci/no-game-data.sh`, `test` for its
   self-test, `all` for the whole tree) refuses ROMs, discs, BIOS,
   states and saves by name or first bytes, pictures and clips outside
   `scripts/ci/game-data-allow.txt`, files over 2 MB; a new README
   picture is added there by name. If i18n fails, it's almost always shifted line
   numbers: run `python3 tools/i18n.py all`, commit the `.pot`, push.
2. **Wait for the Android run of that exact commit.** Each push starts
   two runs (push and pull_request events), so pick the run by commit
   and name, then wait on its id in the background:
   `gh run list -R iosue-iulianus/retro-ds --branch BRANCH --json databaseId,name,headSha`
   (`name == "Android"`, `headSha` the commit), then loop on
   `gh run view ID --json status` until `completed`.
3. **Download it** into the scratchpad: `gh run download ID -R
   iosue-iulianus/retro-ds` gives `retrods-vX-android/*.apk`.
4. **Check RetroDS isn't in use.** `adb.exe -s 192.168.0.217:PORT shell
   'dumpsys activity activities | grep -E "ResumedActivity:"'`: if
   `RetroDsActivity` is resumed the owner is playing; wait (or ask). A
   cached process in the background is fine (it auto-saves on leaving).
5. **Back up the owner's states first** (never lose them): pull the
   newest `RetroDS/states/*.state` (and the `.srm` in `ROMs/snes`) into
   `~/projects/snes-ds/test-data/<game>/`, read-only.
6. **Install over the old one:** `adb.exe -s IP:PORT install -r
   "$(wslpath -w APK)"`. Same signing key, so data and settings stay.
   Never suggest uninstalling: without All files access the app's own
   folder (and its states) goes with it.
   **The first RetroDS install is a new app** beside SNES DS (another
   application ID): back up `SNES DS/states/` and the saves first, install
   (no `-r` needed), and check that RetroDS's first start copied them
   (`RetroDS/imported-from-snes-ds.txt`). SNES DS stays installed until
   the owner has seen their states in RetroDS.

**Clips and screenshots for social posts and reels** (Dec 3, 2026): with a
game playing on the Duo (and Video clips on, for clips),
`scripts/duo-capture.sh clip [NAME]` saves the last 15 s, 30 s or minute
as Save Clip does (RetroDS reads `RetroDS/.capture`, `game.c`'s
`remote_capture`) and pulls it to `../showcase/clips/`; `shot` takes both
screens into `../showcase/shots/`. `tools/social_clip.py CLIP --format
vertical,square,raw,top,bottom,webp,gif [--start S --end S --speed X]`
makes the posting formats in `../showcase/social/` (vertical: 1080 x 1920
with the logo; top and bottom: one screen; webp: the README's kind);
`--reel A B ...` joins clips, cross-faded. Footage stays outside the repo.

Device details:

- adb is Windows' (`/mnt/c/ProgramData/chocolatey/bin/adb.exe`, WSL
  with mirrored networking). The Duo is at 192.168.0.217; the port
  changes whenever wireless debugging restarts (`adb.exe mdns services`
  or `adb.exe devices`).
- Paths on the device: `/storage/emulated/0/RetroDS/` (log
  `retrods.log`, `states/`, `launch.log`, `bios/`), ROMs in
  `/storage/emulated/0/ROMs/snes/` and `/storage/emulated/0/ROMs/psx/`.
- Screenshots of each display: `adb.exe exec-out screencap -d DISPLAY_ID
  -p > file.png` with the ids from `dumpsys SurfaceFlinger --display-id`
  (plain `screencap` came back black). The top display (game activity) is
  logical display 0, the bottom (second screen) display 2.
- Test taps without the owner: `adb.exe shell input -d 0 tap X Y` (top
  display coordinates); the log's `touch down on screen ...` lines show
  where RetroDS put it. Only tap where it can't upset the game.
- Debug logging (`RETRODS_DEBUG`) can't be switched on at runtime on
  Android; the log has the 5-second frame lines and touch lines.

## Before anything reaches the owner (the toolchain, Dec 8, 2026)

The owner: "far too many single changes > test on the Duo > that didn't
work > fix > test again". A session builds, tests on the PC, tests on the
Duo by itself, looks at the results and fixes, before the owner sees a
build. The owner picks designs up front from mockups and tests feel and
taste once, with a checklist. What they find comes back as a report that
replays on the PC and becomes a test. `docs/TESTING.md` has the detail.

1. **Rule first** (`docs/games/<game>.md`), then the code, then a case
   (`tests/regress/<game>.json`) that says in words what should be seen.
2. **Look.** `scripts/look.sh GAME STATE SCRIPT` on every scenario the
   change touches: both screens at the Duo's sizes, or a frame sheet for
   anything that moves. Open the pictures at full size and write what you
   expected and what you saw in `build/look-notes.md`. Not done until
   that's written.
3. **The suite.** Before a Duo build, `scripts/pr-check.sh --quick` (#106,
   a few minutes: the build, the suite on the games the branch touches, or
   every game when shared code changed, with short soaks, no theme check;
   its stamp is marked quick). **The full `scripts/pr-check.sh` runs once,
   before the pull request,** after the owner's Duo feedback is in.
   While working: `scripts/check-games.sh` (`--changed` for the games the
   branch touches, `--fast` without the soaks; cases run side by side,
   `-j N`, the cores less one by default).
   A pass on a clean tree writes `build/verified/<commit>` (a commit that
   changes nothing the suite runs carries the last one forward; quick or
   full: `scripts/verified.sh --full` takes only the full one). A new picture
   is approved (`tools/regress.py --update ID`) only after it was looked
   at. A fix gets a case that fails without it: `scripts/prove-fix.sh
   COMMIT CASE`.
   **The theme check** (`tools/theme_check.py`, #86; `scripts/pr-check.sh`
   runs it when the branch changes what it draws, and with `--full`): every UI page RetroDS draws, in all 14 Light/dark x Color
   combinations (one start per page, the colours switched live), against
   what's hard to read (the owner, Dec 10, 2026, #87: text under 3:1,
   icons under 2:1; not WCAG's 4.5:1), the selected item told apart, no
   fixed colour outside the theme; a contact sheet per page in `build/themes/sheets/`. **A new UI
   page or component isn't done until it's in the check (a run's script
   and its `MARKS` in `RUNS`) and passes**, its sheet looked at. A greyed-out
   control is drawn inside `ui_inactive(true)` / `(false)`. Findings left
   for an issue to fix are in `tests/theme-known.json` (`--write-known #N`),
   only with the owner's word.
4. **Design choices** go to the owner before the build, as mockups from the
   real code: `tools/mockups.py NAME GAME STATE --vary key=a,b` into
   `../ui-mockups/`.
5. **Build and install** only through `scripts/build-local.sh` and
   `scripts/install-duo.sh`: they refuse unless the suite passed on that
   commit (the quick check's stamp is enough), the tree is clean and the
   look notes are newer than the last change to `src/`
   (`scripts/verified.sh`; `--force "reason"` is logged).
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
   also HOME + SELECT, no note; the game list's Settings > System has one
   for the app itself, with no game to replay; `scripts/duo-reports.sh`
   pulls them, `--now` makes
   one from here): `tools/replay.py REPORT.zip` plays it back on the PC and
   says whether it ends on the same picture; `--case ID` makes it a case,
   the owner's note its expectation. The fix isn't done until that case
   fails without it and passes with it.

The checks in the scripts (and the hooks, if on) are there because
instructions drift in long sessions and checks don't. They can see that the
suite ran and a notes file was written, not that the pictures were really
looked at: skipping is a deliberate act (`--force`, logged), never an
accident. Don't work round them; if one is wrong, say so and fix the check.

## Releasing (the owner releases; sessions prepare)

There is no release workflow: a release is made by hand.

1. **The release commit** on the branch going into `retrods`: `VERSION`
   bumped and `CHANGELOG.md`'s Unreleased dated (only there, not before),
   then `scripts/pr-check.sh --full` on it: **the whole suite, always**,
   before a release (#94), whatever the branch touches, with the whole
   soaks, the theme check (#96) and the desktop Android build (#82); its
   Host: line in
   the pull request. The pull request merges into `retrods`, whose push
   runs CI.
2. **The APK** is that push's Android run (the release-signed build).
3. **Upload it twice** to a normal release (not a pre-release: GitHub's
   `releases/latest`, which the updater reads, skips those), once as each
   name. The `-update.apk` is a copy, so its checksum is the same:

   ```sh
   cp retrods-vX.Y.Z-android.apk retrods-vX.Y.Z-android-update.apk
   gh release create vX.Y.Z -R iosue-iulianus/retro-ds --title vX.Y.Z \
     -F release-notes-vX.Y.Z.md retrods-vX.Y.Z-android.apk retrods-vX.Y.Z-android-update.apk
   ```

   (or `gh release upload vX.Y.Z` with both files, for a release already
   made). Players download the plain APK from the Releases page; the in-app
   updater takes the `-update.apk` (from the version after 1.1.1), so
   GitHub's download counts tell new installs from updates (issue #35).
   Versions up to 1.1.1 take the plain one. A release without the update
   file still updates (the updater falls back to the plain APK), but its
   counts mix again.
4. **The release notes** (kept beside the repo as
   `../release-notes-vX.Y.Z.md`): the app's update dialog shows them as
   What's new, up to the first `## Install`, `## Checksums` or `## Known`
   heading, and doesn't scroll, so keep that part to about 8 short lines.
   The template:

   ```md
   - **...:** what's new, in a player's words.

   ## Install

   Download `retrods-vX.Y.Z-android.apk` below and open it on the handheld; it installs over the last version, keeping your saves and settings. New to RetroDS? See the [README](https://github.com/iosue-iulianus/retro-ds#readme).

   `retrods-vX.Y.Z-android-update.apk` is the same file, for the app's own updater.

   ## Checksums

   SHA-256 of the APK (both files): `...`
   ```

## Testing without the device

- The harness (`build/host/retrods-harness CORE ROM OUTDIR SCRIPT`, commands
  at the top of `tools/retrods-harness.c`) runs two copies of the core frame
  by frame: `load/save`, `wait`, `hold`, `tap`, `shot`, `peek`, `poke`,
  `dumpram`, `copy`, `mapcap` (a capture on copy B, timed), `bench`. SNES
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
- **The suite (since Dec 8, 2026):** `scripts/check-games.sh` with no
  ROM arguments runs every game's cases (`tools/regress.py`,
  `tests/regress/`, about 6 minutes on the host); `docs/TESTING.md` has
  the cases' format, `look`, the input script's lines and the Duo runs.
  With ROMs named it runs the older checks alone, as below.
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
- `tools/ramdiff.py` (RAM dumps with a screen open vs closed) carries over.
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

## Architecture (src/)

- `emu.c` / `emu.h`: the libretro loader. A pool of core copies per
  system (up to `EMU_CORES` = 3: the game, the map's hidden copy, the
  logo's; the PlayStation has one); each `emu_open` takes a free one. The
  ROM as played (copier header stripped, patches applied, from a `.zip`
  too) is cached by CRC32 and loaded from there; a disc is given to the
  core by its path. Game codes are that ROM file's CRC32 as 8 hex digits,
  a disc's serial for the PlayStation. Battery saves
  through `RETRO_MEMORY_SAVE_RAM`, written in the background as they
  change. States in RetroArch's RASTATE format with RetroDS's blocks (SDSC:
  ROM CRC, SDSX: the second screen); a PlayStation state names its disc
  file inside SwanStation's part, so one of the same game saved with
  another file of the disc (`.cue`, `.chd`, `.pbp`) is handed to the core
  with this disc's path (`psx_state_for_disc`, #40; the file left as it
  is). Rewind keeps XOR deltas of
  same-instance states (taken without disturbing the game). Snapshots of
  the live game for other copies must use `emu_state_save_live` with the
  next frame's keys (the loop takes map and bug-report snapshots just
  before a frame for that).
- `system.c` / `system.h`: what differs between the consoles (kept
  small): each system's file extensions, whether its core takes a path,
  its BIOS and the BIOS's MD5, its core copies, where its work RAM sits
  in the CPU's address space, its rewind keys. A game's system goes by
  its file's extension.
- `disc.c` / `disc.h`: PlayStation discs as `.cue` sheets with their
  `.bin` tracks, `.chd` (libchdr, `third_party/libchdr`) or `.pbp` (the
  first disc's zlib blocks; encrypted ones refused), by extension, behind
  one `read_sector` (#40): the first data track's ISO 9660 file system, as
  far as `SYSTEM.CNF` (the serial), the boot program (the RetroAchievements
  hash) and the files RetroDS reads itself (SotN's logo). The harness's
  `disc` prints what it reads; `check_games.py`'s `discs` compares SotN's
  `.chd` and `.pbp` copies (made once, `tools/make_pbp.py`) with its `.cue`.
- `smmap.c`: Super Metroid's second screen drawn from the cartridge and
  the game's RAM (map, equipment page, item switching); `game_sm.c`'s
  `native_*` show it in a play session (chrome as a picture, the map's layer and marker as
  textures at screen-pixel offsets).
- `alttp.c`, `alttp_dungeon.c`: A Link to the Past's second screen (the
  items screen, the world map from the game's screens and its seen record,
  the dungeon map, the title sword's place); `game_alttp.c`'s `alt_*`
  show it in a play session:
  the map as 512 x 512 pieces on the GPU (two textures each, written by
  turns: a texture the GPU is drawing from is never written, which made
  drivers wait), made on a thread of their own, the seen record's pieces
  compressed on another ahead of its saves, the minute's
  save copied on the game's thread and written on another.
- `smw.c` / `smw.h`: Super Mario World's second screen from the ROM and
  the game's memory (the collection page with each world's paths, the
  level page, the item falling into the game); `game_smw.c`'s show it in
  a play session, with its settings on the pause menu's This game page.
- `yi.c` / `yi.h`: Yoshi's Island's second screen: the game's state and
  battery save read, the hidden copy's runs (the glyph sheet, the
  player's panels, the logo), the pages put together from the game's own
  pictures, the map cover, the wipe profile; `game_yi.c` runs them in a
  play session (a worker thread for the runs, the top screen's modes:
  page, wipe, window mask, the Toadies, the logo; the cover over the game
  screen; taps as the game's buttons; YI-18's cheat codes).
- `sotn.c` / `sotn.h`: Symphony of the Night's second screen, read from
  the game's RAM and video memory (SwanStation's patch): the castle map
  and its cursor, the ROOMS count, the logo from the disc, and
  `sotn_widen`, the game's menu widened to the second screen.
  `game_sotn.c`'s `sot_*` show it in a play session: the map pane, and a
  page across the game's own menu, opened and worked with its buttons
  (no memory writes).
- `writes.h`, `emu_apply` (`emu.c`): the only way the second screen writes
  to a game (SM-10, ALTTP-10): full SNES addresses, each checked against
  the game's list (`smmap_write_ranges`, `alttp_write_ranges`), all of a
  batch or none, each byte logged old>new. The Python references are
  `tools/alttp_items.py`, `alttp_world.py`, `alttp_gfx.py`,
  `alttp_dungeon.py`; `tools/alttp_save.py` makes test saves.
- `mapcap.c`: map capture on the hidden copy in a background thread
  (no game uses it now: both draw their own; kept for games that won't,
  the owner's choice, Nov 23, 2026), on a
  normalized 256x224 picture (hi-res and interlaced ones halved): profiles
  give coordinates on the SNES screen.
- `profiles.c/.h`: everything game-specific (`MapProfile`), keyed by game
  code (CRC32). Super Metroid and A Link to the Past; Symphony of the
  Night has no profile (`sotn_is` in `sotn.c`).
- `game.c`: a play session (input, the second screen, pause menu; the
  five drawn second screens in `game_sm.c`, `game_alttp.c`,
  `game_smw.c`, `game_yi.c` and `game_sotn.c`, what they share with it in
  `game_screens.h`; the pause menu's Game page in two layouts,
  `pause_menu` states or compact, `pause_geom`, each slot's picture
  `<state>.png`). The
  game's picture is `texW` x `texH` as the core draws it, shown as `picW` x
  `picH` (256 x 224 or 239). The second screen is an SNES-sized picture
  (`SNES_W` x `SNES_H`).
- `logo.c`: the logo as a title-screen snapshot (the profile's `logo`
  steps and box), made on the third core copy.
- `android.c`: Android glue; already knows the Duo (`top_screen` picks the
  larger display; `screen_ppi` knows both panels).
- `ra.c`: RetroAchievements (rcheevos' `rc_client`, casual only: sign-in,
  server calls on a worker thread, popups, the list); `ra_game.c` what it
  needs from the game, testable without it: the hash (SNES: the ROM's MD5;
  PlayStation: the boot program's, `disc_boot_program`) and the memory
  map (rcheevos' `consoleinfo.c`).
- `clip.c`: video clips (issue #28, Android, off by default): each
  screen's picture copied to a texture as `ui.c` draws it, both drawn 30
  or 60 times a second onto the H.264 encoder's surface (a recordable EGL
  context of its own, sharing SDL's textures; the encoder made on a
  thread of its own), AAC from the sound as it's queued; the last 15 s,
  30 s or a minute kept encoded in memory, Save Clip muxes them to
  Pictures/RetroDS (screenshots go there too) and tells the media store.
  The log's `clips:` line every 300 frames gives its cost.
- `library.c`, `ui.c`, `config.c`, `paths.c`, `patch.c`: the game
  list, drawing, settings, folders and patches, inherited
  from GBA DS and mostly system-agnostic. Buttons (`ui_key`) are glass
  since Dec 7, 2026 (the owner: the bevelled keys looked dated): a
  capsule, or a card with round corners when tall (`ui_key_radius`),
  each look and size made as a picture once (`key_glass`); the selected
  one's glow breathes (`key_glow`). Lists draw no key per row: the rows'
  text, `ui_group_line` between them, a key for the selected one (the
  owner's choice of four mockups, `../ui-mockups/list-styles.png`). The game list's buttons are a dock
  at the bottom (`dockSel`: R2, or Down from the last row; L2 back): round
  theme and view buttons, and one pill as the top screen's hints, SELECT
  Help, START Settings (`dock_pill`); Help has General and Supported Games
  tabs (`draw_help`). Panels are solid; a plain key on one is `KEY_FLAT`
  (no rim). Three of the menus' icons are pictures (`assets/icons/`, the owner's,
  embedded by `tools/embed_icons.py`, drawn in any colour by `ui_icon`);
  the rest are drawn from rectangles (`draw_tab_icon`).
- Settings' two-pane pages (#53's layout, shared since #93): a `SetPage`
  with `groups` (`PaneGroup`: a name, rows, steps), drawn by
  `draw_pane_page` and worked by `pane_input` (the groups on the left, the
  chosen one's rows and steps or note on the right). Look and Feel's
  (App Appearance until #90) `appearanceGroups[]` (Theme, Menus, Library
  Art, Library Logos) and Integrations' `integrations[]` (#53, #90:
  RetroAchievements, SteamGridDB, Cocoon FE, ES-DE), one group per app.
  `secret.c`: the player's secrets (RetroAchievements' token, SteamGridDB's
  key), encrypted with an Android Keystore key in the app's own no-backup
  folder (`Secrets.java`), 0600 files on the desktop; `retrods.cfg`'s
  `ra_password` and `steamgriddb_key` moved there and out of the file;
  credentials go over https only (`http_secure_url`). `cocoon.c`: Cocoon FE's custom players, `RetroDS/cocoon/snes.yaml`
  and `psx.yaml`. `esde.c`: RetroDS first in ES-DE's `snes` and `psx`
  (`custom_systems`, copies of ES-DE 3.5.0's own entries; `make test-esde`
  against ES-DE's lists in `../test-data/es-de/`).
- `sgdb.c`, `sgdb_ui.c`: SteamGridDB (issue #37, off by default): the
  game list's hero art and logos from steamgriddb.com with the player's
  own API key (`<state_dir>/steamgriddb/key.cfg`, or `steamgriddb_key`;
  never in the source, the logs or curl's command line: `http_request`
  gives curl its headers on stdin). Lookups and downloads on a worker
  thread, decoding on another; each game's art kept in
  `<state_dir>/steamgriddb/<CODE>/` with `art.cfg`. The picker (Y on the
  game list) has Heroes, Logos and Search tabs. `library.c`'s
  `draw_preview_art` draws the top screen (`steamgriddb_layout` fill or
  banner, `steamgriddb_logo` left, centre or right, `steamgriddb_brand` RetroDS's
  logo left or right, `steamgriddb_save` the save-state picture, `steamgriddb_logo_size`; a
  game's own in `<CODE>/look.cfg`, the picker's Layout tab, laid over by
  `art_cfg`; art kept as it came when it's small enough, else a hero as
  JPEG and a logo as PNG; `sgdb_progress` on the picker; `steamgriddb_bounce` the logo's bob;
  `steamgriddb_brand_size` RetroDS's logo (100: as without the art); the
  hints as glass pills over the art (`draw_glass_bar`, the art to the
  screen's bottom); no version number on the top screen;
  `steamgriddb_tiles` the grid's tiles as the hero (cut to the tile,
  `tile_hero`) with the logo where `tile_logo_rect` puts it; from one
  game to the next the hero, logo and picture fade: `art_stash`; a game with no hero
  keeps the same layout over plain black); off, the top screen is as before.

## Milestones

- **M0 (host only, no Android, no UI):** this file and Philosophy.md
  rewritten; the libretro `emu.c` with two instances; a harness command that
  copies Super Metroid's state from instance A to B, opens the map on B and
  writes both framebuffers to PNG; bench numbers (fps, serialize cost and
  size, settle time, whether blind frames skip rendering) for bsnes and
  snes9x (the results: `git show 25d462c:docs/M0-results.md`). Stop
  after M0 for review.
- **M1 (agreed Nov 21):** SNES games on one screen, desktop and Android:
  GBA-only features removed first, then the core swap, then Android (the
  core three times), with logos from a third core copy. Stop for review.
- **M2:** Super Metroid's second screen (native map, SAMUS page, touch);
  the game on the Duo's bottom screen by default.
- **M3:** A Link to the Past (overworld map assembled from what the
  player has seen, dungeon maps).
- **M4** was Chrono Trigger: dropped (on dual screens already); Final
  Fantasy VI took its place.
- **The PlayStation (SCOPE.md step 1):** SwanStation and Symphony of the
  Night (PR #6, Nov 25, 2026), then v1.0.0.
- **v1.1 (PR #30, Dec 3, 2026):** Super Mario World, video clips,
  RetroAchievements on both systems (casual only).
- **v1.2 (PR #41, Dec 7, 2026):** Yoshi's Island, the glass menus,
  SteamGridDB art.
- **v1.3 (next):** Final Fantasy VI, the toolchain (the suite, `look`,
  Duo runs, replays), `.chd` and `.pbp` discs (#40).
- Which screen has the game: `swap`, until the player sets it, follows
  the screens' shapes (the one closer to 4:3 gets the game: the Duo's
  bottom screen). `top_screen` only says which display is physically on
  top.
- Overlays default to Off: the owner doesn't want the bezel (on OLED
  screens the black round the picture is the frame).
- For the port, left by the rename (re-checked Dec 9, 2026, #47): the wiki has only Home and
  Philosophy, but the pause menu's "No cheats found (see Cheats in the
  wiki)" and a comment in `game.c` (`wiki/Overlays.md`) point at pages it
  doesn't have; the .po files keep about 276 strings the app no longer
  has, among them the old theme hint that named the web player and the
  three fuzzy display hints (none of them shown; `tools/i18n.py` could
  drop them); Linux features with ROCKNIX roots (CPU clocks, the volume
  file `RETRODS_VOLUME`, `launch.sh`'s `pause_services` and
  `watch_system`, the battery from `/sys`); region flags in the game list
  are drawn by the code but never set (SNES game codes carry no region:
  perhaps from the ROM header's destination code).
