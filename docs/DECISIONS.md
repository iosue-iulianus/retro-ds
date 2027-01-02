# Decisions

The owner's decisions that cut across the project, each dated, with the
reason in a line. Read the part your task touches before proposing
something it already settles; a decision here is reopened only by the
owner. A decision about one game is in that game's page (`docs/games/`),
beside the rule it made; what gets built next is `docs/SCOPE.md` and the
issues.

When the owner decides something new that outlasts its issue, add it here
(or to the game's page), dated, with the reason in their words where there
are any.

## What RetroDS is

- **The core** (Dec 15, 2026): *"These games don't need new art.
  Everything on the second screen comes from the game itself."* The
  reason the project exists: respect for the games, against a flood of
  cheap copies. New ideas and games are judged by it: can the second
  screen come from the game itself? **Where it goes:** the README, as
  the line under the logo, and the 2.0 sizzle reel, word for word, never
  reworded; not in Philosophy, CONTRIBUTING, the app's Help, the release
  notes or SCOPE ("If we repost the same line everywhere people will get
  sick of it"). It replaced Dec 12's sentence.
- **The real game, not a port** (Nov 29, 2026). RetroDS runs the
  unmodified game in an emulator. A save from RetroDS goes back onto the
  real cartridge or memory card, and that must stay true: nothing may
  change a save file's bytes or format, and writes do only what the
  game's own menus would. Why: original saves, your own dumps and
  real-hardware fidelity are what ports can't offer.
- **Games, not systems** (Nov 29, 2026). A game is picked for itself; a
  new decompilation is a reason to build a second screen (it is RetroDS's
  map of the game's memory), unless a good dual-screen port already
  exists. Super Nintendo first, PlayStation kept. Dropped: the Nintendo
  64 and the GameCube (`docs/SCOPE.md` 5). The original Xbox is a
  separate project (Nov 27, 2026).
- **RetroDS stays with its own games** (Dec 12, 2026). Considered and set
  aside: an all-in-one launcher, a tab of other dual-screen ports, a DS
  and 3DS tab starting other emulators, a news and downloads hub. Why:
  the owner's time ("it would become a full-time job"), and RetroDS's
  edge is the depth and testing of each game, which frontends don't do
  and RetroDS already works with (Cocoon FE, ES-DE). Steer new ideas
  toward depth; revisit only on real demand from players.
- **Check for an existing second screen first** (Nov 29, 2026). Before a
  game is started, look for a dual-screen mod or port of it. One that
  players are happy with is a reason to leave the game to it, but doesn't
  rule the game out by itself. **Silent Hill** was dropped for that (Nov
  29) and is back on the list (Dec 8, 2026, #59): the existing port's
  source isn't published, and RetroDS would do it in the open, with the
  original disc.
- **Not wanted:** Harvest Moon, either version (Dec 8, 2026). Chrono
  Trigger (on dual screens already). The Wind Waker (shelved Nov 26,
  2026: a native HD port already puts its second screen on these
  handhelds). Super Mario Kart (DSP-1: bsnes needs the firmware or HLE).
- **No romhack support** (Dec 8, 2026). A game is known by its clean
  dump's CRC32, and its second screen is built and tested against that
  dump. Patches the player chooses still apply; that isn't advertised,
  and GBA DS's romhack tables and tools are gone.
- **RetroAchievements: casual only** (Dec 3, 2026). Hardcore is out of
  scope: the second screens write to games (SM-10, ALTTP-10), hold
  buttons (SMW-11), and the app has rewind and states; hardcore would
  need all of it locked. Rules that say "off in hardcore" are moot. Both
  systems are in scope.
- **RetroDS no longer follows GBA DS** (Dec 9, 2026; #45 closed as not
  planned). The `upstream` remote is kept for reference only: no syncs,
  no checks for its fixes.
- **Never say there is no second emulator** (Dec 3, 2026). A hidden core
  copy makes art (every logo, Yoshi's Island's panels), and a future
  game may use one for its second screen. Safe to say, in the README, the
  site and reels: the second screen is drawn after every frame, from the
  game's own art, from the player's own copy; RetroDS ships no game art.
- **The next release is v2.0** (Dec 12, 2026): Final Fantasy VI and the
  redesign launch together (#54). (Dec 7's naming had the menu redesign
  and Yoshi's Island as 1.2, not 2.0; that release is out.)

## Second screens

- **RetroDS draws its own second screens,** from the game's memory and
  its own art (tiles, fonts, palettes, portraits from the ROM or disc), so
  they can be laid out for the screen and touched anywhere (Nov 21, 2026,
  for Super Metroid; Nov 26, 2026: "That's the whole point of RetroDS").
  Moving the game's own picture over is a stopgap, or the choice where
  redrawing asks for bugs (Symphony of the Night's menu, Final Fantasy
  VI's menus outside battle). GBA DS's rules "no touch on the second
  screen", "no rebuilding screens from memory" and "capture first" don't
  bind RetroDS (Nov 22, 2026).
- **Stay within the game's own design** (Nov 25, 2026). A Link to the
  Past's grove panorama (the grove across both screens, a logo coming
  down) was built, tried on the Duo and taken out: "It goes beyond the
  design of the original game." And Final Fantasy VI's target page drawn
  as the battlefield with the monsters' own sprites (Nov 27, 2026):
  "straying too far from intention". Propose the version closest to
  something the game itself does; flag anything that invents behaviour
  before building it, and build its smallest form first.
- **Moments across both screens, matched in real space, are welcome**
  where they are the game's own animation: A Link to the Past's title
  sword falling across the gap (Nov 22, 2026: "probably the coolest thing
  we've ever done"), Super Mario World's item, Yoshi's Island's Toadies.
  Worth looking for in each new game.
- **Touch, not hotkeys,** for the second screen (Nov 21, 2026).
- **Press the game's buttons rather than write** where the game can do it
  itself; a write is a listed exception, for something the player chose,
  through the one gate (`emu_apply`), all of a batch or none, logged (Nov
  23, 2026).
- **The capture machinery stays** (`mapcap.c`, the hidden copy, three
  core copies; Nov 23, 2026), used by no game today: an option for a game
  whose second screen isn't drawn. Custom asset mode (player-supplied map
  pictures) was never built and is gone:
  `git show 25d462c:docs/custom-assets.md`.
- **Art and facts come from the decompilation and the ROM's data, not
  from playing** (Dec 2, 2026: "you have access to the decompilation, why
  are you trying to play the game"). The harness verifies; it doesn't
  discover.
- **Places no run has reached are the session's to reach** (Dec 9, 2026):
  a state, a save, the harness's presses, or memory writes the
  disassembly backs; then a suite case. The owner doesn't know every game
  and shouldn't be the one to find its rare places; their checklist holds
  only what a script can't judge (feel, taste, sound, long play). A lead
  from an outside review is checked against the disassembly first.
- **No bezel** (Nov 21, 2026): overlays default to Off. On OLED screens
  the black round the picture is the frame. Don't add frames or chrome
  round pictures; judge a layout by how the picture fills the black
  screen.
- **The game goes on the screen closer to 4:3** until the player sets it
  (Nov 21, 2026).
- **A second screen follows the screen it is on:** the owner swaps
  screens, so a page sizes itself for either (Dec 2, 2026).
- **What crosses the gap has the game below it** (Dec 20, 2026, #178):
  with the game on the top screen, A Link to the Past's intro (the title's
  sword, ALTTP-14) and Yoshi's Island's Toadies (YI-19) put the game on
  the lower screen for the scene, then back (*"auto-reverse the screens
  just for those"*). It moves only while the game's own picture is black,
  so it's never seen moving: picked from mockups over moving it back at
  the scene's edge with a slide, a cut or the start's band. The player's
  Game screen isn't changed. Super Mario World's falling item stays as it
  is: it only runs with the game below (SMW-11).
- **The CRT shaders are on the second screen too, on every kind of page**
  (Dec 25, 2026, #238; picked from pictures of thirteen pages at the Duo's
  and the Thor's sizes), under the one Shader setting. A page is read
  *sharp*: it keeps its own detail, and only the lines and the glow are the
  shader's. Read as the game's picture is, at the lines alone, it blurred
  small numbers and A Link to the Past's map zoomed out.
- **One renderer patch, the owner's exception** (Dec 2, 2026):
  `retrods_hide` in bsnes's patch, for Super Mario World's status bar when
  the player hides it (SMW-21); hidden by default since Dec 3, 2026. The
  game itself is untouched. No other renderer patches. *Widened Dec 23,
  2026 (#224):* `retrods_hide_sprites` leaves out the sprites Donkey Kong
  Country's own counters are made of (DKC-7), hidden by default too; the
  same exception for a second game, not a new one. Donkey Kong Country 2's
  counters go by the same call, as it is (DKC2-7, #232, Dec 24, 2026), and
  Donkey Kong Country 3's (DKC3-8, #233, Dec 26, 2026).
- **Donkey Kong Country 3: Wrinkly's television behind every page** (Dec 26,
  2026, #233, from mockups), over a sketch on the file select's planks. The
  game has a status page of its own there, seen only when saving: it's kept,
  bigger, and comes up on the big map and inside every house and cave. A
  world's list has the flag the map hangs beside each level (the bosses too:
  a listed exception, kept after seeing the finished pages) and a count of Bonus Coins. The game starts on the
  bottom screen (DKC3-9). The other three backgrounds of the mockups are the
  player's to choose on This game (DKC3-16, the same day: *"Some may not like
  the TV look"*): the snowy mountains, the file select, the world's map.
- **Mega Man X: the game's own weapons screen, bigger** (Dec 24, 2026, #243,
  from mockups): its arrangement kept, over X beside the weapons (easier to
  hit, but not the screen players know) and the game's own size (5 mm to
  tap). The weapons not in use as dark as the game makes them; the Escape
  Unit kept, to look at; at the stage select, what the next stage starts
  with, since the game's memory has empty weapons there after a password.
  *Dec 25, 2026 (#247):* at the stage select a page of the eight stages
  instead (MMX-12), what wasn't found a dark shape once its boss is beaten;
  two taps use a Sub Tank (MMX-13); a skull beside a boss's weakness once the
  player has found it (MMX-14). A tap on a far weapon writes one byte, so
  that it switches straight there (MMX-5, MMX-10): a listed exception. The
  game starts on the top screen (MMX-15). After playing it, the same day: a
  Sub Tank is used without the weapons screen opening, by one of the game's
  own health capsules (MMX-10, a listed exception, agreed after playing it),
  and the first tap asks
  USE? with X's health bar blinking up to what it would be (MMX-13), so the
  player learns the two taps by doing them, with no standing hint.
- **One fix to SwanStation's state check, the owner's exception** (Dec 20,
  2026, #183): `scripts/cores/swanstation-states.patch` changes one bound
  in its check of a state's timing events, from a frame to the core's own
  CPU slice (a tenth of a second). It accepts only states inside the
  core's own limit, so the exception can't grow: every other check stays
  as SwanStation has it, and a state past the slice is still refused. Why:
  the core refused a state it had just saved, two seconds into Symphony
  of the Night from power-on, and a refused run-ahead state restarts the
  PlayStation; a player's state saved at such a moment never loaded.
  A load that still fails turns run-ahead off for the game and says so.
- **One change to how Flycast closes, the owner's exception** (Dec 22,
  2026, #209; the bound: inside Flycast only if the fix is small):
  `scripts/cores/flycast-close.patch` frees what the core kept each time a
  game closed. Its table of locked textures (98 KB a game, on Android too)
  goes as the core is unloaded; and on desktop Linux it shuts down fully,
  as it already did on Android (2.5 MB a game: the console's BIOS chip,
  the recompiler's tables; Flycast skips it there for frontends whose core
  stays loaded, and RetroDS unloads it with each game). Nothing changes
  while a game runs, or in what it saves.
- **One change to how bsnes is unloaded, the owner's exception** (Dec 22,
  2026, #209): `scripts/cores/bsnes-threads.patch`, one line, gives
  bsnes's `Thread` a destructor that frees the stack the chip ran on. Why:
  each copy of the core lost its chips' stacks (32 KB each: 3, or 4 with
  Yoshi's Island's Super FX) as it was unloaded, about 0.1 MB for each
  Super Nintendo game closed, on Android too. When it runs: the threads
  with a stack are the chips' own globals, which go only as the core is
  unloaded. It also runs on a reset and as a state file loads, on the
  expansion port's device, which bsnes makes again each time, but that one
  never has a stack, so nothing is freed there. No thread is copied (the
  core builds with copying one forbidden), and none is made or ended by
  frames, run-ahead or rewind: counted in all five games.
- **Cheat codes as a game's settings, an exception** (Dec 6, 2026):
  Yoshi's Island's crying and beeps switches (YI-18). Off unless the
  player turns them on; never the game's file or its save.
- **The PlayStation** (Nov 25, 2026): rewind and fast forward are off for
  its games (L2 and R2 go to the game); the BIOS is the player's own, in
  RetroDS's `bios/` folder, never shipped or committed; PlayStation games
  sit in the same game list, with no tags; analog is off; a game without
  a second screen of its own shows its logo. A state saved with another
  file of the same disc (`.cue`, `.chd`, `.pbp`) just loads; there is no
  "convert your states?" menu (Dec 9, 2026, #40).
- **A Super Nintendo game without a second screen of its own** (Dec 27,
  2026, #208): its logo (the player's own or a scraped one), else its name,
  on the other screen, as a PlayStation game's. Another region's release or
  a changed copy of a supported game too: never a black screen, which a
  player took for RetroDS being broken.
- **Run-ahead shows on the game's screen only** (Dec 17, 2026, #135):
  the second screens read the real frame, never one run ahead, and sound
  comes from the real frame only. Why: a frame run ahead is a guess that
  the buttons stay as they are; a second screen, an achievement or a save
  must never act on a guess. **On by default, at 2 frames, on the
  Retroid Pocket Duo and the AYN Thor; Off on every other device**
  (amended Dec 20, 2026, #188). It was first on at 2 on every device
  (*"just enable it for all"*: the other handhelds are no slower than the
  Duo, and a game a device can't hold it in lowers it by itself and says
  so). Then a Retroid Pocket Duo Lite player found Super Metroid slow
  with the shader on and the fan on high with it off (#187): its chip is
  older than the Duo's, and run-ahead's step-down watches only speed, so
  a chip that just keeps up runs flat out (*"Maybe run ahead is too heavy
  for duo lite"*). So it's on by default only where RetroDS knows the
  device by name, the Duo by its chip (CQ7790S: the Duo Lite's model name
  starts with the Duo's) and the Thor by its model and maker
  (`retrodx.c`'s table, `retrodx_runs_ahead`); a player can turn it on on
  any device, and a value they set themselves is kept. **Of the Thors, only
  where the chip is known to be the faster one** (Dec 27, 2026, #257): the
  Thor Lite has the older Snapdragon 865, and nobody knows yet what it
  calls itself, so a Thor that doesn't name the Snapdragon 8 Gen 2 starts
  Off, and RetroDX recommends nothing for it. The row's note
  says why it's off on such a device. **Off, 1 or 2 frames, no more:** *"2 is the
  max run ahead we should strive for"* (the games here answer a press in
  3 or 4 frames of their own, and the Duo doesn't hold 3 on bsnes). **Not
  with the frame buffer:** *"Run ahead with frame buffer is pointless"*
  (one adds a frame of delay, the other takes frames away): Frame buffer
  is off while Run-ahead is on. **Yoshi's Island's label on the Duo:** it
  holds 2 frames there only in the Duo's high performance mode, with Video
  clips on or off, so its Run-ahead row says so at 2; in the modes below it
  lowers itself to 1. (Until Dec 24, 2026, #239, the row said medium
  without clips.) The same for Symphony of the Night with clips on, where
  run-ahead turned itself off below high in the owner's play; and the
  notice that says run-ahead was lowered or switched off also says to try
  a higher performance mode on the device. (The owner expects the Thor to
  need no such label; nobody has measured one.)
- **A Link to the Past's seen map belongs to each save file** (Nov 22,
  2026), as do the player's markers. US ROMs first; other regions when
  asked for.

### The Dreamcast (#171)

- **Flycast's core inside RetroDS, not a sister app** (Dec 19, 2026).
  The investigation found both possible; the owner chose the core: one
  app, Dreamcast games in RetroDS's own list, and the way open to a full
  second screen for a game later. RetroDC is the name and logo of these
  games' start animation, not a separate app.
- **The second screen is the game's VMU** (Dec 19, 2026), for every
  Dreamcast game: its 48 x 32 pixels drawn whole, in the VMU's own
  colours (dark pixels on its grey-green glass). Why: the console really
  had this second screen, so it is from the game itself with no mapping
  game by game. Black until the game first draws on it: no name, no logo.
- **The game on top, the VMU below** (Dec 19, 2026): the television
  above, the VMU in the pad below, as the console was, whatever the
  screens' shapes and whatever screen the player chose for the other
  games ("games are launching on the bottom screen by default. They
  should go to the top"). A Dreamcast game's screen is a setting of its
  own (`dc_game_screen`; the pause menu's Game screen row and the swap
  hotkey change it), the top until the player changes it.
- **The start animation is always on the top screen** (Dec 19, 2026),
  wherever the game then plays.
- **The VMU's 48 x 32 only, no icon strip** (Dec 19, 2026): a VMU in a
  controller shows a strip of its four icons (file, game, clock, flash)
  above the picture, which makes its glass nearly square. The owner: "i
  don't think any games use those icons so maybe we should leave it out
  and just draw the 48x32".
- **No VMU Pro sync while it's docked** (Dec 19, 2026): the device test
  showed an app keeps running on Wi-Fi while the Dreamcast uses the VMU
  Pro as its card, so saves could sync in the background during play on
  the console. The owner: "Sounds nice in theory but lets drop that".
  Sync is a step the player takes.
- **A sync keeps the last five of each card** (Dec 19, 2026, #175): before
  a sync replaces a card on either side, the card it replaces goes to a
  backup folder on the Duo, the newest five kept a card. The owner:
  "Should probably keep a backup of the last 5 or so states in another
  folder". (The VMU Pro can't delete or rename a file, so its cards'
  backups are kept on the Duo as well.)
- **The VMU Pro app in the VMU's style, the Duo's sync page in RetroDS's**
  (Dec 19, 2026, #175): RetroDS Sync on the VMU Pro is monochrome, the
  VMU's ink on its green ("the VMU style, i.e. monochrome"). The page on the
  Duo keeps RetroDS's own look, with each save's real icon and its blocks
  under it, as the Dreamcast's own file manager shows them. The owner:
  "Probably not good to do VMU style here on the Duo -- i meant that for
  the VMU app. Here we should keep in our style but show the real icons of
  the games including their block numbers at the bottom". Its layout goes
  to mockups first.
- **The VMU Pro app's source in `tools/vmupro-link/`** (Dec 19, 2026,
  #175): "Tools is fine". How players get it is still open.
- **The VMU organizer and the sync are one page** (Dec 19, 2026): #174
  (the VMU organizer) folded into #175 (the sync). The owner: "UI wise I
  think we need to fold 174 into this as well". Its layout: "Left side:
  grid of what's on the Duo's VMU -> Right side: Grid of what's on the vmu
  pro", each save's icon with its blocks as the Dreamcast's file manager
  shows them. How the VMU Pro side changes card is for the mockups.
- **The VMU Pro's per-game cards for the games in RetroDS's list** (Dec 19,
  2026, #175): with openMenu the VMU Pro keeps a card for each game under
  its id (the product number without dashes); RetroDS asks for the ids of
  the Dreamcast games it lists, not a list of every Dreamcast game (the
  owner picked this over carrying such a list). Each game's card is synced whole
  (the owner, the same day, over a single card holding every game's
  saves, as theirs on the VMU Pro is now: "i meant the per game cards --
  as we had it previously").
- **The VMU cards page, from the mockups** (Dec 20, 2026, #175; the owner:
  "your recommendations look good"): one game for both sides, L1 and R1
  changing it, the arrow between the grids saying what the sync does with
  its card, the VMU Pro's channels as tabs; A on a save offers Copy and Move
  to the other side, Delete (asking first) and Cancel; where both sides
  changed, the sync asks (Keep the Duo's, Keep the VMU Pro's, Not now), the
  card replaced going to the backups; the page opens from a Dreamcast
  game's page (a VMU card key, on that game) and from Settings >
  Integrations (a VMU Pro row, with its address).
- **VMU Manager** (Dec 29, 2026, #207), the VMU cards page's name now: *"Can
  we rename VMU cards to VMU Manager"*; a game's own key stays "VMU card". Its
  top screen is black "like the settings screens do", with the VMU in 3D: *"I'm
  also not feeling the design of the top screen."* From the mockups (the
  workspace's `ui-mockups/vmu-cards-207/`, every recommendation): a round button
  in the game list, on the Dreamcast tab only, a whole VMU as its sign, on the
  game page's key too; the whole VMU at the right, the chosen save's icon in its
  dots; the backups in the right half, where the VMU Pro's card is; a dot on a
  save that's newer. How full a card is, is a pill with "2/200" in its middle.
  The VMU's screen has *"that bit of a glossy plastic look that the real device
  has"*. The chosen save's glow lies over the saves beside it.
- **VMU Manager looks for a VMU Pro only when there may be one** (Dec 29,
  2026, #290): as it opens only where one was connected before or its address
  is typed, otherwise when the player goes to the VMU Pro's half. It searched
  the Wi-Fi network each time the page opened, whoever opened it.
- **VMU Pro and Backups by L2 and R2** (Dec 29, 2026, #207): *"there's no way to
  dpad select between the new VMU Pro / Backups. We should put those below the
  counter pill on hte right side and center it, make it L2 and R2"*. What L2 and
  R2 changed before (backups, channels, discs) is a line over each grid, by the
  D-pad. X does nothing there now.
- **How the two sides stand, not what a sync would do** (Dec 29, 2026, #207):
  *"THe whole "at the sync" wording is strange."* The top screen said "At the
  sync: The same on both"; now "Both sides are the same", "Duo files are newer",
  "VMU Pro files are newer". ("VMU Pro", as the Duo's card is a VMU card too.)
- **A save moved is deleted last** (Dec 29, 2026, #207): *"a save is only deleted
  once the other side has its copy, both ways"*. It left the Duo as the copy was
  sent to the VMU Pro.
- **The backups before a state are counted apart** (Dec 29, 2026, #207): five of
  a sync's and the page's, five of those, 1.3 MB a card at most.
- **The start:** the dot-trail take of the RetroDC logo, "beta" under DC
  as RetroDX has, the animation first and the game after it (the logo has
  the game's screen) (Dec 19, 2026). The beep picked with it is gone
  (Dec 21, below).
- **Names:** a disc's title without its version number (Dec 19, 2026).
- **Flycast's options are offered,** the picture's resolution first
  (Dec 19, 2026); which others isn't settled.
- **The VMU at the real VMU's size** (Dec 19, 2026): 1x is its 37 mm on
  the handheld's screen; the setting offers 2x and the largest that fits.
- **The controller round it, an exception to Philosophy 3** (Dec 19,
  2026): the VMU sits in the pad's window, the pad's face over the whole
  second screen with Dreamcast-style details (the long curve under the
  window), a black pad in the dark theme and a white one in the light,
  on until the player turns it off. Drawn by the app from plain shapes:
  no picture is shipped. Why an exception: the pad is not from the game;
  the owner wants the VMU where it was.
- **Flycast's options offered** (Dec 19, 2026): the picture's resolution,
  anisotropic filtering, the cable (television or VGA), the region,
  widescreen. Not offered: texture upscaling, frame skipping.
- **No beep at a Dreamcast game's start** (Dec 21, 2026): the VMU's
  power-on beep with the start animation was picked on Dec 19 and built
  (a tone measured from the owner's recording, then a setting to turn it
  off); the owner took it out: "I do want to get rid of the vmu beep at
  game start altogther, it was a bad idea".
- **The controller's Start is a whole triangle,** its point down, not one
  with a flat foot (Dec 19, 2026).
- **RetroDC's start animation is gone** (Dec 28, 2026, #273): a Dreamcast
  game starts in its console as the others do (#267), and the older
  animation played nowhere any more. The logo stays. As it was built:
- **The start animation is built** (Dec 19, 2026):
  as RetroDX's, drawn in the game list on the screen the game will have,
  then the game with no band. D, C and "beta" are wiped in from the left
  (the mockup's clip drew their outlines first).
- **Dreamcast games aren't a beta** (Dec 27, 2026, #265; the owner: "I
  think we'll be able to drop the 'beta' label from DC"): they come out
  with 2.1 as a finished part of RetroDS, so Help says "Dreamcast games"
  and nothing else calls them one. The "beta" under DC went with the
  start animation. RetroDX and NFL 2K5 keep theirs.
- **A game on more than one disc** (Dec 27, 2026, #259; the owner picked
  every recommendation from the mockups). One game in the list. Change
  disc goes under Restart game, beside the other thing the console has a
  button for, not with the tools or as a key for each disc. It asks first,
  and Undo brings the moment before back: measured, a game that didn't ask
  for a disc starts again. A game without a state starts with the disc
  left in last time, not always disc 1. A later disc's states move into
  free slots, not twenty slots.
- **One VMU card for a set** (Dec 27, 2026, #259): the owner, on being
  asked which of two cards to use: "Can we just ensure that both discs use
  the same VMU?" So they always do; the question is only for a player who
  has two cards with saves already.
- **A state's old VMU card** (Dec 27, 2026, #259): a copy of the card is
  kept before a state is loaded in the middle of a game, for every
  Dreamcast game.
- **Resident Evil 2** (Dec 27, 2026, #259): one game in the list that asks
  Leon or Claire, at Continue too. The box is a title and the two names:
  the line "Whose game?" was taken out. The title is "Choose disc" (Dec 28,
  from the Duo), not the game's name, which with name tags on is the whole
  file name and ran out of the box; it would do for any other such game. The game's own art and voice are
  #263's.
- **Mr. Driller has the shaft above you on the upper screen, the game
  below** (Dec 31, 2026, #318; the owner's idea, as Namco's own Drill
  Spirits on the DS): rows the original never shows, an exception to
  Philosophy 3, with a switch that is on from the start. From moving
  mockups: the game's own frame carried on beside it, over black; as many
  rows as fit, over six. **The shaft goes by Gap between screens,** behind
  the hinge on Automatic, though the DS game goes straight on: "Id rather go
  with the apps behavior for other apps...tie it to the screen gap. If
  someone doesnt like it they can change it from automatic to no gap". **Turned round
  on Jan 2, 2027,** after playing it on the Duo: no gap is this game's
  default, by a Gap between screens of its own; the other games' stays
  Automatic. **Outside
  a run the VMU is in the ring of the game's own title,** not in the
  controller's window (the same day, from mockups: "is there anything we
  can do on the non game screens to frame the vmu in the games artwork
  rather than our default background?"); this game only. The
  game is on the lower screen for this game alone, by a Game screen setting
  of its own.

## The app's look and menus

The menus as they are today are `docs/MENUS.md`; this is why.

- **RetroDS's own screens are its own** (the game list, menus, settings),
  and may look modern; the game's screens stay the game's. The owner's UI
  pass (Nov 24, 2026): the game list's top screen with a small RetroDS
  banner, the game's logo and the Continue picture large; the font
  Barlow (Jost's italics were "too italicised"); Save state and Load
  state big, each with Undo (a load keeps the game as it was, a save over
  a slot keeps the old one); the accent red by default (Automatic since #194, below), the logo's red
  exactly (`#E00D1D`), no pale tints of it; surfaces neutral for every
  accent (OLED black in dark, white in light); GBA DS's quick bar off
  ("looks really bad"): a tap, L3 or the hotkey opens the pause menu
  (L3 since taken out, #164, below).
- **Glass menus** (Dec 7, 2026: the bevelled keys looked dated). Buttons
  are glass capsules, the selected one in the accent with a breathing
  glow. Lists draw no key per row: text rows with faint lines, a key for
  the selected one (the owner's pick of four mockups). The game list's
  buttons are a dock at the bottom; SELECT is Help, START is Settings.
  The list runs under the dock, which floats over the games in its glass
  with no band of its own (Dec 14, 2026, #140: with more games the band
  read as a black bar); the last row scrolls above it and the selected
  game is kept above it. The "Single screen only" tag follows the theme:
  a chip in its own grey, darker on the selected game (Dec 14, 2026, #140,
  the owner's pick of three mockups; it was a fixed green). Panels are
  solid. In-game messages are plain centred text with a fade,
  not pills.
- **The pause menu's Game page in two layouts** (Dec 7, 2026): the owner
  couldn't choose between the mockups, so both are a setting (Compact,
  the default, and Gallery). Load and Save-over confirm, the button
  naming the action as a question ("Load Slot 2?") in amber.
- **Auto-load** (Dec 7, 2026): the quit save if Save on quit is on, else
  the newest hand-saved slot.
- **A setting follows the tab that is lit** (Dec 10, 2026, #66): with
  This game chosen, a change is this game's. No control changes scope on
  its own, and none shows a choice it then ignores.
- **Back, the hint pill and L1 / R1 in Settings** (Dec 11 to 12, 2026,
  #107). Back is at the bottom left of every Settings page (the owner's
  pick of bottom right, bottom left and top left, from mockups at the
  Duo's and the Thor's sizes; it had been in two places). The hint pill
  shows the controls of the page that's open, with X Preview on the Unlock
  sound rows, and its changes are animated, not swapped. The L1 and R1
  keys sit at either end of a bar of tabs (Help, the art picker), as the
  pause menu's; the two-pane pages have no L1 / R1, shown or working
  ("dual pane menus shouldn't have l1 r1": their groups are a list, not
  tabs).
- **The pause menu's shoulder buttons, and Back** (Dec 13, 2026, #123,
  #124). L2 / R2 switch the settings pages' This game / All games bar,
  only while the menu is open (in play they stay rewind and fast forward,
  or the PlayStation game's), their keys at the bar's ends, grey; L1 / R1
  keys in the player's Color, as A and B, wherever they show. All four in
  Barlow Bold Italic (Futura before, GBA DS's pictures; picked over all
  upright from a mockup of both). L1 / R1 go round a bar of tabs, last to
  first. The device's Back opens the pause
  menu and steps back in menus, as B; Select stays the game's.
- **L3 opens nothing** (Dec 17, 2026, #164), with no setting for it: a
  tester playing with the stick opened the pause menu by accident. *"It's
  kind of a weird non-standard way to get to a menu. Tap and back should
  be enough. Back is the standard Android way anyway."* L3 can still be
  the hotkey button, held with another; tapped alone it does nothing.
- **Settings' pages** (Dec 7, 2026; Dec 11 to 12, #93, #90): In-Game,
  Look and Feel (App Appearance until #90), Dual Screens, Controls, Speed
  and Sound, Integrations, System. Look and Feel in groups: Theme, Menus,
  Library Art, Library Logos, Achievements. A change there shows on the
  top screen as it is stepped (#105).
- **Integrations** (Dec 10, 2026, #53; Dec 12, #90): what connects
  RetroDS to other apps, a group each, in the order RetroAchievements,
  SteamGridDB, Cocoon FE, ES-DE. Steps for another app say what to do
  ("edit the game", a menu path), never which button to press: those
  depend on the device and the player's mapping. A game started from a
  frontend has only Close RetroDS on its pause menu, no Close game.
- **The player's secrets** (Dec 12, 2026, #90): the RetroAchievements
  token and the SteamGridDB key are kept encrypted (Android's Keystore; a
  0600 file on the desktop), sent over https only, never in a log, a
  header line or a command line; RetroDS moved them out of `retrods.cfg`
  itself. No instruction tells a player to edit `retrods.cfg` or press
  Ctrl+V: handheld players have no keyboard. Android's text boxes stay on
  the top screen (`docs/DEVICE.md`).
- **Text** (Dec 7, 2026): sentence case, Title Case for Settings' page
  names, US spelling; the rules are in `CONTRIBUTING.md`'s Style. Casing
  changes are batched: each costs a pass through nine languages.
- **Update checks** on every game list open and every return to the app,
  at most every ten minutes (Dec 7, 2026): a daily check missed a release
  made the same afternoon.
- **After its own update RetroDS comes back** (Dec 10, 2026, #89): it
  opens again by itself where Android allows (Android 8 and 9), else a
  notification, "RetroDS was updated. Tap to open.", never silence. The
  notification permission is asked only when needed (Android 13 and
  later, as the player chooses Update now). No "Display over other apps"
  permission for this: too heavy. Android 10 and later allow nothing
  closer (looked up Dec 15, 2026: `docs/ANDROID.md`, Updates).
- **Two APKs a release** (Dec 6, 2026, #35): the updater takes the
  `-update.apk`, so GitHub's download counts tell new installs from
  updates (`docs/RELEASING.md`). From the next release the update file is
  `-updater-android-update.apk` so the Releases page lists the plain APK
  first (#68).
- **Video clips** (Dec 3, 2026, #28): off by default; the last 15 s, 30 s
  or minute; 30 fps (the default) or 60; with sound; both screens stacked
  with the README pictures' band between them; clips and screenshots both
  in `Pictures/RetroDS`, told to the media store (the owner turned down
  `Movies/RetroDS` and a folder of RetroDS's own). Why: capturing play
  without a capture card. Five-minute clips only if asked for (they need
  a real ring buffer and a lower bitrate).
- **Match display rate on by default** (Dec 13, 2026, #75): the game runs
  at the display's rate (60.000 frames a second on a 60 Hz screen, 0.16%
  under a Super Nintendo's), its sound resampled to keep its pitch, as
  RetroArch's default does. Off, a frame was shown twice every ten seconds
  or so. The Duo's screens offer only 60 and 120 Hz, no variable rate, so
  the game's own 60.0988 can't be the screen's. Players who set it
  themselves keep their setting.
- **SteamGridDB art** (Dec 6 to 7, 2026, #37): off by default; each
  player enters their own key (the repository is public, so none ships);
  the hero with the game's logo over it on the game list's top screen,
  Fill or Banner (the owner liked both layouts, so both are settings),
  the logo's place and size settings too; when it's on with a key, its
  logo comes before every other; the grid falls back to the ROM's own
  logo where SteamGridDB's scales poorly in a tile; a picker per game,
  with a search. Static PNG and JPEG only; the list never waits on the
  network. Cocoon FE's version is admired and closed: look, don't copy.
  This is the game list, RetroDS's own screen, so it doesn't touch "stay
  within the game's design".
- **Submit a bug report** (Dec 8, 2026): the last row of the pause menu's
  System page, and Settings > System on the game list for the app itself.
  It came back because players had no way to report (it went with the
  quick bar on Nov 24). Its note uses Android's own text box, so the
  keyboard's voice typing works; no speech model of RetroDS's own. In a
  local build HOME + SELECT also makes one, with no note, for the owner's
  checklists.
- **RetroAchievements' notices and page** (Dec 10 to 12, 2026, #84): the
  owner wanted choice, not one look. Banner style (Corner card, the
  default, Card, Pill), Banner position (six places; top right the
  default), the Achievements page as a List (the default) or a Grid;
  these are look, so they are in Look and Feel, and Integrations keeps
  the sign-in. Subsets are shown, a chip per set. Unlock sounds (Dec 12):
  common and rare (fewer than 1 in 10 players), Green by default, Blue or
  Off.
- **The game list by tabs, in words** (Dec 27, 2026, #194): SNES / PSX,
  Dreamcast, Xbox. The first design (Dec 21) had each family's logo as a tab;
  drawn by the app at the Duo's size the owner found them "hard to read and I
  think will just confuse people". SNES and PSX share a tab until 4
  PlayStation games are listed: a tab with one game in it is odd. The bar
  floats in the dock's glass, no band. Folders for each system were dropped:
  a press more each time, and they break the hero art.
- **Color is Automatic by default** (Dec 27, 2026, #194): the chosen game's
  console's own, blue on a PlayStation game in the shared tab too ("one rule
  everywhere"). A color a player chose is kept. The Dreamcast's orange (220, 95,
  9 in the menus, so a row's text reads on it at 3:1; its band is 228, 100, 10) and the PlayStation's blue (31, 95, 214) are the ones Orange and
  Blue give too: turned from purple, Orange came out brown. The logo follows
  the console whatever Color is: RetroDS's in blue (46, 123, 255, brighter
  than the keys, to read over dark art), RetroDC's, RetroDX's. The word
  "RetroDC" is nowhere in the app: players would think it's another app to
  install, as RetroDX is; in posts, "Dreamcast games in RetroDS".
- **The game start animation** (Dec 10, 2026, #95): the reels' slanted
  red wipe across both screens when a game starts and closes, two
  variants picked at random, paced to the game's load by default.
  **1 s by default** (Dec 13, 2026); Paced to loading stays a choice.
- **A game starts in its console, in 3D** (Dec 27 and 28, 2026, #267), for
  everyone by default ("they are too good"), in 2.1 ("a huge wow factor").
  Drawn live, one animation for each console, never a clip for each game. The
  consoles keep their names (on Dec 23 it was no 3D consoles at all): real
  models under CC BY 4.0, their makers credited. If a company asks for its
  name off, it's painted out of that console's picture
  (`tools/make_consoles.py`, HIDDEN) and baked again. Closing a game undoes
  the start, "wipe back, power off, remove cartridge or disc, spin the
  console and fade away", clockwise, its open or eject button pressed.
  RetroDS's logo stays on screen throughout.
- **What Game start animation offers** (Dec 28, 2026, #273): Console,
  Disc or cartridge, Wipe (1 s), Random (one of the first two) and Off, in
  place of the lengths, which changed nothing any more. **Random is the
  default** ("so either will play"; Console was, for a few hours). Whoever had
  a length or Off saved before 2.1 gets Random ("unless it was off -> make it
  random"); Off chosen since stays. LaunchBox's switch is on the
  setup's Game art step too, no step of its own.
  While a game starts, the list on the other screen fades out slowly
  (picked from clips, over black at once and a dimmed list). The disc or
  cartridge alone closes as its start undone: it spins down, shows its face
  again, then slides "off screen in an arc like the disc is being yanked
  away".
- **Blow on the cartridge** (Dec 27 and 28, 2026, #268): once in a while a
  Super Nintendo game doesn't start, until you blow on its cartridge. The
  words are the owner's: "The game won't start. Blow on the cartridge", above
  the cartridge in the glass pill; the cartridge low, right in front of the
  player (picked of three). Only blowing: no scratched disc ("doesn't make too
  much sense"), no wiping, no cotton swab. It lies flat before you blow, not at the blow
  (tried on the Duo: "you blow on the cart while it's still face up"), then
  moves from left to right, "just a little waggle", instead of shaking. It waits 15 seconds (6 at first).
  It comes at one start in 20 (40 at first), once a day at most. The switch is
  **Easter Eggs**, on by default, and Up Up Down Down Left Right Left Right B A
  START on a game's page brings it on purpose, however slowly it's pressed.
- **The microphone's four rules** (Dec 28, 2026, #268), "we absolutely must get
  this right": "No saved recordings whatsoever on the device"; "Recording
  cleared out of memory when finished"; "mics are disabled any other time in
  the app - no exceptions"; "No network traffic whatsoever". The one limit
  accepted is Android's own short sound buffer. The permission is asked for a
  second or two after the words are up, never as RetroDS opens: asked then,
  "it'll ruin the easter egg". How they're met: `docs/MENUS.md`.
- **The discs' and cartridges' pictures come from LaunchBox** (Dec 27, 2026,
  #267): the device fetches its own games', each once, and keeps them;
  RetroDS ships and hosts none ("as long as the devices only download once
  and store/cache it"). On by default, a switch in Integrations. The list of
  which is whose comes with RetroDS. Kept in `RetroDS/art/<system>/`, not
  `states/`: "only the pictures for actual states should be stored in
  states" (Dec 28; the older art followed in 2.1, moved once by renaming, with
  the caches and downloads to `RetroDS/cache/`; the settings and the games' own
  files after 2.1, #271). An exception to "everything on the
  second screen comes from the game itself": a disc's printed face isn't in
  its data, and it's only on the way into the game (`wiki/Philosophy.md`, 9).
- **Resident Evil 2 (Dreamcast) is chosen by its two real discs, and says
  its name** (Dec 28, 2026, #263): the printed discs side by side, "now that
  we have disc art let's use the disc art for the picker, and still go with
  the voice". Its title movie, the first plan, is out: games start in their
  consoles. For this game only (`docs/games/dreamcast.md`, DC-19, DC-22).
- **The setup on first start** (Dec 10 to 13, 2026, #81): players missed
  where games and the BIOS go, which screen the game is on, art,
  achievements, clips and updates, so a fresh install opens a short
  setup, one step a page, every step skippable and the whole of it too,
  each step setting the real setting; run again from Settings > System.
  Its look, the owner's picks from mockups (Dec 13): the page on the
  touch screen with the words and the rows; the other screen a brand
  header (the logo, the step's number, the title with the accent under
  it) and the step's icon on a key of the player's Color, not a ring of
  another colour ("should match with the set color scheme"). Between
  steps the page slides and the other screen fades; Done ends with the
  game start's band across both screens, without the drop from the logo
  ("just do the wipe"), 1 s in all and shown from the first frame. The
  game's screen is kept only once it differs from RetroDS's pick, so a
  game that wants the other screen (Final Fantasy VI) keeps it. All files
  access is asked on the setup's first page, Your files, not in Android's
  dialog (Dec 13): Allow lit in the accent, Not now beside it (not lit: it
  shouldn't be the inviting choice). All files access stays the permission:
  folder-by-folder grants give no paths, and the app's own folder is
  deleted on uninstall. An **Xbox folder** (Dec 13), tagged Beta, under
  the Super Nintendo and PlayStation folders on Your games and in
  Settings > System > Folders: RetroDS passes it to RetroDX, which sets up
  and starts NFL 2K5 (#128, in 2.0). A written exception to "RetroDS stays
  with its own games" and "the original Xbox is a separate project": the
  owner's sibling app, handed one folder, as Cocoon FE and ES-DE are
  worked with. The page says so in one line, with no date. Folders became
  a page in the setup's design (Dec 13: "getting too large for those big
  buttons"). A **Dreamcast folder** after the PlayStation's, in its
  pattern and wording (Dec 27, 2026, #196). With it Your games has five
  rows, one more than the Duo's bottom screen holds over their notes: the
  rows scroll ("the normal thing to do here would be to scroll the
  list"), as Settings' do. Offered and not taken: the rows closer
  together, the BIOS as a line without a row, the file types left out of
  the words.
- **Xbox controller style for RetroDX: a banner, not a switch** (Dec 14,
  2026, #128). On the Duo the controller style (XBox or Retro) is a
  system setting no app may change, so NFL 2K5's one-time setup shows,
  only when the device isn't in Xbox style already: "RetroDX plays best
  with Xbox controller style. Switch it in the device's settings. (Double
  press the Home button)" (the owner's words, verbatim). Already in Xbox
  style, it goes straight on into RetroDX. RetroDS itself stays in the
  Nintendo layout (right confirms, bottom goes back); switching back
  automatically is for later (the ways found are in the workspace's
  findings).
- **RetroDX's green and its page in Integrations** (Dec 14, 2026, #128):
  RetroDS's screens for NFL 2K5 (its tile and page, its start, its setup,
  Integrations' RetroDX) are in RetroDX's own green, the paint's of the
  launch animation, deep, its lit tones deeper still, no pastel (B of three
  mockups, `ui-mockups/retrodx-green`: "closer to OG and 360"); not one of
  the player's Colors. Settings > Integrations has RetroDX (Beta): what
  RetroDS sets up for it (resolution, graphics driver, the Xbox folder) at
  hand, and a way to RetroDX's own settings (hakux-ds #88). RetroDX's
  settings rebuilt in RetroDS's look is RetroDX's own work, after 2.0
  (hakux-ds #89), not settings carried through the handoff.
- **NFL 2K5 starts in a 3D Xbox** (Dec 28, 2026, #277), the prototype shown in
  2000, the chrome X, as the other systems' games start in their consoles. The
  disc goes down through a slot in its top right arm (ours: the prototype never
  had one); the retail logo's X is in the core, the right way up. Decided on the
  mockup (the workspace's `ui-mockups/xbox-model/xbox-start-mockup-2.mp4`). It
  replaces RetroDX's painted logo; RetroDX's logo stays at the top left.
- **The console menu** (Dec 28, 2026, #269), a floor above the tabs: *"on app
  open start on consoles that can be spun and moved with touch -> then have the
  tabbed interface we settled on earlier? Setting to start on the tabbed menu
  instead?"* From the mockups (the workspace's `ui-mockups/console-menu-269/`):
  the console's name in the corner, the tile growing into the list, a round
  button at the bottom to go up, RetroDS opens on Consoles or Games. Closing a
  game goes to the list, not the consoles. The consoles' logos are fetched by
  each device from Wikimedia Commons, never packaged. They turn
  clockwise by themselves, and the flap over the Super Nintendo's slot is shut with
  no cartridge in it: one going in, as a game starts, pushes it down; it's the
  case's light grey, a little dirty as the rest of it is, and flush with its top. Most of the smudging on the Xbox's chrome is out (15 % left), its brushing,
  scratches and reflections as they were (the owner on the Duo, Dec 29, 2026).
- **RetroDX's launch animation is gone** (Dec 28, 2026, #277, above). As it was
  (Dec 13, 2026, #130): when RetroDS starts
  NFL 2K5 through RetroDX, the top screen plays RetroDX's own start, not
  the band: the art fades, RetroDS's logo glides to the middle from where
  Settings' logo size puts it, and RetroDX's green paint is sprayed on
  stroke by stroke (never faded in), "beta" under DX. Decided on the
  owner's mockup (the workspace's `ui-mockups/retrodx-launch/`), drawn by
  RetroDS in code, not a video. Built in its own file with a small
  interface (Dec 14, 2026) that #128 calls at NFL 2K5's start; Game start
  animation Off turns it off too. Its art generator
  used scipy: "fine as a dependency"
  (Dec 14, 2026), for the tool only, not the app. The motion on the Duo
  approved from recordings of its top screen (Dec 14, 2026: the logo Large,
  Off, and Large at half speed, "all 3 look good"). The two paint layers,
  cropped to the screen, are in the repository (`assets/brand/retrodx-*.png`,
  Dec 14, 2026) so the art can be baked again without the owner's
  full-size files.
- **Menu haptics** (Dec 11, 2026, #109): a tick on every D-pad move, as
  the best Android frontends do, using Android's own built-in tick, not
  an effect of RetroDS's.
- **The theme check's floors, relaxed** (Dec 10, 2026, #87): it fails
  only what is hard to read, text under 3:1 and icons under 2:1, and a
  selected item that can't be told from the rest; not WCAG's 4.5:1.
  "We're splitting hairs: a simple emulator for a few hundred people."
  Dropped on Dec 28, below.
- **No contrast ratios in the theme check** (Dec 28, 2026, #278): colors
  are judged by eye, on the contact sheets. It failed pages over a number
  when they looked fine. It still draws every page in the 14 combinations,
  and fails a color fixed in the code and a selected key that looks like
  the plain ones.
- **Every list carries on after the finger and springs back at its ends**
  (Dec 27, 2026, #266): *"In general our scrolling feels like a device from
  2005. There is no spring or 'trackball' nature to it. Once you lift your
  finger scrolling stops."* One scroller for all of them (`docs/MENUS.md`,
  Scrolling), no setting for it, at the usual strength of three tried on
  the Duo (0.998 of its speed each millisecond); the games' own pages and maps keep each
  game's design.
- **Help's General tab asks players to report issues on GitHub** (Dec 7,
  2026).
- **The older pages in the current design** (Dec 18, 2026, #157; the
  owner's picks from lettered mockups at the Duo's, the Thor's and the
  Pocket DS's sizes, `ui-mockups/older-pages-157`): the update screen,
  Hotkeys, Map Buttons and the folder picker on Settings' glass page, not a
  plain fill. The update screen's What's new on the top screen, large (C of
  three: "top screen has more real estate"); its buttons with keys of their
  own and their glyphs, A Update now, B Later, X Skip this version, so the
  D-pad only scrolls (A of two, then "the update and later buttons should
  work with their buttons and show their glyphs"; X for Skip, the
  recommendation). Hotkeys' Reset to defaults a row (A of two). Map Buttons
  a list of every button, each remapped alone, with Map all buttons at the
  top asking for each in turn, one a page ("have A but then have an option
  for B at the top to map as you press (retroarch has this option)").
  RetroDS's own folder picker on Android too, with All files access
  (asked: "Is this possible outside of the android picker itself?");
  Android's without it.
  From the Duo the same day: Map Buttons under Left stick as D-pad, and
  no Home row on Android ("home brings you actually home"). Settings'
  other screen the brand header, not the game's art ("similar to how we
  have the updates page now"; A of two, the page's picture on a key), and
  then no heading on the page under it and no logo on the header (B of
  three: "it gives more room for expansion"). Look and Feel's other screen
  by its group: Theme and Menus the header (the pause menu's picture there
  while its row is chosen, not under the rows), Library Art and Logos the
  art, Achievements the header with the sample banner where it shows (no
  game picture: none can ship, and "just show a black screen with the
  location of the banners in the style of the other black screens").

- **A game's page** (#170; planned for 2.1, then "this will be part of 2.0", Dec 19, 2026, once it was built; the owner, Dec 18 and 19, 2026): "a
  more console-like home", as Xbox does it. **A opens a game's page, X
  starts it straight away; START and SELECT stay Settings and Help** (the
  issue first had Start launching and Settings moving: "I thought we were
  picking X to launch straight into the game and A to go to the game
  screen that way start and select stayed the same"); the list / grid
  button stays on the dock without a key. From lettered mockups at the
  Duo's, the Thor's and the Pocket DS's sizes, shown as an HTML page with
  recordings (`ui-mockups/game-page-170`): the top screen keeps the art
  and the game's own logo, the facts on the plate where its picture was
  (over its name in words, the owner's own mockup); the page takes the
  whole screen (over Settings' glass panel); what a game hasn't got is
  left out (over saying so); the list parts round the game's row on the
  way in (over three other ways, once seen slowed: first "grow", then
  this); the start's band grows out of the key pressed (first the band
  from the edge, then this), and one start animation everywhere, so X on
  the list starts it from the game's row. **No line on what the game's
  second screen does** on the page ("that just seems like cheap real
  estate to fill up whitespace"); my suggestion of the second screen's
  picture as the game was left was turned down ("that's just the last
  autosave, so that would conflict with the save states"); in its place
  **recently unlocked and close achievements**. **Clips**: "showing saved
  clips for the game, then we can have a gallery and then select to
  share (then using Android's share sheet)", and on its top screen "just
  play the game play rather than the two screens stacked". Mockups of
  motion are recordings from now on: "a lot easier to see than contact
  sheets". No place names on save states ("Narshe"): that needs per-game
  data, #14. After the first build on the Duo (Dec 19, 2026): **Start from
  your save and X are gone from the page** ("drop X entirely as well as
  the 'start from your save'. A is play"; "A should just be to select
  continue, or a state if selected. X and its hint has no reason to
  exist"), and **an Achievements button** takes Start from your save's
  place, opening the pause menu's achievements page itself, List or Grid
  as Settings says ("we should copy the in-game list verbatim and also
  adjust to the setting that is set in settings"); a list of the page's
  own was built first and taken out. X on the list still starts a game.
  **Settings and Help open the same way** ("can we have the same grown
  animation for the settings and help pills on the game list?"): each
  grows out of its key in the dock's pill and goes back into it.

## How the work is done

- **The owner decides what gets built** and tests on the device; nothing
  counts as working until it has run on the Duo.
- **A session tests and looks before the owner does** (Dec 8, 2026): "far
  too many single changes > test on the Duo > that didn't work > fix >
  test again". Most of what the Duo found could be reproduced on the PC.
  The owner is asked for design picks (from mockups, before the build)
  and for feel and taste, once, with a checklist. The checks are in
  scripts and hooks, not only in instructions, because instructions drift
  in long sessions (`docs/TESTING.md`).
- **Design choices are picked from rendered pictures** before anything is
  built (Dec 2, 2026, after Super Mario World's first pages "lost the
  plot visually"): mockups from the real code, the options lettered.
- **One build for a finished set** (Nov 22, 2026): no build, push or
  install after each step ("That will take forever"). Local builds (Dec
  3, 2026) are for iterating on small fixes; CI is for pull requests and
  releases.
- **Open work is GitHub issues, on the board** (Dec 8, 2026): one issue,
  one full session, one branch `<slug>-issue-<N>` and its worktree. No
  handoff files. A merge needs the owner's own words for it.
- **Builds and tests use the whole PC** (Dec 10, 2026): in parallel by
  default, serial only with a reason written beside it. A day was lost
  merging two pull requests while the suite ran on one core and repeated
  itself.
- **The suite runs once a pull request** (#94), and the quick check is
  enough before a Duo build (Dec 11, 2026, #106): the full run before
  every Duo build, about 12 minutes when shared code changed, was mostly
  thrown away. Changed on Dec 15, 2026: the next entry.
- **One check per pull request, under 5 minutes; Duo builds wait on no
  suite run; the heavy run follows the merge** (Dec 14 and 15, 2026,
  #147: "I feel like we overshot what's useful"). Measured over a week:
  2 hours of checks for each hour of a session's work, the whole suite
  5.1 times an issue because every Duo build needed its pass on the very
  commit, 58 builds forced past that and the notes file `touch`ed 15
  times, and no regression caught outside a branch's own area. So the
  build and install scripts ask only for a clean tree; the stop hook and
  the look-notes gate are gone (looking at the pictures stays, said in
  the pull request); the pull request's check has a budget, and when it's
  over its slowest cases are marked `"heavy"`, no new rule added instead;
  the heavy run (whole soaks, the whole theme check) runs on `retrods`
  after each merge, in the background, and before a release. The merge
  lands first, so new worktrees can cut from it at once; `retrods` can be
  red between a merge and its fix, and that is accepted.
- **A change to shared code runs a short set, not every game** (Dec 22,
  2026, #215): the app's cases, the game page's, RetroAchievements' and
  each game's fresh boot, with every case of a game the change names, and
  three cases for what planted faults showed the rest missed. Of
  the last 45 merges 42 had run every game, 7 to 18 minutes each against a
  budget of 5. The cores, `src/emu.c` and the suite's own shared parts
  still run every game. Given up, and accepted: a deep break in one game
  can show in the heavy run, about 30 minutes after the merge, instead of
  before the pull request.
- **A picture's hash may be in the repository** (Dec 15, 2026, #147): it's
  a fingerprint, the pictures stay outside. Approved pictures are kept by
  hash, their hashes in the branch (`tests/golden/`), so one branch's
  approvals can't fail another's check.
- **A question for the owner states its recommendation first** (Dec 8,
  2026), so that "yes" means one thing; where the choice changes what's
  on screen, as lettered mockups.
- **An issue's "decision" is checked against the owner's own words**
  before building (Dec 10, 2026, #66): one had inverted the bug, and two
  builds went to the Duo for nothing. State the bug as the owner sees it
  first.
- **A checklist for the owner's sitting with the Duo stays outside the
  repository** (Dec 9, 2026): it is rewritten each round, not
  documentation. The coverage page and the rules stay in.
- **Nothing posted on GitHub names another project's issues, pull
  requests or people** without the owner's approval (Dec 9, 2026): GitHub
  adds a "mentioned this" link on their side that can't be removed.
- **No new process** (tools, boards, files, conventions) without the
  owner asking (Dec 8, 2026): finish what's on the board first.
- **Tooling fitted to the work** (Dec 8, 2026): a second screen needs a
  memory map, not a matching decompilation, so RetroDS builds its own
  small tools (the harness, the suite, `look`, replays) and doesn't wait
  for decompilations to finish.
- **One table of game modules** (Dec 21, 2026, #14): "one table of game
  modules in place of the per-game flags (nat, alt, sot, mw, yiOn, f6) and
  the chains that test them, with no change in behaviour"
  (`src/modules.h`; `docs/ARCHITECTURE.md`, Adding or changing a game). A
  system's default for its games without a module is a row too, "so Code:
  Veronica can later get its own beside the Dreamcast default". When a
  game's own `open` says no, "use its system's default module's hooks,
  not none, so a Dreamcast game keeps its VMU, options and picture". A
  game's own codes for the core are a hook that still runs "after the
  player's cheats, and again when they change". The screen copy (GBA
  DS's, unused) went in a commit of its own: "A state that holds a SNAP
  block must still load". What the table found and didn't change: a
  Super Nintendo game without a module leaves the other screen black
  (#208: "Don't fix it in #14, even if it's a one-line change"), and
  Symphony of the Night has no title of its own. NFL 2K5 and RetroDX's
  code "stay exactly as they are".

## How RetroDS got here

`CHANGELOG.md` has each release; this is the order of the work before and
between them.

- **Nov 21, 2026:** a fork of GBA DS v1.5.6 (`3b452dc`) as SNES DS. **M0**
  (host only): the libretro `emu.c` with two instances, a harness that
  copies Super Metroid's state to the second and opens its map, bench
  numbers for bsnes and snes9x (`git show 25d462c:docs/M0-results.md`).
  **M1:** SNES games on one screen, desktop and Android: GBA-only
  features removed, the core swapped for bsnes, the core packed three
  times, logos from a third copy.
- **Nov 24, 2026:** **M2** (PR #3), Super Metroid's second screen (its
  own map, the SAMUS page, touch; the game on the Duo's bottom screen),
  and **M3** (PR #4), A Link to the Past (the overworld assembled from
  what the player has seen, dungeon maps, the items), merged after the
  owner tried them on the Duo; `game.c`'s two second screens split out
  (PR #5). The rename to RetroDS, on the new main line `retrods`. The
  owner's UI pass, and A Link to the Past's second round.
- **Nov 25, 2026:** the PlayStation (PR #6): SwanStation, discs, and
  Symphony of the Night. **v1.0.0**, the first public release; the
  repository made public. M4 was to be Chrono Trigger: dropped, Final
  Fantasy VI took its place.
- **Nov 26 to 28, 2026:** v1.0.1 (the supported-games filter, lists past
  256 games), v1.0.2.
- **Dec 3 to 4, 2026:** **v1.1.0** (PR #30): Super Mario World, video
  clips, RetroAchievements on both systems. v1.1.1: Symphony of the
  Night's crash on a fresh start (#29).
- **Dec 7, 2026:** **v1.2.0** (PR #41): Yoshi's Island, the glass menus
  and the new pause menu, SteamGridDB art.
- **Dec 8 to 12, 2026:** the toolchain (the suite, `look`, Duo runs,
  replays), work by issues, Final Fantasy VI audited against its
  disassembly and merged (PR #80), `.chd` and `.pbp` discs (#40),
  Integrations, Look and Feel, RetroAchievements' own look, the game
  start animation. Next: v2.0.
