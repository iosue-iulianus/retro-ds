# The mapping kit's fourth control: Silent Hill, blind

A test of `who` on the PlayStation (`docs/MAPPING.md`, step 6, issue #226):
five things a second screen for Silent Hill would read, found with the kit
alone together with the code that writes them, committed, and only then
compared with the public decompilation. The game: Silent Hill (USA),
`SLUS-00707`. RetroDS reads nothing from it, so there is no answer of our own.

## The rules

- No web search, no decompilation or its names, no memory map or cheat list
  before the answers are committed. Something remembered from elsewhere
  without the kit's own evidence counts as not found.
- The states are the kit's own, played from power-on in the harness, no
  memory card.
- The kit doesn't change during the test. If it has to, that is a commit of
  its own, and the answers say so.
- An answer is the address, the instruction that writes it and when, and
  **which part of the game's code that instruction is in**: the disc's code
  comes in parts loaded over each other, so an address alone isn't an answer.
- **Sure** only after the test was repeated with what had stayed the same
  changed, and a write (`prove`) was followed by the game; else **likely**,
  or **not found**.
- Three different approaches fail: not found, move on.

## The questions (Jan 2, 2027, before any was looked for)

| | |
|---|---|
| 1 | Harry's position: where it is kept, and who writes it as he walks |
| 2 | His health: where, and who writes it when he is hurt and when he uses an item |
| 3 | The equipped weapon: where, and who writes it when it's changed in the inventory |
| 4 | The current map (the area the game has loaded): where, and who writes it when he goes from one to another |
| 5 | An item's count: where, and who writes it when one is picked up and used |
