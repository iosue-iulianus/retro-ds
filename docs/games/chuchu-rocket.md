# ChuChu Rocket!

| | |
|---|---|
| Releases | Dreamcast, USA, V1.007 (`MK-51049`). Europe's and Japan's are other programs: they keep the VMU alone, as every Dreamcast game (`docs/games/dreamcast.md`) |
| Known by | The product number, then the program itself (a word of its code, `src/chuchu.c`) |
| Module | `chuchuModule`, the row at the end of `src/game_chuchu.c`. What it doesn't have is `dcModule`'s: the core's options, the picture, which screen the game is on |
| Code | `src/chuchu.c` (the game's memory read, its cursor placed), `src/game_chuchu.c` (a play session: the board, a finger turned into the game's own moves) |
| Tests | `scripts/check-games.sh ccr` (`tests/regress/ccr.json`, each case naming the rules it checks; the states in `test-data/dreamcast/chuchu-rocket/`) |
| Addresses | `tools/labels/MK-51049.txt` |
| Status | Rules from the owner's picks of Dec 31, 2026 (#328). Run on the Duo by script on Jan 1, 2027 (60 frames a second in a full battle); not yet played there by hand |

What RetroDS does with this game. Each rule is a promise; change the rule here first, then the code, then the tests. Rule numbers are never reused: a dropped rule stays, marked *retired*. A Dreamcast game's own rules (DC-1 to DC-21: discs, cards, states) hold here too, but for DC-2 and DC-3 while a board is up.

*The owner's decisions, Dec 31, 2026, from moving mockups (`ui-mockups/crazy-taxi-chuchu-236/`, beside the repository): the whole game on the top screen, the board alone on the bottom one, filling it; a finger put on a tile and slid the way the mice should go.*

## Rules

**CCR-1. While the game shows a board to play, it's on the second screen:** in 4P Battle and Team Battle from their start until the time is up, in Stage Challenge and Puzzle until they're left (what the game writes over it too: a stage's name, CLEARED!, FAILED!), paused or not. Everywhere else (the title, the menus, a battle's winner, Puzzle Edit, the game playing by itself), the VMU, as for every Dreamcast game.

**CCR-2. The board is the game's own picture,** the same frame as on the game's screen, only the 12 x 9 tiles and their fence, as large as fits. Nothing is drawn over it. The game's screen stays whole: the time, the scores, the arrows left.

**CCR-3. A finger put on a tile brings the game's own cursor there** (player 1's), at once.

**CCR-4. Slid up, down, left or right, it lays an arrow that way** on the tile where it came down, while it's still sliding. One arrow a touch. A slide so near a diagonal that the way isn't sure waits until the finger has gone further. What may be laid where is the game's to say: which arrows a puzzle has, three at a time in a battle, none on a rocket or while the roulette turns.

**CCR-5. In a puzzle, a tap on an arrow takes it back.** So does a slide on it, as pressing any arrow's button there does in the game. In the other kinds of game an arrow can't be taken back, and a tap does nothing more than bring the cursor.

**CCR-6. Paused, or with the stage over, touches do nothing.** What a finger asked before a state was loaded is forgotten. For a second after a board goes (a battle's time is up), a touch is taken for one of its last and does nothing: it doesn't open RetroDS's menu, as a touch on the VMU does.

**CCR-7. Every button still works,** at any time: the stick and the arrows' buttons, Start Dash and Cancel (the triggers), Start. For the moment an arrow is being laid by touch (three frames, two between arrows), the player's own arrow buttons wait.

**CCR-8. What's written to the game: where player 1's cursor is,** and nothing else: `8C186CFC` (across) and `8C186D04` (down), four bytes each, for a touch, while a board is in play and not paused. The arrow itself is the game's own button, pressed.

## Exceptions

- **CCR-3 to CCR-5 (Philosophy 5, "play with the buttons"): this game is played by touch.** The owner's word, Dec 31, 2026: its one move is pointing at a tile and a way, which a finger does directly. The buttons all still work.
- **CCR-8 (`docs/DECISIONS.md`, press rather than write): the cursor's place.** Steering it there with the stick takes up to a second or more, which is the game.

## What the game does, as found

- **It looks at the pad every other frame.** A place and a button there for one frame can be missed, or lay the arrow on the tile before. Three frames with both, two without: 41 to 56 slides of 60, one every 7 to 14 frames, laid their arrow on their tile, and the rest had a rocket, a hole, another's arrow or the roulette in the way.
- **The board is at the same place in all four kinds of game,** and in widescreen it keeps its size and its place about the middle. Puzzle Edit's is elsewhere.
- **The other players' cursors** are three more like player 1's. Touch is player 1's.

## Known limits

- Puzzle Edit is played with the buttons.
- Two or more players can't be played: RetroDS plugs in one controller.
