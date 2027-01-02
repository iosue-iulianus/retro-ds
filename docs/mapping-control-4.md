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

## The answers (Jan 2, 2027, committed before any decompilation was opened)

Played from power-on: the street, the alley, the scene at its end, the café,
the first creature, and out into the town. One commit to the kit came during
the test, after question 1 to 5's addresses were found and before the parts
were named: 33 maps share a routine, and `who` named the wrong one
("of files that share a routine, the one that was loaded").

**The parts.** The disc has four files: the boot program `SLUS_007.07`, two
words of settings, and `SILENT.` and `HILL.`, which hold 2,074 files. Their
list is in the boot program at `8001B11C`: 12 bytes each, the first sector (19
bits), the size in 256 bytes (13 bits), a folder (4 bits) and a name of eight
letters, six bits each. It was found from one address: a map's routine, which
`who` found in `SILENT.`, begins on a sector whose number is in that list.

| Part | In memory | On the disc |
|---|---|---|
| `SLUS_007.07` | `80010000` | as it is |
| `BODYPROG`, the game | `80024B60` to `800C9660` | `SILENT.`, sector 207, scrambled: every word is changed by a running number, by the loop at `80010AD0` of the boot program (asked who wrote the code itself, `who` named it). That is why `who` says "in none of the disc's files" of it |
| a map's own code | `800C9578` on | `SILENT.`, as it is: `MAP0_S00` the street and the alley, `MAP0_S01` the café, `MAP2_S00` the town after it |

Each compared with memory: 95 to 97% the same (the rest is what the game
changes).

| | Where | Who writes it | How sure |
|---|---|---|---|
| 1. Position | `800BA024`, `800BA028`, `800BA02C`: x, height, z, 4 bytes each, 4,096 to a meter by the look of it; the way he faces at `800BA032`, 2 bytes, 4,096 to a turn. It is in his own record, which begins at `800BA00C` | Walking: `8007C540` (x) and `8007C568` (z), every second frame, called from `800718F0`, in **`BODYPROG`**. In a scene the map's own code does instead: `800D10BC` and `800D10E4` in **`MAP2_S00`**, `800D1F44` in `MAP0_S00`, called from `80071910`. Put at a new area's start: `80037230`, then `8003728C`, in `BODYPROG` | **Sure**: street, café and town; written, he stands elsewhere |
| 2. Health | `800BA0BC`, 4 bytes: 409,600 is full (100 x 4,096), -1 dead. In the same record | Hurt: `8007CF04` (the creatures in the alley) and `8007CF74` (the flying one in the café), then `8007CF8C` makes what's under 0 -1; all one routine, called from `80071808`. A health drink: `800533D8` adds 40 x 4,096, `80053444` keeps it to the most there is. Full again: `8003A22C` at a new game, `80073A70` after he died. All in **`BODYPROG`** | **Sure**: two creatures, a drink twice; written, the portrait in the inventory goes red |
| 3. Equipped weapon | `800BCADE`, 1 byte: the item's number (`A0` the handgun, `80` the knife, 0 none). The inventory has its own copy at `800AE184`, which is the one its screen shows | Equip: `80052B3C` (the copy) and `80052B40`; unequip: `80052BBC` and `80052BC8`; one routine, called from `8004F8C0`. Opening the inventory fills the copy (`800543AC`), closing it stores the copy back (`8005465C`). All in **`BODYPROG`** | **Sure**: two weapons, on and off; each written, the inventory's picture follows |
| 4. Current map | `800BCAD8`, 1 byte: the map's place in the list of files, counted from `MAP0_S00`: 0 the street and the alley, 1 the café, `0A` `MAP2_S00`, the town | `80039DBC`, as one area is left for another, called from `80038D38`; `800350F0` at a new game. Both in **`BODYPROG`** | **Sure**: three areas, and each time the file of that number is the one in memory; written, the town's map no longer marks him where he is |
| 5. An item's count | A list at `800BCA34`, 4 bytes each, in order of the items' numbers: the number, **the count** (+1), two more; `FF` a free place. `20` is a health drink, `80` the knife, `A0` the handgun (its count is the rounds), `E0` the flashlight, `E1` the radio. Forty places. How many kinds he has: `800BCC70` | Taken, a new kind: `8004F2A0`, which moves the list up and puts it in its place; one more of a kind: `8004F3EC`. Called from `80054FA4`, and that from `800865D8`. Used: `8005346C` takes one off, and at none `800534C4` frees the place. All in **`BODYPROG`** | **Sure** for the count: a new one, a second one, used at two and at one; written, the inventory shows it. **Likely** for the list's length (read, never filled) and `800BCC70` (followed once) |

What it took: about 50 minutes, nearly all of it playing there; each question
about code was one `who` of 1 to 6 seconds.

### What was tried and failed

- **Pausing by mistake:** a Start too many, three times, and nothing moved.
- **Aiming:** the harness has no L2 and R2, so he can't shoot. The creature in
  the café was killed by writing its health (`800BA210`).
- **Searching for the map's number by itself:** 159,137 bytes differ between
  the alley and the café. It was found among the small numbers that change
  alone, beside the items; `who` showed it's written once, as the area changes.

## The marking (Jan 2, 2027, after the decompilation was opened)

The key is the public decompilation of this release
([silent-hill-decomp](https://github.com/shdecompilations/silent-hill-decomp),
at `ae9ba34f`), read for facts only: nothing of it is copied here. The list
of files at `8001B11C` and its layout, the 2,074 of them, where `BODYPROG` is
loaded and the numbers it's scrambled with are the same in it.

| | Right | Wrong | Not found |
|---|---|---|---|
| 1. Position | The address, its units, the angle, the record's start; the writers in the routine that moves him, in each map's own code for a scene, and at an area's start | | Nothing that the key has |
| 2. Health | The address, 100 as 409,600, -1 dead; hurt, a drink (+40, no more than 100), a new game, after he died | **Why there are two instructions for a hit.** I said two kinds of creature; it's the area: in the first one (`MAP0_S00`) a hit counts double, which has an instruction of its own | The slow healing an ampoule gives; the first aid kit (+80) and the ampoule (+100), in the same routine as the drink; loading a save |
| 3. Equipped weapon | Both places, which is the lasting one, and all the writers on both sides | | Taken out of his hand in a scene (the map's code), and at a new game |
| 4. Current map | The address, and that it's the number of the map's file: 0, 1 and 10 are those three in the key; both writers | | Nothing that the key has |
| 5. An item's count | The list, its four bytes, its 40 places, the numbers of all five items; using one, and freeing the place | **`800BCC70` isn't how many kinds he has** but how many things he ever picked up (marked "likely") | **The first write of a new item:** it goes in at the end of the list, and `8004F2A0` and `8004F3EC` are the tidying after it, which sorts the list and adds two of a kind together. I watched the first two places of the list, not all of it. The handgun's count as it's fired and loaded (he couldn't shoot) |

**All five addresses right, and the part each answer is in; of 26 writers
named, none wrong.** Two wrong explanations: one was marked "likely", the
other ("two creatures") stood in an answer marked sure: what was sure was who
wrote it, not why. What was missed is code that didn't run.

**What it says about the kit:**

- `who` was right every time, and as complete as the play it watched: play
  the thing in more than one way before saying "these are the writers".
- **Watch a whole list,** not the place in it that changed
  (`who GAME STATE SCRIPT 800BCA34,160`): asked so afterwards, it gives the
  missing write too (`80054F90` and `80054FA8`, into the ninth place). Its
  answer was 84 blocks, one for each place; since then an instruction that
  goes through a list is one block.
- **Two writers that do the same are a question:** the branch before them
  (`code`) says what tells them apart.
