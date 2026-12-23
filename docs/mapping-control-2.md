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

## The answers (Dec 23, 2026, before the disassembly was opened)

**22 sure, 3 sure in part (1, 8 and 14), none not found.** What is likely or
missing in those three is said in each. All host. The kit changed once after
the list: `trace` stopped on an option only `who` has, put right after
question 21, and nothing was answered with it. One thing the kit lacks was
felt: to prove a table in the ROM its bytes were replaced as they're read,
with the harness's `cheat`, and compared by hand. `prove` can't do that.

41 minutes by the clock for the 25, from the list's commit to this. Nearly
all of what was read ran in one round: each of the 255 places loaded and
played for ten seconds on the watched core (7 minutes, the program's), so
the times aren't by question. Names in `code` are in
`tools/labels/C946DCA0.txt`.

| | Answer | | How it was proven |
|---|---|---|---|
| 1 | `enter_spot` (`80E84E`) copies the spot to `level`; `load_place` (`80827B`) loads it. By the place's number, 2 bytes an entry: `B983B6`, `B9801E`, `B981EA` routines (19, 31 and 23 different ones); `BFFD60` the routine that puts the Kongs in; `81D102` its flags; `BC8000` how far the camera goes; `BD8000` its list of things. `BCBABA`, a byte a place: the level it is part of | sure in part | read in 230 places, 319 loads. The flags written and the list followed in play (5, 6). **Likely** only: what each of the first three does (backgrounds, sprites' pictures, colors) |
| 2 | `BCBEF0`, 4 bytes a place: across, up. Read at `B882F2`, once a Kong | sure | a byte replaced, in level `16` and in `01`: they began there |
| 3 | `mark_star_barrel` (`BCB952`) writes `level_start`, from the barrel's code at `B6F74A` and `B6F6D9`. The barrel is a thing (kind `4A`) that holds a place's number (`1375` + slot): a second copy of the level that begins at the barrel | sure | run in many levels; the lists have one such barrel a level, each with a place of the same level |
| 4 | `mark_level` (`BCB912`) with A 0, called at `B6C453` by the level's exit. It sets 01, and **80 when Diddy is in front** | sure | level `0D` left by Donkey: 01; `41` by Diddy: 81 |
| 5 | The same with A 1 and up, called at `B6C60F` (doors) and `BFE5B5` (barrels). The number is in the entrance itself (`12D9` + slot), put there by its script in the level's list of things. Every level's, below | sure | level `24`'s first barrel, at the place the list says, gave 02; `16`'s two rooms are the first control's. The number of rooms agrees with the percentage's table (20) for all 34 levels |
| 6 | `place_flags` (`7E1E15`) bit 0020, from `81D102` | sure | set in a level, falling cost no life and led out; cleared in rooms `06` and `33`, it cost one |
| 7 | `object_state`, `7E1029` + slot (`7E102B` Donkey, `7E102D` Diddy); the routines at `BF84C5`, 2 bytes a state, 87 of them (00 to 56) | sure | the jump there followed to 55 of them, both Kongs through the same table |
| 8 | 53 values seen, below | sure in part | watched every frame in 230 places, twice each, and photographed; those seen with one Kong or in one place only are **likely** |
| 9 | `hit_kong` (`BFA17E`): `kong_flags` bit 01 set, he goes to state `0D` and the other to `0E`, then in front; clear, to `11`, then `0B` (`BE9937`) and `take_life`. Falling out is another: `fell_out` (`BFA697`), below FFD0 | sure | both watched in level `05`; the bit written by the first control |
| 10 | `take_life` (`B6A856`); `808131`, as the place is left: `lives` below 0 goes to `80DE7B` | sure | lives 0 written, a fall in levels `16` and `42`: the game over |
| 11 | `take_letter` (`BFD551`) ors in the letter's bit (`13E9` + slot); all four make it 90 (hex) and give a life. Cleared at `80837F` as a place is loaded whose flags have 0001, so on entering from a map and not on going into a room | sure | 0C written: kept into a bonus room, 0 after entering the level again |
| 12 | `add_bananas` (`BFD8DE`), at most 999. The life is the counter's: `count_bananas` (`80A345`) goes up one at a time (`bananas_shown`) and at 100 takes 100 off and calls `give_life`. Not in an animal's bonus (flags 0400) | sure | 98 shown and 100 held, in two levels: one life, both 0 |
| 13 | `take_token` (`B683D2`): which animal by its picture's number (`10D1`); at 3 the Kong goes to state `51` and the bonus begins; the next after 3 is 1 | sure | run for three animals; the third as the first control wrote it |
| 14 | Bananas 60 frames from the last one counted (`7E052F`). Lives 120 (`145D` + the slot in `7E1E25`), letters 120 (`7E1B05`) | sure in part | the bananas' watched running out, twice. The other two **likely**: read in the code, not changed |
| 15 | `BF8177`, 4 bytes a kind: its routine in bank `BF`, then flags (80: goes on while the others are stopped). `run_objects` (`BF8000`) goes through slots 02 to 32 (hex) | sure | followed to 88 routines |
| 16 | `7E0D11` + slot, the picture's number; `BBCC9C` + it, where it is in the ROM (4 bytes). `draw_objects` (`BBA849`) queues it at `7E170F` when it isn't the one already sent (`7E0AE5` + slot), and `upload_sprites` (`818CB0`) sends the queue | sure | another's written for the Kong in levels `16` and `24` and for a boss: drawn with it |
| 17 | **Queen B.** `7E1175`, 5 to begin. **Boss Dumb Drum** isn't hit: `7E1503` counts the pairs of enemies let out, and he blows up when the pair after 5 is gone. **King K. Rool** has no count: his fight is a script (`B6EB45`), `7E1175` the step he's on, and ten steps wait for a hit, the fake credits after the seventh | sure | Queen B.: a hit played, 5 to 4, and with 1 written it beat her. The drum: 5 written and the pair taken away. K. Rool: the last step written, the ending; the step after the seventh hit, the fake credits |
| 18 | `save_file` (`B8953C`), called only at `80F261`, Candy's | sure | three files saved there, in two slots |
| 19 | `check_record` (`B896D6`): both sums right, and the four bytes at `+04` not zero (it doesn't look that they say RARE). A bad one is shown as empty and left as it is | sure | one byte changed: empty; `+04` 0 with the sums right: empty; "KONG" there: taken. Nothing in the save's memory changed |
| 20 | `work_out_percentage` (`B89905`): a count, not a share: bits 01 to 40 of `level_flags`, in the levels `BCC288` has a number for. That table adds up to 101 | sure | 10 and 3 worked out by hand for two made-up games, saved in files 1 and 2 |
| 21 | `+0F` and `+110` to `+114` are always 0. `+10` on is 256 places, not 230. There are six records, not three: a contest's second player has his own, 0154 (hex) after the first's, made empty when there's none | sure | a contest saved: both records written |
| 22 | `BCF44B` the map (0 the island, 1 to 6 the worlds' first halves... 13 maps), `BCF54B` across, `BCF64B` down: a byte a spot each | sure | each replaced: another map, another place on it |
| 23 | `BCF74B` right, `BCF84B` left, `BCF94B` up, `BCFA4B` down: the spot each way leads to. It opens only if it's in `map_links` too: `open_ways` (`BCB963`) as a beaten level is left; all of them from `B89853` (59 of a level and the two spots it joins) as a file loads | sure | a neighbor replaced and its link written: walked there, and with the link alone to the usual one; a loaded file's links are the table's, and two pairs always there (`14` and `F0`, `42` and `F5`) |
| 24 | `B8A07A` the name's number, a byte a spot; `B8A1E2` where each of the 50 is; letters in ASCII, 80 added to the last. Drawn by `B89F08` as sprites | sure | all 50 read out; a number replaced, another name shown |
| 25 | Nothing is packed. By the map: `80E176` its tiles (7000 hex bytes), `80E1AA` its table (700), 4 bytes each; `80E1DE` its colors, 2 bytes, in bank `B9`. Sent as they are by `80E4AA` on | sure | seven of the 13 maps' video memory the same as the ROM, every byte |

**5, every bonus room:** the level, then for bits 02, 04, 08... the room its
door leads to, or a hidden barrel (b).
`01` 02 b 04; `07` 97 b; `0A` 33 32; `0C` 1C b; `0D` 20 1F 1E 5B 5A;
`12` 05 98; `14` C1 C3; `16` 06 1A; `17` 46 5D; `18` 9A 9B 9C; `24` b b b;
`27` b b b; `2B` b b; `2F` b b b; `30` b; `31` 4B b; `36` b 37;
`40` b 61, BE (from inside `61`), 60; `41` b A3; `42` b b 57; `43` 52 b;
`6D` CA C5 b; `A4` b b; `A5` b B8 B9; `A7` b b; `CE` b b; `D0` b D4; `D9` b;
none in `22`, `2E`, `3E`, `BF`, `DE`.

**8, a Kong's states.** Sure: 00 on the ground; 01 in the air; 02 following
on the ground; 03 04 changing places; 05 06 following in the air; 09 knocked
away; 0A taking over; 0B beaten, alone; 0C not there; 0D hit, the other with
him; 0E the other meanwhile; 0F thrown back off something too strong; 11
stopped a moment (before 0B, or before changing places); 12 13 rolling; 17
18 1A with a barrel: on the ground, lifting or throwing it, in the air; 1B
1D 1E walking out at the end; 1F 20 24 walking back out of the beginning; 22
ducking; 25 climbing a rope; 28 shot from a barrel; 29 in one; 2B swimming;
2E in a mine cart, 2F jumping out of it; 31 coming out of a doorway; 37
changing places in water; 39 3A hit in water; 3B fallen out; 3F fallen out
of a bonus room; 44 50 a bonus room ending; 46 the place fading in; 47 48
bursting out of the tree house; 52 slapping the ground. Likely: 14 15 16 an
animal's bonus, on the ground, in the air, getting on; 26 swinging on a
rope; 27 crawling; 2A 49 leaving; 30 4C 4D Enguarde's bonus, swimming and
stabbing; 40 fallen out of a cart; 41 42 choosing a barrel; 4E 51 the third
token; 54 thrown further.

## The marking (after the answers were committed, `c5be5cfa`)

The answers above stand as they were given; what's wrong in them is said
here. Marked against a disassembly of the same version, kept outside the
repository with nothing copied from it, and against the first control's
marking, which read part of the same code. Every table and routine above
begins where the disassembly has a label, so none was cut wrong. That says
little about what they mean: it has a name for the thing in 11 of the 25.

| | | |
|---|---|---|
| **Right,** by a name there | 11 | 1, 3, 5, 7, 12, 13, 14, 15, 16, 22, 23 |
| **Wrong** | 0 whole, 1 detail | 17: Boss Dumb Drum's count goes from 1 to 5, not from 0: five pairs, not six |
| **Not named there** | 14 | 2, 4, 6, 8, 9, 10, 11, 17, 18, 19, 20, 21, 24, 25 |

- **5** was marked one by one, as the disassembly names every place: all 66
  entrances found lead to a room of the right level, and 60 have the number
  in the room's name. The other six (two each in `2F`, `A4` and `CE`) are
  numbered the other way round: the names go along the level, the game's
  bits don't. The code sends the entrance's own number to `mark_level`, so the
  bits above are the game's; no one of the six was played.
- **3:** the Star Barrel's place is named as that for every level.
- **17:** the first control's marking read the same three in the code (`7E1175`
  for Queen B., rounds for the drum, steps for K. Rool). Its reading of five
  rounds is right and mine was wrong: I wrote the count and never watched it
  begin. It is 0 until he lands and 1 with the first pair.
- **7:** the disassembly calls the same array the state of five other kinds of
  thing, and has no name for the Kongs'.
- **22:** the row is badly put. Map 0 is the island, 1 to 12 are two a world.

**What was missed:** the room a hidden barrel leads to, given above only as
"b". It is in the barrel's script too, the low byte of `1561` + slot (the high
one is where the player comes back out). Read out afterwards and marked with
the rest. Every bonus room, for bits 02, 04, 08, 10 and 20 in turn:

`01` 02 48 04; `07` 97 11; `0A` 33 32; `0C` 1C 1B; `0D` 20 1F 1E 5B 5A; `12`
05 98; `14` C1 C3; `16` 06 1A; `17` 46 5D; `18` 9A 9B 9C; `22` none; `24` 67
69 66; `27` 4D A0 A2; `2B` 4E 50; `2E` none; `2F` A1 9D 9E; `30` 9F; `31` 4B
4A; `34` none; `36` 49 37; `3E` none; `40` 63 61 BE 60; `41` 64 A3; `42` 55
56 57; `43` 52 53; `6D` CA C5 C6; `A4` B3 B4; `A5` B7 B8 B9; `A7` 6A 6B;
`BF` none; `CE` D7 D5; `D0` DC D4; `D9` 4F; `DE` none.

**Not checked by anyone but this session:** the 14 without a name. Each was
proven in the game as its row says, but for the parts called likely.

## What the kit was missing

- **Proving a table in the ROM.** It was done by hand with the harness's
  `cheat`, which replaces a byte as the game reads it.
- **A thing's list and scripts.** This game puts its things in a level with
  small programs of its own; reading them took a parser of 40 lines, of no use
  to another game.
- **Photographs of a value's every meaning** (8): a script of the session's.
  It would suit any game with a state in one address.
- `reach` got into level `24`'s hidden barrel and hit Queen B. by itself, and
  couldn't reach a barrel out of the Kongs' way in `A4`.
