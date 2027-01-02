# Resident Evil Code: Veronica

| | |
|---|---|
| Releases | Dreamcast, USA, both discs (`T1204N`). Japan's, Europe's and the later "Complete" version are other programs: they keep the VMU alone, as every Dreamcast game (`docs/games/dreamcast.md`) |
| Known by | The product number, then the program itself (`1ST_READ.BIN`, 3,915,142 bytes, CRC32 `B0252D7C`; the same on both discs) |
| Module | `recvModule`, the row at the end of `src/game_recv.c`. What it doesn't have is `dcModule`'s: the core's options, the picture, which screen the game is on |
| Code | `src/recv.c` (the game's memory read, a touch played), `src/recv_page.c` (the page and the map, from the disc), `src/game_recv.c` (a play session) |
| Tests | `scripts/check-games.sh cv` (`tests/regress/cv.json`, each case naming the rules it checks; the states in `test-data/dreamcast/code-veronica/`); the harness's `recv` commands (`tools/harness_recv.c`) |
| Addresses | `tools/labels/T1204N.txt` |
| Status | Rules agreed with the owner Dec 31, 2026 (#305), after a trial (#235) |

What RetroDS does with this game. Each rule is a promise; change the rule here first, then the code, then the tests. Rule numbers are never reused: a dropped rule stays, marked *retired*. A Dreamcast game's own rules (DC-1 to DC-21: discs, cards, states) hold here too, but for DC-2 and DC-3 while this page is up.

*The owner's decisions, Dec 24 and 31, 2026, from mockups (`ui-mockups/code-veronica-235/`, beside the repository): everything on one page; the whole floor; the game's word beside what a drag would do; the game's own command box; black behind it, or the map's grid.*

## Rules

**CV-1. The page is there while a game is played.** Before that (the logos, the title, the menus) the second screen is the VMU, as for every Dreamcast game.

**CV-2. Everything on one page,** laid out as the game's own status screen: the map at the left; at the right the weapon in hand (EQUIPMENT), the items (ITEM LIST) and the VMU; below the map the lighter's box (STANDARD) and the name of the item in hand, or of the one being touched. All of it is as the game has it at that moment.

**CV-3. The map is the game's own,** drawn from its files as its map screen draws it: only the rooms the player has been in, the one they're in red, doors, stairs, the marks for a typewriter and an item box, the player's arrow, where they stand and the way they face. What pulses in the game pulses here. It shows the player's floor, whole, and follows them to the next. There is no map to find in this game: its own screen says it shows "the areas you've been to".

**CV-4. Looking around.** A tap on a green arrow shows the next floor or area the player has reached that way, by the game's own order. Two fingers bring the map closer, up to four times, and one moves it then. The next room the player enters shows their own floor again.

**CV-5. The items** are the game's pictures in the game's order, each with its number as the game writes it: rounds, a percentage, or without end. Weapons two places wide take two. Eight places, or ten with the side pack.

**CV-6. A touch is played by the game itself,** in its own item screen, with its own buttons:

- **A tap on a weapon** (the lighter too) takes it in hand; on the one in hand, it's put away, as the game does.
- **An item dragged onto another** combines them, if the game's own table says they go together: a green frame and the game's word COMBINE say so before the finger lets go. Two that don't: nothing.
- **An item dragged onto the VMU** is used (USE). **A weapon dragged onto EQUIPMENT** is taken in hand (EQUIP).
- **Let go anywhere else,** it goes back. The list can't be arranged by hand: the game can't either.
- **A tap on anything else** opens the command box (CV-8).

**CV-7. The game is paused while an item is held or the command box is open,** by its own item screen, which opens as the finger lands. Its picture stays as it was meanwhile: the game's item screen isn't shown. It goes on once the game has closed that screen.

- **The game decides when.** In a scene, at a door, with a line of text up, on its map or paused, when the player is held by an enemy or lost, it doesn't open its item screen, and a touch does nothing. A gun still raised is waited for, a second at most. Until the game has opened its screen the game goes on, its picture is live, and the buttons are the player's.
- With its own item screen opened by the player, a touch on an item does nothing.

**CV-8. The command box** is the game's: USE, CHECK, COMBINE. USE does what the game's does, wherever the player stands (a key at its door). CHECK shows the item on the game's screen, as the game does, and the buttons are the player's until they leave it. COMBINE marks the item red: the next one tapped goes with it. A tap beside the box puts it away.

**CV-9. Health is on the VMU alone,** as on the console: nothing else on the page shows it, and no color changes with it. While its item screen is up the game draws the player's face there.

**CV-10. Where the map has nothing to show** (a few scenes and places), the VMU stands in the middle, the weapon and the lighter below.

**CV-11. Nothing is ever written to the game.** A touch is only its buttons, those of the layout the player chose in its options. So every save is one the game made of something it did itself.

**CV-12. The backdrop is the player's to choose** on This game: **Second screen backdrop**, *Black* (the default) or *Map grid*, the map's own ground and lines behind the whole page.

**CV-13. The look.** Everything is the game's own art, colors and lettering, from the player's disc, at whole-pixel sizes: twice the game's own on the Duo's and the Thor's lower screens. The boxes are put together by the game's own lists of pieces. The map is lines and flat shapes in the game: here they're drawn at the screen's own fineness.

**CV-14. The game's screen stays as it is,** but for its last picture held during a touch (CV-7).

## Exceptions

- **CV-6 (Philosophy 3):** the game has no dragging. It's the same choices as its item screen's, by a finger, in its own words and frames.
- **CV-13 (Philosophy 3, pixels at the game's own size):** the map isn't a picture in the game but shapes, drawn as fine as the screen it's on.
- **VMU size and Controller window** on This game (DC-2, DC-3) are for the VMU before a game is played: on this page it's three of the page's pixels to one of its own (two where the side pack's list needs the room, ten where it's alone).

## How it works

- **When the game would open its item screen** is its own test (`bhCheckSubTask`), read from the same flags: `recv_can_touch`. That it has taken the button is a flag of its own, so a press that wasn't taken leaves nothing behind.
- **The list is sorted as that screen opens** (wide weapons first): what was touched is found again by what it is, not where it was.
- **Each button waits for the screen to be ready for it** and is held until the game has read it. Anything that doesn't move on is given up: at the most four seconds, then the buttons are the player's.
- **The map's files** (`MRY.AFS`): one a floor, a short program that draws flat shapes and asks which rooms were visited. How the floors lie together, the colors, the boxes' pieces and the items' table are read from the game's program on the disc.
- **A state saved during a touch** closes the item screen when it's loaded.

## Known limits

- Its map and pause screens, its files and the item box aren't on the second screen.
- Wesker's and Battle Game's lists have not been played.
- An item used at its own place (the glass eye at the model): the game takes it and leaves its item screen by itself, the same by touch as by hand. The scene that follows has not been seen after a touch.
