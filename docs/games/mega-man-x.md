# Mega Man X

| | |
|---|---|
| Releases | USA 1.0 and 1.1 (Rev 1), both on this page. Europe and Japan are other ROMs: not handled |
| Dumps | `1033EBA4` "Mega Man X (USA)"; `DED53C64` "Mega Man X (USA) (Rev 1)" (1.5 MB, no battery RAM: the game has passwords) |
| Module | `mmxModule`, the row at the end of `src/game_mmx.c` |
| Code | `src/mmx.c` (the cartridge's art, the page laid out, the game's memory read), `src/game_mmx.c` (a play session, the taps) |
| Tests | `scripts/check-games.sh mmx` (`tests/regress/mmx.json`, each case naming the rules it checks; the states in `test-data/mega-man-x/`); the harness's `mmx` commands (`tools/harness_mmx.c`) |
| Status | Rules agreed with the owner Dec 24, 2026; built the same day (#243); run on the Duo by a script, not played there yet |

What RetroDS does with this game. Each rule is a promise; change the rule here first, then the code, then the tests. Rule numbers are never reused: a dropped rule stays, marked *retired*.

*The owner's decisions, Dec 24, 2026, from mockups (`ui-mockups/mmx-second-screen/`, beside the repository): the game's own arrangement, every part bigger; the weapons not in use as dark as the game makes them; the Escape Unit kept, to look at; at the stage select, what the next stage starts with.*

## Rules

**MMX-1. The second screen follows the game by itself.** In a stage, and at the stage select, the weapons screen (MMX-2). Everywhere else, the logo (MMX-7). There are no tabs. While the game loads, the last picture stays until the next is ready.

**MMX-2. The weapons screen, always in view.** The game's own, the one START brings up, laid out as the game has it with every part bigger, so that a finger can hit a weapon:

- **Above, the weapons,** in two columns: the X.Buster, Homing Torpedo, Chameleon Sting, Rolling Shield and Fire Wave; Storm Tornado, Electric Spark, Boomerang Cutter, Shotgun Ice and the Escape Unit. Each is its icon, the game's own short name and its energy.
- **Below,** the Sub Tanks and how full each is; X with his health; the lives.

Everything on it is what the game has at that moment, and changes as the game changes it. It stays while the game is paused and while somebody talks.

**MMX-3. The weapon in use is lit,** the others are darker, by as much as the game darkens them. X wears the armor he has and takes the color of the weapon in use.

**MMX-4. A weapon not earned yet isn't shown.** Its place stays empty, as in the game, so that each weapon is always in the same spot. The same for a Sub Tank not found.

**MMX-5. A tap on a weapon switches to it,** with the game's own buttons: Select L or Select R, whichever is fewer presses away, both together for the X.Buster, until that weapon is the one in use. RetroDS presses the buttons the player gave them in the game's Option Mode. A press is made only when the one before it has been seen to work.

- **The game doesn't switch while one of X's shots is on the screen.** A tap waits for it to go, a second at most, then does nothing.
- **A tap does nothing** while the game's own weapons screen is up, while somebody talks or the game moves X itself, once the boss is beaten, when X is lost, or at the stage select. The game doesn't switch there either.
- **Another tap** on the way takes the first one's place.
- The Escape Unit, the Sub Tanks and X are to look at: a tap on them does nothing.
- With both Select L and Select R set to no button, a tap does nothing. With one of them, it goes round that way.

**MMX-6. At the stage select, what the next stage starts with:** every weapon earned, full, the X.Buster lit, X at full health. The game fills them as a stage starts; until then its memory has what the last stage left, or nothing after a password. The Sub Tanks and the lives are as they are.

**MMX-7. The logo everywhere else.** It is the title screen's, from the cartridge. Shown at the title, the options, the passwords, a boss's introduction, the screen for a new weapon, the game over, the ending and the credits.

**MMX-8. The game's screen stays as it is,** its health and weapon bars too.

**MMX-9. The look.** Everything is the game's own art and lettering at whole-pixel sizes. The frame is made of its own repeating pieces, so it fills the screen it's on, the wide top ones and the lower ones of the Duo and the Thor. The player's Shader is over the page as it is over the game.

**MMX-10. Nothing written.** RetroDS writes nothing to this game's memory: a tap presses buttons (MMX-5). It keeps no record of its own.

**MMX-11. The same in 1.0 and 1.1.** The same moment gives the same page in both.

## Exceptions

- **MMX-2 (Philosophy 3): the game's arrangement, bigger.** The frame is wider and taller than the game's, and the parts are drawn larger than it: laid out for touch.
- **MMX-6 (Philosophy 3): the weapons screen at the stage select.** The game has none there.

Left out, each the owner's to decide later: using a Sub Tank by touch, a mark for the boss's weakness, a list of the Heart Tanks (the last two are screens the game doesn't have).

## How it's found (host)

The memory, and how each address was proven, is in `tools/labels/DED53C64.txt` (1.1) and `1033EBA4.txt` (1.0), the same in both. What the page uses: `mode`, `game_step`, `stage_step`, `ending` (what is up), `weapon`, `weapon_energy`, `escape_unit`, `sub_tanks`, `lives`, `health`, `health_max`, `upgrades`; and for a tap `shots`, `x_state`, `stage_cleared`, `scene`, `menu_open`, `buttons`.

**The switch** is the code at `8199D3`: R goes on to the next weapon owned and from the last to the X.Buster, L back, both together straight to the X.Buster. It does nothing with a shot on the screen, in a scene, with the stage cleared, or with X in states 18 or 42 (hex).

**In the cartridge** (Dec 24, 2026): the same bytes at the same addresses in both versions.

- **Packed graphics:** the table at `86F6F7`, 5 bytes a set: its size, its place. Eight bytes at a time: a byte of flags, a byte to repeat, then a byte for each flag set. 169 sets, all the same in both versions.
- **The weapons screen:** set 52 its tiles (video memory `2200`), set 7F the frame's table (32 x 32), the colors at `85DEE0` (eight palettes).
- **The names** by the pointers at `86A116` (where, from, how long), the icons' first tiles at `86A10D`, the X.Buster's name at `858000`. The Escape Unit is the ninth of each.
- **Bars:** two pixels a unit, tiles `83` (none) to `87` (four). The health bar's end is `99` to `9D` when the cap isn't a multiple of four.
- **A Sub Tank:** tile `89` and up over `92` and up, each with its mirror; the lower half fills first (6), then the upper (8). The game stops at the first one not found.
- **X:** tiles from `AE8000`, not packed; his colors by the weapon, the pointers at `868233`.
- **What isn't chosen** is 8 of the 31 steps darker in each color.
- **The title:** set 13 its tiles, set 14 the front layer's table, `ACCCA0` the back one's, the colors at `85D480`; the registered mark is in set 0F.

## Not seen yet

- The scenes between Sigma's end and the credits (the credits, and his last words after them, were: the logo).
