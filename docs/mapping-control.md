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

## The answers (Dec 22, 2026, before the disassembly was opened)

**40 sure, 1 likely, 0 not found whole.** Three of the 40 are sure only in
part, and what's missing is not found: 15 (four bosses of the seven) and 27a
and 27b (all the levels but five). All host. The kit hasn't changed since
before the list (`d074fdd3`), so no target came after a change to it. The
addresses, with what each value means: `tools/labels/C946DCA0.txt`.

"Left" is how many addresses the last search left, before a write picked
one; "-" where I looked with my own scripts and kept no count. The times
are the clock's, for the group of targets worked on together: 84 minutes in
all, the program doing the playing and the searching at once.

| | Answer | | Left | How it was proven | Time |
|---|---|---|---|---|---|
| 1 | `7E0575` | sure | 2 | written, shown after the next life lost | 2 min with 2 |
| 2 | `7E057B`, 2 bytes | sure | 3 | written, counted on from there, a life at 100 | with 1 |
| 3 | `7E057F`, a bit a letter | sure | 8 | each bit written showed its letter; all four gave the life | 1 min |
| 4a | Rambi `7E0573` | sure | - | written 2, the next token started his bonus | 4 min for the four |
| 4b | Enguarde `7E0574` | sure | - | the same | |
| 4c | Expresso `7E0572` | sure | - | the same | |
| 4d | Winky `7E0571` | sure | - | the same | |
| 5 | `7E056F` | sure | 8 | written, the other Kong took over | 3 min with 6 |
| 6 | `7E0579` bit 01 | sure | 59 | written, a hit handed over to a Kong who wasn't there | with 5 |
| 7 | `7E0514`, the ridden one's slot; its kind in `7E0D45` + slot | sure | 29 | 0 written, A no longer got off; written on foot, A did | 4 min |
| 8a | `7E0B19` + slot (Donkey 2, Diddy 4) | sure | 17 | written, the Kong moved | 2 min with 13, 14a |
| 8b | `7E0BC1` + slot, up is more | sure | 12 | written for both Kongs | with 8a |
| 9 | `7E16F5`, the held one's slot | sure | 6 | 0 written, the barrel stayed behind in the air | 1 min |
| 10 | `7E0563` (in a level) | sure | - | followed the place written, 256 times | 6 min |
| 11a | `7E053C` | likely | 4 | not proven: three tries at writing it changed nothing seen | 8 min with 11b |
| 11b | `7E003E`, the room's own number | sure | - | written, it is the room loaded | |
| 12 | `7EF9FC` + level | sure | 82 | written, the next life began at the barrel | 1 min |
| 13 | `7E0579` bit 40 | sure | 6 | in and out of pause, three times | with 8a |
| 14a | `7E1A62`, 2 bytes | sure | - | written, the picture moved | with 8a |
| 14b | `7E1A4C`, 2 bytes | sure | 11 | written in seven levels, the picture moved | 3 min with 27 |
| 15 | Very Gnawty and Really Gnawty `7E1503`; Master Necky and Master Necky Snr. `7E1501` | sure in part | 19; 3 | written, the next hit beat him, all four (1; for Very Gnawty 2, as one goes when the fight begins). **Not found:** Boss Dumb Drum and Queen B. (no hit landed in the tries at Queen B., none tried at Dumb Drum), and the last boss, never reached | 8 min |
| 16 | The game keeps no number for it: it is the map the spot in `7E003E` is on | sure | 0 | the 58 spots of the six maps loaded one by one from a save where only the spot differs: each brought up its own map, and no address is the same all over a map and different on each | 2 min |
| 17 | `7E003E`, on a map | sure | 53 | written, B entered that level | 15 min with 18, 19 |
| 18 | `7E0583` + level, bit 01 | sure | - | written: SELECT leaves the level; in a forged save, the map opens past it | |
| 19a | the same byte's bits from 02 up; how many make a full level is in the ROM | sure | - | written, the map's "!" came with them and not without | |
| 19b | yes: a bit a room, set on entering it | sure | - | level 1's two rooms entered one at a time (02, then 04). Which bit is which room in the other levels wasn't looked at | |
| 20a | Candy's: no flag of its own. Open once the level before is beaten (`7E0583`): its link in `7EFC00` + 4 x that spot | sure | - | six of six with only that level beaten, none with all beaten but that one; the link written, it could be walked to | 3 min for the three, and part of 17 to 19's |
| 20b | Funky's: the same | sure | - | the same | |
| 20c | Cranky's: the same | sure | - | the same | |
| 21 | `7E001C`, 2 bytes: the routine run each frame | sure | 3 | the game over's written in a level, on a map and on the title: the game ended there. A bonus room is a level to it (11a) | 2 min |
| 22 | `7E0581` | sure | 3 | written, the game saved into that file | 8 min for 22 to 26 |
| 23 | In a file, `+0E` (file 1 `sram+0016`). Not kept while playing: worked out from 18 and 19's flags as it saves | sure | - | written with the sums put right, shown on the file screen | |
| 24 | `7E0048` minutes, `7E0046` frames of the minute, 2 bytes each | sure | - | written, shown on the file screen; 3600 frames made a minute | |
| 25a | `7E0042` | sure | 5 | written, the map showed both Kongs' counters | 5 min for both |
| 25b | a contest `7E0044`, a team `7E056F` | sure | - | written, the turn came back to controller 1 | |
| 26 | Players, play time, the map's spot, percentage, each level's flags (beaten, bonus rooms), whether the second Kong is with you. Not lives, bananas, letters, tokens or the Star Barrel | sure | - | each changed alone, saved, and the records compared | |
| 27a | `7E1B23` to `7E1B25`, 2 bytes each | sure in part | 1; 1 | right: written, the picture stopped there. Both held the picture when the camera was thrown past them, in all 28 other levels and the six boss places. **Not found** for the five below | with 14b |
| 27b | Always 0 to 0200 (hex): no address for it | sure in part | - | the camera thrown past, the picture stopped at those in the same 34 places. **Not found** for the five below | |
| 28a | KONG letters: tiles at video memory `0500`, `0540`, `0580`, `05C0`, palette 8 | sure | - | drawn from there, every pixel of the four the same as on the screen | 3 min for the three |
| 28b | A banana: eight pictures from `3C00`, palette 8 | sure | - | the same, on the counter's | |
| 28c | A world's map: tiles from `2000`, laid out by the table at `F800` | sure | - | five maps put back together: 95 to 99% of the screen the same, the rest the Kong's icon, the others along the path and the name over it | |

The five levels of 27 are places `BF` (Coral Capers), `22`, `3E`, `DE` and
`6D`: four under water, and an ice cave of ropes. The camera there follows a path
of pieces, and `7E1B23` and `7E1B25` don't hold it (`0000` and `0700` in all
five). Two tries, the camera thrown past and a search along the first
level's path, didn't show where the path ends.

**Reached by writing a level or map address** (`7E003E` before pressing B,
proven first, for 10): 4a to 4d, 7's four animals, 14b, 15, 21's shops, 22 to
24 and 26 (Candy's, to save), 27a, 27b, and the maps past the first in 16, 20
and 28c, with files made by the kit. No Kong was ever moved to reach a
place. Lives were raised to get two levels beaten for 18.

**Extras**, not in the counts. **26x, sure:** a file is a record of 0116
(hex) bytes; `+00` is every 16-bit word from `+04` to `+115` exclusive-ored,
`+02` their sum, `+04` "RARE". A changed file with both put right loads, with
either wrong it shows as empty. **29, sure:** `7E0D45` the kind, `7E0B19`
across, `7E0BC1` down, two bytes a slot each: an enemy written elsewhere
stood there, and with its kind 0 was gone. Bananas lying in the level aren't
in it, and not every kind has been named.

**What the kit was missing**, in the order it was felt:

- Playing: bots of my own beat levels, found bonus rooms and hit bosses.
- Pictures: `tiles` shows where art is and in what colors, but a map had to
  be put together from its table, and a sprite from the sprite list, by
  scripts of my own.
- Games that keep things in arrays, a slot each: a table of the slots.
- Saves: reading a record, and putting its sums right.
- A harness `poke` of a bare address from `2000` up (`FC31`) goes to the
  cartridge and says nothing: `7EFC31` was meant. Its values are hex even
  without `0x`.

## The marking (after the answers were committed, `f12a55dd`)

The answers above stand as they were given; what's wrong in them is said
here. Each was marked against a disassembly of the same version, kept
outside the repository with nothing copied from it. **Right:** the address
and the meaning both match a name there. **Not named there:** it has no name
for it; then its code was read, which agrees or not, and that's weaker than
a name.

| | Right | Wrong | Not named there | |
|---|---|---|---|---|
| Found by the kit's searches | 8 | 3 | 5 | 1, 2, 3, 5, 8a, 8b, 14a, 17; wrong 7, 9, 11a; not named 6, 12, 13, 28a, 28b |
| Found by my own scripts | 7 | 0 | 18 | 4a to 4d, 11b, 14b, 22; not named 10, 15, 16, 18, 19a, 19b, 20a to 20c, 21, 23, 24, 25a, 25b, 26, 27a, 27b, 28c |
| **All 41** | **15** | **3** | **23** | two of the three wrong were marked sure |

No answer was a copy of the real value. The code agrees with all 23 that
aren't named, but for two details (below). My own scripts did the searching;
the writes that proved their answers were mostly the kit's `prove`.

### The wrong ones

- **7, the animal ridden: marked sure, wrong.** `7E0514` is Diddy's only.
  Donkey's is `7E0512`: a slot for each Kong, side by side. **Why the proof
  fooled me:** Diddy was in front in every snapshot searched and in every
  write. The write really did what it should, for him.
- **9, the barrel held: marked sure, wrong.** `7E16F5` is Donkey's only,
  Diddy's is `7E16F7`. The same mistake the other way round: Donkey held it
  each time.
- **11a, in a bonus room: marked likely, wrong.** `7E053C` is a byte of a
  copy, kept while in a side room, of what has been taken in the level
  left. It was 1 in the two rooms because something had been taken on the
  way there.

The snapshots to see all three were already on the disk. In mine, 496 have
Diddy riding and 6 Donkey, never the same address; 65 have Donkey holding
and 27 Diddy, the same; and rooms 06 and 1A entered straight have `7E053C`
at 0. **What would have caught them:** before "sure", repeat the search and
the write with what was the same all along changed (the other Kong, another
way in), not only again. Both corrected addresses were then proven with the
kit: 0 written to `7E0512` with Donkey riding took Rambi from under him and
A no longer got him off, 0 to `7E16F7` with Diddy holding left the barrel
behind; the other Kong's address written instead changed nothing.

### Watched, not written

By the guide an address watched and never written is only likely.

- **13, paused,** was written, and its row doesn't say so: `40` in play
  froze the game while RIGHT was held, `00` while paused set it going again
  (the Kong walked on into an enemy). It stays sure.
- **10** (`7E0563`, the level) was only watched, following the place written
  256 times: it should have been **likely**. So should the left limit in
  **27a** (`7E1B23`): my one write to it showed nothing, as the Kong had
  walked out of the level. Both were written after the marking, and hold: a
  beaten level's number in `7E0563` lets SELECT leave a level that isn't, and
  the picture stopped at the limit put in `7E1B23`.

### Details put right

- **19:** the bits from 02 up aren't all rooms. Bit 80 says Diddy was in
  front when the level was finished, and picks the icon on the map.
- **21:** `A980` isn't "loading or fading". A level sets it while a frame is
  still being worked out, and puts `80AB` back at the frame's end.

### What was missed, and what would have found it

- **11a.** The game keeps no flag: it follows from the place (11b), and a
  table in the cartridge says which level a room belongs to. Entering the
  rooms another way would have ruled `7E053C` out; then "the game doesn't
  keep it" could have been shown as it was for 16.
- **15, Queen B.** Her hits are counted at `7E1175`, 5 as the fight begins (a
  snapshot of mine has the 5). One hit landed on her, with a snapshot each
  side, would have found it.
- **15, Boss Dumb Drum.** He has no hits left to count. `7E1503`, the
  Gnawtys' address, counts his rounds up from 1, and he goes when the fifth
  round's enemies are gone. Playing one round through would have shown it.
- **15, the last boss.** No count either: each hit moves him on in a script
  of steps. His ship can be reached by writing its place, 68, as the other
  bosses were; I took it for out of reach.
- **27, the five levels.** The camera is kept inside a list of boxes in the
  cartridge, and `7E1E0F` says which box. It climbs by twos along my snapshots
  of Coral Capers, 242 to 252, so it could be found: a filter in my own
  search script, small numbers only, dropped it. The kit's `track --moves`
  has no such filter, and over 14 of those snapshots it leaves this address
  alone; but I picked them knowing the answer. The size of the
  whole level is in no address: only the list has it, which takes reading
  the game's code (part 2, #213).

These come from reading, not from the kit: they aren't in the labels, and
they still need proving.

## Versions 1.1 and 1.2

With the kit alone, no disassembly: 1.1 is `3EAA5697`, 1.2 is `762AF827`.
The presses from a fresh boot that made each state of 1.0 were run again on
the other two (1.0's repeats to the byte), and `ramkit.py carry` matched the
names by their values over up to 41 snapshots. Then every name was written
again, on states made in that version, and its pictures looked at beside
1.0's.

**Every one of 1.0's 35 names is at the same address in both, and each was
proven again there,** the ridden animal and the held barrel for each Kong.
The one thing that moved is what `7E001C` holds: places in the game's code,
a value of its own for each screen and version, in the labels. And
`7E056F` (the front Kong) is 1 before a game is started, not 0. The art of
28 is in the same place in video memory: the letters and the banana to the
byte; the first map too on 1.1, all but 982 bytes of the 65,536 on 1.2, not
looked into.

`carry` found 33 of the 35 by itself. What it needed, or was missing:

- **One snapshot that went another way loses every name.** A level starts
  14 frames later on 1.2 and now and then loses a frame, so long runs of
  presses drift: with all of the first 37 snapshots it found 2 names
  there and lost 27. Short runs, and three sets of snapshots so that one that had
  drifted for one name still served the others, found them all. It should
  say which snapshots don't fit instead.
- **It can't follow a value that is an address in the game's code**
  (`7E001C`): matched by hand, a screen at a time.
- **It skips names in the battery's memory** (`sram+0008`): proven by
  saving on each version and loading that save.
- The file it writes has no title, and its names are in the order found.

## The kit changed after the test

The answers, the marking and the labels were all made with the kit as it
was at `d074fdd3`. Since then (the owner, Dec 22, 2026), from what the
control showed was missing:

- **`carry` goes on without the snapshots that don't fit,** and says which
  they are. On the same 37 snapshots of 1.2 that lost 27 of the 34 names,
  22 are found, all where they are, 10 are "not told apart" (they never
  change in the snapshots that fit) and 2 nowhere: the frame routine, and
  the frames of the minute, which are 14 behind there. With `--late 14` that
  one is found too. It writes no name it can't tell apart.
- **`presses` and `remake`** make a state again from power-on, on any
  version: my scripts for the last section, made general.

The rest of what the kit was missing is #213's.
