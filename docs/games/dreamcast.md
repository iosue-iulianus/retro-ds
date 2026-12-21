# Dreamcast games (Beta)

| | |
|---|---|
| Releases | Every Dreamcast game on a `.gdi` disc image; tested with Resident Evil Code: Veronica (USA, disc 1, `T1204N`), Sonic Adventure 2, Skies of Arcadia and NFL 2K1 (USA) |
| Game code | The product number in the disc's IP.BIN (the first sector of its data track: `src/disc.c`), `-2` and on for a disc after the first |
| Core | Flycast, at `scripts/build-cores.sh`'s pinned commit, with `scripts/cores/flycast-vmu.patch` (`retrods_vmu_screen`: the VMU's screen as the game writes it, read only). It draws with the graphics chip, in a context of its own (`src/emu_gl.c`) |
| Code | `src/game_dc.c` (the second screen), `src/retrodc_launch.c` (the start animation), `src/emu.c` and `src/emu_gl.c` (the core and its context) |
| Tests | `scripts/check-games.sh dc` (`tests/regress/dc.json`, each case naming the rules it checks; the state in `test-data/dreamcast/`), among them a fresh boot |
| Status | On the Dreamcast branch (#171), after RetroDS 2.0; not released |

What RetroDS does with Dreamcast games. Each rule is a promise; change the rule here first, then the code, then the tests. Rule numbers are never reused. The owner's decisions behind them, dated, are in `docs/DECISIONS.md`, The Dreamcast (#171).

Every Dreamcast game gets the same second screen: the console really had one, the VMU in the pad, 48 x 32 pixels where a game puts a health line, a play call or its logo. So it needs no mapping game by game.

## The games

**DC-1. In the list, on the top screen.** Every Dreamcast game in the Dreamcast folder (`dreamcast` beside the Super Nintendo's games) is listed by its title without the version (`Resident Evil - Code Veronica`). Started, it plays with Flycast inside RetroDS, on the top screen with the VMU below, as the console had the television above and the pad below, whatever screen the other games are on: a Dreamcast game's screen is a setting of its own (Game screen, `dc_game_screen`, on its pause menu's Screens page and the swap hotkey), the top until the player changes it.

**DC-2. The second screen is the game's VMU.** The VMU's 48 x 32 pixels, each drawn whole, exactly as the game writes them, in the VMU's own colours (dark pixels on its grey-green glass), and nothing else on the glass (the VMU's own icons, which no game uses, left out). Its glass is unlit until the game first draws on it: no name, no logo. At 1x it is the real VMU's size on the screen (37 mm across, by the screen's pixels per inch, each VMU pixel a whole number of screen pixels: 11 on the Duo's bottom screen); VMU size (`dc_vmu_size`) offers 1x, 2x and Largest.

**DC-3. The controller window.** Round the VMU, the pad it sat in (Controller window, `dc_controller`, on until the player says): the controller's face over the whole screen, the window with the VMU's face in it, the long line curving under the window from edge to edge and the Start triangle under it. Drawn from plain shapes, no picture shipped: a black pad in the dark theme, a white one in the light. Where a large VMU leaves no room, the window alone. Off: the VMU's glass alone on black. *(The owner's exception to Philosophy 3, Dec 19, 2026: written in `docs/DECISIONS.md`.)*

**DC-4. The game screen is the game.** The top screen is Flycast's picture, untouched: RetroDS draws nothing over it (Flycast's own VMU display on the picture is off). Its shape is the core's: 4:3, or 16:9 with Widescreen.

**DC-5. At the game's own speed.** One of RetroDS's frames is one of the console's (Flycast's Vblank Pacing): a game drawing 30 frames a second runs at its speed, not twice it, and its sound isn't thrown away.

## Starting a game

**DC-6. RetroDC's start animation.** A Dreamcast game started from the list (X, or Start on its page) first shows RetroDS's logo becoming RetroDC: the boxed DS winds in on itself, an orange dot with a white trail draws the two boxes, RETRO fills with orange, D, C and "beta" are written in. About 6.6 seconds, always on the top screen, with no sound; then the game starts there with no band. Game start animation Off: the band, as for any game.

## Settings

**DC-7. Flycast's options, for each game.** The pause menu's This game page (and the game page's Settings for this game) offers Picture resolution (640 x 480 to 1920 x 1440), Anisotropic filtering, Widescreen (Flycast's widening of what the game draws: glitches at the edges in some games), Cable (television or VGA) and Region, with VMU size and Controller window. Not offered: texture upscaling, frame skipping (the owner, Dec 19, 2026). A change reaches the core at its next frame.

## Saves and states

**DC-8. The game's VMU card, as the console's.** Each game has its own VMU card (Flycast's per-game VMU: `<product>.A1.bin` in the save folder), a raw 128 KB VMU image. RetroDS never changes its bytes: it is the same layout as a real VMU's or a VMU Pro's card, both ways (a save made in Flycast loaded in the game on a real Dreamcast, through a VMU Pro, and a save made there came back byte for byte: Dec 19, 2026).

**DC-9. States, but no run-ahead or rewind.** Save states work (about 36 MB each). Run-ahead stays off for Dreamcast games whatever the setting (a state costs more than a frame), and so do rewind and fast-forward's hotkeys (L2 and R2 are the pad's triggers): their rows are greyed on the pause menu and the game page.

**DC-10. Leaving the app and coming back.** On Android, leaving RetroDS mid-game (the home screen, another app) and coming back carries the game on where it was, with its picture and its VMU.
