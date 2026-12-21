# Super Metroid

| | |
|---|---|
| Releases | Japan and USA (one ROM) |
| Dumps | `D63ED5F8` "Super Metroid (Japan, USA) (En,Ja)" (tested) |
| Module | `smModule`, the row at the end of `src/game_sm.c` (the second screen in a play session), in `src/modules.c`'s table. `src/smmap.c` draws the map and the SAMUS page from the cartridge and the RAM; `smCapture` (`src/profiles.c`) has the hide rectangles (SM-6) and the capture's settings from before SM-8 |
| Tests | `scripts/check-games.sh sm` (`tests/regress/sm.json`: 10 cases, each naming the rules it checks; the states in `test-data/super-metroid/`); the harness's `smmap` and `smtoggle` |
| Status | Shipped in v1.0.0 (Nov 25, 2026); on the Duo since |

What RetroDS does with this game. Each rule is a promise the module keeps. Change a rule here first when the behaviour is meant to change, then the code, then the tests. Rule numbers are never reused: a dropped rule stays, marked *retired*.

Every game also follows the general rules GBA DS set out (`docs/reference/gba/README.md`, GEN-1 to GEN-13), read with SNES sizes: the second screen is a 256x224 picture.

## Rules

**SM-1. Map during play.** *Retired Nov 22, 2026: SM-8 draws the map instead of capturing it.* (While Samus is being played anywhere but Ceres Station, the second screen showed the pause screen's map, captured on the hidden copy every `map_interval` frames and soon after each new room.)

**SM-2. The map and its plates.** What's shown is the map in its frame, with the area's name above it and the row of plates below it, changed for touch (SM-7). The energy row above the frame is left out.

**SM-3. Last good map stays.** Where the game isn't being played (a cutscene, the game over screen, the ending) or Samus is on Ceres Station, the last map shown stays up.

**SM-4. Logo before the first map.** Until the map is first shown, and at the title screen, the intro, the file select and the options, the second screen shows the logo, taken from the title screen: its lettering alone (the game's own main screen layers, `$7E0069`, set to sprites only, `$10`, for the frame taken, on the copy that takes it, never the one played), the black round it trimmed (one pixel of outline kept), on black. *(Nov 22, 2026: until then the room and grid behind the lettering came with it.)*

**SM-5. A still map.** *Retired Nov 22, 2026: the drawn map (SM-8) blinks as the game's does.* (The map was shown still, each part that blinks on the pause screen (Samus's marker, the scroll arrows, the plates) at its brightest. *(Until Nov 21, 2026's test builds the marker blinked, but the recorded loop was shorter than the game's cycles, 24 and 54 frames, and everything that blinks pulsed too fast.)*)

**SM-6. No mini-map on the game screen.** While the second screen shows the map and Samus is played (going through doors and pausing included), the mini-map in the energy bar's top right corner is covered in black: the second screen's map makes it pointless. The cover is the mini-map's own box (x 208 to 248, y 6 to 30) and nothing more: at Pixel Perfect exactly its pixels; at 4:3, where the picture is smoothed between whole sizes, the screen pixels whose middles are in the box and, on a side where the smoothing carries some of the mini-map one screen pixel further, that pixel too (so no faint outline of its grid is left round the cover; on the Duo's bottom screen none of that is play area). *(Until Dec 9, 2026 the cover was 2 pixels bigger each way and 4 to the right, and its last line was the play area's first.)* Ceres Station, which has no map on the second screen, keeps it. Only what's shown changes: the game, its screenshots and states are as the game draws them. *Exception to "the live game's picture isn't changed" (the owner's choice, Nov 21, 2026).* *With Run-ahead (#135) the cover is where it is with it off: the box doesn't move, so the picture run ahead needs no other place for it (`sm-run-ahead-cover`).*

**SM-7. Touch on the map.** The map rests where SM-9 puts it. A drag on the second screen moves it with the finger, smoothly, at the screen's own refresh rate, as far as the game's own pause screen lets it scroll; it stays where it was dragged until Samus reaches another square of the map, then it glides back. A tap on the SAMUS plate switches to Samus's equipment page (SM-10), MAP on it back. *(Until Nov 22, 2026 the map and the page were captured on the hidden copy, the whole map put together from nine views.)* The scroll arrows aren't shown: the map moves under the finger instead. Tapping the second screen doesn't open the pause menu. The second screen shows the pause screen's bottom row of plates too, as touch targets rather than the game's buttons: tapping SAMUS opens the equipment page, tapping MAP on it goes back. Each page shows only the plate to the other one: the map SAMUS, the equipment page MAP, each with its pill beside it (and the pill's ring, pulsing as on the pause screen), where a small arrow takes the place of the L or R so it doesn't read as the handheld's shoulder button. The rest of the row (the other plate and pill, EXIT / START) isn't drawn. On the equipment page, the line from SUPPLY up to the energy row's reserve tanks (not shown) is taken out. *Exception to "nothing on the second screen needs a tap" (the owner's choice, Nov 21, 2026).*

**SM-8. The map, drawn by RetroDS.** The second screen's map is drawn by RetroDS, as the game draws its pause map, from the cartridge (the area's map, its tiles, colours, frame and icons) and from Samus's progress in the game's memory (the squares explored, the map station's reveal, bosses beaten, the save station). It shows: the explored rooms (pink) and those the area's map station has revealed (blue), Samus's marker, blinking as on the pause screen, the map icons (bosses, crossed out once beaten; missile, energy, map and save stations; the gunship), the elevators' destinations; in the frame with the area's name, over the grid. It's live: a square turns pink as Samus enters it. Shown while Samus is played anywhere but Ceres Station (going through doors, riding elevators and pausing included). Nothing is captured: no hidden copy of the game runs for it, and the game being played is only read. Checked pixel for pixel against the game's own pause screen (`tools/sm_map.py`).

**SM-9. Where the map rests.** At the view the game's own pause screen would open on: the area's map centred where it can be, moved just enough to keep Samus's square in view. When she walks out of it, the map glides to the new one.

**SM-10. The equipment page, drawn and tappable.** Tapping SAMUS shows Samus's equipment page as the game's pause screen draws it, drawn by RetroDS from the cartridge and her equipment in the game's memory: the wireframe Samus for her suit and boots, SUPPLY (reserve mode, the reserve tanks and their energy), BEAM, SUIT, MISC. and BOOTS with every item she has, lit when it's on and greyed when it's off. There's no cursor: tapping an item's name switches it on or off, as pressing A on it would on the pause screen (equipping Spazer switches Plasma off and the other way round; Hyper Beam can't be switched), and the game picks it up at once, as it would on unpausing: Samus's colours for the suit, the beam's shots and colours. Tapping MAP goes back to the map, as does Samus reaching another square. The reserve mode (AUTO / MANUAL) isn't switched from here yet. Checked against the game's own page (`tools/retrods-harness.c`'s `smmap NAME page`, six sets of items): the same pixels but for the game's cursor. A tap switches an item only in plain gameplay (game state `$0998` = `$08`): not in a door or while rooms load, and not with the game's own pause menu or equipment screen open, whose code changes the same equipment and refresh state (Nov 23, 2026, from a review of the write path; checked in the harness: paused, a tap writes nothing; in play, the same item switches).

## Decided by the owner

1. **The map and the SAMUS page are drawn by RetroDS, not captured** (Nov 21, 2026, after the first, captured, touch map on the Duo). A capture on the hidden copy took about 2 s for each change of view, the map moved in 6-pixel steps and jumped when a capture moved the view, and the hidden copy was busy 70 to 98% of the time (the battery). A stitched whole-area capture was tried the same day and gave way to drawing. It should feel "modern, like a real DS game": the game's own tiles, palette, frame and marker from the cartridge, scrolled at the screen's rate. Drawn in C and SDL, not Android views, so the desktop and the headless tests show the same picture. No second bsnes runs for it.
2. **Touch, not hotkeys,** for the map and its pages (Nov 21, 2026: SM-7).
3. **A tap on an item switches it** (Nov 21, 2026: SM-10), the one place the second screen writes to this game. The reserve tank's AUTO / MANUAL switch isn't built.
4. **In a good state on the Duo** (Nov 22, 2026): the map, the SAMUS page and touch, after two fixes found there (the map jumped on entering a room: its position is held through the door states; taps on the plates needed several tries: `docs/DEVICE.md`, touches at 1.5 times their place).

## Exceptions

- SM-6: the mini-map is covered (the game's picture changed).
- SM-7: touch on the second screen, and arrows drawn on the plates.
- SM-10: switching an item writes to the game being played (the owner's choice, Nov 21, 2026): only when the player taps an item, between two frames, the bytes the game's own equipment screen and unpausing would write and nothing else (see "Switching an item" below). RetroAchievements plays in casual mode only (hardcore is out of RetroDS's scope, Dec 3, 2026).

## How it's found

- Game state, `$7E0998`: `08` playing, `09` to `0B` going through a door, `0C` to `0E` pausing, `0F` the pause screen up, `10` to `12` unpausing; `00` to `05` the title, file and options screens. Area, `$7E079F`: `00` Crateria to `05` Tourian, `06` Ceres Station. Room, `$7E079B` (2 bytes).
- Going through a door (`$0998` `09` to `0B`), the next room's header (area, `$07A1` / `$07A3`) is loaded some frames before Samus's position (`$0AF6`, `$0AFA`) is moved into the new room: in between, her square reads as one she's never in (measured leaving the Map Station room: room y 4 to 6 at frame 89 of the door, her y at frame 97). The drawn map keeps everything from the frame before the door until play resumes.
- Start opens the pause screen in about 67 frames (the fade); it has settled by about 76.
- The whole map: the pause map is a 512 x 256 layer; setting the view (`$7E00B1`, `$7E00B3`, 2 bytes each, any value: the game doesn't hold it to the map's edges) shows any part of it three frames later. Views at x -30, 166, 362 and y -60, 56, 172, each kept from x 30 to 225 and y 60 to 175, cover it.
- Scrolling the pause map: the D-pad moves it a pixel a frame, in steps of 8 (a tap: 8; a 16-frame hold: 16), up to the edges of the area's map; the view's x grows in `$7E00B1`. Measured with the owner's state after the Map Station.
- The mini-map: x 208 to 248, y 6 to 30 in the energy bar, grid dots included (41 x 25 pixels, the cover); the energy bar is black round it and the play area starts on line 31. Measured Dec 9, 2026 on four states (at the ship, the owner's game in three rooms).
- Pause screen page, `$7E0727` (2 bytes): `0000` the map, `0001` the equipment, other values while switching (R from the map: about 30 frames, fading).
- The map screen is told by its frame and the SAMUS plate at the bottom right (the equipment page has MAP there). Not by the grid: it scrolls with the map.

## The map's data (for drawing it natively, SM-8 planned)

From P.JBoy's bank logs (github.com/insanefirebat/sm_disassembly), checked against the game's own screen with `tools/sm_map.py`:

- The pause map is BG1, a 64 x 32 tilemap (two 32 x 32 screens, left then right), 4 bits a pixel. Its tiles: `$B6:8000` (0x4000 bytes, uncompressed); palettes `$B6:F000` (256 colours); menu sprites' tiles `$B6:C000`.
- Each area's map: 2048 tilemap words through `AreaMapPointers` (`$82:964A`, 3 bytes an area; Crateria `$B5:9000`, Brinstar `$B5:8000`...). The map station's reveal mask: `MapData_pointers` (`$82:9717`, 2 bytes an area, bank `$82`), a bit a tile.
- RAM: `AreaIndex` `$079F`; the area's explored tiles `$7E:07F7` (256 bytes, a bit a tile, the high bit first); every area's `$7E:CD52` (256 bytes each); map stations `$7E:D908` (a byte an area); the room's map position `$07A1` / `$07A3`; Samus `$0AF6` / `$0AFA`; equipment `$09A2` (equipped items), `$09A4` (collected), `$09A6` / `$09A8` (beams), `$09C0` (reserve mode).
- A tile is drawn (`LoadPauseMenuMapTilemap`, `$82:943D`): explored: its word with bit 10 cleared (pink); else, with the area's map station, its word as it is (blue) where the reveal mask has it; else tile `$1F` (empty).
- Drawn on top as sprites: the gunship, Samus's position (`MapScreen_DrawSamusPositionIndicator`, `$82:B9C8`), map icons by type (`Draw_MapIcons_ofGivenType`, `$82:B81C`, positions from `MapIcon_PositionTablePointers_*` at `$82:C7CB`...), elevator destinations (`MenuSpritemap_59`... `5E`), the scroll arrows.

Sprites on the map (from the routines named above; drawn by `tools/sm_map.py`, which matches the game's own pause screen pixel for pixel, Nov 22, 2026: every frame of the marker's cycle, the owner's test states, and every area with all of it explored, nine views each):

- The pause screen's sprites are 8 x 8 or 16 x 16 (OBSEL `$01`), tiles from `$B6:C000` (loaded at VRAM `$4000`; a 16 x 16 sprite's tiles are n, n+1 above n+16, n+17), colours 128 and up of the pause palette. Order (the first on top): the marker, bosses, missile, energy and map stations, the save station, the gunship, the elevator labels.
- Lines: the picture's first line shows the map layer's row (view y + 1), and a sprite starts on the line below its Y. So map row y is on line y - view y - 1, and in map pixels a sprite sits one row lower than the game's numbers.
- Sprites reach the picture a frame after the game places them (OAM is copied in the next vertical blank): a shot taken just as the marker changes frame still shows the one before.

- Spritemaps: pointer table `$82:C569` (by ID); each: a count word, then 5-byte entries `s000000xxxxxxxxx` (size, 9-bit X), Y byte, `YXppPPPttttttttt` (flips, priority, palette, tile). The routine's palette bits ($03: `$0E00`, `$0C00`, `$0400` or 0) replace the entry's.
- Samus's marker: x = (`RoomMapX` + high byte of Samus's X) x 8, y = (`RoomMapY` + high byte of Samus's Y + 1) x 8; spritemaps `$5F`, `$60`, `$61`, `$60` for 8, 4, 8, 4 frames; palette bits `$0E00`.
- Icons (`Draw_Map_Icons`, `$82:B672`): boss icons (spritemap 9; a dead boss, `$7E:D828` a byte an area, a bit an icon, gets the cross, spritemap `$62`, palette `$0E00`, on top of its icon in palette `$0C00`; a live one is shown only while the area's map is collected, `$0789`), missile stations (`$0B`), energy stations (`$0A`), map stations (`$4E`), all palette `$0E00`, each only where its map square is explored (`Check_if_MapPosition_isExplored`); save stations (8, palette `$0400`) only in the area saved in (`$7E:D918`), and only the one the game was loaded from (`$078B`, its bit in `$82:B7C9`) if it's marked used (`$7E:D8F8`, 2 bytes an area, a bit a station). Position tables: 2 words (x, y map pixels) an icon, ending `$FFFF` (`$FFFE` skips a boss); per-area pointers at `$82:C7CB` (bosses), `C7DB` (missile), `C7EB` (energy), `C7FB` (map), `C80B` (save). In Crateria the gunship (spritemap `$63`, palette `$0E00`) at `Crateria_MapIconPositions_savePoints` / `savePoints2`.
- Elevator destinations (`Display_Map_Elevator_Destinations`, `$82:BB30`-ish): only with the area's map station; per-area pointers `Map_Elevator_Destinations`, 3 words an entry (x, y, spritemap ID `$59`-`$5E`), ending `$FFFF`; palette 0.

## Switching an item (SM-10)

How it's written (Nov 23, 2026): the module returns the bytes as full SNES addresses (`Write`, `src/writes.h`); the frontend applies them with `emu_apply`, which checks every address against the game's list (`smmap_write_ranges: $09A6, $09A2, $0A74, the game's VRAM queue $00D0 ($200 bytes) and its end $0330, palettes $C180 and $C1C0, 32 bytes each`, the ranges named below) and writes all of a batch or none of it, logging each byte's old and new value with the frame. Checked in the harness: every action's batch is on the list (`smtoggle` for every category and item, twice), and a batch with one address off the list is refused whole, nothing written (`alttp offlist`).

What a tap writes, all in work RAM, between two frames (`smmap_toggle` in `src/smmap.c`):

- The equipped bits: `$09A2` (suit, misc., boots: masks at `$82:C056` and `$82:C062`) or `$09A6` (beams, `$82:C04C`), only for items collected (`$09A4`, `$09A8`). Spazer and Plasma exclude each other (`$82:B068`).
- A suit changed: `$0A74` (0 power suit, 2 Varia, 4 Gravity, as `$90:ECB6` sets it) and Samus's 16 colours at `$7E:C180` from `$9B:9400`, `9520` or `9800` (`$91:DEBA`). Without it Samus keeps her old colours until the next pause.
- A beam changed (charge aside): its tiles queued on the game's own VRAM write queue (an entry at `$D0` + `[$0330]`: size `$0100`, source `$9A:[$90:C3B1 + beam x 2]`, VRAM `$6300`; `$0330` += 7), done by the game's next NMI, and its 16 colours at `$7E:C1C0` from `$90:[$90:C3C9 + beam x 2]` (`$90:AC8D`). Without it new shots keep the old beam's look until the next pause.

Checked in the harness (`smtoggle CAT INDEX`): Varia, Gravity and back; Ice, Wave, Spazer and Plasma shots.

## The equipment page's data (SM-10)

- BG1, `$7E:3800` (32 x 32), built when pausing: `Tilemap_EquipmentScreen` (`$B6:E800`); the reserve energy's three digits at words `$188`-`$18A` (`$82:8F70`); the wireframe (17 rows of 8 at word `$EC`) by suit and boots (`$82:B20C`: power `$82:D521`, Hi-Jump `D631`, Varia `D741`, both `D851`); each collected item's name at its place (`$82:C068`...), palette 3 when it's off (`$82:A12B`); AUTO / MANUAL over MODE ([`$82:AB47`]). BG2 as on the map page, with SAMUS greyed instead of MAP.
- Sprites: the reserve tanks (`$82:B2AA`: full `$1B`, partly full `$20`-`$27`, empty `$20`, the end `$1F`, at x `$82:C1D6`, y `$5F`, in sprite palette 3, which pulses), the cursor (not drawn by RetroDS).

## Not covered yet

- Crateria and the first rooms of Brinstar have been played on the Duo (and the way back up, the owner's slot 0 state in the test data: the map once stuck on Brinstar there). Other areas, Ceres Station, bosses, the escape and the ending haven't.
- Death and the game over screen: what the second screen shows there isn't checked.
- The Europe release (its own ROM) has no module yet.
