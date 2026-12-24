# Donkey Kong Country 2: Diddy's Kong Quest

| | |
|---|---|
| Releases | USA 1.0 and 1.1 (Rev 1), both on this page; each has English and French. Europe and Japan are other ROMs with other addresses: not handled |
| Dumps | `006364DB` "Donkey Kong Country 2 - Diddy's Kong Quest (USA) (En,Fr)"; `4E2D90F4` "(USA) (En,Fr) (Rev 1)" (4 MB, 2 KB battery RAM) |
| Module | not built yet (#232) |
| Tests | not built yet |
| Status | Rules written Dec 24, 2026, from the owner's picks; waiting for the owner's word before building |

What RetroDS does with this game. Each rule is a promise; change the rule here first, then the code, then the tests. Rule numbers are never reused: a dropped rule stays, marked *retired*.

*The owner's decisions, Dec 24, 2026, from mockups (`ui-mockups/dkc2-second-screen/`, beside the repository): the file select's treasure map behind both pages; in a level, a Kremkoin for each bonus room, and Banana Coins the only coins counted; along the bottom of a world's page the lives, the three coins and the percentage. The rest follows the first game's (`donkey-kong-country.md`): counters only in a level, the world's levels while the game shows a map, the game's own counters off its screen, a swipe through the worlds, the game's own animations.*

## Rules

**DKC2-1. The second screen follows the game by itself.** In a level, the level page (DKC2-2). On a world's map, the world page (DKC2-3), standing or walking; on the map of the whole island, the world page of the world the Kongs stand on. Everywhere else, the logo (DKC2-6). There are no tabs. The one thing to touch is a swipe on the world page (DKC2-11). While the game fades from one to the other, the last page stays until the next is ready.

**DKC2-2. The level page.** From top to bottom:

- **The level's name,** as the game's map writes it, in the map's own lettering.
- **K O N G,** large, and beside them **the level's DK Coin:** in color once collected, else grey. The letters are this visit's, as in the game; the DK Coin is the save's.
- **Its bonus rooms:** a Kremkoin for each, in color once won, else grey, in the order the rooms come along the level (DKC2-5).
- **Bananas, Banana Coins, lives,** in a row, as the game's own counters show them. The lives have the head of the Kong in front.

Every number is the one the game keeps, and changes as the game changes it. The page stays the same through the level's bonus rooms, their announcement ("Find the token!"), the rooms warp barrels lead to and K. Rool's cabins: they are part of the level. It stays while paused. In a bonus room that counts stars it keeps the player's own bananas: the stars are that room's count (DKC2-7).

- **At a boss** the page is the name, the bananas, the lives and the Banana Coins. There are no letters, bonus rooms or DK Coin to find there, so none is shown.
- **What's left out leaves no hole:** the rest of the page closes up.

**DKC2-3. The world page.** The world's name, then its levels, a row each, in the order of the path, the ones reached so far. A row is:

- **The head the game's own map shows there:** Diddy's or Dixie's for a level beaten, whichever Kong was in front at its end; a Kremling's for one not beaten.
- **The level's name,** with the game's "!" and its DK mark when the game gives them (DKC2-5).
- **Its bonus rooms,** a small Kremkoin and how many are won, `2/3`, at the right. Nothing there for a boss. *(Open: the owner hasn't chosen between this, 4A, and a small coin for each, 4B.)*

The boss is the world's last row. The shops, Kong Kollege, the Monkey Museum, Swanky's, Funky's and Klubba's aren't levels and have no row; the page stays up while the Kongs stand on one.

Along the bottom: the lives, the Banana Coins, the Kremkoins, the DK Coins, and how much of the game is done, `42%`: the game's own count, the one on its file select, up to 102.

- **Krazy Kremland** has two maps in the game and is one page: its six levels and its boss, in the order of the path across both.
- **The Lost World** is one page: the level behind each of Klubba's five toll gates, in the order of the worlds they're in, and Krocodile Kore last. The game shows each gate's part on a map of its own; from any of them it's this page.

All the rows fit without scrolling: seven at most.

**DKC2-4. Never a level not reached yet.** A level has a row once the game's map lets the Kongs go there. What isn't reached gives nothing away: no name, no empty row, no "and 3 more". The same for a world, the Lost World too.

**DKC2-5. The bonus rooms, the "!" and the DK mark are the game's.** A room counts once it's won: when its Kremkoin is taken, not on going in. How many a level has, and which, come from the cartridge, never from a table of RetroDS's. The "!" comes exactly when the game's map writes it, every bonus room won, and the DK mark when its map does, the DK Coin taken. The order of the rooms along a level is the order of their entrances in the level's own list of things; where that doesn't tell, the game's own order.

**DKC2-6. The logo everywhere else.** It is the title screen's picture, whole. Shown at the title, the opening, the file select, the players' screen, the shops, the game over and the credits. Also whenever RetroDS can't tell which level or world it is.

**DKC2-7. The game's own counters, off the game's screen.** While the second screen shows the level page, the game's screen leaves out the bananas, the KONG letters, the lives, and the coin and its number that come up when a Banana Coin, Kremkoin or DK Coin is taken. A letter or coin just picked up is still seen rising, and goes as it reaches its place; on the page it lights up or counts at that moment. A row on This game brings them all back: **Game screen counters**, *Hide* (the default) or *Show*.

- Only the picture changes: the game draws them as ever, and RetroDS's bsnes patch leaves those sprites out.
- Nothing else is ever left out: not the letters, coins and bananas lying in the level, nor an enemy passing where a counter would be.
- A bonus room's time and its count of stars stay: they are that room's rules, and aren't on the second screen.
- With one screen, or with the logo on the second, the counters are always there. In the shops too: the second screen has the logo there.

**DKC2-8. Two players.** The pages show the player whose turn it is. In a contest each player has their own lives, bananas, coins and levels, and the game swaps them at each turn, so the pages change with it. A team shares them. Nothing shows both players at once.

**DKC2-9. The look.** Everything is the game's own art and lettering at whole-pixel sizes, on the treasure map of its file select, darker than there so that the text stands out; the same behind both pages so nothing jumps between them. It covers the screen and is never repeated. The pages are laid out for the screen they're on, the wide top ones and the lower ones of the Duo and the Thor. The player's Shader is over the page as it is over the game.

**DKC2-10. Nothing written.** RetroDS writes nothing to this game: not its memory, not its save, no buttons pressed. It keeps no record of its own.

**DKC2-11. A swipe looks at the other worlds.** As in the first game (DKC-12): only worlds reached, a dot for each at the bottom, and back to the Kongs' world as soon as they move to another spot or go into a level. It only looks: the Kongs stay where they are.

**DKC2-12. What moves in the game moves here,** with the game's own pictures, at its own pace, and still while it's paused: the coins turn, those collected only; the banana turns as on the game's counter. With all four letters, the row flashes, then each letter flies to the lives and the life is given, at the moment the game's own (hidden by DKC2-7) do. After it the four stay lit until the level is left.

**DKC2-13. English and French.** The names are in the language the game is set to on its file select, with its own accents.

**DKC2-14. The same in 1.0 and 1.1.** The same moment gives the same page in both.

## Exceptions

- **DKC2-2, DKC2-3 (Philosophy 3): pages the game never had.** All their pieces are the game's own art, names and numbers; laying them out as pages is RetroDS's.
- **DKC2-2 (Philosophy 3): the bonus rooms shown one by one.** The game only ever says when a level's are all won.
- **DKC2-2, DKC2-11 (Philosophy 3): grey** for the letters, coins and rooms not collected, and for the other worlds' dots. The game has none.
- **DKC2-3 (Philosophy 3): Krazy Kremland's two maps and the Lost World's five** are a page each.
- **DKC2-7 (Philosophy 1; `docs/DECISIONS.md`, one renderer patch): the counters left out of the game's picture,** by the first game's call, `retrods_hide_sprites`, as it is.
- **DKC2-9 (Philosophy 3): the treasure map darkened.**
- **DKC2-11 (Philosophy 3): the dots.** One from the file select's lettering.

## How it's found (host)

The memory, and how each was proven, is in `tools/labels/006364DB.txt` (1.0) and `4E2D90F4.txt` (1.1): at the same addresses in both, but for what the screens' routines are. What the pages use: `frame_routine` and `mode_routine` (what is up), `level`, `room`, `map`, `spot`, `spots_state`, `rooms_won`, `dk_coins_got`, `percentage`, `lives`, `bananas`, `bananas_kept`, `banana_coins`, `kremkoins`, `dk_coins`, `kong_letters`, `front_kong`, `language`, `players`, `contest_turn`.

**In the cartridge** (Dec 24, 2026): the map's spots with their names, links and levels, the levels' records with their exits, and each world's levels say the same in both versions.

- **A level's bonus rooms** are those of its exits (eight at most) that lead to a room of type 1 with a kind that isn't 0: 1, 2 or 3, what its announcement says. The game counts them so, for its "!".
- **Animal Antics** is `9A` on the map and as the level; its bonus room is among `9B`'s exits, and the game itself looks there.
- **A bonus room's entrance** is an object of the level's list: a door or a wall (kinds 94, 124) with the exit's number at its +42, or a barrel (kind 140, its +46 with bit 2000) with the exit at the high byte of its +26.
- **In a room that counts stars** `bananas` holds the stars, and `bananas_kept` the player's own with bit 8000.
- **Packed:** the backgrounds and the title, as a stream of 4-bit commands after a 39-byte header. Unpacked so, they are video memory's bytes, all of them, in both versions. The lettering, digits, letters, coins and heads aren't packed.

Bonus rooms, as the cartridge has them, for the tests to check against: Pirate Panic 2, Mainbrace Mayhem 3, Gangplank Galley 2, Lockjaw's Locker 1, Topsail Trouble 2; Hot-Head Hop 3, Kannon's Klaim 3, Lava Lagoon 1, Red-Hot Ride 2, Squawks's Shaft 3; Barrel Bayou 2, Glimmer's Galleon 2, Krockhead Klamber 1, Rattle Battle 3, Slime Climb 2, Bramble Blast 2; Hornet Hole 3, Target Terror 2, Bramble Scramble 1, Rickety Race 1, Mudhole Marsh 2, Rambi Rumble 2; Ghostly Grove 2, Haunted Hall 3, Gusty Glade 2, Parrot Chute Panic 2, Web Woods 2; Arctic Abyss 2, Windy Well 2, Castle Crush 2, Clapper's Cavern 2, Chain Link Chamber 2, Toxic Tower 1; Screech's Sprint 1; Jungle Jinx, Black Ice Battle, Klobber Karnage, Fiery Furnace and Animal Antics 1 each.

## Not seen yet

- The entrance of one bonus room or more in nine of the 39 levels (Mainbrace Mayhem, Hot-Head Hop, Barrel Bayou, Slime Climb, Mudhole Marsh, Gusty Glade, Chain Link Chamber, Screech's Sprint, Black Ice Battle): the order there.
- The Lost World's maps with only some of the gates paid, the ending, and the credits.
