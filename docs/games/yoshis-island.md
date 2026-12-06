# Super Mario World 2: Yoshi's Island

| | |
|---|---|
| Releases | USA 1.0 (this page). Other releases are other ROMs with other addresses: not handled |
| Dumps | `D138F224` "Super Mario World 2 - Yoshi's Island (USA)" (2 MB, Super FX 2, 32 KB battery RAM; the ROM brunovalads/yoshisisland-disassembly assembles to) |
| Code | `src/yi.c` (the game's memory and save read, the art sheet made on a hidden copy, the pages drawn), `src/game_yi.c` (the second screen in a play session, the best-run record). `tools/yi_save.py` makes test saves |
| Tests | `scripts/check-games.sh --yi ROM`; the harness's `yi` commands; test files in `test-data/yoshis-island/` |
| Status | Rules written and the first pages built and checked on the host, Dec 6, 2026 (the owner away, judgement calls marked *call*): the overworld page, the level page, the background row; APK built (version code 176), not yet on the Duo |

What RetroDS does with this game. Each rule is a promise; change the rule here first, then the code, then the tests. Rule numbers are never reused: a dropped rule stays, marked *retired*.

Sources, for reference only, no code copied: brunovalads/yoshisisland-disassembly (Raidenthequick and TheGreekBrit; its names are used below) and its wiki's SRAM and WRAM maps.

*The owner's decisions, Dec 6, 2026, from rendered mockups (`ui-mockups/yi-*`): the game's world panel with its tabs, the level page as the game's pause screen, the overworld page with a card for a level, the pause items and lives, the Extra and Bonus progress, a chalkboard background. The game scores each run on its own (100 needs 30 stars, all 20 red coins and all 5 flowers in one run), so the card shows the run that set the high score, not the best of each.*

## Rules

**YI-1. The second screen follows the game by itself.** On the world map, the overworld page (YI-2). In a level, the level page (YI-6). Everywhere else (the title, the file menu, the intro and the cutscenes, the bonus games, the credits) the game's logo, and at a level's end too: the score screen after the goal (mode `$10`, after a boss `$31`) is the game's own count, its numbers moving, so the second screen shows the logo while it runs rather than the same numbers again. *(The owner, Dec 6, 2026.)*

**YI-2. The overworld page.** The world panel (YI-3) along the bottom, next to the game screen, as big as fits across in about half the height (6 times on the Duo's top screen); above it, all at one scale, as big as fits in what's left (4 times on the Duo): a column with the level's slot picture (YI-4), the Extra and Bonus progress and the lives (YI-5); the card's rows (YI-4); and the pause items (YI-5), as many across as leave them biggest (7 across, 4 rows on the Duo). Whole-pixel scaling, square pixels, over the background the player chose (YI-9). *(The owner, Dec 6, 2026, on the Duo: the rest was too small; the panel at the bottom; the progress and lives bigger, the items in more rows.)*

**YI-3. The world panel.** The game's own panel from its world map, as the game draws it: the six tabs, the eight levels with their numbers (the castles in their frames), the Extra and the Bonus (`?` until the game opens them), and the SCORE button. The game's controller button (`#1`) and the white box round the two are left out: SCORE stands alone in its place. Each piece shows what the battery save says: a level beaten shows its picture, a level open and not beaten its picture as the game shows the level it's on, a level not open the empty square. *(Call: the map's own "level it's on" grey is used for every open level not yet beaten; to check with the owner.)*

- **A tab shows that world** (only the worlds the game has opened; their tabs as the game draws them).
- **START** (beside SCORE, on the same kind of plate as back, in the message's chalk letters: s from "falls", t from "the", a from "falls", r from "Mario") is there while the game waits on its map with its cursor on an open level of the world shown; a tap presses the game's own A for a moment, so the game enters that level (YI-15). A button press, not a write.
- **SCORE turns the levels into their score boards**, as the game's own SCORE button does: each level's best score on its green board in the game's chalk digits (100 in its bold), a dash for a level with none. On the scores, SCORE becomes **back**: the word from the game's own tutorial message ("count back up to 10") on a plate in the score boards' frame and green. *(Exception: the game has no back button; the owner, Dec 6, 2026.)*
- **A level shows its card** (YI-4) and, on the world the game shows, moves the game's cursor there (YI-15), so A on the game enters it. Without a tap, the card is the level the game's cursor is on.
- **The game's hand** points where the game's cursor is (`$7E1112`), as the game draws it: the game screen's own panel is covered (YI-14), so this is where the cursor is seen. The hand is the game's sprite, taken in the glyph run as what the cursor on 1-1 adds against the cursor on 1-8.

Look only: nothing on the panel changes the game. When the player goes into a level and comes back, the panel shows the world the game is on again.

**YI-4. A level's card.** The level's number as the panel labels it, then the run that set its high score as the game's pause screen draws its three rows: STARS (out of 30), COINS (the red coins, out of 20), FLOWERS (out of 5), each with its points; a row the run got all of in the game's yellow, the others white, as the pause screen colours them; a line, and HIGH SCORE, the save's own score for the level, as the pause screen writes it. The three rows are RetroDS's own record (YI-10) and show only while they add up to the save's high score; otherwise the card is the number and HIGH SCORE alone. A level with no score: the number alone. *(Call: the level's name, as the game writes it when the level starts, comes later: the game draws it with the Super FX chip in a proportional font that RetroDS doesn't read yet.)*

**YI-5. Progress, lives and items.** On the overworld page, from the battery save of the file being played:

- **Extra and Bonus**: the game's 100 score board and how many of the world's eight levels have 100, in the pause screen's digits (`4/8`). The game opens the world's Extra and Bonus at 8/8.
- **Lives**: the pause bar's own Yoshi and his count, on the bar's own strip.
- **The pause items**: all 27 the game keeps (YI-2 sets how many to a row), in the pause bar's own item boxes, in the game's order; empty boxes for the rest. Look only: an item is used from the game's own pause screen.

**YI-6. The level page.** In a level: the world panel's scores (YI-3, its SCORE place empty) at the top, half the size of the rest, then the game's pause screen without its PAUSE title, kept up to date as the player plays, as big as fits: STARS, COINS, FLOWERS with their points (yellow when all are taken), the line, TOTAL POINTS (what the run scores if it ends now), HIGH SCORE (the level's best in the save, or this run once it's more, as the game's pause screen shows it). Along the bottom, the pause bar's pieces without its pink and white strip, spread across the chalkboard: Yoshi and the lives, the coin and the coins (in the pause screen's white digits: the bar's small black ones are for its white strip), the star and the countdown in the bar's own big digits, and the item boxes. The boxes are the game's bar as it is: while paused its three on show, the chosen one in the game's ring, its arrows where there are more (the game's `$0CF4` to `$0CF8`), so items are still chosen and used with the game's own buttons (YI-12); otherwise the first three. Read from the game's memory each frame. *(The owner, Dec 6, 2026, on the Duo: bigger, the strip's pink border gone.)*

**YI-7. Art.** Every piece is the game's own drawing: the game is run on RetroDS's hidden core copy, from its first frame, through a fixed set of presses with a battery save RetroDS makes for it (every world open), and each piece is taken from its picture: the world panels and their score boards, the pause screen's rows, digits and colours, the item boxes, the pause bar, the message box's frame and chalk. The same ROM gives the same pictures every time (the emulation is exact), and RetroDS checks each piece is where it expects it before using it. The sheet is made once per ROM, in the background (the logo shows meanwhile), and kept beside the game's logo. The player's panels are drawn from a state of the game being played, taken on its map just before a frame (as the bug report's snapshots are: the game left exactly where it would have been) and loaded on the hidden copy, so it starts on the map with no boot; the world the player's in first, each world shown as soon as it's drawn; a redraw goes on as soon as the game is back on its map (`$0118` = `$22`), not after a fixed wait. If the state doesn't land on the map, the hidden copy boots from power on with a copy of the battery save instead. Host: the player's world in about 1.4 s, all six in about 7 s (booting: 17 s). Numbers are put together from the game's own digit cells, on the same 8-pixel grid the game puts them on. *(Call, Dec 6, 2026: decoding the map panel from the ROM means rebuilding a long chain of the game's graphics uploads and its Super FX drawing; the game's own pictures are exactly right and far quicker to build. Some of the run writes to the hidden copy's memory (the world shown, the scores to draw, the pause screen's numbers), never to the game being played. To check with the owner.)*

**YI-8. Written to the game: one byte.** RetroDS writes nothing to the game being played but the map's cursor on a tap (YI-15), and never its battery save: the 32 KB `.srm` stays byte for byte a real cartridge's (Philosophy 5). The hidden copy is written to as YI-7 says.

**YI-9. Background.** A setting on the pause menu's This game page: **Chalkboard** (the default: the tutorial message box's chalk green, its wooden frame, the game's own 8-pixel pieces, round the screen's edge) or **Black**. On the chalkboard the black round each piece is left out and the piece's own outline kept, as the game draws them on its map.

**YI-10. The best-run record.** When a run ends at the goal and the game saves a new high score for the level, RetroDS keeps that run's stars, red coins and flowers, in a small file beside the battery save, for each of the game's three files (and in save states). It is never written into the save. A record whose points don't add up to the save's score for its level isn't shown (a run on a real cartridge, another save, a file erased). *(The owner, Dec 6, 2026.)*

**YI-12. The game screen while paused.** While the game's pause screen is up (`$0B0F` from `$0B`, black, to `$13`, up, and back), the game screen shows only its PAUSE title, as the game draws it now (its letters move), in the middle of the screen, on black; the rest of the pause screen is on the second screen (YI-6). A frontend draw over the game's picture; the game itself is untouched. *(Exception, Philosophy 1: the owner, Dec 6, 2026.)*

**YI-14. The game screen's map without its panel.** On the world map while the game is waiting for the player (`$0118` = `$22`), the game's panel is covered on the game screen: the second screen has it (YI-3). In its place the map's own frame: black, the paper scroll's rolled sides (the game's to x 15 and from x 241, beside the panel's own edges; under it, their own rows from below, x 16 to 24 and 232 to 240, from where the roll beside has begun), the paper between them in the scroll's lightest colour from where both rolls have begun, down to the panel's bottom edge (row 105) taken too, and YOSHI'S ISLAND on it, the logo (YI-13) without its top line, at the game's own pixel size, in the middle. The map, Yoshi and the levels under it are the game's. While the game animates its panel (a level opening, `$24`; a new score, `$26`; the flip, `$28`) the game's own panel shows. Drawn over the game's picture, made from it once the map is up; the game itself is untouched. *(Exception, Philosophy 1: the owner, Dec 6, 2026: SUPER MARIO WORLD 2 left out, the paper behind the logo.)*

**YI-15. A tap moves the game's cursor.** On the overworld page, a tap on an open level of the world the game shows writes the game's map cursor (`$7E1112`, the level's slot, and `$7E1113` 0), through RetroDS's checked and logged writes, between frames, so A on the game enters that level. Nothing else is written. *(Exception, Philosophy 5: the owner, Dec 6, 2026, "one byte flip", as Super Metroid's and A Link to the Past's items.)*

**YI-16. The Scale setting.** *Retired, Dec 6, 2026: with the game shown 4:3 the pages' pieces were widened 8:7 like the game's pixels; on the Duo the owner found the panel stretched. The second screen's art is square-pixelled whatever the game screen's Scale.*

**YI-13. The logo.** At the title, the file menu and the other screens with no page, the game's logo from its title: SUPER MARIO WORLD 2 YOSHI'S ISLAND. The title's sky is day from an empty battery RAM, night from a file last played in World 6 (and day with six stars once every level is at 100); the logo is the same on both, the sky and clouds behind it aren't, so the logo is what a day picture and a night picture of the same frame share (two runs on free core copies: from power on, Start past "Nintendo presents", frame 604). The bits of cloud in front of the letters' feet come back with it. Pieces under 20 pixels on their own (where the skies happen to match) are left out, and the copyright line under it. *(The owner, Dec 6, 2026, on the Duo: the cut-out from one picture lost the letters' feet.)*

**YI-11. The core.** The game keeps its save in the Super FX chip's 32 KB battery RAM. RetroDS's bsnes patch gives that RAM to RetroDS as the game's save (it gave a Super FX or SA-1 game none before, so their progress was lost). *(Commit b4bd2e5, Dec 6, 2026.)*

## Measured

- Host: 1-1, 3.24 ms a frame (308 fps), about 1.2 times Super Metroid's heaviest; two copies at once 3.87 ms a frame pair. Device: not yet.
- The world map redraws its panel for another world when the world (`$7E0218`, world x 2) is written and the game mode (`$7E0118`) set to `$20` (prepare overworld): about 300 frames.
- `$7E0222`: each world's 12 level states (`$00` not open, `$01` beaten, `$80` the level the game is on); `$7E02B8`: the scores the SCORE view shows.
- The pause screen's text is on an 8-pixel grid, 16 pixels tall; a missing tens digit is a leader dot in a count, a space in the points; a row with all of its whole is the same picture every time (yellow).
- The file menu starts on the file played last (`$707E7C` in the battery RAM): the hidden copy's save is told the file wanted.
- The map's cursor: `$7E1112`, 0 to 5 the top row, 6 the bottom's first, 10 SCORE; written, the hand moves there. The game flashes its 100 boards red and green on the SCORE view.
- A message box opens with its number in `$704070` and `$7E0D0F` set to 1 (`$25`: "If baby Mario falls off Yoshi's back...").
- Host, with the game running beside it: the glyph sheet 11 to 13 s, the panels 16 to 18 s.

## Not done

- Level names (YI-4).
- Using an item from the second screen (by the game's own pause presses).
- Other releases.
