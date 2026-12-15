# Final Fantasy VI: what was checked, and how

Two passes over FF6-2 and FF6-3 (the battle pages, touch, and the party's list on the game screen), both against the game's own code in the disassembly (`everything8215/ff6`):

- **The audit** (Dec 7 to 8, 2026): the battle menu's 66 states and every command, case by case (the tables from "The game's menu states" on).
- **The census** (Dec 8, 2026): the game used as its own tester. Every formation in the ROM was started and played by seeded random taps and pad presses with two detectors on, in Wait mode, in Active mode and on Rev 1; then every monster whose script stages something (dialogue, monsters entering and leaving, a change of battle) was pushed through its script. What a person who knows the game would have had to look for, the game listed itself.

Rules are in `final-fantasy-vi.md`. Verdicts: **right** (checked against the game, the check named), **fixed** (was wrong, fixed, the check named), **covered** (a place no run had reached, reached without playing on Dec 9 and kept as the case named: "Reached without playing"), **stopgap** (the game's own picture moved over: works, not drawn by RetroDS), **not covered** (RetroDS does nothing for it; what happens instead), **untested** (should work by how it's built, nobody has run it), **limit** (known, written down, not fixed), **question** (for the owner).

Everything here is **host** unless it says device.

On the **device** (the Duo, by the session over adb, `scripts/duo-run.sh`; the owner's own checklist is kept beside the repository, `../showcase/ff6-audit/ff6-duo-checklist.md`, and was first gone through on Dec 8): the build of Dec 8, 2026 (1.2.0-ff6, commit 38a3f01), pictures of both screens beside the PC's:

- **Whelk's dialogue** (case dialogue): "VICKS: Hold it!" uncovered on the game screen, as on the host; after the talking the party's list is back by itself.
- **An ordinary turn** (Fight on a Brawler, a picture every 12 ticks from the tap through Terra's attack to Edgar's turn, 31 pictures): the party's list is on the game screen in every one; no blink to the game's own windows.
- **Party list on the game screen: Off**: the game's own command and party windows, nothing over them; the page below unchanged. As the host's picture.
- **The opening from power-on** (New Game, ticks 1400 and 2600): the narration above, the logo below; no party screen.
- **A save on the world map**: the party screen below; with the game's menu open, the menu below and the logo above; back again after B.
- **Cost** (the log's five-second windows): three turns with the list on, 60 fps held (60.0 to 60.2), emulating 5.85 ms a frame (worst window 6.14), drawing 1.38 ms (worst 1.82); with the list Off 5.80 and 1.68; walking the world map 5.44 and 1.17. Recognition adds nothing that shows. The only stalls were the runs' own pictures.
- Earlier that day: both Submit a bug report rows (the pause menu's report pulled and replayed on the PC to the same picture). The night before, on the first build: the commands page with taps through a turn, and Row with the Short command set.

- **The second round's build** (Dec 8, 23:49, commit 9ffa2eb), after the owner's checklist: slot 3's state says GOGO and slot 6 goes Terra's eight attacks, Def., EDGAR's four (as on the host: neither of the owner's two doubts there reproduced); a finger held on the Item list's arrow runs to 14/14 and stops; twelve taps took Whelk's speech to the next turn (eight of them while the game waited); the Slot words show with three reels stopped and not with two; the menu's fades in step at five moments; a tap on the party screen opens nothing. The bug report's note in Android's own text box: opened from the pause menu by a script, typed into from the PC over adb, OK pressed: saved "with a note", the note in the report, the report replayed on the PC to the same picture. The keyboard showed its suggestions and its microphone button there; speaking into it is the owner's to try.

- **The owner's picks** (the build of Dec 9, 01:15, commit 60dafee): Down held on the D-pad in the Item list stops on the last item (14/14, the game's scroll at `40`, its row 3) and Up goes back; Cure, All, a tap on a marked name: All yellow, the hand on all four, the game's own hands on all four characters, the spell cast; the SwdTech page with its numbers and the hand on the technique tapped; a notice raised by a script at the top of the game screen. All as the host's pictures.

- **The harness list's build** (Dec 9, 05:16, commit 7cd27c9; "Reached without playing"): START pauses with the party's list and the page as dim as the battle, and full again; the Floating Continent's countdown on the wait page, the commands page and the target page (5:57, 5:53, 5:52) and on the party screen's Time (5:58; the game's menu a moment later 5:56); Y in Kefka's Tower: both screens black between the parties, the second party's screen after; A at the airship's wheel: the prompt, both screens fading, black, the party screen back with the world map from the air; the final battle's first formation: Fight's three hands on three buttons without names, a tap confirms; Kefka's words uncovered, the list back on the turn; a shop whole on the second screen (in the first half second after a state loads straight into a menu the game screen shows the game's name in letters while the logo is still being made, as in any game). Cost: 60 fps held in the battles (60.0 to 60.2), emulating 5.68 to 6.03 ms a frame, drawing 1.05 to 2.78 ms; each screenshot stalls the app about 0.4 s, which is all the stalls there were (the lift-off run's window, with four screenshots in it, reads 38.8 fps for that reason).

- **The march's builds** (Dec 9; FF6-7, issue #69; the last at 15:07, commit 7a747e97): the whole march run on the Duo by script from the state a moment before it (128 s): the ground on the second screen for its 7021 frames in one piece, as dark as the game's picture through the fade in and the fade out; the logo over it the same grey one as on the black screen before and after; the pictures as the host's. Frame time: 60 fps held in all 21 five-second windows of the march without a screenshot in them (60.0 to 60.2), emulating about 5.1 ms a frame, drawing 1.68 to 1.83 ms (walking with the party screen was 1.17: the ground and the logo cost about 0.6 ms a frame). Two things only the Duo showed, both the owner's: carried on exactly, the perspective looks over-zoomed low on the second screen (the logo was put over it; an eased perspective was built, tried and taken out); and a logo dimmed by a texture colour set for one draw came out pure white on the Duo, whose drawing is recorded and played back later (fixed: a picture of its own at half strength).

Every run checked the owner's files before and after (606, none changed); the ten staged battles in slots 0 to 9 are byte for byte as they were.

## How it's checked

| Check (`scripts/check-games.sh`, cases in `tests/regress/ff6.json`) | What it does |
|---|---|
| `ff6states` | the page against the game's menu queue, every frame, through ten flows (1260 frames) |
| `ff6taps` | twelve taps as the app makes them, against the action the game queued |
| `ff6cases` | the 79 staged battles of `tools/ff6_cases.py` (a row each: a party made by `tools/ff6_save.py`, loaded through Continue, a formation started): steps, then what the page as text and the game must show, and must not |
| `ff6soak` | ten battles (front, back, pincer, side, six targets, three bosses) played by seeded random taps and pad presses with both detectors on, with the address and undefined-behaviour sanitizers |
| `ff6fresh` | power-on with no state and no save, through New Game to Narshe's first battle, then soaked |
| `ff6scenes` | FF6-5 and FF6-4 outside battle: the opening never shows the party screen; a save with control does, on the field and on the world map; the ending's cinematics aren't taken for a menu |
| `ff6rev1` | 47 of the staged battles on Rev 1, each from its own state made with that ROM, and a soak |
| `ff6final`, `ff6ending` | the final battle the game's own way through its four formations; the real ending's first 3000 frames ("Reached without playing") |
| `ff6timing`, `ff6swap`, `ff6vehicles`, `ff6countdown` | real scenes looked at every frame: when the logo comes and the party screen returns; Y between parties; chocobo and airship; a countdown in battle and on the party screen |
| `ff6march`, `ff6-march` | FF6-7: from power-on to the opening's march, RetroDS's own Mode 7 drawing of the ground against the game's picture on the game's own lines, every frame through the fade in, the middle and the fade out; the app's pictures of both screens through the march |
| `ff6-final-*`, `ff6-menu-*`, `ff6-pause`, `ff6-party-swap`, `ff6-airship-liftoff`, `ff6-countdown-*`, `ff6-opera-prompt` | the app's own pictures of those places (goldens) |
| `ff6pad`, `ff6menus`, `ff6acts`, `ff6party` | (from November) the pad moves the hand as drawn; each command's menu and list; taps that act; the party screen pixel for pixel |
| `ff6-battle-above`, `ff6-party-list-off` | the app's own pictures of both screens (goldens): the party's list over the game's windows; with the setting Off, the game's own windows |
| `ff6pad` (the target page), `ff6-target-pad`, the staged `pad-targets` | Dec 14, 2026, issue #76: on the target page the D-pad follows the page's buttons, in normal, back, pincer and side battles, held, with All, three in the party; the game's own order when the page isn't on show |
| `ff6dialogue`, `ff6-dialogue-tap` | Dec 14, 2026, issue #78: a tap is the game's A on a waiting dialogue and nowhere else (the Opera's choice, walking, the world map) |
| `ff6title`, `ff6-title-black`, `ff6-march` | Dec 14, 2026, issue #77: the second screen black from power-on through the title and a new game's opening, the logo first with the march |
| `ff6sky`, `ff6-title-black`, `ff6-title-sky` | Dec 15, 2026, issue #150: the title's sky on the second screen: RetroDS's drawing against the game's own lines on every frame of the title (1.0, and Rev 1 by hand), the app's pictures through the whole title |

The two detectors run in every soak (`ff6 soak`), in the harness only:

1. **Episodes** (`ff6 episodes`): every run of frames in which the party's list is off the game screen during a battle, with why (the battle's start, a dialogue window, nothing recognized), what the game's script was doing (`ff6 gfx` lines: its graphics-script commands), and a picture. A soak fails if the list is over a dialogue, or off during an ordinary turn.
2. **The game's own text** (`ff6 text`): the names in the game's windows, read from video memory (the party's lines, the open menu's commands, the enemies, the open list's rows), against what RetroDS shows; and every monster the game lets be targeted against RetroDS's buttons. A difference that holds 45 frames fails.

The contact sheets: `tools/ff6_cases.py sheet ROM out.png` (the game's picture beside the page for every case) and `tools/ff6_census.py sheet DIR --kind KIND` (every episode's picture). The census itself (`tools/ff6_census.py state`, `formations`, `stage`, `report`) takes half an hour a run and isn't in the suite: run it again after a change to how the cover or the names are told.

## The census

Each formation: `ff6 fight F front` from a walking state with a strong party (level 99, 9999 HP, every spell, an esper), then 1500 frames of soak.

| | USA 1.0, Wait | USA 1.0, Active | Rev 1, Wait |
|---|---|---|---|
| Formations started and soaked | 576 of 576 (14 have no monster in the table: `$1F8`, `$20D`, `$233` to `$23E`) | 576 | 576 |
| Frames; the party's list on the game screen | 836,448; 93.5% | 835,426; 93.5% | 836,657; 93.5% |
| The party dead at the end | 0 | 0 | 0 |
| Battles over within the soak | 43 | 48 | 42 |
| The game's text against RetroDS's, differences that held: party, commands, enemies, list | 0, 0, 0, 0 | 0, 0, 0, 0 | 0, 0, 0, 0 |
| Failures | `$1FA` | `$1FA` | `$1FA` |
| Recognition's cost, a frame | 0.115 ms | 0.120 ms | 0.099 ms |

(Active's row is the second run, after the detector's fix below; the first had one more failure, `$1A5`.)

**Every run of frames with the list off the game screen** (Wait; the other two runs agree but for one or two short ones), by kind:

| Kind | How many | What it is | Verdict |
|---|---|---|---|
| start | 566, in 566 formations, 45 to 275 frames | the battle's start, till the game's own windows are up and recognized | right (FF6-2: nothing covered till then) |
| dialogue | 17, in 17 formations | a battle that opens on a dialogue or an event: `$180` to `$182`, `$185`, `$186`, `$188`, `$189` (the scripted event battles), `$1B0` Whelk, `$1B4` TunnelArmr, `$1BF` and `$1C0` Tritoch, `$1CE` Wrexsoul, `$1E5`, `$1F1` to `$1F3`, `$202` Kefka | right: every picture looked at on the sheet, the game's dialogue window uncovered in each |
| nobody | 13, in 5 formations: `$1FB`, `$1FC`, `$1FD`, `$1FE`, `$187` | battles the game plays itself or that name no one in the party window (the Imperial camp's and the opening's scripted fights) | right: nothing of the game's to recognize, so nothing covered |
| between | 3: `$1D7` (the final battle's first tier), `$1FB`, `$1FC`; 7 to 11 frames | the game holds a window half open while an attack's animation plays, for longer than the 40 frames RetroDS waits before it takes the list off | **limit**: the game's own windows show for 7 to 11 frames (a sixth of a second) |

**What the census found:**

| Formation | What | Verdict |
|---|---|---|
| `$1FA` (L.60 Magic alone) | started by force it shows the game's own menu in a state the game never reaches (a lone character in the second place, the menu open on the first): 140 names asked for past their tables' ends. The names come back empty, nothing is read out of bounds (the sanitizer run is clean) | **limit** of the census, not of the app: a scripted battle that can't be started the way the game starts it |
| `$1A5` (Phunbaba), Active mode | while his Escape plays the game has already marked him gone (`$3A3A`) but its cursor can still land on him; RetroDS has dropped his name and button | right as it is (he leaves 120 frames later); the detector was too strict, fixed |
| `$1B3` (Vargas) | he blows one of the party away: the game's party window then has three lines, RetroDS still showed four | fixed: the party is the game's own lines (`$64D6`), case party-lines |
| `$1B0` (Whelk) | RetroDS named the head; the game's window never does (the monster's hide-name flag) | fixed: a button without a name, case hidden-name |
| several | monsters that had died, escaped or weren't on the field yet still listed | fixed: alive by the game's own rule for its name window (`UpdateMonsterGfxBuf`) |
| any list longer than four rows | after a tap on a row outside the four the game's window shows, the game moves its cursor there but doesn't draw its list again till it scrolls: its own window shows the rows from before for the rest of that turn | **limit** (seen only with Party list Off: the list on the second screen is right). A tap on a row inside the game's four no longer moves its scroll (fixed) |

## Reached without playing (Dec 9, 2026)

The places the census and the Duo runs hadn't reached, each got to in the harness: from a state or save in `test-data/final-fantasy-vi/` (the downloads included), a save made by `tools/ff6_save.py`, the pad, or the game's own event started as the field starts one (`ff6 event ADDR`: the same writes as the field's code at C0/480C; the harness only). Each was run, its pictures of both screens taken with Party list Off and looked at (`build/look-notes.md`), and kept as a case. Every lead from outside was checked against the disassembly first.

Through every run below: no game window or boss line was under the party's list; the list never gave way to the game's windows during an ordinary turn; every kind of button on each page was tapped and did what it says; the names, numbers and lists were the game's (`ff6 text`), but for the bugs marked.

| Item | How it was reached | Result | Case |
|---|---|---|---|
| A Phantom Train ghost in the party, Possess | a save with the game's own ghost (actor 16's starting properties) in the party | covered | `ghost-possess` |
| Relm's Control when it takes | Relm at level 99 against a Lobo (formation `$04`) | **bug, fixed**: the target page's header read "Control" for the monster's own attack; covered | `control-takes` |
| Gau's Leap on the Veldt | the battle's Veldt flag (`$11E4` bit 1) set as the Veldt's battles set it | covered | `leap-veldt` |
| The Colosseum's fight | formation `$23F` with the character, monster and prize as the Colosseum's event sets them (`$0205` to `$0208`) | covered: the page waits, no tap is taken | `colosseum` |
| The final battle: the order menu, the changes of formation, Kefka's words | a downloaded save in Kefka's Tower; the field's script pointed at the order menu (CA/0F4B), then at the battle command (CA/0F6D); the monsters' HP lowered so the game's own script changes the battle (`$1D7`, `$200`, `$201`, `$202`) | covered: 12 soaks, no failure, no text differing. The first three formations' nine monsters hide their names (buttons without names, as the game's window); Kefka in `$202` is named | `ff6-check-final`, `ff6-final-order`, `ff6-final-fight`, `ff6-final-kefka` |
| The final battle's lineup | the same run: Terra fell in `$200` | covered: the next formation's party has someone from the reserves instead, and the page's party follows | `ff6-check-final` |
| The ending | the same save, the ending's event (CA/1379), run 90,000 frames to THE END | **bug, fixed**: the menu program plays the ending's cinematics, and RetroDS took them for a menu (the ending would have moved to the second screen under the logo); covered | `ff6-check-ending` |
| Shops | event command `$9B` (CA/67B7) | covered: the game's screen whole on the second screen, the logo above; the pad works it, a tap does nothing (the owner's rule of Nov 27) | `ff6-menu-shop` |
| The name screen | `$98` (CA/7EE2) | covered | `ff6-menu-name` |
| Party selection | `$99` (CA/02DA); and for real on the way into Kefka's Tower | covered | `ff6-menu-party-select`, `ff6-check-timing` |
| The Colosseum's choice of an item | `$9A` (CB/78DC) | covered | `ff6-menu-colosseum` |
| The X menu's Skills, Equip, Relic, Status | the pad, from a walking save | covered | `ff6-menu-skills`, `-equip`, `-relic`, `-status` |
| Guests: Banon, Leo, a moogle | saves with each guest's own starting properties | covered | `guest-banon`, `guest-leo`, `guest-moogle` |
| Charm and Condemned | put on as the game's effects put them on | covered: Condemned named as the game's status window names it; a charmed character gets no turn | `status-charm-condemned` |
| A long scene, timed | the scenario choice (a downloaded save standing at it): Mog walks to Locke, A | covered: the party screen through the scene's first 600 frames (10.0 s), the logo for the next 271, the party screen back in the frame Locke can walk | `ff6-check-timing` |
| A scene with nobody in the party | the same save, Sabin's scenario | covered: the logo; the party screen when he stands on the world map | `ff6-check-timing` |
| World-map cutscenes, timed | a Tent used from the menu on the world map (9.0 s); the airship going down onto Kefka's Tower (B over the tower); the ending's flights | **bug, fixed**: the world map's test for "the player has control" was the one for opening the menu, false during every step (ten seconds of walking without a stop would have brought the logo) and true during a scripted flight (a long one would never have). Now the game's own flag for a script running (`$E7` bit 0); covered | `ff6-check-scenes`, `ff6-check-timing` |
| The way into Kefka's Tower | the airship lifted off, B over the tower, "Right. We're going in!", the party selection worked by the pad, the scene after it | covered: the logo once the scene is ten seconds old, the party screen back in the tower | `ff6-check-timing` |
| A window style and a font colour other than the defaults, in battle | a save with Config's window 5 and a yellow font | covered | `window-style` |
| X and Y between ready characters | Terra's turn held till everyone is ready, then X, X, Y (the command list's own check: X the next ready character, Y the one before) | covered: the page follows each switch in 17 frames, never blank | `switch-xy` |
| A target on the other side | three Ghosts (undead): Cure and Fenix Down on a Ghost, Fight on Edgar asleep | covered: a tap on the other side moves the game's cursor across | `other-side` |
| START pauses | START on a turn | **bug, fixed**: the game draws no word, it halves its whole picture's brightness; the party's list and the page stayed at full brightness. They dim with it now; nothing else changes while paused; covered | `pause`, `ff6-pause` |
| L and R to run | both held with a target page open, then at the commands | covered: All takes L or R alone, never both; the party runs | `run-lr` |
| Quick | Terra casts it (its row found by paging: the game's battle list keeps a place for every spell anyone in the party knows) | covered: her commands twice with nobody between | `quick` |
| Palidor | Terra summons it | covered: the hand on all four of the party; the names stay, nobody's commands come up till they land | `palidor` |
| Spells that are always on everyone | from the ROM's targeting bytes: Quake, W Wind, Merton (both sides); Quartr, Meteor, Ultima (the enemies). (X-Zone, Warp and Quick can't be moved either.) | covered: no All button, the hand on everyone it hits, any target casts it | `all-only`, `all-only-quake`, `-merton`, `-meteor`, `-quartr`, `-wwind` |
| Y changing party on the field | the save in Kefka's Tower (three parties), Y three times | covered: both screens to black and back together, the party screen never the logo, the third press back to the first party | `ff6-check-swap`, `ff6-party-swap` |
| Chocobo and airship (Mode 7) | the stable's own event from its Yes (CA/7A41) and the airship's wheel (CA/F58D; in the app: A at the wheel on the deck), ridden, B and X | covered: the party screen up in all 1061 and 861 frames, fading with the game through each transition | `ff6-check-vehicles`, `ff6-airship-liftoff` |
| A countdown | the Floating Continent's (its event's own timer commands, CA/E3F5) and the Opera's (CA/BA02): walking, the menu, a battle soaked | **two bugs, fixed**: in a battle the game writes the time left on its enemy window's last line, under the party's list, so it couldn't be seen (the page shows it now); walking, the party screen's Time read 0:05 where the game's menu reads 5:56. Covered | `ff6-check-countdown`, `ff6-countdown-battle`, `ff6-countdown-walk` |
| The Opera's lyric prompt | the aria's scene from its first line (CA/BB05: it loads its own stage) | covered for the first prompt: on the game screen, uncovered; the logo below; the pad chooses, a tap does nothing | `ff6-opera-prompt` |

**Not reached, and why:**

- Y changing party in Narshe's defence and the Phoenix Cave: no save stands there. The same field command as in Kefka's Tower.
- The Opera's lines after the first prompt: started without the performance before it, the game's song-timed lyrics didn't come up in the harness run.
- The countdowns of Tzen's house and Vector's banquet: the same timer command as the two run. (The disassembly has no countdown in the Magitek Factory or in Narshe: the game's shown countdowns are the Opera's, the Floating Continent's, Tzen's and the banquet's two.)

**A tap on another ready character's name** (asked, not built): the game's own input for it exists in the command list only, X for the next ready character and Y for the one before. A tap could press X until that character's commands are up (one to three presses, 17 frames each).

**The known behaviours, still the only ones.** Through the 79 staged battles, the soaks, the final battle and every run above the detectors raised three kinds of note and no other: (1) a monster that has just come onto the field is named before the game's own window names it (it can be targeted meanwhile); (2) with Party list Off, after a tap on a row far down a list the game's own list window isn't drawn again till it scrolls: it shows the rows from before, on the target page too and after Back from it (Ultima's row: the game's window blank where the page has the list right); (3) the game leaves a name up for a monster that has left the field (Chaser, Wrexsoul), RetroDS has no button for it.

## The scripted moments

`tools/ff6_census.py scripts` reads every monster's AI script from the disassembly: 71 of the 384 monsters stage something (117 dialogues, 49 monsters restored, 38 killed, 26 battle events, 25 hidden, 25 shown, 18 battles ended, 4 changes of battle, and the rest). `stage` runs each one's formations with the harness lowering the monsters' HP to 50, 10 and 1 % between soaks, and says which of the script's commands the game then ran (its graphics-script lines).

**84 runs, 199 of 314 scripted moments reached; no failure.** 38 monsters all of theirs, 20 some, 13 none (5 of those are in no formation: Shiva's own script, Chupon on the airship, the second Chadarnook, and two Kefka events). Through all of them the list never covered a dialogue, and the names and buttons matched the game's but for the two things below.

**Monsters that come onto the field during a battle** (the one thing the staging found): the game lets them be targeted (`$2F2F`) well before it makes its list of names again (`$200D`), which it does only when the next action has played out. RetroDS names them, with their buttons, as soon as they can be targeted; the game's own window is late:

| Who | Frames RetroDS named them before the game's window did |
|---|---|
| Chaser's Trappers | 164 |
| Number 128's blades | 194 |
| Chupon, beside Ultros | 259 |
| Moe (after Larry or Curley falls) | 407 |
| Shiva, after Ifrit | 596 |

Waiting for the game's window was tried and dropped: it took a working button away for up to ten seconds. Verdict: right (FF6-3 says so; case entering). The detector counts these frames and fails past fifteen seconds.

**Names the game's window keeps and RetroDS drops** (noted by the detector, not failures): the game leaves a name up for a monster that has left the field (Wrexsoul hidden in a character; Chaser, Air Force, Hidon, Larry, Curley, the blades, Inferno once gone) until it next makes its list. RetroDS has no button for a monster that isn't there.

Each monster's run (formations in hex; "not reached" gives the script's own conditions, which random play with a strong party didn't bring about: a status on a character, a command used on it, a timer, a counter):

| Monster | Formations run | Reached | Not reached (the first few conditions) |
|---|---|---|---|
| `$042` M-TekArmor | 019 01B | 0 of 1 | battle_event: if_battle_switch_set 12, 1; if_cmd MAGIC; if_battle_switch_c |
| `$044` Telstar | 03D | 6 of 6 |  |
| `$047` Flan | 164 165 | 9 of 9 |  |
| `$04C` Cactrot | 0DD | 3 of 4 | dlg: always |
| `$07F` SrBehemoth | 1A8 | 1 of 5 | dlg: if_status_set a character, SLEEP; if_status_clr a character, DEAD |
| `$0A0` Chaser | 07A 07B | 8 of 8 |  |
| `$0D1` Vermin | 070 071 | 2 of 2 |  |
| `$0FF` Pugs | 0EB 23F | 7 of 7 |  |
| `$100` Whelk | 1B0 | 5 of 5 |  |
| `$103` Vargas | 1B3 | 1 of 8 | dlg: if_battle_switch_set 0, 0; if_battle_switch_clr 0, 4; if_sta; dlg: if_battle_switch_set 0, 4; if_battle_switch_clr 0, 2; if_sta; dlg: if_monster_timer 50 |
| `$104` TunnelArmr | 1B4 | 1 of 1 |  |
| `$107` Dadaluma | 1B6 | 1 of 1 |  |
| `$108` Shiva | (in no formation) | 0 of 13 | kill_monsters_wait: if_battle_var_greater 3, 5; show_monsters: if_battle_var_greater 3, 5; kill_monsters: if_battle_var_greater 3, 5 |
| `$109` Ifrit | 1B7 | 13 of 13 |  |
| `$10A` Number 024 | 1B9 | 0 of 1 | dlg: if_battle_var_greater 3, 3 |
| `$10D` Crane | 1B8 | 0 of 5 | dlg: if_battle_timer 60; dlg: if_element LIGHTNING; if_battle_var_greater 3, 2 |
| `$10E` Crane | 1B8 | 0 of 5 | dlg: if_battle_timer 60; dlg: if_element FIRE; if_battle_var_greater 2, 2 |
| `$110` Umaro | 1BC | 2 of 2 |  |
| `$111` Guardian | 1BD | 2 of 3 | dlg: if_cmd FIGHT; if_battle_var_greater 1, 2 |
| `$112` Guardian | 1BE 20E | 1 of 13 | dlg: if_monster_switch_set 1; dlg: if_monster_switch_set 2 |
| `$113` Air Force | 1CB | 2 of 9 | dlg: if_battle_switch_set 0, 0; if_battle_var_greater 1, 5; dlg: if_battle_switch_set 0, 0; if_battle_var_greater 1, 4; dlg: if_battle_switch_set 0, 0; if_battle_var_greater 1, 3 |
| `$114` Tritoch | 1BF | 2 of 2 |  |
| `$115` Tritoch | 1C0 | 2 of 2 |  |
| `$116` FlameEater | 1C1 | 6 of 6 |  |
| `$117` AtmaWeapon | 1C2 | 1 of 2 | dlg: if_monster_switch_set 0 |
| `$118` Nerapa | 1C3 | 1 of 1 |  |
| `$119` SrBehemoth | 1C4 | 1 of 8 | dlg: if_monster_switch_clr 0; if_status_set a character, REFLECT |
| `$11A` Kefka | 1C5 232 | 0 of 3 | change_battle: if_battle_id 471; if_num_monsters 1; change_battle: if_battle_id 512; if_num_monsters 1; change_battle: if_battle_id 513; if_num_monsters 1 |
| `$11E` Chadarnook | 1C8 | 7 of 7 |  |
| `$120` Larry | 1CC 204 | 2 of 4 | dlg: if_monster_switch_set 0; if_monster_switch_clr 1; if_monster; dlg: if_monster_switch_clr 0; if_monster_switch_clr 2; if_num_mon |
| `$122` Wrexsoul | 1CE | 1 of 1 |  |
| `$123` Hidon | 1D0 | 4 of 4 |  |
| `$124` KatanaSoul | 1D1 | 0 of 1 | dlg: if_monster_switch_clr 0; if_battle_timer 40 |
| `$127` Doom | 1D4 | 0 of 1 | dlg: if_hp SELF, 32640; if_monster_switch_clr 1 |
| `$12A` Kefka | 202 | 4 of 4 |  |
| `$12C` Ultros | 1D9 | 3 of 8 | dlg: if_battle_switch_clr 0, 2; if_monster_timer 10; if_level_gre; dlg: always; dlg: if_self_dead |
| `$12D` Ultros | 1DA | 29 of 36 | dlg: if_battle_timer 60; dlg: if_self_in_slot MONSTER_2; if_battle_var_greater 3, 16; if_b; dlg: if_self_in_slot MONSTER_4; if_battle_var_greater 3, 14; if_b |
| `$12E` Ultros | 183 1DB | 7 of 9 | dlg: if_attack TENTACLE; dlg: if_battle_switch_clr 0, 2; if_battle_var_greater 2, 4 |
| `$12F` Chupon | (in no formation) | 0 of 1 | end_battle: if_self_dead |
| `$131` Siegfried | 1DF | 3 of 3 |  |
| `$135` Whelk Head | 1B1 | 2 of 2 |  |
| `$138` Master Pug | 1E3 | 2 of 2 |  |
| `$13A` Merchant | 02B | 3 of 4 | battle_event: if_cmd STEAL |
| `$13B` B.Day Suit | 02A | 1 of 1 |  |
| `$13F` RightBlade | 1BA | 3 of 3 |  |
| `$140` Left Blade | 1BA | 3 of 3 |  |
| `$141` Rough | 1E4 | 3 of 3 |  |
| `$142` Striker | 1E4 | 3 of 3 |  |
| `$145` Laser Gun | 1CB | 1 of 1 |  |
| `$147` MissileBay | 1CB | 1 of 1 |  |
| `$148` Chadarnook | (in no formation) | 0 of 5 | show_monsters: if_monster_timer 40; kill_monsters: if_monster_timer 40; dlg: if_self_dead |
| `$14A` Kefka | 1E9 1F9 | 1 of 1 |  |
| `$14D` Ipooh | 1B3 | 0 of 0 |  |
| `$150` Gold Drgn | 171 207 | 0 of 1 | dlg: if_battle_var_greater 36, 4; if_battle_switch_clr 0, 0 |
| `$151` Skull Drgn | 172 208 | 1 of 1 |  |
| `$152` Blue Drgn | 173 209 | 1 of 1 |  |
| `$153` Red Dragon | 174 20A | 1 of 5 | dlg: if_monster_switch_clr 0; if_status_set a character, REFLECT |
| `$154` Piranha | 04F | 6 of 6 |  |
| `$167` SoulSaver | 1CE | 4 of 4 |  |
| `$168` Ultros | 1DD | 5 of 7 | dlg: if_monster_switch_set 1; if_monster_switch_clr 4; if_battle_; dlg: if_monster_switch_set 1; if_monster_switch_clr 3; if_battle_ |
| `$16A` Phunbaba | 1A4 | 0 of 0 |  |
| `$16C` Phunbaba | 1A6 | 1 of 1 |  |
| `$16E` TERRA_FLASHBACK | 1F3 | 2 of 2 |  |
| `$16F` KEFKA_IMP_CAMP | (in no formation) | 0 of 2 | battle_event: if_hit; end_battle: if_hit |
| `$172` GAU_VELDT | 1F6 | 3 of 6 | dlg: if_battle_switch_clr 13, 1; battle_event: if_item DRIED_MEAT; if_battle_switch_clr 13, 1; battle_event: if_hit |
| `$173` KEFKA_VS_LEO | 184 | 1 of 3 | battle_event: if_self_dead; end_battle: if_self_dead |
| `$174` KEFKA_ESPER_GATE | (in no formation) | 0 of 2 | dlg: if_self_dead; end_battle: if_self_dead |
| `$175` Officer | 028 1FB | 3 of 4 | battle_event: if_cmd STEAL |
| `$17A` KEFKA_GENJU_MAGICITE | 188 1F1 | 2 of 2 |  |
| `$17B` EVENT | 180 181 | 8 of 12 | battle_event: if_battle_id $0182; battle_event: if_battle_id $0185; battle_event: if_battle_id $0186 |
| `$17D` Atma | 1E2 1FF | 1 of 2 | dlg: if_monster_switch_set 0 |

## The special battles

The handoff's list of battles nobody had looked at, and what the census and the staging run say of each:

| Case | What was run | Verdict |
|---|---|---|
| A battle that opens on a dialogue (Whelk, Vargas, TunnelArmr, Tritoch, Wrexsoul, Kefka, the event battles) | census: 17 formations, each picture looked at; the Duo (Whelk, below) | right: the dialogue shows uncovered, the list back when it's over (cases dialogue, cover-start) |
| Wrexsoul (`$1CE`) | census, staged (his 1 moment and SoulSaver's 4 reached) | right. While he hides in a character the game's window still names him; RetroDS lists the SoulSavers, which are what can be targeted (**question** 2) |
| Monsters entering and leaving (Chaser, Ifrit and Shiva, Number 128, Ultros and Chupon, Larry, Curley and Moe, FlameEater's Balloons, Telstar's Soldiers, Dadaluma's Iron Fists) | staged: all reached | right (above; case entering) |
| A monster whose name the game hides (the hide-name flag in the ROM, 13 monsters: Head, Whelk's head, the final battle's nine, and two with no name at all) | census, staged (Whelk 5 of 5, his head 2 of 2); the final battle's (`ff6final`) | fixed (case hidden-name): a button without a name, as the owner decided |
| A monster the game lets nobody target (Kefka `$11A`'s `target_off`; an Escape under way) | census `$1C5`, `$232`, `$1A5` | right: its button does nothing while the game's own mask (`$0092`) leaves it out |
| Ultros's tentacles and his four fights (`$1D9` to `$1DB`, `$1DD`, `$183`) | staged: 44 of 60 moments | right in what was reached |
| The Phantom Train (`$1B5`) | census; a ghost in the party (the game's own guest) with Possess | right in a soak; the ghost and Possess **covered** (case ghost-possess) |
| The final battle (`$1D7`, `$200`, `$201`, `$202`) | census: each tier soaked alone, clean, in all three runs. The game's own way from a save in Kefka's Tower: the order menu, battle 101, the script's own changes of formation, Kefka's words, the end (`ff6final`: 12 soaks) | **covered** (`ff6final`; cases `ff6-final-order`, `ff6-final-fight`, `ff6-final-kefka`): the list off for each change (about 1310 frames) and back, no failure, no text differing, the party's replacements followed. The stray tiles of the earlier forced start aren't there in the real run. **Names:** every monster of the first three tiers carries the hide-name flag (`$1D7` Short Arm, Long Arm, Face; `$200` Hit, Tiger, Tools, Magic; `$201` Girl, Sleep), so their buttons have no names, as the game's own window has none; `$202`'s Kefka doesn't, and is named on the pages as in the game's window |
| The battles the game plays itself (`$1FB` to `$1FE`, `$187`) | census | right: nothing recognized, nothing covered, no buttons that act |
| `$1FA` | census | **limit**: can't be started by force the way the game starts it |
| The Colosseum | its formations soaked as ordinary battles; its own fight as its event sets it up | right; the fight that plays itself **covered** (case colosseum): the page waits, no tap is taken |
| Gau on the Veldt (`$1F6`: 3 of 6 moments) | staged; Leap with the Veldt's flag | right in what was reached; Leap **covered** (case leap-veldt); the dried meat event **untested** |
| Relm controlling a monster | case sketch-control (the command); a Control that takes, on a Lobo | **covered** (case control-takes), with one thing **fixed**: the target page's header named "Control" for the monster's own attack |
| Multi-party battles (Narshe, the Phoenix Cave, Kefka's Tower) | each battle is an ordinary one; the switching is on the field: Y in Kefka's Tower, three parties | nothing battle-specific to check; the switching **covered** (`ff6swap`, case `ff6-party-swap`), not run in Narshe or the Phoenix Cave (no save there; the same command) |
| Active mode | the whole census | right: 576 formations, as Wait |
| Rev 1 | the whole census; `ff6rev1` in the suite | right: as 1.0 |

## Found and fixed

On Dec 8 (the cover and the census):

| What was wrong | Check |
|---|---|
| The party's list on the game screen was drawn whenever the game's memory said "a battle, no dialogue", so it could cover something the memory doesn't flag (the bug the Duo found twice: a boss's words hidden behind the list). It's now drawn only while the game's own windows are recognized in the game's picture, by their letters (FF6-2) | cases cover-turn, cover-short, cover-wide-names, cover-unflagged, cover-start, cover-magic-empty, cover-items-empty; `scripts/prove-fix.sh` shows both old Duo finds (4577e2f, 1b61eb7) are caught by today's cases (`tests/regress/unfix/`) |
| A character the game had taken out of its party window (Vargas blows one away) stayed in RetroDS's list | case party-lines |
| Monsters dead, escaped or not on the field yet were listed and had buttons | `ff6soak`, the census |
| Whelk's head was named (the game hides its name) | case hidden-name |
| A tap on a list row the game's window already showed moved the game's scroll | `ff6soak` (the text detector) |
| A tap on a target while the Lore Roulette spins did nothing | case roulette |
| From power-on the party screen showed "?????, WEDGE, VICKS" under the opening's narration; it stayed up through long scenes | `ff6scenes` |
| The ending's cinematics (run by the menu program) would have been shown as a menu | `ff6scenes` (the marks put in by hand: no save reaches the ending) |
| A test build (1.2.0-ff6) was offered the release it was made from | `app-update-test-build` |

On Dec 8, second round (the owner's checklist on the Duo, and his answers; each with a case that fails without it, `scripts/prove-fix.sh`):

| What was wrong, or asked for | Check |
|---|---|
| Outside battle a touch on the second screen opened RetroDS's menu (only the game screen should) | `ff6-touch-outside-battle` |
| The game's menu opening and closing: the two screens' fades were out of step (the party screen cut to black, the logo cut in) | `ff6-menu-fades` |
| A list's page arrow took a tap a page; held, it now keeps turning | case hold-arrow, `ff6-hold-arrow` |
| A boss's speech and the lines at a battle's end took the pad's A; a tap anywhere on the second screen is A there too (the game's own wait-for-a-button mark, `$E9F5`) | cases tap-dialogue, tap-battle-end |
| With a target that can't be moved (Morph, Rage, Dance, Runic) only the button under the hand confirmed; any target's button does now | case fixed-target |
| Slot: after the third reel the game waits for an A and shows no sign of it: "Tap or press A" in its window (the one addition to the game's own picture, an exception) | `ff6-slot-hint` |
| The Item list (and Throw's) ran on into the game's empty rows on the D-pad; it ends at its last item now (an exception: Down isn't passed on there) | case item-list-end |
| The SwdTech page's hand stepped from button to button with the bar and read as a cursor; it is on the one tapped now, the bar's level the game's own yellow number | cases swdtech-no-cursor, swdtech-tapped; `ff6-swdtech-page` |
| No way to put a spell on everyone by touch: All above Back on the target page (the game's L) | cases target-all, target-no-all; `ff6-target-all` |
| RetroAchievements' notices lay over the touch page: on the game screen for this game | `ff6-ra-notice` (and `smw-ra-notice`: the others unchanged) |
| The note of a game's bug report: on Android in the system's own text box (the keyboard's voice typing) | by script on the Duo (no host case can fail for it: the host has no such box; the scripted keyboard path is `app-bug-report-pause-menu`) |

New on Dec 8: the setting **Party list on the game screen** (On / Off, the pause menu's This game page: Off leaves the game's own windows), three log lines for a tester's report (the list off for a second during a turn, a menu state past the game's table, a state held three seconds), and Submit a bug report back on the pause menu and the game list.

On Dec 7 (the audit):

| What was wrong | Since | Check |
|---|---|---|
| A list scrolling (the pad held in Item, Magic, Rage...) showed the commands page | Nov 27 | `ff6states` |
| After a target was chosen the page went back through the list and the commands of the character who had just acted (about 40 frames) | Nov 26 | `ff6states` |
| Row or Def. tapped with the Short command set started another command (Row: Blitz; Def.: Magic) | Nov 27 | `ff6taps` |
| A tap on a list or target while the game's window was still opening did nothing | Nov 26 | `ff6taps` |
| A Blitz's remaining presses went into the commands if the menu closed under them (Fight chosen) | Nov 27 | `ff6taps` |
| A command tapped with Row's or Def.'s window open did nothing; Back with the esper's window open did nothing | Nov 27 | `ff6taps` |
| The target page's header said "Def." after another character had defended | Nov 26 | `ff6cases` header |
| An imp showed their own portrait; Locke in disguise would show the disguise's; a character with no portrait (an edited save) showed Terra's | Nov 26 | `ff6cases` imp, guests |
| An item picked up with the pad's A showed nothing (then swapped silently) | Nov 27 | `ff6cases` item-held |
| Battle dialogue (a boss speaking; the game waits for A) was hidden behind the party's list on the game screen | Nov 26 | `ff6cases` dialogue |
| The Short command set was read from Config, not from the battle's own flag | Nov 27 | `ff6pad`, `ff6taps` |

## The game's menu states, and what the page does in each

The battle menu is a queue of states at `$7BC2` (`MENU_INPUT`, 00 to 41). All 66 are accounted for (`ff6_menu_shown`); a state past the table, or one held three seconds, is written to the log:

| States | The game | The page | Verdict |
|---|---|---|---|
| 05 | the command list | commands | right (`ff6states`, `ff6pad`) |
| 24, 27 | Row's, Def.'s window | commands, the hand on Row or Def. | right (`ff6states`, `ff6taps`) |
| 38 | choosing a target | target | right (`ff6states`, `ff6cases`) |
| 3F, 41, 40 | the character status window, for a curative spell or item | target (it starts 38); the page before while it opens and closes | fixed: flashed the commands page for a frame (`ff6states`) |
| 0E, 16 | Magic, its esper window | list, the hand on the esper | right (`ff6pad`, `ff6taps`) |
| 0A, 1B, 1E, 21, 2A, 2D, 30 | Item, Lore, Rage, Dance, Magitek, Throw, Tools | list | right (`ff6pad`, `ff6cases`) |
| 17, 18 | a list scrolling a line | the list (they were taken for Row's and Def.'s windows) | fixed: the commands page showed for as long as a list scrolled (`ff6states`: 122 wrong frames before) |
| 31 | the Item list drawn again (after a swap) | the list | right (`ff6cases` item-held) |
| 3D | Blitz: the pad enters a code | blitz | right (`ff6cases` blitz-wrong) |
| 37 | SwdTech: the bar | swdtech | right (`ff6cases` swdtech) |
| 08 and 06, 07, 32, 33, 34, 39, 3A | Slot's reels and their fades | the game's own windows moved over; a tap is A | stopgap (`ff6cases` slot) |
| 0C and 0B, 13 | the weapons in hand (Up from the Item list's top row): swap weapon or shield in battle | the game's own windows moved over; pad only | stopgap (`ff6states`) |
| 01, 02 | waiting for a window; the next state | the page of the state behind them | fixed (`ff6states`) |
| 04, 09, 0D, 0F, 10, 12, 14, 15, 19, 1A, 1C, 1D, 1F, 20, 22, 23, 25, 26, 28, 29, 2B, 2C, 2E, 2F, 35, 36 | windows opening and closing (a frame each) | the page stays | right (`ff6states`) |
| 3B, 3C, 3E | the battle dialogue window (every menu closed) | the party page; the game screen uncovered | fixed |
| 00, 03, 11 | none; unused | (no menu) | right |

## Commands

| Case | The game | RetroDS | Verdict | Shown by |
|---|---|---|---|---|
| Fight | target, an enemy first | target page, tap an enemy | right | `ff6acts`, case header |
| Item | the Item list; curative items open the status window, then a target | list (one column, how many), target | right | cases zombie-wound, items-full, items-empty |
| Magic | the Magic list (two columns, gaps for spells not known), MP | list, greyed with too little MP | right | cases mp-short, summon; `ff6acts` |
| the esper (Summon) | Up from the Magic list's top row | its own line above the spells; tap it | right | case summon, `ff6taps` |
| X-Magic | the Magic list twice, no esper | list, target, list, target | right | case xmagic |
| Morph, Revert | target select on Terra herself, A | target page, the hand on Terra; a tap on any target's button confirms (the owner, Dec 8) | right | cases morph, fixed-target |
| Steal, Capture, Sketch, Control, Jump, Runic, Mimic, GP Rain, Health, Shock, Possess, Leap | straight to target select (GP Rain, Health: on everyone of a side, not to be moved) | target page with the command's name | right, each tapped through: Steal, Runic (cases steal-runic), Capture (Locke with the Thief Glove: case capture), GP Rain (Setzer with the Coin Toss: case gp-rain; the Gp goes down), Sketch and Control (cases sketch-control, control-takes), Jump (case jump), Mimic (case gogo, the label), Health (case guest-banon), Shock (case guest-leo), Possess (case ghost-possess), Leap (case leap-veldt) | the cases named |
| SwdTech | a bar that fills under the numbers 1 to 8; A at a level | the game's numbers over the bar, eight numbered buttons; a tap waits for the bar, the hand on the one tapped | right | cases swdtech, swdtech-no-cursor, swdtech-tapped |
| Blitz | the pad enters a code, A | buttons with the codes; a tap presses the code; a wrong code on the pad does nothing | right | case blitz-wrong, `ff6acts` |
| Tools, Throw | lists of what's carried | list | right | cases tools, throw |
| Lore | 24, one column, MP | list | right | case lore-all |
| the Lore Roulette | the game's cursor goes round the targets by itself; A stops it | a tap on any target is A: the game picks | fixed | case roulette |
| Rage | up to 255, two columns | list, 26 pages | right | case rage-all |
| Dance | 8, two columns | list | right | case dance |
| Magitek | Terra's eight, the others' four (gaps) | list | right | case magitek, `ff6fresh` |
| Slot | the reels | the game's own window moved over, a tap is A; "Tap or press A" once the three reels have stopped (the owner's decision, Dec 8: it stays the game's own screen) | right | case slot, `ff6-slot-hint` |
| Row, Def. | Left / Right (L / R held, Short set) | buttons either side of the commands | fixed | `ff6taps`, case commands-short |
| Gogo's commands | whatever the Status screen gave; SwdTech grey without a sword | as the game's list | right | case gogo |
| A command the game greys (Imp; no MP...) | the cursor skips it | grey, a tap does nothing | right | case imp, `ff6taps` |
| Relm controlling a monster | the monster's attacks in the command window | its attacks as the commands, no Row or Def.; the target page names the attack chosen | right; the header fixed (it said "Control") | case control-takes |
| Gau's Leap | only on the Veldt | the command shows when the game lists it; the hand on Gau himself, any target confirms | right | case leap-veldt |

## Characters the player doesn't control

| Case | The game | RetroDS | Verdict | Shown by |
|---|---|---|---|---|
| Umaro | never gets a menu | in the party's list, never yellow, no commands | right | case umaro |
| Berserk, Muddled | act by themselves | no turn | right | case berserk-muddled |
| Stop, Sleep, Petrify | no turn | no turn | right | case stop-sleep-petrify |
| Zombie, Wound | no turn; the dead can be a Fenix Down's target | no turn; the dead character's button works | right | case zombie-wound |
| A character the game takes out of its party window (blown away by Vargas) | three lines | three lines, in the game's order | fixed | case party-lines |
| A character dies (or the battle ends) with their menu open | the game closes the menu | the page stays till the menu is gone; a tap's presses left are dropped | right (`ff6taps`, `ff6soak`, the census: 133 battles ended under the soak) | |
| Charm, Condemned | Charm: no menu while it lasts; Condemned: a counter the game draws over the character, and its name in the status window | no turn for the charmed; Condemned named on the pages as the game's status window names it | right | case status-charm-condemned |
| A Dance or Rage in progress, Gau after Rage | no menu: the character acts by himself | nothing special: no menu, no turn | **untested** as cases; the census's random play chose Rages and Dances without a failure | |
| Guests (Banon, Leo, the ghosts, Vicks and Wedge, the moogles) | commands of their own | as any character; portraits by the menu's rule | right: Vicks and Wedge (`ff6fresh`), Banon and Health, Leo and Shock, a ghost and Possess, a moogle | cases guest-banon, guest-leo, ghost-possess, guest-moogle |

## Battle types

| Case | Verdict | Shown by |
|---|---|---|
| Front, back, pincer, side attack | right: the target page lists every enemy, the party both sides; taps act | cases back-attack, pincer, side-attack; `ff6soak` |
| Six enemies | right | `ff6soak` (`$88`), the census |
| The start of a battle (about a second, up to 275 frames for the largest) | the logo below, nothing covered above till the game's windows are recognized | right (`ff6fresh`, case cover-start, the census's 566 starts) |

## Lists at their edges

| Case | Verdict | Shown by |
|---|---|---|
| An empty Item list | right: no buttons, the hand on the first line, Back works; nothing to recognize, so the game's (empty) window shows above | cases items-empty, cover-items-empty |
| A full Item list (255 kinds) | right: 51 pages, stops at the end | case items-full |
| Items that can't be used in battle | right: grey | `ff6pad` (Sleeping Bag) |
| Magic with no spell and no esper | right: the game leaves Magic out of the commands | case magic-none |
| Magic with an esper and no spell | right: recognized by its MP window's "Needed" | case cover-magic-empty |
| Too little MP | right: grey spells, a grey esper, a tap does nothing | case mp-short |
| Every Rage, every Lore, every Dance, Blitz, SwdTech | right | cases rage-all, lore-all, dance, blitz-wrong, swdtech |
| A tap on a row far down a list | right on the second screen; the game's own list window above is stale for that turn (**limit**, seen only with Party list Off) | the text detector's note in every soak |

## Display

| Case | Verdict | Shown by |
|---|---|---|
| 9999 HP, 999 MP, six-letter names | right: nothing touches | case limits |
| Names of wide letters (WWWWWW) | right: recognized (a W leaves three clear pixels in its cell) | case cover-wide-names |
| Time gauges | right: the same pieces and fill as the game's, compared by eye at 5x on four characters (only the window's shade behind them differs) | case limits' pictures |
| Portraits | fixed; all fourteen characters' seen on the sheet | sheet |
| Status icons beside a name | **not covered**: not drawn (the target page names a character's first status in words) | |
| Window style and colours, the font colour | right on the party screen (pixel-exact, `ff6party`); the battle pages read the same bytes; only style 1 was rendered there. Recognition reads the letters' shapes, not their colours | |
| Short or Window command set | right | cases commands-short, commands-window, cover-short |
| Battle speed, Wait or Active, cursor memory | nothing to draw: the page follows the game's cursor wherever the game puts it | the census in both modes |

## Outside battle

| Case | Verdict | Shown by |
|---|---|---|
| The party screen on the field and the world map, with control (FF6-5) | right | `ff6party` (seven states, pixel for pixel), `ff6scenes` (a field save and a world-map save) |
| The opening from New Game (the narration, the walk under the credits) | fixed: the logo till the player first has control | `ff6scenes`, look `ff6-opening` |
| A scene over ten seconds | right: the logo once the scene is 600 frames old, the party screen back in the frame control returns, on real scenes (Locke's and Sabin's scenarios, the way into Kefka's Tower, the Opera's aria). The world map's own cutscenes: **fixed** (control there is the game's own flag for a script running), a scripted airship flight and a nine-second Tent | `ff6timing`, `ff6scenes`, case `ff6-opera-prompt` |
| Y between parties; chocobo and airship; a countdown | right: the party screen follows each change of party and fades with the game through every transition; a countdown **fixed** (the party screen's Time, and the battle pages) | `ff6swap`, `ff6vehicles`, `ff6countdown`; cases `ff6-party-swap`, `ff6-airship-liftoff`, `ff6-countdown-walk`, `ff6-countdown-battle` |
| The menu program's screens (FF6-4): the main menu, Item, Config, Save and its confirm window, the title's load screen | right: the game's picture whole on the second screen, the logo on the game screen, nothing of RetroDS's over either | looks `ff6-menus`, `ff6-menus2`, `ff6-load` |
| Skills, Equip, Relic, Status; shops, the name screen, choosing the parties, the Colosseum's item choice, the final battle's order | right: each whole on the second screen, the logo on the game screen, worked by the pad, a tap doing nothing (each starts through `OpenMenu`, which sets the interrupt handler RetroDS tells it by) | cases `ff6-menu-skills`, `-equip`, `-relic`, `-status`, `ff6-menu-shop`, `ff6-menu-name`, `ff6-menu-party-select`, `ff6-menu-colosseum`, `ff6-final-order` |
| The ending | **fixed**: the real ending's cinematics were taken for a menu; now told by the field's saved event pointer | `ff6ending` (the real ending from a save in Kefka's Tower), `ff6scenes` |
| The opening's march, its ground carried on down the second screen (FF6-7, issue #69) | right: RetroDS's Mode 7 drawing is the game's picture pixel for pixel on the game's own lines 150 to 223 but for the armors and the snow (88.6 to 100 % of the pixels, 124 frames from the fade in to the end of the fade out); the same drawing, carried on by the game's own rule, is what the second screen shows. In step with the game's picture: the scroll, centre and palette of two frames before the game's work RAM, the brightness of one, the centre held through the fade out as the game holds it (each measured). The logo before and after, the same logo at the same strength over the ground during it, and alone with the game on the lower screen. At the Thor's sizes (**host only**; its gap 20 mm, two players' measures, Dec 9): the plane carried on across it as on the Duo | `ff6march` (from power-on), case `ff6-march`; looks `ff6-march`, `ff6-march-thor`, `ff6-march-swap` |

## Rev 1 (`C0FA0464`)

Done Dec 8, 2026 (the ROM is back beside the others). States made with the Rev 1 ROM are in `test-data/rev1/final-fantasy-vi/` (`tools/ff6_cases.py make REV1ROM --data ../test-data/rev1`). In the suite: `ff6rev1`, 47 staged battles, each from its own state made with the Rev 1 ROM (every case that starts from a save and a front battle; the other 31 run from a 1.0 state another case made, or need a battle type the harness can force on 1.0 only), and a soak. The whole census ran on it: as 1.0 (the table above). The one thing that is 1.0 only is the harness's forced battle type (a cheat on bank C2), which the app never uses.

## Where the page falls back to the game's own picture

Every battle state where RetroDS doesn't draw:

1. **Slot** (Setzer): the reels. A tap anywhere is A; one hint of RetroDS's on it when the reels have stopped.
2. **The weapons in hand** (Up from the Item list's top row): swapping a weapon or shield mid-battle. Pad only.
3. **Battle dialogue**: on the game screen, as in the game (not moved).

Everything else in battle is drawn. Outside battle the party screen is (FF6-5); the game's menus aren't, by the owner's decision (FF6-4).

## Known limits

1. After a tap on a list row outside the four the game's window shows, the game's own list window is stale for the rest of that turn (seen only with Party list Off).
2. When the game holds a window half open through a long animation, its own windows can show in place of the party's list for 7 to 11 frames (three formations in the census).
3. A monster that enters mid-battle is named up to ten seconds before the game's own window names it (it can be targeted all that while).
4. (Reached since, Dec 9: "Reached without playing".) Still not reached: Y between parties in Narshe and the Phoenix Cave, the Opera's lines after its first prompt.
5. 115 of the 314 scripted moments weren't reached (their conditions are in the table above).

## Questions for the owner

None open. Answered on Dec 8 and 9, 2026 (kept here as decisions): a hidden name's button stays without a name; the enemies' names follow who can be targeted; the logo comes after ten seconds of a scene; a far list tap stays as it is (limit 1); no portrait for characters that have none; Slot and the weapons in hand stay the game's own screens (with Slot's one hint); any target confirms a fixed one; bug notes in Android's text box; the Item list ends at its last item for the D-pad too; the SwdTech page with the game's numbers and the hand on the one tapped (mockup B); All above Back (mockup D); the Blitz page's D-pad stays the game's code entry; RetroAchievements' notices on the game screen; translations at the release; no release before the owner has played for some hours.

Touch on the game's menu outside battle: not built, to be looked into in issue #62 (the rule of Nov 27, 2026 stands meanwhile: pad only).
