# Menus and settings

How RetroDS's two menus and its settings work: the pause menu during a
game (`src/pause_menu.c`), the game list's Settings (`src/library.c`), and the
files settings are kept in (`src/config.c`, `src/main.c`). The settings
themselves, their keys, names, choices and notes, are one table,
`config.c`'s `settingsTable`; both menus draw their rows from it, so a row
reads the same in either.

## The pause menu

Opened by a tap on the game screen or the menu hotkey (Select + Start
on Android, where the system keeps HOME; the device's Back button also
opens it, `docs/ANDROID.md`, "Buttons"). The game pauses; the second screen
keeps its picture.

L3 opens nothing, as the hotkey button or not (the owner, Dec 17, 2026,
#164: it was pressed by accident when playing with the stick).

**Back (HOME on the desktop) inside the menu steps back, as B** (the
owner, Dec 13, 2026, #124): from a screen the menu opened (the cheats, the
patches, the achievements, a picker, the card after a screenshot) back to
the page it came from, and from a page the menu closes. In the bug
report's note, as B, it deletes the last letter (with nothing typed, it
skips the note).

Its pages are tabs along the top, switched with L1 / R1 or a tap. **L1 / R1
go round** (the owner, Dec 13, 2026, #123): L1 on the first tab goes to the
last, R1 on the last to the first. The L1 and R1 keys at the ends of the
tabs have their letters in the player's Color, as the A and B prompts, in
Barlow Bold Italic, as L2 / R2 on the bar:

| Tab | What's on it |
|---|---|
| **Game** | Actions, no settings (below) |
| **This game** | The game's own settings; only for a game that has some, second after Game |
| **Screens** | Game screen (with two screens), Game screen scale, Second screen scale, Gap between screens (with two screens), Match display rate, Pause menu |
| **Look** | Shader, Pattern strength, Overlays, Overlay style, Overlay colors and logo (a screen of its own) |
| **Controls** | Left stick as D-pad; what each button gives the game (Right, Bottom, Top and Left buttons, L1, R1, L2, R2, the four D-pad directions); Turbo speed |
| **Fast forward** | Rewind, Rewind length, Fast forward |
| **System** | Video clips and Clip frame rate (Android), Show FPS, Frame buffer, Run-ahead ([below](#run-ahead)), Save on quit, Auto-load, and last a button, **Submit a bug report**: the ten seconds before the menu opened and a note, saved in RetroDS's bug-reports folder (it replays on the PC: `docs/TESTING.md`) |

The rows are the `ROW(page, key)` list in `game_run_inner`. A page shows
eight rows and scrolls past that (the D-pad, or a finger dragged). A row
that can't change now is greyed out, passed over, and says why on its
note (`row_disabled`): Pattern strength with the shader off
or a CRT one, Overlay style
with overlays off, Clip frame rate with clips off, Frame buffer with
Run-ahead on, Second screen scale for
a game whose second screen RetroDS draws to fit, Rewind and Fast forward in
PlayStation games (they use L2 and R2).

**Shader** is off by default. **Basic scanlines** (Scanlines until Dec 24, 2026;
the owner's name, last in the list) is a pattern over every pixel
the player sees as the game's, on both screens: a page drawn as one picture takes it with the picture
(`ui_image_pixels`), one put together from pieces, or a cover over the
game's screen, has it laid over once at the end (`ui_shader_over`; each
game has a `<game>-scanlines` case). Not the Dreamcast's VMU, an LCD of
its own, nor RetroDS's menus.

**The CRT shaders** (#229, a trial: CRT gdv-mini, CRT pi, CRT zfast) are
kept apart from the patterns. A pattern only darkens what's already drawn; these read the
finished picture and draw it anew. They're on both screens (#238: on the
game's alone until Dec 25, 2026), one setting for the two:

- **The game's screen:** `draw_game` makes its picture in the game's own
  pixels, what covers part of it included (`ui_crt_begin`, `ui_crt_end`),
  and `crt.c` draws that at the game's place, at either Game screen scale.
- **The second screen's page** (every kind of page, the logo too: the owner,
  Dec 25, 2026, from pictures) is drawn as without a shader into a picture
  the screen's size (`ui_crt_page_begin`), and the shader runs over it once.
  It keeps its own detail: read at a television's lines alone, as the game's
  picture is, small numbers and a map zoomed out blurred. Only the lines and
  the glow are the shader's.
- **How many lines a page has, its module says** as it draws, with the call
  Basic scanlines use: `if (SHADER_ON) ui_shader_over(s, r, lines)`, or a
  picture drawn whole with `SHADER_ON`. They go on to the screen's edges.
  Two pages beside each other (Symphony of the Night's, sliding) each have
  their own. A page that says none stays plain, and the log says so.
  (`RETRODS_CRT_GAME_ONLY=1`, for measuring: the shader on the game's screen
  alone.)

On the Duo (**device**, Dec 26, 2026, Performance and High, Run-ahead 2, clips
off and on) gdv-mini on both screens held full speed in Donkey Kong Country
2, Super Metroid with its map dragged and Yoshi's Island, as with it on the
game's alone: about 0.1 ms more a redraw at most where the page moves all
the time, and nothing while a page stands still (it isn't redrawn).
In Standard (clips off) the second screen's changed nothing either; the
game's took Super Metroid, on the edge there, from 2 frames of Run-ahead to
1, then full speed.

Overlays, menus, notices and the Dreamcast's VMU aren't touched. gdv-mini is first in the list after Off (the
owner, Dec 24, 2026, from pictures). Shader still starts at Off, and the
shader hotkey turns on the last one chosen, Basic scanlines until then. They need SDL's OpenGL ES 2 renderer (every Android
device; on the PC, `SDL_RENDER_DRIVER=opengles2`). Where one can't run or
doesn't compile, the picture or the page is drawn with no shader and the log says why.
A Dreamcast picture of over 512 lines is drawn without.
With one chosen, Shader's note (Settings, Settings for this game, the pause
menu) is "CRT shaders work best in medium performance mode or higher. Not
tested on the Duo Lite or Pocket DS: use Basic scanlines there." (the owner,
Dec 24, 2026; on every device; "need" until Dec 26, when Standard was
measured with them on both screens and worked). Medium is the Duo's Performance, between Standard and
High Performance. It's advice, nothing is switched off: on the Duo in
Standard, a game that lowered Run-ahead held full speed with gdv-mini
(**device**, #229, #239).

**This game** holds Super Mario World's (Second screen backdrop, Second
screen panels, Run meter, Game screen status bar: SMW-20), Donkey Kong
Country's, Donkey Kong Country 2's and 3's (Game screen counters: DKC-7,
DKC2-7, DKC3-8; the third's Second screen backdrop too: DKC3-16), Yoshi's
Island's (Second screen backdrop, Baby Mario's crying, Countdown beeps:
YI-9, YI-18), Final Fantasy VI's (Party list on the game screen: FF6-2)
and a Dreamcast game's (Picture resolution, Anisotropic filtering,
Widescreen, Cable, Region, VMU size, Controller window). Each game's page
in `docs/games/` says what they do. The rows are its module's `settings`
(`src/modules.h`).

### The Game page

Two layouts, the **Pause menu** setting (Settings > Look and Feel, or
Screens here; always for all games; `pause_geom`):

- **Compact** (the default): on the left a card with the selected save
  slot's picture (‹ › on its sides, a swipe, or a tap on its dots for
  another slot), its name and when it was saved, Save and Load, and Undo
  under them; on the right Resume and Restart game (and Change disc, for a
  Dreamcast game on more than one: docs/games/dreamcast.md, DC-16), the tools (Cheats, Take
  screenshot, Save clip when clips are on, Achievements when RetroAchievements is on),
  then Close game and Close RetroDS.
- **Gallery**: Restart game and Resume along the top; the slots as a strip
  of pictures, five at a time (swipe for more, tap to pick), with Save to
  Slot N, Load Slot N and Undo under them; the rest as round buttons along
  the bottom.

Each slot's picture is the game as it was saved, kept beside the state as
`<state>.png`; an older state without one shows the game's logo. Undo is
always there, greyed until there's something to undo: Undo load (back to
the game as it was before the load) or Undo save (the state that was saved
over, with its picture), kept until the game closes. The save and load
hotkeys use the same undo.

Restart game, Load, Save over an existing state, Close game and Close
RetroDS ask first: the button turns amber and asks ("Load Slot 2?",
"Close game?"), the note says "Choose it again to ...", and moving away or
closing the menu calls it off.

Take screenshot and Save clip end on a card with the picture and three
buttons where the face buttons sit: Share (Y; Android's share sheet),
Cancel (B; deletes it) and Save (A or START). Screenshots and clips go to
`Pictures/RetroDS` on Android.

Close game is there when the game was started from the game list (not
from a frontend). Patches isn't on the menu; Submit a bug report is the last row of its System page.

### Achievements

The Game page's Achievements (with RetroAchievements on: `ra.c`'s page,
`pause_menu.c` draws its header; #84, the owner's picks, Dec 10, 2026). Two
layouts, the **Achievements page** setting (Settings > Look and Feel >
Achievements, for all games; `ra_page`):

- **List** (the default): rows as the settings pages': the badge, the
  title, the description, the points ("Unlocked" in the accent under
  them, or the achievement's progress where RetroAchievements gives it);
  the selected row a key of the accent. With two screens, the second shows
  the selected one large (its badge, Unlocked or Locked, the title, the
  whole description, the points, the date it was unlocked or its
  progress, how many players have it) and, along its bottom, the set's
  **Recently unlocked**: its five latest, newest first. With one screen, A
  (or a tap on the selected row) opens that as a card over the page.
- **Grid**: the badges, the locked ones in their locked art, the selected
  one in a key of the accent, its title, description, points and date in a
  bar along the bottom. A (or a tap on the selected badge, or on the bar)
  opens it as a card. The second screen shows the set: the game's badge,
  its name, how many and how many points, a bar, and Recently unlocked.

Along the top: Back, then **All / Unlocked / Locked** with their counts
between the L1 / R1 prompts (L1 / R1 or a tap); under them, for a game
with subsets (Super Metroid's Bonus set beside its own), a **chip per
set** with how many are unlocked (L2 / R2 or a tap); the set's progress
and points, and the sort: **Set order**, **Recently unlocked**, **Most
points** (Y, or a tap on it). The D-pad moves (Up and Down in List, all
four in Grid; held, it repeats), a finger dragged scrolls, B goes back to
the Game page (B closes a card first). The set, the filter, the sort and
each set's selection are kept until the game closes.

Not signed in (the sign-in refused or never made): "Not signed in", that
the sign-in is on Settings > Integrations, and **Open Integrations**.
Integrations is in the game list's Settings, not the pause menu, so it
asks first as Close game does (amber, "Close game?"); chosen again, the
game closes as Close game would (Save on quit as set) and the game list
opens at Settings > Integrations, RetroAchievements' row.

**The notices** (an unlock, the game recognized with how far the player is,
a set completed, a status note such as the sign-in's) are drawn on the
second screen (Final Fantasy VI's on the game screen, FF6-6), for about
five seconds, their clock stopped under the pause menu. **Banner style**:
**Corner card** (the default: the badge large, the title and the
description on up to two lines each, the set's progress along the
bottom), **Card** (the badge in a ring of the accent, the kind above the
title, the description, the points on a key of the accent; the set's
progress for a recognized game) or **Pill** (one line: the badge, the
title, the points or Completed on a small key of the accent). **Banner
position**: top or bottom, left, center or right (the default, top right;
the owner's defaults, Dec 12, 2026); a notice slides
in from above or below, a Corner card at the left or right from its side.
An unlock from a subset says which ("Achievement unlocked · Bonus"); a
subset completed has its own "Set completed" with its name, the game's own
set "Game completed". All of it in the player's Light/dark mode and Color,
with no colours of its own.

### This game or all games

Every setting on the Screens, Look, Controls, Fast forward and System
pages can be changed for this game or for all games. A bar above the rows
reads **This game** / **All games**: the lit one is where a change goes.
With the bar selected, the note under the rows says so ("Changes here are
saved for this game only", or "for all games").

**L2 / R2 switch the bar** (the owner, Dec 13, 2026, #123): L2 lights This
game, R2 All games, whichever row is selected; the bar has their keys at
its ends, grey (L1 / R1 by the tabs are in the player's Color). Only while
the menu is open: in play L2 and R2 stay rewind and fast forward (the
PlayStation game's own buttons on a PlayStation game), and on the Game and
This game pages, with no bar, they do nothing.

| | for this game | for all games |
|---|---|---|
| Buttons | **A**, or Left / Right, with This game lit (**L2** lights it) | **Y**, or A / Left / Right with Y held or All games lit (**R2** lights it) |
| Touch | a tap on the row (the left arrow steps back) with This game lit | tap All games on the bar first, then the row |

- A row with a value of its own for this game wears a **Game** tag.
  **X**, or a tap on the tag, takes it away: the row goes back to the
  value for all games ("Same as all games again").
- Stepping this game's value round to the value for all games also takes
  this game's own away.
- A change for all games while this game has its own value is kept for
  the other games; this game keeps its own, and the note says so.
- Pause menu is always for all games (the app's, not a game's): a change
  goes to all games whichever is lit, it never wears a Game tag, and its
  note starts "Always for all games.".
- On the This game page, Super Mario World's, the two Donkey Kong Country games' and Yoshi's Island's rows
  are always saved for this game, whichever is lit (their module's
  `settingsOwn`). Final Fantasy VI's Party list and a Dreamcast game's
  rows follow the menu's scope like any other row: with All games lit,
  a change is saved for all games (a Dreamcast game's rows: for every
  Dreamcast game).
- Video clips and Clip frame rate are a game's own like the rest (the
  owner, Dec 10, 2026, #66): each game can keep its own, and clips start
  with them when the game does.

The game list's Settings has no bar: everything changed there is for all
games.

## The game list's tabs

(#194; the owner's picks, Dec 27, 2026, from pictures the app drew.
`consoles.c` says which tabs there are and what each console looks like;
`library.c` keeps the games sorted by tab, then by name.)

- **Words, in this order: SNES / PSX, Dreamcast, Xbox.** A tab is there only
  when it has games. With one tab there's no bar, and L1 / R1 go a screenful
  up and down. PlayStation games have a tab of their own, PSX, from four on
  (`CONSOLE_PSX_OWN_TAB`); single-screen ones count when they're listed. With
  games of only one of the two, the first tab says just SNES, or just PSX.
- **The bar floats over the games** as the dock does: the lit tab a key in the
  menus' color, the others in the dock's glass, L1 and R1's keys at the ends
  (on glass too in the light theme). The games scroll on under it; a name
  behind it fades out. The chosen game always stops below it. A touch on the
  bar is the bar's, never the game's under it; a drag from there scrolls.
- **L1 / R1 go round the tabs,** from the dock too; a tap on a tab, or on
  either key. Each tab keeps its game. RetroDS opens on the tab lit last,
  with the last game played chosen if it's in that tab
  (`states/list_tabs.txt`); back from a game, on that game.
- **A list longer than three screenfuls has its letters down the right side,**
  the chosen game's lit; with that game scrolled off the screen, the first
  one's showing. # is a digit or a sign, "…" a letter of another alphabet. A
  tap, or a finger drawn along them, goes to a letter's first game. Up or Down
  held for a second and a half goes a letter at a time.
- **The top screen's logo is the console's,** whatever Color is: RetroDS's,
  blue for a PlayStation game; RetroDC's for a Dreamcast one; RetroDX's for
  NFL 2K5. It fades from one to the other, and is the one over a game's
  start and closing too, its underline the color of the logo it leaves.

**Color: Automatic** (the default) is the chosen game's console's own: red,
blue, orange, and RetroDX's green for an Xbox game. It's the list's, the
game's page's, Wipe's band's (Game start animation) and the pause menu's; Settings
and Help have the chosen game's. A player who once stepped Color to one of
the others keeps it, red too: only then is `accent` in `states/prefs.cfg`.
NFL 2K5's list tile and page are RetroDX's green with a color chosen too
(#128). No text says "RetroDC": players would look for another app.

## The console menu

(#269; the owner's picks, Dec 28, 2026, 1A, 2B, 3A, 4A, from pictures the app
drew. `conmenu.c`: which console is chosen, how it turns, its drawing;
`conlogo.c`: the logos; `library.c`: the dock, the way in and out.)

The floor above the game list: the consoles there are games for. With games
for one console only there's no menu, and B in the list quits.

- **RetroDS opens on it,** the console used last chosen (the one the list was
  on), so A goes straight into its games. Look and Feel > Menus > **RetroDS
  opens on** (`open_on`): Consoles, or Games, the list on the tab used last.
  After the first start's setup it comes behind the band. Never after a game:
  closing one goes to the list, and a frontend's game never shows either.
- **The list's screen:** a tile for each console, as large as the grid's, two to
  a row, in the middle; the chosen one a key in the menus' color (Automatic:
  its console's own). Super Nintendo and PlayStation each have one, also while
  they share a tab. The dock has no list / grid button here.
- **The other screen:** the console in 3D on black in both themes, lit and
  turning slowly (clockwise from above, once round in 15 seconds), its name and how many games at the
  bottom left; NFL 2K5's says it plays in RetroDX. **A finger turns it,** its
  front staying under the finger, tips it a little up and down, and it carries on
  and slows down as the lists do (Scrolling), then turns by itself the way it was
  flicked. **Two fingers zoom in,** up to 2.4 times, the words out of the way;
  let go, zoom and tilt drift back. A console is got ready a step a frame
  (`con3d_want`), and comes out of the dark once it's there. A device that can't
  draw it (no OpenGL ES 2) has the console's logo there.
- **A, or a tap on a tile, goes in:** the console's tab, on the game chosen there
  last if it's that console's, else its first. **B in the list comes up,** or the
  dock's third round button. (On the Dreamcast tab a fourth, a VMU, opens VMU
  Manager: #207, docs/games/dreamcast.md, DC-23.) The tile grows into the list and the console comes at
  the player as the game's art comes in; up is the same, the other way (0.4 s; a
  button pressed meanwhile counts at once). B here quits.
- Settings, Help and an update open over it as over the list.
- **The logos** come from Wikimedia Commons, asked for once by each device and
  kept in `RetroDS/art/consoles/` (none come with RetroDS): only those of the
  consoles there are games for, only where there's a menu. Until one is there,
  the console's name. One that isn't there any more is asked for again by the
  next version; no answer, when RetroDS next starts. Integrations > LaunchBox >
  Disc and cartridge art turns these downloads off too.

## The game list's Settings

START on the game list, or the dock's pill. The first page is seven tiles
and Back; each tile opens a page of rows (`setPages`), or two panes
(Look and Feel and Integrations, below).

**Back is at the bottom left of every page** (#107, the owner's pick of
three places from mockups at the Duo's and the Thor's sizes, Dec 12, 2026;
it was bottom right on some pages and bottom left on others): at the left
of the first page's last row, System beside it; under a two-pane page's
groups; on a page of rows, System, Help and the art picker a key at the
bottom left, the page's note (Help's switch, the picker's credit) to its
right. Folders, Updates, Hotkeys, Map Buttons and the folder picker are
pages in the same design (below). B goes back from anywhere, and a tap
outside the panel.

The pages:

| Category | Rows |
|---|---|
| **In-Game** | Save on quit, Auto-load, Shader, Pattern strength, Overlays, Overlay style, Bezel logo |
| **Look and Feel** (App Appearance until #90) | in groups: **Theme** (Light/dark mode, Color), **Menus** (RetroDS opens on, Menu hint, Pause menu, Game names (list view), Game start animation, Easter Eggs, Haptics), **Library Art** (Top screen art, Game list art tiles, Save-state picture), **Library Logos** (Game logo position, Game logo size, Game logo bounce, RetroDS logo (On or Off: always at the top left), RetroDS logo size (Large, Medium, Small)), **Achievements** (Banner style, Banner position, Achievements page; #84) |
| **Dual Screens** | Game screen, Game screen scale, Second screen scale, Gap between screens (Automatic names the device's own where it's known: "Automatic (Duo: 25 mm)", "Automatic (Thor: 20 mm)"), Match display rate |
| **Controls** | Left stick as D-pad, Map Buttons (the controller mapper, under it: the owner, Dec 18, 2026), the twelve button rows, Turbo speed, Hotkeys (Map Buttons and Hotkeys pages of their own, below) |
| **Speed and Sound** | Video clips and Clip frame rate (Android), Show FPS, Frame buffer, Run-ahead, Rewind, Rewind length, Fast forward, Sound delay, Performance |
| **Integrations** | in the owner's order (#90): **RetroAchievements** (Sign in, or Sign out with the user name; Banner style: Look and Feel), **SteamGridDB** (SteamGridDB art, SteamGridDB key), **LaunchBox** (Disc and cartridge art, on by default: #267), **Cocoon FE** (Export player files), **ES-DE** (RetroDS in ES-DE), **RetroDX (Beta)** (#128, the owner, Dec 14, 2026; in RetroDX's green while it's the group chosen: RetroDX, its status, A installs it or opens it; Resolution and Graphics driver, Left / Right to choose, sent to RetroDX by a setup request a moment after the last step, the folder and the other as they are; Xbox games, the folder; RetroDX's settings, its own where it answers the SETTINGS action, hakux-ds #88, else its library; Set up again: NFL 2K5's one-time setup at its next start). What RetroDX answered is kept and shown, the start's own setup still to come until NFL 2K5's first start (the folder's permission is asked there); **VMU Pro** (#175: VMU Manager, the Dreamcast games' VMU cards; VMU Pro address, typed, or empty to find it on the Wi-Fi: docs/games/dreamcast.md, DC-11 to DC-13) |
| **System** | Language, Updates, then on Android Folders (a page in the setup's design, below) and Rotation (one display only); on Linux Save states and RetroArch's state folder; then Setup (the first start's setup again: below), Submit a bug report (of the app itself: the log, the settings and a picture of the screens, with a note), Reset settings to defaults and Delete per-game settings |

Library Art's and Library Logos' rows are greyed out while SteamGridDB art
(Integrations) is off, the group saying where to switch it on; each but the key can also be set for one game on the art picker's
Layout tab (Y on the game list), kept in `art/<system>/<CODE>/look.cfg`.

**Folders** (Android; the owner, Dec 13, 2026: a page in the setup's design, its rows as Settings' and the setup's, once the big buttons didn't fit with the Xbox folder): a line on what it's for, then Super Nintendo games, PlayStation games, Dreamcast games (#196: `rom_dir_dc`, as the PlayStation's row; none chosen, "Beside the Super Nintendo's": a `dreamcast` folder beside the Super Nintendo games'), Xbox games (**Beta**), Saves (a folder, or next to the games), Keep saves next to the games (with a save folder chosen), Save files (.sav or .srm, stepped) and RetroDS folder, each with its value; A on a folder opens RetroDS's folder picker (below), or Android's own without All files access. Under the rows the chosen row's note and what the last pick did; Back at the bottom left. The rows are closer together where they don't all fit above the notes (all eight on the Duo's bottom screen). The **Beta** tag is a small lit key of the player's Color beside the name (`draw_beta_tag`). The Xbox folder is a row of the settings table of its own kind, `SF_DIR` (a folder: chosen, not stepped; kept in `library.cfg` with the other folders, not in `prefs.cfg`; left out of a bug report's settings and of Reset settings).

**The pages drawn outside `library.c`** (#157, the owner's picks of
lettered mockups at the Duo's and the Thor's sizes, Dec 18, 2026: the older
pages drew on a plain fill, "just a black background"): Hotkeys, Map
Buttons and the folder picker are drawn with `page.c`, Settings' design for
them: the glass panel over the game list, the heading with its page's
picture, Settings' rows (text, a faint line between two, the chosen one a
key), Back at the bottom left and the setup's buttons beside it, the list's
art and the hint pill on the other screen (or the setup's brand header).

**The update screen** (an update found, Settings > System > Updates, the
setup's Updates): with two screens What's new is on the other one, large
(the owner: "top screen has more real estate"), the logo at its top left and
"What's new in vX.Y.Z" at its right; the list's screen says what Update now
does (the size, that games, saves, states and settings are kept), with the
setup's buttons along the bottom, each with its own key and its glyph:
**Later** (B) where Back is, **Skip this version** (X) in the middle,
**Update now** (A) lit at the right. The D-pad's Up and Down scroll What's
new (held, it repeats), a finger dragged on it scrolls it as the game list
scrolls, a bar at its right says where. The pill: D-pad Scroll (while
there's more), A Update now, B Later, X Skip. Downloading, the bar in the
player's Color over What's new (still there to read) and Cancel (B);
installing, no button and no pill. With one screen, all of it on the page.
Settings > System > Updates with no new version: the brand header on the
other screen (this version, the last check, or the error in amber), and on
the page **Automatic checks** (a setting row, Left / Right or A) and
**Check now**, what automatic checks do, Back.

**Hotkeys** (Settings > Controls): the hotkey button and each action as
rows with their buttons ("Home + Start"), **Reset to defaults** as the last
row (as System's Reset settings to defaults), Back; the row's note beside
Back, or (amber) what the last press did. A on a row waits for a button: its
value says "Press a button", the pill is empty (every button is taken), a
tap keeps it as it is (without a touchscreen, 10 seconds do).

**Map Buttons** (Settings > Controls): for a controller RetroDS doesn't
know; the controller's name under the heading (the one last pressed: a press
on another switches to it). **Map all buttons**, then every button as a row
with what it's mapped to now ("D-pad up", "Button 3", "Axis 1", or Not set).
A on a button asks for it alone, the other screen asking in the setup's
brand header ("Press A", "the right face button"); the press is used and
kept at once, the rest of the mapping as it was (a button another row had
moves to this one, and the note says so). Map all buttons asks for each in
turn, one a page (as RetroArch's Set All Controls): how far, a bar in the
player's Color, the button large, **Skip this button** beside Back (a tap
anywhere skipped it before), and Back puts every button back as it was;
after the last, **Buttons mapped**, Done. Kept in `controllers.txt` beside
the save states (and the line in the log, to send in). A run with no
controller can step through it with `RETRODS_MAPPER_TEST` (`docs/TESTING.md`).
On Android there's no Home row (the owner, Dec 18, 2026): Android keeps its
Home button, which goes to its home screen, never to RetroDS.

**The folder picker** (`folderpick.c`; the owner, Dec 18, 2026: RetroDS's
own on Android too): Settings > System > Folders' folders and the setup's
Your games on Android, RetroArch's state folder on Linux. The folder shown
under the heading, its folders as rows (Up to the one above first), how
many games of its kind (or RetroArch states) it holds over the buttons
(#260: those in its subfolders too, as deep as the game list looks, since a
disc is often kept in a folder of its own; counted a little each frame, "12+"
until it's all counted, and "No PlayStation games here" only then):
Back at the bottom left, Automatic in the middle (when a folder was chosen
by hand), **Use this folder** lit at the right (Start too). A opens a
folder, B goes up, L1 / R1 a screenful, a drag scrolls. On Android it reads
the storage itself, so it needs All files access (without it, Android's own
picker opens, as before); above a storage's top folder are the storages,
**Internal storage** and each **SD card**, and the path is shown by them
("Internal storage/ROMs/snes"). A folder RetroDS keeps files in (Saves,
RetroDS folder) is refused if it can't write there.

**Reset settings to defaults** removes every key of the settings table
from `prefs.cfg` (folders and other files untouched). **Delete per-game
settings** deletes every `states/*.cfg` but RetroDS's own: `prefs.cfg`,
`library.cfg`, `hotkeys.cfg`, `update.cfg`, `surprise.cfg`, RetroDX's three
(`retrodx*.cfg`) and an older version's `load-times.cfg` (#271; a new one goes
on `delete_game_settings`' list). Both ask first, as the pause menu does.

**Two panes** (#53's layout, the owner's, Dec 10, 2026; one page for both
since #93): a page's groups listed on the left (a `SetPage`'s `groups`,
`PaneGroup` in `library.c`: its name, rows and steps), as wide as the
longest name (a quarter to two fifths of the panel), Back under them; the
chosen one on the right: its rows (settings or actions, drawn as other
pages' rows; they scroll when they don't fit), then how to use it (its
steps) or the chosen row's note, then what the last action did. Up and
down move in the list, right or A goes to its rows, left on an action or
B comes back (left and right step a setting). L1 / R1 do nothing here
(the owner, Dec 12, 2026, #107: the groups aren't a bar of tabs; they
changed group from #93 until then). Greyed-out rows are passed over; a
group with every row greyed out says why and isn't entered. The page opens
on its first group, as the pause menu opens on its first page. Touch: a
group, a row (the value's left part steps back), a finger dragged down the
rows scrolls them. A row too narrow for its label and value (the Thor's
bottom screen) sets both smaller alike.

**The other screen** (#157, the owner's picks from mockups, Dec 18, 2026:
"similar to how we have the updates page now instead of showing the game
art"): with two screens, Settings' pages (the first page, the pages of
rows, Integrations, System, Folders, Hotkeys, Map Buttons, the folder
picker) show the setup's brand header there, without its logo ("it gives
more room for expansion"): Settings at the top right, the page's name large
with the accent under it, its picture on a key of the player's Color, the
hint pill. The page itself has no heading then, the room at the panel's
sides kept above its content (`page_head_h`). Look and Feel's other
screen goes by its group (the owner, Dec 18, 2026): Theme the header, its
colours changing as they're stepped; Menus the header, and the pause
menu's picture large in its place while Pause menu is chosen (no longer
under the rows, with two screens); Library Art and Library Logos the
list's art, where their rows show their change (#105); Achievements the
header with the sample notice where and as the notices show ("a black
screen with the location of the banners"), coming in again as Banner style
or Banner position is stepped. Look and Feel has no heading on any group,
so the page doesn't move between them. The setup, the update screen and
one screen keep their headings.

**The hint pill** (#107, the owner, Dec 12, 2026): with two screens, the
pill at the bottom right of the other screen shows the controls of what's
open on the list's screen (`hint()`, `draw_hint_pill` in `library.c`):

| Open | The pill |
|---|---|
| the game list | A Open, X Play, B Quit, and Y Art with SteamGridDB on |
| a game's page | A Continue on Continue (A Start with nothing to continue from), A Load on a save state, A Choose on a button; B Back |
| a game's achievements | none: the page's own header has its keys, as in a game |
| a game's gallery | A Share, X Delete (X Delete? once asked), B Back |
| Settings for this game | A Change (A Choose on Back), B Back, X As all games on a row with its own value, L1 R1 Tabs |
| Settings' first page, System, Updates, Folders | A Choose, B Back |
| a page of rows, a two-pane page | A Change on a setting (A Choose on a group, an action or Back), B Back |
| Look and Feel's Unlock sound rows | A Change, B Back, X Preview |
| Help | A Choose, B Back, L1 R1 Tabs (no A Choose on General) |
| the art picker | A Choose (A Change on Layout), B Back, L1 R1 Tabs |
| the update screen, a new version | D-pad Scroll (while What's new has more), A Update now, B Later, X Skip |
| Hotkeys, Map Buttons' list | A Change, B Back (none while a button is awaited) |
| the folder picker | A Open (A Choose on a button), B Up (B Back at the top) |

**X Preview** plays the row's sound with the sample notice coming in: X, or
a tap on it in the pill. A change of the pill is animated, about 0.2 s
(`HINT_MS`), eased as the art's changes are: the old hints fade and slide
out in its first half, the new ones in during its second, and the pill's
width eases to the new one's. A sample notice along the bottom sits above
the pill. With one screen there is no pill, and the Unlock sound rows'
notes end "X plays it."

**Scrolling** (#266, the owner, Dec 27, 2026: *"There is no spring or
'trackball' nature to it. Once you lift your finger scrolling stops."*):
every list moves by one scroller, `scroll.c`: the game list, Settings' pages,
the setup's rows, Help, What's new, the folder picker, the art picker, the
pause menu's rows, cheats, patches and the achievements. It follows the
finger, carries on when it lifts and slows down; a flick on a moving list
adds to its speed. A touch stops a moving list, and that touch chooses
nothing. Past an end it gives way less and less, then springs back; the bar
gets shorter meanwhile. Rows come to rest whole. The D-pad's selection moves
at once and the list glides after it. In a list that scrolls, a row is used
when the finger is let go on it, so a drag that starts on a row changes
nothing. The list draws at `scroll_at`, tells `scroll_bounds` how long it
is, and hands it the finger (`scroll_down`, `scroll_move`, `scroll_up`: true
when the touch wasn't a tap); a list of rows alike uses `ScrollRows`. Speeds
are in millimetres, and the place comes from the time, so it's the same on
every screen and at 60 and 120 Hz. The game list and the art picker load no
pictures for what's flicked past too fast to see. The games' own pages and
maps keep each game's design.

**L1 / R1 beside the tabs** (#107, the owner, Dec 11, 2026): Help's tabs
and the art picker's have the L1 and R1 keys at either end, as the pause
menu's tab bar does; L1 / R1 switch tabs, going round from the last to
the first (#123), and a tap on a tab still does. The keys' letters, there
and in the pill, are in the player's Color, as A and B (the owner, Dec 13,
2026).
**Help opens on Supported Games,** its left tab, General on the right (the
owner, Dec 27, 2026). The games are set at one size, Settings' notes', however
many there are, and scroll (the owner, Dec 24, 2026, #133: *"we should just
make this scrollable"*): a finger dragged, or up and down on the D-pad,
which repeats held; a bar at the right as on Settings' pages. Left and
right choose Back or the list's switch. Another tab, or Help opened again,
starts at the top. General's five entries don't scroll: they're set
smaller until they fit.
The two-pane pages show none, by their groups or in the pill (the owner,
Dec 12, 2026: their groups aren't a bar of tabs).

**Integrations' accounts and keys** (#90): RetroAchievements' Sign in
asks for the username and password (Android: a sign-in box with the
password as dots; elsewhere typed here, the password as dots, Enter to go
on, Esc to cancel); RetroDS keeps the token the server gives back, never
the password. SteamGridDB key asks for the key the same way. Both are kept by `secret.c` (`secret.h`): on
Android encrypted with a key in Android's Keystore, in the app's own
no-backup folder, not in the RetroDS folder other apps can read; on the
desktop in a file only its owner can read (`ra/login.cfg`,
`steamgriddb/key.cfg`). A key or password in `retrods.cfg`
(`steamgriddb_key`, `ra_password`) is moved there by RetroDS and taken out
of the file (the password once it has signed in, as its token). Neither is
written to the log or a bug report, and both go over https only (a plain
http server is refused, except this machine's for the tests).

**Look and Feel** (#93, the owner's groups, Dec 11, 2026; App Appearance
until #90, renamed as it holds how the app feels too): Theme, Menus,
Library Art, Library Logos (the table above). A picture of the pause menu
in the layout set (Compact or Gallery), in the theme's light or dark: on
the other screen while Pause menu is chosen (#157), or with one screen
under Menus' rows, centred in the pane, where a tap on it sets the other
layout; it changes as Pause menu is stepped. The pictures are static
(the owner, Dec 11, 2026): the real menu drawn on the PC as Android shows
it, over a black game screen, `assets/menus/` embedded by
`tools/embed_menus.py`. SteamGridDB's art switch and
key are on Integrations (#90); RetroAchievements' look is its own group,
**Achievements** (#84): Banner style, Banner position, Achievements page
(the pause menu's Achievements, above). **Game start animation** (#95, #273):

| | A game starting | A game closing |
|---|---|---|
| **Console** | its console, the disc or cartridge going in (below) | the same undone |
| **Disc or cartridge** | that alone, large, without the console | the band back to it, then it faces the player and is pulled off screen |
| **Wipe** | the color band alone, 1 s, from the key the game was started with | the band back |
| **Random** (the default) | Console, or Disc or cartridge | the one it started with |
| **Off** | straight into the game | straight to the list |

Where the device can't draw in 3D (no OpenGL ES 2), Wipe plays, but for Off.
What was saved before 2.1, a length (Paced to loading, 1.5 s, 1 s, 0.5 s) or
Off, reads as Random; Off chosen since is saved as `none` and stays. RetroDS closing is the band, whatever plays for
games, and nothing with Off. Y on the game
list with SteamGridDB on and no key opens it at the key's row.

**Integrations** (#53): the apps RetroDS works with, a group each
(`integrations[]`). The steps name what to do in the
other app, never its buttons (they depend on the device). Cocoon FE's Export
player files writes `RetroDS/cocoon/snes.yaml` and `psx.yaml` (`cocoon.c`);
ES-DE's switch edits ES-DE's `custom_systems` (`esde.c`), greyed out when
ES-DE isn't installed. RetroAchievements' group has its sign-in and a row,
**Banner style: Look and Feel**, that opens Look and Feel at its
Achievements group (its look is there, as SteamGridDB's art's is; #84).

**A game's console** (#267; `console_launch.c`, its motion in
`console_pose.c`): on the top screen, over the list as it fades, the
logo staying where the list has it. The start: the game's logo glides to the
middle and becomes the console; on a disc console the open button is pressed,
the lid opens, the disc goes in, the lid shuts, a moment, the power button,
the light and the glow (the wipe from 3.2 s); on the Super Nintendo the
cartridge pushes the flap over the slot down as it goes in (it springs shut as
one comes out) and the power switch slides (2.2 s). The band then comes in
from the left in the console's color. Closing: the band back over the lit
console, power off, the open or eject button (the Super Nintendo's a lever,
turning on a bar at its top), the disc or cartridge out by the top, and the
console spins away clockwise, 2.5 to 2.9 s; the list on the other screen is
there from the band on, and a button pressed cuts the rest short. The console
stays on the GPU while its game is played. On the screen without the console
the list fades out slowly as the disc or cartridge goes in, gone as the wipe
begins.

It goes on moving behind the band as that wipes it away, never a still picture
of it, and nothing slow of the game's start holds a frame: opening the core and
the sound is on a thread (`wipe_emu_open`, `wipe_beside`), the rest in steps
with a frame between them (`wipe_pump`).

**NFL 2K5's Xbox** (#277; the owner's approved mockup, Dec 28, 2026): the
prototype shown in 2000, the chrome X. It fades in, the disc hovers over the
slot in its top right arm and goes straight down through it, the core (dark
until then) lights green with the glow round and behind it, the wipe from
2.8 s. Its chrome reflects a room of its own (`loft.con`); the disc alone is
lit as the others' are. The game is played in RetroDX, another app: the band
wipes to black, the launch is sent, and both screens stay black until the
player is back, so the list never flashes. Closing is over black too, since the
game's last picture is RetroDX's: the band back, the core dark, the disc up out
of the slot, the console spinning away, 2.7 s. RetroDX runs in RetroDS's task,
so RetroDS in front again means RetroDX was closed; back within 2 s of leaving,
nothing is played. If Android closed RetroDS meanwhile, it opens on its list as
ever, with no closing.

**The disc or cartridge alone** (#273, the same files; the owner's approved
mockup, Dec 27, 2026): it comes up large in the middle, facing the player. A
disc lies back and spins up over a light in the console's color, the wipe from
1.85 s; a cartridge is lifted a little, then pushed down past the screen's
edge, its light reaching the bottom corners, the wipe from 1.3 s. Closing is the
start the other way (2.3 s with a disc, 1.9 s with a cartridge): the band goes
back over it, its light goes and the disc spins down to a stop where it lies,
its label upright; it stands up to face the player (a cartridge comes up out of
its slot), and after a moment it's pulled off the screen on an arc, to the
right.

**From a frontend** the list wasn't there: the game's code is read as it
starts, so its own disc or label goes in, of a set the disc that was sent.

**Blow on the cartridge** (#268; `blow.c`, the microphone in `mic.c` alone).
Once in a while a Super Nintendo game "doesn't start", and the player does
what everyone did. On the top screen, black on the other:

1. The start as always, to its power light.
2. An old television's switch-on, to a black screen: 0.95 s, never brighter
   than a dim gray blue.
3. The cartridge comes up, its label to the player, and above it in the glass
   pill, exactly: **The game won't start. Blow on the cartridge**
4. When there's been time to read them (1.5 s), it turns to lie low, its gold
   contacts to the player, the words still there. Now it waits for a blow, and
   at one it waggles a little from side to side, more for a harder blow.
5. It stands up again and stays there; the console comes up from the bottom of
   the screen to it, it goes in, the light, the band, the game. With the
   cartridge alone no console comes: it's pushed down again.

| When | |
|---|---|
| By itself | one start in 20; never twice in a day, a game's first start, a game a frontend sent, or a PlayStation or Dreamcast game; never with Wipe or Off, or where 3D can't be drawn |
| On purpose | **Up Up Down Down Left Right Left Right B A START** on a Super Nintendo game's page: it starts as the page's first key does, and the scene comes whatever the odds. With Wipe or Off the cartridge comes alone, this once |
| Never | with **Easter Eggs** off (Look and Feel > Menus, on by default): the code does nothing then either |

On the page the arrows go on moving the selection; after the eight, that one
B and that one A wait for the next button, however long it takes. Another
button than the code's and it's off: the B closes the page after all. The
device's Back, HOME and the hint pill's Back are never held back.

Any button or touch, from the television on, skips straight to the game,
which has loaded behind it. No blow in 15 seconds, and the cartridge sways by
itself for about two seconds and the game starts; so too without a
microphone, or with the question answered no. The day it last came and a no
are in `states/surprise.cfg`.

**The microphone's rules** (the owner, Dec 28, 2026: "we absolutely must get
this right"). Nobody may loosen one without the owner:

1. **No saved recordings whatsoever on the device.** 50 ms at a time in one
   buffer, written over each time, worked out there and then. What leaves
   `mic.c` is whether it's a blow and how strong, in memory: never a file, the
   log, a bug report, a clip or a save state.
2. **Recording cleared out of memory when finished.** The buffer, and what was
   worked out of it, are zeroed before the microphone closes.
3. **Mics are disabled any other time in the app, no exceptions.** Only `mic.c`
   can open one, only once the words are up and the cartridge lies flat. It closes at a blow, a
   skip, the 15 seconds, RetroDS leaving the front, an error; and by itself
   after 17 seconds, whatever the rest of the app does. The game doesn't begin
   until it's closed.
4. **No network traffic whatsoever.** While it's open nothing of RetroDS's own
   uses the network (`netgate.c`): new requests wait, and with one still going
   the microphone stays off and the cartridge moves by itself.

The one limit, which the owner accepted: Android's sound service has a short
buffer of its own while a microphone is open. An app can't wipe it; it goes
when the microphone closes. `tools/mic_check.py` fails when another file names
a way to record, `mic.c` a way to save, send or log, or a request goes round
the gate.

Android's own question comes 1.5 s after the words are up, before the cartridge
lies flat, the first time only
(never as RetroDS opens). It doesn't count as leaving RetroDS, a skip or the 15
seconds. After a no RetroDS never asks again; allowed later in Android's
settings, it's used.

**The disc's or cartridge's picture** (`gamepic.c`): `RetroDS/art/<system>/<CODE>/`
(`snes`, `psx`, `dreamcast`, `xbox`), `disc.png` or a cartridge's `label.png` (the
player's own) or the same as `.jpg` (fetched), else the game's logo on a dark
label. In `art/`, not `states/`, so it's where a player looks (the owner, Dec
28, 2026), with the game's other art: its title logo, SteamGridDB's and the
player's picks (`folders.h`, #271). Which of LaunchBox's pictures is whose comes with
RetroDS (`assets/launchbox.table`, `tools/make_launchbox.py`), by the file's
name: the release's own (USA, Europe, Japan) for a disc, the American one for
a cartridge, as the console is. NFL 2K5's is found by its disc, whatever its file
is called (`xbox`). Each is asked for once, one at a time, the
selected game's first, not while a game is played; made ready on the device
(the label cut out of the cartridge, by its edges; a tilted one or another
shape refused), and a refusal kept (`disc.none`, `label.none`) until a newer table. No
answer stops the rest until RetroDS starts again.

## A game's page

**A (or a tap) on a game in the list opens its page; X starts the game
straight away**, as A did until 2.0 (#170; the owner, Dec 18, 2026: "X to
launch straight into the game and A to go to the game screen that way start
and select stayed the same"). START is still Settings and SELECT Help. X no
longer switches list and grid: that's the dock's button alone (a tap, or R2
then A). NFL 2K5 has no page: A starts it, as X (it plays in RetroDX). A Dreamcast game's page has a **VMU card** key before
Settings for this game: VMU Manager (#175; docs/games/dreamcast.md, DC-11).
Two questions can come before a Dreamcast game on more than one disc starts, over the page or
the list (`page_ask`, #259): which VMU card it uses, once, and in Resident Evil 2 Leon or
Claire, by their printed discs (`discpick.c`, #263; DC-17, DC-19).

The page (`gamepage.c`; the owner's picks from lettered mockups at the
Duo's, the Thor's and the Pocket DS's sizes, Dec 19, 2026) takes the list's
whole screen. It reads what RetroDS already keeps for the game, and one
small file, `<game>.played` (below):

- **Continue**, chosen as the page opens, so A, A starts the game: a key
  of the player's Color with the picture of the state it loads, its name
  ("Where you left off", "Slot 2") and when it was saved. It is what
  starting the game resumes from (`game.c`'s `resume_newest`): the save
  made on quit with Save on quit on, else the newest slot. With nothing to
  continue from the key says **Start** ("From your save" and its date, or
  "A new game").
- **Save states**: the latest four as pictures (three on a narrow screen,
  the Thor's), newest first, each with its slot and date: the quick save
  and the ten slots. A on one starts the game from it. An older state with
  no picture has a dark plate.
- **Achievements**, for a game played while signed in: how many of the
  set with its bar; **Recently unlocked**, the five latest as their badges
  with the latest one's name; **Almost there**, the locked ones furthest
  along with how far each is ("8/10") and a bar, for achievements the set
  counts progress for. (The owner, Dec 18, 2026, in place of a line on what
  the game's second screen does: "that just seems like cheap real estate".)
- Along the bottom: **Achievements** (only for a game with a set kept,
  below), **Gallery** with how many (only with clips or screenshots of the
  game), **Settings for this game**. (Start from your save was here in the
  first build; the owner, Dec 19, 2026: "instead of 'start from your save'
  can we show achievements?")

What isn't there is left out, not explained (the owner's pick): a game
never played has Start and Settings for this game. A game without a second
screen of RetroDS's own has the same page.

**The other screen** keeps the list's art and the game's own logo exactly
where the list has them (the owner's pick: "A", over the game's name in
words); the plate that held the game's picture holds the facts: **played**
("17 h 42 m", or "12 min" under an hour), **achievements** ("34 / 70") and
**Last played** ("Today, 5:07 PM", "Yesterday, ...", then the date). With
SteamGridDB off the game's picture stays large and the facts are one line
under it.

**Buttons**: the D-pad moves between Continue, the save states and the
buttons; **A uses the chosen key**: Continue, a save state, a button; B (or
Back) returns to the list at the same game; a tap on a key uses it. **X
does nothing on the page** and has no hint (the owner, Dec 19, 2026: "A
should just be to select continue, or a state if selected. X and its hint
has no reason to exist"). Starting from the page loads what was chosen
whatever Auto-load says (Continue's state, a save state); X on the list
follows Auto-load, as A always did.

**Opening and closing** (the owner's pick of four from recordings: "part"):
the list parts round the game's row, the rows above it going up and off
and the ones under it down, the row's key grows into Continue's, and the
page's parts come up one after the other; 0.38 s, eased as the start's
band. B back is the same, the other way. On the other screen the game's
picture gives way to the facts on its plate.

**The start's band leaves from the key the game was started with** (#95's
band; the owner's pick, Dec 19, 2026, and "yes" to one start animation
everywhere): Continue's key or a save state's tile on the page, the game's
row or tile for X on the list, grow into the band in the player's Color;
the logo keeps its underline. A game sent by a frontend still starts from
the logo's underline (no key was pressed in RetroDS).

**Settings and Help grow out of their keys in the dock's pill** the same
way (the owner, Dec 19, 2026: "the same grown animation for the settings
and help pills on the game list"; `library.c`'s `dockAnim`): START
Settings', or SELECT Help's, grows into the panel, a round shape in the
panel's color with its thin rim, and the panel's parts come up once it's
most of the way; 0.32 s, eased as the page's. Closing (B or Back, from
Settings' first page) is the same, the other way. On the other screen
Settings' header comes in over the list's art, and goes. **A button
pressed while it grows puts the panel there at once and counts**: no
press is lost to it. Settings opened at another page (Y with no
SteamGridDB key yet, a game closed to sign in) is there at once. The
panel is kept as a picture while it moves (its glass is made for one
size). In a scripted run it plays only with `game_start_animation_test`
on, as the game start animation, so a test's presses and pictures just
after START are the panel's.

### The page's achievements

The page's **Achievements** opens the pause menu's achievements page
itself ([Achievements](#achievements), `ra.c`'s page) with no game
running (the owner, Dec 19, 2026: "we should copy the in-game list
verbatim and also adjust to the setting that is set in settings"): the
List or the Grid as **Achievements page** says (Settings > Look and Feel >
Achievements), its All / Unlocked / Locked tabs on L1 / R1, the sets on
L2 / R2, the sort on Y, the chosen one's detail and Recently unlocked on
the other screen over the list's art. Back, B or its Back key returns to
the game's page with Achievements still chosen. It shows the set as the
game left it: `<game>.achievements`, written beside `<game>.played` as the
game closes (below), read back into the page's own records
(`ra_page_open_stored`), so nothing is asked of RetroAchievements and it
works signed out and offline. The page's header is drawn by one function
for both (`ra_page_head_draw`), so the two can't drift apart.

### The gallery

The page's **Gallery** (the owner, Dec 18 and 19, 2026): the game's clips
and screenshots, newest first, as pictures with their dates, a clip marked
with a play triangle and its length. They're the files the pause menu's
Take screenshot and Save clip made (`<game>-DATE-TIME.png` and `.mp4`, in
Pictures/RetroDS on Android). The D-pad moves, **A shares the one chosen**
(Android's share sheet, as the card after Save clip), **X deletes it**,
asked first (the pill says "Delete?"; X again deletes, moving away calls
it off), B goes back to the page. **The other screen shows the chosen one
as large as fits above the hints**: a screenshot as it was taken; **a clip
plays there, the game's picture alone** ("we should just play the game
play rather than the two screens stacked"), looping, without sound, once
the selection has rested on it for a moment (0.4 s). What it is, its
length and date are the note along the bottom.

How a clip plays (Android; `ClipPlayer.java`, `android_clip_play`):
Android's own player draws into a view over RetroDS's picture on that
display, cut to the game's part of the clip's frame. That part and the
clip's length are kept as the clip is saved, with a picture of the game
then, in `RetroDS/art/clips/` (`<the clip's file>.png`, and
`lengths.cfg`: `file = seconds x y w h`, the place in ten-thousandths of
the frame); not beside the clip in Pictures/RetroDS, where Android's own
gallery would list the picture. A clip saved before 2.0 has neither: a
plain tile, and it plays whole (both screens). The player stops when
another is chosen, on Share and Delete, when the gallery closes and when
RetroDS leaves the front. On the desktop there is no player (and no
clips): the picture stays.

### Settings for this game

The page's **Settings for this game** (`gamesettings.c`) opens the pause
menu's settings pages for the game with no game running: This game (for a
game that has some), Screens, Look, Controls, Fast forward, System, as
tabs with L1 / R1 (they go round), their rows the pause menu's own
(`game.c`'s `game_setting_rows`, shared: This game's rows are the game's
module's `settings`, `src/modules.h`), without its buttons (Overlay
colors and logo, Submit a bug report) and without Pause menu, which is the
app's. Everything changed here is for this game, kept in its file as the
pause menu keeps it ([This game or all games](#this-game-or-all-games)): a
row with a value of its own wears the Game tag, **X takes it away** ("Same
as all games again"), and a value stepped round to the one for all games
takes it away too. A row that can't change is greyed and says why.

### `<game>.played`

One key = value file a game, beside its states, written as the game closes
and when RetroDS goes to the background: `seconds` (played in all, while
the game is open and in front, the pause menu included), `last` (when),
and, with RetroAchievements signed in and the game's set loaded,
`achievements`, `achievements_of`, `recent1`..`recent5` (badge file |
title) and `close1`..`close3` (badge file | percent | progress | title).
Beside it, `<game>.achievements`: the whole set as the game left it, for
the page's Achievements (tab-separated lines: `game`, its title and badge;
`set`, a set's id and title; `a`, an achievement: its set, id, unlocked,
when, percent, progress, points, rarity, badge, title, description). Both
are written from what RetroAchievements gave the running game, so the page
shows achievements for a game played since 2.0.

## The setup

A short guide on a fresh install's first start (#81; the owner's picks,
Dec 13, 2026), over the game list, Android's All files access its first page:
one step a page, worked with the pad or touch. Each step's rows are the
real settings (`settingsTable`'s, written to `prefs.cfg` as Settings
writes them) or Settings' own actions, so nothing is set twice. Every
step can be skipped (Next), and the whole setup (Skip setup); Settings >
System > Setup runs it again from its first step.

The steps, in order (`setupSteps` in `library.c`):

| Step | Rows | |
|---|---|---|
| **Your files** | none: Not now and Allow along the bottom | Android, until All files access is allowed: why RetroDS needs it, the warning; Allow (lit) opens Android's page, and back with it allowed RetroDS starts again in the RetroDS folder, the setup there at Welcome; Not now is remembered (docs/ANDROID.md) |
| **Welcome to RetroDS** | none | RetroDS's core, and that each step can be skipped |
| **Your look** | Light/dark mode, Color | first, so the rest is in the player's look |
| **Your games** | Super Nintendo games, PlayStation games, Dreamcast games (#196; the folder picker, as Folders'; where the five rows don't all fit over their notes, as on the Duo's bottom screen, they scroll as Settings' rows do, with its bar at the right, by the D-pad or a drag, a row then used as the finger is let go; "Later" is left out while a row's message needs its line), Xbox games (**Beta**, `rom_dir_xbox`: kept for RetroDX, which sets up and starts NFL 2K5, #128), PlayStation BIOS | whether `scph5501.bin` is in RetroDS/bios and the right dump, by its MD5 (`system.c`'s): Found, Another dump or Not found; A looks again |
| **The game's screen** | Game screen | with two screens only: what RetroDS picked (`layout_screens`), a drawing of the device's two screens, the game's lit, and on the other screen which one it is. Kept only once it differs from RetroDS's pick: stepped back to the pick, `swap` leaves `prefs.cfg`, so a game that wants the other screen (Final Fantasy VI, FF6-6) keeps it |
| **Supported Games** | Games shown | the owner's words (Dec 13, 2026): what a second screen is and where the list is (Help, Supported Games); under the row, the supported games listed, as Help's list has them |
| **The pause menu** | Pause menu | how to open it; its picture (Look and Feel's), Compact or Gallery |
| **Video clips** | Video clips, Clip frame rate | Android with an encoder only (`clip_available`) |
| **Game art** | SteamGridDB art, Open steamgriddb.com (the browser, at the API page), SteamGridDB key, Disc and cartridge art (LaunchBox's, #273) | where the key is; LaunchBox needs none |
| **Achievements** | Sign in | casual mode (hardcore isn't offered) |
| **Updates** | Updates (the Updates page; release builds only) | saves and states stay; never uninstall to fix something |
| **All set** | none | Help is SELECT, Settings is START |

**The page** (the list's screen): the step's title, a dot for each step
(those done and this one in the player's Color), its words, its rows,
what a row just did, where it is later in Settings, and along the bottom
Back (at the left, as on every page; not on the first step), Skip setup
(not on the last) and Next (Start on the first, Done on the last). Up and
Down move through the rows (greyed-out ones passed over) and to the
buttons, Left and Right step a setting or move along the buttons, A uses
what's chosen, B goes back a step. Touch: a row (its value's left part
steps back), a button.

**The other screen** (with two screens): the brand header, the logo at
the top left as on the game list, "Step 3 of 11" at the top right, the
step's title large with the accent under it and the dots; to its right
the step's picture: the game's screen and the second screen (which this
one is), the pause menu's picture, or the step's icon (Settings' page
icons) on a key of the player's Color, the logo on the first and last.

**Moving between steps**: the page slides, to the left for Next and to
the right for Back, and the other screen fades, 260 ms, eased as the game
list's art and the game start's band (both pages drawn once and kept as
pictures meanwhile). **Done** ends with the game start's band (#95)
across both screens, from the left edge, where a game's start has it
standing, to off the right edge in 1 s, the game list behind it; with
Game start animation Off, none. Skip setup closes at once.

**When it opens** (`setup_due`): on the first start with no `prefs.cfg`,
`library.cfg` or `last_game.txt` in the state folder. Done or Skip setup
writes `setup_done = 1` to `prefs.cfg`; RetroDS closed in the middle
shows it again. An update over an older version (one of those files
there) writes it without showing it. A scripted run never opens it by
itself: `setup_show=1` opens it with the game list, at `setup_step=N`
(the enum's index: the tests' pictures). `setup_first_start_test=1` makes a
scripted run follow the rule (the cases, a Duo run in its test folder);
`setup_files_test=1` shows Your files as if access weren't allowed.

## NFL 2K5's start (#128)

A on NFL 2K5 in the list (an Xbox folder's, Beta) runs its start instead
of a game: the first time, a short setup on the list's screen in the setup's look
and in RetroDX's green (the owner, Dec 14, 2026: green on RetroDS's own screens
for it; the rest keeps the player's Color), then its start animation as any
game's (#277, A game's console above), then the handoff (`docs/ANDROID.md`,
RetroDX). Its pages, only those that apply, each opening on Next with the
recommended choice made (A takes it), Back at the bottom left:

| Page | When | Rows |
|---|---|---|
| **RetroDX (Beta)** / **Update RetroDX (Beta)** | RetroDX isn't installed, or answers as too old | none: Install / Update downloads it from its releases (progress), then Android's installer asks |
| **Graphics driver** | not set up for this install of RetroDX | Recommended: the device's (the Duo's Turnip Duo v5.1), A driver file (Android's file picker), The system driver |
| **Resolution** | the same | 1x to 4x, the device's recommended one marked (3x on the Duo and the Thor); under them **Show FPS**, On or Off (Off unless the player turns it on: RetroDX's frame counter in a corner), sent with the resolution |
| **Controller style** | the Duo not in Xbox style, every start | the owner's banner, verbatim: "RetroDX plays best with Xbox controller style. Switch it in the device's settings. (Double press the Home button)" |
| **Your Xbox games** | not set up for this install of RetroDX: the last page before RetroDX opens (the owner, Dec 14, 2026) | none: what Android will ask, once ("Use this folder", then "Allow" in its folder picker: RetroDX reads only folders allowed for it, and RetroDS can't allow one for it), and the folder |
| **Setting up RetroDX** | after the last page | what RetroDX answered: the folder it can't read yet, a driver it refused; Try again sends the setup again |

The tile and page show its status (Not installed, Needs setting up,
Ready: what the setup will still ask), "Plays in RetroDX (Beta)" where a
game's save state would be, and Beta in the row.

## Haptics

A light tick under the thumb as the selection moves through RetroDS's
menus, as Android's frontends give (#109; the owner, Dec 11, 2026). It is
Android's own built-in tick, not an effect of RetroDS's, so each device
plays the one tuned for it (on the Duo a buzz of about 25 to 30 ms).
**Haptics** (Settings > Look and Feel > Menus; On by default, for all
games) switches it off; on a device that can't vibrate the row isn't
there (as Performance, where the device's clocks can't be set). What was
measured on the Duo is in the issue.

- **One move, one tick:** the D-pad to another game, tile, group, row,
  button, key or slot, in the game list (grid and names) and its dock, a
  game's page, its gallery and its Settings for this game (#170),
  Settings (its first page, the pages of rows, the two-pane pages, System,
  Folders, Updates, Hotkeys), the setup (its rows and buttons; another
  step is a tick), Help, the art picker, and the pause menu
  (its tabs and rows, the Game page and its slot card, cheats, patches,
  overlays, the achievements page, the note's and the color's keys). A
  press that moves nothing (Up on the first game) gives none. A tap that
  chooses something else ticks as the D-pad does.
- **Another page is a tick too:** a tile opened, Back, L1 / R1 to another
  tab, the pause menu opening.
- **A value stepped is a tick:** Left / Right or A on a setting, X taking
  this game's value away, a cheat switched.
- **A jump is a tick for each step it passes:** L1 / R1 down a screenful of
  the game list, 45 ms apart, eight at most, each cutting off the one
  before; the same when the achievements page opens on the row it was left
  on, one for each row down to it.
- **A held D-pad** ticks once for each item it moves to, never two less
  than 40 ms apart.
- **Nothing while a game plays** (a game's own rumble, if it has any,
  would be the core's), and nothing for what changes by itself (a list
  that arrives, an update's notice opening).

In the code no menu ticks where its selection changes: each tells
`haptics.c` what's selected once a frame, and a change since the frame
before is the tick (`docs/ARCHITECTURE.md`). A new menu or page calls
`haptics_menu` from its loop and is done. A scripted run (the suite,
`look`, a Duo run) logs each request, `haptics: 3 ticks (menu 1.0, item
4,0)`: the menu (`HP_*`) and its part, the item's row and column. On the
desktop the row is there only in a scripted run; `RETRODS_HAPTICS=0` or
`1` says whether the device "vibrates".

## Run-ahead

**Run-ahead** (#135; Off, 1 frame or 2; a game can have its own): a press
shows on the game's screen that many frames sooner. **2 frames by
default on the Retroid Pocket Duo and the AYN Thor with the Snapdragon 8
Gen 2, Off on every other device** (the owner, Dec 17, 2026, amended Dec
20, #188: too heavy for the Duo Lite's chip, #187; and Dec 27, #257: the
Thor Lite has the older Snapdragon 865). The Duo is known by its chip (`CQ7790S`,
`ro.soc.model`), not its model name, which the Duo Lite's starts with;
the Thor by its model, "Thor", its maker, "AYN", and its chip (`SM8550` or
`QCS8550`, the 8 Gen 2's names: a Thor that gives any other, or none,
starts Off) (`retrodx.c`'s `retrodx_runs_ahead`). A value the player set is kept. On any other
device the row's note says why it's off: "Less input delay, more work
for the device. Off by default on this device: it can be too heavy for
its chip. Try 1 frame first." Each
frame of play, the game runs its real frame with the buttons as they are,
then that many more with the same buttons, and is put back; the game's
screen shows the last of those. Most of these games answer a press 3 or 4
frames later by themselves (Super Mario World's jump: 4, 3 with one frame
of run-ahead, 2 with two; Symphony of the Night's: 3, 2, 1).

What it leaves alone, and how it sits with the rest (the owner's
decisions are in `docs/DECISIONS.md`):

- **The second screen reads the real frame.** Only the game's screen shows
  a frame run ahead. The game's memory, its video memory, the real frame's
  own picture and sound, and so every second screen, RetroAchievements,
  writes to the game, states and their pictures' moment, and the battery
  save, are what they are with it off: with the same buttons the game is
  byte for byte the same game (the harness's `runahead`, a case per core).
- **Sound** is the real frame's only: nothing doubles.
- **Where the second screen goes with the game's picture, the game's
  screen shows the real frame** and nothing runs ahead: what's placed by
  the picture is placed from the same frame, as with it off. Symphony of
  the Night's menu page; Final Fantasy VI's battles, menu, title, narration
  and march; Yoshi's Island's map, pause screen, wipes and Toadies; Super
  Mario World's falling item; A Link to the Past's title sword. A cover
  that stands still needs none (Super Metroid's mini-map). Each is in its
  game's page; `game.c`'s `ahead_hold`.
- **Frame buffer** is off while Run-ahead is on (its row greyed, saying
  why): one adds a frame of delay for smoothness, the other takes frames
  away.
- **Rewind:** its buffer holds real frames; none run ahead while rewinding.
- **Fast forward:** none run ahead while it's held.
- **Bug reports:** their states and button log are of real frames, so a
  report replays the same on the PC whatever the setting; its settings
  name it.
- **The hidden core copies** (the logo's, Yoshi's Island's art) are other
  copies of the core: untouched.

**What it costs** (**device**, the Duo, Dec 17, 2026, in the performance
mode the owner keeps it in (`performance_mode` 0), Frame buffer off; milliseconds of emulation a frame, of
the 16.6 there are, and the frames a second it held):

| | Off | 1 frame | 2 frames | 3 (not offered) |
|---|---|---|---|---|
| Super Mario World (bsnes) | 5.4, 60 | 10.6, 60 | 13.5, 60 | 16.6, 56 |
| Super Metroid (bsnes) | 5.8, 60 | 11.7, 60 | 15.0, 59.5 | 18.1, 51 |
| Yoshi's Island (bsnes, Super FX) | 7.1, 60 | 13.8, 60 | 18.0, 51 | not run |
| the same, the Duo's medium performance mode | 5.9, 60 | not run | 15.0, 60 | not run |
| Symphony of the Night (SwanStation) | 1.8, 60 | 12.2, 60 | 13.4, 60 | 14.5, 60 |

bsnes pays a whole frame for the picture run ahead and about half of one
for each frame between; SwanStation's frames are cheap and its state costs
about 9 ms out and in. **Again on Dec 24, 2026** (**device**, #239, 90
seconds each at 2 frames, clips off): Yoshi's Island in medium mode took
15.4 ms, with a shader and without, and lowered itself to 1 (11.7 ms,
59.9); in high mode it holds 2 (12.8 ms, 59.9). Super Metroid in mode 0
took the same 15.0 ms as in the table but ran at 58.2, its sound low, and
now lowers itself to 1 (11.6 ms, 59.9); it holds 2 in medium (12.5) and
high (10.7). Symphony of the Night holds 2 in mode 0 (14.1). **Yoshi's
Island's label** (the owner, Dec 17, 2026; high mode with clips on or off
since Dec 24, #239): on the Duo, with Run-ahead at 2, the row's note on the
pause menu is "Yoshi's Island requires high performance mode on the Duo for
2 frames of run-ahead. Otherwise run-ahead defaults to 1." (in a mode
below, the step-down that follows is what lowers it); not on other devices
(`ui_known_gap`'s device). The row's own note is "Less input delay, more
work for the device. Frame buffer is off with it."; in the game list's
Settings on the Duo, where no game is open to say it in, at 2 frames it is
"Less input delay, more work for the device. On the Duo, Yoshi's Island
needs high performance mode for 2 frames." Frame buffer's row is greyed,
Off, on both menus.
**Symphony of the Night with Video clips on** (the owner, Dec 17, 2026,
from playing it on the Duo: run-ahead turned itself off below high): its
row's note on the Duo, at 1 frame as at 2, is "With Video clips on,
Symphony of the Night requires high performance mode on the Duo for
run-ahead. Otherwise run-ahead turns itself off." (most of its cost is the
state out and in, so 1 frame saves little over 2); and the game list's
Settings, with clips on, says "Less input delay, more work for the device.
With Video clips on, Yoshi's Island and Symphony of the Night need high
performance mode on the Duo." Without clips Symphony of the Night has no
label: it held 2 in every mode. (Yoshi's Island's are from after its
art was made: while a first start makes it on a hidden copy of the core,
28.9 s on the Duo, a frame took 7.9 ms, and 15.8 with run-ahead at 1.)
**A game that can't keep full speed steps down by itself:** when a
frame's work takes more than 92% of the frame over five seconds of play,
run-ahead drops a frame for that run and a notice says so, and what to do
("Run-ahead lowered to 1 frame: the game couldn't keep full speed with 2.
Try a higher performance mode on your device.", "Run-ahead is off for
now: the game couldn't keep full speed with it. Try a higher performance
mode on your device."); the setting stays,
and changing it tries again. While a hidden copy of the core is at work
(a logo or a game's art being made) nothing runs ahead at all: the game's
speed comes first.
**Full speed not held, whatever the cause** (#239): that line is the
emulation's alone. When a shader, a clip or a heavy second screen is what
makes the frame too long, the result is what counts: the game more than 1%
slow, and the sound's queue under three quarters of the Sound delay, both
on average over five seconds, three times in a row. Then the same step
down, with the same notice. Measured on the Duo (**device**, Dec 24, 2026,
high performance mode, Yoshi's Island at 2 with a 60 fps clip): without a
shader 59.8 frames a second and about 75 ms of sound waiting, with CRT
gdv-mini 58.1 and about 25. Not the two times added up: without a shader
they came to 16.3 ms of 16.6, the drawing's having the wait for the
display in it. Nor the sound running dry: it did in only one window of
five. One bad moment (loading, the performance mode changing) lowers
nothing, and a stall, the 2.5 s after the menu, and the time a hidden copy
of the core works aren't counted.
`RETRODS_RUN_AHEAD_KEEP=1` (measuring) never steps down and logs each five
seconds' time. `RETRODS_RUN_AHEAD_TURNS="17.21/25*3 16.72/75"` (a case)
gives each five seconds its turn's length and the sound waiting, in ms.

**With Video clips on** (**device**, the Duo's medium performance mode,
Dec 17, 2026, run-ahead at 2): a clip adds about 1.2 ms to a turn's
emulation (its sound going to the AAC encoder on the game's thread) and
0.5 to 0.7 ms for each of its frames. Super Mario World (12.2 ms a turn)
and Symphony of the Night (12.9 to 13.0) hold 59.8 to 59.9 with a clip of
30 seconds or a minute, at 30 or 60 frames a second. Yoshi's Island
doesn't: 16.1 ms, 55 to 56 frames a second, so with clips on it lowers
itself to 1 frame even in medium mode (12.6 ms, 59.9). In the Duo's high
performance mode (`performance_mode` 2) it holds 2 with a 1-minute clip at
30 or 60 frames a second: 13.6 to 13.7 ms, 59.8, never lowered. The step-down goes by the whole turn's emulation for that
reason, the clip's part included.

## Where settings are kept

Later wins:

1. built-in defaults (`config_defaults`; on Android `android_config_defaults`
   on top: the ROM folders, Select + Start for the menu)
2. `retrods.cfg` beside the program (or the file `RETRODS_CONFIG` names),
   then `~/.config/retrods/retrods.cfg`; on Linux `data-folder.cfg` (where
   RetroDS keeps its data)
3. `states/prefs.cfg`: changed in the app for all games
4. `states/library.cfg` (the game list's view, the ROM and save folders)
   and `states/hotkeys.cfg` (Settings > Hotkeys)
5. the command line
6. `states/<game>.cfg`: changed in the pause menu for this game, put on
   top while the game runs (`game_run`) and taken off when it ends, so the
   game list always shows the settings for all games. A key given on the
   command line still wins over it.

`<game>` is the ROM's file name without its extension, as for its save
states, cheats and patches. All of these are plain `key = value` lines with
the same keys as `retrods.cfg`, so they can be edited by hand; deleting a
line from a game's file sends that setting back to the value for all games.
`prefs.cfg` and a game's file hold only what was changed in the app, so a
line in `retrods.cfg` still counts until the same setting is changed in
the app.

A game's file only takes the keys in `config.c`'s `perGameKeys`: the ones
read when a game starts or while it plays (the screens, the look, the
buttons, rewind and fast forward, Video clips and Clip frame rate, Show
FPS, Sound delay, Save on quit,
Auto-load, the This game rows). Anything else in it is ignored, with a
line in the log. Folders, accounts, updates, hotkeys, the touch panel and
the app's own look are for all games only.

On Android, `data-folder.cfg` (where the data folder is) and `rotation.cfg`
sit in the app's own storage, not in the data folder: `docs/ANDROID.md`.

## Adding a setting

1. A field in `Config` (`config.h`), its default in `config_defaults`, its
   key in `set_option`.
2. A row in `settingsTable`: key, name, kind, choices, note (player-facing:
   sentence case, short).
3. Its key on a category's list in `setPages` (`library.c`), and with
   `ROW(page, key)` on a pause menu page if it can change during a game.
4. If a game may have its own value, its key in `perGameKeys`.
5. The strings in the translations: `python3 tools/i18n.py all`.
