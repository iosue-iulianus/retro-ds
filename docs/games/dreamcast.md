# Dreamcast games (Beta)

| | |
|---|---|
| Releases | Every Dreamcast game on a `.gdi` or `.chd` disc image; tested with Resident Evil Code: Veronica (USA, disc 1, `T1204N`), Sonic Adventure 2, Skies of Arcadia and NFL 2K1 (USA) |
| Game code | The product number in the disc's IP.BIN (the first sector of its data track, from the `.gdi`'s track file or the `.chd`: `src/disc.c`), `-2` and on for a disc after the first |
| Core | Flycast, at `scripts/build-cores.sh`'s pinned commit, with `scripts/cores/flycast-vmu.patch` (`retrods_vmu_screen`: the VMU's screen as the game writes it, read only) and `flycast-close.patch` (#209: it frees the memory it kept after a game closed). It draws with the graphics chip, in a context of its own (`src/emu_gl.c`) |
| Module | `dcModule`, the row at the end of `src/game_dc.c`, in `src/modules.c`'s table: the Dreamcast's default, every Dreamcast game's (a game with a second screen of its own would be a row beside it, inheriting the rest) |
| Code | `src/game_dc.c` (the second screen), `src/discset.c` (games on more than one disc), `src/retrodc_launch.c` (the start animation), `src/emu.c` and `src/emu_gl.c` (the core and its context) |
| Tests | `scripts/check-games.sh dc` (`tests/regress/dc.json`, each case naming the rules it checks; the state in `test-data/dreamcast/`), among them a fresh boot |
| Status | On the Dreamcast branch (#171), after RetroDS 2.0; not released |

What RetroDS does with Dreamcast games. Each rule is a promise; change the rule here first, then the code, then the tests. Rule numbers are never reused. The owner's decisions behind them, dated, are in `docs/DECISIONS.md`, The Dreamcast (#171).

Every Dreamcast game gets the same second screen: the console really had one, the VMU in the pad, 48 x 32 pixels where a game puts a health line, a play call or its logo. So it needs no mapping game by game.

## The games

**DC-1. In the list, on the top screen.** Every Dreamcast game in the Dreamcast games folder, a `.gdi` with its tracks or a `.chd` (a GD-ROM's, as chdman makes one from a `.gdi`; a PlayStation disc's `.chd` stays a PlayStation game: they're told apart by what's in the file, not its name or folder), is listed by its title without the version (`Resident Evil - Code Veronica`). Started, it plays with Flycast inside RetroDS, on the top screen with the VMU below, as the console had the television above and the pad below, whatever screen the other games are on: a Dreamcast game's screen is a setting of its own (Game screen, `dc_game_screen`, on its pause menu's Screens page and the swap hotkey), the top until the player changes it. The Dreamcast games folder is the one chosen in Settings > System > Folders or the setup's Your games (`rom_dir_dc`, subfolders too); with none chosen, a `dreamcast` folder beside the Super Nintendo games' folder. It goes by its own setting, whatever the other systems' folders are (#196).

**DC-2. The second screen is the game's VMU.** The VMU's 48 x 32 pixels, each drawn whole, exactly as the game writes them, in the VMU's own colours (dark pixels on its grey-green glass), and nothing else on the glass (the VMU's own icons, which no game uses, left out). Its glass is unlit until the game first draws on it: no name, no logo. At 1x it is the real VMU's size on the screen (37 mm across, by the screen's pixels per inch, each VMU pixel a whole number of screen pixels: 11 on the Duo's bottom screen); VMU size (`dc_vmu_size`) offers 1x, 2x and Largest.

**DC-3. The controller window.** Round the VMU, the pad it sat in (Controller window, `dc_controller`, on until the player says): the controller's face over the whole screen, the window with the VMU's face in it, the long line curving under the window from edge to edge and the Start triangle under it. Drawn from plain shapes, no picture shipped: a black pad in the dark theme, a white one in the light. Where a large VMU leaves no room, the window alone. Off: the VMU's glass alone on black. *(The owner's exception to Philosophy 3, Dec 19, 2026: written in `docs/DECISIONS.md`.)*

**DC-4. The game screen is the game.** The top screen is Flycast's picture, untouched: RetroDS draws nothing over it (Flycast's own VMU display on the picture is off). Its shape is the core's: 4:3, or 16:9 with Widescreen.

**DC-5. At the game's own speed.** One of RetroDS's frames is one of the console's (Flycast's Vblank Pacing): a game drawing 30 frames a second runs at its speed, not twice it, and its sound isn't thrown away.

## Starting a game

**DC-6. RetroDC's start animation.** A Dreamcast game started from the list (X, or Start on its page) first shows RetroDS's logo becoming RetroDC: the boxed DS winds in on itself, an orange dot with a white trail draws the two boxes, RETRO fills with orange, D, C and "beta" are written in. About 6.6 seconds, always on the top screen, with no sound; then the game starts there with no band. Game start animation Off: the band, as for any game.

## Settings

**DC-7. Flycast's options, for each game.** The pause menu's This game page (and the game page's Settings for this game) offers Picture resolution (640 x 480 to 1920 x 1440), Anisotropic filtering, Widescreen (Flycast's widening of what the game draws: glitches at the edges in some games), Cable (television or VGA) and Region, with VMU size and Controller window. Not offered: texture upscaling, frame skipping (the owner, Dec 19, 2026). A change reaches the core at its next frame.

## Saves and states

**DC-8. The game's VMU card, as the console's.** Each game has its own VMU card (Flycast's per-game VMU: `<product>.A1.bin` in the save folder), a raw 128 KB VMU image, the same layout as a real VMU's or a VMU Pro's card, both ways (a save made in Flycast loaded in the game on a real Dreamcast, through a VMU Pro, and a save made there came back byte for byte: Dec 19, 2026). A save's bytes never change: copying or deleting a save on the VMU cards page (DC-11) changes only the card's directory and block table, as the console's file manager does (a save copied there gave the card a Dreamcast wrote, byte for byte).

**DC-9. States, but no run-ahead or rewind.** Save states work (about 36 MB each). Run-ahead stays off for Dreamcast games whatever the setting (a state costs more than a frame), and so do rewind and fast-forward's hotkeys (L2 and R2 are the pad's triggers): their rows are greyed on the pause menu and the game page.

**DC-10. Leaving the app and coming back.** On Android, leaving RetroDS mid-game (the home screen, another app) and coming back carries the game on where it was, with its picture and its VMU.

**DC-14. A `.gdi` made into a `.chd` is the same game.** The `.chd` of a disc has the `.gdi`'s product number, so the game keeps its VMU card and its saves (DC-8), whatever the file is called: the card is looked for where saves are kept, beside the disc unless a Saves folder is chosen, so a `.chd` put in another folder than its `.gdi` was in needs the card (`<product>.A1.bin`) moved with it. With the `.gdi`'s file name, it keeps its states, its automatic state and its own settings too (they go by the file's name, as every game's): a game closed on the `.gdi` picks up where it was from the `.chd`, and a state saved with either loads with the other (#195).

## Games on more than one disc (#259)

**DC-15. One game in the list.** Discs with the same product number, each another disc of the same count by its own header ("GD-ROM1/2", "GD-ROM2/2"), are one game, wherever they are in the Dreamcast games folder and whatever their files are called: one entry, one page, one set of states and settings, under the name of its first disc that's there. No playlist file. A Japanese game and its English patch (the same number, both disc 1 of 1), and the same disc twice (`.gdi` and `.chd`), stay games of their own. A player who has only a later disc has the game too.

**DC-16. Change disc.** The pause menu's Game page has Change disc under Restart game, for a game on more than one disc: it names the disc that's in, and asks first ("Put in Disc 2?"; with more than two, left and right pick which). The drive opens, the disc goes in and the drive closes, about a tenth of a second: a game that asked for the disc goes on, in its own time and with its own words ("This is not Disc 1."). A game that didn't ask does what it does on the console when its lid is opened: it leaves, and here it starts again from the disc that's in. So the moment before is kept, and Undo ("Undo disc change") goes back to it, with the disc that was in. When the other discs aren't in the folder the row is grey and says so. RetroDS adds nothing to the game's own screen that asks for a disc.

**DC-17. One VMU card for the set.** All its discs use one card (DC-8), as on the console, wherever the discs are. Where each disc's folder has a card already, the one with saves is used; where two have saves, RetroDS asks once ("Choose VMU card"), before the game starts, which card the game uses, with how many saves each has and the newest one's date. Neither is moved, changed or deleted by it. The VMU cards page shows both cards of such a game, a tab each: a save can be copied from one to the other, and the other card used instead.

**DC-18. The right disc goes in by itself.** A state says which disc was in when it was saved: loading it (Continue too) puts that disc in. With no state to go on from, a game starts with the disc that was in when it was last played, as one left in the console's drive. States saved under a later disc's own name (before its set was one game, or before its first disc was there) come over into the game's free slots, keeping their number when it's free; none is ever replaced. The newer of two quit saves is the one Continue uses, the other gets a slot. With no slot free, a state stays as it is, and RetroDS says so once. A later disc's own settings fill in what the first disc's don't say; its file is left as it is.

**DC-19. Resident Evil 2 is two games under one number.** Its headers are an ordinary set's, but Leon's disc and Claire's each start a game of their own (known by the product number: `T1205N`, the US release). It's one game in the list. Starting it, Continue too, asks Leon or Claire ("Choose disc": the list's name for the game can be its whole file name), the one played last already chosen, with when each was last saved. Each keeps states of their own, the quit save too; the VMU card and the settings are shared. No Change disc: close the game and choose the other.

**DC-20. The card as it was, kept before a state's.** A state holds the VMU card as it was when it was saved, and one loaded in the middle of a game brings that card back; the game's next save then writes it whole over the card's file. So before such a load, the card's file is copied to the sync's backups (`<state_dir>/vmu-sync/backups`, DC-12), unless a copy of it is there already. (A state loaded as the game starts doesn't: the card's file counts.)

**DC-21. The console shows the disc that's in.** Each disc of a set has its own printed picture, kept by the disc's own code (`RetroDS/art/dreamcast/T1204N-2`). The console a game starts in (#267) gets the disc the game starts with (DC-18), and at the closing the one that's in then comes out. In Resident Evil 2, Leon's or Claire's.

## VMU cards and the VMU Pro (#175)

**DC-11. The VMU cards page.** A Dreamcast game's page has a **VMU card** key (and Settings > Integrations > VMU Pro has **VMU cards**): the game's card on the Duo as a grid on the left, its card on an 8BitMods VMU Pro on the right, each save as the Dreamcast's file manager shows it (its own icon from its header, its blocks at its corner; on the other screen its description, file name, date and blocks). L1 and R1 change the game; a VMU Pro card's channels are tabs. A on a save: Copy or Move it to the other side, or Delete it (asked first). Only the Dreamcast games in RetroDS's list are shown.

**DC-12. The sync.** Sync copies each game's card whole, the way the arrow between its grids shows: what changed on one side since the last sync goes to the other; a card on one side only, or a blank card, is copied over; where both changed, or both have saves never synced, or one side's saves were deleted since, it asks (Keep the Duo's, Keep the VMU Pro's, or Not now; for a deletion, Bring it back is the key chosen first). Whatever a sync or the page replaces is backed up first in `<state_dir>/vmu-sync/backups` (the newest 5 of each card), and nothing is replaced when the backup can't be written; the last syncs are kept in `<state_dir>/vmu-sync/records.txt`.

**DC-13. RetroDS Sync, on the VMU Pro.** The VMU Pro's side is an app of RetroDS's (`tools/vmupro-link/`, `APP=sync tools/vmupro-link/build.sh`): put `retrods-sync.vmupack` in the SD card's `apps` folder, open it, on the same Wi-Fi as the Duo. It shows its address (from a connection to 1.1.1.1, nothing sent; the last one seen without internet), and RetroDS finds it on the network or at the address typed in Settings > Integrations > VMU Pro. It reads and writes only the per-game cards, `Dreamcast/<id>/<id>-<channel>.vmu`, the id as openMenu sends it (its GD MENU Card Manager's rule: the product number without dashes, letters and digits, at most 10, its corrections of a few discs). Hold B half a second to leave.
