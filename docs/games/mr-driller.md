# Mr. Driller

| | |
|---|---|
| Releases | Dreamcast, USA (`T1402N`, V1.001). Japan's and Europe's are other programs: they keep the VMU alone, as every Dreamcast game (`docs/games/dreamcast.md`) |
| Known by | The product number, then the program itself (`1ST_READ.BIN`, 939,488 bytes, CRC32 `36FF13AA`) |
| Module | `drillModule`, the row at the end of `src/game_drill.c`. What it doesn't have is `dcModule`'s: the core's options, the picture |
| Code | `src/drill.c` (the game's memory read, its art from the disc, the shaft drawn), `src/game_drill.c` (a play session) |
| Tests | `scripts/check-games.sh drill` (`tests/regress/drill.json`, each case naming the rules it checks; the states in `test-data/dreamcast/mr-driller/`); the harness's `drill` commands (`tools/harness_drill.c`) |
| Addresses | `tools/labels/T1402N.txt` |
| Status | Played on the Duo by the owner and called done, Jan 2, 2027 (#318). Rules agreed Dec 31, 2026, after a trial (#236) |

What RetroDS does with this game. Each rule is a promise; change the rule here first, then the code, then the tests. Rule numbers are never reused: a dropped rule stays, marked *retired*. A Dreamcast game's own rules (DC-1 to DC-21: discs, cards, states) hold here too, but for DC-1's screen, and DC-2 and DC-3 while the shaft is up.

*The owner's decisions, Dec 31, 2026: the shaft above you on the upper screen and the game below, as Namco's own Mr. Driller: Drill Spirits has it on the DS; from moving mockups (`ui-mockups/mr-driller-318/`, beside the repository), the game's own frame carried on, as many rows as fit, a switch that is on from the start; and the shaft behind the hinge by RetroDS's own Gap between screens (the DS game goes straight on: "Id rather go with the apps behavior for other apps...tie it to the screen gap. If someone doesnt like it they can change it from automatic to no gap"). Jan 2, 2027, after playing it on the Duo ("Plays great"): no gap is the default here, for this game alone.*

## Rules

**DRILL-1. The shaft above you.** While you dig, in every mode and in the game's own demo, the upper screen shows the rows of the shaft above the game's own picture: the rows the game keeps there and never shows. They fall, wobble, join, blink and pop as they do in the game, at the same moment.

**DRILL-2. One playfield over two screens.** A block is as large above as below, in millimeters, and the columns stand in line. The upper screen is in step with the game's picture: nothing jumps as it crosses from one to the other.

**DRILL-3. Straight on between the screens.** The picture's first line is under the upper screen's last: what falls off the upper screen is on the lower one at once, as in the DS game. Gap between screens (Screens on the pause menu) is a setting of this game's own (`drill_gap_mm`), None until the player says: on Automatic, or at a width, the shaft goes on behind the hinge instead, and what falls takes as long to come out below as it would in one tall picture (4.4 rows at the Duo's 25 mm; any black above the game's picture counts too). Every other game's stays on Automatic.

**DRILL-4. As many rows as fit.** The game keeps 14 and most of a fifteenth above its picture. Higher up there is only the open shaft.

**DRILL-5. The game's own frame goes on** beside the shaft: the panel at the right in the mode's own color with the VMU on it, and the strip of the depth with its lines and numbers.

**DRILL-6. What lies behind the shaft goes on too:** the pipes and the lost things of each level, the picture each level opens with, and the town over the first, with its sky. Survival is in space: black.

**DRILL-7. The game is on the lower screen** from the start, for this game only: its Game screen is a setting of its own (`drill_game_screen`). On the upper screen, if the player puts it there, the lower one shows the VMU in its ring (DRILL-8): a shaft below would be the wrong way round.

**DRILL-8. Outside a run** (the logos, the title, the menus, the records, the results) the second screen is the VMU in the ring of the game's own title: its orange and magenta waves and dotted purple out to the screen's edges, its colored balls drifting by behind, the driller's face and the logo left out. The VMU is at VMU size's (DC-2), and the ring grows with it as far as the screen's height lets it. Controller window off: the VMU alone, on black (DC-3). The shaft is there only on the game's run screen (and its demo's), and comes in from black and goes out to it with the game's picture, never before it. If the title's art can't be read, the controller's window as in every other game.

**DRILL-9. Shaft above** (`drill_shaft`, on This game, on until the player says) switches it off: the VMU in its ring then (DRILL-8), and a run as hard as the console's.

**DRILL-10. Nothing is ever written to the game,** and its own picture stays as it is.

**DRILL-11. The look.** All of it is the game's own art, from the player's disc, put together as the game's own drawing does, at the fineness of the console's picture (640 x 480) and made larger as that is.

## Exceptions

- **DRILL-1 (Philosophy 3):** the original never showed these rows, and seeing them makes the game a good deal easier: about 2.3 seconds of warning at level 1, not 0.7. The owner's yes, Dec 31, 2026: it's what Namco did on two screens. DRILL-9 takes it away.
- **DRILL-5 (Philosophy 3):** the frame is drawn a second time, longer where the screen is taller. The strip keeps the color of its upper end.
- **DRILL-8:** the ring is rounder than the title's (1.12 times as wide as high, there 1.25; on the disc it's a circle): whole, with no logo over its top, the title's own shape looked flatter than it does there (the owner, Jan 2, 2027). The title's backdrop is the game's, the VMU in its ring is ours (the title has the driller's face there). The balls sway as the title's do but not in step with them: they go by the frames since the game was started. The owner's pick, Jan 2, 2027.
- **VMU size and Controller window** on This game (DC-2, DC-3) are for the VMU where there's no shaft: on the panel it's as large as the panel lets it be, about half the real one's size on the Duo.

## How it works

- **The shaft in memory:** 32 rows of 16 places, 80 bytes each, behind a pointer that is checked before it's followed (the walls have to stand where they do). The player is always in row 20; the picture begins in row 14.
- **The game's picture is two frames behind its memory,** or one, by how the game was started or a state loaded, and now and then a frame comes early or late: what's drawn is the remembered moment (none to three frames ago) whose blocks are where the picture has them (`drill_moment`).
- **Whether a run is on** is the game's screen number (`8C098AD4`, 18 hex): its flag for the players in it (`8C19CBFC`) stays set after the demo and after a run left from its pause menu. How dark its picture is: the fade's kind and how far it is (`8C196510`).
- **Which blocks are joined** the game works out for the rows in its picture alone. Here its own rule is applied to all of them (`joined`).
- **Drawn as `8C021F20` and `8C026AC0` do:** the tables (the shapes' places in the art, the wobble, the landing, each level's colors, what lies behind it) are read from the program on the disc.
- **The title's backdrop** is eleven of the archive's pictures (group 2, files 10 to 20), put together at the places the title has them and made once for a screen's size (`drill_title`). The waves repeat each 640 of its pixels without a seam, which fills a wider screen.
- **The disc's archive** (`CDATA.DAT`): tables of tables marked `olnk`, each file packed (a flag byte, a token a bit; a length of 5 bits, a distance of 11).

## Known limits

- About one frame in eighty while things move, the upper screen is a single step (5 to 7 of the picture's lines) off, for that frame: the game's update ran over the end of the frame, and the moment its picture shows was never in its memory between two frames.
- In survival the stars and the satellite don't go on above the picture.
- A block landing above the picture doesn't dip as those in it do: the game counts that for the rows it draws alone.
- The numbers and signs the game lays over its own picture (AIR, 1000 ft) are not on the upper screen.
