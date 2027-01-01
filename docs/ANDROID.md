# Android

How the Android side of RetroDS works. The game, the menus and the second
screens are the same C as on the desktop; Android adds a small Java layer
(`android/app/src/main/java/io/github/iosue_iulianus/retrods/`), the glue
in `src/android.c`, and the APK build (`scripts/build-android.sh`; how to
get it onto a device, and what has gone wrong there before:
[`docs/DEVICE.md`](DEVICE.md)).

The story of how it got here (GBA DS's Android port: GammaOS, the
milestones, the measurements behind the performance choices) is the old
version of this page: `git show 383d2fe2:docs/ANDROID.md`.

## The activities

- **`LauncherActivity`**: the app icon and what frontends start. It is
  translucent and out of Recents. It starts the game activity and closes;
  All files access is asked for by the setup's first page (below, #81). A game to
  play straight away comes as an intent extra (`rom`, also `ROM`, `path`,
  `file`, `bootPath` and other names frontends use) or as the intent's data
  (`VIEW` with a `file://` or `content://` URI, a bare path too). A file
  another app only shares through a provider is copied in first. One it
  can't read at all is passed on by where it was meant to be (or its name),
  so the game list says it couldn't find it rather than opening with
  nothing said (#53: Cocoon FE sent a file under a name it no longer had).
  What frontends sent and what came of it goes to `launch.log`.
- **`RetroDsActivity`**: the game (SDL's activity). It runs in a task of
  its own (`singleTask`, its own `taskAffinity`) and is started on the
  default display, since GammaOS put the launcher's task on either display.
  A frontend asking for another game while one is running: the running
  game saves and closes, and the new one starts. The process exits when
  the activity finishes, since the native side keeps its state in statics.
- **`RetroDsHereActivity`**: the same activity in the launcher's own task,
  used only with one display (a phone, a Surface Duo), where a new task
  would open on one screen and lose the player's span (issue #48 on GBA DS).
- **`SecondScreen`**: the second display, an Android `Presentation`
  holding a `SurfaceView`. The native side draws into its surface; its
  touches go to the native side.
- **`Http`**: HTTPS for RetroAchievements, updates and SteamGridDB, called
  from native threads through `android.c` (Android has no curl, and this
  way the system's certificates are used).

**Menu haptics** (#109, `docs/MENUS.md`): `RetroDsActivity.menuTicks(n,
delayMs, gapMs)` plays n of Android's built-in ticks
(`VibrationEffect.EFFECT_TICK`, the touch usage, so Android's own touch
feedback setting applies and a new tick cuts off the one before) from a
timer on the UI thread; `hasVibrator()` says whether the device can.
Before Android 10 there is no built-in tick: a 20 ms buzz. Which ticks and
when is the native side's (`haptics.c`). What a device played is in its
own log: `adb shell dumpsys vibrator_manager`.

Start a game by hand: `adb shell am start -n
io.github.iosue_iulianus.retrods/.LauncherActivity --es rom
/storage/emulated/0/ROMs/snes/GAME.sfc`.

## Folders and All files access

RetroDS asks for **All files access** (`MANAGE_EXTERNAL_STORAGE`; fine for
an app installed from its APK) so the game list can read ROMs in any
folder, keep saves beside them, and read and write the RetroDS folder and
other apps' (ES-DE's, Cocoon's). It asks on the setup's first page, **Your
files** (#81, the owner's pick, Dec 13, 2026), in RetroDS's look: why, then
**Allow**, which opens Android's page for it (`RetroDsActivity.askForFiles`),
or **Not now**. Until it's allowed RetroDS works from its own folder; back
from Android's page with it allowed, RetroDS closes and starts again
(`restartApp`, as for a frontend's other game), now in the RetroDS folder,
where the setup opens afresh at Welcome. Not now is remembered
(`filesNotNow`): a reminder at each start that its data goes if the app is
uninstalled. (Before #81 the launcher asked in a dialog before the game
started.)

Folder-by-folder grants (Android's picker) aren't enough: they give
content links, not paths, and the cores, multi-file discs and frontends'
launches need paths. The app's own folder alone is deleted on uninstall
and hidden from file managers on Android 11 and later.

Folders are chosen in **RetroDS's own folder picker** (`folderpick.c`,
#157, the owner, Dec 18, 2026: the D-pad and both screens, in RetroDS's
design): with All files access it lists the storage itself, from
**Internal storage** (`/storage/emulated/0`) and each SD card or drive in
`/storage`. Without it, Android's picker (`ACTION_OPEN_DOCUMENT_TREE`,
`pickRomFolder`, its tree turned into a path) opens instead, as before.

| What | Where |
|---|---|
| RetroDS's data folder | `/storage/emulated/0/RetroDS/` (with All files access), else the app's own folder (`Android/data/...`, deleted on uninstall) |
| In it | `states/` (save states, settings files), `art/` (the games' art, `folders.h`), `cache/` (the ROMs as played, downloads), `bios/` (the player's `scph5501.bin`), `cheats/`, `overlays/`, `logos/`, `patches/`, `retrods.cfg` if the player makes one, `retrods.log`, `launch.log` |
| ROMs | `/storage/emulated/0/ROMs/snes/` and `/storage/emulated/0/ROMs/psx/` by default, Dreamcast discs in the `dreamcast` folder beside the Super Nintendo's; Settings > System > Folders chooses others (`library.cfg`: `rom_dir`, `rom_dir_psx`, `rom_dir_dc`) |
| Battery saves | beside the ROM, or a save folder chosen in Folders |
| Screenshots and clips | `/storage/emulated/0/Pictures/RetroDS/`, told to the media store so the gallery shows them |
| `data-folder.cfg`, `rotation.cfg` | the app's own storage (`getFilesDir()`), read before the native side starts |

Settings > System > Folders can also move the data folder elsewhere
(`data_dir` in `data-folder.cfg`): at the next start `android_data_setup`
moves everything over, and ROM and save folders inside the old one move
with it. The first start of RetroDS copies what's in the old "SNES DS"
folder (`RetroDsActivity.importSnesDs`; the list is in
`RetroDS/imported-from-snes-ds.txt`).

**Never uninstall to fix something:** without All files access the
states are in the app's own folder and go with it.

## Two displays

The game activity is on the default display (the Duo's top screen); the
`Presentation` goes on the other one, at that display's own size and
pixel density (`nativeSetDisplay`, `nativeSetPpi`). Which of the two the
game is on is the Game screen setting (`swap`); until the player sets it,
the screen closer to 4:3 gets the game (the Duo's bottom one).

Both screens are drawn with the GPU: the second display's surface gets an
EGL surface sharing SDL's context (`android_second_begin` /
`android_second_end`), kept current while only that screen changes. The
software path posts finished frames to the second display from a thread
of its own (`present_thread`), since waiting for that display's refresh on
the game loop capped the game at 30 fps.

Touches on both displays come through Java (`nativeTouch`,
`nativeMainTouch`) as RetroDS's own SDL event type
(`android_touch_event`), positions as fractions of the display: on the
Duo, SDL's own finger positions were rewritten by its renderer's viewport
and came out wrong.

**Draw calls are recorded and played back later** on Android (`RECORD(...)`
in `ui.c`), so an SDL texture colour or alpha mod set round one `ui_*` call
and put back after it never reaches the picture: pass it through the op
(`ui_image_alpha`). The desktop draws at once and doesn't show the bug.
For the same reason **the texture pair given to a `ui_image*` call must
outlive the frame**: the op keeps the pair's address and reads it again at
playback (so a picture freed in between draws nothing), and a pair in a
local of the caller's is gone by then. The game list's logo was one (#120):
the desktop Android build crashed as the list opened, and a device read
whatever was left on the stack (on the Duo, the logo's own pointer still,
by luck). `tools/androidtest/smoke.sh` under the sanitizers shows one.

**Android's own text boxes** (a sign-in, a key, a bug report's note) open on
the game activity's display, the top screen: on the second display the
keyboard never came up and the controls didn't come back after closing.
Their fields use the `AlertDialog.Builder`'s themed context (else dark grey
on dark grey).

In the background (Home, the app switcher, another app on top) the
second screen is hidden (`onStop`) and shown again (`onStart`): Android
leaves a `Presentation` up otherwise, showing RetroDS's last picture and
keeping that display awake.

**One display** (a phone, a Surface Duo whose two screens are one
display): both screens are laid out in the one window (`ui.c`'s
`layout_screens`, by the window's shape: side by side when wide, above
each other when tall, one screen when neither). On a spanned Surface Duo
`android_hinge_gap` leaves the hinge's pixels out, and the screens go
above each other held tall, side by side held wide.
Settings > System > Rotation (Auto, Portrait, Landscape; `rotation.cfg`)
holds the window one way; with two displays it is always landscape.

## The back gesture

With gesture navigation, a swipe in from a screen's side is Android's Back.
Where a module's second screen is played on to its sides (`edges` in
`modules.h`: ChuChu Rocket, CCR-16), `game.c`'s `edges_update` has it kept off
that window alone (`RetroDsActivity.gameEdges`,
`setSystemGestureExclusionRects`), and given back as soon as the play stops or
the menu opens. Android's limit of 200 dp a side doesn't hold for a window
with its bars hidden as ours are. To see it: `dumpsys window`, each display's
`mSystemGestureExclusion`.

## Buttons

- Android keeps HOME, so **BACK** stands in for it (SDL's back button is
  trapped): BACK opens the pause menu in a game and steps back inside it
  (as B), goes back on the game list's pages, Settings and Help, and is
  the hotkey button (Settings > Controls > Hotkeys). The menu's combo
  defaults to **Select + Start**.
- **What the buttons send** (device, the Duo, Dec 13, 2026, `getevent -lp`
  and its key layout): Back and Select both come from the one controller,
  "Retroid Pocket Controller" (`Vendor_2022_Product_3001.kl`): Back as
  `KEY_BACK` (Android's `KEYCODE_BACK`), Select as `BTN_SELECT`
  (`KEYCODE_BUTTON_SELECT`); HOME (`KEY_HOME`) is Android's. SDL makes
  `KEYCODE_BACK` from a controller its controller's back button, the one
  Select is, so Back acted as Select (#124). `RetroDsActivity.dispatchKeyEvent`
  now sends Back to SDL as a key (`SDL_SCANCODE_AC_BACK`, which `ui.c`
  makes `B_HOME`) when the controller also has its own Select
  (`InputDevice.hasKeys(KEYCODE_BUTTON_SELECT)`). A controller without a
  separate Select keeps SDL's way: its Back is its Select. A Back that
  comes from no controller (a phone's, a keyboard's) was a key already.
  The AYN Thor's Back and Select are untested (host only: no Thor); by the
  same rule its Back opens the menu whether it comes from its controller
  (with a Select of its own) or from the system's keys.
- GammaOS reports face buttons by their printed labels (SDL's A is the
  right button); `ui.c` turns that back into positions unless the player
  mapped the controller with Settings > Controls > Map buttons
  (`controllers.txt`).
- Touch on the game screen opens the menu, as on the desktop.

## The microphone (#268)

`RECORD_AUDIO` is in the manifest for one scene, Blow on the cartridge
([its rules](MENUS.md)), so Android lists the microphone among RetroDS's
permissions for everyone. `src/mic.c` is the only file that opens it: AAudio,
one channel at 16,000 a second, read in 50 ms pieces on a thread of its own;
the unprocessed source where the device has one, else voice recognition's (the
others are cleaned of wind and breath). Not in low latency mode, where AAudio
keeps buffers of its own in the app.

Android's question is an activity over RetroDS: `onPause`, but no `onStop`, so
SDL goes on. `RetroDsActivity`'s `onPause` tells `mic.c` at once
(`nativeInFront`), on Android's thread, whatever the game's is doing: the
microphone closes, and doesn't open until `onResume`.

To see when it was open on a device: `adb shell dumpsys media.audio_flinger`
(its record threads), `adb shell cmd appops get io.github.iosue_iulianus.retrods
RECORD_AUDIO`.

## Updates

Settings > System > Updates, and a check each time the game list opens or
the app comes back (at most every ten minutes): `src/update.c` reads
GitHub's `releases/latest`, takes the `-android-update.apk` (released as
`-updater-android-update.apk`, so it is listed after the plain one; or the
plain `-android.apk` when a release has no update file), downloads it to
`cache/update/`, checks its size and SHA-256, and hands it to Android's
`PackageInstaller` (`RetroDsActivity.installApk`). Android then asks the
player to confirm (and the first time, to allow RetroDS to install apps);
it closes RetroDS as it installs. The installer's answers come back
through `installStatus`: cancelled, another signing key (a test build
installed), an older build than the one installed (`DOWNGRADE`), no room.

**Coming back after the update** (#89). Android closes RetroDS to install
over it, so the old version can't open the new one, and from Android 10 an
app may not start an activity from the background: the installer hands its
answer over with its own leave to start one switched off
(`PackageInstallerSession.sendOnPackageInstalled`,
`setPendingIntentBackgroundActivityLaunchAllowed(false)`, Android 14 and 16
both), so an activity `PendingIntent` as the session's receiver doesn't
help. What Android gives is `ACTION_MY_PACKAGE_REPLACED`, to a receiver in
the manifest, in the new version: `UpdatedReceiver`.

- It acts only on an update RetroDS started itself: `installApkFor` leaves
  a mark (the app's preferences, `update`) as it hands its own APK over,
  dropped on a cancel or a failure and not trusted after 15 minutes. A
  build installed from the PC does nothing here.
- It starts `LauncherActivity` (the game list). That works on Android 8 and
  9, and wherever Android lets it (the player gave "Display over other
  apps", which RetroDS never asks for). A blocked start says nothing to the
  app, so 1.5 seconds later, if no activity of RetroDS's was made, it posts
  the notification **"RetroDS was updated. Tap to open."** (channel
  `updates`, shown at the top at once, no sound); the tap opens the game
  list, and any start of RetroDS removes it.
- Notifications need the player's yes from Android 13
  (`POST_NOTIFICATIONS`). The updater asks once ever, as the player chooses
  **Update now** and before the download (`android_reopen_ask`, SDL's
  permission request, waited for on the update's thread); that it asked is
  in the updates' own file (`states/update.cfg`, `asked_notifications`),
  not the app's preferences, so a Duo run in `test-run/` doesn't use up the
  owner's question. The update panel says why before it asks, and what will
  happen after (`UpdateInfo.reopen`, `android_reopen_how`: opens by itself,
  tap the notification, or open it again yourself when notifications
  aren't allowed).
- Checked on the Duo (Android 16, Dec 15, 2026) with real updates
  (`docs/DEVICE.md`, "A real update on the Duo"): the start is blocked
  ("Background activity launch blocked!", `BAL_BLOCK`), the notification is
  up a second later at the top of the top screen for a few seconds, then in
  the shade; its tap opens the game list. With notifications refused,
  nothing is shown, and the panel had said to open RetroDS again. A cancel
  in the installer leaves the update offered. Android 8, 9 and the Thor not
  checked: no such device here.

Release builds are signed with the release key, so an update keeps the
app's data. On the desktop, the update path is tried against
`tools/update_mock.py` (`docs/TESTING.md`, "Updates").

## RetroDX (#128)

NFL 2K5 plays in RetroDX, a separate app (iosue-iulianus/retrodx, named
hakux-ds until Dec 18, 2026), through
its handoff, version 1 (hakux-ds `ds/docs/handoff.md`): intents, never
RetroDX's files. `src/retrodx.c` holds RetroDS's side (finding the game,
the device table, the releases, the one-time setup); it talks to Java
through one call, `android_retrodx` (a request, lines joined by `\n`), and
one answer, `RetrodxBridge.nativeAnswer`.

- **Found by its package only**, `io.github.iosue_iulianus.retrodx`
  (declared in `<queries>`), never its app name; its actions and meta-data
  keep that prefix in its debug build, whose package adds `.debug` (the
  tests: `retrodx_debug_test=1`, never installed by RetroDS). Its version is
  the meta-data `...HANDOFF_VERSION`, read without starting it.
- **SETUP** (`startActivityForResult`): `games_folder` (the Xbox folder's
  path), `driver` (`system`, or `package` with the driver ZIP as the data:
  a `content://` URI from `RetrodxFiles`, RetroDS's own read-only provider
  for the app's cache, `retrodx/`, with a read grant) and `render_scale`
  (an int). Its answer: `status`, `missing`, `driver_error`,
  `render_scale` (absent: a RetroDX from before dev-6, offered as an
  update). What was set up is kept in `states/retrodx.cfg`, with RetroDX's
  `firstInstallTime`: RetroDX installed again is set up again.
- **LAUNCH** on the main display (`setLaunchDisplayId(DEFAULT_DISPLAY)`),
  the image by path. RetroDS going to the background ends the start; Exit
  in the game brings RetroDS's list back.
- **Installing RetroDX**: only when the player starts NFL 2K5 without it.
  The newest release from GitHub's list (pre-releases included) from the
  one this RetroDS was tested with (`RDX_MIN_TAG`), its size and SHA-256
  checked, into `cache/retrodx/`, handed to `PackageInstaller` as the
  updater's APK is (`installApkFor`; deleted once the installer has its copy), answered through the same
  `installStatus`. dev-5 and dev-6 share a version code (9), so a RetroDX
  too old shows only in its answer.
- **A newer RetroDX** (the owner, Dec 14, 2026: as RetroDS offers its own):
  looked for when the game list opens, at most every ten minutes, only
  with update checks on and RetroDX installed; its release is its version
  code less 100 (`info`'s third field; hakux-ds #94: every release before
  dev-7 is 9, taken as dev-6). Offered at NFL 2K5's start (Update RetroDX,
  Not now: that version not offered there again, `states/retrodx-skip.cfg`)
  and on Integrations' row (Update to dev-N). The tests read
  `RETRODS_TEST_RETRODX_RELEASES` (`tests/data/retrodx-releases.json`)
  instead of GitHub.
- **The driver**: the device table (`DEVICES`, the same entries and
  detection as RetroDX's `RecommendedSettings.kt`) pins the Duo's Turnip
  Duo v5.1 by URL, size and SHA-256, downloaded from its own release page.
  A file of the player's is copied into the cache under its own name
  (RetroDX stores a driver by the name it's given).
- **Opening RetroDX** (Settings > Integrations, RetroDX): `open` starts its
  `...action.SETTINGS` where `resolveActivity` finds it (hakux-ds #88),
  else its launcher intent (its library), with `FLAG_ACTIVITY_NO_ANIMATION`.
- **The controller style**: the Duo's XBox style shows as its gamepad
  2022:3002 ("Xbox Wireless Controller"); no app may change it (the
  workspace's findings, #128), so the setup shows the owner's banner.

## Speed

- A **performance hint session** (`APerformanceHint`, Android 13+, looked
  up at run time) tells the system each frame's deadline and its actual
  work, so it raises the CPU clock before frames run late. Its target is
  half a frame. Settings > Speed and Sound > Performance, **Set to max**,
  gives it a target of about a third of that, so the system keeps the clock
  near full speed (warmer, shorter battery).
- The game thread's priority is raised (nice -10, or less where refused).
- `pin_cores` (pinning threads to the fast cores) made no difference on
  the RG DS Plus and is off by default. `vsync = 1` in `retrods.cfg` is for
  testing.
- The native code is built for any ARMv8.0 (`-march=armv8-a`), so older
  chips such as the Retroid Pocket Duo Lite's run it.

## Devices

- **Retroid Pocket Duo** (the owner's): the top screen (1920x1080) is
  display 0, the game activity's; the bottom one (1280x960) is display 2,
  the `Presentation`'s. The gap between the pictures is 25 mm
  (`android_screen_gap_mm`, used by Gap between screens' Automatic). Both
  run at 120 Hz; the second screen's map can judder there (#21, open).
  The sizes are measured: RetroDS's own log on the owner's Duo (Nov 26,
  2026) and Retroid's specs (1080p and 960p, both AMOLED at 120 Hz).
  Screenshots of each display: `adb exec-out screencap -d ID -p` with the
  ids from `dumpsys SurfaceFlinger --display-id`.
- **AYN Thor**: two displays, the top 1920x1080 and the bottom 1240x1080
  (landscape); the gap between the pictures is 20 mm (two players'
  measures, Dec 9, 2026). No device here: checked at its sizes on the
  desktop (`docs/devices.csv`).
- **Anbernic RG DS and RG DS Plus** (GammaOS, GBA DS's devices): Android
  opens apps on display 0, the bottom touchscreen, so the game activity is
  on the bottom screen and the `Presentation` on the top one.
- **Surface Duo, phones**: one display, above.

## Trying Android code on the desktop

`tools/androidtest/` builds the desktop app with `__ANDROID__` and stand-ins
for the Java side (`build/host/retrods-android`): the second display at any
size (`STUB_SECOND=WxH`, or `none` for one display, with a hinge), the
folder picker, the sign-in box, the update path, the menus' Android-only
rows (Video clips, Folders, Rotation). `scripts/pr-check.sh` builds it,
plain and under the sanitizers, and runs it for a moment (`smoke.sh`, #120)
when a pull request changes Android-side code, and with `--full`. Its
README says how.
