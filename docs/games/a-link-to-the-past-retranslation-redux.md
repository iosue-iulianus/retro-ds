# The Legend of Zelda: A Link to the Past (Retranslation Redux)

| | |
|---|---|
| Releases | [A Link to the Past Redux](https://github.com/ShadowOne333/A-Link-to-the-Past-Redux) v10.2.4 by ShadowOne333 (GPLv3), its **Retranslation Redux** patch only (`patches/Retranslation Redux.bps`), over the USA ROM |
| Dumps | `CD1C51F4`: the USA ROM (`777AAC2F`) with "Retranslation Redux.bps" (the patch's own footer says both). 2 MB |
| Not this | Redux's other patch (`Link to the Past Redux.bps`), either with any of Redux's optional patches (`patches/Optional`, `patches/Original HUD`), and any other Redux version: each is another ROM, and RetroDS has no module for it |
| Module | `alttpRetranslationModule` at the end of `src/game_alttp_retranslation.c`, in `src/modules.c`'s table. Its base is A Link to the Past's module (`src/game_alttp.c`): its second screen is that one, told what this copy does its own way by `src/alttp_retranslation.c` (`alttpRetranslationKind`, `src/alttp_kind.h`) |
| Tests | `scripts/check-games.sh alttprr` (`tests/regress/alttprr.json`; the states in `test-data/a-link-to-the-past-retranslation-redux/`) |
| Status | A contribution (Dec 31, 2026), on the owner's condition: an exception for Redux as it's open source, in its own files, kept working when Redux updates |

What RetroDS does with this copy of the game. It's [A Link to the Past](a-link-to-the-past.md)'s second screen, rule for rule, except where a rule here says otherwise. Each rule is a promise the module keeps. Change a rule here first when the behaviour is meant to change, then the code, then the tests.

## Rules (draft)

**ALTTPRR-1. A Link to the Past's second screen.** Everything A Link to the Past's rules say (ALTTP-1 on) holds here, read from this ROM: the items over the map and X between them, the world map from what Link has seen, Link and the goal markers on it, the dungeon maps, the logo at the menus, the player's markers. Where this copy keeps something elsewhere, RetroDS reads it there; where it draws something its own way, RetroDS draws it as this copy does (the rules below).

**ALTTPRR-2. Redux's own items screen.** The second screen shows Redux's items screen as the game draws it (START's), not the USA release's (ALTTP-10): one window, its 24 slots in four rows of six (each bottle its own slot; the flute and the shovel apart), the pendants or crystals and the play time on the right, the dungeon's map, compass and big key above them, the equipment along the bottom, and the selected slot's name in a box under the window. It's drawn whole, where the game has it: one window doesn't come apart into ALTTP-10's panes moved for touch. Tapping a slot selects it for Y, as closing the game's own screen on that slot would, and the game takes it at once (the HUD's item box too); a bottle is selected as itself. It's live, as ALTTP-10's. The play time's colon is shown, not blinking. START still opens the game's own items screen on the game screen.

**ALTTPRR-3. Redux's windows.** The panes RetroDS adds in the game's style (the zoom indicator's, ALTTP-3, and the markers', ALTTP-15) are framed as Redux frames its windows: a thin blue frame, from the game's own tiles. Redux redrew the tiles of the USA release's green frame in its own style, so that frame came out broken here.

**ALTTPRR-4. Redux's dungeon maps.** The dungeon map (ALTTP-5) draws each room as Redux's own dungeon map does: plain rooms on a grid, in place of the USA release's room pictures.

**ALTTPRR-5. The logo.** As ALTTP-9: Redux's title runs 51 frames ahead of the USA release's, so the logo is taken at frame 807, the same picture.

**ALTTPRR-6. This patch only.** Only `CD1C51F4` is this game. Any other ROM of Redux is a game RetroDS has no module for: its logo, or its name, on the second screen (#208), until it has a row of its own, checked as this one was.

**ALTTPRR-7. The flute's destination map.** While the game's flute destination map is open, the items screen keeps its last good picture rather than taking the map's tiles or colours. It updates again when the game leaves that menu.

## Exceptions

- ALTTPRR-2 against Philosophy's "laid out for touch": Redux's items screen is drawn where the game has it, as one window, not moved apart for touch as ALTTP-10's panes are. *For the owner to decide.*

## Decisions for the owner

1. **Redux at all** (`docs/DECISIONS.md`: no romhacks). The owner's condition (Dec 2026): an exception for this one, as it's open source, if it stays in its own files and is kept working when Redux updates. To be written in `docs/DECISIONS.md` and `wiki/Philosophy.md` by the owner if it's taken.
2. **One window or panes** (ALTTPRR-2).
3. **Which ROMs.** Only Retranslation Redux (the contributor's choice). Redux ships 18 optional patches and an "Original HUD" set, and each combination is a ROM with its own CRC32; some change what RetroDS reads ("Original HUD" moves the HUD's item box; "Remove HUD Timer" the items screen's play time), so each would have to be checked as this one was.

## Writes

What a tap writes, its own list (`alttpRetranslationKind.writes` in `src/alttp_retranslation.c`; `emu_apply` refuses anything else). As ALTTP-10's, but for the bottle and the HUD's item box:

| Address | What | When |
|---|---|---|
| `$7E0202` | the Y item (a bottle: 16) | each tap |
| `$7E0303` | the item Y uses (`$0D:FA15`, by Y item) | each tap |
| `$7E034B`, `$7E020B` | the equipment and first debug flags, as the game's screen leaves them | each tap |
| `$7F5020` | the bottle selected (1 to 4) | a bottle; or the first bottle Link has, when none was chosen yet (as the screen does when it opens) |
| `$7F5021` | 1 while a bottle is the Y item | set by a bottle, cleared by any other slot |
| `$7EC778` to `$7EC77B`, `$7EC7B8` to `$7EC7BB` | the HUD's item box | each tap |
| `$7E0016` | the HUD's upload | each tap |
| `$7E012F` | the sound request (ALTTP-16) | X sliding the items |

`$7EF34F` (the USA release's bottle selected) is Redux's flute: it isn't on the list.

## The data (v10.2.4, read from its ROM)

Redux's source ([its repository](https://github.com/ShadowOne333/A-Link-to-the-Past-Redux)) was a guide; the ROM's code differs from it in places, so everything here was read from the ROM and checked against the game.

- **Items, in memory.** Where the USA release keeps them (`$7EF340` on, the bottles at `$7EF35C`), but `$7EF34F` is the flute and `$7EF34C` the shovel; `$7F5020` is the bottle selected (1 to 4) and `$7F5021` is 1 while a bottle is the Y item (`$7E0202` is 16 then). The play time is `$7EF339`, in minutes (16 bits).
- **The items screen** (`ItemMenu_Initialize`, `$0D:DDAB`), built into the game's `$7E1000` buffer: the slots' places `$0D:E5F9` (24 buffer addresses), the slots' icon tables `$0D:E457`, the bottles' `$0D:F751` (drawn at `$1512` + 6 a bottle), the bombs `$0D:F679`; an icon is 4 words, its table + level x 8 (`$0D:E372`). The window `$0D:E3D9`, the right column with the dungeon's map and compass `$0D:E55B`, the name box `$0D:E647`, the pendants or crystals `$0D:E9C8` (the crystals' window `$0D:E914`, 10 x 8 words), the equipment `$0D:ECE9` and `$0D:E7B7`, the big key and its dungeon's treasure `$0D:EE57` (its table `$0D:EEB6`), the names `$0D:F1C9` (one row of 16 words an item; the bottle's contents `$0D:F449`, the powder `$0D:F549`, the mirror `$0D:F5A9`, the shovel's slot `$0D:F569`, the bow `$0D:F5C9`). The play time is drawn by `$07:FE85` (digits `$07:FF29`), only with a Y item to choose.
- **Selecting** (`ItemMenu_Close`, `$0D:DFA9`; the HUD's box `$0D:FB3C`, `$0D:EDD4`, `$0D:ED93`): the HUD's icon from `$0D:FA93`'s tables, as the USA release's.
- **The windows' frame:** corners `$FB`, sides `$FC`, top and bottom `$82` (flipped at the bottom), palette 3.
- **The dungeon map's rooms** (ALTTPRR-4): Redux moved the room pictures to `$21:9010` and reads them through a call (`JSR $F009`, a long read) where the USA release reads `$0A:F009` (at `$0A:E652`, `$E6B6`, `$E71A`, `$E77E`). `src/alttp_dungeon.c` follows that call to the table, so it needs nothing of Redux's.
- **The logo:** the title 51 frames ahead (frame 807 for the USA release's 858).

## How it was checked (Dec 31, 2026)

- **Host,** with the bsnes core driven frame by frame and RetroDS's code fed the game's memory each frame: the items screen against the game's own `$7E1000` with its screen open, word for word (800 words): the contributor's save (the Dark World, crystals, two bottles), the ring on and off, the cursor moved, a bottle chosen, the pendants with a play time of 66:43, a dungeon's map, compass and big key with and without its treasure, the crystals all had, no Y item at all. The only difference: the play time's colon while it blinks off. Every tap (slots 1, 2, 4, 7, 11, 14, 15, 16, 20, 21, 22, with a bottle chosen and without) against what the game's screen leaves when it closes there: the same bytes. The Sanctuary's dungeon map against the game's own, pixel for pixel at each step of the blink. The USA release unchanged: its items screen, world map and zoom pane, the taps' places and its writes, the same bytes with this change and without.
- **Device,** the Retroid Pocket Duo: the items over the map, X sliding them away and back, a bottle tapped (the HUD showing it), a dungeon's items and its map, the logo, the panes' frames.
- **Host,** flute destination map: `alttprr-flute-map` checks the items picture before, during and after the map, then selects the bow. Its `harness-flute-ready` state is made from a fresh game outside Link's house, with the harness setting `$7EF3C5=03`, `$7EF340=02`, `$7EF34C=03`, `$7EF34F=02`, `$7E0202=0D`, `$7E0303=08` and `$7F5021=00`; it contains no player's save.

## Not covered yet

- Dungeons other than the Sanctuary on the dungeon map; the markers (ALTTP-15) were seen on the Duo only.
- The suite's states: made from the contributor's save, which isn't in the repository.
