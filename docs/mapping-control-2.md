# The mapping kit's second control: Donkey Kong Country's code

A test of the kit's second part (`docs/MAPPING.md`, "Which code", issue
#213), as [the first control](mapping-control.md) was of its first: which
code uses what the first one found, and what the values mean, answered with
the kit alone, committed, and only then compared with the game's
disassembly. The game: Donkey Kong Country (USA) 1.0, CRC32 `C946DCA0`.

## The rules

- By a session that hasn't read the disassembly, nor the first control's
  marking, nor #46's pull request and commits after its answers, nor any
  other notes on the game (#224's, its mockups, its page). No web search,
  memory map or cheat list. Something remembered from elsewhere without the
  kit's own evidence counts as missed.
- The kit doesn't change during the test. If it has to, that is a commit of
  its own, and the answers say which came after it.
- It may start from `docs/MAPPING.md` and `tools/labels/`. What a label says
  already doesn't count as an answer.
- **Sure** only after the test was repeated with what had stayed the same
  changed (another level, the other Kong, another file); else **likely**, or
  **not found**. A wrong "sure" is the worst result.
- An address of code is the routine's first instruction, or the instruction
  named. A table is its address, the size of an entry and what indexes it.
- Three different approaches fail: not found, move on.

## The questions (Dec 23, 2026, before any was looked for)

| | |
|---|---|
| **Levels** | |
| 1 | Which code turns the spot stood on into the level loaded, and where the ROM says what each level is made of (the table indexed by the level's number) |
| 2 | Where the ROM says where the Kongs begin in a level |
| 3 | Which code marks the level as begun again from its Star Barrel, and how it knows which barrel |
| 4 | Which code marks a level beaten |
| 5 | Which code sets a bonus room's bit, and where the ROM says which bit is which room, for every level |
| 6 | How the game knows it's in a bonus room (the first control's wrong answer) |
| **The Kongs** | |
| 7 | Where the Kong's state (standing, jumping, rolling...) is kept, and the table of the routines for each |
| 8 | What each value of that state means, for as many as are seen |
| 9 | Which code is run when a Kong is hit, and how it decides between losing him and losing a life |
| 10 | Which code takes a life, and which decides the game is over |
| **What's collected** | |
| 11 | Which code sets a KONG letter, and when they are cleared |
| 12 | Which code adds a banana, and where a hundred becomes a life |
| 13 | Which code counts an animal token, and where the third starts the bonus |
| 14 | How long the counters stay on the screen, and what says so |
| **Things in a level** | |
| 15 | How a thing's kind chooses its code: the table indexed by `object_kind` |
| 16 | Where a thing's picture is kept, and which code sends it to video memory |
| 17 | Where the hits left are kept for the bosses the first control didn't find: Boss Dumb Drum, Queen B., King K. Rool |
| **The save file** | |
| 18 | Which code writes a file, and when it's called |
| 19 | Which code checks a file, and what it does with a bad one |
| 20 | How the percentage is worked out |
| 21 | What the bytes of a file that the first control left unexplained are |
| **The maps** | |
| 22 | Where the ROM says which map a spot is on, and where on it |
| 23 | Where the ROM says which spots lead to which, and which code opens a way when a level is beaten |
| 24 | Where the levels' names are, how a letter is stored, and which code picks one |
| 25 | Where a map's picture is in the ROM, and which code unpacks it |

Where the disassembly has no name for something, it is counted apart: proven,
not checked.
