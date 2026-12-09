# Menu rework (branch `menu-ui-rework`)

Status: design, with the data layer started (stage 1). Written for issues
#53 (per-game settings and screen layouts), #54 (play every game, two
lists), #55 (turbo A and B, Select and Start on the face buttons), #56
(brightness of each screen) and #57 (left stick as D-pad on or off), and
for the owner's wish that everything in `retrods.cfg` and `prefs.cfg` can be
changed in the app, for all games or for one.

## What is wrong today

- The pause menu has three pages of buttons that cycle a value on each
  press (about 20 settings). A button can't hold a brightness, a number of
  seconds or a list of ten choices, and a page can't grow.
- Every pause-menu choice goes to `prefs.cfg` for all games. A game can't
  have its own scale, shader or layout. Only the face buttons (`.buttons`),
  controls (`.controls`) and patches are per game.
- `prefs_save` writes a fixed list of keys. Anything else in `retrods.cfg`
  can only be changed by editing the file; the game list's Settings screen
  is a few big buttons with a paragraph under each, and it's full at five.
- A setting changed in `retrods.cfg` is silently shadowed once `prefs.cfg`
  has written its own copy of the key.

## Principles

1. **One list of settings, two places to change it.** The game list's
   Settings changes things for all games; the pause menu changes them for
   this game (or for all). Both show the same rows, in the same order, with
   the same words.
2. **Only what was changed is kept.** `prefs.cfg` and a game's file hold
   the keys the player changed, not a dump of everything, so a line in
   `retrods.cfg` still counts until someone changes that setting in the app.
3. **Say where a value comes from**, and make going back one tap.
4. **Big rows, few on screen, no typing where a choice will do.** Everything
   is reachable with a finger on the touchscreen and with the D-pad.
5. Nothing new on the second screen (Philosophy: it still says "Paused").

## Layers (later wins)

1. built-in defaults
2. `retrods.cfg` (and `~/.config/retrods/retrods.cfg`, `data-folder.cfg`)
3. `states/prefs.cfg`: changed in the app **for all games**
4. `states/library.cfg`, `states/hotkeys.cfg` (already there: the list view,
   Android's folders, hotkeys)
5. command line
6. `states/<game>.cfg`: changed in the app **for this game** (new; only the
   per-game keys, below). A key given on the command line still wins.

`<game>` is the ROM's file name without its extension, as for `.cheats`,
`.patches` and the save states, so a ROM that moves folders keeps its
settings and a patched ROM shares them. The file is plain `key = value`
lines, the same names as `retrods.cfg`, so it can be edited by hand. Removing
a line, or the file, goes back to the settings for all games.

Per-game keys: `swap`, `scale`, `map_scale`, `smooth`, `border_color`,
`overlays`, `overlay_style`, `bezel_*`, `shader`, `lcd_strength`,
`color_correction`, `lcd_ghosting`, `frame_buffer`, `match_display`,
`screen_gap_mm`, `custom_logos`, `pinball_live`, `rewind`,
`rewind_seconds`, `fast_forward`, `ff_speed`, `ab_swap`, `show_fps`,
`audio_latency`, `save_on_quit`, `auto_load`, `left_stick_dpad`, `turbo_rate`, `button_right`,
`button_bottom`, `button_top`, `button_left`, `button_l`, `button_r`, `button_dpad_up`,
`button_dpad_down`, `button_dpad_left`, `button_dpad_right`. For all games only: folders,
accounts, updates, `layout`, `touch_*`, `sway`, `vsync`, hotkeys,
`performance`, `show_all`, `name_tags`, the game list's view,
EmulationStation / BananaOS integration.

While a game runs, its file is put over the settings and taken off again
when it ends (game.c `game_run`), so the game list always shows the
settings for all games.

## Choosing the scope: A and Y

Every row in the pause menu has two ways to be changed:

| | this game | all games |
|---|---|---|
| D-pad / controller | **A** (or Left / Right to step) | **Y** (Left / Right with Y held) |
| touch | tap the row, with the **This game** pill showing | tap the pill once (it reads **All games**), then the row; it goes back to This game when the menu closes |

- A row whose value is set for this game shows a small gold **Game** tag
  after its value. **X** (or a tap on the tag) takes the override away:
  the row goes back to the value for all games, with a one-line note.
- A row changed for all games while this game has its own value keeps the
  game's value, and says so in the note ("This game has its own: X to
  remove it").
- Quick actions that aren't on a row (the swap-screens hotkey, the shader
  hotkey, the quick bar's pin) change the layer already in force: this
  game's if it has its own value, else all games'.
- Actions (Resume, Save State, Cheats...) have no scope.

## Game list > Settings (all games)

Today's single panel becomes a short list of categories, each a big button
with its current state under it, opening a page of rows (below). Back
returns one step. B/Back and HOME work as now.

| Category | Rows (the owner's grouping, Dec 7, 2026) |
|---|---|
| **In-Game** | Save on quit, Auto-load, Shader and Pattern strength, Color correction, LCD ghosting, Smooth scaling, Overlays (Off, Both screens, Top screen, Bottom screen), Overlay style (Generated, Custom), Bezel logo |
| **App Appearance** | Light/dark mode, Color, Menu hint, Game names, the game list's SteamGridDB art: SteamGridDB art (off), SteamGridDB key (a dialog on Android; `steamgriddb_key` in retrods.cfg on the desktop), Top screen art (Fill or Banner), Game list art tiles (the grid's tiles as the art with the logo: on), Game logo position (bottom left, center or right, the center, top left, center or right, on the screen with either layout), Game logo size, Game logo bounce (on), RetroDS logo (top left or right), RetroDS logo size (Large: as without SteamGridDB, Medium, Small, Off), Save-state picture (on or off); each but the key also per game, on the art picker's Layout tab; all greyed out (and passed over) while SteamGridDB art is off, as Pattern strength is with no shader and the overlays' rows with Overlays off |
| **Dual Screens** | Game screen (top or bottom; until chosen, the one where a 4:3 picture is physically biggest: the Duo's bottom, the Thor's top), Game screen scale (4:3 as on a TV, or Pixel Perfect), Second screen scale (Pixel Perfect or Fit), Gap between screens (Automatic, None, 5 to 40 mm: for what crosses from one screen to the other; Automatic names the device's own where it's known: "Automatic (Duo: 25 mm)", "Automatic (Thor: 20 mm)"), Match display rate |
| **Controls** | Left stick as D-pad (#57), Face buttons (#55), Turbo rate, A/B swap, Map buttons, Hotkeys (Close RetroDS, quick save and load, the menu, swap screens, scanlines on/off) |
| **Speed and Sound** | Show FPS, Frame buffer, Rewind and its length, Fast forward and its speed, Sound delay, Performance |
| **System** | Language, folders, RetroAchievements, Updates, integrations (the older panel) |

Removed (owner, Nov 24, 2026): the Second screen category (the second
screen is always on; Map refresh only fed the map capture engine, which
stays in the code unused), Screen shapes (each screen keeps its own),
Screen placement (always centred), and both brightness rows (the device's
brightness does that). Overlays used to be the style with Off, and
Overlays on the screens; `overlays = generated / custom` and
`overlay_screens` in older files still read as on, there.

The existing special screens (Map buttons, Hotkeys, Updates, Folders,
RetroAchievements, ES integration) are rows inside their category and
keep their own code.

Row anatomy (all pages): label on the left, value on the right between
`‹ ›` arrows (a tap on an arrow steps, a tap in the middle cycles or opens
a picker), a one-line note under the selected row. 6 rows fit on a
page at the RG DS Plus's 1024x768 without small text; longer pages scroll
by dragging or with L1/R1... (page up / down), with a thin scroll bar.

## Pause menu (this game, or all)

Six tabs (Game, Screens, Look, Controls, Fast forward, System; L1 / R1 and taps); a page shows at most 8 rows and scrolls past that (D-pad or a finger dragged). The Settings screens carry the same pictures as the tabs (Settings > System: a toolbox):

| Tab | Holds |
|---|---|
| **Game** | Two layouts, Settings > App Appearance > Pause menu, and on this menu's Screens tab, always for all games (`pause_menu`, the owner, Dec 7, 2026; game.c `pause_geom`): **Compact** (the default): on the left a card with the slot's picture (‹ › on its sides, a swipe or a tap on its dots for another slot), its name and when it was saved, Save and Load, and Undo under them; on the right three lists: Resume and Restart game, the tools (Cheats, Take screenshot, then Save clip and Achievements when on), Close game and Close RetroDS. **Gallery**: Restart game and Resume (the bigger) along the top; the slots as a strip of pictures, five at a time (swipe for the rest; a tap picks one), with Save to Slot N, Load Slot N and Undo under them; the rest as round buttons along the bottom. Each slot's picture is the game as it was saved, kept beside the state as `<state>.png` (RetroArch's place for its own); a state saved before has the game's logo. Undo is always there (greyed until there's something to undo: then Undo load or Undo save, the game as it was before a load or the state saved over with its picture, kept until the game closes; the hotkeys too). Restart game, Load, Save over a state, Close game and Close RetroDS ask first: the button turns amber (`KEY_WARN`) and asks in dark red what it's about to do ("Load Slot 2?", "Save over Slot 2?", "Restart?", "Close game?", "Close RetroDS?"), and the note says what happens ("Choose it again to ..."). Undo save says on the note that the state is back (the menu stays open). After Take screenshot or Save clip, a card with the picture and its buttons in the face buttons' order, Share (Y, Android: the share sheet), Cancel (B: deletes it), Save (A or START: keeps it, lit) (the owner, Dec 7, 2026). The D-pad goes to the nearest button that way, greyed-out ones skipped; on the slot, Left and Right change it. Patches isn't on it, and GBA DS's quick bar (a swipe up from the bottom edge) is off (`QUICK_BAR` in game.c): a tap opens this menu, and so do L3 and the menu hotkey (owner, Nov 24, 2026). Submit a bug report is on the System tab (Dec 8, 2026) |
| **Screens** | Game screen, Game screen scale, Second screen scale (greyed where RetroDS draws the second screen itself), Gap between screens, Match display rate |
| **Look** | Shader, Pattern strength, Color correction, LCD ghosting, Overlays, Overlay style (greyed while Overlays is Off), Overlay colors and logo (its own screen), Custom logos (when the game has one) |
| **Controls** | the Controls category's rows |
| **Fast forward** | Rewind, Rewind length, Fast forward (greyed out in PlayStation games, whose games use L2 and R2) |
| **System** | Show FPS, Frame buffer, Save on quit, Auto-load, and last a button, **Submit a bug report** (the owner, Dec 8, 2026: back in the app, bug reports replay on the PC now): the ten seconds before the menu opened, then the note: on Android in the system's own text box, as the game list's report (the owner, Dec 8, 2026: the keyboard's voice typing works there; OK saves it with what was typed, Cancel without a note, the moment being taken already), elsewhere and in a test's script on RetroDS's note keyboard; saved in `bug-reports` ("Bug report saved in bug-reports" under the rows) |

Every row's value goes round its whole list, one place per step either
way; for this game, landing on the value for all games takes this game's
own away.

The **This game / All games** pill sits at the right of the tab row's
second line, always visible on the four settings tabs.

## What each issue becomes

- **#53** the per-game file and the A / Y scope, above. Screen layout (scale,
  shapes, placement, swap, overlays) is all per game.
- **#54** (changed by the owner, Nov 24, 2026) the game list shows every
  game, the ones without a second screen tagged "Single screen only";
  `show_all` is no longer read or offered. Where the Supported / All switch
  was, **Supported Games** opens a panel listing the games with a second
  screen and what's on it (`supportedGames` in `library.c`: add a game there
  when its second screen is done). Since Dec 7, 2026 that panel is Help's
  Supported Games tab (SELECT, or the dock's pill), beside a General tab
  (`helpTopics`); its switch reads "Also list single-screen games" /
  "List only second-screen games".
- **#56** `brightness_top` / `brightness_bottom` (20-100, steps of 10), rows
  in Screens (both menus; per game or all games). `ui_brightness` puts a
  black layer over each screen at the end of the frame (`ui_present`, once per
  cleared frame, after screenshots), so it's never the system's brightness and
  never brighter than it.
- **#55** the four face buttons gain choices: GBA A, B, L, R, Start,
  Select, **Turbo A**, **Turbo B**, Nothing. Turbo repeats at `turbo_rate`
  presses a second (Slow 10, Medium 15, Fast 20, default Medium: a 60 Hz
  frame count, so exact in the harness). `.buttons` moves into the game's
  file as `button_*` lines the first time it's read.
- **#56** `brightness_top` / `brightness_bottom`, 20 to 100 % in steps of
  10, drawn as a black layer under the menu and the quick bar's text so
  the menus stay readable (a dimmer only; brighter than the panel's own
  maximum isn't possible). Top and bottom are the physical screens.
- **#57** `left_stick_dpad` (on by default, as now), General in Controls;
  the stick's analog-to-D-pad step in ui.c is skipped when off.

## Stages (each ends with a test build)

1. **Data layer** (done, this branch): the per-game file and its layering;
   no visible change. Test: put `scale = zoom` in `states/<game>.cfg`.
2. **Rows widget and the game list's Settings categories**, with the new
   settings that need no drawing work: Show all, Left stick (#57), Turbo
   and the new face-button choices (#55). Prefs written as changed keys.
3. **Pause menu** (done): seven tabs, the This game / All games bar, A / Y / X, the Game tag. The Buttons screen became four Controls rows. Settings > System is in the same row style, Map buttons and Hotkeys moved to Controls.
4. **Brightness** (#56) and the Supported / All switch in the game list (#54; since replaced by Supported Games).
5. Wiki (Settings, Playing), changelog, regression cases for the file
   layering and the new settings, Android check.

## Decisions to confirm

1. Tabs: Game / Tools / Display / Controls / More (five). Fewer, with
   scrolling, is possible, but a tab is one tap and a page that scrolls is
   a drag.
2. Pill for touch, A / Y for buttons (the pill is the only visible addition
   to the pause menu).
3. `prefs.cfg` keeps only changed keys from now on. The keys it holds today
   stay as they are (they count as changed).
4. Text rows (paths, RetroAchievements password) stay read-only in the app
   in this version; Android's folder pickers and the sign-in box stay.

## System: reset and delete

System's layout (library.c `settings_geom`, slots from `row_slot` / `row_second`): Language (each press steps to the next language); Updates; room; Save states | RetroArch's state folder; the OS's integration row; Submit a bug report (a report of the app, no game running: the log, the settings, the screens' picture and a note typed in Android's text box, or on a keyboard elsewhere; `game_app_report`); room; Reset | Delete. Left / Right switch between the two on a row, Up / Down go by slot. Every Settings page's help text is wrapped beside Back and centred on its height (`set_notes`); BananaOS's long text raises Back a little.

`Reset settings to defaults` (every key of the settings table removed from `prefs.cfg`, the in-memory values set from `config_defaults`, paths and other files untouched) and `Delete per-game settings` (every `*.cfg` in the state folder except prefs, library, hotkeys and update). Both use `confirmRow`: the first activation asks ("Reset all settings?", "Delete per-game settings?") and the note says "Choose it again to ...", the second acts; moving off the row or activating another cancels.
