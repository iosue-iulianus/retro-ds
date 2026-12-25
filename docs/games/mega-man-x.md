# Mega Man X

| | |
|---|---|
| Releases | USA 1.0 and 1.1 (Rev 1), both on this page. Europe and Japan are other ROMs: not handled |
| Dumps | `1033EBA4` "Mega Man X (USA)"; `DED53C64` "Mega Man X (USA) (Rev 1)" (1.5 MB, no battery RAM: the game has passwords) |
| Module | `mmxModule`, the row at the end of `src/game_mmx.c` |
| Code | `src/mmx.c` (the cartridge's art, the page laid out, the game's memory read), `src/game_mmx.c` (a play session, the taps) |
| Tests | `scripts/check-games.sh mmx` (`tests/regress/mmx.json`, each case naming the rules it checks; the states in `test-data/mega-man-x/`); the harness's `mmx` commands (`tools/harness_mmx.c`) |
| Status | Rules agreed with the owner Dec 24 and 25, 2026 (#243, #247) |

What RetroDS does with this game. Each rule is a promise; change the rule here first, then the code, then the tests. Rule numbers are never reused: a dropped rule stays, marked *retired*.

*The owner's decisions, Dec 24, 2026, from mockups (`ui-mockups/mmx-second-screen/`, beside the repository): the game's own arrangement, every part bigger; the weapons not in use as dark as the game makes them; the Escape Unit kept, to look at; at the stage select, what the next stage starts with.*

*A second round, Dec 25, 2026 (`round-2.html` there): at the stage select a page of the eight stages instead, a grid with names; what's missing as a dark shape once that stage's boss is beaten; a Sub Tank by two taps; the skull of the boss's health bar as the mark of his weakness.*

## Rules

**MMX-1. The second screen follows the game by itself.** In a stage, the weapons screen (MMX-2). At the stage select, the stage page (MMX-12). Everywhere else, the logo (MMX-7). There are no tabs. While the game loads, the last picture stays until the next is ready.

**MMX-2. The weapons screen, always in view.** The game's own, the one START brings up, laid out as the game has it with every part bigger, so that a finger can hit a weapon:

- **Above, the weapons,** in two columns: the X.Buster, Homing Torpedo, Chameleon Sting, Rolling Shield and Fire Wave; Storm Tornado, Electric Spark, Boomerang Cutter, Shotgun Ice and the Escape Unit. Each is its icon, the game's own short name and its energy.
- **Below,** the Sub Tanks and how full each is; X with his health; the lives.

Everything on it is what the game has at that moment, and changes as the game changes it. It stays while the game is paused and while somebody talks.

**MMX-3. The weapon in use is lit,** the others are darker, by as much as the game darkens them. X wears the armor he has and takes the color of the weapon in use.

**MMX-4. A weapon not earned yet isn't shown.** Its place stays empty, as in the game, so that each weapon is always in the same spot. The same for a Sub Tank not found.

**MMX-5. A tap on a weapon switches straight to it,** without going through the ones between (the owner, Dec 25, 2026), and the game makes the switch: its colors, its sound, its energy bar.

- **Both Select L and Select R for the X.Buster,** as the game has it; one of them for a weapon beside the one in use. Only presses, of the buttons the player gave them in the game's Option Mode.
- **For one further away,** RetroDS puts the game on the weapon beside it (one byte, MMX-10) and presses once, before the same frame. If the game doesn't take the press, the byte is put back at the end of that frame, so the weapon between is never the one in use. No shot leaves in that frame: a charged one the player lets go of goes first, a new press comes a frame later.
- **Where that can't be** (only one of the two buttons set, and the X.Buster in the way), it goes there a press at a time.

- **The game doesn't switch while one of X's shots is on the screen.** A tap waits for it to go, a second at most, then does nothing.
- **A tap does nothing** while the game's own weapons screen is up, while somebody talks or the game moves X itself, once the boss is beaten, when X is lost, or at the stage select. The game doesn't switch there either.
- **Another tap** on the way takes the first one's place.
- The Escape Unit and X are to look at: a tap on them does nothing. The Sub Tanks: MMX-13.
- With both Select L and Select R set to no button, a tap does nothing. With one of them, it goes round that way where it has to.

**MMX-6.** *Retired (Dec 25, 2026): at the stage select, the weapons screen with what the next stage starts with. The stage page (MMX-12) is there instead.*

**MMX-7. The logo everywhere else.** It is the title screen's, from the cartridge. Shown at the title, the options, the passwords, a boss's introduction, the screen for a new weapon, the game over, the ending and the credits.

**MMX-8. The game's screen stays as it is,** its health and weapon bars too.

**MMX-9. The look.** Everything is the game's own art and lettering at whole-pixel sizes. The frame is made of its own repeating pieces, so it fills the screen it's on, the wide top ones and the lower ones of the Duo and the Thor. The player's Shader is over the page as it is over the game.

**MMX-10. What's written, and only for a tap.** Through `emu_apply`, which writes nowhere else.

- **The weapon in use** (`weapon`, `7E0BDB`, one byte), for a tap on a weapon more than one press away (MMX-5), only when the game would switch in that frame, and never the X.Buster's number: with that one in place the game would take the fourth Sub Tank's byte for its energy.
- **For the second tap on a Sub Tank** (MMX-13): one of the game's own health capsules, in a free place among its items (`7E1628` to `7E1927`), as the game's own code drops one, already picked up; how much it holds; and the four Sub Tanks (`7E1F83` to `7E1F86`), as the game leaves them when one is used. X's health is never written: the game's own code fills it.

Everything else a tap does is the game's own buttons (MMX-5). What it remembers itself, which weaknesses were found (MMX-14), is in its own part of a save state.

**MMX-11. The same in 1.0 and 1.1.** The same moment gives the same page in both.

**MMX-12. The stage page, at the stage select.** The eight stages in two rows of four: Octopus, Penguin, Mammoth, Kuwanger; Chameleon, Mandrill, Eagle, Armadillo. Each is its boss's portrait from the stage select, his name, and what was found in his stage: its Heart Tank, its Sub Tank, its piece of X's armor.

- **A boss who's beaten is darker,** by as much as the game darkens him.
- **What wasn't found is a dark shape, once that stage's boss is beaten.** Before that, only what was found shows, and nothing tells that there's more.
- **Which stage has what is the cartridge's:** a Heart Tank each, a Sub Tank in four, armor in four. The secret in Armored Armadillo's stage isn't one of them, and the page gives no hint of it.
- It's to look at: a tap does nothing. The stage is chosen with the pad, as ever.

**MMX-13. Two taps on a Sub Tank use it, right there.** The first asks, the second uses it. The game's weapons screen doesn't open.

- **The first tap says what the second does.** The tank lights up, as the game lights the one its cursor is on; the words under the tanks, SUB.T, become USE?; and X's health bar on the page blinks up to where this tank would fill it. There's no standing hint: after one time the player knows.
- **It stops asking** after three seconds, with a tap anywhere else (on a weapon, that weapon too: MMX-5), or when the tank can't be used any more. A tap on another tank asks about that one.
- **The second tap** fills X's health the way a health capsule does, by the game's own code: everything stands still, his health goes up one at a time with the game's sound, and it goes on where it was. Fifteen a second.
- **X stays in view.** Hit a moment ago he blinks, and the game would stand still with him gone half the time (a real capsule does that): it begins a frame later then.
- **How much is as on the game's weapons screen:** one for each part of the tank, two when X has 9 health or less, never past his most. The tank is empty then, however little he needed, and still his; the ones after it with something in them move up.
- **Nothing asks, and nothing is used,** when the tank is empty, X's health is full, or the game wouldn't open its weapons screen: a scene, the boss beaten, X lost, or the screen up already; nor while the game stands still for something else.
- Each tank is tapped anywhere in its quarter of the panel.
- If the game doesn't take it, the capsule is taken away again and the tank stays as it was.

**MMX-14. A boss's weakness, once the player has found it.** When a weapon hits a boss that hurts him more than any other does, a skull, the one on his health bar, comes up beside that weapon, and is there whenever X fights him. Nothing shows before: not which weapon it is, nor that there is one.

- Charged or not, it counts. The X.Buster is never a weakness.
- Which weapon hurts him most is the cartridge's own table.
- It's remembered until the game is closed, and in save states. A state from before doesn't take it away.

**MMX-15. The game above.** Until the player picks a screen for it (Screens > Game screen), this game is on the top screen and its second screen below, on every device, as Final Fantasy VI (FF6-6; the owner, Dec 25, 2026). The pages are laid out for the lower screens first, and for the wide top ones.

## Exceptions

- **MMX-10 (`docs/DECISIONS.md`, press rather than write): the weapon's byte,** the owner's word of Dec 25, 2026: pressing through the weapons between was slow to see.
- **MMX-10, MMX-13: a Sub Tank by a health capsule.** *Not agreed yet, to be asked before the pull request.* The owner's word of Dec 25, 2026, was for writing X's health and the tank's energy, since the weapons screen opening and its cursor going to the tank was slow to see. A capsule put among the game's items is another write than that: it leaves X's health alone, and the filling is the game's own.
- **MMX-13 (Philosophy 3): USE? and the blinking bar.** The game asks nothing. The letters and their color are the ones its people talk in.
- **MMX-2 (Philosophy 3): the game's arrangement, bigger.** The frame is wider and taller than the game's, and the parts are drawn larger than it: laid out for touch.
- **MMX-12 (Philosophy 3): the stage page.** The game never says what a stage holds. All its pieces are the game's own art and letters.
- **MMX-12 (Philosophy 3): the dark shapes** for what wasn't found.
- **MMX-14 (Philosophy 3): the skull beside a weapon.** The game shows no weakness.

## How it's found (host)

How it's written: `mmx_write_ranges: $0BDB`, one byte; `$1628`, the game's 16 items of 30 (hex) bytes; `$1F83`, the 4 Sub Tanks; by `emu_apply` alone.

The memory, and how each address was proven, is in `tools/labels/DED53C64.txt` (1.1) and `1033EBA4.txt` (1.0), the same in both. What the page uses: `mode`, `game_step`, `stage_step`, `ending` (what is up), `weapon`, `weapon_energy`, `escape_unit`, `sub_tanks`, `lives`, `health`, `health_max`, `upgrades`, `heart_tanks`; `boss_slot`, `last_shot`; and for a tap `shots`, `x_state`, `stage_cleared`, `scene`, `menu_open`, `buttons`.

**The switch** is the code at `8199D3`: R goes on to the next weapon owned and from the last to the X.Buster, L back, both together straight to the X.Buster. It does nothing with a shot on the screen, in a scene, with the stage cleared, or with X in states 18 or 42 (hex).

**A health capsule** is the game's item 2 (its code: `82E342` in 1.1). An enemy drops one with `84A35A` and `84A3D2`: the first free of 16 places from `7E1628`, 30 (hex) bytes each; then its number at +0A, big (0) or small (1) at +0B, its place at +05 and +08, and 1 at +00. X touching it puts 6 at +02 and 0 at +03, and from there it's `82E4D5`: stop everything (`7E1F13` to `7E1F19`, X's state 18), then every 4 frames one more health with sound 0C, as many times as +27 says (8 or 2) or till X is full; let go; free the place. RetroDS makes one at that point (+01 2, +02 6, +03 0) where X stands, so it's never drawn, and once the game has begun it, puts what the tank gives at +27. In the game's weapons screen a tank gives 1 a step or 2 (`80C6D3`): 2 when the byte at `7E1F83` plus X's health less 10 ends in E or F. It looks meant for the tank's own byte, so that a full one gives double; as it is, X's health decides: 9 or less reads past the memory, where the console answers 1F, so always 2; more, a tank's or a weapon's byte, nearly always 1. Then the tanks after it move up (`80CDA1`).

**In the cartridge** (Dec 24, 2026): the same bytes at the same addresses in both versions.

- **Packed graphics:** the table at `86F6F7`, 5 bytes a set: its size, its place. Eight bytes at a time: a byte of flags, a byte to repeat, then a byte for each flag set. 169 sets, all the same in both versions.
- **The weapons screen:** set 52 its tiles (video memory `2200`), set 7F the frame's table (32 x 32), the colors at `85DEE0` (eight palettes).
- **The names** by the pointers at `86A116` (where, from, how long), the icons' first tiles at `86A10D`, the X.Buster's name at `858000`. The Escape Unit is the ninth of each.
- **Bars:** two pixels a unit, tiles `83` (none) to `87` (four). The health bar's end is `99` to `9D` when the cap isn't a multiple of four.
- **A Sub Tank:** tile `89` and up over `92` and up, each with its mirror; the lower half fills first (6), then the upper (8). The game stops at the first one not found.
- **X:** tiles from `AE8000`, not packed; his colors by the weapon, the pointers at `868233`.
- **What isn't chosen** is 8 of the 31 steps darker in each color.
- **The stage select:** set 37 its tiles, set 3E its table, the colors at `85DA20`. A portrait is 42 x 41, partly behind the frame; what's see-through in it is the color at `85DA5E`. Beaten, it's 8 steps darker.
- **What a stage holds:** its list of objects, by the pointers at `8582C2`: a column, then its records of 7 bytes (kind, height, number, its own bit, place; 80 in the last byte ends the column); the same column twice ends the list. Kind 0, number 0B is a Heart Tank, 05 a Sub Tank. The armor by stage at `86D362`, its bit at `86D3D5`.
- **The items' pictures:** the Heart Tank in set 36 (tiles 4 to 7), the Sub Tank in set 8C, the skull in set 0A (tile 2A); the colors at `85BC60` and `85B7C0`.
- **Damage:** the table at `86EF37`, a pointer for each kind of enemy (its byte 28), then a byte a shot: 07 to 0E the weapons, 10 to 17 the same charged. Each of the eight bosses has one weapon that takes 3, and 0 or 1 from the rest.
- **The title:** set 13 its tiles, set 14 the front layer's table, `ACCCA0` the back one's, the colors at `85D480`; the registered mark is in set 0F.

## Not seen yet

- The scenes between Sigma's end and the credits (the credits, and his last words after them, were: the logo).
