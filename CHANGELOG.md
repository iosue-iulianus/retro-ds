# Changelog

RetroDS's history. It started as a fork of GBA DS v1.5.6, then SNES DS;
GBA DS's own changelog up to then is `git show 3b452dc:CHANGELOG.md` (and
on [GBA DS's GitHub](https://github.com/kyannon/gba-ds)).

## v2.1.0 (December 30, 2026)

**Four new games** get their second screens: Donkey Kong Country 1, 2 and 3
and Mega Man X. **Dreamcast games** play with their VMU on the second screen,
with achievements, games on more than one disc, and VMU Manager, which syncs
saves with an 8BitMods VMU Pro. **Your consoles, in 3D:** RetroDS opens on
them, and each game starts in its own, with its real disc or cartridge. The
game list has tabs, and there are three CRT shaders.

- **Dreamcast games, with the VMU on the second screen** (#171,
  [rules](docs/games/dreamcast.md)): the game plays on the top screen, in
  Flycast, and below it is the game's VMU, as the game draws it, at a real
  VMU's size or larger, in the controller's window (which can be turned off).
  Discs are `.gdi` (with its tracks) or `.chd` (#195), and no BIOS is needed.
  They go in a `dreamcast` folder beside the Super Nintendo games' one, or in
  a folder you choose in Settings > System > Folders (#196). Picture
  resolution, widescreen, cable, region and the VMU's size are on the This game
  page. Each game has its own VMU card, the same bytes as a real one. There are
  save states, but no cheats, rewind, fast forward or Run-ahead
  for these games.
- **Dreamcast games on more than one disc** (#259) are one game in the list,
  whatever the discs' files are called, with one VMU card and one set of save
  states. When the game asks for its next disc, **Change disc** in the pause
  menu puts it in, and Undo goes back to the moment before. Loading a state, or
  Continue, puts the right disc in by itself.
- **Resident Evil 2 on the Dreamcast asks Leon or Claire** (#263), by their
  two printed discs, the one played last already chosen. Each keeps their own
  save states, and the game says its name as it starts.
- **RetroAchievements for Dreamcast games** (#298): the same banners and page
  as your other games, from a `.gdi` or a `.chd`, and they go on when you
  change discs.
- **Dreamcast saves to a real Dreamcast and back** (#175), through an 8BitMods
  VMU Pro on your Wi-Fi: put `retrods-sync.vmupack`, from the release, in the
  `apps` folder on its SD card and open RetroDS Sync on it, then VMU Manager
  here. The first time, L2 there looks for it. A sync copies each game's card
  whole, asks when both sides changed, and backs up what it replaces.
- **Fixed: a Dreamcast game's states shared with RetroArch** went to its
  `bsnes` folder. They're in `Flycast` now, where RetroArch looks for them
  (#298).
- **A game starts in its own console** (#267): its logo glides to the middle
  of the top screen and becomes the console, in 3D: a Super Nintendo, a
  PlayStation or a Dreamcast. The game's own cartridge or disc goes in, the
  power button is pressed, its light comes on, and the band wipes to the game
  in the console's color. Closing a game undoes it: power off, open or eject,
  the disc or cartridge out, and the console spins away to the game list,
  which you can use meanwhile (a button skips the rest). Game start animation
  off means none of it.
- **Your consoles, in 3D** (#269): RetroDS opens on the consoles you have games
  for, the one you used last turning on the top screen. Spin it with a finger,
  zoom in with two. A goes into its games, B comes back up. Rather start in the
  games? Settings > Look and Feel > Menus > RetroDS opens on.
- **Game start animation has new choices** (#273): Console, Disc or cartridge
  (that alone, large), Wipe (the color band), Random between the first two
  (the default), or Off. **It's on again once for everyone:** a length chosen
  before, or Off, becomes Random. Choose Off again and it stays off. Where a
  device can't draw in 3D, Wipe plays.
- **The game list has tabs** (#194): SNES / PSX, Dreamcast and Xbox, each there
  only when it has games; PlayStation games get their own from four on. L1 and
  R1 or a tap switch them, and each keeps its place. A long list has its
  letters down the right side: tap one, or hold up or down to go by letters.
  **Color** has **Automatic**, the default now: red, blue, orange or green, as
  the chosen game's console. A color you chose stays.
- **A big library opens much faster** (#192): with 1,000 games on the Retroid
  Pocket Duo, every start after the first took half a second to a second and a
  half, where it took 4 to 9 seconds. Coming back from a game doesn't read them
  all again.
- **NFL 2K5 starts in an Xbox** (#277), the chrome X shown in 2000: its disc
  goes down into the top right arm, the core lights green, and the green band
  hands over to RetroDX. Close the game and the disc comes back out. It takes
  the place of RetroDX's painted logo, and follows Game start animation as
  every other game does.
- **A small Easter egg** (#268), optional. It asks for the microphone first,
  which is why Android now lists the **microphone** among RetroDS's
  permissions; nothing is saved or sent, and RetroDS works without it.
  Settings > Look and Feel > Menus > Easter Eggs turns it off.
- **VMU Manager** (#207), for your Dreamcast games' memory cards: a button in the
  game list's Dreamcast tab opens it. The top screen has a VMU in 3D you can turn
  with a finger, the chosen save's icon on its screen. Each card says how full it
  is, and a save that's newer on one side has a dot. And your **backups** are
  there: a card RetroDS replaced, or one from before a save state brought an older
  one back, can be put back whole, or one save of it.
- **A save's icon is whole** in VMU Manager (#207): its bottom quarter was black,
  or another save's.
- **Your games' real discs and cartridge labels** (#267), from the LaunchBox
  Games Database: each is downloaded once, while you're in the game list, and
  kept on your device. A game it has none for gets its logo on a dark label.
  Settings > Integrations > LaunchBox turns the downloads off.
- **Your games' art has its own folder** (#271): `RetroDS/art`, with a folder
  for each system. The title logos, SteamGridDB's heroes and logos with what you
  picked, RetroAchievements' badges and the pictures of your clips move there
  from `RetroDS/states` the first time this version starts, and what RetroDS can
  make again goes to `RetroDS/cache`. Your save states and settings stay where
  they are, and nothing is downloaded again. Go back to an older version and it
  won't find the moved art: it makes or downloads its own again.
- **RetroDX's old downloads are deleted** (#271), and each new one once Android
  has it.
- **Fixed: Delete per-game settings deleted RetroDX's settings too** (#271), so
  NFL 2K5 asked to be set up again. It deletes each game's own, and nothing else.
- **Fixed: the top screen was choppy after a game had been closed** (#267),
  with the game on the bottom screen: the game list, the animations and the
  pause menu were drawn on only one frame in four.
- **Donkey Kong Country (USA 1.0, Rev 1 and Rev 2)** gets its second screen
  ([rules](docs/games/donkey-kong-country.md)) (#224): in a level, the KONG
  letters, bananas, lives and animal tokens the game only shows for a moment,
  and a barrel for each bonus room, lit once you've found it. On the map, the
  world's levels with their bonus rooms, the "!" and how much of the game is
  done; swipe for the other worlds you've reached. The icons move as the
  game's own do. The game's own counters are off its screen; **Game screen
  counters** on the This game page brings them back.
- **Donkey Kong Country 2 (USA 1.0 and Rev 1)** gets its second screen too
  ([rules](docs/games/donkey-kong-country-2.md)) (#232): in a level, the KONG
  letters, the level's DK Coin, a Kremkoin for each bonus room, lit once
  you've won it, and your bananas, Banana Coins and lives. On the map, the
  world's levels with what's still to find in each, your coins and how much
  of the game is done; swipe for the other worlds you've reached. The names
  are in French when the game is. The game's own counters are off its screen,
  with the same setting to bring them back.
- **Donkey Kong Country 3 (USA)** gets its second screen, on Wrinkly's
  television ([rules](docs/games/donkey-kong-country-3.md)) (#233): in a
  level, the KONG letters, its DK Coin, a Bonus Coin for each bonus room, lit
  once you've won it, and your bananas, Bear Coins and lives. On a world's
  map, its levels with the flags you've earned and the bonus rooms still to
  find. On the big map and in every house, the status page the game shows
  only when you save: your time, coins, birds, cogs and the items you carry.
  Swipe for the other pages. **Second screen backdrop** on the This game page
  puts snowy mountains, the file select or the world's map behind them
  instead. In French when the game is. The game's own
  counters are off its screen, with the same setting to bring them back.
- **Mega Man X (USA 1.0 and Rev 1)** gets its second screen
  ([rules](docs/games/mega-man-x.md)) (#243): the game's own weapons screen,
  always in view, with each weapon's energy, your Sub Tanks, health and
  lives. Tap a weapon and X has it, without going through the ones between.
  Tap a Sub Tank and it asks USE?, with your health bar blinking up to where
  it would be; tap it again and X's health fills on the spot (#247). Hit a boss with the weapon he's weak
  to and a skull marks it from then on. At the stage select, the eight stages
  with what you've found in each, and once its boss is beaten, the shape of
  what you haven't. The game starts on the top screen, its second screen
  below; Screens > Game screen changes it.
- **Scanlines and the other shaders cover the second screen in every game**
  (#224): they were missing from Super Mario World's, Yoshi's Island's and
  Symphony of the Night's pages, Final Fantasy VI's battle and menu pages, A
  Link to the Past's world map and the inside of Super Metroid's map.
- **Fixed: games slowing down, seen on a Retroid Pocket Duo, while the second
  screen moved** (#233), now and then with crackling sound: seen in A Link to
  the Past and the Donkey Kong Country games.
- **CRT shaders, a trial** (#229): under Look > Shader, three that draw
  both screens as an old television's (#238): gdv-mini, pi and zfast. The
  second screen's pages keep their sharp text and maps. Off by default; Scanlines stays as it was, named **Basic scanlines** now, last in
  the list. The hotkey is **Shader on/off** now,
  and turns on the last shader you chose, Basic scanlines if you haven't.
  They work best in your device's medium performance mode or higher, and haven't been
  tested on the Retroid Pocket Duo Lite or the AYANEO Pocket DS: use Basic
  scanlines there.
- **Run-ahead lowers itself whatever makes a game slow** (#239): it only
  counted the time spent emulating, so with a CRT shader or video clips on, a
  game could stay a little slow with its sound breaking up. Now it goes by the
  game's speed and its sound too, over about 15 seconds. Your setting stays.
  On the Retroid Pocket Duo in Standard mode, Super Metroid now drops from 2
  frames to 1: it was running a little slow. Yoshi's Island's note now asks
  for High performance mode for 2 frames, with video clips on or off.
- **Fixed: a Super Nintendo game without a second screen of its own left the
  other screen black** (#208). It shows its logo now (your own or a scraped
  one), or its name, as a PlayStation game does. So does another region's
  release or a patched copy of a supported game.
  A blank logo an earlier version made for one no longer hides its name.
- **Help opens on Supported Games, and the list scrolls** (#133), by finger or
  up and down on the D-pad, at one readable size. The text got smaller with
  every game added.
- **Lists carry on after your finger** (#266): flick the game list, Settings,
  the pause menu's pages, the achievements or any other list and it keeps
  going, slows down, and springs back at its ends. Touch it to stop it. Rows
  move with your finger instead of jumping one at a time, and the D-pad
  glides. In a list that scrolls, a row now changes when you lift your
  finger, so a drag that starts on one changes nothing.
- **The folder picker counts the games in subfolders too** (#260): it could
  say "No Dreamcast games here" when each disc had a folder of its own.
- **Closed games give their memory back** (#209): each one opened and closed
  kept a little until RetroDS was closed.
- **Fixed: the update check could miss an update** once in a while, or offer a
  beta (#281).
- **Run-ahead is off by default on the AYN Thor Lite** (#257), whose chip is
  older than the other Thors'. It's still on where RetroDS sees the Snapdragon
  8 Gen 2. You can turn it on yourself, and a setting you made is kept.
- **Translations** (#251): every text of this version in the nine languages,
  the Dreamcast's settings, VMU Manager and the CRT shaders among them, and
  Android's words on where save states are kept.

## v2.0.2 (December 23, 2026)

- **A Link to the Past walks smoothly outdoors again** (#220): the game
  jumped about once a second while Link walked around the overworld, more in
  the larger areas. Each second RetroDS keeps what a bug report would need,
  and the game was made to wait while the map was packed for it. It no
  longer waits. Your save states still hold the whole map as you've seen it;
  a bug report's map may be a few seconds behind.

## v2.0.1 (December 21, 2026)

- **Run-ahead is off by default except on the Retroid Pocket Duo and the
  AYN Thor** (#188): 2.0 turned it on at 2 frames on every device, and a
  Retroid Pocket Duo Lite player found games slow and the device hot
  (#187): it can be too much work for an older chip. It's still on at 2 frames on
  the Duo and the Thor. On any other device you can turn it on yourself
  (the pause menu's System page, or Settings > Speed and Sound); try 1
  frame first. If you set it yourself in 2.0, your setting is kept.
- **Bug reports name the device's chip** (#188), beside its maker and model,
  so RetroDS can learn to tell more handhelds apart.

## v2.0.0 (December 20, 2026)

**Final Fantasy VI (Final Fantasy III, USA 1.0 and Rev 1)** gets its second
screen ([rules](docs/games/final-fantasy-vi.md)): touch battle menus, the
party screen while you walk, and the title screen sky and opening march
across both screens. **The redesign:** a page for each game, first-time setup,
Look and Feel with live previews, Settings > Integrations, RetroAchievements in RetroDS's own
style, a launch animation and menu haptics. **PlayStation discs** in `.chd`
and `.pbp`, plus Cocoon FE and ES-DE support. **NFL 2K5 (beta)** through
RetroDX, a separate app RetroDS installs and sets up.

- **Final Fantasy VI battles by touch:** the fight stays on one screen with
  the party list where the battle windows used to be; the other screen holds
  the touch battle menu in the game's original windows, font, portraits and
  hand cursor (commands, Magic, Item, Lore, Rage, Dance, Magitek, Throw,
  Tools, Blitz with codes, SwdTech with its gauge, and targets). Tapping
  moves the game's cursor and presses A; the D-pad still drives the cursor,
  and follows the buttons on the target page.
- **Final Fantasy VI outside battle:** live party screen while you walk
  (portraits, HP, MP, Time, Steps, Gp); menus and shops open on the second
  screen; tapping advances dialogue.
- **Final Fantasy VI title and march:** the title screen sky (clouds and
  lightning) and the opening march's snowfield extend across both screens.
- **First-time setup:** files, look, game folders, PlayStation BIOS check,
  game screen, pause menu, clips, art, achievements and updates, one page
  each. Every step can be skipped; Settings > System > Setup runs it again.
- **Menu haptics:** subtle haptic feedback (a light tick as you navigate
  menus), using Android's built-in haptics. Toggle it in Look and Feel >
  Menus > Haptics.
- **Audio and frame pacing:** audio no longer crackles when a game runs
  slightly under full speed, and at 120 Hz every frame holds for exactly
  two refreshes. Match display rate is now on by default.
- **Settings, tidied:** Back sits at the bottom left of every page; the hint
  pill reflects the open page's buttons; in-game, Back opens the pause menu,
  L2 / R2 switch between This game and All games, and L1 / R1 cycle tabs.
- **The older pages redesigned** (#157): **the update screen** is a page,
  not a small dialog: with two screens What's new is large on the top
  screen, scrolled with the D-pad or a drag, and the buttons below say
  what they do (B Later, X Skip this version, A Update now). Settings >
  System > Updates has Automatic checks and Check now as rows.
  **Hotkeys** and **Map Buttons** are Settings' rows: Map Buttons lists
  every button with what it's mapped to, remaps any one alone, and Map all
  buttons asks for each in turn. **The folder picker** is in Settings'
  design, and on Android it is RetroDS's own (Internal storage and each SD
  card, with the games of the folder's kind counted) when All files access
  is allowed. **Settings' top screen** shows the page's name and picture,
  not the game's art; Look and Feel shows each group's own preview there.
- **Full-height game list:** the bottom band is gone, and the dock buttons
  and pill float directly over the list.
- **NFL 2K5 (Beta) through RetroDX:** detected in your Xbox games folder by
  disc image; RetroDS installs RetroDX, sets it up on first launch and
  starts the game there. Configure resolution, driver and folder under
  Settings > Integrations > RetroDX (Beta). Bring your own disc.
- **Translations** (#177): 2.0's new pages (the game page and its gallery,
  Settings for this game, Run-ahead, Hotkeys, Map Buttons, the folder
  picker, the update screen) read in all nine other languages, and the
  folder picker's "Up to" row says "go up to" in each.
- **Fixes:** Super Metroid's mini-map cover no longer clips a strip of the
  room; Symphony of the Night's map cursor renders in its proper color and
  pinch-to-zoom always releases cleanly; A Link to the Past's map takes
  only the new area while the screen scrolls; Video clips and Clip frame rate stay per-game when
  set under This game.
  - **With the game on the top screen** (the AYN Thor's default, or Game
    screen: Top) (#178), A Link to the Past's title sword and Yoshi's
    Island's Toadies came down and up the screen below the game. Now the
    game moves to the lower screen for those two scenes only, while its
    picture is black, so they cross the screens as with the game below.
  - **A game without a logo** (Games shown: All) no longer keeps the
    previous game's logo on the game list's top screen (#179).
  - **Run-ahead holds in Symphony of the Night from power-on** (#183): it
    turned itself off about two seconds in, and the PlayStation quietly
    started again from its BIOS. SwanStation refused a state it had just
    saved itself; RetroDS's copy of it takes it back. A state of yours
    saved at such a moment loads now too. If a frame still can't be taken
    back, run-ahead is off for that game and a notice says so. Notices
    too wide for the screen go on two lines.
- **A page for each game** (#170): A on a game opens its page, with
  Continue already chosen, so A, A starts where you left off. The page
  shows the picture of where you were, your latest save states to start
  from, your achievements (recently unlocked, and the ones you're closest
  to), how long you've played and when, and has Achievements, Gallery and
  Settings for this game. **X on the list starts the game straight away**,
  as A did before; START is still Settings and SELECT Help. The list /
  grid button is on the dock (X switched it until now).
  - **Achievements**: the game's whole achievements page, the one in the
    pause menu, as a List or a Grid as you've set it, without starting the
    game or being online.
  - **Gallery**: your clips and screenshots of the game, to share
    (Android) or delete.
  - **Settings for this game**: the pause menu's settings for a game,
    without starting it.
  - Play time is counted from this version on; achievements show for
    games played since, while signed in to RetroAchievements.
  - The start's band now grows out of the key you start a game with.
  - Settings and Help grow out of their keys at the bottom of the game
    list, and go back into them.
- **L3 no longer opens the pause menu** (#164): pressing the left stick
  in by accident while playing with it opened the menu. Tap the game
  screen, press Back, or use the menu hotkey (Select + Start) instead. L3
  can still be the hotkey button, held with another button for a
  shortcut; tapped alone it does nothing.
- **Run-ahead** (#135): less input delay, on by default. The game screen
  shows what you press 1 or 2 frames sooner (2 unless you change it, on
  the pause menu's System page or in Settings > Speed and Sound): Super
  Mario World's jump shows 4 frames after the press without it and 2 with
  two. Only the game screen changes: the second screen, the sound, saves,
  states, rewind and RetroAchievements work from the real game as before.
  It is more work for the device, and a game that can't keep full speed
  lowers it by itself and says so. On the Retroid Pocket Duo the Super
  Nintendo and PlayStation games measured hold 2 frames; Yoshi's Island
  (the Super FX) holds 1, or 2 in the Duo's medium performance mode, and
  with Video clips on it and Symphony of the Night take the high one
  (their rows say so). Frame buffer is off while Run-ahead is on. **With
  Run-ahead on, High performance mode is recommended on the Retroid
  Pocket Duo for Symphony of the Night and Yoshi's Island;** AYN Thor
  users are probably fine on standard performance.
- **RetroDS comes back after updating itself** (#89, Android): Android
  closes RetroDS to install an update. Afterwards a notification, "RetroDS
  was updated. Tap to open.", opens it again with one tap (Android asks
  once whether RetroDS may show notifications, as you choose Update now);
  on Android 8 and 9 it opens again by itself. From the version after this
  one: the update to it still ends as before.
- **A beta updates to its release** (#159): a beta (2.0.0-beta.1) is
  offered the release it leads to (2.0.0) by the app's own updater, as
  any later release. Betas themselves are installed by hand, from the
  Discord.
- **Smoother game list art** (#98): moving through the list, the top
  screen's art changes at once: the hero cross-fades, the game's logo comes
  in with a reverse zoom, the save picture and its date go with the hero.
  The games either side are ready ahead, so nothing waits; holding the
  D-pad, the art stays and changes where you stop. The same with
  SteamGridDB off and on the art tiles. The list's top screen keeps a
  steady 60 frames a second on the Retroid Pocket Duo (it was about 45
  with art on).
- **Look and Feel shows what you change** (#105): stepping a row shows it
  on the top screen, with Settings' value over a game's own look (a line
  says when the game keeps its own). Achievements' Banner style and
  position show a sample notice where yours would be; the Achievements
  page row has pictures of List and Grid, as Pause menu has.
- **Unlock sounds**: Look and Feel > Achievements has **Unlock sound
  (common)** and **Unlock sound (rare)**, Green (the default), Blue or
  Off; rare is fewer than 1 in 10 players having it. X plays a row's
  sound, the sample notice coming in with it.

- **RetroAchievements in RetroDS's own look** (#84): the notices and the
  pause menu's Achievements follow your Light/dark mode and Color, with no
  colours of their own.
  - **Notices** three ways, Settings > Look and Feel > Achievements:
    **Banner style** Corner card (the default: larger, with the set's
    progress), Card or Pill (one line), and **Banner position**, top or
    bottom, left, center or right (the default, top right).
  - **The achievements page** as a **List** (the default; with two screens
    the selected one large on the second, with the set's latest unlocks)
    or a **Grid** of badges (**Achievements page**, same group). All,
    Unlocked and Locked (L1 / R1), sorted by the set's order, recently
    unlocked or points (Y), a detail for each; your place is kept until
    the game closes.
  - **Subsets** (Super Metroid's Bonus set beside its own): a chip per set
    (L2 / R2); an unlock from a subset says which, and completing one has
    its own notice.
  - Not signed in, the page says so, with **Open Integrations**: it closes
    the game (asking first) and opens Settings > Integrations at
    RetroAchievements' sign-in. Integrations' RetroAchievements has a row,
    Banner style: Look and Feel, that goes to the new settings.
- **Starting a game** (#95): RetroDS's logo's slanted underline drops
  out of the logo, becomes a tall band across both screens and wipes to
  the game, in your Color, two ways picked at random. It takes as long as
  the game takes to load (RetroDS remembers each game's last load), and the
  game loads while it plays. Closing a game plays it backwards over the
  game list, and closing RetroDS wipes it away the same way.
- **Settings > Integrations** (#53), for the apps RetroDS works with: a
  list on the left, the chosen one on the right with how to use it.
  - **Cocoon FE:** Export player files saves `snes.yaml` and `psx.yaml` in
    `RetroDS/cocoon`; import them in Cocoon FE as custom players, then
    pick RetroDS as a platform's default player or for one game.
  - **ES-DE:** RetroDS in ES-DE makes RetroDS the first emulator for ES-DE's
    Super Nintendo and PlayStation games (ES-DE's others stay); switching it
    off takes RetroDS out again. It was hidden since it only knew Game Boy
    Advance games, from GBA DS; what that put in ES-DE is taken out.
- **Settings > Integrations has RetroAchievements and SteamGridDB too**
  (#90), first in its list: the RetroAchievements sign-in (from System)
  and SteamGridDB art's switch and key (from App Appearance). App
  Appearance is now **Look and Feel**; SteamGridDB art's look stays there.
  On a computer they're typed in Settings instead of written in
  `retrods.cfg`.
- **Your sign-in and key are kept safer** (#90): on Android the
  RetroAchievements token and the SteamGridDB key are encrypted with a key
  in Android's Keystore and kept in RetroDS's own storage, not the RetroDS
  folder other apps can read (moved there the first time). A password or
  key in `retrods.cfg` is moved out of it the same way. They go over https
  only, and never to the log or a bug report.
- **A game another app sends that doesn't open** now says why on the game
  list (couldn't find it, not a kind of game RetroDS plays, couldn't open
  it) instead of RetroDS opening its list with nothing said, or closing.
- **RetroAchievements says when a version isn't supported.** A game whose
  achievements are known not to work with your copy (Final Fantasy III 1.0:
  its set needs Rev 1) now says "Not supported by RetroAchievements" when it
  starts, not "This game has no achievements yet". The game plays as usual,
  with no achievements.
- **AYN Thor: the gap between its screens is known** (20 mm, measured by two
  players), so what crosses from one screen to the other lines up there
  without setting it by hand. Gap between screens on Automatic now says
  which device's gap it uses: "Automatic (Duo: 25 mm)", "Automatic (Thor: 20 mm)".
- **Submit a bug report is back.** In a game: the last row of the menu's
  System page. It keeps the ten seconds before you opened the menu, asks
  for a note, and saves the report in RetroDS's bug-reports folder. On the
  game list: Settings > System, for a problem with the app itself (the
  log, your settings and a picture of the screens, with your note).
  On Android the note is typed in the system's own text box, so your
  keyboard's voice typing works for it.
- **Bug reports hold more.** A game's report now also keeps every touch on
  either screen, the buttons as you pressed them, the settings in use and
  which page the second screen was on, so what happened can be played back
  exactly on a computer. PlayStation games can make them too (the last ten
  to twenty seconds; Super Nintendo games the last ten).
- **PlayStation discs as `.chd` and `.pbp`** as well as `.cue` with its
  `.bin` tracks (#40): they're listed, played, get their second screen,
  logo and RetroAchievements as the `.cue` does. A `.pbp` holding several
  discs plays its first; encrypted ones (the PlayStation Store's own)
  aren't read. Switching a game from `.cue` to `.chd` or `.pbp` (or
  back) keeps its save states and memory card saves when the new file
  keeps the old one's name: a state saved with one loads with the other,
  and the state file itself isn't changed.
- **The right copy of a game.** RetroDS now knows the clean ROMs of the
  Super Nintendo games it has a second screen for (Super Metroid, A Link to
  the Past, Super Mario World, Yoshi's Island 1.0 and Rev 1, Final Fantasy
  III 1.0 and Rev 1), so the game list says when a copy of one of them is
  modified or patched and its second screen may not work.

## v1.2.0 (December 7, 2026)

**Super Mario World 2: Yoshi's Island (USA, 1.0 and Rev 1)** gets its second screen
([rules](docs/games/yoshis-island.md)).

- **On the world map:** the game's own level panel, with its tabs, SCORE
  and a START button, on the touch screen. Tap a level and the game's
  cursor walks there with the game's own D-pad presses, the map scrolling
  as it does for yours; tap a world's tab to change worlds. Each level's
  card shows the run that set its high score (stars, red coins and
  flowers, as the pause screen counts them); beside it the 100-point
  progress (n/8), your lives and all 27 items. "Tap!" in the game's chalk
  letters says the panel is for touching. On the game screen, the panel's
  place shows the YOSHI'S ISLAND logo on the scroll's paper, rolling up
  with the scroll when you change worlds.
- **In a level:** the pause screen's tally, live (stars, red coins,
  flowers, total points and high score), with your lives, eggs, coins,
  the countdown and the pause bar's items. Pausing shows the whole pause
  screen up top and only its PAUSE title on the game screen, with all
  your items in the game's boxes, the one chosen in its ring.
- **Tap an item to use it:** in the strip, or any of them while paused.
  The game pauses if it isn't, its cursor walks to the item with its own
  LEFT and RIGHT presses, and A uses it, as if you'd done it yourself.
- **The game's transitions on both screens:** the wipe into a level, the
  star after a door or pipe, the death wipe and the fades, a boss's
  diagonal wipe (the game's own shape, line for line), and the Toadies
  carrying Baby Mario off up across both screens.
- **This game** in the pause menu: chalkboard or black behind the pages,
  and switches for Baby Mario's crying and the countdown's beeps (both On
  at first). Turned off, they work like an optional cheat on the running
  game; the ROM file and your save are untouched.
- Everything is drawn from the game's own art. Taps press the game's own
  buttons, so the second screen never writes to the game's memory.
- The first time it starts, Yoshi's Island takes a few seconds to prepare
  its screens from the game itself; meanwhile the second screen writes
  "Loading . . ." on the chalkboard in the game's own letters.
- **Help > Supported Games** lists it.

**A new look for the menus and the game list.**

- **Glass buttons and panels** everywhere (the game list, Settings, the
  menu in a game): glass capsules, the one selected in your color with a
  soft, slowly breathing glow, instead of beveled keys. Lists (the game
  list, Settings' pages, the art picker's) have no box round every row:
  just the rows with a faint line between them, the one selected filled;
  in a game's menu too (its settings pages, Cheats, Patches, Overlays), on
  a glass panel over the game. Settings and the other panels are solid
  glass: a light along the top, a bright rim, a soft shadow. Grey text on
  a selected (colored) button is white, in either mode, and with the red
  color, settings' values and the scroll bars are red.
- **A new pause menu Game page**, in two layouts (Settings > App
  Appearance > Pause menu, or the pause menu's Screens tab): Compact, with
  the slot's picture on a card and the rest as lists, or Gallery, with the
  slots as a strip of pictures and round buttons for the rest. Each save
  state now keeps a picture of the game as it was saved. Load and saving
  over a state ask first, as Restart and Close do, the button turning
  amber and asking what it's about to do ("Load Slot 2?"). The top
  screen's Paused label is a glass pill.
- **Help** (SELECT on the game list) replaces Supported Games: a General
  tab on using RetroDS, and the Supported Games tab, whose switch now says
  what it does ("Also list single-screen games").
- **The game list's buttons are a dock at the bottom** (the theme and
  list or grid buttons, round, and one pill: SELECT Help, START
  Settings), with no bar behind them: R2 goes to it (on Settings), as
  does Down from the last row; Left and Right move along it, A presses, L2
  (or Up, or B) goes back to the game you had selected. The button hints
  on the top screen are glass pills at the bottom right, and the grey
  strips are gone from it. The picture of where you left off has rounded
  corners, like the buttons, and the version number has moved to Settings
  > System > Updates.
- **Settings' pages are grouped anew:** In-Game (saving, the shader,
  overlays), App Appearance (light or dark, the color, the menu hint, game
  names and the SteamGridDB art), Dual Screens (was Screens), Controls,
  Speed and Sound (with Video clips at the top). New icons for In-Game (a
  cartridge), App Appearance (a palette) and System (a gear), in Settings
  and on the pause menu's tabs. Game names is now Game names (list view).
- **Rows that do nothing are greyed out** and the selection skips them:
  Overlay style and Bezel logo with Overlays off, Pattern strength with no
  shader, Clip frame rate with Video clips off, the SteamGridDB rows with
  its art off, Rewind and Fast forward in PlayStation games (their games
  use L2 and R2), Second screen scale in Super Metroid and A Link to the
  Past. Undo save says so on the menu.
- **The notes under the menu's settings pages** (what a row does) are
  glass capsules too, and a long one goes onto two lines instead of
  running past its box.
- **Messages in a game:** the start-of-game hint is a glass capsule like
  the Paused label, and in-game messages ("State saved to slot 3", "Slot 2
  loaded") are centered at the foot of the screen, fade in and out over a
  soft shadow, and show the menu's own icon for a save, a load, an undo or
  a resume. Menu hint off no longer leaves a "Tap or HOME for the menu"
  message at a game's start; "Resumed from slot 3" still shows.
- **The time and battery in the menu** are on the bottom screen, under
  the menu, when the game is on the top screen (they were over the game).
- **The screenshot and clip card** has its buttons where the face buttons
  are: Share (Y) opens Android's share sheet, Cancel (B) deletes it, Save
  (A) keeps it.
- **New defaults:** the game list starts in the logo grid, and the second
  screen's scale is Fit.

**Art from SteamGridDB on the game list** (optional, online; #37). Off
unless you turn it on: turn on SteamGridDB art in Settings > App
Appearance and enter your own API key from steamgriddb.com (Preferences >
API), and the top screen shows the game's hero art with its logo, and
where you left off in the bottom right corner. Each game's art is
downloaded once and kept.

- **Two layouts** (Top screen art: Fill, the art covering the screen, or
  Banner, all of it across the top), seven places and five sizes for the
  game's logo (Game logo position and size, with either layout), two
  places for RetroDS's, and the picture of where you left off can be
  hidden: all in Settings > App Appearance, and each game can have its
  own on the art picker's Layout tab.
- **Moving through the list,** each game's art fades into the next; while
  art downloads, the art picker says how far it's got. Y on the game list
  (or a tap on the art) picks another hero or logo, or searches for the
  right game when the match is wrong.
- **In the grid view** each tile is the game's art with its logo where the
  top screen has it (Game list art tiles: On); with Game list art tiles
  off, the grid uses SteamGridDB's logos, unless the game's own fits its
  tile better. The logo on the top screen bobs gently (Game logo bounce);
  RetroDS's logo is as big as without the art (or Medium, Small, Off); the
  button hints float over the art as glass pills.

**Saves, cheats and updates.**

- **Super FX and SA-1 games save:** their battery save (Yoshi's Island's,
  for one) is now kept as a `.srm`, the cartridge's own save memory.
  Before, their progress was lost when the game closed.
- **A deleted save stays deleted:** with no `.srm` beside a Super
  Nintendo game (a new player, or a save removed to start over), the game
  starts with a blank cartridge. Before, bsnes's own copy of the last save
  came back.
- **Cheats turn off again:** with more than one code loaded, switching
  cheats off left all but the last one in the game until it was started
  again (a bug in bsnes's cheats, fixed in RetroDS's copy). A cheat with
  several codes (joined with `+`) now works on the Super Nintendo, and
  codes in capital letters too.
- **Auto-load with Save on quit off** starts from the state you saved
  last, not from an old quit save.
- **A missing PlayStation BIOS is shown again:** the message about it (and
  about a game that won't open) appears on the game list, where it had
  been lost.
- **The scanlines hotkey** turns on Scanlines (it picked a shader that's
  gone).
- **Updates are found sooner:** RetroDS looks for a new version each time
  the game list opens and when you come back to it, not once a day (at
  most every ten minutes). A version you put off with Later is offered
  again the next time RetroDS starts.
- **The update window's What's new scrolls** (L1 and R1, or drag it) when
  a release's notes are longer than the window.
- **The in-app updater downloads its own copy of the APK**
  (`retrods-vX.Y.Z-android-update.apk`, the same file), so the release's
  download counts tell new players from updates (#35).

**Smaller fixes** (from a code review, #23 to #26):

- **Symphony of the Night:** the map's position for Alucard is right
  while a room changes (a position just below zero was read as a very
  large one); the ROOMS count can't run past its pane; the game's sound
  starts unpaused in a new session after one closed on the menu page; the
  disc reader stops at a directory entry too short to be one.
- **A Link to the Past:** the check before an item switch's writes counts
  all 14 it can make (it counted 12; safe where it's called, now safe
  everywhere).
- **RetroArch save states for PlayStation games** are looked for in
  RetroArch's SwanStation folder, not bsnes's; on ROCKNIX, a game outside
  its system folders falls back to the Super Nintendo's, not the GBA's.
- **A game opened from another app** without a file name is kept as a
  Super Nintendo game (`game.sfc`), not a GBA one.
- Super Metroid's map plates: the last one is no longer dropped (unused
  while its own second screen is on).
- **Help:** the General tab says where to report a problem (GitHub's
  issues), and Yoshi's Island's entry on Supported Games mentions the item
  taps.

**Wording, all through the app,** reviewed: button and row names in
sentence case (Take screenshot, Close game, Map buttons), Settings' page
names in title case (In-Game, App Appearance, Dual Screens, Speed and
Sound), American spelling (center, color), and notes made shorter and
plainer where they had to fit one line. Text that was out of date is
fixed: the menu is opened with Back on Android, not HOME; the game list's
empty-list hint, the note for a game's own setting value, the Light/dark
mode note, the Android permission screen (screenshots and clips are in
Pictures/RetroDS). The Quit hotkey is now called Close RetroDS, which is
what it does. Every translation is up to date again (machine translations,
in all nine languages), and a few strings that stayed English in every
language are translated now (the game list's buttons, Game completed, the
updater's messages, the RetroAchievements sign-in dialog).

## v1.1.1 (December 4, 2026)

A bugfix release.

- **Symphony of the Night crashed when started fresh** (no save or save
  state to resume from): a few seconds into the PlayStation's start-up.
  Thanks to the Ayn Thor player who reported it (#29).
- **Restart Game left Symphony of the Night's map up** on the second
  screen while the game started again; it shows the logo now, as when
  the game is opened.
- **Super Mario World** is on the Supported Games card now (it had its
  second screen since 1.1.0, but the card didn't list it).

## v1.1.0 (December 3, 2026)

**Video clips** (Android): Save Clip, on the menu's Game page, keeps the
last 15 seconds, 30 seconds or minute you played (both screens and the
sound) as a video in Pictures/RetroDS, where your gallery shows it. Turn
clips on (15 s, 30 s or 1 minute, at 30 or 60 frames a second) under
Speed and sound: they're off unless you do. After Save Clip or Take
Screenshot, a card shows what was saved (a clip's last moment and its
length) with Delete, Save and Share (Android's share sheet), the game
paused until you choose.

- **Screenshots** now go to Pictures/RetroDS and show up in your gallery
  (they were saved in RetroDS/screenshots, which the gallery never saw),
  with a dark band between the two screens.


**Super Mario World** gets its second screen (the USA cartridge).

- **On the overworld:** your exits and switch palaces, and a panel for
  each world laid out as its paths, with the levels you've been to as the
  overworld's own tiles. Secret paths branch off as you find them. Tap a
  level for its name.
- **In a level:** a progress bar with Mario (and Yoshi) on it, the
  midway gate, the goal posts or what ends the room (a door, the boss
  door, a keyhole), this visit's Dragon Coins, the run meter, and the
  game's own status bar.
- **This game** in the pause menu: the second screen's backdrop and
  panels, the run meter, and the game screen's status bar. It's hidden
  at first, so the level shows to the top of the screen and the second
  screen has the status; Select then drops your reserve item from the
  second screen down into the game. Show it again there if you like.
- **Battery saves:** closing a game right after the game saved could
  put the older save back. The newest is now always the one kept.
- **RetroAchievements** on the Super Nintendo read the wrong memory
  above the first 32 KB, so achievements that watch it could misfire or
  never unlock. It now reads the game's memory as RetroAchievements
  expects.
- **RetroAchievements on the PlayStation:** discs are now recognised
  (Symphony of the Night has its achievements), and read the game's
  memory as RetroAchievements expects. RetroDS plays in casual mode
  (softcore) only.
- Translations: the new settings, and a few older lines that were still
  in English.

## v1.0.2 (November 28, 2026)

A bugfix release.

- **Symphony of the Night couldn't be started.** Start on the title
  screen turned the second screen's page instead of starting the game.
  Start is now the game's everywhere but in the castle.
- **Rewind could crash.** Rewinding across a big change on screen (a
  room or scene change) could corrupt memory and crash the game.
- **Symphony of the Night's menu could crash** on the second screen,
  depending on where the menu's window sat.
- **A save state could crash RetroDS** when memory ran short; now the
  save just fails.
- **Moving RetroDS's folder** (Settings > Folders) now moves a
  PlayStation games folder chosen inside it, as it does the Super
  Nintendo one.
- `retrods --supported` counts Symphony of the Night as supported.

## v1.0.1 (November 26, 2026)

A bugfix release.

- **Game filtering.** By default only the supported games are shown.
  To see all games, open Supported Games and press Show all games. For
  games without a second screen, a standard emulator is recommended:
  RetroDS plays them on one screen only.
- **The game list shows every game.** It stopped after the 256th: in a
  bigger collection, games further down the alphabet (Super Metroid, say)
  couldn't be reached.

## v1.0.0 (November 25, 2026)

The first release.

RetroDS plays Super Nintendo and PlayStation games on dual-screen Android
handhelds, the game on one screen and, for the games below, the second
screen the game never had on the other. Built for and tested on the
Retroid Pocket Duo only.

- **Super Metroid:** the area map as the pause screen draws it, explored
  rooms and all, dragged and flung at the screen's refresh rate; the SAMUS
  page, where a tap switches a beam, suit or item on or off. The game's
  mini-map is covered: the full map is on the second screen.
- **The Legend of Zelda: A Link to the Past:** the world map built from the
  ground the game has shown you, the game's clouds over the rest, Link
  walking on it and the game's markers; tap and pinch zoom; the items
  screen sliding over the map with X, a tap giving an item to Y; your own
  markers; the dungeon's map, floor by floor. At the title the Master
  Sword falls from the second screen into the game's.
- **Castlevania: Symphony of the Night:** the castle map as the game's map
  screen draws it, in a window of the game's (its colour from the System
  menu), with the logo, the rooms explored and the castle's percentage;
  tap and pinch zoom. Start or a swipe pauses the game and moves its own
  menu to the second screen, widened, with the logo on the game screen.
  Nothing in the game is written: RetroDS only presses its buttons.
- **Every other game** plays on one screen, with its logo or name on the
  other.
- **Super Nintendo** with bsnes; **PlayStation** with SwanStation, `.cue`
  and `.bin` discs, your own BIOS (`scph5501.bin` for US games) in
  `RetroDS/bios/`.
- The game list (each game's logo, the picture you'll continue from on the
  other screen, Supported Games, light and dark themes); a folder for each
  system's games; RetroDS's menu (a tap on the game screen): big Save
  State and Load State with Undo, the game at 4:3 or Pixel Perfect,
  scanlines, overlays (off by default), controls for both systems (each
  button's choices name the Super Nintendo's and the PlayStation's
  button), hotkeys; updates from this repository's releases; cheats;
  on the Super Nintendo, rewind (L2), fast forward (R2), patches applied
  as the game loads (IPS, UPS, BPS, xdelta) and RetroAchievements (casual
  mode); ten languages.

Known limits: only the releases each game's rules page lists get its
second screen (USA; Super Metroid's Japan / USA cartridge); no
RetroAchievements hardcore mode, and none yet for the PlayStation; tested
on the Retroid Pocket Duo only; at 120 Hz a dragged map can judder.

