# Mapping a game

How to find where a game keeps what a second screen shows (its lives, its
items, its map), when nobody has written that down: find it, prove it, name
it. The tool is `tools/ramkit.py` (issue #46), over snapshots of memory the
harness takes, for the Super Nintendo, the PlayStation and the Dreamcast.
`tools/ramkit.py --help` has every command.

It ends with a list of proven addresses, which is where
[Adding or changing a game](ARCHITECTURE.md#adding-or-changing-a-game)
begins: what the game's module reads. What the values mean, and which code
uses them, is step 6: on the Super Nintendo from what its core saw run
(issue #213), on a disc from the program itself, read with Ghidra (issue
#226).

## The rules

- **The kit writes to a game in the harness only.** In the app, every
  write is the player's choice and goes through `emu_apply`.
- **The states and saves are the kit's own,** made in the harness, never a
  player's.
- **Nothing it makes goes in the repository:** memory, pictures and states
  are the game's. It refuses to write them there (`build/` is fine).
  `tools/labels/` holds addresses, names and how each was proven. A disc
  is read where the owner keeps it, never copied; what Ghidra keeps of its
  program is in `build/` too.
- **An address isn't found until it's proven:** a value that looks right in
  five snapshots has company. Change it, and see the game follow. One
  watched and never written is **likely**, not **sure**, however well it
  followed.

## 1. Write the questions down

List what the second screen would show, as a player says it: "how many
lives", "which character is in front", "which rooms I've seen". For each,
say what makes it change, and how it looks on the screen before and after.
That sentence is the search.

## 2. Take snapshots

```sh
tools/ramkit.py run smw harness-yi2-start -o build/ramkit/smw \
  "wait 5; snap a; hold RIGHT 80; wait 30; snap b; tap START; wait 90; snap paused"
```

The script is the harness's (`tools/retrods-harness.c`), a file or inline
with `;`. `snap NAME` writes four files: `NAME.ram` (work RAM), `NAME.vram`,
`NAME.png` and `NAME.state`. A state goes on from there (`ramkit.py run smw
build/ramkit/smw/b.state ...`), so a long way in is played once. A game is a
tag of `tools/games.py` or a path; `fresh` is power-on.

**Look at the pictures before searching.** Most searches that find nothing
had a snapshot that wasn't what it was called. What has caught us:

- The first frame after a state loads is black: start with `wait 5`.
- A press can be ignored: a menu fading, a pause that can't be taken back
  for a second (Super Mario World), a message on screen. Wait 60 to 90
  frames between presses of START.
- Code: Veronica missed 4-frame presses now and then: hold 8 on the
  Dreamcast.

## 3. Search

| The question | The command |
|---|---|
| It's a number I can read on the screen, at several moments | `track A B C --values 5,4,3`; `--offset any` when it may be stored one less, `--bcd` when digits are stored as digits |
| It goes up and down, I can't read it (a place, a timer) | `track A B C --moves up,same,down` (`--size 2`, or 4 on the PlayStation) |
| It's on or off (paused, in a level, an item owned) | `diff --on A B --off C D --unchanged` |
| It only ever gains (rooms seen, levels beaten, letters collected) | `bits A B C` |
| I know the number or the words | `find FILE --u16 1200`, `--ascii`, `--text HELLO` (letters in a font of the game's own; `--step 2` in a tilemap) |
| I have the address, when does it change? | `first GAME STATE SCRIPT ADDR` |

**Narrow it with better questions, not longer lists:**

- **More moments that should be the same.** Standing still, moving and
  coming back, the same thing done twice: each snapshot throws out most of
  what's left.
- **A moment just after the press.** A pause screen changes most of video
  memory's copies, so 482 addresses tell Super Metroid's map from play; 15
  of them had already changed as START was let go, before the map came up.
- **Values rather than moves.** Seven positions of a menu's cursor as
  values (3, 2, 1, 1, 2, 0, 1) leave one address in the Dreamcast's 16 MB.

On the Super Nintendo a two-byte value also turns up one address either
side of itself (values sit at odd addresses too); the true one is the one
whose numbers make sense.

## 4. Prove it

```sh
tools/ramkit.py prove smw build/ramkit/smw/a.state 7E0DBE=62 --after "wait 30" -o build/ramkit/lives.png
```

It runs on from the same moment without the write and with it, and puts the
two pictures side by side with the part that differs marked. **Open the
picture:** the thing asked about has to change, and what changed has to be
that thing. It prints how many pixels differ and what the address holds
afterwards in both runs:

- **The value stayed and the picture followed:** proven.
- **The value was put back:** a copy the game refreshes. The one it's
  copied from is among the others found. (`--hold` writes every frame, for
  a value the game computes.)
- **The value stayed and nothing moved:** either nothing draws from it now
  (do in `--after` what makes the game look: open the menu, leave the
  level), or the game keeps it for something else. Symphony of the Night
  has the player's place in the room at `800973F0`, which its map reads,
  and where he's drawn at `800733D8`.

**Before you call it sure, repeat the search and the write with whatever
never varied changed.** In Donkey Kong Country two answers marked sure were
wrong: the animal ridden (`7E0514`) and the barrel held (`7E16F5`). Each was
searched for and written with the same Kong in front every time, the write
did just what it should, and it was that Kong's address only: the other
Kong has his own, two bytes away. One repeat with the other Kong in front
would have shown it.

The size is how many digits are written: `05` a byte, `0005` two,
`00000005` four. `sram+0012=05` writes the battery save's memory; a save
file (`game.srm` in the run's folder, from `run --save`) searches like any
snapshot, its addresses printed `sram+0012`.

Two runs of the Dreamcast's core aren't quite the same (an animation a
frame apart): there `prove` first measures what differs by itself, and
leaves it out.

## 5. Name it

`tools/labels/CODE.txt`, a file for each version of a game: a cartridge's
CRC32, a disc's code, as the harness prints it (`ROM C946DCA0`).

```
# title: Super Mario World (USA)

7E0DBE 1 lives  stored one less than shown
    how it was found, and what was seen when it was written
```

The address, its size in bytes, the name, what it holds; then, indented,
how. Every command prints the names beside what it finds, and takes a name
where it takes an address.

**Another version of the game is another file:** addresses move between
versions. A state loads only in the version it was made in, so make the
same ones in the other, from power-on:

```sh
tools/ramkit.py remake ROM_1.0 build/ramkit/smw/*.state -o build/ramkit/v10
tools/ramkit.py remake ROM_1.1 build/ramkit/smw/*.state -o build/ramkit/v11
tools/ramkit.py carry build/ramkit/v10 build/ramkit/v11 --write
```

`remake` plays every press and wait that led to each state, which it reads
from the scripts `run` leaves beside them (`presses STATE` prints them), so
a folder used for a second run loses the states of the first. `carry`
matches each name by its values, says which are where they were, which
moved and which it can't tell, and writes the new version's file, each name
marked as not proven there. **Prove them again.**

The same presses don't always play out the same: Donkey Kong Country 1.2
takes 14 frames longer to load a level, and loses one now and then. `carry`
goes by the snapshots that fit, more than half of them, and lists those
that don't, with the names they don't fit for. A snapshot off for nearly
every name went another way. One off for a name that fits elsewhere may be
a real difference: that game's front Kong is 0 before a game starts, and 1
in the later versions. If the clock or the camera is off in most of them,
`remake --late 14` waits that much longer after each press that loads
something.

It can't follow a value that is itself a place in the game's code, and it
leaves out names in the battery's memory: prove those by hand.

An array is one name with a count: `7E0B19 2x26 object_x` is 26 values of
two bytes. `slots FILE.ram` then shows the arrays of one length side by side,
a row a slot: what's in the level, and where. A routine in the ROM is a name
of 0 bytes.

## Starting from someone else's memory map

Some games have one already, as Mega Man X does (#139). It saves the searching
(step 3), not the proving: a map can be for another version, or wrong.

1. **Put its addresses in a label file, as unproven.** The file is the version
   the map was made for. Only what the second screen needs, in our own words,
   each with a note of where it came from:

   ```
   7E0DBE 1 lives  stored one less than shown
       from NAME's memory map, not proven yet
   ```

2. **Prove each one** (step 4). What was seen takes the note's place. One that
   fails is searched for as if there were no map.
3. **Repeat it with what stayed the same changed** (another level, another
   character, another file) before calling it sure.
4. **Then carry them to the other versions** (step 5) and prove them again
   there. Not before: a wrong address carried is wrong in every file.

## 6. Which code, and what it means

### A cartridge: what its core saw run

For the Super Nintendo. Once in a worktree: `scripts/build-cores.sh watch`. It
builds a bsnes for the harness that says what the console's processor reads,
writes and runs, into `build/watched/`; it is never shipped. It plays the same
as the normal one: `ramkit.py watched` compares every frame.

```sh
tools/ramkit.py who smw harness-yi2-start "hold RIGHT 300; wait 400" 7E0DBE 7E0071 --reads
```

It says which instruction wrote (or read) each, on which frames, with what
values, and who called it: `written by 00D0D8 dec $0DBE, frame 504: 4 to 3,
called from 00C569 < 00A2DF < 008072`. Then, about any address of code:

| The question | The command |
|---|---|
| What does this code do? | `code GAME 00D0D8`: its routine, with the names; `--around 20` for only what's near |
| What else touches this address? | `uses GAME lives`, `--routines` by routine |
| Who calls it? | `callers GAME 00F5B7` |
| Which tables does it read? | `tables GAME 00F5B7` |
| Where did this picture come from? | `dma GAME vram+2000,64` |

These need no new run: all that `who` and `trace` have ever watched of a game
is kept (`build/ramkit/code/`), and **the more has been watched, the more they
know.** A line marked `?` was never run: it may be data, and the sizes of its
numbers are a guess. So begin wide: `trace` a little play in every level.

**What a value means is what is done with it.** In Donkey Kong Country `who`
on the level's number, while one level loaded, gave every table the levels are
made of. The usual path from a value: who writes it, `code` there, the `cmp`
or the table (`lda $1234,x`, `jmp ($1234,x)`) it goes to, `tables`.

**Then prove it as before,** in the game: a routine read isn't an address
proven, and a count read as "0 to 5" was 1 to 5. A table in the ROM is proven
by the harness's `cheat BCBF48=80` in a script (a byte replaced as the game
reads it): the ROM is never changed or copied.

### A disc: its program, read with Ghidra

For the PlayStation and the Dreamcast. Their cores don't say what ran, so
the kit reads the program itself
with [Ghidra](https://github.com/NationalSecurityAgency/ghidra), run
without its window. Ghidra is on the PC only, beside the repository, and
nothing of it is in the app. Once on a PC, both unpacked from their
releases:

| Where | What |
|---|---|
| `../toolchain/ghidra` | Ghidra (12.2 here), the folder or a link to it; `$RAMKIT_GHIDRA` for elsewhere |
| `../toolchain/jdk-ghidra` | the Java it asks for (25 for 12.2: Temurin's); `$RAMKIT_GHIDRA_JAVA` |

```sh
tools/ramkit.py disc sotn                        # what the disc boots, at which address; its files
tools/ramkit.py ghidra sotn                      # reads that program in, once: a minute (Code: Veronica's, five)
tools/ramkit.py uses sotn 800973F0,4 --routines  # the routines that read it and write it
tools/ramkit.py code sotn 800F24F4               # one of them as C (--asm: its instructions)
tools/ramkit.py callers sotn 800F24F4            # what calls it, where its address is kept, what it calls
```

`disc` finds the program by the disc's own words: a PlayStation's
`SYSTEM.CNF` names it and its header says where it runs, a Dreamcast's
header names it and it runs at `8C010000`. `uses` prints `reads`, `writes`
or `takes the address of` for every instruction with the address written
in it; `code` prints each line of C with the address of its first
instruction, and `>` at the lines of the address asked about. Every
command takes a name where it takes an address, and an answer takes 5 to
15 seconds.

**A game's memory isn't one program.** Symphony of the Night boots
`SLUS_000.67`, which loads `DRA.BIN` (the game), which loads a stage's
file over the last stage's: one address holds different code at different
times. So a game has views, and `--view NAME` picks one:

```sh
tools/ramkit.py disc sotn build/ramkit/sotn/p2.ram        # which of the disc's files are in a snapshot, and where
tools/ramkit.py ghidra sotn --also DRA.BIN@800A0000       # the view `disc`, with a second file at its address
tools/ramkit.py ghidra sotn --snap build/ramkit/sotn/p2.ram --as prologue   # memory as it was then, a view of its own
```

A snapshot's view has everything that was loaded then, the stage too, and
each answer says which file an instruction is in. The disc's view has the
values the program starts with; a snapshot's, the ones it had.

**Names** are `tools/labels/CODE.txt`'s, as everywhere (a disc's code:
`SLUS-00067`, `T1204N`). They are put on afresh at every question, so the
C says `lives` as soon as the file does. A routine is a name of 0 bytes:
naming the start of one Ghidra missed also makes it a routine. For code in
a part that is only sometimes loaded, a note line says which, and the name
is left out of the views without it:

```
801A8620 0 stage_draws_map
    in ST/ST0/ST0.BIN
```

**Someone else's list of names** (a decompilation's symbols, a map) is
loaded as it is, from outside the repository, and stays there:

```sh
tools/ramkit.py ghidra dc --names ~/lists/symbols.1st_read.txt
```

It answers how many of the names sit where a routine starts: a list for
another version of the game has them in the middle of routines. **Every
name from a list is shown with `?`** (`StatusMain?`), in every answer, and
so is a label of ours whose notes say "not proven" (carried, or taken from
a map). The `?` goes only when the address is in our labels with what was
seen when it was proven (step 4): a list saves the reading, not the
proving.

**Sony's library routines** (PlayStation) get their names by themselves:

```sh
tools/ramkit.py ghidra sotn --psyq
```

A game was linked with the PsyQ kit's libraries, whose code is the same in
every game. Signatures of it are at
[psx_psyq_signatures](https://github.com/lab313ru/psx_psyq_signatures): they
carry no license, so they are cloned beside the repository, to
`../toolchain/psyq-signatures` (or `$RAMKIT_PSYQ`), and nothing of them is in
it. In Symphony of the Night 421 of the boot program's 527 routines get a
name, in seconds; each has its `?`, as a list's. Only the program the disc
boots is named: in a stage's file the small signatures fit the game's own
routines. What it saves is reading the library, not the game.

**What it can't say.** It reads; it doesn't watch. An address reached
through a pointer, or counted from a table's start, isn't "written in the
code" and doesn't show: `uses` then finds nothing, or only the table's
start. Which routine really ran, on which frame, with what value: `who`,
below. The Dreamcast's C is read with the float mode games mostly
keep (single numbers, one at a time): a routine that switches it reads
oddly. And what a routine seems to do is still a reading: **prove it as
before,** in the game.

### A disc: who wrote it, as it runs

Once in a worktree: `scripts/build-cores.sh watch swanstation` for the
PlayStation (a minute), `watch flycast` for the Dreamcast (two). Each builds
that core for the harness, so that it tells every read and write of the
processor's and what the console's other chips put in memory, into
`build/watched/`; it is never shipped.

```sh
tools/ramkit.py who sotn play1 "hold RIGHT 60; tap START; wait 30" 800973F0 8003C9A4 --reads
```

```
8003C9A4  written by 800F3A00  sw v0,-0x365c(at)  (DRA.BIN)
    1 time, frame 71: 1 to 70
    called from 800E4C68 < 800E7B30 < 800E3D10 < 80011110 < 80010E9C
```

A second or two from a state (on the Dreamcast 2 to 3 seconds for each second
of play), where `uses` gave 20 places that could have written it. In brackets is **the file of the disc the instruction came from**:
parts of a program are loaded over each other, and the address alone doesn't
say which. "Packed on the disc" is code that isn't there as it is in memory:
ask `who` wrote the code's own address, as the game starts, and the routine
that unpacks it is the answer.

- **"Nothing did" can be believed.** In its usual, fast mode the core tells
  nothing, so a frame that ran in it stops the script (`FAILED`); and what
  the address holds is looked at after every frame: a change no instruction
  accounts for is said as such.
- **Watch the whole list** an address is in (`800BCA34,160`), not the one
  place that changed: a new item was first put at the list's end, and only
  then sorted to where it was seen ([the fourth control](mapping-control-4.md)).
- **It knows what ran, no more.** A weapon never fired isn't among those who
  write the count. Play the thing in more than one way.
- An address without a length is 4, 2 or 1 bytes, as its place allows. Work
  RAM only; `trace` and what ran are the Super Nintendo's so far.
- **Not every write is the processor's own.** DMA is named with its device (the
  disc drive, the sound chip, the controllers), and so is a store queue of the
  Dreamcast's: 32 bytes at once, by the `pref` that sends them. Everything one
  writes counts, so a value in the middle of a block a disc's read fills has
  an answer too.
- **It plays the same:** `ramkit.py watched sotn` compares the core built for
  the kit with the normal one, and then the core as it listens to all of
  memory with itself in the same mode, nobody listening. Not that mode (the
  core's interpreter) with the app's (its recompiler): the two aren't the
  same to the cycle, and work RAM differs in some frames while a disc loads.
  The watched Flycast is always in that mode, and on one thread: the normal
  one runs the game on a thread of its own, so no two runs of it are the same,
  while two of the watched one are, to the byte.

**Which instruction really does it: take it out.** A disc's program is in
memory, so `prove` can write to the code itself, and on the PlayStation an
instruction of four zeros does nothing:

```sh
tools/ramkit.py prove sotn build/ramkit/sotn/play1.state 800F20EC=00000000 \
  --after "hold RIGHT 90; wait 20; tap START; wait 120" -o build/ramkit/count.png
```

`uses` said that instruction writes the rooms explored. Taken out, the next
room is still marked and drawn, and the count stays: it is the one that
counts. A call taken out (its `jal`), and what the routine does is missing.
From a state, so the core reads the changed code, and again from another
place before "sure". (In a script of the harness's own, `poke ADDR 4
00000000`.) On the Dreamcast an instruction is two bytes, and `0009` does
nothing: `8C0C265C=0009`. So six answers of `who` were checked there, three in
Jet Grind Radio and three in Skies of Arcadia: each value stopped.

**The order for a disc's game:** reach play; find one number that's on
the screen with snapshots (step 3) and prove it (step 4); then read the
code around it with Ghidra (`uses`, then `code`) before searching for
anything else. On the PlayStation ask `who` first: it says which of the
places `uses` finds is the one. In Symphony of the Night the routine that counts a room
also gave the table of rooms seen, Alucard's square, the inverted castle's
bit and what draws the map. What a search found alone, what took Ghidra
and how long each was, question by question:
[the third control](mapping-control-3.md); and in a game nobody here had
looked at, with `who`: [the fourth](mapping-control-4.md), Silent Hill.

## A save's records

`sums A.srm B.srm sram+0000,143` finds how a record is checked, from two
different ones, and prints a line for its name's notes: `sums +8D = 5A5A - sum8
+00:+8D`. With it, `record FILE.srm NAME --set +0E=65 -o OUT.srm` makes a
changed save the game takes. `record A.srm B.srm NAME` shows where two differ.

## Getting somewhere

`reach` presses buttons at random from a state and goes on from the tries that
got furthest by an address:

```sh
tools/ramkit.py reach smw harness-yi2-start --up 7E0094,2 --also 7E0096,32 --cells 24 \
  --while 7E0100=14 7E0071=00 --until 7E1493=FF -o build/ramkit/goal
```

That beats Yoshi's Island 2 in two minutes. `--while` is what must stay true
(in the level, alive), and `--also` a second address that makes places
different (how high). It suits walking, jumping and hitting; a place that takes
a plan (a key, a way round) it doesn't find.

## The game's own art

`layer FILE.state 1 -o PIC.png` puts a whole background back together from its
table, `sprites FILE.state -o PIC.png` the sprites where they stand (`--list`:
each one's place in video memory). Both say how much of it the snapshot's
picture shows the same.

`tiles FILE.vram -o PIC.png` draws video memory. Super Nintendo: tiles of 2,
4 or 8 bits, in the 256 colours the console held at that moment (from the
state `snap` saved beside it) or a palette in the game's memory (`--pal
FILE.ram:ADDR`), every palette side by side unless one is chosen.
PlayStation: the whole of video memory in its own colours, or a part
(`--rect`) by a palette in it (`--clut X,Y`). The Dreamcast's core gives no
video memory.

## The self-test

`tools/ramkit.py test` checks the kit on made-up memory, and on a cartridge of
a few instructions of our own in the harness, in a few seconds
(`scripts/pr-check.sh` runs it; the watched cores' parts only where they're built,
and Ghidra's, 50 seconds on two made-up discs, where it's installed and the
branch changes it). The kit doesn't use a harness older than its sources: it
says which one is newer, and `make tools` builds it. `tools/ramkit.py selftest` checks it in the
owner's games, in half a minute: thirteen searches, eleven of them for
addresses RetroDS already reads in Super Metroid, Super Mario World, A Link
to the Past and Symphony of the Night, and four writes seen on the screen.
RetroDS reads nothing from a Dreamcast game's memory, so the two there are
the product number it reads from the disc, and a menu's cursor in Code:
Veronica that nobody had looked up. Run it when the kit changes.
