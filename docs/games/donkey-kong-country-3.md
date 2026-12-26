# Donkey Kong Country 3: Dixie Kong's Double Trouble!

| | |
|---|---|
| Releases | USA, on this page; it has English and French. Europe and Japan are other ROMs with other addresses: not handled |
| Dump | `448EEC19` "Donkey Kong Country 3 - Dixie Kong's Double Trouble! (USA) (En,Fr)" (4 MB, 2 KB battery RAM) |
| Module | `dkc3Module`, the row at the end of `src/game_dkc3.c` (its setting on This game, its hooks) |
| Code | `src/dkc3.c` (the tables, the art, the pages laid out, the counters' sprites), `src/game_dkc3.c` (a play session); `src/dkcart.c` unpacks the pictures, with the second game. `tools/dkc3_save.py` makes test saves |
| Tests | `scripts/check-games.sh dkc3` (`tests/regress/dkc3.json`, each case naming the rules it checks; the states in `test-data/donkey-kong-country-3/`); the harness's `dkc3` commands (`tools/harness_dkc3.c`) |
| Status | Rules agreed with the owner Dec 26, 2026; built the same day (#233), run on the Duo by the session; the owner has yet to play it |

What RetroDS does with this game. Each rule is a promise; change the rule here first, then the code, then the tests. Rule numbers are never reused: a dropped rule stays, marked *retired*.

*The owner's decisions, Dec 26, 2026, from mockups (`ui-mockups/dkc3-second-screen/`, beside the repository): Wrinkly's television behind every page; in the list of levels the map's own flag and a count of Bonus Coins; the status page the television's own, bigger; it comes up on the big map and inside every house; along the bottom of the list the lives, the three coins and the percentage; the game starts on the bottom screen. The rest follows the first two games (`donkey-kong-country.md`, `donkey-kong-country-2.md`).*

## Rules

**DKC3-1. The second screen follows the game by itself.** In a level, a boss's too, the level page (DKC3-2). On a world's map, that world's list (DKC3-3). On the big map between the worlds, and inside every house and cave, the status page (DKC3-4). Everywhere else, the logo (DKC3-7). There are no tabs. The one thing to touch is a swipe, outside a level (DKC3-10). While the game fades from one to the other, the last page stays until the next is ready.

**DKC3-2. The level page.** From top to bottom:

- **The level's name,** as the game's map writes it, in the map's own lettering.
- **K O N G,** large, and beside them **the level's DK Coin:** in color once collected, else grey. The letters are this visit's, as in the game; the DK Coin is the save's.
- **Its bonus rooms:** a Bonus Coin for each, in color once won, else grey, in the order the cartridge numbers them (DKC3-6).
- **Bananas, Bear Coins, lives,** in a row, as the game's own counters show them. The lives have Dixie's head whichever Kong leads: the game has no other there, only hers darker while Kiddy leads.

The page stays the same through the level's bonus rooms, their announcement, and the room at the end of the three underwater levels. It stays while paused. In a bonus room that counts something, the page keeps the player's own bananas.

- **At a boss** the page is the name, the bananas, the lives and the Bear Coins. The coin some bosses drop isn't shown: that would give it away.
- **Rocket Rush** has no bonus rooms. What's left out leaves no hole: the rest of the page closes up.

**DKC3-3. A world's list.** The world's name, then its levels, a row each, in the order of the path, the ones reached so far, and its boss last. A row is:

- **The flag the game's own map has there,** a boss's too, though on the map only Barbos has one. K: not beaten. Pink: beaten with Dixie in front. Blue: with Kiddy. It hangs until every bonus room is won, then it flies, as a K always does. A yellow pennant is the level's DK Coin.
- **The level's name,** with the game's "!" once every bonus room is won.
- **Its bonus rooms,** a small Bonus Coin and how many are won, `1/2`, at the right. Nothing there for a boss or Rocket Rush.

Along the bottom: the lives, the Bear Coins, the Bonus Coins, the DK Coins, and how much of the game is done, `42%`. Houses and caves have no row. All the rows fit without scrolling: six at most.

**DKC3-4. The status page** is what Wrinkly's television shows when the player saves, in the same arrangement, bigger: the file's name, the time played, the percentage, the DK Coins, the Bear Coins, the Bonus Coins, the Banana Birds, the cogs in their tray (those in hand and those Boomer has, as the game counts them) and the eight items. An item not had yet is the game's "?"; one held is in color; one given away is grey, as the television has it. It's always the game as it is now, not as it was last saved.

**DKC3-5. Never what isn't reached yet.** A level or boss has a row once the game's map lets the Kongs go there. A world has a page once the Kongs are in it or a level of it is beaten. What isn't reached gives nothing away: no name, no empty row, no dot. A Banana Bird's cave is never mentioned: the birds are only counted, on the status page.

**DKC3-6. The bonus rooms, the flags, the "!" and the percentage are the game's.** A room counts once its Bonus Coin is taken, not on going in. How many a level has, and which, come from the cartridge, never from a table of RetroDS's. The percentage is worked out as the game does it, up to 105.

**DKC3-7. The logo everywhere else.** It is the title screen's picture. Shown at the title, the opening, the file select, the game over, the photo album and the credits. Also whenever RetroDS can't tell which level or world it is.

**DKC3-8. The game's own counters, off the game's screen.** While the second screen shows the level page, the game's screen leaves out the bananas, the row of KONG letters, the lives, and the coin and its number that come up when one is taken. A letter or coin just picked up is still seen rising, and goes as it reaches its place. A row on This game brings them all back: **Game screen counters**, *Hide* (the default) or *Show*.

- Only the picture changes: the game draws them as ever, and RetroDS's bsnes patch leaves those sprites out.
- Nothing else is ever left out. A bonus room's time and count stay, and so does what a level itself counts, such as Rocket Rush's fuel.
- With one screen, or with the logo on the second, the counters are always there.

**DKC3-9. The game starts on the bottom screen,** the pages on the top one, until the player swaps them.

**DKC3-10. A swipe looks at the other pages,** outside a level: the status page first, then each world reached, in the game's order, a dot for each at the bottom. It goes back to the page of DKC3-1 as soon as the Kongs move to another spot, or go in or out of somewhere. It only looks: the Kongs stay where they are.

**DKC3-11. What moves in the game moves here,** with the game's own pictures, at its own pace, and still while it's paused: the coins turn, those collected only; the flags wave; on the status page the coins turn and the bird looks round. The banana turns as on the game's counter. In a level the coins and the banana change on every second frame only, a frame late at most: the page drawn two frames running made the Duo wait for its display (**device**, Dec 26, 2026). The letters collected make one turn every four seconds or so, and in between face the player. With all four, the row flashes, then each letter flies to the lives and the life is given, at the moment the game's own (hidden by DKC3-8) do. After it the four stay lit until the level is left.

**DKC3-12. The look.** Everything is the game's own art and lettering at whole-pixel sizes, on Wrinkly's television, the same behind every page, or the backdrop the player chose (DKC3-16). The television's frame keeps its corners and is made longer to fit the screen; what its glass mirrors stays in the middle. The pages are laid out for the screen they're on, the wide top ones and the lower ones of the Duo and the Thor. The player's Shader is over the page as it is over the game, Basic scanlines and the CRT ones.

**DKC3-13. Two players.** The pages show the player whose turn it is. In a contest each player has their own lives, coins, items and levels. A team shares them.

**DKC3-14. English and French.** The names are in the language the game is set to on its file select, with its own accents.

**DKC3-15. Nothing written.** RetroDS writes nothing to this game: not its memory, not its save, no buttons pressed. It keeps no record of its own.

**DKC3-16. The backdrop is the player's to choose** (the owner, Dec 26, 2026: some may not like the television), on This game: **Second screen backdrop**. The same one is behind every page, the status page too.

- *Television* (the default): Wrinkly's, as DKC3-12 has it.
- *Mountains:* the snowy mountains behind Skidda's Row, darkened to blue.
- *File select:* its wooden shelves, darkened.
- *World map:* the map of the world the page is about, darkened: in a level, that level's world; on a world's list, that world. On the status page, the world the Kongs are in, and on the big map the last one reached. With none reached yet, the television. As a swipe turns to another world its map comes in with its list.

A picture covers the screen, its sides or its top and bottom cut where the shapes differ; it's never stretched or repeated.

## Exceptions

- **DKC3-2, DKC3-3 (Philosophy 3): pages the game never had.** All their pieces are the game's own art, names and numbers; laying them out as pages, on its television, is RetroDS's.
- **DKC3-2, DKC3-3 (Philosophy 3): the bonus rooms shown one by one, and counted.** The game only ever says when a level's are all won.
- **DKC3-2, DKC3-10 (Philosophy 3): grey** for the letters, coins and rooms not collected, and for the other pages' dots. The dots are the full stop of the game's lettering.
- **DKC3-4, DKC3-12 (Philosophy 3): the television** bigger than on the game's screen, and its frame made longer.
- **DKC3-16 (Philosophy 3): the backdrops darkened,** so that the page reads over them. They're the game's own pictures; the game never has these pages over them.
- **DKC3-3 (Philosophy 3): the bosses' flags.** The game's own flags, by the byte it keeps for every place, but its maps have one at Barbos's only.
- **DKC3-8 (Philosophy 1; `docs/DECISIONS.md`, one renderer patch): the counters left out of the game's picture,** by the call the first two games use, `retrods_hide_sprites`.
- **DKC3-11 (Philosophy 3): the collected letters' turn.** The game turns those lying in a level, without a stop.

## How it's found (host)

The memory, and how each was proven, is in `tools/labels/448EEC19.txt`. What the pages use: `mode_routine` and `frame_routine` (what is up), `level`, `world`, `spot`, `places`, `kong_letters`, `bananas`, `bananas_kept`, `lives`, the five counts, `cogs_held`, `items_held`, `items_given`, `play_time`, `front_kong`, `language`, `players`, `contest_turn`.

- **What is up** (every house and cave entered): a level, boss or bonus room `B3:8076`; a bonus room's announcement `B2:98BA`; a map `B4:B179`; Wrinkly `B4:9930` and her television `80:B1ED`, Funky `B4:813A`, Swanky `B4:874E`, a bear `B4:8D82`, a bird cave `B4:9ED0`. Swanky's game is a level to the game: room `4D`. What loads or makes a screen keeps the last page: `80:8493`, `80:8048`, `B4:807B`, `B4:8009`, `B4:B087`. Demonstrations, the album and the credits have bit 8000 of `game_flags`.
- **A level's bonus rooms** are its record's ways out to rooms from `50` on: 81 in 39 levels, two each but Swoopy Salvo, Stampede Sprint and Tyrant Twin Tussle, which have three. The byte before a way out is the start one comes back to.
- **The percentage,** by the code: one for each level, boss and bird cave beaten, one more each for Kastle KAOS and Knautilus, one for each level with every bonus room won (Rocket Rush has none), and one for a flag not seen set yet (`7E05B1`, bit 40): 103. The last two come by playing without the game's help. A save with every level and boss beaten, every room won and no bird read 89% on the television, as this gives.
- **The backdrops** (DKC3-16) are packed as the television is. The big map between the worlds isn't one of them: it's scrolled, and put together from pieces.
- **Every level has one DK Coin,** by its list of things; Bazza's Blockade, Fish Food Frenzy and Floodlit Fish have it in the room at their end (`1A`, `1B`, `1C`).

## Not seen yet

- A boss's coin: by the code Belcha, Bleak, Barbos and Kastle KAOS drop a Bonus Coin and Knautilus a DK Coin.
- The Banana Bird Queen's ending. The photo album and the credits show the logo.
- Rocket Rush's fourth letter: its list names only K, O and N.
