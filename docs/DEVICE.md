# The device loop

How a change gets onto the owner's Retroid Pocket Duo, how a session runs
and reads things there by itself, and what has gone wrong before. Read it
before the first build for the Duo in a session. How the Android side
works is `docs/ANDROID.md`; the tests that run on the Duo are in
`docs/TESTING.md`.

**The Duo** (Android 16): bottom screen 4.5" 1280x960 (4:3), top screen
5.5" 1920x1080 (16:9), both 120 Hz OLED, Qualcomm Q-7790, 8 GB RAM. The
game runs on the bottom screen by default, the second screen on the top
one. Nothing counts as working until it has run on it.

**The AYN Thor** is a target too, and the owner has none: top 1920x1080
(16:9), bottom 1240x1080 (landscape, nearly square), 20 mm between the
pictures.
Check layouts at its sizes on the PC (`scripts/look.sh`, the headless
app), never assume the Duo's 4:3 bottom screen, tag Thor results
host-only, and say in release notes what is untested on it. Players with
a Thor do the device checks (`docs/devices.csv`).

## The owner's data comes first

These hold for every step below. Each exists because the thing happened.

- **The Duo is shared.** The owner plays on it and other sessions install
  on it. Before an install, check RetroDS isn't in front (the install
  script does) and which build is on it (`scripts/status.sh`): an install
  once replaced another session's build that was waiting for the owner.
- **Back up before every install** (the install script does), and check
  the backup folder isn't empty before installing. An `adb pull` inside a
  `... | while read` loop backs up nothing: adb reads the loop's input.
  Read the list from a file and give each adb `</dev/null`.
- **Never suggest uninstalling.** Without All files access the app's own
  folder, and every state in it, goes with the app: a state the owner had
  asked to keep was lost that way (Nov 21, 2026).
- **Never touch the owner's states, saves or settings** on the device.
  Pull new ones to `../test-data/` (read-only) after the owner plays;
  never delete anything there. Runs by a session use `RetroDS/test-run/`
  (`scripts/duo-run.sh`).
- **One build when a set is done.** Commit as you go; build and install
  once the set the owner asked for is finished, not after every step. Each
  round costs the owner a look and the session its context. A small fix
  the owner asks to see can go straight over.
- **When the owner wants to test the in-app updater,** don't install a
  newer build for them: the updater offering it is the test.

## Building and installing

Only through the two scripts: they ask only for a clean tree (what's
built and installed is a commit), and wait on no suite run (#147). Where the
workspace's hook is on, a raw install or Gradle command is blocked as well
(a raw install skips the backup of the owner's states). The hook
matches the command's text, a heredoc's too: text that names either goes
in a file, as a long commit message does (`git commit -F`).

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
4. **Check RetroDS isn't in use.** `adb.exe -s IP:PORT shell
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

## On the Duo, by the session

`scripts/duo-run.sh GAME STATE SCRIPT` runs the same scripts as
`scripts/look.sh` inside the app on the Duo: it wakes the Duo, mutes it,
uses `RetroDS/test-run/` and never the owner's states, saves or settings,
checks them before and after, and leaves RetroDS closed. It pulls the
pictures and the frame times (tagged **device**). `--ra-offline` (or
`--ra-signed-out`) runs RetroAchievements against a set on the device, so
the owner's account isn't used (`docs/TESTING.md`).

**Open the device's own pictures before reporting anything,** and compare
them with the host's: the device's are the result, the host's the
expectation. A run's summary line can look fine over a wrong picture. On
Android RetroDS's `ui_*` draw calls are recorded and played back later
(`RECORD(...)` in `ui.c`), so an SDL texture colour or alpha mod set
round one call and put back after it never reaches the picture; the host
draws at once and hides the bug (FF6-7's logo, Dec 9, 2026: dim on the
PC, pure white on the Duo). Pass a tint or fade through the op
(`ui_image_alpha`), or make a texture already in that colour.

`scripts/duo-reports.sh` pulls the owner's bug reports (`--now` makes one
from here); `tools/replay.py` plays one back on the PC (`docs/TESTING.md`).

## A real update on the Duo

The in-app updater, tried end to end against `tools/update_mock.py` (#89:
done Dec 15, 2026, Android 16). It needs two local builds of one commit,
the second with a higher version code (`GITHUB_RUN_NUMBER=N
scripts/build-local.sh`, the APK copied aside after each): Android refuses
a lower one, so every such run raises the Duo's code by one for good (CI's
run numbers are far above; another worktree's older APK then needs a
rebuild, which takes the new code by itself).

1. `scripts/install-duo.sh` the first build. Serve the second:
   `python3 tools/update_mock.py --apk SECOND.apk --update-asset`, and
   `adb.exe reverse tcp:8098 tcp:8098` (the Duo's 127.0.0.1:8098 is then
   the PC's; check with `adb.exe shell curl -s http://127.0.0.1:8098/x`,
   which the mock prints). Only a local build can reach it: plain HTTP is
   allowed in `build-local.sh`'s builds and refused in CI's.
2. Start RetroDS in `RetroDS/test-run/` as `duo-run` does (a `.testrun`
   with its `--state-dir`, `--save_dir` and `--asset_dir`, plus
   `--update_check=1 --update_url=http://127.0.0.1:8098/repos/iosue-iulianus/retro-ds/releases/latest`
   and an input script that presses A once the notice is up, about tick
   600). `duo-run.sh` itself turns the check off and ends the run, so this
   is done by hand. A kept test folder was checked moments ago: the next
   automatic check is ten minutes away (`states/update.cfg`, `last_check`).
3. Android's own dialogs (notifications, the installer's "Do you want to
   update this app?") are found with `uiautomator dump --windows` and
   answered with `input -d 0 tap X Y`: they open on the top screen.
4. What happened is in `RetroDS/launch.log` ("updated: ..."; the Duo's
   system log keeps little below errors, though its "Background activity
   launch blocked!" line is there), `dumpsys notification --noredact`, and
   `dumpsys package` (the version code). `screencap -d ID -p` for each
   display.
5. Afterwards: `pm revoke` and `pm clear-permission-flags ... user-set
   user-fixed` for `android.permission.POST_NOTIFICATIONS`, so the owner is
   still asked the first time; the run's folder removed; the owner's files
   compared with before, as `duo-run` does.

For the owner to try it, the same without the test folder: a `.testrun`
holding only the `--update_url` line (that start only; nothing is saved to
the owner's settings), the mock left running, the port forwarded.

## Clips and screenshots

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

## Device details

- adb is Windows' (`adb.exe`, run from WSL with mirrored networking;
  the scripts take another from `ADB`). The Duo's address and port are
  what `adb.exe devices` lists (`adb.exe mdns services` when it isn't
  connected yet); the port changes whenever wireless debugging restarts.
- Paths on the device: `/storage/emulated/0/RetroDS/` (log
  `retrods.log`, `states/`, `art/`, `cache/`, `launch.log`, `bios/`), ROMs in
  `/storage/emulated/0/ROMs/snes/`, `psx/` and `dreamcast/` beside it.
- The Dreamcast's discs there are `.chd`; `scripts/duo-run.sh dc STATE
  SCRIPT` finds Code: Veronica's, whose states load from either form. A
  game's VMU card (`<product>.A1.bin`) is beside its disc unless a Saves
  folder is set, and **`scripts/install-duo.sh`'s backup doesn't take it**.
- Screenshots of each display: `adb.exe exec-out screencap -d DISPLAY_ID
  -p > file.png` with the ids from `dumpsys SurfaceFlinger --display-id`
  (plain `screencap` came back black). The top display (game activity) is
  logical display 0, the bottom (second screen) display 2.
- Test taps without the owner: `adb.exe shell input -d 0 tap X Y` (top
  display coordinates); the log's `touch down on screen ...` lines show
  where RetroDS put it. Only tap where it can't upset the game.
- Debug logging (`RETRODS_DEBUG`) can't be switched on at runtime on
  Android; the log has the 5-second frame lines and touch lines.
- RetroDS starts a new `retrods.log` each time it opens: pull it before
  the owner opens the app again.
- If the app seems to stall after "joystick without mapping" in the log,
  the Duo is asleep or its lid is closed (`dumpsys power`:
  `mWakefulness=Asleep`): the app is in the background and paused, not
  hung.
- The pairing port and the connect port both change when wireless
  debugging restarts; a Duo that won't connect may need pairing again.
- Frame lines in the log (every 5 seconds) are the place to look for slow
  frames: `top screen: redrawn N of M frames`, `drawing ... waited`.

## What has gone wrong before

- **Touches at 1.5 times their place** (Nov 22, 2026): about half the
  touches on the top screen came out at x 1.5, y 1.125 - 135. SDL's
  renderer rewrites every `SDL_FINGER*` event by the viewport set at the
  moment the event is pushed, from whichever thread pushes it; Java's UI
  thread pushed touches while the game thread had the second screen's
  viewport set. The fix: Java's touches are RetroDS's own SDL event type
  (`android_touch_event`), handled at the top of `ui.c`'s event loop.
  Never push `SDL_FINGER*` events from another thread. For a touch bug,
  pull the log and compare Java's positions with the native `touch down on
  screen` lines. Tap thresholds are in game pixels (the screens are about
  400 ppi).
- **A crash only a fresh boot shows** (#29, Dec 4, 2026): Symphony of the
  Night crashed a few seconds into any fresh disc boot, from Nov 25 to
  v1.1.0, because every test had resumed from a state. Each game has a
  fresh-boot case, run under the sanitizers (a read past a buffer crashes
  on the Duo and does nothing on the PC without them).
- **Android's text boxes stay on the top screen** (Dec 12, 2026, #90): on
  the bottom display the keyboard never came up and the controls didn't
  come back after closing. Dialog fields use the `AlertDialog.Builder`'s
  themed context, or they are dark grey on dark grey.
- **The second display at 120 Hz** (#21, parked): the game holds 59.9 fps
  but the second display's `eglSwapBuffers` takes 6 to 8 ms a frame (0.59
  at 60 Hz) though its interval is 0, so the map is redrawn on about 40%
  of frames and judders. Half-rate pacing and a swap interval of 2 didn't
  cure it. The owner plays at 60 Hz.
- **The game at half speed while the second screen changed on every frame**
  (Dec 26, 2026, #233): Donkey Kong Country 3's letters flying, Donkey Kong
  Country and A Link to the Past walking about. For a while each redraw
  that follows another waits about 22 ms, then it doesn't, so a run can look
  fine. **The cause isn't known:** it was seen on one Duo, the only one
  measured, and RetroDS sends both screens from the game's own thread, so
  any wait there is the game's. Match display rate makes no difference.
  `ui_present` rests the screen without the game for a
  frame or two after each redraw, for a second after a frame held up so (the
  log: "rested a frame"). To look for it, run the same scene from several
  moments, with no pictures taken: a `SHOT` takes 300 ms and hides it.
- **A texture the GPU is drawing from is never written:** uploading into a
  shown texture made drivers wait (slow frames with the dungeon map up).
  Map pieces use two textures each, written by turns, and upload only on
  change.
- **Work on the game's thread shows as slow frames:** the minute's
  seen-record save took 19 to 58 ms there (now copied on the game's
  thread, 0.4 to 1.4 ms, and written on another); the art screen ran at
  45 fps because `game_paths` ran every frame (5 ms on Android's shared
  storage).
- **Video clips:** the encoder needs a recordable EGL config and its own
  shared context (it made nothing without), and the drain thread must be
  synchronised with the game's (the game froze).
- **Yoshi's Island's art run** takes about 34 s on the Duo the first time
  (12 s on the PC); "Loading . . ." (YI-24) covers it. bsnes keeps each
  core copy's last save in `cache/core-a/`: a "fresh" start
  without the player's `.srm` once showed the old save (fixed in
  `emu.c`'s `save_open`: the cartridge's RAM is cleared before the
  player's save is loaded).
