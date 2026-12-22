# Mapping a game

How to find where a game keeps what a second screen shows (its lives, its
items, its map), when nobody has written that down: find it, prove it, name
it. The tool is `tools/ramkit.py` (issue #46), over snapshots of memory the
harness takes, for the Super Nintendo, the PlayStation and the Dreamcast.
`tools/ramkit.py --help` has every command.

It ends with a list of proven addresses, which is where
[Adding or changing a game](ARCHITECTURE.md#adding-or-changing-a-game)
begins: what the game's module reads. What the values mean, and which code
uses them, is the kit's second part (#213).

## The rules

- **The kit writes to a game in the harness only.** In the app, every
  write is the player's choice and goes through `emu_apply`.
- **The states and saves are the kit's own,** made in the harness, never a
  player's.
- **Nothing it makes goes in the repository:** memory, pictures and states
  are the game's. It refuses to write them there (`build/` is fine).
  `tools/labels/` holds addresses, names and how each was proven.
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

## The game's own art

`tiles FILE.vram -o PIC.png` draws video memory. Super Nintendo: tiles of 2,
4 or 8 bits, in the 256 colours the console held at that moment (from the
state `snap` saved beside it) or a palette in the game's memory (`--pal
FILE.ram:ADDR`), every palette side by side unless one is chosen.
PlayStation: the whole of video memory in its own colours, or a part
(`--rect`) by a palette in it (`--clut X,Y`). The Dreamcast's core gives no
video memory.

## The self-test

`tools/ramkit.py test` checks the kit on made-up memory, in a second
(`scripts/pr-check.sh` runs it). `tools/ramkit.py selftest` checks it in the
owner's games, in half a minute: thirteen searches, eleven of them for
addresses RetroDS already reads in Super Metroid, Super Mario World, A Link
to the Past and Symphony of the Night, and four writes seen on the screen.
RetroDS reads nothing from a Dreamcast game's memory, so the two there are
the product number it reads from the disc, and a menu's cursor in Code:
Veronica that nobody had looked up. Run it when the kit changes.
