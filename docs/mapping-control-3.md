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
