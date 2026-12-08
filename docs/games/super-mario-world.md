# Super Mario World

| | |
|---|---|
| Releases | USA (this page). Japan, Europe 1.0 and 1.1 are other ROMs with other addresses: not handled yet (IsoFrieze/SMWDisX assembles all of them, for when they are) |
| Dumps | `B19ED489` "Super Mario World (USA)" (tested) (512 KB, no copier header; the ROM SMWDisX's `SMW_U` assembles to) |
| Profile | `src/profiles.c`: the `B19ED489` entry (the logo; the page is `src/game_smw.c`'s) |
| Code | `src/smw.c` (the levels, their order and exits from the ROM, their records from the game's memory, the page's drawing), `src/game_smw.c` (the second screen in a play session, the entered record). The Python references: `tools/smw_records.py` (every level's record from the ROM and a save or RAM dump), `tools/smw_save.py` (test saves) |
| Tests | `scripts/check-games.sh --smw ROM` (`smwlevels`, `smwrows`, `smwpattern`, `smwstatus`, `smwstrip`, `smwbar`: 13 checks) with the files in `test-data/super-mario-world/` (`harness-*`, made in the harness, Dec 1, 2026); the harness's `smw levels`, `smw list NAME [W H]`, `smw level NAME [W H]` (the look from `RETRODS_SMW_LOOK=backdrop,panels,run`, e.g. `pattern,cream,1`), `smw enter TL` |
| Status | Built and checked on the host, Dec 2, 2026: the redesign (SMW-2, 4 to 8, 16, 20): the collection page (totals, a panel for each map with the levels entered as the overworld's own tiles, Mario on his), the level page (the progress strip with the midway gate and goal posts and Mario turned as he faces, this visit's Dragon Coins, the status in the status bar's fonts, the run meter) over the level's own background moving with the game, the three settings on the Look page. Retired: the reserve tap (SMW-9). The item's fall from the second screen into the game's (SMW-11) back with the status bar hidden, Dec 2 |

What RetroDS does with this game. Each rule is a promise; change the rule here first, then the code, then the tests. Rule numbers are never reused: a dropped rule stays, marked *retired*.

Sources, for reference only, no code copied (SCOPE 3.2): snesrev/smw (C reimplementation, MIT), IsoFrieze/SMWDisX (disassembly; its names are used below), SMW Central's RAM and ROM maps. GBA DS's page for the GBA version (`git show 3b452dc:docs/games/super-mario-advance-2.md`) moved the status bar to the second screen and showed the GBA version's own level list on the world map, captured on a hidden copy. The SNES game has no level list of its own, which is why SMW-2 is an exception.

## Rules (draft)

*The owner's decisions, Dec 1, 2026: no map on the second screen (the game screen already shows the overworld, and the game's own L and R scroll it); a collection list instead, on the overworld and in levels; only levels entered are listed; the level progress strip, as an exception; a tap on the reserve box presses Select; the game screen is never covered; message boxes stay on the game screen; one player; USA only; no ROM hacks yet, but built so they can come later; widescreen off the table.*

*After step 1's review, the same day: the list is exits only (no Dragon Coins, moons or 1-up checkpoints: the game doesn't save them); seven groups by the game's maps, no headings; ordered by the overworld's paths, never by event number; a level is listed only if it has an exit to record; a wide frame with two columns. New on the level page: the unfound secret exit of the level being played stands out, the run meter, Yoshi's mouth, boss hits.*

**SMW-1. The second screen follows the game by itself.** On the overworld it shows the collection page (SMW-2). In a level it shows the level page (SMW-8). Everywhere else it shows the logo (SMW-13). There are no tabs and nothing to switch: the game's own mode decides.

**SMW-2. The collection page.** On the overworld, the levels the player has entered in the whole game, each with its exits (SMW-4), under the totals (SMW-6). It is laid out like New Super Mario Bros.' lower screen but built only from Super Mario World's own pieces: its panels are the reserve item box's own frame (layer 3 tiles `$3A` corner, `$3B` edge, `$4A` side, as the status bar draws the box), stretched to any size; its words and numbers are the status bar's own fonts in their own colours (the white letters and digits, MARIO in red, TIME in yellow, the coin and the bonus star); a level is the tile the overworld itself shows for it. Two tabs at the top: the name of the level Mario stands on, and MARIO with his lives. Behind the panels, the backdrop the player chose, and the panels' inside black or cream (SMW-20). Whole-pixel scaling, at the game screen's scale. Look only: nothing on this page changes the game. *Exception (Philosophy 9): the game never had this screen. Every piece of it is the game's own art and the game's own records, except the cream and the pattern used as a backdrop, which are the player's choice (SMW-20).*

**SMW-3. Which levels are listed.** Only levels that have an exit to record, and of those only the ones the player has entered. So Yoshi's House, the Top Secret Area and Bowser's two doors are never listed (72 levels can be). Levels open on the map but not yet entered aren't listed at all: no name, no blank row, no count of what's missing. A level counts as entered when either:

- the game's own save says it was played: it's beaten, its midway gate was passed, or one of its exits was found; or
- RetroDS saw the player go into it. RetroDS keeps this as its own small record, a bit a level, in a file beside the battery save and in save states. It is never written into the battery save, and it is the only record of its own RetroDS keeps for this game.

One more level is shown, as a hint, in the world Mario is in: the next one, open on the map but not entered yet. It's the level he stands on if that one is open and not entered, else the first such level in the world's order (SMW-5). Open: the exit that opens it (SMW-5's walk of the exits) has been found, or it's open from the start. It stands in its place in the order as its tile drawn dark, with no marks; nothing else not yet entered is shown, so the page gives away no more than the game's own map. *(The owner, Dec 2, 2026.)*

The game keeps no "entered" mark of its own, so a level entered on a real console and left with nothing recorded (no midway, no exit) isn't listed until it's entered again in RetroDS.

**SMW-4. A level on the page.** The level is drawn as the tile the overworld shows at its place now (a yellow or red dot, a ghost house, a fortress, a castle, ruined once it's beaten, a switch palace, pressed once it's pressed), from the overworld's own tile there, its graphics and its colours. Under it, its marks, each the game's own sprite, dark until found, not hidden:

- the power-up star: the normal exit. *(The owner, Dec 1, 2026: the goal tape and the goal's posts couldn't be read at a mark's size; this star shows found from not found at a glance and suits castles and switch palaces.)*
- the key and keyhole, under the star: the secret exit, only for levels that have one. Which levels have one comes from the ROM's level and event data, not from the red dot.
- *(beside the star, the status bar's Dragon Coin icon for a level's five taken: retired, Dec 3, 2026, the owner; the level page shows this visit's Dragon Coins, SMW-8)*

A level's tiles are drawn from video memory only while its own map is the one the game shows (another map's graphics and colours are loaded otherwise): RetroDS keeps a copy then, for the other maps' panels. A level whose map hasn't been on screen yet this session, or whose place the game hasn't revealed yet, is a plain pad in the path's colour.

No names on the page except the level Mario stands on, in the top tab, as the game's own top bar names it.

- the power-up star: the normal exit, found or not yet. *(The owner, Dec 1, 2026, on the Duo: the goal tape, tried first, was a white bar nobody could read; the goal's two posts with the tape were stubs at a row's height; of the game's three stars only this one shows found from not found at a glance. It also suits castles and switch palaces, which have no goal.)*
- the key and keyhole: the secret exit, only for levels that have one, found or not yet. Not found, it shows dark, not hidden (so does the star). Which levels have one comes from the ROM's level and event data, not from the red dot on the map.

Nothing else is on a row: no Dragon Coins, moon or 1-up checkpoints. The game doesn't save those (on a console they're gone at power off), so they aren't records. *(The owner, Dec 1, 2026.)*

**SMW-5. Worlds and order.** The levels entered are grouped by the game's nine worlds as players know them, a panel each, labelled along its top in the status bar's font and its yellow: WORLD 1 YOSHI'S ISLAND, WORLD 2 DONUT PLAINS, WORLD 3 VANILLA DOME, WORLD 4 TWIN BRIDGES, WORLD 5 FOREST OF ILLUSION, WORLD 6 CHOCOLATE ISLAND, WORLD 7 VALLEY OF BOWSER, STAR WORLD, SPECIAL ZONE; the totals' panel is labelled EXITS. The ROM names none of them, so which world a level is in is a table of the USA game's own, in one place (`USA_REGIONS` in `src/smw.c`): by its map, the main map split by the levels' names (Donut, Butter, Cheese, Soda, Cookie, Chocolate...), the yellow switch palace in World 1, Chocolate Secret in World 6 and Donut Secret 2 in World 2 though their tiles are on the Valley's map. A ROM hack would need its own table; without one its panels go by map, unlabelled. In a panel, the levels stand on the world's paths as the game's exits run (`USA_PATHS` in `src/smw.c`, the USA game's, beside `USA_REGIONS`): the main path on one row, in the overworld's own path colour, from the world's first level to its castle (or the Sunken Ghost Ship, Larry's castle, Star World 5, Funky); each branch a secret exit opens on a row of its own above or below, starting under the level whose exit opens it, the line going down or up from that level and along (Donut Plains: Donut Secret 1, the Secret House and Secret 2 below 1, the Green Switch Palace above 2; Vanilla Dome: the Vanilla Secrets and the Fortress below 1, the Red Switch Palace above 2; the Forest: the Ghost House, 4, the Secret Area and the Fortress below 1, the Blue Switch Palace above 2). Where a branch leads back to the main path the line goes along its row and up (the Butter Bridges, opened from the Vanilla Fortress, to Ludwig's castle; the Chocolate Secret to Wendy's). Loops back to a level already open (the Forest Ghost House's secret, Forest of Illusion 4's normal exit) aren't drawn. Only the rows and columns with a level shown are drawn: a branch's row appears once one of its levels is entered (or is the hint), and a level not entered leaves no gap. The table is Mario Wiki's and Thonky's exit lists, checked against the game's own exits walk (`check-games.sh`'s smwpaths): from Yoshi's House along the paths there from the start, each level's normal exit followed before its secret one; a level's exit opens what the path pieces its event reveals lead to (`EVENT_PATHS`, `PATH_PIECES`: paths no event reveals count as open) and the levels its event opens outright (`OPENED_EVENT` to `OPENED_TILE`). The walk agrees but for Butter Bridge 2 (not reached), Forest of Illusion 4 (it credits Forest of Illusion 2), Larry's castle (opened two ways) and the Star Road's worlds (warps it doesn't follow); the check lists these. The order the walk gives still sets the hint (SMW-3) and the list's order (SMW-7); where the walk is wrong about what opens a level, the hint goes by the game's exits instead (`USA_OPENED`: Butter Bridge 2, Forest of Illusion 4, the Star Road's worlds), and the level Mario stands on always counts as open. The world Mario is in at twice the tiles' size while its paths are one row that fits; with a branch found, or too long a row (Chocolate Island's nine), at their own size like the other worlds, so its panel keeps about its height (the owner, Dec 2, 2026). A world with nothing entered isn't shown. Worlds come in their numbers' order. *(The owner, Dec 1 and 2, 2026: first seven groups by map with no headings; on the Duo, Dec 2, the worlds with their names.)* Places that aren't levels are on their worlds' panels too, their own tiles, no marks: Yoshi's House always; the Top Secret Area and the Star Road's entrances (by the Donut Secret House, Vanilla Secret 1, Soda Lake, the Forest Fortress, Valley of Bowser 4) once the game has revealed them on its map, and the stars on Star World's map they lead to (`USA_PLACES`). *(The owner, Dec 3, 2026.)* On the pattern backdrop each world's panel casts a shadow, as the overworld's frame does on the game's border: 8 pixels right and down, in that shadow's brown (layer 3 palette 3's darkest; the owner, Dec 3, 2026).

**SMW-6. Totals.** A third tab between the two at the top, in the same frame, on the collection page (always in view while the worlds scroll under it) and the level page alike, in the screen's middle unless a long name pushes it aside (the owner, Dec 3, 2026): the star and the exits found, `OF 96` after them in the font (it has no slash; the letters a row shorter, a repeated row of each left out, to stand as tall as the digits) where the tab has room, and the four switch palaces as the ! blocks their own message draws, at 12 by 12 to sit inside the frame (two rows and columns of each quarter left out, the outline and the ! kept), in their colours (the dotted outline until pressed), in the order the game keeps them: green, yellow, blue, red. Where a long level name leaves too little room, `OF 96` goes first, then the star.

**SMW-7. The page follows Mario.** On the overworld Mario stands, as the game draws him, on the level he's standing on, and the page scrolls to the panel of the map he's on, drawn wide (SMW-5), resting at the top of a row of panels so none is cut in half under the tabs; the map he's on comes last, at the bottom. While there's more to see below or above, an arrow at the screen's right says so: the game's own overworld scroll arrow (the one it shows when the map is scrolled: layer 3 tiles `$7E` and `$7F` as `OWScrollArrowStripe` flips them, in the overworld's colours), pointing down or up, blinking. A drag scrolls the panels freely, at the screen's refresh rate; they glide back when Mario moves to another level. A tap on a level shows its name in the top tab, for three seconds or until Mario moves to another level.

**SMW-8. The level page.** In a level, the same tabs as SMW-2 (the level's name, the totals of SMW-6, MARIO and the lives) over three panels in the same style, one under the other: the Dragon Coins at the top, their panel as wide as the level's coins and none in a level without any, the progress strip in the middle (the owner, Dec 3, 2026), the status at the bottom. The progress strip (SMW-10) with the level's exit marks at its end (SMW-4's star and key, dark until found: this is SMW-16's mark); the Dragon Coins of this visit, as many of the game's own big coin as the level has (its rooms' Dragon Coins, a room that's a copy of another counted once: 5 in most levels, 6 to 8 in a few such as Tubular, Chocolate Island 5 and Gnarly, 1 to 4 in Chocolate Secret, Valley of Bowser 2 and Way Cool, none in castles, switch palaces and most ghost houses; more if more are taken, as up where Yoshi's Wings go, which no exit reaches), lit as the game counts them (`$1422`, on past 5), dark until taken; in the middle of their panel; and the status: the game's own status bar as the game has it on screen (its layer 3 rows, columns 2 to 29, in its colours), every number in the same place as on the game screen, less the lives (the top tab has them: the run meter, SMW-17, is there instead) and the reserve box, centred so the reserve box is in the middle, as big as the game screen shows the bar (each screen's pixels per inch: 6 by 5 screen pixels to a game pixel on the Duo's top screen, against the game screen's 5 by 4.3), to the nearest whole screen pixel, smaller only where the panel can't hold it. The level page's panels run the screen's length (8 pixels in) for it. The reserve item isn't on the page: the game screen's own box shows it, and Select drops it there (the owner, Dec 2, 2026). The backdrop and the panels as the player chose (SMW-20). It stays through pipes, doors, castle rooms and boss rooms.

**SMW-9. Tap the reserve box to drop the item.** *Retired, Dec 2, 2026: the reserve item came off the second screen (SMW-8); the game screen's own box and Select are the way to it.*

**SMW-10. The progress strip.** On the level page, one line from the room's start to its end with Mario as the game draws him now standing on it: his own entries in the game's sprite list (the seven the game writes for him this frame, at the place its net flag picks, `$13F9`: never a sprite's, such as a Thwomp's or a pipe's piece; big, small, fire, the cape, turned as he faces) and, while he rides, Yoshi's under him (Yoshi's entries by his slot's OAM index, counted from the list's sprite half), walking and standing only: in the air (not swimming) his last picture on the ground stays, turned as he turns (the owner, Dec 2, 2026), in their colours, his feet (or Yoshi's) on the line, the midway gate where the room has one (the game's own posts, with their tape until Mario has passed it, as the game takes the tape away), and the goal posts where the room ends in a goal tape, the tape across them as the game draws it (three of sprite tile `$D4`). Each post is its top tile over a middle one: the posts object's bottom tiles carry the ground under them. Where the room ends some other way, what ends it stands on the line at its place: the room's doors (the game's door, the ghost house's exit door, the castle's boss door, its two by three tiles in the room's own tileset), a keyhole (sprite `$0E`), a goal sphere (sprite `$4A`) or a switch palace's switch, each in the game's own tiles and colours. Drawn only from the game's own tiles. Horizontal rooms run left to right by Mario's X; vertical rooms run left to right too, from the room's bottom to its top, by his Y. What it can't do is listed under "Exceptions". *Exception (Philosophy 9): the game never had this.*

**SMW-11. The item falls across the gap.** With the game screen's status bar hidden (SMW-21), the reserve item sits in the level page's box; when the second screen is above the game's, Select drops it from there. RetroDS holds the press back from the game while the item falls out of the box, down the second screen, across the gap between the screens (`screen_gap_mm`) and into the game screen over its picture, slowing as it comes to the game's own speed (a pixel a frame) where the game drops it (`$78`, row 32 of the picture: CODE_028008). Then it gives the game the press (a press of the game's own button, no write), and the game's item carries on from that place, flashing as the game flashes it (`$14` & `$0C`). About 0.4 s on the Duo. When the game drops it itself (Mario hurt), or pauses, or leaves the level first, the press is dropped and the box shows what the game has. *Exception (Philosophy 1 and 4): the owner, Dec 2, 2026, asked for it, knowing Select reaches the game later; drawn over the game screen's top only while the item crosses it.*

**SMW-12. The game screen is the game's.** Nothing on it is covered, hidden or moved: the status bar, the reserve box and message boxes stay where the game draws them, unless the player asks for the status bar off it (SMW-21).

**SMW-13. The logo.** At the title screen, the file select, the intro ("Welcome! This is Dinosaur Land..."), castle destruction scenes, the game over and time up screens, the credits and the ending, the second screen shows the game's logo: SUPER MARIO WORLD from its title screen, cut out on black as the other games' logos are. The title sets its layers on the hardware, so they can't be switched off from the game's memory as Super Metroid's are: the logo is cut out of the picture by its dark outlines (a fill from the box's edges over all but the outlines' dark pixels is the sky and hills, made black; specks under 30 pixels left on their own go too, and pieces under 100 left at the box's edge once the black round the letters is taken away, such as the bush the box cuts through under the O of WORLD; a letter's hole keeps its bit of sky). *(The owner, Dec 2, 2026.)*

**SMW-14. One player.** The pages show the player whose turn it is. A two-player game isn't designed for: nothing shows both.

**SMW-15. Nothing written.** RetroDS writes nothing to this game: no RAM writes, and never the battery save. The one thing it keeps for itself is SMW-3's "entered" record, beside the save.

**SMW-16. A secret exit still to find stands out.** On the level page the level's exit marks stand at the end of the progress strip: the star, and for a level with a secret exit the key and keyhole, dark until found. Once found they're lit; a level with no secret exit has no key. Always on: not a setting.

**SMW-17. The run meter.** On the level page, the game's own run counter shown the way Super Mario Bros. 3 laid out its meter: six arrows that fill as Mario builds up speed and a P that lights at full run, which is exactly when the game lets a jump take off (and the cape fly). Built from Super Mario World's own tiles only: the arrows are the title menu's cursor triangle, the P the boxed P of the title menu's "1P / 2P", both from the same tile set as the status bar; unlit ones in the status bar's dim colour. It sits in the status (SMW-8) where the game's bar has the lives, MARIO over the count, which are left out there because the top tab shows them; the Dragon Coins alone in the middle of their panel (the owner, Dec 3, 2026; before that, Dec 2, it shared the Dragon Coins' panel). It empties as the game's counter does when Mario slows. SMW-20's setting turns it off (on by default). *Exception (Philosophy 9): the game counts this but never shows it, and the layout is another game's.*

**SMW-18. Yoshi's mouth.** *Retired, Dec 2, 2026: the owner dropped it.*

**SMW-19. A boss's hits.** *Retired, Dec 2, 2026: the owner dropped it.*

**SMW-20. The second screen's settings.** Three rows on the pause menu's own page for this game, **This game** (its tab second, after Game, shown only for a game with settings of its own), kept for this game (`states/<game>.cfg`; the page has no This game / All games bar, a line says so); the second screen follows each change at once, under the open menu. A tap on the second screen opens the menu on that page,:

- **Second screen backdrop:** *Pattern* (the default, the owner, Dec 2, 2026), *Sea*, *Black*. *Game's own* (built, not offered for now: the owner found it didn't look right; a setting saved as it is the pattern): in a level, the level's own background, its layer 2 and colours as the game shows them now, moving with the game's own camera for layer 2 (`$1E`, `$20`) so the page shows the band the game screen shows, the page's middle on the game screen's, kept inside a horizontal level's 27 rows; in the boss rooms the game draws in Mode 7 (`$0D9B` bit 7: Iggy, Larry, Morton, Roy, Ludwig, Reznor, Bowser) the back area colour alone, as the game shows round the boss; on the overworld, the overworld's sea). *Pattern* is the overworld border's beige pattern of stars, flowers and mushrooms; *Sea* the overworld's sea on both pages.
- **Second screen panels:** *Black* (the default) or *Cream* (the overworld border's beige, two fifths of the way to white). On cream, the lines drawn in white on black (the progress strip, the paths) are drawn in black and in the overworld's path brown.
- **Run meter:** *On* (the default) or *Off* (SMW-17).

The sea and the level's background are taken from the game's video memory when it shows them (the sea: the overworld's open sea, the 16 x 16 at the top left of Yoshi's Island's map or the main map, else the map's commonest 16 x 16 of water, repeated); until the sea has been seen once (a state loaded in a level), the page shows black in its place. *(The owner, Dec 2, 2026.)* The sea is the game's sea as the game shows it at the time, in its colours: blue, and on a finished game's map, in the autumn colours the game turns the overworld once the Special Zone is beaten, the teal sea with its salmon waves, never black. *(The owner, Dec 8, 2026: it was black there.)*

**SMW-21. The game screen's status bar, off.** A fourth row on This game: **Game screen status bar**, *Hide* (the default since Dec 3, 2026, the owner's call) or *Show*. Hidden, in a level the game screen leaves out its status bar (layer 3 in the picture's first 37 lines) and the item in the reserve box (the sprite at `$78`, 15, where the game draws it), so the level shows to the screen's top; the level page's status then has the reserve box and its item in their place, so the status bar is all there, on the second screen. The game itself is untouched: RetroDS's bsnes patch only leaves them out of the picture (`retrods_hide`). On the overworld, at the title and everywhere else the game screen is as the game draws it. *Exception (Philosophy 1, and decision 4 of CLAUDE.md, no renderer patches): the owner, Dec 2, 2026, asked for it; off by default.*

## Exceptions

- SMW-2: a screen the game never had, laid out like New Super Mario Bros.' lower screen, made only from the game's art and records. Two choices the player can make aren't the game's: the cream inside the panels (the border's beige two fifths of the way to white, the owner's pick, Dec 1, 2026) and the border's pattern used as a backdrop (SMW-20).
- SMW-3: the "entered" record is RetroDS's own, not the game's. It decides only which rows are listed; every mark on a row is the game's.
- SMW-9 (retired Dec 2, 2026): was touch that played the game (a button press).
- SMW-10: the progress strip. What it can't do, by what the ROM's level data says (211 rooms reached from 79 levels):
  - **It shows one room at a time.** A level is a chain of rooms joined by pipes and doors; the strip is the room Mario is in. In 20 levels the goal tape is in a later room than the one the level starts in (Donut Plains 2, Butter Bridge 1, Yoshi's Island 4, every ghost house...): their first room shows no goal posts.
  - **Goal posts only for a goal tape in the room** (37 levels start in such a room; 57 have one somewhere). A room that ends in a boss shows the boss door that leads to it; the boss's own room is one screen (no strip). Doors, keyholes and spheres are shown in horizontal rooms only.
  - **No second tape:** Cheese Bridge and Chocolate Island 3 have a secret tape past the normal one; only the first is shown. A keyhole is shown where the room has one. The strip ends at the normal tape; Mario's sprite stops at the strip's end if he goes past it. SMW-16's mark says a secret exit is there, not where.
  - **Short rooms** (52 rooms are one or two screens: bonus rooms, boss rooms, pipes' ends): no strip.
  - **Which room:** the game keeps no room number while it plays. RetroDS notes the room as the game loads it (`$17BB` in mode `$11`) and uses it only while the room's length and direction are what the game's memory says (`$5D`, `$5B`, `$5F`); a state loaded in a level is taken to be in the level's first room on the same condition. Otherwise no strip.
  - **Rooms that aren't a line** (ghost house loops, rooms Mario leaves by a door in the middle): the strip still shows only where he is along the room.
- SMW-17: the run meter. A number the game hides, in Super Mario Bros. 3's layout.
- SMW-21: the game screen's status bar left out of the picture by a renderer patch (the player's choice; hidden by default since Dec 3, 2026, the owner's call).
- SMW-11: Select held back from the game for the item's fall (about 0.4 s on the Duo), the item drawn over the game screen's top for its last frames; only with SMW-21's Hide and the second screen on top.

## Decided by the owner (Dec 2, 2026: the redesign)

1. The first pages (the overworld border's frame and pattern, a list of names) were replaced: New Super Mario Bros.' lower screen as the model, in Super Mario World's own pieces: the reserve box's frame as every panel, the status bar's fonts, the overworld's own level tiles, big Dragon Coins, the reserve box at twice its size (SMW-2, 4 to 8).
2. Dragon Coins are shown even though the game doesn't save them: five big ones for this visit on the level page, and on the overworld a level's icon once all five were taken (SMW-4, 8). This replaces decision 1 below for Dragon Coins.
3. The backdrop and the panels are the player's to mix (SMW-20): the level's own background (the overworld's sea on the map) by default, the sea, the old pattern or black; black or cream panels. The map itself as a backdrop was tried and dropped.
4. Settings on the pause menu, as rows only Super Mario World shows (SMW-20); later the same day on their own page, This game, opened by a tap on the second screen.
5. The reserve item off the second screen (later, Dec 2): the game screen's own box shows it and Select drops it; SMW-9 and SMW-11 retired, SMW-12 stands (the game screen untouched). The panels re-arranged as three, one under the other.
6. The level's background moves with the game's camera (Game's own, SMW-20); Mario on the strip faces as he does in the game (SMW-10).
7. Later, Dec 2: the panels labelled, by the nine worlds as players know them (SMW-5: the one hand-written table, the USA game's); the overworld page scrolls, with an arrow that says so (SMW-7); the map Mario is on last; other maps' level tiles from the copy kept when their own map was shown (SMW-4).
8. Later, Dec 2: the game screen's status bar can be hidden, the level page's status showing all of it (SMW-21, through the bsnes patch: the owner's call, against decision 4). Boss hits dropped (SMW-19); a tap on a level shows its name, the tap for the settings gone (SMW-7, 20); the goal posts without their ground, the tape across them (SMW-10); the logo cut out on black (SMW-13), and a piece of scenery the box cut through dropped (the bush under the O); rooms without a goal tape show what ends them on the strip: doors, the boss door, the keyhole, the goal sphere, the switch (SMW-10). With the status bar hidden, the reserve item falls from the second screen's box into the game's, Select held back while it falls, quickly, then at the game's speed (SMW-11 back). The status as big as the game screen's bar, the level page's panels the screen's length (SMW-8); the run meter moved in with the Dragon Coins, the reserve box in the middle (SMW-17). Game's own taken off the backdrop's choices, the pattern with black panels the default (SMW-20). The next level shown as a hint, dark, in the world Mario is in (SMW-3); a world's levels in the order the game's exits open them (SMW-5: Donut Plains had the Ghost House before 2). Mario on the strip with his power-up, and Yoshi when he rides (SMW-10). Later: the worlds' panels as their paths, branches on rows of their own once found, from Mario Wiki's and Thonky's exit lists checked against the ROM's walk (SMW-5); the strip's Mario walks and stands only, and Yoshi shows under him (SMW-10). Dec 3: the worlds one a page, a scroll coming to rest on one, the arrows bigger and a tap on one going to the next world (SMW-7); the totals a tab of their own between the name and the lives, always in view (SMW-6); the Donut Ghost House's marks as played, the star for its way to Donut Plains 3, which the game's data calls its secret exit (SMW-4). On the pattern, each world's panel casts the shadow the overworld's frame casts on the border, 8 pixels right and down in its darkest brown (SMW-5). Mario on the strip stays the game's own sprites, not drawn by RetroDS; Yoshi's mouth dropped (SMW-18).
9. After playing on the Duo: the status is the game's own status bar, every number where it is on the game screen (SMW-8); the panels show the backdrop outside their rounded corners; the maps rest at a row's top (SMW-7); Mode 7 boss rooms show the back area colour (SMW-20); the second screen's redraw no longer waits a frame when it's cheap (it moved at half the game's rate).

## Decided by the owner (Dec 1, 2026, after step 1)

1. No Dragon Coins, moons or 1-up checkpoints on the list: exits only (SMW-4, SMW-6). The level page still shows the Dragon Coins of this visit, because the status bar does.
2. Seven groups by map, no headings, no hand-written table (SMW-5). The lives come out of the level page's status, the run meter in their place, the Dragon Coins centred and above the strip, the strip in the middle (SMW-8, 17); the totals' tab on the level page too (SMW-6).
3. Order by path distance along the ROM's overworld paths if affordable, else by map position; never by event number (SMW-5; "Order by the paths" below says how far the prototype got).
4. Yoshi's House and the Top Secret Area are never listed: only levels with an exit to record (SMW-3).
5. The wide frame, two columns on the overworld, the list beside the level page in levels; layout proposed before building (below).

## Decided by the owner (Dec 1, 2026, on the layouts)

1. The two layouts: OK to build.
2. Order: only the levels the paths can't reach fall back to map position (in the end the paths place every level, with the game's hard-coded paths read too).
3. Star World: 1 to 5 going round.
4. Boss hits' art: the status bar's star, one for each hit left (Morton, Roy, Ludwig, Reznor and Bowser are one rotating background picture, not sprites: there's no small copy of them to draw). Pictures before it's final.
5. The Big Boo: included.
6. Test states at the bosses, riding each Yoshi colour with a shell, and with the cape: the owner will make them.

## Decisions for the owner


## Layout

*Superseded by the redesign of Dec 2, 2026 (SMW-2, 4 to 8, 20); kept for the history of the first pages. The redesign's pictures: `ui-mockups/smw-mix-all.png`, `smw-overworld-page-v2.png` beside the repo.*

Sizes in the game's pixels. On the Duo the second screen is the top one, 1920 x 1080: at the game screen's 4x that's 480 x 270 game pixels, 60 x 33 tiles. Other screens get the same pieces at their own whole-pixel scale: the frames keep their sizes and the pattern fills what's left.

**The collection page (overworld), as built.** The page is laid on the game's own lines (the game shows layer 3 from its second line, so the frame's top is line 39 as on the game screen). The pattern over the whole screen: each quarter of the page takes that quarter of the game's own pattern, so its edges are the game's. One frame from the game's frame tiles (corners `$92`, edges `$93` and `$94`, the shadow down its right and bottom as in the game), 52 tiles wide and 26 high, centred, where the game's is 28 x 21:

```
 pattern ......................................................
 [Mario]  x 5   YOSHI'S ISLAND 2                               .
 +----------------------------------------------------------+ .
 | 12 / 96            [!] [!] [!] [!]                       | .
 | YOSHI'S ISLAND 1   star         DONUT PLAINS 1  star key | .
 | YOSHI'S ISLAND 2   star         DONUT PLAINS 2  star key | .
 | YOSHI'S ISLAND 3   star         DONUT GHOST HOU star key | .
 | ...                             ...                      | .
 +----------------------------------------------------------+ .
 ..............................................................
```

- The top bar sits on the frame as in the game: Mario at its left, the lives, the level's name.
- First row inside: the totals, exits on the left (`12 / 96` in the font's digits, the file select's star at 96), the four ! blocks after them.
- Then the list in two columns of 200, each row 16 high: the cursor's place (8), the name (19 tiles, 152), the star (16), the keyhole and key (24). On the Duo's top screen eleven rows a column, so 22 levels show at once of the 72 there can be.
- **Whichever screen the list is on** (the game can be on either: the owner, Dec 1, 2026, after swapping them on the Duo, where the list came out at 2 to one): the page is drawn at the game screen's own size if two columns fit there (424 of the game's pixels across), else at the biggest smaller size they fit at, down to half the game's; else one column as big as it fits. On the Duo that is 4 to one on the top screen (the game below at 4:3 is 5 to one) and 3 to one on the bottom screen, 14 rows a column. The top bar stays at the game's own columns whatever the frame's width.
- The list runs down the left column and carries on at the top of the right, and scrolls up and down as one. A group's rule takes a row.
- The highlighted row: the title menu's cursor triangle at its left, blinking as the game's cursor does.

**The level page, as built so far (Dec 2, 2026).** The pattern, the top bar as on the overworld (Mario as the game draws him now, the lives, the level's name), and two frames the same height: the status on the left, the list in one column on the right (27 tiles; on a page too narrow for both, the status alone). In the status frame the status bar's own pieces are copied from where the game has them on screen (its layer 3 tilemap and tiles, in the level's own colours), so they are the game's drawing of its own numbers: top left MARIO and the lives, under them the Dragon Coins of this visit, then the star and the bonus stars in the tall digits; top right TIME and the time, the coins, the score. In the middle the reserve box (the game's own box tiles) with its item, drawn from the ROM's sprite tile and palette for it (`$00:8DFA`, `$00:8E02`; the star in yellow, where the game flashes it). A tap anywhere in the band the box stands in (the frame's width, 48 high) drops the item. To the box's right, SMW-16's key at twice its size, for levels with a secret exit. Under the box, the four ! blocks. The frame's lower half is empty until the strip, the run meter, Yoshi and bosses are built. The sketch below is the first proposal, kept for those.

**The level page (first proposal).** The pattern over the whole screen, two frames side by side, the same height as the overworld's:

```
 +-- status, 26 tiles ------+  +-- list, 28 tiles -----------+
 | YOSHI'S ISLAND 2   [key] |  | YOSHI'S ISLAND 1   star     |
 | MARIO x 5      * x 12    |  |>YOSHI'S ISLAND 2   star     |
 | TIME 393    coin x 57    |  | YOSHI'S ISLAND 3   star     |
 | (c)(c)(c)( )( )   123450 |  | ...                         |
 |        +------+          |  |                             |
 |        | item |  [Yoshi] |  |                             |
 |        +------+  mouth > |  |                             |
 |      > > > > > > [P]     |  |                             |
 | boss: hits left          |  |                             |
 | [!] [!] [!] [!]          |  |                             |
 | S-----o------M--------G  |  |                             |
 +--------------------------+  +-----------------------------+
```

- Left, the status (208 wide inside): the level's name with SMW-16's mark at its right; the status bar's own words and numbers, spread out; the reserve box in the middle, its touch area the whole band it stands in (the box alone is 8 mm on the Duo); Yoshi to its right while riding; the run meter under the box; a boss's hits on their own row, only in a boss room; the ! blocks; the progress strip along the bottom, the frame's width (a 20-screen room is 10 pixels a screen). A vertical room's strip stands along the status frame's right edge instead.
- Right, the list in one column (224 inside), scrolled to the level being played. No totals row here (they're on the overworld), so 12 rows show.

**Art (proposed), all from the game:**

- Strip: the line is the frame's top edge tile (`$93`); Mario is his small standing sprite from the player graphics in RAM; the midway gate and goal posts are the level's own tiles where its tile set has them, else from the ROM's graphics files (to confirm in step 2).
- Run meter: layer 3 tile `$12E` (the title menu's cursor triangle) six times and `$16F` (the boxed P), both in video memory wherever the status bar's font is.
- Marks: the goal tape and the keyhole and key are sprites; in a level whose sprite set hasn't loaded them they come from the ROM's graphics files.
- Yoshi: his head from his own sprite tiles; the wings, his fireball and the stomp's dust from theirs.

## How it's found (measured in the harness, Dec 1, 2026, USA)

Every address was checked against the running game: read while the game showed the value, changed with `poke` to see the game's picture follow, or set by the game itself doing the thing. "Code" means read from SMWDisX only, not yet seen in the harness.

| What | Address | Measured |
|---|---|---|
| Game mode | `$7E0100` | `00`-`07` Nintendo presents and the title, `08` file select, `09` file erase, `0A` player select, `0B`-`0D` loading the overworld, `0E` overworld, `0F`-`13` loading a level (`11` loads it), `14` level, `15`-`17` game over and time up, `18`-`1B` castle scenes and credits, `1C`-`29` the ending. Seen: 05, 07, 08, 0A, 0C, 0E, 0F, 11, 12, 13, 14; the rest from SMWDisX's table |
| Paused | `$7E13D4` | 1 while paused. Start works again after `$13D3` counts down from `$3C` |
| Message box | `$7E1426` | 1 while the intro's message is up |
| Current player | `$7E0DB3` | 0 Mario (Luigi not tried) |
| Power-up | `$7E0019` | 0 small (others: code) |
| Reserve item | `$7E0DC2` | 0 none, 1 mushroom, 2 flower (poked: the game draws each in the box). Select drops it the same frame: `$0DC2` reads 0 on the frame Select is first held; the item is on screen under the box 8 frames later. While paused, Select does nothing |
| Lives | `$7E0DBE` | stored minus one: 4 with 5 shown; `$62` shows 99 |
| Coins | `$7E0DBF` | `$39` shows 57 |
| Score | `$7E0F34`, 3 bytes | `$003039` shows 123450: shown x 10. Luigi's `$0F37` (code) |
| Bonus stars | `$7E0F48` | `$0C` shows 12. Luigi's `$0F49` (code) |
| Timer | `$7E0F31`-`$0F33` | three digits, 3 9 3 with 393 shown. `$0F30` counts frames |
| Dragon Coins this visit | `$7E1422` | what the status bar shows: 1 to 5 as each coin was touched. `$1420` counted the same in this test (the handoff's address; SMWDisX: the scoring counter) |
| Dragon Coins, all 5 | `$7E1F2F`, 12 bytes | translevel n at byte n >> 3, bit `$80` >> (n & 7): the fifth coin in Yoshi's Island 2 (`$2A`) set byte 5 to `$20`. Kept through dying. **Not in the save** |
| 3-up moon | `$7E1FEE`, 12 bytes | same layout. With Yoshi's Island 1's bit set, the game doesn't build the moon (its tile `$6E` at the place the ROM's data gives becomes `$25`). **Not in the save** |
| 1-up checkpoints | `$7E1F3C`, 12 bytes | same layout (code). **Not in the save** |
| Level settings | `$7E1EA2` + translevel | bit 7 beaten, bit 6 midway passed, bits 0-3 the paths walked. Beating Yoshi's Island 2 for real: `$8A`. Dying after its midway: `$42`, set on the way back to the overworld, not when the gate is touched. Bit 6 is cleared when the level is beaten (code). The low bits are set by walking over a level without entering it (`$02` on Yoshi's Island 2), so they don't mean "entered". **There is no entered bit** |
| Events | `$7E1F02`, 15 bytes | event n at byte n >> 3, bit `$80` >> (n & 7): Yoshi's Island 2's exit (event 3) set byte 0 to `$10` |
| Exits found | `$7E1F2E` | 1 after that exit. One more for each event newly set. The file select shows it; at 96 with a star |
| Switch palaces | `$7E1F27`-`$1F2A` | green, yellow, blue, red. Yellow (`$1F28`) measured: Yoshi's Island 2 loads its four yellow ! blocks solid. The others: code |
| Submap | `$7E1F11` | 1 on Yoshi's Island, 0 on the main map, 3 in the Forest of Illusion. Luigi's `$1F12` (code) |
| Overworld position | `$7E1F17`, `$1F19` | pixels: Yoshi's House is `$68`, `$78`. `$1F1F`, `$1F21`: the same in tiles (6, 7). Luigi's four bytes on (code) |
| The level Mario stands on | `$7ED000` + tile index | the game's own table, a translevel a tile. Index: (x & 15) + (y & 15) x 16 + `$100` if x >= 16 + `$200` if y >= 16, + `$400` on a submap. `$28` at Yoshi's House |
| Translevel | `$7E13BF` | set as the level loads (mode `$11`): `$2A` for Yoshi's Island 2, `$29` for 1. 0 in the intro |
| The room being loaded | `$7E17BB` | the room's low byte while mode is `$11` (6 for room `$106`), 0 afterwards. The game keeps no room number during play: RetroDS notes it at load. Sub-rooms: to confirm in step 2 |
| Mario's X / Y | `$7E0094`, `$0096` | `$10`, `$160` at Yoshi's Island 2's start; X `$A10` touches the midway the ROM's data puts at tile 161 |
| Room size | `$7E005D` | `$14`: 20 screens, as the room's header says. Vertical: `$5B` bit 0, `$5F` screens (code) |
| Midway reached | `$7E13CE` | 1 on touching the gate |
| Star, P-switch | `$7E1490`, `$14AD`, `$14AE` | poked: Mario sparkles and the timer counts down (`$FF` to `$FC` in 10 frames); `$14AD` counts down the same |
| Yoshi | `$7E187A` riding, `$13C7` colour | code only: not seen yet |
| Run meter | `$7E13E4` | 0 standing; +2 a frame at full run (from about 28 frames after the pad and Y are first held), stops at `$70`; -1 a frame when Mario lets go. A jump at `$70` is the take-off jump: `$149F` (the take-off timer) set to `$50`, `$72` reads `$0C`. Below `$70` an ordinary jump. So six arrows at `$10`, `$20` ... `$60` and the P at `$70` |
| Yoshi's mouth | `$7E18AC`, `$160E` + Yoshi's slot (`$18DF` - 1) | code only. `$18AC` not 0: something is held, the sprite in slot `$160E`. For a shell (sprite number below `$0D`) the game sets, every frame, `$141E` = 2 (wings; copied to `$1410` for drawing them) and `$18E7` = 1 (stomp) from a table by Yoshi's palette and the shell's (`$01:F137`), both for a flashing shell (`$187B` + its slot not 0). Fire is decided when he spits: a shell that is flashing, or red (palette bits `$15F6` & `$0E` = 8), or any shell in a red Yoshi's mouth |
| Boss hits | sprite tables, + the boss's slot | code only. Koopalings are sprite `$29`, which one in `$C2` + slot (0 Morton, 1 Roy, 2 Ludwig, 3 Iggy, 4 Larry, 5 Lemmy, 6 Wendy). Morton, Roy, Ludwig: `$1626` counts stomps, beaten at 3. Lemmy, Wendy: `$1534`, beaten at 3 (it goes up when the hurt animation ends, not on the stomp). Iggy, Larry: no count. Reznor (sprite `$A9`, slots 4 to 7): `$151C` is 1 for each one knocked off. The Big Boo (sprite `$C5`): `$1534`, beaten at 3. Bowser (sprite `$A0`): `$187B` is his hits left in the phase, 2 each for three phases; which phase is only in his state (`$151C`: 7, 8, 9 while he attacks, other values in between), so a total needs remembering |
| The page's art (the redesign) | ROM and video memory | Layer 3's tiles from graphics files 28 to 2B (the same 512 the game has in video memory); the status bar's colours `$00:B170` (`StatusBarColors`); the reserve box's frame tiles `$3A`, `$3B`, `$4A` as `StatusBarRow1` to `4` lay them. A level's tiles from `Map16Common` (`$0D:8000`, 8 bytes a tile) drawn from video memory (layers 1 and 2's graphics at `$0000`) in the colours of the game's copy at `$0703` (colour `$64` from `FlashingColors`, `$00:B60C`, by the frame counter `$14`, as the game sends it straight to the screen): the Dragon Coin `$2D` over `$2E`; the posts object's tiles at `$0D:B212` (midway, then goal), the midway tape `$35` and `$38`. Measured: the midway's tape drawn until `$13CE`, gone after |
| Backdrops | video memory | Layer 2's tilemap at video RAM `$6000`, 64 x 64: in a level its background, 27 rows of 16 (432 lines; below them the tilemap isn't the background), over the back area colour `$0701`; on the overworld the map itself, its top left the sea (Yoshi's Island and the main map; the other maps' top left isn't sea), kept once seen |
| The overworld's level tiles | memory and ROM | The map's layer 1 Map16 numbers in work RAM at `$C800` (`Map16TilesLow`, the same index as `$D000`), each drawn from `OWL1CharData` (`$05:D000`) and video memory: a castle beaten shows ruined, a palace pressed shows pressed. The tile above is drawn too where the level's own tile carries on upward (a tower's top, a ruin's flag) |
| What's on the cartridge | `$7E1F49`, 141 bytes | the game's copy of the file as last saved: equal to `$1EA2` on a new game, different after an exit that didn't save. A game over copies it back over `$1EA2` (code) |

**The save file** (code, and three made files the game accepted): cartridge RAM is 2 KB. File n (1 to 3) is 143 bytes at (n - 1) x 143, and again at that + 429: the 141 bytes of `$1EA2`-`$1F2E`, then a word that makes the bytes' sum plus it `$5A5A`. `tools/smw_save.py` makes them; the file select showed its three as 6, 15 and ★96, and their overworlds came up with the paths, flattened castle and autumn colours those events give.

**Entering a level:** A on a level tile; mode goes `$0E`, `$0F`, `$10`, `$11` (30 frames after A: `$13BF` set), `$12`, `$13`, `$14`. SMW-3's record is taken at mode `$11`.

## The data

### The levels (which there are, their numbers, their maps)

- `OWL1TileData`, `$0C:F7DF`, `$800` bytes, uncompressed: the overworld's layer 1 tiles. The first `$400` are the main map, the second the six submaps in one 32 x 32 grid; each half is four 16 x 16 quarters (the index above). The game copies it to `$7EC800` and changes it there as events open paths.
- Tiles `$56` to `$80` are level tiles. The game numbers them 1, 2, 3... in the table's order as the overworld loads (`CODE_04D7F2`), into `$7ED000`: that number is the **translevel** (92 of them). `tools/smw_records.py` makes the same table from the ROM: byte for byte the game's.
- Its room: the translevel below `$25`, else translevel - `$24` + `$100`.
- Not levels: tiles `$5A` and `$5F` (Star Road), `$5B` (pipe): 13 of the 92. That leaves 79.
- Which map: the main map for the first half. For the second, the submap whose view holds the tile: `$04:9A0C` has the six submaps' layer 1 scroll (x, y): (-17, -40), (-17, 128), (-17, 296), (240, -40), (240, 128), (240, 296) for submaps 1 to 6 (Yoshi's Island, Vanilla Dome, Forest of Illusion, Valley of Bowser, Special, Star World). By this, Donut Secret 2 and Chocolate Secret are on the Valley of Bowser's map (the pipe-only pockets); not yet seen in the game.
- Oddities: translevels `$17` and `$19` on the main map have no event and a leftover name; `$36` (Valley of Bowser, event `$43`) has no name. They're only ever listed if the game records them.

### Names

`LevelNames`, `$04:A0FC`, 2 bytes a translevel: three picks (bits 8-12, 4-7, 0-3) through the offset tables at `$04:9C91`, `$04:9CCF`, `$04:9CED` into `LevelNameStrings`, `$04:9AC5`. A string is layer 3 tile numbers, the last with bit 7 set, drawn from layer 3's second page of tiles (the border adds `$100`; the first page's `$00` on is the status bar's own font, digits first). Letters are tiles `$00`-`$19`, space `$1F`, digits 1 to 7 `$64`-`$6A`, `#` `$5A`, `'` `$5D`, `-` `$1C`; "ILLUSI" and "YELLOW" are squeezed into six and five special tiles (`$32`-`$37`, `$38`-`$3C`). The border writes the first 19 tiles at row 4, columns 11 to 29 of layer 3 (measured in video memory: YELLOW SWITCH PALACE and FOREST OF ILLUSION 1 are the tool's tiles exactly; the first has a stray "3" the 19 cuts off).

### Exits

- `$05:D608`, a byte a translevel (`$5D` of them): the event its normal exit sets, `$FF` for none. The secret exit sets the next event. 86 events are used; counting levels' exits gives 100, of which Yoshi's House, the Front Door, the Back Door and translevel `$36` can't be finished: 96.
- **A level has an exit to record** (SMW-3) when it has an event and something in its rooms ends it: a goal tape, a keyhole, a goal sphere, a Koopaling (sprite `$29`), Reznor (`$A9`) or a switch palace's switch (extended objects `$8A` to `$8D`: green, yellow, blue, red). That is 72 levels, and 72 + 24 secret exits is the game's 96. Yoshi's House and Bowser's doors have an event but nothing that ends them; the Top Secret Area has no event.
- **A level has a secret exit** when its event + 1 isn't another tile's event. That gives exactly the 24: Donut Plains 1 and 2, Donut Ghost House, Donut Secret 1, Donut Secret House, Cheese Bridge, Chocolate Island 2 and 3, Vanilla Dome 1 and 2, Vanilla Secret 1, Forest of Illusion 1 to 4, Forest Ghost House, Valley of Bowser 2 and 4, Valley Ghost House, Star World 1 to 5. The tile's colour (red or yellow dot) isn't used: ghost houses and Star World tiles don't show it.
- Found or not: the events' bits (`$1F02`).

### What's in a level (Dragon Coins, moon, checkpoints, midway, goal)

The collection page no longer uses the Dragon Coins, moon and checkpoints (the owner, Dec 1, 2026); the midway and the goal are for the strip. Kept here because it was measured.

- Rooms: `Layer1Ptrs`, `$05:E000`, 3 bytes a room (512). 5 header bytes (screens in byte 0's low 5 bits; the level mode in byte 1's, vertical for modes 3, 4, 7, 8, 10 and 13 by `$05:8417`), then objects of 3 bytes until `$FF`: `NBBYYYYY bbbbXXXX SSSSSSSS` (N: next screen; object number BB bbbb; X and Y swap in vertical rooms). Object 0 is an extended object numbered by its third byte: 0 a screen exit (a fourth byte: the room it leads to; bit 1 of byte 2: through the secondary exit table `$05:F800`, + `$100` on a submap), 1 a screen jump, **`$18` the 3-up moon, `$19`-`$1C` the four 1-up checkpoints, `$41` a Dragon Coin, `$46` the midway gate.**
- Sprites: `$05:EC00`, 2 bytes a room (bank 7): a header byte, then 3 bytes each until `$FF` (`YYYYEEsy XXXXssss number`): **`$7B` the goal tape** (extra bits set: the secret one), `$0E` the keyhole, `$4A` the goal sphere.
- A level's rooms are found by following its screen exits. Leftover exits in the data can add a room the game never reaches, so the tool can count too much: it finds more than five coins in 9 levels. Its seven moons are the game's seven; the coins and checkpoints of each level are still to check against the game (step 2).
- From the ROM (the three odd tiles aside, 76 levels): 47 have five Dragon Coins or more; Valley of Bowser 2 (3), Way Cool (4) and Chocolate Secret (1) have some but can never complete; 7 have a moon (Yoshi's Island 1, Donut Plains 4, Vanilla Dome 3, Cheese Bridge, Forest Ghost House, Chocolate Island 1, Valley of Bowser 1); 13 have 1-up checkpoints; 34 rooms have a midway gate.
- Checked against the game: Yoshi's Island 2's five coins and midway at the tool's places (Mario put there, the game counted each), Yoshi's Island 1's moon tile at its place in the game's level memory, the goal tape (the game ended the level as Mario ran through tile 302).

### Order by the paths (SMW-5)

`set_order` in `src/smw.c` and `tools/smw_records.py` (the same list from both: `smwlevels`). The overworld as a graph: nodes are layer 1 tiles `$01` to `$86` (path tiles are below `$56`, level tiles `$56` to `$80`, `$81` and `$82` the destroyed castle and pipes; higher tiles are scenery). Ways between them:

- tiles side by side;
- the 14 places where Mario walks from one map onto another (`$04:9964`, 5 bytes each: y, x, map; where to at `$04:99AA`);
- the 27 pipes and stars (`$04:8431` x and map, `$04:8467` y; where to `$04:849D`, `$04:84D3`). A star (tiles `$5A`, `$5F`) costs more than any walk, so it's the last way anywhere;
- **the game's hard-coded paths** (`HardCodedOWPaths`, `$04:9078`: five pairs of translevels the game walks Mario between by its own list of steps). Chocolate Island 3 and its fortress are one pair: there's no path tile between them, even with every event done, which is why a first try without this table left the end of the main map and the Valley of Bowser reachable only by star.

Maps are ordered by the nearest of their levels from Yoshi's House, not counting a pocket (a level joined to no other on its map by plain paths: Donut Secret 2 and Chocolate Secret sit on the Valley of Bowser's map and would bring it forward). On a map the list starts there and goes on to the nearest level not yet listed. In the USA game that gives: Yoshi's Island 1 to 4 and Iggy; the main map from Donut Plains 1 through the Vanilla Secrets, the bridges, Forest Fortress, Chocolate Island to the Sunken Ghost Ship (the Yellow Switch Palace last: it's a pocket); Vanilla Dome; Forest of Illusion; the Valley of Bowser from 1 (its two pockets last); Star World 1 to 5; Gnarly to Funky.

Rough edge: tiles side by side are joined even where the game's path doesn't turn that way, so a distance can be a few steps short. It costs a few thousand tiles, once, when the ROM is opened.

### The marks' art

- **The star:** the power-up star, the 16 x 16 at sprite tile `$48` of graphics file 00 (`PowerUpTiles`, `$01:C609`), in sprite palette 2 (yellow: in the game it flashes through several). Tried and dropped: the goal tape (tiles `$D4`, `$D5` of file 01, `$01:C12D`) and the goal posts (the levels' tiles `$A0` to `$A3` of file 17; the far post in level palette 4, the near one in 7).
- **The keyhole:** tiles `$EB` over `$FB`, palette 0 (`$01:E23A`). **The key:** the 16 x 16 at tile `$EC`, palette 0.
- **The ! blocks:** as the switch palace's message draws them (`$05:B29B`): tiles `$A7` / `$B7` of graphics file 14, mirrored, for a pressed one; the dotted outline `$AD` (yellow, red) or `$BD` (blue, green) four ways for one not pressed; sprite palettes 2 to 5 (yellow, blue, red, green).
- **Graphics files** are the game's own compression (LC_LZ2); their addresses are three tables at `$00:B992`, `$00:B9C4`, `$00:B9F6` (low, high, bank), 3 bits a pixel.
- **Colours:** the overworld's layer 3 colours `$08`-`$0F` and `$18`-`$1F` at `$00:B5EC` (16 words); sprite palettes 0 to 5, colours 2 to 7 each, at `$00:B280` (colour 1 is white); the title cursor's outline and fill at `$00:B636`. Mario's own ten colours (`$86` on) aren't in the game's palette copy: the game sends them from the ROM each frame, from where `$7E0D82` points.
- **Not found yet:** a mark is drawn at a quarter of its brightness.

### The overworld border

- It's **layer 3**: tilemap at video RAM `$5000` (32 x 32), 2 bits a pixel, tiles at `$4000`. The pattern is tile `$FE` (plain) with `$95`, `$96`, `$97` (star, flower, mushroom) scattered; the frame is `$92` (corners), `$93` (top and bottom), `$94` (sides), its shadow `$D4`-`$D6`; the map's window and Mario's corner are tile `$FC` in palette 3 (see-through); the `x` before the lives is `$8F`.
- **In the ROM:** `OWBorderStripe`, `$04:A400`, in the game's stripe format (video RAM address high byte first, a direction and repeat flag with the length, then the tiles). The whole border, pattern included, is this one stripe.
- **Its tiles are in video memory in levels too:** the 512 layer 3 tiles at `$4000` are byte for byte the same on the overworld and in Yoshi's Island 2. The status bar's font is the same tiles. So in a level only the tilemap (the ROM's stripe) and the colours are needed.
- **Colours:** layer 3 palettes 6 and 7 (colours `$18`-`$1F`) for the pattern, frame and text, and 3 (`$0C`-`$0F`) for the shadow. On the overworld: `7393 573B 7FFF 0000`, `7393 0000 573B 7E6C`, and `7393 3E75 3212 25AF`. In a level those colours are the level's, so the page takes them from the ROM: `$00:B5F4` on (found by searching for the measured values; the table's layout to pin down in step 2).
- **The top bar:** the lives and name are written into layer 3 as the game goes (the game's stripe buffer, `$7F837D`): `x` at column 7, the lives' digits from column 8 (digits are tiles `$22` + n), the name from column 11, all on row 4.
- **Mario in his corner** is sprites, not layer 3: two 16 x 16 sprites at x 30, y 5 and y 21, tiles `$00` and `$02`, palette 0, the same walking frames as in a level. Those tiles are the player's own, copied into video memory every frame from the player graphics in RAM (`$7E2000`), so they're there in levels too. Sixteen blank 8 x 8 sprites (tile `$7E`) sit in the corner under him.

### The status bar (for the level page)

Layer 3 too, at the top of the same tilemap. The game keeps its changing tiles in RAM at `$7E0EF9` and copies them in every frame; the fixed rows are in the ROM at `$00:8C81` (`StatusBarRow1` to `4`). The item in the box is a sprite. To measure in step 2: each field's tiles and the box's sprite.

### For hacks later

Nothing is built for hacks. What step 1 did to keep the door open: every table above is read from the ROM by address, in one place (`tools/smw_records.py`'s constants), and the game is told by its CRC32 in one place. What Lunar Magic is known to move (from its documentation, not measured here; to check when hacks come in):

- **Level names:** its own table of full names with a new drawing routine, in place of the three-piece table.
- **Level data:** `$05:E000`'s pointers stay but point into expanded banks; sprite data gets a bank byte of its own; screen exits and secondary exits are widened (rooms above `$FF`, more secondary exits), so "+ `$100` on a submap" no longer holds.
- **The overworld:** layer 1 tiles stay at `$0C:F7DF`, but the level a tile leads to can be set freely, and layer 2 and the events are compressed and moved. The exit total can differ from 96.
- **Graphics:** layer 3 and sprite graphics can be replaced (ExGFX), so art must come from video memory or the ROM's file table, never from fixed offsets.
- It also keeps the current room's number in RAM, which the original game doesn't.

## The plan

1. **Step 1 (this page):** rules, measurements, the Python reference and test saves. Stop for the owner.
2. **The collection page:** built Dec 1, 2026 (`src/smw.c`, `src/game_smw.c`, the profile, the harness's `smw` commands, `check-games.sh --smw`). Its own test build.
3. **The level page,** each part its own test build, in this order (the owner, Dec 1, 2026): the status and the reserve tap with SMW-16's mark (built Dec 2, 2026: `mw_keys`, `smw level`, `smw drop`, `smwstatus`, `smwdrop`); the strip; the run meter; Yoshi; bosses.
4. **Stretch:** the item falling across the gap.

### On the device (what to check, the level page's first part)

- Going into a level, the overworld's page stays until the level is up, then the level page shows; through a pipe it stays as it was until the next room is up; back on the overworld the list page returns.
- The status's numbers move with the game screen's (time, coins, score, lives, bonus stars, Dragon Coins as they're collected).
- With an item in reserve, a tap on the box drops it exactly as Select does; a tap does nothing while paused, in a message box, or with the box empty.
- In a level with a secret exit (Donut Plains 1), the big key shows dark, and lit once the secret exit is found. No key in Yoshi's Island.
- The list beside the status shows the level being played with the cursor; a drag scrolls it.
- Both ways round (the game on the bottom screen, and on the top one).

### On the device (what to check, the collection page)

- The page comes up on the overworld on the second screen, the logo everywhere else (title, file select, in a level).
- Its top bar is the game's: Mario walking, the lives, the name changing as Mario arrives on a level.
- Levels appear once entered (go into one and come back out by dying or Start and Select), with the star dark until beaten; the key only on levels with a secret exit.
- The list follows Mario from map to map; a drag scrolls it and it stays until he moves to another level.
- The size of the page's pixels beside the game's (question 1).
- A save state made on the overworld and loaded again keeps the list.

## Test files

In `test-data/super-mario-world/` (see its `README.txt`): a new game on the overworld with its RAM and the game's own picture (the border's reference); Yoshi's Island 2 just entered, with a reserve mushroom, and with five Dragon Coins and the midway; the overworld after the game itself ended that level, and after dying past its midway; `harness-saves.srm` (three files: 6, 15 and 96 exits) and one with Mario placed on the Yellow Switch Palace and Forest of Illusion 1.

Still wanted from the owner's own play: the main map partway through, a submap, riding Yoshi, Star World, a save with most of the game done.

## Not covered yet

- Everything is USA only.
- Luigi and two-player games; power-ups other than small; the cape, fire and star in the reserve box.
- Yoshi (riding, colour, the mouth, the three powers) and every boss counter are from the code only: none seen in the harness. Whether fireballs change a Koopaling's count isn't read yet.
- The run meter is measured on the ground only: not with the cape, swimming, on Yoshi or climbing.
- Sub-rooms (how the room number is told after a pipe), vertical rooms, castles, ghost houses, boss rooms, Bowser, the credits, a game over: read in the code, not played in the harness.
- Whether loading another file without switching the console off clears the three collection tables.
- The 1-up checkpoint table and three of the four switch palace bytes are from the code only.
- The level page through pipes and doors, in castles and boss rooms, and with Luigi: not tried. The status's Dragon Coins and two-digit bonus stars: copied like the rest, not yet seen filled.
- The entered record across the game's three files, and a file erased or started anew (the record of a file the game shows as empty is cleared at the file select): written, not yet tried.
- Dragging the list: not scriptable on the host, to try on the Duo.
- Level names are checked for four levels against video memory (Yoshi's House, Yoshi's Island 2, Yellow Switch Palace, Forest of Illusion 1), not all 79.
