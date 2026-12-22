# The mapping kit's control: Donkey Kong Country

A test of the kit (`docs/MAPPING.md`, issue #46), not a game RetroDS has
taken on: find and prove what a second screen would need with the kit
alone, commit the answers, and only then open the game's disassembly to
mark them. The game: Donkey Kong Country (USA) 1.0, CRC32 `C946DCA0`.

## The rules

- No disassembly, memory map, cheat list or web search until the answers
  are committed. An address remembered from elsewhere without the kit's own
  evidence counts as missed.
- The kit doesn't change during the test. If it has to, that is a commit of
  its own, and the answers say which targets came after it.
- Every answer is marked **sure**, **likely** or **not found** before the
  commit. "The game doesn't keep this" is an answer, if it's shown why. A
  wrong "sure" is the worst result.
- For each: how many addresses the search left, how it was proven, how long
  it took.
- A level or map address may be written, once proven, to reach places deep
  in the game; the answers say which relied on that.
- 1 to 10 first. Three different approaches fail: not found, move on.
- What the disassembly doesn't name is counted apart: proven, not checked.

## The targets (the owner's and the session's list, Dec 22, 2026)

41 targets, each part scored alone, and two extras.

| | In a player's words |
|---|---|
| 1 | Lives |
| 2 | Bananas |
| 3 | KONG letters collected in this level |
| 4a to 4d | Animal tokens collected: Rambi, Enguarde, Expresso, Winky |
| 5 | Which Kong is in front |
| 6 | Whether the second Kong is with you |
| 7 | Which animal you're riding, if any |
| 8a, 8b | Where the Kong is in the level: across, down |
| 9 | Whether you're holding a barrel |
| 10 | Which level you're in |
| 11a, 11b | Whether you're in a bonus room; which one |
| 12 | Whether you've passed the halfway Star Barrel |
| 13 | Whether the game is paused |
| 14a, 14b | Where the camera is: across, down |
| 15 | Hits left on a boss |
| 16 | Which world's map you're on |
| 17 | Which level you're standing on |
| 18 | Which levels are beaten |
| 19a, 19b | For each level, whether all its bonus rooms are found; which ones, if the game keeps that |
| 20a to 20c | Which worlds have Candy's, Funky's and Cranky's places open |
| 21 | What kind of screen is up (title, file select, map, level, bonus, game over) |
| 22 | Which of the three files is in use |
| 23 | The completion percentage |
| 24 | Play time, if the game keeps it |
| 25a, 25b | One or two players; whose turn it is |
| 26 | What each save file stores |
| 27a, 27b | How big the level is (how far the camera can go): across, down |
| 28a to 28c | The game's own art in video memory with the right colors: the KONG letters, a banana, the world map |

Extra: 26x, how the game checks that a file is valid (#213's);
29, what's near the Kong (enemies, barrels, items) and where.
