# The mapping kit's third control: Symphony of the Night, blind

A test of the kit on a disc's game (`docs/MAPPING.md`, step 6, "A disc":
issue #226), as [the second control](mapping-control-2.md) was of a
cartridge's: ten things RetroDS already reads from Symphony of the Night,
found again with the kit alone, with the code that uses them read with
Ghidra, committed, and only then compared with `src/sotn.c` and the game's
page. The game: Castlevania: Symphony of the Night (USA), `SLUS-00067`.

## The rules

- By a session that hasn't opened `src/sotn.c`, `src/sotn.h`,
  `src/game_sotn.c`, the game's page (`docs/games/symphony-of-the-night.md`),
  its harness and checks (`tools/harness_sotn.c`, `tools/checks_sotn.py`,
  `tests/regress/sotn.json`), the kit's own Symphony of the Night lines
  (`tools/ramkit_selftest.py`), nor the notes on the game outside the
  repository. No web search, no public decompilation or its names, no
  memory map or cheat list. Something remembered from elsewhere without the
  kit's own evidence counts as missed.
- What it had been given: `docs/MAPPING.md` names two of the game's
  addresses in passing (`800973F0`, the player's place in the room, "which
  its map reads"; `800733D8`, where he's drawn). Trying Ghidra for this
  issue's first part, the routine at `800F24F4` was read, which uses the
  first. Both are said where an answer leans on them.
- The questions were chosen from what the README tells a player the second
  screen shows (the castle map from the game's map screen, the rooms
  explored and the percentage, the pause menu moved over, its windows in
  the color the game's System menu sets). Whether `src/sotn.c` answers each
  of them isn't known until it's opened: one it doesn't answer is marked
  "not there", not right.
- The states are the kit's own, played from power-on in the harness.
- The kit doesn't change during the test. If it has to, that is a commit of
  its own, and the answers say which came after it.
- **Sure** only after the test was repeated with what had stayed the same
  changed (another room, another stage, another file); else **likely**, or
  **not found**. A wrong "sure" is the worst result.
- An address of code is the routine's first instruction, or the instruction
  named, with the file of the disc it is in.
- Three different approaches fail: not found, move on.

## The questions (Dec 26, 2026, before any was looked for)

| | |
|---|---|
| 1 | Where the castle map's picture is in video memory, and whether it is kept there while playing or only while the map screen is up |
| 2 | Where the number of rooms explored is kept (the pause menu's "Rooms"), and which code counts one more |
| 3 | How the percentage is worked out: from what, by which code |
| 4 | Where the rooms seen are kept: the address, how a room is stored, and which code marks one |
| 5 | Where Alucard is on the map (the cell the map screen marks): where it is kept or how it is worked out, by which code |
| 6 | How to tell the pause menu is open, and the map screen: the addresses, their values, and which code sets them |
| 7 | Where the color of the menu's windows is kept (the System menu's setting), and which code turns it into the windows' colors |
| 8 | Which stage the player is in, and which castle (the first or the inverted one): the addresses and what their values mean |
| 9 | How to tell a game is being played at all (the title, the file select, the prologue as Richter, Alucard in the castle), so that there is a map to show: the addresses and their values |
| 10 | Which code draws the map's picture into video memory: a room as it is first entered, and the whole map |

## The answers (Dec 26, 2026, committed before `src/sotn.c` was opened)

From states the kit made itself: power-on, a new game, the prologue won as
Richter (random whip strokes for about half an hour of the game's time:
Maria's help means he can't lose), Alucard fifteen rooms into the castle's
entrance. Ghidra's views: `castle` (memory in the first hall) and `select`
(the file select). Every address of code is in `DRA.BIN` unless said.

One commit to the kit came during the test, before any answer: reading the
castle's memory in, the kit stopped at Ghidra's word ERROR though Ghidra
had gone on and finished ("The kit no longer takes Ghidra's notes on data
tried as code for a failure").

"What found it": **snapshots** is step 3's searches, **Ghidra** is `uses`,
`code` and `callers`, a **write** is `prove`. The minutes are the
commands', from the files' own times, not the reading between them.

| | Answer | How sure | What found it, and how long |
|---|---|---|---|
| 1 | In video memory at x 832 to 895, y 256 to 511 (16-bit places): 256 x 256 pixels of 4 bits, a room 4 x 4 with its walls shared (5 x 5 drawn), palette at (0, 252): color 1 a room, E a wall. A room at cell (x, y) is at pixel (4x, 4y). Kept there all the time: a room is added the frame it's entered, during play, and the map screen only shows the picture | **Sure** | Ghidra gave the place (the drawing routine's rectangle, question 10); snapshots the palette (the map screen's two colors looked for in video memory). 3 minutes |
| 2 | `8003C760`, 4 bytes. Counted at `800F20EC` in the routine at `800F2014`, which the play loop (`800F298C`) calls every frame of play, from `800F303C` | **Sure** | Snapshots alone found the address (one `track` over seven, 3 then 4) and a write proved it: under a minute. Ghidra found the code in one `uses` and one `code`: 2 minutes with reading the castle in |
| 3 | Rooms x 100 / 942, whole, rounded down, at `800E9E5C` in the routine at `800E9C14`, which makes a save's record (the percentage goes into its text). The file select works its own out in tenths, rooms x 1000 / 942, from the record's count: `ST/SEL/SEL.BIN`, `801AE1F8` and `801AE8B8`. So 942 rooms are 100% | **Likely**: read, never seen on a screen (no save was made) | Ghidra alone: `code` at each reader of the count. The divisor isn't in the program as a number (the compiler multiplies instead): Ghidra's C shows it. 3 minutes with the second view |
| 4 | A table at `8006BB74`: 16 bytes a row of 64 cells, 64 rows, two bits a cell, the first castle's 1,024 bytes then the inverted one's (+`400`). The byte is (x / 4) + 16y; the cell's low bit, `1 << ((3 - x mod 4) * 2)`, is "been there" and is what's counted; its high bit is "shown but not been there" (the routine at `800F2288` sets those from lists at `800A2D44`: a bought map, by its look). Marked at `800F20B0` in the routine at `800F2014` | **Sure** for the table and the low bit; **likely** for the high bit and the inverted half (read only) | Ghidra (the same `code` as question 2), then snapshots and writes: the bits set are the rooms counted at 3, 4, 8 and 10 rooms; a bit set beforehand and the room isn't counted or drawn, in two rooms. 2 minutes |
| 5 | Worked out, not kept: cell x = (`800973F0` >> 8) + `800730B0`, cell y = (`800973F4` >> 8) + `800730B4`. The first of each is Alucard's place in the room in pixels (so >> 8 is which screen of the room), the second the room's left and top on the map. The same sum is in the routine that marks a room (`800F2014`), the one that draws the map screen's blinking marker (`800F2658`: at 4x - 14, 4y - 13 on the screen) and the one read in Part 1 (`800F24F4`) | **Sure** in the first castle; the inverted one's (the marker at 4x - 15, 4y - 30, the picture turned: 63 - x, 63 - y) **likely**, read only | Ghidra found it (`800973F0` was given by `docs/MAPPING.md`; the rest is `code`); writes proved the room's place: the marker moved 4 cells right and 4 up, and again in another room. 2 minutes |
| 6 | The pause menu: `800973EC` is 1 while the menu's screen is up (set at `800FBEA0`, cleared at `800FC280`, both in the menu's routine at `800FBC24`). The play loop's step, `8003C9A4`: 1 play, 2 the pause menu, `14` the map screen, `70` a plain pause (the prologue's); the menu's own step is `800978F8`. `800974A4` is 1 on the map screen (set where the step becomes `14`, cleared at `800F3BBC`), and by the reading in the plain pause too | The menu's flag **sure** (written both ways: the screen changes to the menu's and back; in two rooms). The step **likely** (written `14`: play stops and the marker is drawn, without the dimming). `800974A4` **likely**: it follows, written nothing moves; the plain pause's part read only, and the one snapshot of that pause had it 0 | Snapshots found the three addresses (two `diff`s), Ghidra the code and the step's values. 4 minutes |
| 7 | `8003CAC0`, `8003CAC4`, `8003CAC8`: red, green, blue, 4 bytes each, the numbers the System menu shows (0, 0, 8 at first: set at `800E4B7C`). The menu's drawing routine at `800F8F28` (reads at `800F91CC` on) makes the top of a window number x 8 - 32, not under 0, and the bottom number x 8 + 32, not over 255 | **Sure** | Snapshots alone found them (seven snapshots while changing the numbers, one `track` each) and two writes proved them (a red window, then green from another room): 1 minute. Ghidra added the arithmetic: 1 more |
| 8 | `800974A0`: the stage's number. `1F` the prologue, `41` the entrance as first entered, `45` the title and the file select. A table at `800A3C58`, `2C` bytes a stage, has each stage's three names (its pictures, its program, its sound): `00` to `1E` the first castle's stages and bosses (`07` is the entrance later, `NP3`), `20` to `3E` the inverted castle's (every name with an R), `46` to `4A` `TE1` to `TE5`. So bit `20` is the inverted castle, which is what the map's code tests | The stage **sure** (three stages, and each time the file `disc` finds in memory is the one the table names). The castle's bit **likely**: read in four routines and in the names, never seen | Ghidra first (the map's code tests it), then snapshots (`find` for the names, then for their addresses) for the table. 2 minutes |
| 9 | `8003C734`: 2 while a game is played (the prologue, the castle, its menu and map screen); 1 the title, 8 the file select and the name entry, 5 the text before the prologue, 7 the text after it. Set by the routine at `800E4124` (nine callers). For a map to show: this is 2, and the stage isn't `1F`: in the prologue the game marks no room (`800F2028`) and takes no SELECT (`800F3AA8`) | **Likely**: the same in fifteen snapshots, but written, the game carried on as it was | Snapshots (one `diff`: nine against six), Ghidra for who sets it and the prologue's test. 2 minutes. I had tried this address first from memory of the game's name for it; the search stands without that |
| 10 | A room: the routine at `800F1B08` (x, y, how), called from `800F20F0` as the room is marked. It reads the 5 x 5 pixels already there, takes the room's from the whole castle's picture in memory at `801E0000` (the disc's `F_MAP.BIN`, 32,768 bytes, loaded there by the boot program at `800110E0`), 4 rows of `80` bytes a cell, and writes them back at (832 + x, 256 + 4y). The whole map: the routine at `800F2120` clears the picture and draws every cell whose bits are set in the table (the "shown" ones in other colors); called from `800E4BC0` and `800F2258` | A room **sure**: with the call taken out the room is counted and marked but not drawn, and missing on the map screen, in two rooms. `F_MAP.BIN` **sure** (the same byte for byte). The whole map **likely** (read, not seen run) | Ghidra (`callers` and `code` from question 2's routine), then a write to the code itself. 3 minutes |

About 20 minutes of commands for the ten, after 4 to reach the castle.

### What was tried and failed

- **Writing the rooms-seen table and opening the map:** nothing changed.
  The map screen shows the picture, not the table (question 1's answer).
- **Writing `8003C734` to 1 during play** didn't bring the title: the game
  carried on. So question 9 stays likely.
- **Writing `800974A4`** either way did nothing.
- **Taking an instruction out with the harness's `poke ADDR 4 00000000`**
  changed one byte of it, not four, and said nothing: `poke` writes 1 or 2
  bytes. Three tests had to be thrown away and done again with the
  instruction written as two halves. (`prove` writes all four.)
- **`disc GAME FILE.ram` didn't list `F_MAP.BIN`,** though all of it is in
  memory: the search skips a file whose bytes are too much alike, and a
  picture of 16 colors is.
- **`find --u16 942`** didn't find the percentage: the number isn't in the
  program.
- **Getting past the entrance** by holding right, striking and jumping
  stopped at a post in the fifteenth room. No second stage of the castle
  was reached, and the inverted castle is far beyond: every answer about
  it is read only.
- **A hunt for "is it Richter"** among the game's values found no single
  one (thousands differ between the prologue and the castle): the stage is
  what the game itself tests.

## The marking (Dec 26, 2026, after `src/sotn.c`, `src/sotn.h` and the game's page were opened)

The key is the page's table "How it's found" and `src/sotn.c`'s addresses.
It has no routines: every address of code above is unmarked, proven or
not by the kit's own tests only.

| | Against the key | |
|---|---|---|
| 1 | The picture's place, size and bits, and the palette's place: the same. **Missed:** the app finds the palette as the game does, by its number (`1C0`) in the game's table of palettes at `8003C104`; I gave the place it has (the same in every snapshot, (0, 252)) and not that it's looked up | Right, one thing missed |
| 2 | `8003C760`: the same | Right |
| 3 | Both sums the same: x 100 / 942 the game's, x 1000 / 942 in tenths the file screen's, which is the one the app shows | Right; marked only likely |
| 4 | `8006BB74`, 2 bits a square, 64 x 64, +`400` the inverted castle's: the same. The key doesn't say which bit is which | Right |
| 5 | The four addresses and the sum: the same. The cursor's place (4x - 14, 4y - 13; 1 and 17 less in the inverted castle): the same as the app's own | Right |
| 6 | The engine's step `8003C9A4` (1 playing, 2 the menu, 20 Select's map) and the menu's step `800978F8`: the same. **Missed:** the menu step's values (`10` its top page, `40` Equip, 3 to 15 closing), and "pausing allowed", `8003C8B8`, which I had seen the play loop test and didn't put in the answer. `800973EC`, `800974A4` and step `70` aren't in the key | Right on what the app reads, two things missed |
| 7 | `8003CAC0`, three 32-bit values, less 32 at the top to plus 32 at the bottom: the same. **Missed:** the gradient is upside down in the inverted castle (the routine tests the stage just after the lines I read, and I didn't read on); and the range, 0 to 31 | Right, one thing missed |
| 8 | `800974A0`, bit `20` the inverted castle: the same. The table of stages isn't in the key | Right; the castle's bit marked only likely |
| 9 | `8003C734`: 1 the title, 2 playing, 8 the file screens: the same. **Different:** for "is there a map" the app asks for state 2 and rooms explored above 0; I gave state 2 and the stage not `1F`. Both leave the prologue out; the app's also leaves out the moment before Alucard's first room | Right; marked only likely; the app's test missed |
| 10 | The castle's plan at `801E0000`, 256 x 256 at 4 bits: the same. The drawing code isn't in the key | Right, as far as it goes |

**Ten of ten right where the key speaks, none wrong, no wrong "sure".** Four
things missed (the palette by its number, the menu step's values and
pausing allowed, the upside-down gradient, the app's own test for a map),
none of them the kit's fault: each was one more `code` or one more
snapshot away. Four answers were held at "likely" that were right
(3, part of 6, part of 8, 9): each for want of a second stage, a save, or a
write the game followed.

Beyond the key, by the kit's own tests only: the instructions that count a
room and draw it (taken out, in two rooms), the two bits of a square, the
table of stages with every stage's files, where the percentage is worked
out, the menu's flag.

### What was the kit's fault, and fixed after the answers

- **`disc GAME FILE.ram` missed `F_MAP.BIN`:** it now looks for a file by
  its most varied stretches, not by fixed ones that must be varied enough.
- **The harness's `poke` took any size but 2 for 1:** it writes 4 now, and
  stops the script at any other.
- **Its output cut short (`| head`) ended in a Python error.**
- `docs/MAPPING.md` gets taking an instruction out, which answered "which
  code" where there is no write watch yet.

### What a disc game should start with (from the times above)

- **A number or a setting the player can see** (rooms, the window's
  color, the menu open or not, playing or not): snapshots alone, a minute
  each, proven by a write in seconds. Ghidra added nothing to finding
  them.
- **How something is stored or worked out** (the table of rooms and its
  bits, Alucard's square, the percentage, the stages): Ghidra, from an
  address the snapshots had already given. One `uses` and one `code` on
  the rooms' count gave questions 4, 5, 8's bit and 10's routine at once.
- **A picture in video memory:** Ghidra for its place (the rectangle is in
  the drawing routine), snapshots for its palette.
- **Which code does it:** Ghidra to name the instruction, then that
  instruction taken out to prove it.

So: reach the game's play, find one number on the screen with snapshots,
and read the code around it before searching for anything else.
