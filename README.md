<p align="center">
  <picture>
    <source media="(prefers-color-scheme: dark)" srcset="docs/media/retrods-logo-dark.png">
    <source media="(prefers-color-scheme: light)" srcset="docs/media/retrods-logo-light.png">
    <img src="docs/media/retrods-logo-light.png" width="360" alt="RetroDS">
  </picture>
</p>

<p align="center"><strong>These games don't need new art. Everything on the second screen comes from the game itself.</strong></p>

<p align="center">Maps, menus &amp; items on a live second screen.<br>Not a Nintendo DS emulator.</p>

<p align="center"><strong>New in 2.0:</strong> Final Fantasy VI, a page for each game, and NFL 2K5 in beta through RetroDX.</p>

<p align="center">
  <img src="docs/media/game-list-art.webp" width="45%" alt="RetroDS's game list on both screens: moving through the games, each one's art and logo fading into the next on the top screen, the games as art tiles below">
  <img src="docs/media/zelda-title-sword.webp" width="45%" alt="A Link to the Past's title on both screens: the Master Sword falls from the top screen, across the gap, into the game on the bottom screen">
</p>

<p align="center">
  <a href="../../releases/latest"><strong>Download for Android</strong></a> · <a href="https://discord.gg/nRtEGnj6js">Discord</a> · <a href="https://www.instagram.com/r.etrods">Instagram</a>
</p>

<p align="center">The Discord is for questions, chat and clips. Bugs and game requests go to GitHub's <a href="../../issues/new/choose">issue forms</a>.</p>

RetroDS plays Super Nintendo and PlayStation games on dual-screen Android handhelds. The original game runs on one screen. The second shows live maps, menus, and items drawn straight from the game's own art.

Free, GPLv3. Built on the **Retroid Pocket Duo**; works on the AYN Thor or any other dual-screen Android device.

# The real game, not a port

RetroDS doesn't rebuild, rewrite or recompile your games for Android. It runs the original cartridge or disc in bsnes and SwanStation, two long-established, well-tested emulators, and draws the second screen alongside it.

- **The original game, unmodified.** Your own SNES cartridge or PS1 disc runs in bsnes or SwanStation, the same as it would anywhere else. No source port, no recompilation, no patched ROM. Save states, cheats and RetroAchievements (casual mode) work as they always have.
- **Drawn live every frame.** RetroDS reads the running game and draws the second screen after every frame, so maps and menus keep up with you at your screen's refresh rate.
- **Uses the game's own art.** Every second screen is built from the game's own tiles, sprites, and menus, only laid out for touch. Nothing gets redrawn from scratch or tacked on.
- **One app for your library.** All your SNES and PS1 games sit in one list. Supported games get their custom second screen; everything else plays with its logo, or its name, on the other screen.

# Six games so far

Every supported game has a custom second screen built around how that game stores its data. Everything it shows, and anywhere it writes back to memory, is documented on its rules page in [`docs/games/`](docs/games/).

## The Legend of Zelda: A Link to the Past

<p align="center">
  <img src="docs/media/alttp-world-map.webp" width="30%" alt="A Link to the Past: the Light World map built from what Link has seen, clouds over the rest, the player's markers on it and the MARKERS pane">
  <img src="docs/media/alttp-items.webp" width="30%" alt="A Link to the Past: the items screen over the map, in the Ice Palace">
  <img src="docs/media/alttp-dungeon-map.webp" width="30%" alt="A Link to the Past: a dungeon's map on the top screen">
</p>

- World map fills in as you explore, with the game's own clouds over undiscovered areas. Pinch or tap to zoom.
- Press X to pull up the item menu over the map, then tap an item to assign it to Y.
- Drop custom map pins to remember secrets for later.
- Full dungeon maps, floor by floor.

[Rules](docs/games/a-link-to-the-past.md) · Super Nintendo · USA

## Super Metroid

<p align="center">
  <img src="docs/media/super-metroid-map.webp" width="45%" alt="Super Metroid: Brinstar's map on the top screen, Samus in a corridor on the bottom screen">
  <img src="docs/media/super-metroid-samus.webp" width="45%" alt="Super Metroid: the SAMUS equipment page on the top screen">
</p>

- Live area map drawn straight from the pause screen, updating every room as you go. Drag and fling to scroll.
- Tap SAMUS to open the equipment page and toggle beams, suits, or gear without pausing.

[Rules](docs/games/super-metroid.md) · Super Nintendo · USA, Japan

## Castlevania: Symphony of the Night

<p align="center">
  <img src="docs/media/sotn-clip.webp" width="60%" alt="Symphony of the Night on both screens: the castle map and the rooms explored counting up on the top screen while Alucard fights through the library below">
</p>

- Live castle map straight from the game's map screen, with explored room count and completion %. Tap or pinch to zoom.
- Hit Start or swipe to move the pause menu to the second screen, widened to fit. Play it with the pad as usual; Start, triangle or a swipe back returns to the map.
- Menu windows automatically match the color set in the game's System menu.

Rewind and fast forward are disabled here since the game uses L2 and R2.

[Rules](docs/games/symphony-of-the-night.md) · PlayStation · USA (SLUS-00067)

## Super Mario World (new in 1.1)

<p align="center">
  <img src="docs/media/smw-clip.webp" width="60%" alt="Super Mario World on both screens: the level page, then the Forest of Illusion's levels and exits on the top screen over the overworld below, and on into a level">
</p>

- On the overworld, tracks every level you've entered and the exits you've found: a star for normal goals, a key for secret exits.
- Inside levels, shows a progress strip from start to goal with Mario and the midway gate, Dragon Coins collected on this run, and the run meter.
- Only lists levels you've actually entered, so it never spoils anything ahead of the game's own map.
- Built straight from the game's status bar fonts, frames, and overworld tiles. Read-only, so nothing on the second screen writes back to the game.

[Rules](docs/games/super-mario-world.md) · Super Nintendo · USA

## Super Mario World 2: Yoshi's Island (new in 1.2)

<p align="center">
  <img src="docs/media/yi-map.webp" width="45%" alt="Yoshi's Island: World 1's level panel with 1-8 chosen, the best run's stars, red coins and flowers, the 100-point progress, lives and items on the chalkboard on the top screen; the island map below, the YOSHI'S ISLAND logo where the panel was">
  <img src="docs/media/yi-level.webp" width="45%" alt="Yoshi's Island: the pause screen's tally live, with the lives, eggs, coins, star countdown and items on the top screen; Yoshi and Baby Mario in a forest level below">
</p>

- On the world map, the level panel moves to the second screen. Tap a level to move the cursor there while the map scrolls, tap a world tab to switch worlds, or hit START to jump straight in.
- Each level shows the run that set your high score (stars, red coins, and flowers), alongside your 100-point progress, lives, and all 27 items.
- Inside levels, the pause screen's tally stays live with your stars, red coins, flowers, eggs, and star countdown.
- Tap any item to use it, even mid-level: the game pauses, picks it, and uses it for you. While paused, all your items show above the tally.
- Level wipes, door stars, boss wipes, and the Toadies carrying Baby Mario off all carry across both screens.
- Built straight from the game's own panels, chalk letters, and pause screen, over a chalkboard or black background. Taps press the game's normal buttons, so nothing is written to memory.
- Optional toggles under *This game* let you mute Baby Mario's infamous crying or the countdown beeps without touching your ROM or save. (Using the in-built cheat system: similar to Game Genie)

[Rules](docs/games/yoshis-island.md) · Super Nintendo · USA (1.0 and Rev 1)

## Final Fantasy VI (new in 2.0)

<p align="center">
  <img src="docs/media/ff6-title.webp" width="30%" alt="Final Fantasy VI's title on both screens: the FINAL FANTASY III logo under the lightning on the top screen, the title's sky carried on below it, its clouds lit by the same flash, Narshe's cliffs at the bottom">
  <img src="docs/media/ff6-battle.webp" width="30%" alt="Final Fantasy VI in battle: the fight on the top screen with the party's list where the battle windows were; below, Terra's turn, her portrait, HP and MP, the enemies' names, and Fight, Morph, Magic and Item as buttons between Row and Def.">
  <img src="docs/media/ff6-target.webp" width="30%" alt="Final Fantasy VI choosing a target: Cure chosen for Terra, a button for each enemy, the party along the bottom, All and Back">
</p>

- Battles by touch: the fight stays on the game screen and the battle menu moves to the touch screen, drawn in the game's own windows, font, portraits and hand cursor. Commands, every list (Magic, Item, Lore, Rage, Dance, Magitek, Throw, Tools), Blitz with its codes, SwdTech with its gauge, and targets, with All and Back.
- A tap moves the game's own cursor and presses A, so the game's sounds and targeting rules all stay. The D-pad still works as it always has.
- Outside battle, your party while you walk: portraits, LV, HP, MP, play time, steps and Gp. The game's menus and shops open on the second screen as the game draws them, played with the pad, and a tap moves dialogue on.
- The title's sky and lightning and the march across the snowfield carry on from one screen onto the other.
- The game starts on the top screen with the menus below, unless you choose otherwise.

RetroAchievements work on Rev 1: their set doesn't support 1.0, which plays as usual without achievements, and RetroDS says so when the game starts.

[Rules](docs/games/final-fantasy-vi.md) · Super Nintendo · USA, as Final Fantasy III (1.0 and Rev 1)

## NFL 2K5, in RetroDX (Beta, new in 2.0)

ESPN NFL 2K5 plays in **RetroDX**, a separate app for Xbox games by RetroDS's maker ([its repository](https://github.com/iosue-iulianus/retrodx)): the game on the top screen, its play-call page on the bottom screen to tap. RetroDS lists it and starts it there; RetroDS doesn't emulate the Xbox.

- Choose your Xbox games folder (Settings > System > Folders, or the setup's Your games). RetroDS finds NFL 2K5 there by its disc (an `.xiso` or `.iso`), not by the file's name, and lists it tagged Beta, with what's still to set up.
- The first time you start it, RetroDS sets RetroDX up on the bottom screen: it installs RetroDX if you don't have it (downloaded from RetroDX's own releases on GitHub, checked, and installed through Android's installer), picks the graphics driver (on the Retroid Pocket Duo the recommended Turnip Duo v5.1, downloaded from its own release page and checked; a driver file of your own, or the system driver), and the resolution (3x on the Duo and the AYN Thor). On the Duo it reminds you to switch to Xbox controller style if you aren't in it.
- Every later start goes straight into the game. Exit in the game's menu brings you back to RetroDS's list.
- RetroDX is never bundled with RetroDS, and nothing is downloaded unless you choose an Xbox folder and start NFL 2K5. You bring your own disc image; RetroDX needs no BIOS or system files.

Xbox · USA · plays in RetroDX

## Your whole library

<p align="center">
  <img src="docs/media/game-list.webp" width="45%" alt="RetroDS's game list in the grid view: A Link to the Past's SteamGridDB art and logo on the top screen with the Play, Quit and Art hints; the games as art tiles below, the dock with Help and Settings">
  <img src="docs/media/pause-menu.webp" width="45%" alt="RetroDS's menu on the game screen: the save slot's picture with Save, Load and Undo load, then Resume, Restart game, Cheats, Take screenshot, Save clip, Achievements, Close game and Close RetroDS; Yoshi's Island paused on the other screen">
</p>

Any other SNES or PlayStation game plays on one screen with its logo, or its name, on the other, and so do other regional releases of the games above. The launcher keeps your last-played game up top so you can jump right back in.

**Art from SteamGridDB (optional, online):** switch on SteamGridDB art in Settings > Integrations and enter your own free API key from [steamgriddb.com](https://www.steamgriddb.com) (your profile > Preferences > API), and the launcher's top screen shows each game's hero art and logo, with where you left off in the corner. It's off unless you turn it on, it needs the internet to fetch the art (once per game; after that it's kept on the device), and Y on the game list picks other art or finds the right game when the match is wrong. Your key stays on your device (encrypted on Android) and is only sent to SteamGridDB, over https.

**Discs and cartridge labels (online):** a game starts in its own console, with its real disc or cartridge going in. The pictures of them come from the [LaunchBox Games Database](https://gamesdb.launchbox-app.com): RetroDS downloads the one for each of your games once and keeps it on the device. The logos of your consoles, on the menu RetroDS opens on, come from [Wikimedia Commons](https://commons.wikimedia.org) the same way. Settings > Integrations > LaunchBox turns both off; a game without a picture shows its logo, a console its name.

**The microphone (optional):** Android lists it among RetroDS's permissions for one small Easter egg on the Super Nintendo. RetroDS asks for it only when that comes up, and listens only then, for 15 seconds at most. The sound is never saved and never leaves the device: it's looked at a twentieth of a second at a time in memory, then wiped, and RetroDS uses no network meanwhile. Say no and everything still works; Easter Eggs in Settings > Look and Feel turns it off altogether.

Tap the game screen or press Back for the menu: save states with undo, screen layout and scaling (4:3 or Pixel Perfect), shaders, and global or per-game controls. Also there: video clips (Save clip keeps the last 15 seconds, 30 seconds or minute of both screens and the sound, in Pictures/RetroDS), cheats, RetroAchievements (casual mode), ten languages, and on the Super Nintendo rewind (L2) and fast forward (R2).

**Run-ahead** (on by default on the Retroid Pocket Duo and the AYN Thor with the Snapdragon 8 Gen 2, off on the Thor Lite and other devices, where you can turn it on) shows what you press a frame or two sooner on the game screen; the second screen, sound, saves and achievements still run from the real game. It is more work for the handheld: on the Retroid Pocket Duo, High performance mode is recommended for Symphony of the Night and Yoshi's Island with Run-ahead on. AYN Thor users are probably fine on standard performance.

# Move your saves to real hardware

RetroDS doesn't use custom save formats. A Super Nintendo save is standard cartridge SRAM, byte for byte. A PlayStation save is a raw 128 KB memory card image: the same bytes an SD memory card like the MemCard PRO keeps as `.mcd`.

Play Super Metroid on the bus, copy the save to a flash cart, and finish it on your SNES and CRT at home. Or open it in RetroArch, on a MiSTer, or on PC. Going the other way works too: drop a save from your cartridge or another emulator next to the game and RetroDS will load it.

**Today: copy the file across yourself.**

| System | RetroDS's save | To real hardware | Also works in |
|---|---|---|---|
| Super Nintendo | `ROMs/snes/<game>.srm` (battery SRAM) | your SNES via FXPak or EverDrive | RetroArch, MiSTer, Snes9x |
| PlayStation | `ROMs/psx/<game>.srm` (raw card image: rename it to `.mcd`) | your PSX via MemCard PRO | RetroArch, MiSTer, DuckStation |

**Planned: plug in the SD card.**

1. Plug in the SD card from your EverDrive, FXPak, MemCard PRO or PSxMemCard.
2. RetroDS recognizes the device and backs up every save on the card first.
3. Pick a direction: send your RetroDS saves to the card, or bring the card's saves into RetroDS.

# Getting set up

| System | Emulator | Games | ROM folder | BIOS |
|---|---|---|---|---|
| Super Nintendo | [bsnes](https://github.com/libretro/bsnes) | `.sfc` `.smc` `.swc` `.fig` `.zip` | `ROMs/snes` | not needed |
| PlayStation | [SwanStation](https://github.com/libretro/swanstation) | `.cue` with its `.bin` tracks, `.chd`, `.pbp` | `ROMs/psx` | your own, required: `scph5501.bin` for US games |

1. **Install the APK.** Grab `retrods-vX.Y.Z-android.apk` from the [latest release](../../releases/latest) and install it on your handheld (Android asks once to allow installing apps from your browser or file manager). Grant **All files access** so saves live in shared storage.
2. **Copy over your games.** Drop your games into `ROMs/snes` and `ROMs/psx`. PlayStation games also need your own BIOS in `RetroDS/bios`. Other folders can be chosen in Settings > System > Folders.

```text
/storage/emulated/0/
├── ROMs/
│   ├── snes/        Super Nintendo games (battery saves go beside them, .srm)
│   └── psx/         PlayStation discs, .cue + .bin, .chd or .pbp (memory card saves beside them, .srm)
└── RetroDS/
    ├── bios/        scph5501.bin (never included)
    ├── states/      save states and their pictures, settings
    ├── art/         your games' art, a folder for each system: discs, labels, logos, heroes
    ├── cache/       what RetroDS can make or download again
    ├── logos/       your own logos for the game list and second screen (optional)
    ├── overlays/    your own overlays (optional)
    └── cheats/
```

3. **Launch and play.** RetroDS checks for updates each time the game list opens, and can install them in-app without touching your games, saves, or save states (Settings > System > Updates to check now or switch it off).

**Starting your games from another app (optional).** Settings > Integrations sets RetroDS up in two frontends:

- **Cocoon FE:** choose Export player files. It saves `snes.yaml` and `psx.yaml` in `RetroDS/cocoon`. In Cocoon FE, import both as custom players (Settings > Library & Data > Platforms > Custom players), then make RetroDS a platform's Default Player (Settings > Library & Data > Platforms) or one game's Player (edit the game).
- **ES-DE:** switch on RetroDS in ES-DE, then quit ES-DE and open it again. RetroDS is the first emulator for its Super Nintendo and PlayStation games, and ES-DE's other emulators are still there (edit a game's metadata, then Alternative emulator, to use another for one game). Switching it off takes RetroDS out again.

Any other frontend can start a game with `io.github.iosue_iulianus.retrods/.LauncherActivity`, a `VIEW` intent and the game's file or `content://` URI.

# How it actually works

- **Built on libretro cores.** RetroDS runs lightly patched bsnes and SwanStation cores ([`scripts/cores/`](scripts/cores/)) so it can read live RAM and VRAM. After every frame, it renders the second screen from the game's own tiles and data.
- **No bundled game assets.** RetroDS doesn't ship any copyrighted art. Everything drawn on the second screen comes from your own copy of the game.
- **Minimal, documented memory writes.** When a tap changes game state, like equipping an item, RetroDS writes the exact same values the game's own menu would, gated to the addresses listed on its rules page, between frames, all or nothing, logged. Symphony of the Night, Super Mario World and Yoshi's Island are read-only.
- **Verified against the original.** Each second screen is spec'd out in its rules page before any code is written, then checked pixel-for-pixel against the game's real screens ([`scripts/check-games.sh`](scripts/check-games.sh)).

The full statement of what goes on the second screen, and why, is [Philosophy](wiki/Philosophy.md).

# Origins

RetroDS started as a fork of [GBA DS](https://github.com/kyannon/gba-ds), to explore what could be done with other systems. Once the Super Nintendo was running, it was clear that other systems were within easy reach, and RetroDS became its own project.

# Contributing

Bug reports, game requests and pull requests are welcome. Bugs and game requests go to the [issue forms](../../issues/new/choose); for questions, chat and clips, join the [Discord](https://discord.gg/nRtEGnj6js). [CONTRIBUTING.md](CONTRIBUTING.md) says how: the in-app bug report, what makes a game a good fit, building, the rules every second screen follows, testing, and what a pull request needs. Start with [Philosophy](wiki/Philosophy.md): it explains why the second screens look and work the way they do.

## Building

Android (arm64) and the Linux desktop, which is used for development and testing.

```sh
scripts/setup-host.sh      # SDL2, bsnes and SwanStation, the app and the test harness
make && make tools         # build/host/retrods, build/host/retrods-harness
scripts/check-games.sh      # every game's cases (finds your ROMs beside the repo; docs/TESTING.md)
```

The Android APK is built by `scripts/build-android.sh` on GitHub Actions ([`.github/workflows/android.yml`](.github/workflows/android.yml)). The harness (`tools/retrods-harness.c`) drives the cores from a script: button presses, states, memory, pictures. [`CONTRIBUTING.md`](CONTRIBUTING.md) says how to help, [`docs/TESTING.md`](docs/TESTING.md) how changes are tested, and [`CLAUDE.md`](CLAUDE.md) has the development notes.

## Credits

- **[GBA DS](https://github.com/kyannon/gba-ds)** by kyannon, the Android base RetroDS is built on: the game list, the menus and settings, the two-screen Android app.
- **The emulators' developers:** [bsnes](https://github.com/bsnes-emu/bsnes) by Near (byuu) and its contributors, and its [libretro port](https://github.com/libretro/bsnes); [SwanStation](https://github.com/libretro/swanstation), libretro's fork of Stenzek's [DuckStation](https://github.com/stenzek/duckstation), and its contributors; [libretro](https://www.libretro.com), whose API lets RetroDS load them.
- **The people who took these games apart,** whose work told RetroDS where to look: P.JBoy's Super Metroid bank logs ([sm_disassembly](https://github.com/insanefirebat/sm_disassembly)), spannerisms' A Link to the Past disassembly ([usdasm](https://github.com/spannerisms/usdasm)), snesrev's [zelda3](https://github.com/snesrev/zelda3) and [smw](https://github.com/snesrev/smw), IsoFrieze's Super Mario World disassembly ([SMWDisX](https://github.com/IsoFrieze/SMWDisX)), Raidenthequick and TheGreekBrit's Yoshi's Island disassembly ([yoshisisland-disassembly](https://github.com/brunovalads/yoshisisland-disassembly)), everything8215's Final Fantasy VI disassembly ([ff6](https://github.com/everything8215/ff6)), p4plus2's Donkey Kong Country 2 disassembly ([DKC2-disassembly](https://github.com/p4plus2/DKC2-disassembly)), the Mega Man X memory maps of [Data Crystal](https://datacrystal.tcrf.net/wiki/Mega_Man_X/RAM_map), [TASVideos](https://tasvideos.org/GameResources/SNES/MegamanX/RAMMap) and tjsander's [boss rush reference](https://github.com/tjsander/megaman-x-bossrush), and the [sotn-decomp](https://github.com/Xeeynamo/sotn-decomp) project (Xeeynamo and contributors). Used as references for addresses and formats only: no code from them.
- **[RetroAchievements](https://retroachievements.org)** and its rcheevos library.
- **[SteamGridDB](https://www.steamgriddb.com)** and the artists who share their work there, for the optional launcher art.
- **The [LaunchBox Games Database](https://gamesdb.launchbox-app.com)** and the people who scan their discs and cartridges for it, for the pictures of them.
- **The 3D consoles' makers,** under [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/), changed for RetroDS (how, and links to each: [`assets/consoles/CREDITS.md`](assets/consoles/CREDITS.md)): the Dreamcast by Zerescas, the PlayStation by Lars Maes with its disc reader from Juan Galindo's, the Super Nintendo by Manny Ruiz, the prototype Xbox by epickermit.

## Not affiliated

RetroDS is an independent fan project, not affiliated with, endorsed by or sponsored by Nintendo, Sony Interactive Entertainment, Konami, Square Enix, Retroid, AYN, the GBA DS project, or any company whose games or hardware it runs on or mentions. All trademarks belong to their owners. RetroDS includes no games, BIOS files or game graphics; the pictures on this page are of RetroDS running the owner's own copies.

## Licence

GPLv3 only ([LICENSE](LICENSE)), as GBA DS. Third-party parts keep their own licences:

- bsnes, with RetroDS's memory patch: GPLv3
- SwanStation, with RetroDS's video memory patch: GPLv3 (its sources GPLv2 or later; what it bundles is listed in the APK's licence notices)
- SDL2: zlib licence
- rcheevos (`third_party/rcheevos`): MIT
- libwebp (`third_party/libwebp`): BSD 3-clause
- libchdr (`third_party/libchdr`): BSD 3-clause, with the LZMA SDK (public domain) and zstd (BSD)
- the CRT shaders (`third_party/crt-shaders`): crt-gdv-mini by guest(r) and metallic77, crt-pi by davej, zfast-crt by Greg Hogan, each GPLv2 or later
- the 3D consoles (`assets/consoles`): Creative Commons Attribution 4.0; the room they're lit by, from three.js: MIT
- Barlow and Noto Sans JP / KR / SC / TC subsets (`assets/fonts/`): SIL Open Font License 1.1
- stb headers (`src/stb_*.h`): public domain or MIT
- the libretro API header (`src/libretro.h`): MIT
