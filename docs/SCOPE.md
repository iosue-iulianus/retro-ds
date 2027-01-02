# RetroDS: scope

What RetroDS is for, which games get a second screen, and what it leaves to
others. Rewritten Nov 29, 2026. It replaces the Nov 23 plan to grow RetroDS
into the N64, the GameCube and more; that plan, with its research on cores and
licences, is in git history (`git show b86e15d:docs/SCOPE.md`). The candidates
(section 4) were checked again on Dec 15, 2026; Donkey Kong Country was picked
from them on Dec 23.

How the second screens are made, and why, is in
[Philosophy](../wiki/Philosophy.md). This page is about what gets made.

---

## 1. What RetroDS is

**The real game, with the second screen it never had.**

RetroDS runs your own cartridge or disc in an accurate emulator (bsnes for the
Super Nintendo, SwanStation for the PlayStation) on a dual-screen Android
handheld, made for the Retroid Pocket Duo. The game plays on one screen as the
console drew it. The other screen shows what the game would have put there:
its map, its items, its party, drawn live from the running game in its own
style, and you can touch it.

More and more games are being rebuilt as native ports from their
decompilations, some of them with a second screen. That's good for those
games, but a port isn't the game: it's a new program that behaves like it.
RetroDS is for the players who want the game itself, and for every game that
will never get a port.

## 2. What RetroDS promises

These hold for every game and every feature. A change that breaks one of them
doesn't go in.

1. **The game is unmodified.** No ports, recompilations or ROM hacks for the
   second screen. The emulators are patched only so RetroDS can read memory
   and video memory. (Patches *you* choose to apply, such as translations,
   are yours: RetroDS applies them as asked and adds nothing.)
2. **Your saves go back to the console.** A Super Nintendo game's `.srm` is
   the cartridge's battery memory, byte for byte. A PlayStation game's `.srm`
   is memory card 1, the 128 KB card as the console reads it. Either can be
   copied to the real cartridge (a cart writer or flash cart) or a real memory
   card (a card adapter), and you carry on at home. RetroDS never adds to
   these files or changes their format.
3. **The second screen never leaves a save the game couldn't make itself.**
   A tap writes only what the game's own menu would write, or presses the
   game's own buttons, and only to places listed in the game's rules. Switch
   a relic or an item from the second screen and save: the save is the one
   the game's menu would have made.
4. **Save states are RetroDS's own.** They're handy, but they're the
   emulator's format and stay in RetroDS. The game's own save is the one that
   travels. The docs say so plainly.
5. **The game's own look.** Second screens are made from the game's own
   screens and art, laid out for touch at most (Philosophy 3).

## 3. Which games get a second screen

A module is a game's row in the table of game modules (`src/modules.c`):
which game it is, what it's called, and what the play session does for it.
A system's default for its games without one (the logo, a Dreamcast
game's VMU) is a row too, and a game's own row inherits from it what it
leaves out. The struct and what each hook is for: `src/modules.h`; how a
game is added: `docs/ARCHITECTURE.md`, Adding or changing a game.

A game gets a module when all four hold:

1. **A second screen helps.** There's something players pause for: a map,
   items, a party's status, a battle menu.
2. **There's a source that maps the game.** A decompilation, a disassembly or
   a good RAM map: something that says where the game keeps what the second
   screen shows, and which of its routines are safe to mirror. Sources are
   read for reference only; no code is copied, so a source's licence doesn't
   block a module. Every new decompilation is a reason to look at a game
   again, not a reason to give up on it.
3. **Nobody already gives it a good second screen.** Check first for a
   dual-screen port or mod on Android handhelds. If one exists and players
   are happy with it, leave the game to it; one whose source isn't published
   doesn't rule a game out by itself (Silent Hill, section 4). A
   single-screen PC port doesn't count: Super Metroid
   and A Link to the Past have snesrev's `sm` and `zelda3`, and still got a
   module, because neither is the real game and neither has a second screen.
4. **It runs on a core RetroDS has, or can add cheaply.** Accurate, handing
   over a finished frame (no GPU rendering), and its licence compatible with
   RetroDS's GPLv3.

**One game at a time, not one system at a time.** A new system only comes in
for a game that passes all four, and only if the core is cheap to add. The
PlayStation came in for Symphony of the Night; it stays open for the next
PlayStation game that passes.

**If a port appears later** for a game RetroDS already does, the module stays:
it still works for anyone who wants the real game. It may just get no new
features.

Every game RetroDS doesn't know still plays, on one screen, with its logo, or
its name, on the other: another region's release of a game below too, and a
changed copy of one (a game is known by its ROM's checksum).

## 4. The games

### Done

| Game | System | Second screen | Touch | Since |
|---|---|---|---|---|
| **Super Metroid** | SNES | The area's full map, drawn from the game's data; Samus's equipment page | Drag the map; tap an item or beam to switch it | 1.0.0 |
| **A Link to the Past** | SNES | The items screen; the world map assembled from what you've seen; dungeon maps | Drag and zoom the map; tap an item to equip it | 1.0.0 |
| **Symphony of the Night** | PSX | Both castles' maps with map %; the game's own menu, moved over and widened | Drag the map; the menu stays on the pad | 1.0.0 |
| **Super Mario World** | SNES | Every world laid out as its paths with the exits found; the level's progress strip, Dragon Coins and status | Tap a level for its name; the reserve item falls from the second screen | 1.1.0 |
| **Yoshi's Island** (1.0, Rev 1) | SNES | The world map's level panel with each level's best run; the pause screen's tally and items | Tap a level or a world; tap an item to use it | 1.2.0 |
| **Final Fantasy VI** (Final Fantasy III, USA 1.0, Rev 1) | SNES | In battle, the commands, lists and targets in the game's own windows; the party while you walk; the title's sky and opening march across both screens; the game's menus, moved over | Tap commands, lists and targets in battle; the menus stay on the pad | 2.0.0 |

Their rules: [Super Metroid](games/super-metroid.md),
[A Link to the Past](games/a-link-to-the-past.md),
[Symphony of the Night](games/symphony-of-the-night.md),
[Super Mario World](games/super-mario-world.md),
[Yoshi's Island](games/yoshis-island.md),
[Final Fantasy VI](games/final-fantasy-vi.md).

### In progress

| Game | System | State |
|---|---|---|
| **Donkey Kong Country** (USA 1.0, 1.1, 1.2) | SNES | Picked by the owner, Dec 23, 2026 (#224). In a level, the counters the game shows only for a moment (KONG letters, bananas, lives, animal tokens), off the game's screen, and which of the level's bonus rooms are found. On a map, the world's levels reached, with the bonus rooms found in each, a swipe through the other worlds, and the percentage. Its icons move as the game's do ([rules](games/donkey-kong-country.md)). Mapped with the reverse-engineering kit (#46). On two screens already: no; an unofficial widescreen PC port, one screen (Dec 23, 2026). |
| **Donkey Kong Country 2** (USA 1.0, 1.1) | SNES | Picked by the owner, Dec 24, 2026 (#232). In a level, the KONG letters, its DK Coin, a Kremkoin for each bonus room won, bananas, Banana Coins and lives, the game's own counters off its screen. On a map, the world's levels reached with what's still to find in each, the coins and the percentage, a swipe through the other worlds; in English and French ([rules](games/donkey-kong-country-2.md)). Mapped with the kit. On two screens already: no; unofficial PC ports, one screen (Dec 24, 2026). |
| **Donkey Kong Country 3** (USA) | SNES | Picked by the owner (#233), its pages Dec 26, 2026. In a level, the KONG letters, its DK Coin, a Bonus Coin for each bonus room won, bananas, Bear Coins and lives, the game's own counters off its screen. On a world's map, the levels reached with the map's own flags and what's still to find. On the big map and in the houses, the status page of Wrinkly's television: time, percentage, coins, birds, cogs, items. A swipe through them; in English and French ([rules](games/donkey-kong-country-3.md)). Mapped with the kit and a public disassembly. On two screens already: no; an unofficial PC port, one screen (Dec 26, 2026). |
| **Mega Man X** (USA 1.0, 1.1) | SNES | Picked by the owner, Dec 24, 2026 (#243). In a stage, the game's own weapons screen, live and bigger: a tap on a weapon switches to it, two on a Sub Tank use it, a skull marks a boss's weakness once it's found. At the stage select, what was found in each stage (#247) ([rules](games/mega-man-x.md)). Three public memory maps, each address proven with the kit in both versions. On two screens already: not on Android; a New 3DS port (Dec 24, 2026). |
| **Resident Evil Code: Veronica** (USA) | Dreamcast | Picked by the owner, Dec 31, 2026 (#305), after a trial (#235). One page while the game is played: the game's own map of the rooms visited, live, the weapon in hand, the items and the VMU. Touches are the game's own buttons through its own item screen: equip, use, check, combine, with nothing written to the game ([rules](games/code-veronica.md)). On two screens already: no; the PlayStation 2's decompilation was the map. |
| **Mr. Driller** (USA) | Dreamcast | The owner's idea, Dec 31, 2026 (#318), after a trial (#236): the shaft above you on the upper screen, the game below, as Namco did in Mr. Driller: Drill Spirits. The game keeps those rows and lets them fall and join, but never shows them: an exception to Philosophy 3, with a switch ([rules](games/mr-driller.md)). On two screens already: its DS sister, another game. No public source: the game's own program was read. |
| **ChuChu Rocket!** (USA) | Dreamcast | Picked by the owner, Dec 31, 2026 (#328). While a board is in play, that board, cut from the game's own picture and as large as fits, played by touch: a finger put on a tile and slid the way the mice should go lays the arrow. The game's screen has the rest, large: a puzzle's arrows left and its last failed try, a battle's scores, a challenge's goal ([rules](games/chuchu-rocket.md)). Exceptions to Philosophy 3 and 5, the owner's. On two screens already: no; official phone and tablet versions had touch, on one |

### Candidates

For the game after Donkey Kong Country. Checked Dec 15, 2026 (#55), in the
order recommended. Each entry says which public sources map the game, what
its second screen would show within [Philosophy](../wiki/Philosophy.md) (the
game's own screens, nothing invented), what RetroDS would have to map
itself, and whether the game is on two screens already. Sources are read for
reference only; a source with no licence is read the same way. Before a game
is started, check again for a dual-screen mod or port (section 3). The owner
picks; the pick gets its own issue.

| | Game | System | Mapped by others | Ours to map |
|---|---|---|---|---|
| 1 | **Mega Man X** (in progress) | SNES | Nearly all the second screen reads: three RAM maps that agree, 3,984 named RAM addresses | Done: above |
| 2 | **Donkey Kong Country 2** (in progress) | SNES | Two disassemblies, the save file's layout | Done: above |
| 3 | **Silent Hill** | PSX | All code matched; the save's structure laid out | The paper map's marks (unnamed code); the first 3D game |
| 4 | **Parasite Eve II** | PSX | Complete decompilation, the map screen's code included | Each area's map, drawn by code; two discs |
| 5 | **Legend of Mana** | PSX | Complete decompilation; pages on the save and the world map | Little to find, much to draw; a very large game |
| 6 | **EarthBound** | SNES | A disassembly with RAM named; a RAM map | Little; the screen is look only |
| 7 | **Metal Gear Solid** | PSX | The Japanese *Integral* only | On the US disc, every address |
| 8 | **Tomba! / Tombi!** | PSX | Everything, and a second screen already | Nothing: recommended to leave to its port |

**Recommendation: Mega Man X after Donkey Kong Country.** It's the best
mapped of these and the smallest: one page (the game's own pause screen,
live) and one touch (the weapon, through the game's own L and R), and a
player asked for it (#139). Donkey Kong Country 2 is second: it has more to
show, but its map screens, and where each level's DK Coin and bonus rooms
are kept, are ours to work out. Look at the order again once Donkey Kong
Country is done: what its pages needed may make the second game cheaper.

#### 1. Mega Man X (SNES, #139)

- **Sources:**
  [bogaa/dizProjects](https://github.com/bogaa/dizProjects) (GoldS's and
  bogaa's label project; no licence): 9,374 labels, 3,984 of them RAM, 95%
  of the ROM's bytes classified, as counted in
  [MegaManXSNESRecomp's `symbols/`](https://github.com/mstan/MegaManXSNESRecomp/tree/main/symbols),
  which lists them. It names the pause screen's routines and what they
  read: the weapon in use (`7E0BDB`), the eight weapons' slots
  (`7E1F88` to `7E1F96`), the health cap (`7E1F9A`). RAM maps on
  [Data Crystal](https://datacrystal.tcrf.net/wiki/Mega_Man_X/RAM_map)
  and [TASVideos](https://tasvideos.org/GameResources/SNES/MegamanX/RAMMap)
  (about 75 entries each). A
  [technical reference for US 1.1](https://github.com/tjsander/megaman-x-bossrush/blob/main/docs/MEGA_MAN_X_US_V1.1_TECHNICAL_REFERENCE.md)
  checks the progress block `7E1F70` to `7E1F9F` against the code: the
  stage, lives, sub-tanks, upgrades (`7E1F99`), heart tanks (`7E1F9C`), and
  bit `$40` of a weapon's slot as "boss beaten".
  [FredYeye/Mega-Man-X-Disassembly](https://github.com/FredYeye/Mega-Man-X-Disassembly)
  has all the code and no data (no licence).
- **Second screen:** the game's pause screen, always in view and live: the
  weapons with their energy bars, the sub-tanks, lives, X with the armor
  parts he has. Drawn from the game's data, as Super Metroid's SAMUS page
  is. Which bosses are beaten shows as the game shows it: their weapons in
  the list. Tap a weapon to switch to it: RetroDS presses the game's L or R until
  it's the one, and writes nothing. The boss-weakness mark #139 asks for
  isn't a screen the game has: it would be a written exception to
  Philosophy 3, and is left out.
- **Ours to map:** the pause screen's tiles, palettes and layout in the ROM
  (its routines are named; the graphics are compressed). The 1.0 cartridge:
  every map above is for 1.1 (CRC32 `DED53C64`), and RetroDS knows a game
  by its CRC, so 1.0, Europe and Japan are each checked or stay on the
  logo.
- **On two screens already:** not on Android. The recompiled port has an
  Android build (one screen, touch controls); a New 3DS port
  ([jzpgames/mmx-3ds](https://github.com/jzpgames/mmx-3ds)) has a live
  weapons page on its bottom screen. Both are ports.
- **The rest of the series:** Mega Man X2 and X3 have one label each in the
  same project (4.6% and 7.6% of their bytes classified); the TASVideos
  page says it covers them too. Nearly everything would be ours. Mega Man
  7 has
  [a disassembly](https://github.com/Yoshifanatic1/Mega-Man-7-Disassembly)
  (GPL-3.0) of its code, with no RAM named. Mega Man X4 (PSX) has a
  matching decompilation, [sozud/mmx4](https://github.com/sozud/mmx4)
  (AGPL-3.0; US 99.7%): a candidate of its own later. Mega Man 8, X5 and
  X6: no maps found (X5 and X6 have recompiled ports).

#### 2. Donkey Kong Country 2 (SNES)

- **Sources:**
  [p4plus2/DKC2-disassembly](https://github.com/p4plus2/DKC2-disassembly)
  (no licence; last change Aug 2024): the whole ROM as assembly, about 140
  RAM names, the three save files' places, the compression. The bank with
  the world map and the Kongs' kiosks (`B4`) has no names yet: 1,266
  labels, all generated.
  [Yoshifanatic1's disassembly](https://github.com/Yoshifanatic1/Donkey-Kong-Country-2-Disassembly)
  (GPL-3.0, USA 1.0, 2021): about 150 named RAM addresses; its save map is
  empty. [DKC2Recomp](https://github.com/elliotttate/DKC2Recomp) (MIT, a
  PC port) writes the save file down in `scripts/dkc2_unlock_levels.py`:
  three 680-byte files, their checksums, the cleared-level flags (a bit a
  level), the Kremkoin count, the kiosks' state, each with the routine
  that writes it. No RAM map on Data Crystal.
- **Second screen:** the world's map as the game draws it, with the game's
  own marks beside each level's name; the level's KONG letters; bananas,
  banana coins, Kremkoins, DK Coins and lives in the HUD's own art, which
  the game shows only for a moment. Look; tap a level for its name.
- **Ours to map:** where each level's DK Coin and bonus rooms are kept;
  the map screens (their pictures, each level's place and name), read out
  of unnamed code; the HUD's art.
- **On two screens already:** no. The recompiled port has an Android build
  (one screen).

#### 3. Silent Hill (PSX, #59)

Dropped Nov 29, 2026 for TheYellowBee's dual-screen Android port; back
since Dec 8, 2026: that port is an APK with no source, though built on
GPL-3.0 work, and RetroDS would do it in the open, with the original disc.

- **Sources:**
  [shdecompilations/silent-hill-decomp](https://github.com/shdecompilations/silent-hill-decomp)
  (GPL-3.0): all code matched (Nov 26, 2026) for the USA disc,
  `SLUS-00707`, the disc to target; 52% of the data matched, and many
  functions still unnamed. The save's structure is laid out (`s_Savegame`
  in `include/bodyprog/savegame.h`): the item slots, the equipped weapon,
  which paper map is open, the maps Harry has, his health, position and
  facing. The paper map's code is matched; its marking structures have no
  names yet.
- **Second screen:** the paper map with the game's own red marks and
  Harry's arrow, drawn from the disc's map pictures; drag and zoom. The
  game's rule holds: no map where Harry has none, or can't read it.
  Harry's condition as the item screen shows it. The item screen is 3D:
  moved over and worked with the pad, as Symphony of the Night's menu is,
  not redrawn.
- **Ours to map:** when each mark appears and where (unnamed code); the
  map pictures' format; where the running game keeps the save structure.
  The first 3D game RetroDS would do.
- **On two screens already:** yes,
  [TheYellowBee/silent-hill-dualscreen](https://github.com/TheYellowBee/silent-hill-dualscreen)
  (map, status, tap an item to use it; AYN Thor, RG DS, foldables). Still
  no source on Dec 15, 2026. To compare with on the Duo before starting.

#### 4. Parasite Eve II (PSX)

- **Sources:**
  [GabeRealB/parasite-eve-2-decomp](https://github.com/GabeRealB/parasite-eve-2-decomp)
  (CC0): complete, for the USA discs (`SLUS-01042`, `SLUS-01055`), the
  map screen's code for each area included (`src/mapui/`); naming still
  going on.
- **Second screen:** the area's map as the game's map screen draws it
  (rooms, their names, where Aya is); her HP and MP. Look only.
- **Ours to map:** the map is drawn by code, one module an area: each has
  to be read. Two discs, so two serials.
- **On two screens already:** no. A PC port
  ([pe2-pc-port](https://github.com/Snaity-CORE/pe2-pc-port)), one screen.

#### 5. Legend of Mana (PSX)

- **Sources:** [celophi/lom-decomp](https://github.com/celophi/lom-decomp)
  (MIT): all code matched for the USA (`SLUS-01013`) and Japanese discs;
  17% of the data matched; reference pages on the save file, the world map's
  and the menus' resources.
- **Second screen:** the world map as you've built it by placing lands;
  the game's menus moved over. Inside a land the world map says little.
- **Ours to map:** little to find; the world map's drawing to rebuild. A
  very large game to audit.
- **On two screens already:** no.
  [lom-native](https://github.com/celophi/lom-native) is a PC port (one
  screen, experimental).

#### 6. EarthBound (SNES)

Settled: stays a candidate, behind the games whose second screen does more.

- **Sources:** [Herringway/ebsrc](https://github.com/Herringway/ebsrc) (no
  licence): US retail, the prototype and Mother 2, RAM and structures
  named, still worked on.
  [Yoshifanatic1's disassembly](https://github.com/Yoshifanatic1/EarthBound-Disassembly)
  (GPL-3.0, 2021).
  [Data Crystal's RAM map](https://datacrystal.tcrf.net/wiki/EarthBound/RAM_map):
  about 150 entries (money, who's in the party, where the leader is).
- **Second screen:** the party's HP and PP windows with their rolling
  meters; the town map once you carry it; money. Look only.
- **Ours to map:** little.
- **On two screens already:** no. PC ports
  ([Phase-Distorter](https://github.com/TheRunaway5/Phase-Distorter),
  [EarthBound Companion](https://github.com/rages4calm/earthbound-companion)),
  one screen.

#### 7. Metal Gear Solid (PSX)

Settled: parked until the owner says which disc.

- **Sources:**
  [FoxdieTeam/mgs_reversing](https://github.com/FoxdieTeam/mgs_reversing)
  (no licence): the Japanese *Integral* (`SLPM-86247` to `86249`), main
  executables done, stage code partly. Nothing for the US disc.
- **Second screen:** the Soliton radar; life; the equipped weapon and
  item, chosen by touch (what the quick-select does).
- **Ours to map:** on the US disc, every address again.

#### 8. Tomba! / Tombi! (PSX)

Recommended: leave it to its port (section 3, point 3). The owner's call:
it's a port, not the real game.

- **Sources:**
  [afsenovilla/Tombi-Decomp](https://github.com/afsenovilla/Tombi-Decomp)
  (MIT): the three retail releases fully matched since Nov 9, 2026.
  [hansbonini/psx_tomba](https://github.com/hansbonini/psx_tomba) (USA,
  67%).
- **On two screens already:** yes, and in the open. The same project's
  native port has an Android build with a second-screen panel (status,
  events, map, items) for dual-screen handhelds, the AYN Thor named: drawn
  from the game's memory in the look of the game's own sub-screen, its art
  read from your disc. Its save is a memory card file.

**Also mapped now, not looked at closely:** Vagrant Story
([ser-pounce/rood-reverse](https://github.com/ser-pounce/rood-reverse),
CC0: all code matched, Dec 2026); Parasite Eve
([khasinski/parasite-eve-decomp](https://github.com/khasinski/parasite-eve-decomp),
USA, all code matched). Not done yet: Final Fantasy VIII
([roengstrom/ff8-decomp](https://github.com/roengstrom/ff8-decomp), 78%),
Final Fantasy VII (about two thirds). Harvest Moon, either version, isn't
wanted (the owner, Dec 8, 2026).

## 5. What RetroDS leaves to others

- **Nintendo 64** (Paper Mario, Ocarina of Time, Majora's Mask, Mario Kart 64,
  Super Mario 64). Every big N64 game has a complete decompilation, and native
  ports keep coming. It's also the hardest platform: good speed needs GPU
  rendering (ParaLLEl-RDP on Vulkan), and the usual renderer, GLideN64, is
  GPLv2-only. Not unless a game passes section 3 with no port in sight.
- **GameCube** (The Wind Waker, Twilight Princess). Wind Waker already has an
  HD GamePad screen on Android (ZeldaWWHDRecomp); Dolphin's libretro core
  needs GPU rendering too.
- **Xbox**: a separate project, RetroDX (iosue-iulianus/retrodx), not RetroDS. RetroDS lists NFL 2K5 from an Xbox folder and starts it in RetroDX through RetroDX's handoff (#128, Beta in 2.0: `docs/ANDROID.md`, RetroDX); it never emulates the Xbox.
- **Chrono Trigger**: already on dual screens, more than once (the DS
  version, and builds of it for dual-screen devices). It stays the design
  reference for FF6's battle pages.
- **Ports, recompilations and ROM hacks inside RetroDS**: never (section 2).
- **A system for its own sake.** No system comes in without a game.

## 6. Other work

Alongside the games, in rough order:

1. **Saves to the console, proven.** A case in the suite that a save made
   after second-screen taps loads the same as one made through the game's own
   menu; and one save each from Super Metroid, A Link to the Past and
   Symphony of the Night tried on the real consoles. Then a short page on
   moving saves between RetroDS and real hardware.
2. **Save card import** (planned): saves straight off an EverDrive or FXPak
   and a MemCard PRO or PSxMemCard SD card, backed up first.
3. **Discs**: `.chd` and `.pbp` as well as `.cue` / `.bin` (#40, for 1.3: done, `src/disc.c`).
4. **Open bugs**: 120 Hz pacing (#21), #23 to #25. (One game-module table,
   #14: done, `src/modules.c`.)
5. **A workspace anyone can rebuild**: `docs/WORKSPACE.md`, a bootstrap
   script, and the suite's test states rebuilt from a contributor's own
   ROMs, so contributors can run the suite.
6. **RetroAchievements hardcore: out of scope** (the owner, Dec 3, 2026).
   RetroDS plays in casual mode (softcore) only.

## 7. Open questions for the owner

1. **Real-console test**: can you try a Super Metroid or A Link to the Past
   save on a cartridge, and a Symphony of the Night card on a PlayStation?
   It's the one test only your hardware can do, and the best proof for the
   README.
2. **The game after Donkey Kong Country**: Mega Man X (recommended), or
   Donkey Kong Country 2? Section 4 has the ranking.
3. **Tomba! / Tombi!**: leave it to its port, which has a second screen on
   Android already (recommended), or do the real game anyway, as with
   Silent Hill?
4. **Metal Gear Solid**: is it still wanted, and on which disc? The source is
   for *Integral*; the US disc means finding every address again.
