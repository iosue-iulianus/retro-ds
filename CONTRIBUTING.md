# Contributing to RetroDS

Thanks for wanting to help. RetroDS is a small project with a clear idea of what it is: your favourite classics, with the second screen they never had. Before anything else, read [Philosophy](wiki/Philosophy.md). It explains why the second screens look and work the way they do, and most decisions about what gets built follow from it.

The project's owner decides what goes in and tests every change on a dual-screen handheld (a Retroid Pocket Duo). Nothing counts as working until it has run on a real device.

## Reporting a bug

[Open a new issue](../../issues/new/choose) with the **Something's wrong** form, give it a short title (the game and what's wrong), and say:

- which game and release (USA, Japan...), what you were doing, what you expected and what happened instead;
- your device and RetroDS's version (Settings > System > Updates shows it).

Then show it, the more the better:

- **A video clip** is best for anything that moves. Turn on **Video clips** once (in the game list's Settings > Speed and Sound, or the System tab of RetroDS's menu in a game); after that, **Save clip** in RetroDS's menu (tap the game screen or press HOME) keeps the last 15 seconds, 30 seconds or minute of both screens and the sound, in `Pictures/RetroDS`.
- **A screenshot**: **Take screenshot** in the same menu saves both screens to `Pictures/RetroDS`.
- **RetroDS's log**: `RetroDS/retrods.log` says what the app was doing (it names your games' files, nothing else about you). RetroDS starts a new one each time it opens, so copy it before opening the app again.

A built-in bug report that records the last seconds of play so the problem can be replayed exactly is coming to the menu in the next release.

**Never attach games, BIOS files or anything copyrighted.**

## Asking for a game or a feature

Open an issue with the **A game for the second screen** form ([new issue](../../issues/new/choose)), saying which game, which release, and what its second screen would show. Some things help a request along:

- **Check that it fits the philosophy.** A second screen is made from the game's own screens (its map, its items, its menu) in the game's own art. Requests for new panels, on-screen controls, or presentations the game never had are usually turned down.
- **Check whether it already exists.** If a port, a decompilation project or a mod already gives the game a second screen on Android handhelds, RetroDS would rather point you there than do it again.
- **Say what you know.** Where the game keeps its map, a disassembly or a RAM map that covers it, saved states at useful moments (described, not attached if they hold anything copyrighted): all of this makes a game much easier to take on.

## Before you write code

For anything bigger than a small fix, open an issue first and say what you plan to do. It saves you work on something that won't be merged, and it's where the owner says whether a change fits. Changes to what a game's second screen shows, new games and new systems always start there. Before you start on an issue, check the [project board](https://github.com/users/iosue-iulianus/projects/1): **Next** is what the owner has picked, **In progress**, **Waiting on Duo** and **In review** are taken, and **Backlog** is open for discussion.

## Building

RetroDS builds for Android (arm64) and the Linux desktop. The desktop build is what you develop and test with.

```sh
scripts/setup-host.sh      # once: SDL2 into deps/, the cores into ../cores, the app and the harness
make                       # build/host/retrods
make tools                 # build/host/retrods-harness (needs libpng)
```

The emulators are libretro cores (bsnes, SwanStation), built by `scripts/build-cores.sh` beside the repository with RetroDS's patches from `scripts/cores/`. The app finds its core through `RETRODS_CORE`, or `bsnes_libretro.so` beside the program.

The Android APK is built by `scripts/build-android.sh` on GitHub Actions ([`.github/workflows/android.yml`](.github/workflows/android.yml)), on every pull request that can change the APK (a docs-only one skips the build and still passes: [`scripts/ci/needed.sh`](scripts/ci/needed.sh)). Pull requests from forks get a debug-signed APK, which won't install over a release build: try your change on the desktop first, and the owner tries a signed build on the device before it's merged.

## Changing a game's second screen

Every supported game has a rules page in [`docs/games/`](docs/games/), written in the player's terms. The order is always the same:

1. **Rules first.** Change or add a rule in `docs/games/<game>.md`. Rules are numbered per game (`SM-7`, `ALTTP-10`, `SOTN-3`) and numbers are never reused: a rule that's dropped stays, marked *retired*, with the date and why.
2. **Then the code.** Game-specific code lives in its own files: `src/smmap.c` and `src/game_sm.c` for Super Metroid, `src/alttp*.c` and `src/game_alttp.c` for A Link to the Past, `src/smw.c` and `src/game_smw.c` for Super Mario World, `src/yi.c` and `src/game_yi.c` for Yoshi's Island, `src/sotn.c` and `src/game_sotn.c` for Symphony of the Night. A Super Nintendo game is keyed by the CRC32 of its ROM (`src/profiles.c`), a PlayStation game by its disc's serial.
3. **Then the tests.** A drawn screen is checked against the game's own screen, pixel for pixel, with the Python references in `tools/` and the harness (`scripts/check-games.sh`). A fix gets a check that fails without it.

A few rules hold for every game:

- **Read freely, write rarely.** RetroDS reads the game's memory, video memory and cartridge. It writes to the running game only for something the player chose (switching an item), exactly as the game's own menu would, through the one gate in `writes.h` / `emu_apply`, and only to addresses the game's rules page lists. Writes are made between frames. (RetroAchievements runs in casual mode only.) Pressing the game's own buttons is better still.
- **Cores are patched only to read.** Games are never patched for a second screen.
- **The game screen is the game.** It changes only where the second screen takes something over, and every such change is listed in the game's rules as an exception.
- **When unsure, show less.** The logo or the last good picture beats something wrong.
- **No fixed picture sizes.** The framebuffer size is a runtime value (hi-res, overscan, other systems).

## Testing

- **The second screens' check:** `scripts/check-games.sh --sm ROM --alttp ROM --smw ROM --yi ROM` builds the harness and compares the games' second screens with the games' own screens and the Python references (a game whose ROM isn't given is skipped). Run it before any pull request that touches a second screen; `--only NAME` runs one check, `--out DIR` keeps the pictures. Many checks start from test states that live outside the repository (they hold pieces of the games, so they can't be shared): on your machine those will report a missing state. Run what you can and say so in the pull request; the owner runs the whole check before merging.
- **The harness** (`build/host/retrods-harness CORE ROM OUTDIR SCRIPT`) runs the core frame by frame from a script: load and save states, hold buttons, tap, take pictures, read and write memory. Its commands are listed at the top of `tools/retrods-harness.c`. SNES addresses are written as the CPU sees them (`7E0998`). It's also how to make your own test states.
- **The app headless:**

  ```sh
  SDL_VIDEODRIVER=offscreen SDL_AUDIODRIVER=dummy SDL_RENDER_DRIVER=software \
  RETRODS_WINDOW=1920x2040 RETRODS_SCREENS=1920x1080,1280x960 \
  build/host/retrods --rom-dir=DIR --state-dir=SCRATCH --save_dir=SCRATCH \
    --input-script=SCRIPT ROM
  ```

  `RETRODS_SCREENS` stands in for a Duo's two screens. **Always pass `--save_dir` in a scratch folder**: by default battery saves are written beside the ROM.
- **Look at it.** For a visual change, render screenshots and look at them before asking anyone to try a build. Put them in the pull request with a line on what you expected and what you saw.
- **Say where you measured.** Frame rates and timings are tagged *host* or *device*.
- **On a device**, if you have a dual-screen Android handheld you can install a debug build on: say what you tried and on which device. Before a merge, the owner tries every change on a Retroid Pocket Duo.

Better testing tools (pictures of both screens as held, one command for every game's cases, bug reports that replay touches) are on their way in the next release.

## Translations

The interface's text is English in the code and translated through `.po` files in `assets/i18n/` ([`docs/I18N.md`](docs/I18N.md)). After changing any player-facing string, or moving code that holds one, run:

```sh
python3 tools/i18n.py all
```

and commit what it changes. The i18n check on pull requests fails otherwise (most often only line numbers have moved). `src/i18n_data.c` is generated: never edit it by hand. Corrections and new languages are welcome as pull requests to the `.po` files.

## Style

- **Readable over clever.** C (gnu11) that builds without warnings under the Makefile's `-Wall -Wextra`; Python for tools and references.
- **No new dependencies.** Images load with stb_image and libwebp, already in the tree; `.chd` discs with libchdr.
- **Comments say why**, and what a value means in the game ("`$0998`: the game state, `$08` in play").
- **Player-facing text** in plain sentence case, short and friendly.
- **No em dashes** in docs, comments or commit messages: use a colon, a comma or parentheses.
- **Names:** the app is RetroDS everywhere (`retrods`, `RETRODS_*`). Some code and docs inherited from GBA DS still say GBA DS where they describe its games: leave those.

## Pull requests

- Fork the repository and branch from **`retrods`**, the main line. Open the pull request into `retrods`. (`main` and `dev` mirror GBA DS, which RetroDS grew from: don't target them.)
- Keep it to one change. Small commits, one idea each, with messages that say what changed and why.
- Don't force-push once someone has reviewed the pull request.
- In the description: what changed, why, the issue it belongs to, how you tested it (host or device), and screenshots for anything visible. If players will notice the change, suggest a line for the [changelog](CHANGELOG.md).

Before you ask for a review:

- [ ] `make` and `make tools` build without new warnings
- [ ] `scripts/check-games.sh` run, if a second screen is touched (what passed, and what couldn't run without the owner's test states)
- [ ] screenshots attached with what you expected and saw, if anything visible changed
- [ ] `python3 tools/i18n.py all` run, if any player-facing string changed
- [ ] the game's rules page updated first, if what a game shows changed

## Never committed

- **Games, BIOS files, save states, battery saves, memory cards.** Not as test data, not zipped. Describe a state you used instead ("Crateria, at the ship"), or give the harness script that makes it.
- **Game graphics.** RetroDS ships no game art: everything on a second screen comes from the player's own copy as it runs.
- **Snes9x**, or any core whose licence isn't compatible with GPLv3. Snes9x is fine for experiments on your own machine, never for the repository or a build.
- **Signing keys, tokens and passwords.**

The `no-game-data` check on every pull request ([`scripts/ci/no-game-data.sh`](scripts/ci/no-game-data.sh)) refuses games' files by name or by their first bytes, pictures and clips, and files over 2 MB. A picture of the project's own (an icon, a README picture the owner wants) goes in [`scripts/ci/game-data-allow.txt`](scripts/ci/game-data-allow.txt) in the same pull request.

## Licence

RetroDS is GPLv3 only ([LICENSE](LICENSE)). By opening a pull request you agree that your contribution is licensed the same way. Code from elsewhere must be GPLv3-compatible and keep its notice.

Disassemblies and decompilations (the Super Metroid bank logs, usdasm, zelda3, sotn-decomp and others) are used as references for addresses and data formats only. Don't copy their code into RetroDS, and credit the ones you used in your pull request so they can go in the README's credits.
