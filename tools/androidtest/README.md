# Android code paths on the desktop

`build.sh` builds `build/host/retrods-android`: the desktop app compiled with
`__ANDROID__`, with the files here standing in for `src/android.c`'s Java
glue. It runs headless like the normal desktop build, so the Android-only
code in the shared files can be tried and looked at before a CI APK:
Settings (Folders, Hotkeys, Updates), the second display drawn with the GPU
(ui.c), the APK update path (update.c, http.c), touch on either screen.

    scripts/setup-host.sh && make     # once
    tools/androidtest/build.sh

It needs nothing beyond the desktop build (no GLES or NDK headers: the
parts that would, video clips' encoder, are stood in for). It also lays
the cores out as the APK has them, `build/host/android-cores/libsnes_a.so`
to `_c` and `libswanstation.so` (copies of `build/host/`'s), where the
program looks unless `RETRODS_CORE_DIR` says otherwise.
`scripts/pr-check.sh` builds it when a pull request changes Android-side
code (`tools/regress_changed.py android`: `android.c` and `.h`, this
folder, `android/`, the Makefile, the sources with an `#ifdef
__ANDROID__`) and always with `--full` (#82), so a function added to
`android.c` without a stand-in here shows there.

`build.sh asan` builds `build/host/retrods-android-asan`, the same under
the address and undefined-behaviour sanitizers (`build.sh plain asan`:
both, side by side). `smoke.sh` runs every build there is for a moment:
the game list, Settings, a game and its pause menu, then quit, with the
GPU's renderer and the software one; a crash or a sanitizer's report fails
it (#120). The check runs it after building. Run the sanitizers' build by
hand with `ASAN_OPTIONS=detect_leaks=0:detect_stack_use_after_return=1`:
what the recorded draws read after its time (a texture pair in a caller's
local) is a report every time with it, and a crash only sometimes without.

Run it like the desktop app, with these on top:

    SDL_VIDEODRIVER=offscreen SDL_AUDIODRIVER=dummy SDL_RENDER_DRIVER=opengles2 \
    RETRODS_WINDOW=1024x768 STUB_SECOND=1280x960 RETRODS_HOME=DIR SHOTDIR=DIR \
    build/host/retrods-android --state-dir=DIR/st --rom-dir=ROMS --input-script=SCRIPT

- `RETRODS_WINDOW` is the activity's window (screen 1, the touch screen);
  `STUB_SECOND=WxH` the second display (default 1024x768).
  `STUB_SECOND=none`: one display only (a phone, a Surface Duo); with
  `STUB_HINGE=84 STUB_HINGE_LONG=2784`, a hinge of 84 pixels across the
  middle when the window's long side is 2784 (a Duo spanned, issue #48). Each frame drawn
  on the second display is saved as `SHOTDIR/second-NNNN.bmp`; the script's
  `SHOT:` captures the activity's window only.
- `PICKED=PATH`: what Android's folder picker answers (Settings > Folders).
- `RA_USER` / `RA_PASS`: what the RetroAchievements sign-in box answers.
  HTTP (RetroAchievements, updates, SteamGridDB) goes through the `curl`
  command, its headers from a file of their own (never on the command line).
- `STUB_TEXT`: what Android's text boxes answer (SteamGridDB's key and
  search, a bug report's note); without it they're cancelled.
- Video clips: available, so their rows (Speed and Sound, the pause menu's
  System page) and Save Clip show as on a device, but nothing is recorded
  (`stubs_clip.c`: the encoder is the NDK's); `STUB_CLIPS=0`, unavailable.
  `STUB_MEDIA=DIR` stands for Pictures/RetroDS (else the state folder's).
- `STUB_MIC=blow@1.5` (or `quiet`, `broken`): a microphone, for Blow on the
  cartridge (#268; `stubs_mic.c`), so `mic.c`'s Android half runs here; in
  real time, so without `RETRODS_SYNC`. Not allowed yet with
  `STUB_MIC_ASK=yes` or `no`, which answers Android's question.
- `STUB_GAP_MM`: the screens' gap Android gives by the model's name (the Duo's).
- Menu haptics (#109): the "device" vibrates unless `STUB_VIBRATOR=0`;
  each request is a line, `stub: menu ticks 3, in 0 ms, 45 ms apart`.
- Updates: `--update-url=http://127.0.0.1:8098/repos/iosue-iulianus/retro-ds/releases/latest`
  with `tools/update_mock.py --apk FILE` (unset the proxy variables for
  127.0.0.1). The "installer" copies the APK to `$STUB_INSTALLED` and
  answers after 1.5 s with `$STUB_INSTALL`: 1 asking to confirm (default),
  -2 cancelled, -3 another signing key, -4 no room, -5 an older build.
  What the panel says brings RetroDS back afterwards (#89) is
  `$STUB_REOPEN`: 0 itself, 1 a notification (default), 2 a notification
  once allowed (Android's question is "asked", then it is
  `$STUB_REOPEN_ASKED`, default 1), 3 nothing.
- `RETRODS_APP_FILES=DIR`: where data-folder.cfg is looked for (issue #34);
  the move itself (android_data_setup) isn't run here.

What it can't show: Java (the Presentation, the activity's life cycle,
the package installer, Android's pickers), real touch on two displays,
performance. Those need the CI APK on a device.

When android.c gains a function the shared code calls, the link fails
here with "undefined reference": add a stand-in to `stubs_extra.c`.
A shared file that includes an NDK header the desktop doesn't have is
left out of the link by `build.sh` with a stand-in of its own, as
`src/clip.c` is (`stubs_clip.c`).
