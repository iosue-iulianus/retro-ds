# Donkey Kong Country

| | |
|---|---|
| Releases | USA 1.0, 1.1 (Rev 1) and 1.2 (Rev 2), all three on this page. Europe and Japan are other ROMs with other addresses: not handled |
| Dumps | `C946DCA0` "Donkey Kong Country (USA)"; `3EAA5697` "(USA) (Rev 1)"; `762AF827` "(USA) (Rev 2)" (4 MB, 2 KB battery RAM) |
| Module | `dkcModule`, the row at the end of `src/game_dkc.c` (its setting on This game, its hooks) |
| Code | `src/dkc.c` (the tables, the art, the pages laid out, the counters' sprites), `src/game_dkc.c` (a play session). `tools/dkc_save.py` makes test saves |
| Tests | `scripts/check-games.sh dkc` (`tests/regress/dkc.json`: 34 cases, each naming the rules it checks; the states in `test-data/donkey-kong-country/`); the harness's `dkc` commands (`tools/harness_dkc.c`) |
| Status | Rules agreed with the owner Dec 23, 2026; built the same day and played by the owner on the Duo since (#224) |

What RetroDS does with this game. Each rule is a promise; change the rule here first, then the code, then the tests. Rule numbers are never reused: a dropped rule stays, marked *retired*.

*The owner's decisions, Dec 23, 2026, from two rounds of mockups (`ui-mockups/dkc-second-screen/`, beside the repository): in a level, counters only; on a world's map, that world's levels; the game's "!" and a count of bonus rooms; the green of the game's file select behind both pages; the bonus rooms on the level page too; the game's own counters off its screen; no map in a level and no level progress bar.*

## Rules

**DKC-1. The second screen follows the game by itself.** In a level, the level page (DKC-2). On a world's map, the world page (DKC-3), standing or walking; on the map of the whole island, the world page of the world the Kongs stand on, so walking over the island shows what each world still hides. Everywhere else, the logo (DKC-6). There are no tabs, and nothing to touch: both pages are for looking. While the game fades from one to the other, the last page stays until the next is ready.

**DKC-2. The level page.** From top to bottom:

- **The level's name,** as the game's map writes it.
- **K O N G,** large: the letters collected in color, the others grey.
- **Bananas, bonus rooms, lives,** in a row. The bananas and lives are the game's own counters: its banana, its balloon, its golden digits. The bonus rooms are a barrel from the game's levels and a count, `0/2`: rooms found, ever, of the rooms the level has (DKC-5).
- **The four animals' golden tokens** (Rambi, Enguarde, Expresso, Winky) with how many of each. One with none is grey, with a grey `0`.

Every number is the one the game keeps, and changes as the game changes it. The page stays the same through the level's bonus rooms, caves and Kong's treehouse and hoard: they are part of the level. It stays while paused, and in the animals' token bonus, where it keeps the player's own bananas: the golden animals collected there are a count of that game's (DKC-7).

- **A level with no bonus rooms** (Coral Capers, Mine Cart Carnage, Clam City, Croctopus Chase, Poison Pond) has no barrel, never `0/0`.
- **At a boss,** Gang-Plank Galleon included, the page is the name, the bananas, the lives and the tokens. There are no letters or bonus rooms to find there, so neither is shown.
- **What's left out leaves no hole:** the rest of the page closes up and is spread evenly again.

**DKC-3. The world page.** The world's name, then its levels, a row each, in the order of the path, the ones reached so far; the bananas and lives along the bottom, as on the level page. A row is:

- **The head the game's own map shows there:** for a beaten level Donkey's or Diddy's, whichever Kong was in front at its end; for one not beaten, the Kremling's.
- **The level's name,** with the game's "!" when the game gives it (DKC-5).
- **Its bonus rooms,** `1/2`, at the right. Nothing there for a level with none, or a boss.

The boss is the world's last row. Cranky's, Funky's and Candy's places aren't levels and have no row; the page stays up while the Kongs stand on one. All the rows fit without scrolling: seven at most (Vine Valley, Gorilla Glacier, Kremkroc Industries Inc.).

**DKC-4. Never a level not reached yet.** A level has a row once the path to it is open on the game's map, or the Kongs stand on it. What isn't reached gives nothing away: no name, no empty row, no "and 3 more".

**DKC-5. The bonus rooms and the "!" are the game's.** A room counts as found when the game marks it found: on going in, kept in the save. How many a level has comes from the cartridge, never from a table of RetroDS's. The "!" comes exactly when the game's map writes it: the level beaten and every bonus room found. A level with no bonus rooms has it once beaten. A boss never has it.

**DKC-6. The logo everywhere else.** It is the title screen's picture, whole: the Kongs are drawn through its letters; shown 4:3, as the game's screen shows it (with Second screen scale on Pixel Perfect, its own square pixels). Shown at the title, the opening, the file select, the players' screen, Cranky, Funky, Candy, the game over, the credits, and at Gang-Plank Galleon's place on the island's map, which is in no world. Also whenever RetroDS can't tell which level or world it is.

**DKC-7. The game's own counters, off the game's screen.** While the second screen shows the level page, the game's screen leaves out the bananas, the KONG letters and the lives that slide in at its top, and the row of tokens there after one is collected. A letter or token just picked up is still seen rising, and goes as it reaches its place; on the page it lights up at that moment. A row on This game brings them all back: **Game screen counters**, *Hide* (the default) or *Show*.

- Only the picture changes: the game draws them as ever, and RetroDS's bsnes patch leaves those sprites out.
- Nothing else is ever left out: not the letters, tokens, bananas and balloons lying in the level, nor an enemy passing where a counter would be.
- The token bonus's own count and time stay: they are that game's rules, and aren't on the second screen. Its count is in the very place of the bananas', so there that place is left alone.
- With one screen, or with the logo on the second, the counters are always there.

**DKC-8. Two players.** The pages show the player whose turn it is. In a contest each player has their own lives, bananas and levels, and the game swaps them at each turn, so the pages change with it. A team shares them. Nothing shows both players at once.

**DKC-9. The look.** Everything is the game's own art and font at whole-pixel sizes, on the green background of its file select, the same behind both pages so nothing jumps between them; it covers the screen and is never repeated, as its two sides don't meet. The pages are laid out for the screen they're on: the mockups' sizes on the lower screens of the Duo and the Thor, a quarter bigger on their wide top ones, where the page is unless the player swaps the screens. The balloon has Donkey's usual colors (the game darkens it with him in a cave). The player's Shader (scanlines) is over the page as it is over the game: even lines all the way down, as many as the game's picture has, whatever size the pieces are (the owner, Dec 24, 2026).

**DKC-10. Nothing written.** RetroDS writes nothing to this game: not its memory, not its save, no buttons pressed. It keeps no record of its own.

**DKC-11. The same in 1.0, 1.1 and 1.2.** The same moment gives the same page in all three.

## Exceptions

- **DKC-2, DKC-3 (Philosophy 3): pages the game never had.** All their pieces are the game's own art, names and numbers; laying them out as pages is RetroDS's.
- **DKC-2, DKC-3 (Philosophy 3): the count of bonus rooms.** The game only ever says when a level's are all found. The count says how many there are.
- **DKC-2 (Philosophy 3): the barrel as the bonus rooms' picture, and grey** for the letters and tokens not collected. The game has neither.
- **DKC-7 (Philosophy 1; `docs/DECISIONS.md`, one renderer patch): the counters left out of the game's picture.** `retrods_hide` leaves out one sprite today and has to take several.

## Decided by the owner (Dec 23, 2026, on these rules)

1. The island's map shows the world page of the world the Kongs stand on (DKC-1), not the logo.
2. A beaten level has Donkey's or Diddy's head, as the game's map does (DKC-3), not always Diddy's as in the mockup.
3. A letter or token just picked up is still seen rising, and is gone at the top (DKC-7).
4. No barrel for a level without bonus rooms, no letters or barrel at a boss, and the layout closed up where they're out (DKC-2).

## How it's found (host)

The memory is in `tools/labels/` (`docs/mapping-control.md` says how each was proven), at the same addresses in all three versions. What the pages use: `frame_routine` (what is up; its values differ by version), `place`, `level`, `level_flags`, `map_links`, `lives`, `bananas`, `kong_letters`, the four `_tokens`, `kong_flags`, `players`, `contest_turn`.

**In the cartridge** (Dec 23, 2026). The tables hold the same bytes in every version, but for the pointers to the names, so a table's place can be checked by its content:

| What | 1.0 | 1.1 | 1.2 |
|---|---|---|---|
| Which name each place has, a byte a place | `B8A07A` | `B8A07D` | `B8A19C` |
| The English names' pointers, 168 (hex) further on; plain ASCII, the last letter with bit 80 | `B8A1E2` | `B8A1E5` | `B8A304` |
| Bonus rooms, a byte a level: **the rooms plus one**; 0 for a boss | `BCC288` | `BCC288` | `BCC2B8` |
| The paths: three bytes each, a level, and the two spots its beating joins; 0 ends them | `B89853` | `B89856` | `B89986` |
| The font, 2 bits a pixel, 16 bytes a letter in ASCII order, from "!" | `E9D6EC` | the same | the same |
| The KONG letters' and golden digits' tiles, 4 bits a pixel | `F9E465`, `F9E825` | the same | the same |
| The counter's banana | `F9EB65` | the same | the same |
| The map's sprites (the heads), as in video memory from tile 40; their palettes | `C20A80`; `F9BF03` | the same | the same |
| Sprite palettes, 15 colors each: the counters, tokens, barrel, Donkey | `BC86F2`, `BC89A4`, `BC872E`, `BC849A` | the same | the same |
| The file select's background, 2 bits a pixel: tiles, map, colors | `C96A77`, `EF7FBE`, `F9D463` | the same | the map at `D20000` |
| The title screen: tiles, map, colors | `EF0700`, `EF0000`, `F9B4A3` | the same | the same |

- **The "!":** the game counts the bits 01 to 40 of a level's flags (beaten, and each room) and compares the count with the byte above; equal, and not 0, is "!". Bit 80 isn't counted: it says Diddy was in front, and picks the head on the map (seen, Dec 23: a level flagged 01 has Donkey's head, 81 Diddy's).
- **A world's levels** follow from the paths: the spots joined to each other. The six worlds have 5, 5, 6, 6, 6 and 5 levels and a boss each.
- **Reptile Rumble has two spots** on its map (`EA`, `01`), one level: one row, one page. Entered from the first, `level` holds `EA`; a spot is matched to its level by its name. It's the only level like that (all 169 ways into the maps' spots tried, `dkcenter`; the owner found it on the Duo, Dec 24, 2026: the logo in its place).
- **What decides the page** is `frame_routine` and `level` alone, and the game's code writes `level` in three places: B on a map, and twice at its ending. So nothing inside a level (its rooms, barrels, a life lost) can take its page away. **The ending** (seen, Dec 24, 2026): the galleon, Cranky (the logo), the full hoard for some seconds (Jungle Hijinxs' page: it's a room of it), then the credits, which are a room too (`5E`) with `level` still Jungle Hijinxs': the logo there, by its place.
- **Three of Kongo Jungle's paths have a bend,** a place of its own where the Kongs are for a second or two as they walk: `72` between Jungle Hijinxs and Ropey Rampage, `70` and `71` between Cranky's and Reptile Rumble, `73` between Coral Capers and Funky's. No other map has any. A place's world is told by the map it's on (`BCF44B`, `BCF47B` in 1.2: a byte a place, 0 the island or none, then two a world). Found in the owner's clip from the Duo, Dec 24, 2026: the page had been tried standing on every spot and never walking (`dkcwalk` walks them all).
- **Gang-Plank Galleon** (`68`) is on the island, in no world.
- **The game's counters** are sprites: a banana at 16, 8 with its digits right of it; the letters around 84 to 172, 12; the balloon at 192, 9 with its digits from 215. The lives and letters slide in and out, and the balloon's tiles move about in video memory: a place alone doesn't name them, so they are told by the game's own object for them (kind 41 a letter of the row, state 5 the one rising; 45 a token, state 1 rising, 2 the row; `7E1E25` the balloon's slot). The objects are 58 slots, not 26: the letters are in the last 32. The game draws the whole row of tokens with the newest one's tiles, itself last.
- **All four letters taken:** the game clears their bits and sets 10 till the level is left; the page keeps the four lit.
- **Sprites** are kept as poses, `BBCC9C` + the pose's number: a header, where the pieces go, the tiles (`src/dkc.c`, `pose`).
- **In an animal's bonus** (`7E1E15` bit 0400, the same in all three versions) the bananas' counter and `7E057B` hold what's collected there; the player's own are set aside at `7E0559` and put back at its end (Dec 24, 2026: the first build on the Duo left that count out and showed it as bananas).
- **In a contest** the game keeps the other player's record aside and swaps the two at each turn (seen, Dec 23: a life lost, and the map and the page are the other player's).

Bonus rooms, as the cartridge has them, for the tests to check against: Jungle Hijinxs 2, Ropey Rampage 2, Reptile Rumble 3, Coral Capers 0, Barrel Cannon Canyon 2; Winky's Walkway 1, Mine Cart Carnage 0, Bouncy Bonanza 2, Stop & Go Station 2, Millstone Mayhem 3; Vulture Culture 3, Tree Top Town 2, Forest Frenzy 2, Temple Tempest 2, Orang-utan Gang 5, Clam City 0; Snow Barrel Blast 3, Slipslide Ride 3, Ice Age Alley 2, Croctopus Chase 0, Torchlight Trouble 2, Rope Bridge Rumble 2; Oil Drum Alley 4, Trick Track Trek 3, Elevator Antics 3, Poison Pond 0, Mine Cart Madness 3, Blackout Basement 2; Tanked Up Trouble 1, Manic Mincers 2, Misty Mine 2, Loopy Lights 2, Platform Perils 2.

## Not seen yet

- Gang-Plank Galleon's fight played through (its ending was reached from another boss's).
