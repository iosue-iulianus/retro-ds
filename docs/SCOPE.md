# RetroDS: scope

What RetroDS is for, which games get a second screen, and what it leaves to
others. Rewritten Nov 29, 2026. It replaces the Nov 23 plan to grow RetroDS
into the N64, the GameCube and more; that plan, with its research on cores and
licences, is in git history (`git show b86e15d:docs/SCOPE.md`).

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
   doesn't rule a game out by itself (Silent Hill, section 5). A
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

Every game RetroDS doesn't know still plays, on one screen, with its logo or
name on the other.

## 4. The games

### Done

| Game | System | Second screen | Touch | Since |
|---|---|---|---|---|
| **Super Metroid** | SNES | The area's full map, drawn from the game's data; Samus's equipment page | Drag the map; tap an item or beam to switch it | 1.0.0 |
| **A Link to the Past** | SNES | The items screen; the world map assembled from what you've seen; dungeon maps | Drag and zoom the map; tap an item to equip it | 1.0.0 |
| **Symphony of the Night** | PSX | Both castles' maps with map %; the game's own menu, moved over and widened | Drag the map; the menu stays on the pad | 1.0.0 |
| **Super Mario World** | SNES | Every world laid out as its paths with the exits found; the level's progress strip, Dragon Coins and status | Tap a level for its name; the reserve item falls from the second screen | 1.1.0 |
| **Yoshi's Island** (1.0, Rev 1) | SNES | The world map's level panel with each level's best run; the pause screen's tally and items | Tap a level or a world; tap an item to use it | 1.2.0 |

Their rules: [Super Metroid](games/super-metroid.md),
[A Link to the Past](games/a-link-to-the-past.md),
[Symphony of the Night](games/symphony-of-the-night.md),
[Super Mario World](games/super-mario-world.md),
[Yoshi's Island](games/yoshis-island.md).

### In progress

| Game | System | State |
|---|---|---|
| **Final Fantasy VI** (FF3 US 1.0, 1.1) | SNES | Branch `ff6`, for 1.3. Battle pages drawn in the DS Chrono Trigger layout (status, commands, every list, targets), touch and pad both drive the game's own cursor; outside battle the game's menus are moved over, pad only. RetroAchievements: Rev 1 only (their set refuses 1.0). Audited against the disassembly case by case ([rules](games/final-fantasy-vi.md), [coverage](games/ff6-coverage.md)). Source: [everything8215/ff6](https://github.com/everything8215/ff6) (disassembly, GPL-3.0). |
| **Donkey Kong Country** (USA 1.0, 1.1, 1.2) | SNES | #224. In a level its counters always in view (KONG letters, bananas, bonus rooms, lives, animal tokens), off the game's screen; on the map, the world's levels with the bonus rooms still to find. Look only ([rules](games/donkey-kong-country.md)). Checked Dec 23, 2026: no version on two screens; an unofficial widescreen PC port, one screen. |

### Candidates

Super Nintendo and PlayStation alike: a game with a full disassembly or a
matching decompilation, a second screen the game itself suggests, data the
game saves itself, and no dual-screen port already. Before a game is
started, check for an existing dual-screen mod or port (section 3).

| Game | System | Source | Second screen | Touch |
|---|---|---|---|---|
| **Tomba! / Tombi!** | PSX | [afsenovilla/Tombi-Decomp](https://github.com/afsenovilla/Tombi-Decomp) (Europe, 96.5% matched), [hansbonini/psx_tomba](https://github.com/hansbonini/psx_tomba) (USA, 78.8%) | The game's own events list (130 quests, open and done) and its map | Look; perhaps page through events |
| **Donkey Kong Country 2** | SNES | [p4plus2/DKC2-disassembly](https://github.com/p4plus2/DKC2-disassembly) (coverage and licence to check) | KONG letters, banana coins, lives, each level's bonus rooms and DK Coin; the world map with the game's own marks | Look; tap a world |
| **Legend of Mana** | PSX | [celophi/lom-decomp](https://github.com/celophi/lom-decomp) (100% matched, USA and Japan) | The world map as you've built it by placing lands | Look; the game's menus moved over |
| **Parasite Eve II** | PSX | [GabeRealB/parasite-eve-2-decomp](https://github.com/GabeRealB/parasite-eve-2-decomp) (100% matched) | The map, status and inventory | Look |
| **EarthBound** | SNES | [Herringway/ebsrc](https://github.com/Herringway/ebsrc) (disassembly, no licence: reference only). A PC port exists ([Phase-Distorter](https://github.com/TheRunaway5/Phase-Distorter), v0.5, single screen) | The party with its rolling HP and PP meters always in view; the game's own town maps; money, status | Look only |
| **Metal Gear Solid** | PSX | [FoxdieTeam/mgs_reversing](https://github.com/FoxdieTeam/mgs_reversing) (no licence: reference only), for the Japanese *Integral*, not the US disc | The Soliton radar; life and grip; the equipped weapon and item | Weapon and item select (what the quick-select writes) |

Bigger, and their decompilations not done yet (Dec 2026): Final Fantasy VII
(about 56%), Final Fantasy VIII (65%), Vagrant Story (50%). Harvest Moon,
either version, isn't wanted (the owner, Dec 8, 2026).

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
- **Silent Hill**: dropped Nov 29, 2026: TheYellowBee's native Android port,
  built from the decompilation, already has the map, status and items on a
  second screen. Back on the list since Dec 8, 2026 (#59): that port's
  source isn't published, and RetroDS would do it in the open, with the
  original disc.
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
2. **After FF6**: Tomba! or Donkey Kong Country 2 as the next quick one, or
   Legend of Mana?
3. **Metal Gear Solid**: is it still wanted, and on which disc? The source is
   for *Integral*; the US disc means finding every address again.
