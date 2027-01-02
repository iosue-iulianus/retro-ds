# ChuChu Rocket!

| | |
|---|---|
| Releases | Dreamcast, USA, V1.007 (`MK-51049`). Europe's and Japan's are other programs: they keep the VMU alone, as every Dreamcast game (`docs/games/dreamcast.md`) |
| Known by | The product number, then the program itself (a word of its code, `src/chuchu.c`) |
| Module | `chuchuModule`, the row at the end of `src/game_chuchu.c`. What it doesn't have is `dcModule`'s: the core's options, the picture, which screen the game is on |
| Code | `src/chuchu.c` (the game's memory read, its cursor placed), `src/chuchu_art.c` (its pictures, from the disc), `src/game_chuchu.c` (a play session: the two screens, a finger turned into the game's own moves) |
| Tests | `scripts/check-games.sh ccr` (`tests/regress/ccr.json`, each case naming the rules it checks; the states in `test-data/dreamcast/chuchu-rocket/`) |
| Addresses | `tools/labels/MK-51049.txt` |
| Status | Rules from the owner's picks of Dec 31, 2026 (#328). and Jan 1, 2027. Touch played by the owner on the Duo, Jan 1, 2027; the top screen run there by script the same night (60 frames a second with a CRT shader), not yet played |

What RetroDS does with this game. Each rule is a promise; change the rule here first, then the code, then the tests. Rule numbers are never reused: a dropped rule stays, marked *retired*. A Dreamcast game's own rules (DC-1 to DC-21: discs, cards, states) hold here too, but for DC-2 and DC-3 while a board is up.

*The owner's decisions, Dec 31, 2026, from moving mockups (`ui-mockups/crazy-taxi-chuchu-236/`, beside the repository): the whole game on the top screen, the board alone on the bottom one, filling it; a finger put on a tile and slid the way the mice should go. Jan 1, 2027, after playing it on the Duo: "it's great and the touches work", but both screens showing the board was "a bit off". From mockups (`ui-mockups/chuchu-top-328/`): the board leaves the top screen, which has the rest of the game large, a puzzle's last failed try, a battle's scoreboard, a challenge's goal (1C, 2A, 3A: "Perfect"). Puzzle matters most: a handheld has one player.*

## Rules

**CCR-1. While the game shows a board to play, it's on the second screen:** in 4P Battle and Team Battle from their start until the time is up, in Stage Challenge and Puzzle until they're left (what the game writes over it too: a stage's name, CLEARED!, FAILED!), paused or not. Everywhere else (the title, the menus, a battle's winner, Puzzle Edit, the game playing by itself), the VMU, as for every Dreamcast game.

**CCR-2. The board is the game's own picture,** the same frame as on the game's screen, only the 12 x 9 tiles and their fence, as large as fits. Nothing is drawn over it.

**CCR-3. A finger put on a tile brings the game's own cursor there** (player 1's), at once.

**CCR-4. Slid up, down, left or right, it lays an arrow that way** on the tile where it came down, while it's still sliding. One arrow a touch. A slide so near a diagonal that the way isn't sure waits until the finger has gone further. What may be laid where is the game's to say: which arrows a puzzle has, three at a time in a battle, none on a rocket or while the roulette turns.

**CCR-5. In a puzzle, a tap on an arrow takes it back.** So does a slide on it, as pressing any arrow's button there does in the game. In the other kinds of game an arrow can't be taken back, and a tap does nothing more than bring the cursor.

**CCR-6. Paused, or with the stage over, touches lay nothing:** they answer the menu that's up (CCR-13). What a finger asked before a state was loaded is forgotten.

**CCR-7. Every button still works,** at any time: the stick and the arrows' buttons, Start Dash and Cancel (the triggers), Start. For the moment an arrow is being laid by touch (three frames, two between arrows), the player's own arrow buttons wait.

**CCR-8. What's written to the game: where the cursor is,** and nothing else: player 1's, `8C186CFC` (across) and `8C186D04` (down), four bytes each, for a touch, while a board is in play and not paused. In Puzzle Edit the same of its own two cursors, a byte for the column and one for the row: the board's (`8C22EEA4`) and the keyboard's (`8C240846`). The arrow itself, a wall, a mouse or a letter is the game's own button, pressed.

**CCR-9. The board is on one screen only.** While it's on the second screen, the game's screen has the rest of what the game shows, large, on the game's own star sky from edge to edge (CCR-10 to CCR-12). Everything there is the game's own art from the player's disc, in the game's language, with its numbers live; the clock, the meter and a puzzle's name are the game's picture itself. Anywhere the board isn't on the second screen, the game's screen is the game as it is. The last challenge (End) keeps the whole game there too: it hasn't been seen.

**CCR-10. In a puzzle:** the stage, its set and its name, the arrows still to lay, and the game's own white buttons for Start Dash and Cancel, larger and without the triggers' names over them (once it's solved, they're gone: the second screen has the ones to go on). They're on the right of the screen, where a thumb reaches them (the owner, Jan 1, 2027). On the left **the last try**: the moment the last run failed, with the game's own red circle round where, until the stage is solved or left. While there's none, **the VMU,** as the game draws it: the mouse running, the cat, the logo, in turn, the same in every kind of game. Once a puzzle is solved it says "Now Saving" and then "OK" (or "NG": nothing was saved, as with no save on the card). Under it Pause, a button as those two.

**CCR-11. In a battle, a scoreboard:** the clock, the rocket meter, each player's or team's score in its own box, COMPUTER on the ones the computer plays, and the crowns for who leads once anyone has scored.

**CCR-12. In a challenge, its goal:** the card the game shows before it starts, from then until the challenge is left, with the clock and the meter; in 100 mice the mice so far, in Cat soccer both sides' score.

**CCR-13. The menus over a board are answered by touch,** and stand in the middle of the second screen, large, over the board as it was: PAUSED (Resume, Quit), a puzzle CLEARED and a challenge CLEARED (Next in yellow and Stage Select in blue, rockets as a failed challenge has; the challenge's times; Excellent!! where a puzzle was solved with arrows to spare), a challenge FAILED (Try again, Stage Select). The option lit is the one the game has lit, whichever way it got there. A tap on an option chooses it, pressed as the game's own buttons. Where the game only waits to go on, a challenge's card and a battle's winner, a tap anywhere does. A menu takes touches a third of a second after it comes up, so that a slide meant for the board doesn't answer it. Once answered, a menu stays where it is until the game's own has gone from its picture too: the picture is up to three frames behind, and when the game is quit from its pause it shows that, off the middle, for 20 frames more. The last challenge (End) has the game's own menus, cut with the board: paused it's as the others.

**CCR-14. Start Dash, Cancel and Pause are touched too,** where a puzzle has them on the game's screen. Pause is Start. For the other two the trigger is down while the finger is. So, as with the trigger, touching Start Dash again while the mice run, or holding it, makes them run twice as fast. The one touched sits a little lower.

**CCR-15. A touch never opens RetroDS's menu in this game,** on either screen, in its menus too: a game played by touch would have it come up by mistake. Back opens it, as everywhere, and the hotkeys.

**CCR-16. The board's edges are the board's.** While a board is being played, a swipe in from the sides of its screen is a slide on the outer tiles, not Android's back gesture. Paused, in the menus, on the other screen and in RetroDS's own menu the gesture is Android's again. (The swipe up from the bottom edge stays Android's: no app can take it.)

**CCR-17. The game's menus are touched,** on its own screen. The title: a tap anywhere, on either screen, is Start. Mode Select: a tap on a mode enters it. The lists of stages (Puzzle, 4P Battle, Team Battle, Stage Challenge): a tap on a number moves the game's selector there, and the L and R beside the mode or the points change them. Wherever a bar says what the buttons do (Enter, Previous, Start Game, Cancel, Next), its words are those buttons: the lists, which VMU, a battle's players, Help, Options. Everything is done with the game's own buttons: a selector is walked there with the D-pad, four or five quick steps at most. A challenge still locked (End) can't be gone to: the selector stops beside it. Not touched: a battle's players themselves, Help's and Options' lines, Network and Homepage.

**CCR-18. The game says so.** The title's line reads TAP OR PRESS START BUTTON!, blinking as the game's does, and the hint under a list of stages "Tap or L/R Changes the Mode" (a battle's: "the number"). The words are set from the game's own letters, over the game's own line; with covers off they aren't there. In Japanese the hint stays as it is: its art is another.

**CCR-19. What's tapped looks like a button, not like a pad's.** In the game's menus the words in its bars that say what A, B and the rest do are rockets, the shape its modes have: yellow goes on (Enter, Start, Start Game, Next), blue goes back, and Previous and the VMU screen's Cancel fly that way, nose to the left (Help Menu is blue too). The lists of stages have Previous and Start alone. Where the D-pad still does the choosing (which VMU, a battle's players, Options, Help), the game's "Select" stays beside them. They lie over the game's own bar and fade in and out with it; with covers off the bar is the game's. The buttons all still work. Japanese keeps the game's own bars, and has no Pause: its words are other art.

**CCR-20. Puzzle Edit is built by touch.** Its board is on the second screen, as large as a puzzle's, and its eight tools on the game's screen, where a tap chooses one (L and R, pressed for the player); with File or Play chosen, what they do is under them. With a tool chosen, on the board:

- **Walls** are drawn along the lines between the tiles, a stroke as long as the finger goes, round corners too. A stroke that begins on a wall takes walls away instead. A tap by a wall takes that one away.
- **Mice, cats and the solution's arrows:** a slide on a tile, the way it should face. A tap on one takes it away.
- **Rockets and holes:** a tap puts one there, or takes it away.
- A button is only pressed while the game has the tool it was meant for. The same button does something else in another tool: in File it deletes.
- **Play** tries the puzzle with its solution; another tool touched meanwhile stops it first. Once every mouse is home the game says Save OK, shown beside Exit, and lets it be saved.
- The game's questions come up over the board, with rockets for Yes, No and Enter (CCR-19). Its lists of puzzles are touched on the game's screen: a row chooses, Enter goes on. To name one, its keyboard is on the second screen, large, and on the game's as it is.
- Puzzles are kept by the game on the VMU, as it keeps any.

## Exceptions

- **CCR-3 to CCR-5 (Philosophy 5, "play with the buttons"): this game is played by touch.** The owner's word, Dec 31, 2026: its one move is pointing at a tile and a way, which a finger does directly. The buttons all still work.
- **CCR-8 (`docs/DECISIONS.md`, press rather than write): the cursor's place.** Steering it there with the stick takes up to a second or more, which is the game.

- **CCR-15 (`docs/MENUS.md`: a tap opens the menu): not here.** The owner, Jan 1, 2027: "force the retrods menu on this game to be only accessible via android back".
- **CCR-18 (the game's screen is the game; Philosophy 3): words the game doesn't say.** The owner, Jan 2, 2027: 'Can we have the start screen say "TAP OR PRESS START BUTTON!"', and the hint "to notate that you can tap there as well".
- **CCR-19, CCR-10 and CCR-13 (the game's screen is the game; Philosophy 3): rockets where the game names a pad's buttons, and Pause, a button it hasn't got.** The owner, Jan 2, 2027: "it's not super evident that A is continue or B is to go back", and of L and R "they are labelled by the physical buttons"; of Previous, "can we mirror the rocket so it looks like it's going backwards"; picked from mockups the same day, Pause asked for with them. A puzzle's Start Dash and Cancel were rockets for one build, and then the game's white buttons ("I'm not a fan of the start dash and cancel buttons"). The shapes and letters are the game's (the rockets' nozzles, which its picture cuts flat, are rounded off; Pause's P is made from its D, its u is an n turned round). SEGA's own phone version took the triggers' names off too.
- **CCR-10: the VMU on the game's screen.** The owner, Jan 2, 2027: "Perhaps we should show the VMU in the area that the level grid currently is". The list of stages was there before.
- **CCR-20 (Philosophy 3 and 5): the editor's arrangement, and walls in one stroke,** which the game sets one at a time. The owner, Jan 2, 2027: "Support for the level editor would be awesome"; picked from mockups the same day. Each wall is still the game's own, one press each.
- **CCR-9 (the game's screen is the game): the board leaves it.** The second screen has taken it over; the owner's pick, Jan 1, 2027.
- **CCR-10 (Philosophy 3): the last try stays up.** The picture and the circle are the game's, which wipes them after two seconds. It makes a puzzle a little easier. The owner's pick, Jan 1, 2027.
- **CCR-13 (Philosophy 3): the menus' places and sizes.** In the game they're off the board's middle, and cut to the board they lost their edges. The owner, Jan 1, 2027: "not centered and should support touch".
- **CCR-10 to CCR-12 (Philosophy 3): the arrangement.** The game's pieces, larger than it has them and in other places.

## What the game does, as found

- **It looks at the pad every other frame.** A place and a button there for one frame can be missed, or lay the arrow on the tile before. Three frames with both, two without: 41 to 56 slides of 60, one every 7 to 14 frames, laid their arrow on their tile, and the rest had a rocket, a hole, another's arrow or the roulette in the way.
- **The board is at the same place in all four kinds of game,** and in widescreen it keeps its size and its place about the middle. Puzzle Edit's is elsewhere.
- **The other players' cursors** are three more like player 1's. Touch is player 1's.

- **A puzzle has phases:** arrows being laid, running, failed (two seconds), solved. A run ends the same way whether a mouse is lost to a hole or a cat, or a cat gets a rocket.
- **Puzzle Edit** says what it's on in a byte (`8C2409F1`), a little before its picture shows it, and still after it's been left: RetroDS goes by both. Its solution is a list of its own, not in the board's table.
- **The disc has a folder for each language** with the same files: archives of named textures, packed with Sega's PRS. They're read once, in under a tenth of a second on the PC.

## Known limits

- In Puzzle Edit's list of places to save to, the ones past the twelfth are reached a row at a time, by its red arrow.
- Two or more players can't be played: RetroDS plugs in one controller.
