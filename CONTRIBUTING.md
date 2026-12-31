# Contributing to RetroDS

Thanks for wanting to help. RetroDS is a small project with a clear idea of what it is: your favourite classics, with the second screen they never had. Before anything else, read [Philosophy](wiki/Philosophy.md). It explains why the second screens look and work the way they do, and most decisions about what gets built follow from it.

The project's owner decides what goes in and tests every change on a dual-screen handheld (a Retroid Pocket Duo). Nothing counts as working until it has run on a real device.

## Reporting a bug

The quickest way to a fix is a bug report made by RetroDS itself:

1. Right after the problem shows, open RetroDS's menu (tap the game screen or press Back), go to the **System** tab and choose **Submit a bug report** at the bottom, then say in a line what went wrong. The report keeps the last 10 seconds or so of the game before the menu opened: every button pressed and every touch on either screen, the settings that change what happens, which second-screen page was showing, and the end of RetroDS's log. That's enough to play the problem back on a computer exactly as it happened, and to turn it into a test once it's fixed. It works for PlayStation games too. (For a problem outside a game, in the game list or the settings, **Submit a bug report** is also in the game list's Settings > System: that one holds the log and the settings.)
2. Copy the zip it makes, from the `bug-reports` folder inside the `RetroDS` folder, to a computer or phone.
3. [Open a new issue](../../issues/new/choose) with the **Something's wrong** form, give it a short title (the game and what's wrong), and drag the zip into the description.
4. Say which game and release (USA, Japan...), what you were doing, what you expected and what happened instead, your device and RetroDS's version (Settings > System > Updates shows it).

A video clip helps too, for anything that moves: turn on **Video clips** once (the game list's Settings > Speed and Sound), then **Save clip** in the menu keeps the last 15 seconds, 30 seconds or minute of both screens and the sound, in `Pictures/RetroDS`.

If the report can't be made, RetroDS's log helps: `RetroDS/retrods.log` says what the app was doing (it names your games' files, nothing else about you). RetroDS starts a new one each time it opens, so copy it before opening the app again.

**Have a handheld RetroDS hasn't been tested on?** (Anything but the Retroid Pocket Duo and the AYN Thor.) Send a bug report even if nothing's wrong: from version 2.0.1 it names your device's maker, model and chip, which is how RetroDS learns to recognize it and set it up properly (Run-ahead, screen sizes, the gap between the screens). Say in its note that it's for your device.

**Never attach games, BIOS files or anything copyrighted.** The bug report leaves your ROM out on purpose.

## Asking for a game or a feature

Open an issue with the **A game for the second screen** form ([new issue](../../issues/new/choose)), saying which game, which release, and what its second screen would show. Some things help a request along:

- **Check that it fits the philosophy.** A second screen is made from the game's own screens (its map, its items, its menu) in the game's own art. Requests for new panels, on-screen controls, or presentations the game never had are usually turned down.
- **Check whether it already exists.** If a port, a decompilation project or a mod already gives the game a second screen on Android handhelds, RetroDS would rather point you there than do it again.
- **Say what you know.** Where the game keeps its map, a disassembly or a RAM map that covers it, saved states at useful moments (described, not attached if they hold anything copyrighted): all of this makes a game much easier to take on.

## Before you write code

For anything bigger than a small fix, open an issue first and say what you plan to do. It saves you work on something that won't be merged, and it's where the owner says whether a change fits. Changes to what a game's second screen shows, new games and new systems always start there.

## Building

RetroDS builds for Android (arm64) and the Linux desktop. The desktop build is what you develop and test with.

```sh
scripts/setup-host.sh      # once: SDL2 into deps/, the cores into ../cores, the app and the harness
make                       # build/host/retrods
make tools                 # build/host/retrods-harness (needs libpng)
```

The emulators are libretro cores (bsnes, SwanStation, Flycast), built by `scripts/build-cores.sh` beside the repository with RetroDS's patches from `scripts/cores/`. The app finds its core through `RETRODS_CORE`, or `bsnes_libretro.so` beside the program.

The Android APK is built by `scripts/build-android.sh` on GitHub Actions ([`.github/workflows/android.yml`](.github/workflows/android.yml)), on every pull request. Pull requests from forks get a debug-signed APK, which won't install over a release build: try your change on the desktop first, and the owner tries a signed build on the device before it's merged.

## Changing a game's second screen

Every supported game has a rules page in [`docs/games/`](docs/games/), written in the player's terms. The order is always the same:

1. **Rules first.** Change or add a rule in `docs/games/<game>.md`. Rules are numbered per game (`SM-7`, `ALTTP-10`, `SOTN-3`) and numbers are never reused: a rule that's dropped stays, marked *retired*, with the date and why.
2. **Then the code.** Game-specific code lives in its own files: `src/smmap.c` and `src/game_sm.c` for Super Metroid, `src/alttp*.c` and `src/game_alttp.c` for A Link to the Past (`src/alttp_retranslation.c` and `src/game_alttp_retranslation.c` for its Retranslation Redux, a changed copy whose module has A Link to the Past's as its base), `src/smw.c` and `src/game_smw.c` for Super Mario World, `src/yi.c` and `src/game_yi.c` for Yoshi's Island, `src/ff6.c` and `src/game_ff6.c` for Final Fantasy VI, `src/sotn.c` and `src/game_sotn.c` for Symphony of the Night, `src/dkc.c` and `src/game_dkc.c`, `src/dkc2.c` and `src/game_dkc2.c`, and `src/dkc3.c` and `src/game_dkc3.c` for the three Donkey Kong Country games (`src/dkcart.c` unpacks the last two's pictures), `src/mmx.c` and `src/game_mmx.c` for Mega Man X, and `src/game_dc.c` for every Dreamcast game. Each game's file ends with its **module**: its row of the table of game modules (`src/modules.c`), with its game codes (a Super Nintendo game is keyed by the CRC32 of its ROM, a PlayStation or Dreamcast game by its disc's serial), its names, and the hooks the play session calls (`draw`, `touch`, `tick` and the rest). Nothing outside the file tests for the game: to change what it draws or does, change the function its row names; if it needs something no hook gives, that is a new hook, not a test in `game.c`. [`docs/ARCHITECTURE.md`](docs/ARCHITECTURE.md#adding-or-changing-a-game), Adding or changing a game, walks through one game's module and says where to look for what; `src/modules.h` documents each hook.
3. **Then the tests.** A case in `tests/regress/<game>.json` that says in words what should be seen and names the rule it checks. A drawn screen is checked against the game's own screen, pixel for pixel. A fix gets a case that fails without it ([`docs/TESTING.md`](docs/TESTING.md) has the format and the tools).

A few rules hold for every game:

- **Read freely, write rarely.** RetroDS reads the game's memory, video memory and cartridge. It writes to the running game only for something the player chose (switching an item), exactly as the game's own menu would, through the one gate in `writes.h` / `emu_apply`, and only to addresses the game's rules page lists. Writes are made between frames. (RetroAchievements runs in casual mode only.) Pressing the game's own buttons is better still.
- **Cores are patched only to read.** Games are never patched for a second screen.
- **The game screen is the game.** It changes only where the second screen takes something over, and every such change is listed in the game's rules as an exception.
- **When unsure, show less.** The logo or the last good picture beats something wrong.
- **No fixed picture sizes.** The framebuffer size is a runtime value (hi-res, overscan, other systems).

## Testing

[`docs/TESTING.md`](docs/TESTING.md) has the detail. In short:

- **Look at it.** `scripts/look.sh GAME STATE SCRIPT` runs the real app without a window at a Duo's two screen sizes and writes one picture of both screens as the handheld is held (or a frame sheet for anything that moves). `fresh` as the state powers the game on with no save. Open the pictures at full size; for anything visible, put them in the pull request with a line on what you expected and what you saw.
- **The suite.** `scripts/check-games.sh` builds everything and runs every game's cases (`tests/regress/`); `--changed` runs what your branch touches with short soaks (a game's own cases, or a short set across the app and each game when shared code changed; a few minutes: what `scripts/pr-check.sh`, the one check before a pull request, runs), and a game's tag or case names just those. Games whose ROM it can't find are skipped. Most cases start from the owner's test states and compare with approved pictures: the states and pictures aren't in the repository (they come from the games), only the pictures' hashes are (`tests/golden/`), so on your machine many will say a state is missing: run what you can, say so in the pull request, and the owner runs the whole suite before merging.
- **The theme check.** `tools/theme_check.py` opens every UI page RetroDS draws in all 14 combinations of Light/dark mode and Color, and checks that the selected item stands out and that nothing keeps a fixed colour outside the theme; it writes a contact sheet per page to `build/themes/sheets/`: look at it, that's how whether the colours read well is judged. It needs Super Mario World (USA). A new page or component (a menu, a notice, a card) isn't done until it's added to the check and passes: add a run's script and the page's mark in its `RUNS`.
- **A new game** goes into the suite as [`docs/TESTING.md`](docs/TESTING.md#adding-a-game-to-the-suite) says, Adding a game to the suite: its row in `tools/games.py`, its rules page, its module's line on Help's Supported Games list, its files on `tools/regress_changed.py`'s lists, its cases (every rule, a fresh boot), its soak (longer than a short one), its pages in the theme check. `tools/suite_check.py` fails, naming what's missing, until each is done.
- **The harness** (`build/host/retrods-harness CORE ROM OUTDIR SCRIPT`) runs the core frame by frame from a script: load and save states, hold buttons, wait on the game's memory, take pictures, read and write memory. Its commands are listed at the top of `tools/retrods-harness.c`, a game's own at the top of `tools/harness_<game>.c`. SNES addresses are written as the CPU sees them (`7E0998`).
- **Never let a test write beside your ROMs.** `look` and the suite use scratch folders; if you run the app yourself, always pass `--save_dir` in a scratch folder (by default battery saves are written beside the ROM).
- **Say where you measured.** Frame rates and timings are tagged *host* or *device*.
- **On a device**, if you have a dual-screen Android handheld you can install a debug build on: say what you tried and on which device. Before a merge, the owner tries every change on a Retroid Pocket Duo.

## Translations

The interface's text is English in the code and translated through `.po` files in `assets/i18n/` ([`docs/I18N.md`](docs/I18N.md)). After adding or changing any player-facing string, or moving one to another file, run:

```sh
python3 tools/i18n.py all
```

and commit what it changes. The i18n check on pull requests fails otherwise (the template names each string's files, not its lines, so moving code within a file changes nothing). `src/i18n_data.c` is generated: never edit it by hand. Corrections and new languages are welcome as pull requests to the `.po` files.

## Style

- **Readable over clever.** C (gnu11) that builds without warnings under the Makefile's `-Wall -Wextra`; Python for tools and references.
- **No new dependencies.** Images load with stb_image and libwebp, already in the tree.
- **Comments say why**, and what a value means in the game ("`$0998`: the game state, `$08` in play").
- **Player-facing text** is short and friendly, and follows the owner's text rules (Dec 7, 2026):
  - **Sentence case** everywhere but proper nouns: Take screenshot, Close game, Undo save. A slot is a name ("Load Slot 2?").
  - **Title Case for Settings' page and group names** (In-Game, Look and Feel, Dual Screens, Speed and Sound, Library Art); a setting's own name stays in sentence case (Top screen art).
  - **US spelling** (center, color).
  - **A confirmation names the action as a question** ("Save over Slot 2?", "Close game?").
  - **The screenshot and clip card's buttons** sit as the face buttons do, left to right: Share (Y, Android only), Cancel (B: deletes the file), Save (A or START, lit).
  - **Steps for another app** (Cocoon FE, ES-DE) say what to do or give a menu path, never a button: those depend on the device and the player's mapping. Nothing tells a player to edit `retrods.cfg` or use a keyboard.
  - A changed string costs a pass through nine languages: batch casing and wording changes, and run `python3 tools/i18n.py all` after any.
- **No em dashes** in docs, comments or commit messages: use a colon, a comma or parentheses.
- **Names:** the app is RetroDS everywhere (`retrods`, `RETRODS_*`). Some code and docs inherited from GBA DS still say GBA DS where they describe its games: leave those.

## Pull requests

- Fork the repository and branch from **`retrods`**, the main line. Open the pull request into `retrods`. (`main` and `dev` mirror GBA DS, which RetroDS grew from: don't target them.)
- Keep it to one change. Small commits, one idea each, with messages that say what changed and why.
- Don't force-push once someone has reviewed the pull request.
- In the description: what changed, why, the issue it belongs to, how you tested it (host or device), and screenshots for anything visible. If players will notice the change, suggest a line for the [changelog](CHANGELOG.md).

Before you ask for a review:

- [ ] `make` and `make tools` build without new warnings
- [ ] `scripts/check-games.sh --changed` run (what passed, and what couldn't run without the owner's test data)
- [ ] `look` pictures attached with what you expected and saw, if anything visible changed
- [ ] `tools/theme_check.py` run, if a menu, notice or other UI page changed or was added (a new one added to it)
- [ ] a case for what you changed or fixed, in `tests/regress/<game>.json`
- [ ] `tools/suite_check.py` passes (a new page in the theme check, a new game in the suite) and warns about no new file (each on a list in `tools/regress_changed.py`)
- [ ] `python3 tools/i18n.py all` run, if any player-facing string changed
- [ ] the game's rules page updated first, if what a game shows changed

## Never committed

- **Games, BIOS files, save states, battery saves, memory cards.** Not as test data, not zipped. Describe a state you used instead ("Crateria, at the ship"), or give the harness script that makes it.
- **Game graphics.** RetroDS ships no game art: everything on a second screen comes from the player's own copy as it runs.
- **Snes9x**, or any core whose licence isn't compatible with GPLv3. Snes9x is fine for experiments on your own machine, never for the repository or a build.
- **Signing keys, tokens and passwords.**

## Licence

RetroDS is GPLv3 only ([LICENSE](LICENSE)). By opening a pull request you agree that your contribution is licensed the same way. Code from elsewhere must be GPLv3-compatible and keep its notice.

Disassemblies and decompilations (the Super Metroid bank logs, usdasm, zelda3, sotn-decomp and others) are used as references for addresses and data formats only. Don't copy their code into RetroDS, and credit the ones you used in your pull request so they can go in the README's credits.
