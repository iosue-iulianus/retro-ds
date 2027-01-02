# Architecture

How RetroDS is put together: the cores, what each game's second screen is
made from, how a game is added or changed (its module), a map of `src/`,
how it builds, and what is still GBA DS's.
Read it when a task touches code you don't know yet; `CLAUDE.md` has the
few facts every change depends on.

RetroDS is a libretro frontend: Super Nintendo games run in bsnes and
PlayStation games in SwanStation, on dual-screen handhelds. One screen
shows the game; the other shows a second screen RetroDS draws itself from
the game's cartridge or disc and its memory, or the game's logo.

## The cores

- **`emu.c` is written against the libretro API, not against one core.**
  The core is a swappable `.so`. Releases ship bsnes and SwanStation (both
  GPLv3, as RetroDS is). Snes9x is for experiments on your own machine
  only: its licence is non-commercial and not GPL-compatible, so it is
  never distributed, committed or bundled.
- **Core copies, not instances.** bsnes and snes9x keep their state in
  globals, so each running game (the live one, the hidden copy, the
  logo's) is a separately loaded copy of the core (`system.c`'s
  `coreCopies`: 3 for the Super Nintendo, 1 for the PlayStation). Android:
  bsnes built once and packed under three sonames (`libsnes_a.so`,
  `libsnes_b.so`, `libsnes_c.so`), SwanStation once (`libswanstation.so`),
  each `dlopen`ed. Linux host: the same `.so` copied to several paths.
  A `fork()` per capture is fine for host experiments and never used on
  Android: forking a multithreaded ART/SDL process keeps only the calling
  thread and can deadlock.
- **The cores are patched only to read** (`scripts/cores/`):
  `bsnes-memory.patch` hands out the game's memory and video RAM (fast PPU
  only) and a Super FX or SA-1 cartridge's battery RAM as the save (bsnes
  gave none, so Yoshi's Island never saved), and
  `swanstation-vram.patch` the PlayStation's video memory. Two things in
  bsnes's patch go further, both written down in `docs/DECISIONS.md`:
  `retrods_hide` (`emu_hide`), which leaves layer 3 out of the picture's
  first lines and one sprite at a place, for Super Mario World's status
  bar when the player hides it (SMW-21), and `retrods_hide_sprites`
  (`emu_hide_sprites`), the same for the sprites of Donkey Kong Country's
  counters (DKC-7), told by their tiles and place; and a fix to
  `Interface::cheats`, which lost a kept code's undo and on-state each
  time a code was added, so cleared cheats stayed in the game. And for
  run-ahead (#135): a frame the frontend flags as run ahead
  (`GET_AUDIO_VIDEO_ENABLE` with the fast-savestates flag) sends no sound
  to bsnes's resampler, which is outside its states, and draws nothing
  when no picture is wanted either, as bsnes's own run-ahead does; without
  the flag nothing changes. Its accessors are still named `snesds*`.
  And one exception in SwanStation's (#183, in `docs/DECISIONS.md`):
  `swanstation-states.patch` widens one bound in its check of a state's
  timing events, from a frame to its own CPU slice, so it takes back the
  states it saves itself (it had refused one two seconds into Symphony of
  the Night, and a refused run-ahead state restarts the PlayStation).
  And two that free memory the cores kept after each game closed (#209,
  there too): `flycast-close.patch`, and `bsnes-threads.patch`, one line
  that frees each chip's stack as bsnes is unloaded.
  `bsnes-watch.patch` is in no build of RetroDS: it makes the mapping kit's
  own bsnes (`docs/MAPPING.md`, #213), which tells the harness what the
  processor reads, writes and runs. It too only looks. So do
  `swanstation-watch.patch` and `flycast-watch.patch` (#226), for the kit's own
  SwanStation and Flycast.
- **Game identity.** Super Nintendo: the CRC32 of the ROM with any
  512-byte copier header stripped (file size % 1024 == 512), not the
  internal header checksum. PlayStation: the disc's serial from its
  `SYSTEM.CNF` (`SLUS-00067`, `disc.c`).
- **The picture's size is a runtime value:** 256x224 normally, 512 wide in
  hi-res, 239 lines with overscan, and the PlayStation's own sizes.
  Nothing new may assume a fixed size (`GBA_W` / `GBA_H` are being
  retired).

## How a second screen is made

Each game gets whichever way fits it (Philosophy 7), and each is checked
against the game's own screen:

- **Drawn from the game's ROM and RAM:** Super Metroid's map and SAMUS
  page, A Link to the Past's items and dungeon maps, Super Mario World's
  pages, Final Fantasy VI's battle pages.
- **Assembled from the live game's own pictures:** A Link to the Past's
  overworld, from the ground layer in video RAM as Link sees it.
- **The game's own drawing read from video memory:** Symphony of the
  Night's castle map.
- **The game's own pictures taken on a hidden core copy:** Yoshi's
  Island's glyph sheet and world panels (YI-7), and every game's logo.
- **The game's own screen moved over:** Symphony of the Night's menu,
  Final Fantasy VI's menus outside battle.
- **The logo,** when nothing else fits.

Capture on the hidden copy (`mapcap.c`) stays in the code, used by no
game. There are no renderer patches (GBA DS's `emu_hud_*`, `emu_hide_*`,
`SpriteRule` are gone); covering a piece of the game screen (Super
Metroid's mini-map) is a frontend draw, listed in the game's rules.

## The games, in short

Each game's rules, addresses and data formats are its page in
`docs/games/`; this is only what the code does, to find your way.

- **Super Metroid** (`src/smmap.c`, `game_sm.c`).
  The map and SAMUS page are drawn from the ROM and RAM, pixel-exact
  against the game's pause screen (`tools/sm_map.py`, the harness's
  `smmap` and `smtoggle`), scrolled on the GPU (drag, fling, glide). A tap
  on an item on the SAMUS page switches it (the write exception, SM-10);
  the reserve mode switch isn't done. No hidden copy runs for it.
- **A Link to the Past** (`src/alttp.c`, `alttp_dungeon.c`,
  `game_alttp.c`; ALTTP-1 to 17). The items screen (tap to select, a write
  exception) with the zoom pane; X for the map. Outdoors the world is
  assembled from the game's own ground layer as Link sees it (video RAM, a
  core patch; the strips by area boundaries taken during the scroll), the
  game's own clouds over the rest with a puffy edge, Link's sprite
  walking, the world map's goal markers, the player's own markers, pinch
  and tap zoom over the whole top screen. In dungeons, the dungeon map as
  the game draws it (tiles decompressed from the ROM, its background
  black). The items slide over the map with the game's own sounds. The
  logo in special areas, at game over and the menus. At the title the
  sword falls from the top screen into the game's across the gap between
  the screens (`screen_gap_mm`).
- **Symphony of the Night** (`src/sotn.c`, `game_sotn.c`; SOTN-1 to 8).
  The castle map as the game draws it with a ROOMS pane, the logo from the
  disc, and the game's own menu moved onto the second screen and widened,
  worked with the game's buttons (no memory writes). Discs as `.cue` /
  `.bin`, `.chd` or `.pbp`, with the player's `scph5501.bin`.
- **Super Mario World** (`src/smw.c`, `game_smw.c`;
  `docs/games/super-mario-world.md`). New Super Mario Bros.' lower screen
  in the game's own pieces. The collection page: the totals, a panel for
  each world laid out as its paths, branches on rows of their own once
  found (from `USA_PATHS`), the levels entered as the overworld's own
  tiles, Mario on his. The level page: the progress strip with what ends
  the room, Mario and Yoshi as the game draws them, this visit's Dragon
  Coins with the run meter, the status at the game screen's size. The
  item falls from the second screen into the game's (SMW-11, Select held
  back a moment), and the game screen's status bar is off on request
  (SMW-21, `retrods_hide`). Its settings are on the pause menu's This game
  page (SMW-20). Read from the ROM and the game's memory; two hand tables
  (`USA_REGIONS`, `USA_PATHS`), checked against the ROM's exits walk.
  Retired: the reserve tap, boss hits, Yoshi's mouth (SMW-9, 19, 18).
- **Donkey Kong Country** (USA 1.0, 1.1 and 1.2; `src/dkc.c`,
  `game_dkc.c`; `docs/games/donkey-kong-country.md`). In a level its
  counters: the KONG letters, bananas, bonus rooms, lives and animal
  tokens; on a map that world's levels with the bonus rooms still to find.
  All its art is in the cartridge uncompressed, so it's one picture made as
  the game opens, and a page is a list of its pieces (`dkc_layout`): a
  changed number costs no redraw and no upload. The game's own counters are
  left out of its screen (DKC-7, `retrods_hide_sprites`). Its pictures move
  by the game's own frame counter (DKC-13); a swipe turns to another world
  (DKC-12). Read only,
  nothing written.
- **Donkey Kong Country 2** (USA 1.0 and 1.1; `src/dkc2.c`,
  `game_dkc2.c`; `docs/games/donkey-kong-country-2.md`). The same kind of
  pages, from tables and addresses that are nearly all different, so files
  of its own: in a level the KONG letters, its DK Coin, a Kremkoin for each
  bonus room, bananas, Banana Coins and lives; on a map that world's levels
  with what's still to find. Its backgrounds and title are packed in the
  cartridge (`unpack`). Its counters are left out as the first game's
  (DKC2-7). Read only, nothing written.
- **Donkey Kong Country 3** (USA; `src/dkc3.c`, `game_dkc3.c`;
  `docs/games/donkey-kong-country-3.md`). In a level what the second
  game's page has; on a world's map its levels, each with the map's own
  flag; on the big map and in the houses the status page Wrinkly's
  television shows, live. The television is behind them all, its frame made
  longer to fit (DKC3-12), or one of three other backdrops (DKC3-16). Its counters are left out as the first game's
  (DKC3-8). Read only, nothing written.
- **Mega Man X** (USA 1.0 and 1.1; `src/mmx.c`, `game_mmx.c`;
  `docs/games/mega-man-x.md`). The game's weapons screen, live and bigger, in
  a stage; at the stage select, a page of the eight stages (MMX-12). Its art
  is packed in the cartridge
  (`unpack`); the frame is drawn at the size the screen needs from its own
  repeating tiles (`make_frame`), so the picture is sent to the GPU again
  only when that changes. A tap on a weapon writes the one beside it to the
  game's memory (one byte, `$7E0BDB`: MMX-10) and presses the game's Select L
  or Select R once, as the player set them (MMX-5); a Sub Tank is used by
  one of the game's own health capsules, written into a free place among its
  items, so the game does the filling (MMX-13). The weaknesses found (MMX-14) are kept in RetroDS's
  states (`MMXW`).
- **Resident Evil Code: Veronica** (Dreamcast, USA, both discs;
  `src/recv.c`, `recv_page.c`, `game_recv.c`; `docs/games/code-veronica.md`).
  A row beside the Dreamcast's (`dcModule`), which it takes everything else
  from. One page while the game is played: the map, the weapon, the items and
  the VMU, put together from the disc's own files and lists. Nothing is
  written: a touch is played as the game's own buttons through its own item
  screen, which stays out of sight behind the game's last picture (CV-7).
- **Mr. Driller** (Dreamcast, USA; `src/drill.c`, `game_drill.c`;
  `docs/games/mr-driller.md`). A row beside the Dreamcast's too. One
  playfield over both screens: the rows of the shaft above the game's
  picture, which the game keeps in its memory and never shows, drawn from the
  disc's art as the game's own routines draw the rest, with the game on the
  lower screen by its own Game screen setting. Its place and size come from
  the game's picture, in millimeters; the memory drawn is that of two frames
  ago, as the picture is. Outside a run the VMU is in the ring of the
  title's own backdrop (`drill_title`). Nothing is written.
- **ChuChu Rocket!** (Dreamcast, USA; `src/chuchu.c`, `game_chuchu.c`;
  `docs/games/chuchu-rocket.md`). The board in play is the game's own
  picture again, placed so the board alone fills the second screen
  (`game_picture_whole`; `shows_picture` has the frame sent to that screen's
  view too). A finger's slide writes player 1's cursor to its tile (CCR-8)
  and presses the game's own arrow button. The game's screen then has the
  rest of the game (CCR-9): `cr_draw_game`, from the disc's own textures
  (`chuchu_art.c`) and pieces kept from the picture (`Kept`).
- **Super Mario World 2: Yoshi's Island** (USA 1.0 and Rev 1; `src/yi.c`,
  `game_yi.c`; YI-1 to 24). A Super FX game. The second screen is put
  together from the game's own pictures taken on a hidden core copy (YI-7:
  the glyph sheet once per ROM, the player's world panels from a state of
  the game): the overworld page (the world panel to tap, each level's best
  run, RetroDS's own record beside the save, the items), the level page
  (the pause screen's tally live), the game screen's panel covered by the
  logo on the scroll, the game's wipes and fades carried onto the top
  screen (the boss's from its HDMA window table), the Toadies carrying
  Baby Mario up across both screens. Taps press the game's buttons (the
  D-pad walks its cursor, its tabs change world): nothing is written to
  it. The crying and beeps settings are cheat codes (YI-18).
- **Final Fantasy VI** (`src/ff6.c`, `game_ff6.c`;
  `docs/games/final-fantasy-vi.md`). The game on the first screen, its
  battle menus below as touch pages drawn from the game's data; menus
  outside battle are the game's own picture, pad only. Audited against the
  disassembly: `docs/games/ff6-coverage.md` says what was checked and how,
  `tools/ff6_cases.py` stages its battles, `tools/ff6_save.py` makes their
  saves, `tools/ff6_census.py` runs every formation.

Chips: Yoshi's Island's Super FX works. Super Mario Kart (DSP-1: bsnes
needs the firmware or HLE) is not a candidate.

Which screen has the game: `swap`, until the player sets it, follows the
screens' shapes (the one closer to 4:3 gets the game: the Duo's bottom
screen). `top_screen` only says which display is physically on top.

## Adding or changing a game

A new game's addresses come from the mapping kit: [MAPPING.md](MAPPING.md).

Everything RetroDS knows about one game hangs off one row of one table:
its **module** (`GameModule`, `src/modules.h`; the table is
`src/modules.c`, issue #14). Nothing tests for a game by name: `game.c`,
`pause_menu.c`, `library.c`, `logo.c`, `gamesettings.c` and `main.c` ask
the game's module. `src/modules.h` is the reference: each field and hook
has its comment there. This section is the way in.

**A row is a game, or a system's default.** A game's row has its game
codes (`ids`). A row without any is its system's default, for that
system's games with no module of their own: Super Nintendo and PlayStation
(the logo, or the game's name, on the other screen), Dreamcast (the
VMU, `game_dc.c`). `module_for(system, code)` gives a game its own row,
else its system's default.

**The example: Super Mario World.** Its row, `smwModule`, is at the end of
`src/game_smw.c`, under the functions it names. They are `static`: nothing
else calls them. `src/smw.c` reads the game (the ROM's tables, its memory)
and draws the pages into pixels; it knows nothing of the session and is
built into the harness too. `src/modules.c` lists the row in the table,
where Help shows it.

**A module's life, in order** (`game.c`):

1. **Before the game is known.** `game_run` has only the file's system: it
   calls the system's default's `core_options` (a Dreamcast game: the
   player's settings as Flycast's options), then opens the core.
2. **`open(rom, code)`**, once the core has the game (`ss_setup`).
   `mw_open` reads the ROM as played and says yes or no. Yes: the session
   runs on the module's hooks. No (a patched game whose tables aren't where
   they should be): on its system's default's hooks, under the module's
   names and set-up fields, so the logo still shows. A module without an
   `open` is on. Then `textures` (again whenever the GPU lost them).
3. **Each frame.** `keys` (the keys the game gets: `mw_keys` holds Select
   back while the item falls), `frozen` and `before_frame` where a module
   has them, the frame itself, then `tick` (`mw_tick`: the game's memory
   read again, the page redrawn into its pixels when it changed).
   `ahead_hold` says when no frame may run ahead (#135) and `scene_below`
   when the game belongs on the lower screen (#178).
4. **Drawing** (`draw_game`). `before_draw`, then per screen: on the game's
   screen `draw_game` (the logo in the game's place, where a module moves
   the game's own menu over) or the game's picture with `draw_over_game`
   on it (`mw_over_game`: the falling item); on the second screen `draw`
   (`mw_draw`: the page, or false while there's none). Where `draw` says
   false: the capture's picture if there is one, the system's default's
   `draw`, else the logo.
5. **Touch.** `touch` gets every pointer event on the second screen
   (`mw_touch`: a drag scrolls the maps); `pinch` says when two fingers
   zoom.
6. **States and settings.** `state_save` adds the module's blocks to a
   state's RetroDS part and `state_load` takes them back (`SMWE`: the
   levels entered). `setting_changed` hears each changed setting
   (`smw_*`), `cheat_codes` follows the player's cheats, `restart` follows
   Restart Game.
7. **`close()`**, as the session ends, whether `open` said yes or no
   (`mw_free`: saves which levels were entered).

**Without a session:** the row's fields (the game list's test for a second
screen, Help, Settings for this game, `--supported`) and `logo_picture`
(the logo's thread).

**What a game inherits.** A hook a game's row leaves NULL is its system's
default's (`module_session`); `open` and `close` are never inherited. So a
Dreamcast game with a module of its own would name its second screen and
keep the Dreamcast's `core_options`, `picture`, `scale`, screen setting and
This game rows; where its `draw` says false, the default's VMU is drawn.

**To change something, look at:**

| To change | Look at |
|---|---|
| What the second screen shows | the module's `draw` and what it draws from (`mw_draw`, `draw_mw` in `game_smw.c`; the pixels come from `smw.c`) |
| What lies over the game's picture, or stands in for it | `draw_over_game`, `draw_game`; each cover is listed in the game's page and has a `cover` check |
| A tap, a drag, a pinch | `touch`, `pinch` (`mw_touch`); a tap that presses the game's buttons adds them in `keys` |
| A setting on This game | the row's `settings` (its keys), the setting itself in `config.c`, `setting_changed` in the game's file |
| Saved view state, a record kept beside the save | `state_save` and `state_load` (a block's tag is the module's own); files beside the save are written in `close` |
| The logo | the row's `logo` (the steps to its title screen, `logo.c`), or `logo_picture` where the game makes it another way |
| Help's text, the game's names | the row's `helpTitle`, `help`, `title`, `name` (then `python3 tools/i18n.py all`) |
| Which games it is | the row's `ids` |
| When run-ahead holds, or the game goes to the lower screen | `ahead_hold`, `scene_below` |

**Adding a game:**

1. Its rules page (`docs/games/<game>.md`), then `src/<game>.c` (what it
   reads of the game and draws from it) and `src/game_<game>.c` (its second
   screen in a play session).
2. Its row at the end of `src/game_<game>.c`: `sys`, `ids`, the names, the
   set-up fields, and only the hooks it needs. Declare it in `modules.h`
   and list it in `modules.c`'s table, in Help's order.
   Its files go on two lists of sources: the `Makefile`'s, and
   Android's (`android/app/src/main/cpp/CMakeLists.txt`), which only an
   APK build shows.
3. **Its page says how many lines it has**, for Look > Shader: at the end
   of the module's `draw`, `if (SHADER_ON) ui_shader_over(s, r, lines)`:
   `r` is where the page is on the screen, `lines` how many rows of the
   console's pixels it stands for (`SNES_H` for a page put together from
   pieces of several sizes: `k2_draw`; the page's own rows where all of it
   is at one scale: `mw_draw`). A picture drawn whole with
   `ui_image_pixels(..., SHADER_ON)` says it by itself. Basic scanlines and
   the CRT shaders both go by it. Without it the page stays plain
   under either, and `tools/suite_check.py` fails until a case shows the
   page under a CRT shader.
4. Nothing in `game.c`. If the game needs something no hook gives, that is
   a new hook (declared in `modules.h`, inherited in `module_session`,
   called from one place), never a test for the game.
5. The suite: `docs/TESTING.md`, Adding a game to the suite.

**Facts of a console stay in `system.c`** (its files, its core and BIOS,
its RAM, its stick): they are about the core, not about a second screen.

## src/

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
  before a frame for that). Run-ahead (`emu_frame_ahead`, #135): the real
  frame as `emu_frame` runs it, its state taken (the same-instance
  context, as rewind), N more frames with the same keys and no sound, the
  last one's picture into `aheadFb`, and the state loaded back, so the
  core, `fb` and the sound are always the real frame's and only the game's
  screen (`game.c`'s `game_picture`) shows the one run ahead;
  `docs/MENUS.md`, "Run-ahead", has how it sits with the rest and what it
  costs.
- `system.c` / `system.h`: what differs between the consoles (kept
  small): each system's file extensions, whether its core takes a path,
  its BIOS and the BIOS's MD5, its core copies, where its work RAM sits
  in the CPU's address space, its rewind keys. A game's system goes by
  its file's extension; a `.chd` is a PlayStation disc or a Dreamcast one
  by what's in it (`disc_is_gdrom`, asked once a file: #195).
- `disc.c` / `disc.h`: PlayStation discs as `.cue` sheets with their
  `.bin` tracks, `.chd` (libchdr, `third_party/libchdr`) or `.pbp` (the
  first disc's zlib blocks; encrypted ones refused), by extension, behind
  one `read_sector` (#40): the first data track's ISO 9660 file system, as
  far as `SYSTEM.CNF` (the serial), the boot program (the RetroAchievements
  hash) and the files RetroDS reads itself (SotN's logo). The harness's
  `disc` prints what it reads; `check_games.py`'s `discs` compares SotN's
  `.chd` and `.pbp` copies (made once, `tools/make_pbp.py`) with its `.cue`.
  And a Dreamcast disc's header (IP.BIN: its product number), from its
  `.gdi`'s track file or its `.chd` (#195), and its files, on any of its
  tracks (#263).
- `discpick.c`, `startvoice.c`, `sap.c` (#263): Resident Evil 2's choice
  between its two printed discs (`page_ask` drawn its own way), and its
  voice as it starts: read and decoded on a thread while the player
  chooses, on a sound device the game then goes on with (Android has one at
  a time); `wipe_wait_band` waits for it. `make test-sap`.
- `discset.c` / `discset.h`: a Dreamcast game on more than one disc (#259):
  which files are its discs, the one in the drive, the VMU card they share,
  and a later disc's own states and settings brought to the game. The list
  finds the sets (`library.c`'s `group_discs`), `game.c` starts the right
  disc and changes it (`emu_disc_put`), the pause menu asks.
- `smmap.c`: Super Metroid's second screen drawn from the cartridge and
  the game's RAM (map, equipment page, item switching); `game_sm.c`'s
  `native_*` show it in a play session, behind its row `smModule` (chrome as a picture, the map's layer and marker as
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
- `dkc.c` / `dkc.h`: Donkey Kong Country's second screen from the ROM and
  the game's memory: the three versions' tables, the art, the pages laid
  out, the counters' sprites to leave out; `game_dkc.c` shows it in a play
  session.
- `dkc2.c` / `dkc2.h`, `game_dkc2.c`: the same for Donkey Kong Country 2,
  apart from the first game's: what the two have in common is how a page is
  made, not what it's made from.
- `dkc3.c` / `dkc3.h`, `game_dkc3.c`: the same for Donkey Kong Country 3.
- `dkcart.c` / `dkcart.h`: pictures out of the second and third games'
  cartridges, which pack them the same way: the unpacking, a screen's
  tiles, a sprite's pieces.
- `mmx.c` / `mmx.h`: Mega Man X's second screen from the ROM and the game's
  memory: its weapons screen's art unpacked, the page laid out, what a tap
  presses next; `game_mmx.c` shows it in a play session and makes the taps.
- `recv.c` / `recv.h`: Code: Veronica's memory read, and a touch played as
  buttons, each waiting for the game's own flags; `recv_page.c` /
  `recv_page.h`: its page and map from the disc; `game_recv.c` shows them in
  a play session and turns a finger into touches.
- `drill.c` / `drill.h`: Mr. Driller's shaft: the game's memory read, the
  disc's archive unpacked, and the game's picture drawn on past its upper
  edge; `game_drill.c` puts it on the upper screen in line with the game's.
- `chuchu.c` / `chuchu.h`: ChuChu Rocket!'s memory read, its cursor placed,
  where the board is in its picture; `chuchu_art.c` / `chuchu_art.h`: its
  pictures unpacked from the disc into one texture; `game_chuchu.c`: the two
  screens in a play session, a finger turned into the game's moves.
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
  (no game uses it now: each draws its own; kept for games that won't,
  the owner's choice, Nov 23, 2026; a module names its profile as
  `capture`, used where its `open` says no), on a
  normalized 256x224 picture (hi-res and interlaced ones halved): profiles
  give coordinates on the SNES screen.
- `modules.c/.h`: the table of game modules (Adding or changing a game,
  above): which games RetroDS has a second screen for, what they're
  called, and the play session's hooks for each.
- `profiles.c/.h`: the capture's profiles (`MapProfile`: Super Metroid's
  `smCapture`, with its hide rectangles, and A Link to the Past's, which
  sets nothing), the logo's steps' type (`LogoSteps`), and what's known
  of each release's dumps.
- `game.c`: a play session (the loop: emulation, pacing, input, states,
  bug reports, the quick bar; the drawn second screens in `game_sm.c`,
  `game_alttp.c`, `game_smw.c`, `game_dkc.c`, `game_dkc2.c`, `game_dkc3.c`, `game_mmx.c`, `game_yi.c`,
  `game_ff6.c` and `game_sotn.c`, each behind its module's row and called through `gm`,
  the session's module; what `game.c` gives them all in `game_screens.h`). The
  game's picture is `texW` x `texH` as the core draws it, shown as `picW` x
  `picH` (256 x 224 or 239). The second screen is an SNES-sized picture
  (`SNES_W` x `SNES_H`).
- `pause_menu.c`: the pause menu (#103), drawn and driven from
  `game.c`'s loop (`draw_menu`, `menu_touch`, `menu_pad`): its pages and
  rows, the Game page in two layouts (`pause_menu` states or compact,
  `pause_geom`, each slot's picture `<state>.png`), the screens it opens
  (cheats, patches, overlays and the colour picker, the bug report's
  note) and the card after a screenshot or a clip; what it shares with
  `game.c` in `pause_menu.h`. A change to it alone runs the cases that
  open the menu, each game's fresh boot and soak (short) and the theme
  check, not every case (`tools/regress_changed.py`'s MENU).
- `logo.c`: the logo as a title-screen snapshot (the module's `logo`:
  its steps and box), made on the third core copy; or made the module's
  own way (`logo_picture`: Symphony of the Night's from the disc, Yoshi's
  Island's from its title's day and night).
- `android.c`: Android glue; already knows the Duo (`top_screen` picks the
  larger display; `screen_ppi` knows both panels).
- `ra.c`: RetroAchievements (rcheevos' `rc_client`, casual only: sign-in,
  server calls on a worker thread, popups, the list); `ra_game.c` what it
  needs from the game, testable without it: the hash (SNES: the ROM's MD5;
  PlayStation: the boot program's, `disc_boot_program`; Dreamcast: the
  disc's header's and its boot program's, `disc_dc_boot_program`) and the
  memory map (rcheevos' `consoleinfo.c`). Both name each system: one they
  don't has no hash and no memory.
- `clip.c`: video clips (issue #28, Android, off by default): each
  screen's picture copied to a texture as `ui.c` draws it, both drawn 30
  or 60 times a second onto the H.264 encoder's surface (a recordable EGL
  context of its own, sharing SDL's textures; the encoder made on a
  thread of its own), AAC from the sound as it's queued; the last 15 s,
  30 s or a minute kept encoded in memory, Save Clip muxes them to
  Pictures/RetroDS (screenshots go there too) and tells the media store.
  The log's `clips:` line every 300 frames gives its cost.
- `crt.c`: the CRT shaders (#229, #238, `docs/MENUS.md`): one pass over the
  game screen's finished picture, and one over the second screen's page, in
  SDL's own OpenGL ES context between
  its draws, with the state SDL remembers put back. The shaders are in
  `crt_data.c`, made from `third_party/crt-shaders/` by
  `tools/embed_shaders.py`, which gives each its way to read a page (`PAGE`).
  A new game's page needs only to say its lines (`ui_shader_over`).
- `gamepage.c`, `gamesettings.c` (#170): a game's page in the game list
  (Continue, its save states, achievements, gallery; `library.c` opens it
  in the list's place, draws the art beside it and starts the game from
  what was chosen), read from the game's states, their pictures and
  `<game>.played` (its play time, written by `game.c` as it closes, and
  its achievements as they stood, by `ra.c`'s `ra_page_record`, which
  also keeps the whole set in `<game>.achievements`: the page's
  Achievements is `ra.c`'s own page opened on it, `ra_page_open_stored`,
  under the header both share, `ra_page_head_draw`); and
  Settings for this game, the pause menu's settings pages with no game
  running, their rows from `game.c`'s `game_setting_rows`.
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
  Help, START Settings (`dock_pill`), floating over the list, which runs the
  whole screen under it (#140: `list_geom`'s `listH` is the room above the
  dock, what scrolling and the selection keep to; `on_dock` takes a tap on
  its pieces from the game under them); Help has General and Supported Games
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
- `haptics.c`: menu haptics (#109): a tick as the selection moves through
  the menus. No menu ticks where its selection changes: each tells what's
  selected once a frame (`haptics_menu`; `list_haptics` in `library.c`,
  `menu_haptics` in `pause_menu.c`), and a change since the frame before is the
  tick; a value stepped asks for one (`haptics_tick`); while a game plays,
  `haptics_none`. How many and when is worked out there (a scripted run
  logs it); Android only plays them (`RetroDsActivity.menuTicks`).
  `docs/MENUS.md`, "Haptics".
- `sgdb.c`, `sgdb_ui.c`: SteamGridDB (issue #37, off by default): the
  game list's hero art and logos from steamgriddb.com with the player's
  own API key (`<state_dir>/steamgriddb/key.cfg`, or `steamgriddb_key`;
  never in the source, the logs or curl's command line: `http_request`
  gives curl its headers on stdin). Lookups and downloads on a worker
  thread, decoding on another; each game's art kept in
  `art/<system>/<CODE>/` with `art.cfg` (`folders.c`). The picker (Y on the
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
- `blow.c`, `mic.c`, `netgate.c` (#268): the scene between a Super
  Nintendo game's start and the game (`docs/MENUS.md`, Blow on the
  cartridge); the microphone, which only `mic.c` may open, under the owner's
  four rules (`tools/mic_check.py`, `make test-mic`); and the gate every
  request to the network goes through, held shut meanwhile: `net_begin` and
  `net_end` round a new one.
- `con3d.c`, `con3d_data.c`, `console_pose.c`, `console_launch.c`: the 3D
  consoles (#267), drawn live by SDL's OpenGL ES 2 renderer as `crt.c` does
  (flush, own framebuffers, every state put back). A `Con3DPose` is one
  moment; `console_pose.c` works it out from the time and only does sums, so
  a moment can be drawn without the app (`build/host/con3d-check`).
  `tools/make_consoles.py` bakes the models (`assets/consoles`, whose they
  are in its CREDITS.md) from the workspace's kit, the Xbox (#277) with the room
  its chrome reflects. `wipe.c` plays it, `library.c` for NFL 2K5
  (`wipe_hand_over`, then RetroDX).
- `vmusync_page.c`, `vmusync.c`, `vmucard.c`, `vmupro.c`, `vmushow.c`: VMU
  Manager (#175, #207; `docs/games/dreamcast.md`, DC-11 to DC-13 and DC-23 to
  DC-25): the page, which way a sync goes with its records and backups, a card
  read and changed, the VMU Pro over the network, and the VMU on the other
  screen (`con3d.c`'s fifth model). What's asked of the VMU Pro is a `Job` with
  a copy of all it needs: the page can close while it runs.
- `consoles.c`: the consoles whose games the list has (#194,
  `docs/MENUS.md`, The game list's tabs): each one's color, its logo at the
  top left (`tools/make_brand.py --consoles`), and the tabs the games make.
- `conmenu.c`, `conlogo.c`: the console menu (#269, `docs/MENUS.md`, The
  console menu): its tiles, the console turned by a finger (posed by
  `console_pose.c`), and the consoles' logos, fetched once and kept.
- `folders.c`: where the pictures RetroDS makes and fetches are kept
  (`art/<system>/<CODE>/`, `art/clips`, `art/retroachievements`,
  `art/consoles`) and what it can make again (`cache/`), and the move there
  from `states/`, once, as RetroDS starts (#271). It renames, so nothing is
  copied; a file at the new place wins and the old one is left; what can't be
  moved is read where it is and tried again next time; a game's SteamGridDB
  folder, with the player's picks, goes whole or not at all. `folders.h` has
  the layout; `app-art-moved` checks it.
- `gamepic.c`: each game's printed disc or cartridge label (#267,
  `docs/MENUS.md`): the table that comes with RetroDS, the one fetch, the
  label cut out (`build/host/gamepic-check`).

## Building

- Cores: `scripts/build-cores.sh` (bsnes and SwanStation at pinned
  commits with `scripts/cores/bsnes-memory.patch`,
  `scripts/cores/bsnes-threads.patch`,
  `scripts/cores/swanstation-vram.patch` and
  `scripts/cores/swanstation-states.patch`, into `../cores` (or
  `RETRODS_CORES`); `snes9x` also
  builds snes9x for local experiments; `android` builds both with the NDK).
  `watch` builds the mapping kit's bsnes in this checkout's `build/watched/`,
  for its harness alone.
- Desktop: `scripts/setup-host.sh` once (SDL2 into `deps/`, the cores, the
  app, the harness, and `build/host/bsnes_libretro.so` and
  `swanstation_libretro.so` linked to the cores),
  then `make` (`build/host/retrods`) and `make tools`
  (`build/host/retrods-harness`). Each source compiles to an object of
  its own (`build/host/app/`, `build/local/app/`, `build/asan/app/`,
  `build/host/harness/`, `build/host/harness-asan/`): a change compiles
  the files it touches or whose headers it touches, and a different
  command (`OPTFLAGS`, `VERSION`, `SIDE`, `LOCAL`) the whole folder (#217).
  `tools/androidtest/build.sh` builds the same way (`ANDROIDTEST=1`, in
  `build/androidtest/` and `build/androidtest-asan/`). Host builds run with the SDL in `deps/`
  (rpath). The app finds bsnes in `RETRODS_CORE`, else
  `bsnes_libretro.so` beside the program, and SwanStation in
  `RETRODS_PSX_CORE`, else `swanstation_libretro.so`, and copies each
  into `cache/` (`folders.c`) once per core copy. PlayStation games need
  the player's `scph5501.bin` in `bios/` in the data folder
  (`RetroDS/bios` on Android).
- Android: `scripts/build-android.sh` (SDL2, the cores with the NDK, bsnes
  packed three times as `libsnes_{a,b,c}.so` with their own sonames by
  patchelf, SwanStation once as `libswanstation.so`, extracted to `nativeLibraryDir`, passed as `RETRODS_CORE_DIR`). It needs
  the SDK and NDK, so it runs on GitHub Actions
  (`.github/workflows/android.yml`: pushes to `retrods`, pull requests into
  it, "Run workflow"); release-signed with the repo's secrets (the key is
  in the owner's `~/.config/snes-ds-signing/`). Getting it onto the Duo:
  `docs/DEVICE.md`.
- Platforms: Android and the Linux desktop only.

`CONTRIBUTING.md` has the short version for a first build.

## Names

The app is RetroDS everywhere: binary `retrods`, `retrods.cfg`,
`RETRODS_*` variables and macros, Android package and application ID
`io.github.iosue_iulianus.retrods` (JNI names write its `_` as `_1`:
`Java_io_github_iosue_1iulianus_retrods_...`), classes `RetroDsActivity`
and `RetroDsHereActivity`, the "RetroDS" folder on Android. The logo and
icon are the owner's (`assets/brand/source/`; `tools/logo_transparent.py`
and `tools/make_brand.py --logo-only` for the app's banner,
`tools/make_icon.py` for the launcher icon).

Kept from SNES DS on purpose, so old installs and states keep working: the
signing key (alias `snesds`), the state blocks `SDSC` / `SDSX` (old states
load), the bsnes patch's `snesds*` accessors, and the first-start copy
from the "SNES DS" folder (`RetroDsActivity.importSnesDs`).

GBA DS is named on purpose in the README's credits, `CLAUDE.md`,
Philosophy, the changelog's opening, `docs/reference/gba/` and the APK's
licence notice.

## Inherited from GBA DS

Much of `src/` is GBA DS's (the game list, menus, settings, Android
glue). Its own session notes, with the detail on every inherited
subsystem, are `git show 3b452dc:CLAUDE.md` (GBA DS v1.5.6, the commit
RetroDS starts from). RetroDS no longer follows GBA DS (the owner, Dec 9,
2026): the `upstream` remote is kept for reference only.

GBA DS's pages for the GBA versions of A Link to the Past and Final
Fantasy IV, V and VI, and its general rules (GEN-1 and on, the rule
format), are kept in `docs/reference/gba/` as references; other GBA
games' pages are in git history (`git show 3b452dc:docs/games/<game>.md`).

Some comments inherited from GBA DS (version mentions, `src/profiles.c`'s
mask tables) still describe GBA DS's games or say RetroDS where they
meant GBA DS or SNES DS.

Left by the rename, still to tidy (re-checked Dec 9, 2026, #47):

- The wiki has only Home and Philosophy, but the pause menu's "No cheats
  found (see Cheats in the wiki)" and a comment in `game.c`
  (`wiki/Overlays.md`) point at pages it doesn't have.
- The `.po` files keep about 276 strings the app no longer has, among
  them the old theme hint that named the web player and the three fuzzy
  display hints (none of them shown; `tools/i18n.py` could drop them).
- Linux features with ROCKNIX roots: CPU clocks, the volume file
  `RETRODS_VOLUME`, `launch.sh`'s `pause_services` and `watch_system`, the
  battery from `/sys`.
- Region flags in the game list are drawn by the code but never set (SNES
  game codes carry no region: perhaps from the ROM header's destination
  code).
