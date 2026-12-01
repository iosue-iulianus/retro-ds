# Super Mario World

| | |
|---|---|
| Releases | USA (this page). Japan, Europe 1.0 and 1.1 are other ROMs with other addresses: not handled yet (IsoFrieze/SMWDisX assembles all of them, for when they are) |
| Dumps | `B19ED489` "Super Mario World (USA)" (512 KB, no copier header; the ROM SMWDisX's `SMW_U` assembles to) |
| Profile | none yet (step 2) |
| Code | none yet. The Python references: `tools/smw_records.py` (every level's record from the ROM and a save or RAM dump), `tools/smw_save.py` (test saves) |
| Tests | by hand: the harness with the files in `test-data/super-mario-world/` (`harness-*`, made in the harness, Dec 1, 2026) |
| Status | Step 1: rules drafted and the game measured (Dec 1, 2026). Nothing built. Waiting for the owner's review: see "Decisions for the owner" |

What RetroDS does with this game. Each rule is a promise; change the rule here first, then the code, then the tests. Rule numbers are never reused: a dropped rule stays, marked *retired*.

Sources, for reference only, no code copied (SCOPE 3.2): snesrev/smw (C reimplementation, MIT), IsoFrieze/SMWDisX (disassembly; its names are used below), SMW Central's RAM and ROM maps. GBA DS's page for the GBA version (`git show 3b452dc:docs/games/super-mario-advance-2.md`) moved the status bar to the second screen and showed the GBA version's own level list on the world map, captured on a hidden copy. The SNES game has no level list of its own, which is why SMW-2 is an exception.

## Rules (draft)

*The owner's decisions, Dec 1, 2026: no map on the second screen (the game screen already shows the overworld, and the game's own L and R scroll it); a collection list instead, on the overworld and in levels; only levels entered are listed; the level progress strip, as an exception; a tap on the reserve box presses Select; the game screen is never covered; message boxes stay on the game screen; one player; USA only; no ROM hacks yet, but built so they can come later; widescreen off the table.*

**SMW-1. The second screen follows the game by itself.** On the overworld it shows the collection page (SMW-2). In a level it shows the level page (SMW-8). Everywhere else it shows the logo (SMW-13). There are no tabs and nothing to switch: the game's own mode decides.

**SMW-2. The collection page.** A list of the levels the player has entered in the whole game, each with its record (SMW-4), under a row of totals (SMW-6). It looks like the game's overworld screen: the beige pattern of white stars, flowers and mushrooms fills the screen, the frame that holds the map on the game screen holds the list here, and above the frame is the top bar as the game draws it, with Mario walking in his corner, his lives and the name of the level he's standing on. Every piece is the game's own art, in the game's pixels at the game screen's scale. Look only: nothing on this page changes the game. *Exception (Philosophy 9): the game never had this screen. Every piece of it is the game's own art and the game's own records.*

**SMW-3. Which levels are listed.** Only levels the player has entered. Levels that are open on the map but not yet entered aren't listed at all: no name, no blank row, no count of what's missing. A level counts as entered when either:

- the game's own records say it was played: it's beaten, its midway gate was passed, or one of its exits was found; or
- RetroDS saw the player go into it. RetroDS keeps this as its own small record, a bit a level, in a file beside the battery save and in save states. It is never written into the battery save.

The game keeps no "entered" mark of its own (checked: see "How it's found"), so a level entered on a real console and left with nothing recorded (no midway, no exit) isn't listed until it's entered again in RetroDS.

**SMW-4. A level's row.** Its name in the border's font, exactly as the border writes it on the game screen (the same tiles, cut at 19 like the game's). Then its marks, each the game's own sprite or tile:

- the goal tape: the normal exit, found or not;
- the key and keyhole: the secret exit, only for levels that have one. Not found yet, it shows dark, not hidden: the game's red level dot already tells the player it's there;
- *(pending the owner's answer to question 1)* the Dragon Coin: all five collected; the moon and the 1-up mushroom, only for levels that have a 3-up moon or 1-up checkpoints.

A level that can't have a mark (no secret exit, fewer than five Dragon Coins, no moon) has no place kept for it.

**SMW-5. Groups.** The list is grouped by the game's own maps, read from the ROM: the main map and the six submaps (Yoshi's Island, Vanilla Dome, Forest of Illusion, Valley of Bowser, the Special World, Star World), each group in the order of the game's own event numbers (the order the game opens them in, near enough). A map with nothing entered isn't shown. *(Pending the owner's answer to question 2: the handoff asked for nine areas; the ROM only knows seven maps and has no names for them.)*

**SMW-6. Totals.** Above the list: the exits found out of 96 (the number the file select shows, with its star at 96), the four switch palaces as the game's ! blocks in their colours (an outline until pressed), and *(pending question 1)* how many of the listed levels have all five Dragon Coins.

**SMW-7. The list follows Mario.** On the overworld the list scrolls to the map Mario is on and highlights the level he's standing on, the one the top bar names. A drag scrolls the whole list freely, at the screen's refresh rate; it glides back when Mario moves to another level. In a level (SMW-8) it's scrolled to the level being played, highlighted. Rows are wide enough for every mark (see "Layout"), so a tap on a row does nothing for now.

**SMW-8. The level page.** In a level, the second screen shows what the status bar shows, laid out for the second screen in the game's own status bar tiles and font: the level's name, lives, the Dragon Coins collected this visit, bonus stars, the time, coins, the score, and the reserve item box with its item. While Mario rides Yoshi, Yoshi's colour; and the four switch palaces' ! blocks. Beside it, the collection list (SMW-7), and the progress strip (SMW-10). It stays through pipes, doors, castle rooms and boss rooms.

**SMW-9. Tap the reserve box to drop the item.** A tap on the reserve item box presses the game's Select for one frame, and the game drops the item itself. Only where Select would do it: in a level, not paused, no message box, with an item in the box. RetroDS writes nothing to the game for this, so it also works in RetroAchievements hardcore.

**SMW-10. The progress strip.** On the level page, one line from the room's start to its end with Mario's small sprite moving along it, the midway gate where the room has one (shown passed once the game says so), and the goal posts where the room ends in a goal tape. Drawn only from the game's own sprites and tiles. Horizontal rooms run left to right by Mario's X; vertical rooms stand upright, bottom to top, by his Y, the way those rooms are climbed. What it can't do is listed under "Exceptions". *Exception (Philosophy 9): the game never had this.*

**SMW-11. The item falls across the gap.** *(Stretch, after the rest works on the Duo.)* When a tap drops the item, RetroDS's picture of it falls out of the second screen's box toward the game screen, timed so it leaves the second screen as the game's own item appears under the game screen's box. Only RetroDS's picture moves; the game drops its item by itself.

**SMW-12. The game screen is the game's.** Nothing on it is covered, hidden or moved: the status bar, the reserve box and message boxes stay where the game draws them. The same numbers are on both screens.

**SMW-13. The logo.** At the title screen, the file select, the intro ("Welcome! This is Dinosaur Land..."), castle destruction scenes, the game over and time up screens, the credits and the ending, the second screen shows the game's logo: SUPER MARIO WORLD from its title screen, without the wooden frame.

**SMW-14. One player.** The pages show the player whose turn it is. A two-player game isn't designed for: nothing shows both.

**SMW-15. Nothing written.** RetroDS writes nothing to this game: no RAM writes, and never the battery save. The one thing it keeps for itself is SMW-3's "entered" record, beside the save.

## Exceptions

- SMW-2: a screen the game never had (the collection list), made only from the game's art and records.
- SMW-3: the "entered" record is RetroDS's own, not the game's. It decides only which rows are listed; every mark on a row is the game's.
- SMW-10: the progress strip. What it can't do, by what the ROM's level data says (211 rooms reached from 79 levels):
  - **It shows one room at a time.** A level is a chain of rooms joined by pipes and doors; the strip is the room Mario is in. In 20 levels the goal tape is in a later room than the one the level starts in (Donut Plains 2, Butter Bridge 1, Yoshi's Island 4, every ghost house...): their first room shows no goal posts.
  - **Goal posts only for a goal tape in the room** (37 levels start in such a room; 57 have one somewhere). Castles, fortresses, switch palaces, the Sunken Ghost Ship (22 levels) end in a boss, a switch or a sphere: no posts, Mario and the midway only.
  - **Secret exits aren't on the strip:** no keyhole, and no second tape (Cheese Bridge and Chocolate Island 3 have a secret tape past the normal one). The strip ends at the normal tape; Mario's sprite stops at the strip's end if he goes past it.
  - **Short rooms** (52 rooms are one or two screens: bonus rooms, boss rooms, pipes' ends): no strip.
  - **Rooms that aren't a line** (ghost house loops, rooms Mario leaves by a door in the middle): the strip still shows only where he is along the room.
- SMW-9: touch that plays the game (a button press), for one thing the player would otherwise take a thumb off the pad for.

## Decisions for the owner

1. **Dragon Coins, the moon and 1-up checkpoints aren't in the game's save.** The save file is 141 bytes, the game's `$1EA2` to `$1F2E`: level flags, events, Mario's place, switch palaces, the exit count. The three collection tables (`$1F2F`, `$1F3C`, `$1FEE`) are outside it. On a console they last until power off, and a game over clears them (the US version clears the wrong bytes for the checkpoints, a known bug). So "only what the game saves to the cartridge" leaves exits and switch palaces, nothing else. Three ways:
   - **(a) Show them as the game holds them now** (recommended). The marks are true to the game at every moment: a level marked "all five" is one where the game no longer puts Dragon Coins. They reset when the console would reset them, and the rules say so. RetroDS's save states keep them, as they keep everything.
   - (b) RetroDS keeps its own lasting record of them beside the save. Then the page says "all five" while the game has put the coins back in the level, and the record doesn't travel to a cartridge. A second thing RetroDS tracks by itself.
   - (c) Leave them off: the page is exits and switch palaces only.
2. **Areas: the ROM has seven maps, not nine areas.** Donut Plains, the Twin Bridges and Chocolate Island are all the main map (with Vanilla Secret 2 and 3, Soda Lake, the fortresses and Roy's castle), and no map has a name in the ROM: "YOSHI'S ISLAND" exists only as a piece of level names. Nine named areas would need a hand-written table, which the handoff rules out and a hack would break. Recommended: seven groups by map (SMW-5), separated by a rule drawn from the frame's own edge, no headings. The level names already say where they are. Or: a hand-written table of nine headings for the USA game only, as an exception.
3. **Order inside the main map.** By event number the main map runs Donut Plains, the Vanilla Secrets, the bridges, Forest Fortress, Chocolate Island, then Soda Lake, Roy's castle and Chocolate Island 1 last (their events were numbered late). Fine as it is, or by where they sit on the map (top to bottom)?
4. **Yoshi's House and the Top Secret Area** can be entered but have nothing to record. Listed once entered (with no marks), or never listed?
5. **The layout** (below): one frame the game's own width with the pattern round it, or a wider frame to use the top screen's width?

## Layout (proposed)

Sizes in the game's pixels. On the Duo the second screen is the top one, 1920 x 1080: at the game screen's 4x that's 480 x 270 game pixels. Other screens get the same pieces at their own whole-pixel scale; the frame stays its size and the pattern fills what's left.

**The collection page (overworld):** the pattern over the whole screen. Centred, the frame at the game's own width (30 tiles, 240 wide inside), from under the top bar to 2 tiles above the bottom. The top bar sits on the frame as in the game: Mario at its left, `x 5`, the level's name. First row inside the frame: the totals. Then the list, a row 16 high for each level: the name (up to 19 tiles, 152) on the left, then the marks in fixed columns of 16 (goal tape, key, Dragon Coin, moon, 1-up), 232 in all. About 12 rows show at once. The highlighted row has the game's own cursor look (the file select's blinking hand is a candidate; to choose from the game's art in step 2).

**The level page:** the pattern over the whole screen, two frames side by side. Left (224 wide): the status. The level's name across its top bar; then the status bar's own pieces, bigger apart than the game packs them: MARIO and lives, the five Dragon Coin places, the bonus stars, TIME, coins, the score; the reserve box in the middle, its touch area the whole middle of the panel (the box itself is only 8 mm on the Duo); Yoshi's colour beside it while riding; the four ! blocks along the bottom. Under the status, the progress strip across the frame's width (a 20-screen room is 11 pixels a screen). For a vertical room the strip stands at the frame's right edge instead. Right (240 wide): the collection list, as on the overworld, without its own top bar.

**The strip's art (proposed):** the line is the frame's own top edge tile (layer 3 tile `$93`), which is in video memory on the overworld and in every level. Mario is his small standing sprite from the game's player graphics (in RAM at `$7E2000` all the time). The midway gate and goal posts are the level's own tiles for them where the level's tile set has them loaded; to confirm in step 2 that every tile set does, else they come from the ROM's graphics files.

## How it's found (measured in the harness, Dec 1, 2026, USA)

Every address was checked against the running game: read while the game showed the value, changed with `poke` to see the game's picture follow, or set by the game itself doing the thing. "Code" means read from SMWDisX only, not yet seen in the harness.

| What | Address | Measured |
|---|---|---|
| Game mode | `$7E0100` | `00`-`07` Nintendo presents and the title, `08` file select, `09` file erase, `0A` player select, `0B`-`0D` loading the overworld, `0E` overworld, `0F`-`13` loading a level (`11` loads it), `14` level, `15`-`17` game over and time up, `18`-`1B` castle scenes and credits, `1C`-`29` the ending. Seen: 05, 07, 08, 0A, 0C, 0E, 0F, 11, 12, 13, 14; the rest from SMWDisX's table |
| Paused | `$7E13D4` | 1 while paused. Start works again after `$13D3` counts down from `$3C` |
| Message box | `$7E1426` | 1 while the intro's message is up |
| Current player | `$7E0DB3` | 0 Mario (Luigi not tried) |
| Power-up | `$7E0019` | 0 small (others: code) |
| Reserve item | `$7E0DC2` | 0 none, 1 mushroom, 2 flower (poked: the game draws each in the box). Select drops it the same frame: `$0DC2` reads 0 on the frame Select is first held; the item is on screen under the box 8 frames later. While paused, Select does nothing |
| Lives | `$7E0DBE` | stored minus one: 4 with 5 shown; `$62` shows 99 |
| Coins | `$7E0DBF` | `$39` shows 57 |
| Score | `$7E0F34`, 3 bytes | `$003039` shows 123450: shown x 10. Luigi's `$0F37` (code) |
| Bonus stars | `$7E0F48` | `$0C` shows 12. Luigi's `$0F49` (code) |
| Timer | `$7E0F31`-`$0F33` | three digits, 3 9 3 with 393 shown. `$0F30` counts frames |
| Dragon Coins this visit | `$7E1422` | what the status bar shows: 1 to 5 as each coin was touched. `$1420` counted the same in this test (the handoff's address; SMWDisX: the scoring counter) |
| Dragon Coins, all 5 | `$7E1F2F`, 12 bytes | translevel n at byte n >> 3, bit `$80` >> (n & 7): the fifth coin in Yoshi's Island 2 (`$2A`) set byte 5 to `$20`. Kept through dying. **Not in the save** |
| 3-up moon | `$7E1FEE`, 12 bytes | same layout. With Yoshi's Island 1's bit set, the game doesn't build the moon (its tile `$6E` at the place the ROM's data gives becomes `$25`). **Not in the save** |
| 1-up checkpoints | `$7E1F3C`, 12 bytes | same layout (code). **Not in the save** |
| Level settings | `$7E1EA2` + translevel | bit 7 beaten, bit 6 midway passed, bits 0-3 the paths walked. Beating Yoshi's Island 2 for real: `$8A`. Dying after its midway: `$42`, set on the way back to the overworld, not when the gate is touched. Bit 6 is cleared when the level is beaten (code). The low bits are set by walking over a level without entering it (`$02` on Yoshi's Island 2), so they don't mean "entered". **There is no entered bit** |
| Events | `$7E1F02`, 15 bytes | event n at byte n >> 3, bit `$80` >> (n & 7): Yoshi's Island 2's exit (event 3) set byte 0 to `$10` |
| Exits found | `$7E1F2E` | 1 after that exit. One more for each event newly set. The file select shows it; at 96 with a star |
| Switch palaces | `$7E1F27`-`$1F2A` | green, yellow, blue, red. Yellow (`$1F28`) measured: Yoshi's Island 2 loads its four yellow ! blocks solid. The others: code |
| Submap | `$7E1F11` | 1 on Yoshi's Island, 0 on the main map, 3 in the Forest of Illusion. Luigi's `$1F12` (code) |
| Overworld position | `$7E1F17`, `$1F19` | pixels: Yoshi's House is `$68`, `$78`. `$1F1F`, `$1F21`: the same in tiles (6, 7). Luigi's four bytes on (code) |
| The level Mario stands on | `$7ED000` + tile index | the game's own table, a translevel a tile. Index: (x & 15) + (y & 15) x 16 + `$100` if x >= 16 + `$200` if y >= 16, + `$400` on a submap. `$28` at Yoshi's House |
| Translevel | `$7E13BF` | set as the level loads (mode `$11`): `$2A` for Yoshi's Island 2, `$29` for 1. 0 in the intro |
| The room being loaded | `$7E17BB` | the room's low byte while mode is `$11` (6 for room `$106`), 0 afterwards. The game keeps no room number during play: RetroDS notes it at load. Sub-rooms: to confirm in step 2 |
| Mario's X / Y | `$7E0094`, `$0096` | `$10`, `$160` at Yoshi's Island 2's start; X `$A10` touches the midway the ROM's data puts at tile 161 |
| Room size | `$7E005D` | `$14`: 20 screens, as the room's header says. Vertical: `$5B` bit 0, `$5F` screens (code) |
| Midway reached | `$7E13CE` | 1 on touching the gate |
| Star, P-switch | `$7E1490`, `$14AD`, `$14AE` | poked: Mario sparkles and the timer counts down (`$FF` to `$FC` in 10 frames); `$14AD` counts down the same |
| Yoshi | `$7E187A` riding, `$13C7` colour | code only: not seen yet |
| What's on the cartridge | `$7E1F49`, 141 bytes | the game's copy of the file as last saved: equal to `$1EA2` on a new game, different after an exit that didn't save. A game over copies it back over `$1EA2` (code) |

**The save file** (code, and three made files the game accepted): cartridge RAM is 2 KB. File n (1 to 3) is 143 bytes at (n - 1) x 143, and again at that + 429: the 141 bytes of `$1EA2`-`$1F2E`, then a word that makes the bytes' sum plus it `$5A5A`. `tools/smw_save.py` makes them; the file select showed its three as 6, 15 and ★96, and their overworlds came up with the paths, flattened castle and autumn colours those events give.

**Entering a level:** A on a level tile; mode goes `$0E`, `$0F`, `$10`, `$11` (30 frames after A: `$13BF` set), `$12`, `$13`, `$14`. SMW-3's record is taken at mode `$11`.

## The data

### The levels (which there are, their numbers, their maps)

- `OWL1TileData`, `$0C:F7DF`, `$800` bytes, uncompressed: the overworld's layer 1 tiles. The first `$400` are the main map, the second the six submaps in one 32 x 32 grid; each half is four 16 x 16 quarters (the index above). The game copies it to `$7EC800` and changes it there as events open paths.
- Tiles `$56` to `$80` are level tiles. The game numbers them 1, 2, 3... in the table's order as the overworld loads (`CODE_04D7F2`), into `$7ED000`: that number is the **translevel** (92 of them). `tools/smw_records.py` makes the same table from the ROM: byte for byte the game's.
- Its room: the translevel below `$25`, else translevel - `$24` + `$100`.
- Not levels: tiles `$5A` and `$5F` (Star Road), `$5B` (pipe): 13 of the 92. That leaves 79.
- Which map: the main map for the first half. For the second, the submap whose view holds the tile: `$04:9A0C` has the six submaps' layer 1 scroll (x, y): (-17, -40), (-17, 128), (-17, 296), (240, -40), (240, 128), (240, 296) for submaps 1 to 6 (Yoshi's Island, Vanilla Dome, Forest of Illusion, Valley of Bowser, Special, Star World). By this, Donut Secret 2 and Chocolate Secret are on the Valley of Bowser's map (the pipe-only pockets); not yet seen in the game.
- Oddities: translevels `$17` and `$19` on the main map have no event and a leftover name; `$36` (Valley of Bowser, event `$43`) has no name. They're only ever listed if the game records them.

### Names

`LevelNames`, `$04:A0FC`, 2 bytes a translevel: three picks (bits 8-12, 4-7, 0-3) through the offset tables at `$04:9C91`, `$04:9CCF`, `$04:9CED` into `LevelNameStrings`, `$04:9AC5`. A string is layer 3 tile numbers, the last with bit 7 set. Letters are tiles `$00`-`$19`, space `$1F`, digits 1 to 7 `$64`-`$6A`, `#` `$5A`, `'` `$5D`, `-` `$1C`; "ILLUSI" and "YELLOW" are squeezed into six and five special tiles (`$32`-`$37`, `$38`-`$3C`). The border writes the first 19 tiles at row 4, columns 11 to 29 of layer 3 (measured in video memory: YELLOW SWITCH PALACE and FOREST OF ILLUSION 1 are the tool's tiles exactly; the first has a stray "3" the 19 cuts off).

### Exits

- `$05:D608`, a byte a translevel (`$5D` of them): the event its normal exit sets, `$FF` for none. The secret exit sets the next event. 86 events are used; counting levels' exits gives 100, of which Yoshi's House, the Front Door, the Back Door and translevel `$36` can't be finished: 96.
- **A level has a secret exit** when its event + 1 isn't another tile's event. That gives exactly the 24: Donut Plains 1 and 2, Donut Ghost House, Donut Secret 1, Donut Secret House, Cheese Bridge, Chocolate Island 2 and 3, Vanilla Dome 1 and 2, Vanilla Secret 1, Forest of Illusion 1 to 4, Forest Ghost House, Valley of Bowser 2 and 4, Valley Ghost House, Star World 1 to 5. The tile's colour (red or yellow dot) isn't used: ghost houses and Star World tiles don't show it.
- Found or not: the events' bits (`$1F02`).

### What's in a level (Dragon Coins, moon, checkpoints, midway, goal)

- Rooms: `Layer1Ptrs`, `$05:E000`, 3 bytes a room (512). 5 header bytes (screens in byte 0's low 5 bits; the level mode in byte 1's, vertical for modes 3, 4, 7, 8, 10 and 13 by `$05:8417`), then objects of 3 bytes until `$FF`: `NBBYYYYY bbbbXXXX SSSSSSSS` (N: next screen; object number BB bbbb; X and Y swap in vertical rooms). Object 0 is an extended object numbered by its third byte: 0 a screen exit (a fourth byte: the room it leads to; bit 1 of byte 2: through the secondary exit table `$05:F800`, + `$100` on a submap), 1 a screen jump, **`$18` the 3-up moon, `$19`-`$1C` the four 1-up checkpoints, `$41` a Dragon Coin, `$46` the midway gate.**
- Sprites: `$05:EC00`, 2 bytes a room (bank 7): a header byte, then 3 bytes each until `$FF` (`YYYYEEsy XXXXssss number`): **`$7B` the goal tape** (extra bits set: the secret one), `$0E` the keyhole, `$4A` the goal sphere.
- A level's rooms are found by following its screen exits. Leftover exits in the data can add a room the game never reaches, so the tool can count too much: it finds more than five coins in 9 levels. Its seven moons are the game's seven; the coins and checkpoints of each level are still to check against the game (step 2).
- From the ROM (the three odd tiles aside, 76 levels): 47 have five Dragon Coins or more; Valley of Bowser 2 (3), Way Cool (4) and Chocolate Secret (1) have some but can never complete; 7 have a moon (Yoshi's Island 1, Donut Plains 4, Vanilla Dome 3, Cheese Bridge, Forest Ghost House, Chocolate Island 1, Valley of Bowser 1); 13 have 1-up checkpoints; 34 rooms have a midway gate.
- Checked against the game: Yoshi's Island 2's five coins and midway at the tool's places (Mario put there, the game counted each), Yoshi's Island 1's moon tile at its place in the game's level memory, the goal tape (the game ended the level as Mario ran through tile 302).

### The overworld border

- It's **layer 3**: tilemap at video RAM `$5000` (32 x 32), 2 bits a pixel, tiles at `$4000`. The pattern is tile `$FE` (plain) with `$95`, `$96`, `$97` (star, flower, mushroom) scattered; the frame is `$92` (corners), `$93` (top and bottom), `$94` (sides), its shadow `$D4`-`$D6`; the map's window and Mario's corner are tile `$FC` in palette 3 (see-through); the `x` before the lives is `$8F`.
- **In the ROM:** `OWBorderStripe`, `$04:A400`, in the game's stripe format (video RAM address high byte first, a direction and repeat flag with the length, then the tiles). The whole border, pattern included, is this one stripe.
- **Its tiles are in video memory in levels too:** the 512 layer 3 tiles at `$4000` are byte for byte the same on the overworld and in Yoshi's Island 2. The status bar's font is the same tiles. So in a level only the tilemap (the ROM's stripe) and the colours are needed.
- **Colours:** layer 3 palettes 6 and 7 (colours `$18`-`$1F`) for the pattern, frame and text, and 3 (`$0C`-`$0F`) for the shadow. On the overworld: `7393 573B 7FFF 0000`, `7393 0000 573B 7E6C`, and `7393 3E75 3212 25AF`. In a level those colours are the level's, so the page takes them from the ROM: `$00:B5F4` on (found by searching for the measured values; the table's layout to pin down in step 2).
- **The top bar:** the lives and name are written into layer 3 as the game goes (the game's stripe buffer, `$7F837D`): `x` at column 7, the lives' digits from column 8 (digits are tiles `$22` + n), the name from column 11, all on row 4.
- **Mario in his corner** is sprites, not layer 3: two 16 x 16 sprites at x 30, y 5 and y 21, tiles `$00` and `$02`, palette 0, the same walking frames as in a level. Those tiles are the player's own, copied into video memory every frame from the player graphics in RAM (`$7E2000`), so they're there in levels too. Sixteen blank 8 x 8 sprites (tile `$7E`) sit in the corner under him.

### The status bar (for the level page)

Layer 3 too, at the top of the same tilemap. The game keeps its changing tiles in RAM at `$7E0EF9` and copies them in every frame; the fixed rows are in the ROM at `$00:8C81` (`StatusBarRow1` to `4`). The item in the box is a sprite. To measure in step 2: each field's tiles and the box's sprite.

### For hacks later

Nothing is built for hacks. What step 1 did to keep the door open: every table above is read from the ROM by address, in one place (`tools/smw_records.py`'s constants), and the game is told by its CRC32 in one place. What Lunar Magic is known to move (from its documentation, not measured here; to check when hacks come in):

- **Level names:** its own table of full names with a new drawing routine, in place of the three-piece table.
- **Level data:** `$05:E000`'s pointers stay but point into expanded banks; sprite data gets a bank byte of its own; screen exits and secondary exits are widened (rooms above `$FF`, more secondary exits), so "+ `$100` on a submap" no longer holds.
- **The overworld:** layer 1 tiles stay at `$0C:F7DF`, but the level a tile leads to can be set freely, and layer 2 and the events are compressed and moved. The exit total can differ from 96.
- **Graphics:** layer 3 and sprite graphics can be replaced (ExGFX), so art must come from video memory or the ROM's file table, never from fixed offsets.
- It also keeps the current room's number in RAM, which the original game doesn't.

## The plan

1. **Step 1 (this page):** rules, measurements, the Python reference and test saves. Stop for the owner.
2. **Step 2:** `src/smw.c` (the levels and records from the ROM and RAM, as the tool), the collection page drawn from the border's stripe and tiles, the profile, the harness's `smw list`, `check-games.sh --smw` against the tool for each test save.
3. **Step 3:** the level page, the reserve tap (`smw_keys`), the strip, `smw level` and `smw drop`.
4. **Step 4 (stretch):** the item falling across the gap.

## Test files

In `test-data/super-mario-world/` (see its `README.txt`): a new game on the overworld with its RAM and the game's own picture (the border's reference); Yoshi's Island 2 just entered, with a reserve mushroom, and with five Dragon Coins and the midway; the overworld after the game itself ended that level, and after dying past its midway; `harness-saves.srm` (three files: 6, 15 and 96 exits) and one with Mario placed on the Yellow Switch Palace and Forest of Illusion 1.

Still wanted from the owner's own play: the main map partway through, a submap, riding Yoshi, Star World, a save with most of the game done.

## Not covered yet

- Everything is USA only.
- Luigi and two-player games; Yoshi's addresses; power-ups other than small; the cape, fire and star in the reserve box.
- Sub-rooms (how the room number is told after a pipe), vertical rooms, castles, ghost houses, boss rooms, Bowser, the credits, a game over: read in the code, not played in the harness.
- Whether loading another file without switching the console off clears the three collection tables.
- The 1-up checkpoint table and three of the four switch palace bytes are from the code only.
- Level names are checked for four levels against video memory (Yoshi's House, Yoshi's Island 2, Yellow Switch Palace, Forest of Illusion 1), not all 79.
